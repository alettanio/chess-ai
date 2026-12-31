#include "TextureEngine/TextureChain.hpp"
#include "TextureEngine/BC7/BC7.hpp"
#include "Core/Assets/Package.hpp"
#include "Core/Core.h"
#include <filesystem>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>

namespace {
constexpr uint32_t Magic = 0x4D374342;      // "BC7M". No image has this width, so old files are recognized.
constexpr uint32_t CurrentVersion = 2, MaxSize = 16384;
struct FFileHeader { uint32_t magic, version, width, height, levels, flags; };
enum : uint32_t { Translucent = 1 };

uint64_t LevelBytes(uint32_t width, uint32_t height) { return uint64_t((width + 3) / 4) * ((height + 3) / 4) * 16; }
/** Offsets of all levels. The smallest one follows the header. */
void Place(FTextureInfo& info, uint32_t count) {
    info.Levels.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        auto& level = info.Levels[i];
        level.Width = std::max(1u, info.Width >> i);
        level.Height = std::max(1u, info.Height >> i);
        level.Bytes = LevelBytes(level.Width, level.Height);
    }
    uint64_t offset = sizeof(FFileHeader);
    for (uint32_t i = count; i--;) { info.Levels[i].Offset = offset; offset += info.Levels[i].Bytes; }
}

// Light instead of sRGB numbers, multiplied by the opacity. 16 bits are enough for every step of an 8-bit image.
struct FLight { uint32_t width = 0, height = 0; std::vector<std::array<uint16_t, 4>> pixels; };
struct FTables {
    std::array<float, 256> light;
    std::array<uint8_t, 4096 * 4> color;
    FTables() {
        for (int i = 0; i < 256; ++i) { const float v = i / 255.f; light[size_t(i)] = v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f); }
        for (size_t i = 0; i < color.size(); ++i) {
            // The index is the square root of the light, which keeps dark colors apart.
            const float root = float(i) / float(color.size() - 1), v = root * root;
            color[i] = uint8_t((v <= .0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - .055f) * 255 + .5f);
        }
    }
    uint8_t Color(float v) const { return color[size_t(std::sqrt(std::clamp(v, 0.f, 1.f)) * float(color.size() - 1) + .5f)]; }
};
const FTables& Tables() { static const FTables tables; return tables; }

/** Pixels of the source that are covered by one pixel of the result. Two of them, or three for odd sizes. */
struct FSpan { uint32_t first = 0, count = 0; float weights[3]{}; };
FSpan Span(uint32_t target, uint32_t from, uint32_t to) {
    FSpan span;
    const double low = double(target) * from / to, high = double(target + 1) * from / to;
    span.first = uint32_t(low);
    for (uint32_t i = span.first; i < from && double(i) < high - 1e-9 && span.count < 3; ++i)
        span.weights[span.count++] = float((std::min(high, double(i) + 1) - std::max(low, double(i))) / (high - low));
    return span;
}
template<class F> void Rows(uint32_t count, bool parallel, F&& row) {
    if (parallel && count > 16) NwxFor(unsigned(count), row);
    else for (uint32_t y = 0; y < count; ++y) row(y);
}
/** Load gives the light and the opacity of a source pixel. */
template<class F> FLight Halve(uint32_t width, uint32_t height, bool parallel, F&& load) {
    FLight result;
    result.width = std::max(1u, width / 2);
    result.height = std::max(1u, height / 2);
    result.pixels.resize(size_t(result.width) * result.height);
    std::vector<FSpan> columns(result.width);
    for (uint32_t x = 0; x < result.width; ++x) columns[x] = Span(x, width, result.width);
    Rows(result.height, parallel, [&](uint32_t y) {
        const auto rows = Span(y, height, result.height);
        for (uint32_t x = 0; x < result.width; ++x) {
            glm::vec4 sum(0);
            for (uint32_t j = 0; j < rows.count; ++j) for (uint32_t i = 0; i < columns[x].count; ++i)
                sum += load(columns[x].first + i, rows.first + j) * (rows.weights[j] * columns[x].weights[i]);
            auto& target = result.pixels[size_t(y) * result.width + x];
            for (int k = 0; k < 4; ++k) target[size_t(k)] = uint16_t(std::clamp(sum[k], 0.f, 1.f) * 65535 + .5f);
        }
    });
    return result;
}
FLight Halve(const uint8_t* rgba, uint32_t width, uint32_t height, bool parallel) {
    const auto& tables = Tables();
    return Halve(width, height, parallel, [&](uint32_t x, uint32_t y) {
        const uint8_t* p = rgba + (size_t(y) * width + x) * 4;
        // Invisible pixels keep a trace of their color for places where nothing is visible.
        const float alpha = std::max(p[3] / 255.f, 1 / 4096.f);
        return glm::vec4(tables.light[p[0]] * alpha, tables.light[p[1]] * alpha, tables.light[p[2]] * alpha, p[3] / 255.f);
    });
}
FLight Halve(const FLight& image, bool parallel) {
    return Halve(image.width, image.height, parallel, [&](uint32_t x, uint32_t y) {
        const auto& p = image.pixels[size_t(y) * image.width + x];
        return glm::vec4(p[0], p[1], p[2], p[3]) / 65535.f;
    });
}
std::vector<uint8_t> ToPixels(const FLight& image, bool parallel) {
    const auto& tables = Tables();
    std::vector<uint8_t> rgba(image.pixels.size() * 4);
    Rows(image.height, parallel, [&](uint32_t y) {
        for (size_t i = size_t(y) * image.width, end = i + image.width; i < end; ++i) {
            const auto& p = image.pixels[i];
            const float alpha = std::max(p[3] / 65535.f, 1 / 4096.f);
            for (size_t k = 0; k < 3; ++k) rgba[i * 4 + k] = tables.Color(p[k] / 65535.f / alpha);
            rgba[i * 4 + 3] = uint8_t(p[3] / 257.f + .5f);
        }
    });
    return rgba;
}
}

uint32_t TextureLevelCount(uint32_t width, uint32_t height) {
    uint32_t count = 1;
    for (uint32_t size = std::max(width, height); size > 1; size /= 2) ++count;
    return count;
}

bool ParseTextureInfo(const void* data, size_t bytes, uint64_t fileBytes, FTextureInfo& info) {
    info = {};
    FFileHeader header{};
    if (bytes < 8) return false;
    std::memcpy(&header, data, std::min(bytes, sizeof header));
    if (header.magic != Magic) {
        int32_t size[2];
        std::memcpy(size, data, sizeof size);
        if (size[0] <= 0 || size[1] <= 0 || size[0] > int32_t(MaxSize) || size[1] > int32_t(MaxSize)) return false;
        info.Version = 1;
        info.Width = uint32_t(size[0]);
        info.Height = uint32_t(size[1]);
        info.bTranslucent = true;
        info.Levels = {{info.Width, info.Height, sizeof size, LevelBytes(info.Width, info.Height)}};
        return fileBytes >= sizeof size + info.Levels[0].Bytes;
    }
    if (bytes < sizeof header || header.version != CurrentVersion || !header.width || !header.height || header.width > MaxSize || header.height > MaxSize ||
        header.levels != TextureLevelCount(header.width, header.height)) return false;
    info.Version = header.version;
    info.Width = header.width;
    info.Height = header.height;
    info.bTranslucent = header.flags & Translucent;
    Place(info, header.levels);
    return fileBytes >= info.Levels[0].Offset + info.Levels[0].Bytes;
}
namespace {
/** Values of a texture in the table of a package. */
struct FTextureMeta { uint32_t width, height, levels, flags; };
}
bool AddTextureFile(BPP::FPackageWriter& package, const std::string& name, const void* data, size_t bytes) {
    FTextureInfo info;
    if (!ParseTextureInfo(data, bytes, bytes, info) || !info.IsComplete()) return false;
    BPP::FAssetRecord record;
    record.Name = name;
    record.Type = EAssetType::Texture;
    BPP::FByteWriter meta;
    meta.Put(FTextureMeta{info.Width, info.Height, uint32_t(info.Levels.size()), info.bTranslucent ? Translucent : 0});
    record.Meta = std::move(meta.Bytes);
    std::vector<std::vector<uint8_t>> chunks;
    for (const auto& level : info.Levels) { const auto* from = static_cast<const uint8_t*>(data) + level.Offset; chunks.emplace_back(from, from + level.Bytes); }
    package.Add(std::move(record), chunks);
    return true;
}
bool ReadTextureInfo(const std::string& path, FTextureInfo& info) {
    info = {};
    if (std::string file, name; BPP::SplitAssetPath(path, file, name)) {
        BPP::FPackageReader package;
        const auto* record = package.Open(file) ? package.Find(name) : nullptr;
        if (!record || record->Type != EAssetType::Texture) return false;
        BPP::FByteReader reader(record->Meta);
        const auto meta = reader.Get<FTextureMeta>();
        if (!reader.Ok || !meta.width || !meta.height || meta.width > MaxSize || meta.height > MaxSize || meta.levels != TextureLevelCount(meta.width, meta.height) || meta.levels != record->Chunks.size()) return false;
        info.Version = 3;
        info.Width = meta.width;
        info.Height = meta.height;
        info.bTranslucent = meta.flags & Translucent;
        for (uint32_t i = 0, w = meta.width, h = meta.height; i < meta.levels; ++i, w = std::max(1u, w / 2), h = std::max(1u, h / 2)) {
            info.Levels.push_back({w, h, i, LevelBytes(w, h)});
            if (record->Chunks[i].Bytes != info.Levels[i].Bytes) return false;
        }
        return true;
    }
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
    if (!file) return false;
    const auto size = uint64_t(file.tellg());
    char start[sizeof(FFileHeader)]{};
    file.seekg(0);
    file.read(start, sizeof start);
    return ParseTextureInfo(start, size_t(file.gcount()), size, info);
}
bool ReadTextureLevels(const std::string& path, const FTextureInfo& info, uint32_t first, uint32_t count, std::vector<uint8_t>& blocks) {
    blocks.clear();
    if (!count || size_t(first) + count > info.Levels.size()) return false;
    if (std::string package, name; info.Version == 3 && BPP::SplitAssetPath(path, package, name)) {
        BPP::FPackageReader reader;
        const auto* record = reader.Open(package) ? reader.Find(name) : nullptr;
        return record && record->Type == EAssetType::Texture && reader.Read(*record, first, count, blocks);
    }
    uint64_t bytes = 0;
    for (uint32_t i = 0; i < count; ++i) bytes += info.Levels[first + i].Bytes;
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file) return false;
    blocks.resize(size_t(bytes));
    // The smallest level comes first in the file, so all of them are read at once and put in order here.
    const auto& last = info.Levels[first + count - 1];
    std::vector<uint8_t> raw(size_t(count > 1 ? bytes : 0));
    file.seekg(std::streamoff(last.Offset));
    if (!file.read(reinterpret_cast<char*>(count > 1 ? raw.data() : blocks.data()), std::streamsize(bytes))) return false;
    if (count > 1) {
        size_t target = 0;
        for (uint32_t i = 0; i < count; ++i) {
            const auto& level = info.Levels[first + i];
            std::memcpy(blocks.data() + target, raw.data() + (level.Offset - last.Offset), size_t(level.Bytes));
            target += size_t(level.Bytes);
        }
    }
    return true;
}

std::vector<uint8_t> HalveImage(const uint8_t* rgba, uint32_t width, uint32_t height) { return ToPixels(Halve(rgba, width, height, true), true); }

std::vector<uint8_t> BuildTextureFile(const uint8_t* rgba, uint32_t width, uint32_t height, const uint8_t* firstLevel, bool parallel) {
    if (!rgba || !width || !height || width > MaxSize || height > MaxSize) return {};
    FTextureInfo info;
    info.Width = width;
    info.Height = height;
    Place(info, TextureLevelCount(width, height));
    FFileHeader header{Magic, CurrentVersion, width, height, uint32_t(info.Levels.size()), 0};
    // Compression changes the opacity a little, so nearly opaque counts as opaque.
    for (size_t i = 0, count = size_t(width) * height; i < count; ++i) if (rgba[i * 4 + 3] < 250) { header.flags |= Translucent; break; }
    std::vector<uint8_t> file(size_t(info.Levels[0].Offset + info.Levels[0].Bytes));
    std::memcpy(file.data(), &header, sizeof header);
    uint8_t* first = file.data() + info.Levels[0].Offset;
    if (firstLevel) std::memcpy(first, firstLevel, size_t(info.Levels[0].Bytes));
    else Bc7Wrapper::CompressToBC7(rgba, int(width), int(height), first, parallel);
    FLight image;
    for (size_t i = 1; i < info.Levels.size(); ++i) {
        image = i == 1 ? Halve(rgba, width, height, parallel) : Halve(image, parallel);
        Bc7Wrapper::CompressToBC7(ToPixels(image, parallel).data(), int(image.width), int(image.height), file.data() + info.Levels[i].Offset, parallel);
    }
    return file;
}

bool UnpackTexture(const uint8_t* blocks, uint32_t width, uint32_t height, std::vector<uint8_t>& rgba) {
    rgba.resize(size_t(width) * height * 4);
    return Bc7Wrapper::DecompressBC7(blocks, int(width), int(height), rgba.data());
}

std::vector<uint8_t> CompleteTextureFile(const void* data, size_t bytes, bool parallel) {
    FTextureInfo info;
    if (!ParseTextureInfo(data, bytes, bytes, info) || info.Version != 1) return {};
    const auto* blocks = static_cast<const uint8_t*>(data) + info.Levels[0].Offset;
    std::vector<uint8_t> rgba(size_t(info.Width) * info.Height * 4);
    if (!Bc7Wrapper::DecompressBC7(blocks, int(info.Width), int(info.Height), rgba.data(), parallel)) return {};
    return BuildTextureFile(rgba.data(), info.Width, info.Height, blocks, parallel);
}
