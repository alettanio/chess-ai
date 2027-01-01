#include "Slate/Icons.hpp"
#include "Slate/Painter.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/FileWatcher.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
// Only this file of the module decodes pictures. TextureEngine has its own copy.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
namespace fs = std::filesystem;

namespace BPP::Slate {
namespace {
constexpr int ExactSizes = 48, LargestCopy = 256, Gap = 1;
struct FCell { int x = 0, y = 0, size = 0; };
struct FPicture {
    int width = 0, height = 0;          ///< Zero when the file is missing or damaged.
    std::vector<uint8_t> pixels;
    std::map<int, FCell> copies;        ///< By size in pixels.
};
}
struct FIconAtlas::Data {
    std::string folder = "Engine/assets/icons";
    std::unordered_map<std::string, FPicture> pictures;
    std::vector<uint32_t> pixels = std::vector<uint32_t>(size_t(Size) * Size);
    int x = Gap, y = Gap, row = 0;
    bool upload = false, full = false, retried = false, changed = false;
    uint64_t revision = 1;
    std::unique_ptr<FFileWatcher> watcher;

    void Clear() {
        for (auto& [name, picture] : pictures) picture.copies.clear();
        std::fill(pixels.begin(), pixels.end(), 0u);
        x = y = Gap;
        row = 0;
        full = false;
    }
    FPicture& Load(const std::string& name) {
        const auto [it, added] = pictures.try_emplace(name);
        auto& picture = it->second;
        if (!added) return picture;
        const auto path = fs::u8path(folder + "/" + name + ".png");
        std::ifstream file(path, std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        int width = 0, height = 0, channels = 0;
        const auto* source = reinterpret_cast<const stbi_uc*>(bytes.data());
        const bool usable = !bytes.empty() && stbi_info_from_memory(source, int(bytes.size()), &width, &height, &channels) && width <= 4096 && height <= 4096;
        if (auto* decoded = usable ? stbi_load_from_memory(source, int(bytes.size()), &width, &height, &channels, 4) : nullptr) {
            picture.width = width;
            picture.height = height;
            picture.pixels.assign(decoded, decoded + size_t(width) * size_t(height) * 4);
            stbi_image_free(decoded);
        } else LOG_WARN("Icon \"" + name + "\" " + (bytes.empty() ? "is missing. Expected file: " : "is damaged or too large: ") + path.generic_u8string(), true);
        return picture;
    }
    /** Average of the source pixels below every pixel of the copy. Pictures that are not square are centered. */
    void Resample(const FPicture& picture, const FCell& cell) {
        const double step = double(std::max(picture.width, picture.height)) / cell.size;
        const double left = (picture.width - step * cell.size) / 2, top = (picture.height - step * cell.size) / 2;
        double average[3] = {}, total = 0;
        std::vector<double> sums(size_t(cell.size) * size_t(cell.size) * 4);
        for (int py = 0; py < cell.size; ++py) for (int px = 0; px < cell.size; ++px) {
            const double x0 = left + px * step, x1 = x0 + step, y0 = top + py * step, y1 = y0 + step;
            auto* sum = &sums[(size_t(py) * size_t(cell.size) + size_t(px)) * 4];
            for (int v = std::max(0, int(std::floor(y0))); v < std::min(picture.height, int(std::ceil(y1 - 1e-9))); ++v)
                for (int u = std::max(0, int(std::floor(x0))); u < std::min(picture.width, int(std::ceil(x1 - 1e-9))); ++u) {
                    const auto* p = &picture.pixels[(size_t(v) * size_t(picture.width) + size_t(u)) * 4];
                    const double weight = (std::min(x1, u + 1.0) - std::max(x0, double(u))) * (std::min(y1, v + 1.0) - std::max(y0, double(v))) * p[3];
                    for (int c = 0; c < 3; ++c) sum[c] += weight * p[c];
                    sum[3] += weight;
                }
            for (int c = 0; c < 3; ++c) average[c] += sum[c];
            total += sum[3];
        }
        // Empty pixels get the average color, so filtering never mixes in a dark edge.
        uint32_t empty = 0x00FFFFFF;
        if (total > 0) { empty = 0; for (int c = 0; c < 3; ++c) empty |= uint32_t(std::lround(average[c] / total)) << (8 * c); }
        for (int py = -Gap; py < cell.size + Gap; ++py) for (int px = -Gap; px < cell.size + Gap; ++px) {
            uint32_t value = empty;
            if (px >= 0 && py >= 0 && px < cell.size && py < cell.size) {
                const auto* sum = &sums[(size_t(py) * size_t(cell.size) + size_t(px)) * 4];
                if (const auto alpha = uint32_t(std::lround(std::min(255.0, sum[3] / (step * step)))); alpha) {
                    value = alpha << 24;
                    for (int c = 0; c < 3; ++c) value |= uint32_t(std::lround(std::min(255.0, sum[c] / sum[3]))) << (8 * c);
                }
            }
            pixels[size_t(cell.y + py) * Size + size_t(cell.x + px)] = value;
        }
    }
    const FCell* Copy(FPicture& picture, int size) {
        if (const auto it = picture.copies.find(size); it != picture.copies.end()) return &it->second;
        if (x + size + Gap > Size) { x = Gap; y += row + 2 * Gap; row = 0; }
        if (y + size + Gap > Size) {
            // The next painting starts with an empty texture. Until then the closest copy is shown.
            if (!full && !retried) RequestRepaint();
            full = true;
            const auto larger = picture.copies.lower_bound(size);
            return larger != picture.copies.end() ? &larger->second : picture.copies.empty() ? nullptr : &picture.copies.rbegin()->second;
        }
        const FCell cell{x, y, size};
        x += size + 2 * Gap;
        row = std::max(row, size);
        Resample(picture, cell);
        upload = true;
        return &(picture.copies[size] = cell);
    }
};

// Lives until the process ends, because the watcher must not wait for Windows while DLLs are unloaded.
FIconAtlas& FIconAtlas::Get() { static auto* atlas = new FIconAtlas; return *atlas; }
FIconAtlas::FIconAtlas() : data(new Data) {}

void FIconAtlas::SetFolder(const std::string& folder) {
    data->folder = folder;
    data->watcher.reset();
    Reload();
}
const std::string& FIconAtlas::Folder() const { return data->folder; }
bool FIconAtlas::Has(const std::string& name) { return !name.empty() && data->Load(name).width > 0; }
std::vector<std::string> FIconAtlas::Names() const {
    std::vector<std::string> names;
    std::error_code error;
    for (fs::directory_iterator it(fs::u8path(data->folder), error), end; !error && it != end; it.increment(error))
        if (it->path().extension() == ".png") names.push_back(it->path().stem().u8string());
    std::sort(names.begin(), names.end());
    return names;
}
bool FIconAtlas::Find(const std::string& name, int size, FRect& area) {
    area = {};
    if (!Has(name) || size <= 0) return false;
    auto& picture = data->Load(name);
    // Large icons share a few copies. An enlarged picture would not become sharper.
    if (size > ExactSizes) size = std::min({(size + 7) / 8 * 8, LargestCopy, std::max(ExactSizes, std::max(picture.width, picture.height))});
    if (const auto* cell = data->Copy(picture, size)) area = {float(cell->x) / Size, float(cell->y) / Size, float(cell->size) / Size, float(cell->size) / Size};
    return true;
}
void FIconAtlas::Reload() {
    data->pictures.clear();
    data->Clear();
    ++data->revision;
}
uint64_t FIconAtlas::Refresh() {
    if (!data->watcher) data->watcher = std::make_unique<FFileWatcher>(data->folder, [this](const std::string& path) {
        const auto* enabled = FConsole::Get().Find("app.HotReload");
        if (path.size() > 4 && path.compare(path.size() - 4, 4, ".png") == 0 && (!enabled || enabled->Value().AsBool())) data->changed = true;
    });
    data->watcher->Poll();
    if (data->changed) { data->changed = false; Reload(); }
    return data->revision;
}
const uint32_t* FIconAtlas::Pixels() const { return data->pixels.data(); }
bool FIconAtlas::ConsumeUpload() { return std::exchange(data->upload, false); }
glm::vec4 FIconAtlas::Sample(float u, float v) const {
    const float x = std::clamp(u * Size - .5f, 0.f, float(Size - 1)), y = std::clamp(v * Size - .5f, 0.f, float(Size - 1));
    const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, Size - 1), y1 = std::min(y0 + 1, Size - 1);
    const auto at = [&](int px, int py) { return glm::unpackUnorm4x8(data->pixels[size_t(py) * Size + size_t(px)]); };
    const auto color = glm::mix(glm::mix(at(x0, y0), at(x1, y0), x - float(x0)), glm::mix(at(x0, y1), at(x1, y1), x - float(x0)), y - float(y0));
    return {glm::pow(glm::vec3(color), glm::vec3(2.2f)), color.a};
}
void FIconAtlas::BeginPaint() {
    // When one picture of the interface needs more than the whole texture, clearing again would not help.
    data->retried = data->full;
    if (data->full) data->Clear();
}

// ---- Painter ---------------------------------------------------------------
void FPainter::Icon(FRect r, const std::string& name, glm::vec4 color) {
    if (pixelScale != 1) {
        const auto from = Position();
        const float scale = std::exchange(pixelScale, 1.f);
        Icon({r.X * scale, r.Y * scale, r.Width * scale, r.Height * scale}, name, color);
        pixelScale = scale;
        Transform(from, {0, 0}, glm::vec2(1 / scale));
        return;
    }
    const int size = int(std::min(r.Width, r.Height) + .5f);
    if (name.empty() || size <= 0 || color.a * opacity <= .001f) return;
    const float x = std::round(r.X + (r.Width - float(size)) * .5f), y = std::round(r.Y + (r.Height - float(size)) * .5f);
    FRect area;
    if (!FIconAtlas::Get().Find(name, size, area)) {
        // A crossed box shows where the picture is missing.
        const FRect box = Inset({x, y, float(size), float(size)}, 1, 1);
        const glm::vec4 warning{.75f, .07f, .35f, color.a};
        Outline(box, 1, 1, warning);
        Line({box.X + 2, box.Y + 2}, {box.X + box.Width - 2, box.Y + box.Height - 2}, 1, warning);
        Line({box.X + box.Width - 2, box.Y + 2}, {box.X + 2, box.Y + box.Height - 2}, 1, warning);
        return;
    }
    if (area.Width <= 0 || !Reserve(4)) return;
    color.a *= opacity;
    const auto base = uint16_t(vertices.size());
    const auto corner = [&](float px, float py) {
        // Coordinates from -2 to -1 select the icon texture in shader_hud.frag.
        vertices.push_back({{x + px * float(size), y + py * float(size)}, PackHalf2x16Bits({-1 - area.X - px * area.Width, area.Y + py * area.Height}), color});
    };
    corner(0, 0); corner(1, 0); corner(1, 1); corner(0, 1);
    for (const int k : {0, 1, 2, 0, 2, 3}) indices.push_back(uint16_t(base + k));
}
}
