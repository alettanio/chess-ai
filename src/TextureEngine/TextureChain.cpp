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
enum : uint32_t { Translucent = 1, Numbers = 2, Light = 4 };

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
    info.bNumbers = header.flags & Numbers;
    info.bLight = header.flags & Light;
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
    meta.Put(FTextureMeta{info.Width, info.Height, uint32_t(info.Levels.size()), (info.bTranslucent ? Translucent : 0) | (info.bNumbers ? Numbers : 0) | (info.bLight ? Light : 0)});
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
        info.bNumbers = meta.flags & Numbers;
        info.bLight = meta.flags & Light;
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

namespace {
/** Average of numbers. Directions get their full length again. */
std::vector<uint8_t> HalveNumbers(const std::vector<uint8_t>& in, uint32_t width, uint32_t height, bool directions, bool parallel) {
    const uint32_t w = std::max(1u, width / 2), h = std::max(1u, height / 2);
    std::vector<uint8_t> out(size_t(w) * h * 4);
    Rows(h, parallel, [&](uint32_t y) {
        const auto rows = Span(y, height, h);
        for (uint32_t x = 0; x < w; ++x) {
            const auto columns = Span(x, width, w);
            glm::vec4 sum(0);
            for (uint32_t j = 0; j < rows.count; ++j) for (uint32_t i = 0; i < columns.count; ++i) {
                const auto* p = &in[(size_t(rows.first + j) * width + columns.first + i) * 4];
                sum += glm::vec4(p[0], p[1], p[2], p[3]) * (rows.weights[j] * columns.weights[i]);
            }
            if (directions) {
                auto n = glm::vec3(sum) / 127.5f - 1.f;
                n = glm::length(n) > 1e-3f ? glm::normalize(n) : glm::vec3(0, 0, 1);
                sum = glm::vec4((n + 1.f) * 127.5f, sum.w);
            }
            for (int k = 0; k < 4; ++k) out[(size_t(y) * w + x) * 4 + size_t(k)] = uint8_t(std::clamp(sum[k] + .5f, 0.f, 255.f));
        }
    });
    return out;
}
// ---- BC6H, mode 11: two colors with 10 bits per channel and 16 steps between them ----
uint16_t ToHalf(float v) {
    v = std::clamp(v, 0.f, 65504.f);
    if (v < 6.1035e-5f) return uint16_t(v * 16777216.f + .5f);
    int exponent;
    const float m = std::frexp(v, &exponent);   // .5 to 1
    const auto bits = uint32_t((exponent + 14) * 1024 + int((m * 2 - 1) * 1024 + .5f));
    return uint16_t(std::min(bits, 0x7BFFu));
}
float FromHalf(uint32_t h) { const int e = int(h >> 10), m = int(h & 1023); return e ? std::ldexp(1 + float(m) / 1024, e - 15) : std::ldexp(float(m), -24); }
constexpr int Steps16[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
/** The numbers are half floats scaled by 64/31, as the decoder of the card expects them. */
int Unquantize(int v) { return v == 0 ? 0 : v == 1023 ? 0xFFFF : ((v << 16) + 0x8000) >> 10; }
void PackLight(const std::array<glm::ivec3, 16>& pixels, uint8_t* out) {
    glm::ivec3 low(0xFFFF), high(0);
    glm::dvec3 mean(0);
    for (const auto& p : pixels) { low = glm::min(low, p); high = glm::max(high, p); mean += glm::dvec3(p) / 16.; }
    // Along the direction in which the colors differ most.
    glm::dvec3 axis(high - low);
    for (int turn = 0; turn < 3; ++turn) { glm::dvec3 next(0); for (const auto& p : pixels) { const auto d = glm::dvec3(p) - mean; next += d * glm::dot(d, axis); } if (glm::length(next) > 0) axis = glm::normalize(next); }
    double from = 1e30, to = -1e30;
    if (glm::length(axis) > 0) { axis = glm::normalize(axis); for (const auto& p : pixels) { const double t = glm::dot(glm::dvec3(p) - mean, axis); from = std::min(from, t); to = std::max(to, t); } } else from = to = 0;
    const auto quantize = [](glm::dvec3 v) { return glm::ivec3(glm::clamp(glm::round(v / 65535. * 1023.), glm::dvec3(0), glm::dvec3(1023))); };
    glm::ivec3 a = quantize(mean + axis * from), b = quantize(mean + axis * to);
    std::array<int, 16> index{};
    const auto choose = [&] {
        const glm::ivec3 x(Unquantize(a.x), Unquantize(a.y), Unquantize(a.z)), y(Unquantize(b.x), Unquantize(b.y), Unquantize(b.z));
        for (size_t i = 0; i < 16; ++i) {
            double best = 1e30;
            for (int s = 0; s < 16; ++s) { const auto d = glm::dvec3((x * (64 - Steps16[s]) + y * Steps16[s] + 32) >> 6) - glm::dvec3(pixels[i]); if (const double e = glm::dot(d, d); e < best) { best = e; index[i] = s; } }
        }
    };
    choose();
    // The first index has one bit less, so it has to be in the lower half.
    if (index[0] >= 8) { std::swap(a, b); for (auto& i : index) i = 15 - i; }
    uint64_t bits[2]{};
    int at = 0;
    const auto put = [&](uint32_t value, int count) { for (int i = 0; i < count; ++i, ++at) if (value >> i & 1) bits[at / 64] |= 1ull << (at % 64); };
    put(3, 5);
    for (int k = 0; k < 3; ++k) put(uint32_t(a[k]), 10);
    for (int k = 0; k < 3; ++k) put(uint32_t(b[k]), 10);
    for (size_t i = 0; i < 16; ++i) put(uint32_t(index[i]), i ? 4 : 3);
    std::memcpy(out, bits, 16);
}
}
bool UnpackLight(const uint8_t* blocks, uint32_t width, uint32_t height, std::vector<float>& rgb) {
    rgb.assign(size_t(width) * height * 3, 0);
    for (uint32_t by = 0; by < (height + 3) / 4; ++by) for (uint32_t bx = 0; bx < (width + 3) / 4; ++bx) {
        uint64_t bits[2];
        std::memcpy(bits, blocks + (size_t(by) * ((width + 3) / 4) + bx) * 16, 16);
        int at = 0;
        const auto take = [&](int count) { uint32_t v = 0; for (int i = 0; i < count; ++i, ++at) v |= uint32_t(bits[at / 64] >> (at % 64) & 1) << i; return int(v); };
        if (take(5) != 3) return false;
        int a[3], b[3];
        for (int& v : a) v = Unquantize(take(10));
        for (int& v : b) v = Unquantize(take(10));
        for (uint32_t i = 0; i < 16; ++i) {
            const int s = Steps16[take(i ? 4 : 3)];
            const uint32_t x = bx * 4 + i % 4, y = by * 4 + i / 4;
            if (x < width && y < height) for (int k = 0; k < 3; ++k) rgb[(size_t(y) * width + x) * 3 + size_t(k)] = FromHalf(uint32_t(((a[k] * (64 - s) + b[k] * s + 32) >> 6) * 31 >> 6));
        }
    }
    return true;
}
std::vector<uint8_t> BuildLightFile(const float* rgb, uint32_t width, uint32_t height, bool parallel) {
    if (!rgb || !width || !height || width > MaxSize || height > MaxSize) return {};
    FTextureInfo info;
    info.Width = width;
    info.Height = height;
    Place(info, TextureLevelCount(width, height));
    const FFileHeader header{Magic, CurrentVersion, width, height, uint32_t(info.Levels.size()), Light};
    std::vector<uint8_t> file(size_t(info.Levels[0].Offset + info.Levels[0].Bytes));
    std::memcpy(file.data(), &header, sizeof header);
    std::vector<glm::vec3> image(size_t(width) * height);
    for (size_t i = 0; i < image.size(); ++i) for (int k = 0; k < 3; ++k) { const float v = rgb[i * 3 + size_t(k)]; image[i][k] = std::isfinite(v) ? std::clamp(v, 0.f, 65000.f) : 0.f; }
    for (const auto& level : info.Levels) {
        if (&level != &info.Levels[0]) {
            const uint32_t from = std::max(1u, (&level - 1)->Width), rowsFrom = (&level - 1)->Height;
            std::vector<glm::vec3> next(size_t(level.Width) * level.Height);
            Rows(level.Height, parallel, [&](uint32_t y) {
                const auto rows = Span(y, rowsFrom, level.Height);
                for (uint32_t x = 0; x < level.Width; ++x) {
                    const auto columns = Span(x, from, level.Width);
                    glm::vec3 sum(0);
                    for (uint32_t j = 0; j < rows.count; ++j) for (uint32_t i = 0; i < columns.count; ++i) sum += image[size_t(rows.first + j) * from + columns.first + i] * (rows.weights[j] * columns.weights[i]);
                    next[size_t(y) * level.Width + x] = sum;
                }
            });
            image.swap(next);
        }
        const uint32_t columns = (level.Width + 3) / 4;
        Rows((level.Height + 3) / 4, parallel, [&](uint32_t by) {
            for (uint32_t bx = 0; bx < columns; ++bx) {
                std::array<glm::ivec3, 16> pixels;
                for (uint32_t i = 0; i < 16; ++i) {
                    const auto& p = image[size_t(std::min(by * 4 + i / 4, level.Height - 1)) * level.Width + std::min(bx * 4 + i % 4, level.Width - 1)];
                    for (int k = 0; k < 3; ++k) pixels[i][k] = std::min((int(ToHalf(p[k])) * 64 + 30) / 31, 0xFFFF);
                }
                PackLight(pixels, file.data() + level.Offset + (size_t(by) * columns + bx) * 16);
            }
        });
    }
    return file;
}

std::vector<uint8_t> BuildTextureFile(const uint8_t* rgba, uint32_t width, uint32_t height, const uint8_t* firstLevel, bool parallel, ETextureUse use) {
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
    if (use != ETextureUse::Color) {
        reinterpret_cast<FFileHeader*>(file.data())->flags |= Numbers;
        std::vector<uint8_t> image(rgba, rgba + size_t(width) * height * 4);
        for (size_t i = 1; i < info.Levels.size(); ++i) {
            image = HalveNumbers(image, info.Levels[i - 1].Width, info.Levels[i - 1].Height, use == ETextureUse::Normal, parallel);
            Bc7Wrapper::CompressToBC7(image.data(), int(info.Levels[i].Width), int(info.Levels[i].Height), file.data() + info.Levels[i].Offset, parallel);
        }
        return file;
    }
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
