#include "TextureEngine/TextureLoader.hpp"
#include "Core/Assets/Package.hpp"
#include "Core/Core.h"
#include "TextureEngine/TextureChain.hpp"
#include <algorithm>
#include <cstring>
#include <limits>

#define STBI_MALLOC(sz)           NwxAlocateHeap(sz)
#define STBI_REALLOC(p,newsz)     NwxReAllocHeap(p, newsz)
#define STBI_FREE(p)              NwxFreeHeap(p)
#define STBI_MAX_DIMENSIONS 16384
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

bool DecodeImage(const void* data, size_t bytes, FImage& image, std::string* error) {
    image = {};
    int width = 0, height = 0, channels = 0;
    stbi_uc* pixels = bytes && bytes <= size_t(std::numeric_limits<int>::max()) ? stbi_load_from_memory(static_cast<const stbi_uc*>(data), int(bytes), &width, &height, &channels, STBI_rgb_alpha) : nullptr;
    if (!pixels) { if (error) *error = bytes && stbi_failure_reason() ? stbi_failure_reason() : "the file is empty"; return false; }
    image.Width = uint32_t(width);
    image.Height = uint32_t(height);
    image.Pixels.assign(pixels, pixels + size_t(width) * size_t(height) * 4);
    stbi_image_free(pixels);
    return true;
}
bool LoadImageFile(const std::string& path, FImage& image, std::string* error) {
    const auto data = NwxReadFile(path);
    return DecodeImage(data.data(), data.size(), image, error);
}

namespace {
uint32_t Crc(const uint8_t* data, size_t bytes, uint32_t crc) {
    static const auto table = [] {
        std::vector<uint32_t> t(256);
        for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; }
        return t;
    }();
    for (size_t i = 0; i < bytes; ++i) crc = table[(crc ^ data[i]) & 255] ^ crc >> 8;
    return crc;
}
void Big(std::vector<uint8_t>& out, uint32_t v) { for (int shift = 24; shift >= 0; shift -= 8) out.push_back(uint8_t(v >> shift)); }
void Chunk(std::vector<uint8_t>& png, const char* type, const std::vector<uint8_t>& data) {
    Big(png, uint32_t(data.size()));
    const auto start = png.size();
    png.insert(png.end(), type, type + 4);
    png.insert(png.end(), data.begin(), data.end());
    Big(png, ~Crc(png.data() + start, png.size() - start, ~0u));
}
/** Deflate with fixed codes and matches of the last 32 KB. Not the smallest result, but short and quick. */
std::vector<uint8_t> Deflate(const std::vector<uint8_t>& in) {
    std::vector<uint8_t> out{0x78, 0x01};
    uint64_t bits = 0;
    int count = 0;
    const auto put = [&](uint32_t value, int length) { bits |= uint64_t(value) << count; count += length; while (count >= 8) { out.push_back(uint8_t(bits)); bits >>= 8; count -= 8; } };
    const auto code = [&](uint32_t value, int length) { uint32_t turned = 0; for (int i = 0; i < length; ++i) turned |= (value >> i & 1) << (length - 1 - i); put(turned, length); };
    const auto symbol = [&](uint32_t s) { s < 144 ? code(0x30 + s, 8) : s < 256 ? code(0x190 + s - 144, 9) : s < 280 ? code(s - 256, 7) : code(0xC0 + s - 280, 8); };
    static const uint16_t lengthBase[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, distanceBase[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t lengthBits[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0}, distanceBits[] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    std::vector<int64_t> last(1 << 15, -1);
    put(1, 1);
    put(1, 2);
    for (size_t i = 0; i < in.size();) {
        size_t length = 0, distance = 0;
        if (i + 4 <= in.size()) {
            uint32_t word;
            std::memcpy(&word, &in[i], 4);
            auto& slot = last[(word * 2654435761u) >> 17];
            if (slot >= 0 && i - size_t(slot) <= 32768) { const auto from = size_t(slot); while (length < 258 && i + length < in.size() && in[from + length] == in[i + length]) ++length; distance = i - from; }
            slot = int64_t(i);
        }
        if (length < 4) { symbol(in[i++]); continue; }
        int l = 28, d = 29;
        while (lengthBase[l] > length) --l;
        while (distanceBase[d] > distance) --d;
        symbol(uint32_t(257 + l));
        put(uint32_t(length - lengthBase[l]), lengthBits[l]);
        code(uint32_t(d), 5);
        put(uint32_t(distance - distanceBase[d]), distanceBits[d]);
        i += length;
    }
    symbol(256);
    if (count) put(0, 8 - count);
    uint32_t a = 1, b = 0;
    for (const auto byte : in) { a = (a + byte) % 65521; b = (b + a) % 65521; }
    Big(out, b << 16 | a);
    return out;
}
}
std::vector<uint8_t> EncodePng(const FImage& image) {
    if (!image.IsValid()) return {};
    std::vector<uint8_t> png{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'}, header, lines;
    Big(header, image.Width);
    Big(header, image.Height);
    header.insert(header.end(), {8, 6, 0, 0, 0});
    Chunk(png, "IHDR", header);
    const size_t pitch = size_t(image.Width) * 4;
    lines.reserve((pitch + 1) * image.Height);
    for (size_t y = 0; y < image.Height; ++y) {
        // The difference to the line above is usually small.
        lines.push_back(y ? 2 : 0);
        for (size_t x = 0; x < pitch; ++x) lines.push_back(uint8_t(image.Pixels[y * pitch + x] - (y ? image.Pixels[(y - 1) * pitch + x] : 0)));
    }
    Chunk(png, "IDAT", Deflate(lines));
    Chunk(png, "IEND", {});
    return png;
}

bool LoadGrayFile(const std::string& path, FGrayImage& image, std::string* error) {
    const auto data = NwxReadFile(path);
    image = {};
    int width = 0, height = 0, channels = 0;
    stbi_us* values = data.empty() ? nullptr : stbi_load_16_from_memory(reinterpret_cast<const stbi_uc*>(data.data()), int(data.size()), &width, &height, &channels, 1);
    if (!values) { if (error) *error = !data.empty() && stbi_failure_reason() ? stbi_failure_reason() : "the file is empty or missing"; return false; }
    image.Width = uint32_t(width);
    image.Height = uint32_t(height);
    image.Values.assign(values, values + size_t(width) * size_t(height));
    stbi_image_free(values);
    return true;
}
std::vector<uint8_t> EncodeGrayPng(const FGrayImage& image) {
    if (!image.Width || !image.Height || image.Values.size() != size_t(image.Width) * image.Height) return {};
    std::vector<uint8_t> png{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'}, header, lines;
    Big(header, image.Width);
    Big(header, image.Height);
    header.insert(header.end(), {16, 0, 0, 0, 0});
    Chunk(png, "IHDR", header);
    const size_t pitch = size_t(image.Width) * 2;
    const auto byte = [&](size_t x, size_t y) { const auto v = image.Values[y * image.Width + x / 2]; return uint8_t(x % 2 ? v : v >> 8); };
    lines.reserve((pitch + 1) * image.Height);
    for (size_t y = 0; y < image.Height; ++y) { lines.push_back(y ? 2 : 0); for (size_t x = 0; x < pitch; ++x) lines.push_back(uint8_t(byte(x, y) - (y ? byte(x, y - 1) : 0))); }
    Chunk(png, "IDAT", Deflate(lines));
    Chunk(png, "IEND", {});
    return png;
}

bool LoadLightFile(const std::string& path, FLightImage& image, std::string* error) {
    const auto data = NwxReadFile(path);
    image = {};
    int width = 0, height = 0, channels = 0;
    float* pixels = data.empty() ? nullptr : stbi_loadf_from_memory(reinterpret_cast<const stbi_uc*>(data.data()), int(data.size()), &width, &height, &channels, 3);
    if (!pixels) { if (error) *error = stbi_failure_reason() ? stbi_failure_reason() : "the file is empty"; return false; }
    image.Width = uint32_t(width);
    image.Height = uint32_t(height);
    image.Pixels.assign(pixels, pixels + size_t(width) * size_t(height) * 3);
    stbi_image_free(pixels);
    return true;
}
bool AddLightTexture(BPP::FPackageWriter& package, const std::string& name, const FLightImage& image) {
    if (!image.IsValid()) return false;
    const uint32_t width = (image.Width + 3) & ~3u, height = (image.Height + 3) & ~3u;
    std::vector<float> padded(size_t(width) * height * 3);
    for (uint32_t y = 0; y < height; ++y) for (uint32_t x = 0; x < width; ++x)
        std::memcpy(&padded[(size_t(y) * width + x) * 3], &image.Pixels[(size_t(std::min(y, image.Height - 1)) * image.Width + std::min(x, image.Width - 1)) * 3], 12);
    const auto file = BuildLightFile(padded.data(), width, height);
    return AddTextureFile(package, name, file.data(), file.size());
}
bool AddTexture(BPP::FPackageWriter& package, const std::string& name, const FImage& image, bool parallel, ETextureUse use) {
    if (!image.IsValid()) return false;
    // BC7 encodes blocks of 4x4 pixels. The last pixels of every line and column are repeated.
    const uint32_t width = (image.Width + 3) & ~3u, height = (image.Height + 3) & ~3u;
    std::vector<uint8_t> padded;
    if (width != image.Width || height != image.Height) {
        padded.resize(size_t(width) * height * 4);
        for (uint32_t y = 0; y < height; ++y) for (uint32_t x = 0; x < width; ++x)
            std::memcpy(&padded[(size_t(y) * width + x) * 4], &image.Pixels[(size_t(std::min(y, image.Height - 1)) * image.Width + std::min(x, image.Width - 1)) * 4], 4);
    }
    const auto file = BuildTextureFile(padded.empty() ? image.Pixels.data() : padded.data(), width, height, nullptr, parallel, use);
    return AddTextureFile(package, name, file.data(), file.size());
}
bool LoadTextureImage(const std::string& path, FImage& image) {
    FTextureInfo info;
    std::vector<uint8_t> blocks;
    image = {};
    if (ReadTextureInfo(path, info) && info.bLight) {
        // A picture of the light for people: bright places approach white.
        std::vector<float> light;
        if (!ReadTextureLevels(path, info, 0, 1, blocks) || !UnpackLight(blocks.data(), info.Width, info.Height, light)) return false;
        image.Pixels.resize(size_t(info.Width) * info.Height * 4, 255);
        for (size_t i = 0; i < size_t(info.Width) * info.Height; ++i) for (size_t k = 0; k < 3; ++k) { const float v = light[i * 3 + k]; image.Pixels[i * 4 + k] = uint8_t(std::pow(v / (1 + v), 1 / 2.2f) * 255 + .5f); }
        image.Width = info.Width;
        image.Height = info.Height;
        return true;
    }
    if (info.Levels.empty() || !ReadTextureLevels(path, info, 0, 1, blocks) || !UnpackTexture(blocks.data(), info.Width, info.Height, image.Pixels)) return false;
    image.Width = info.Width;
    image.Height = info.Height;
    return image.IsValid();
}
