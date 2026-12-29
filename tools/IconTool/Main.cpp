/*
 * build_icons: draws every Engine/assets/icons/source/NAME.svg to Engine/assets/icons/NAME.png.
 * PNG files without a vector file belong to the user and are never touched.
 *
 *   build_icons                         write the PNG files that changed
 *   build_icons --sheet FILE [ZOOM]     also write a picture with all icons in the sizes of the interface
 */
#include "Common/Files.hpp"
#include "IconTool/Svg.hpp"
#include <iostream>
namespace fs = std::filesystem;
using namespace icons;

namespace {
constexpr int MasterSize = 96;

/** Average of the covered area, as in the engine. */
FPicture Resize(const FPicture& source, int size) {
    FPicture out(size, size);
    const double step = double(source.Width) / size;
    for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
        double sum[4] = {};
        for (int v = int(y * step); v < std::min(source.Height, int(std::ceil((y + 1) * step - 1e-9))); ++v) for (int u = int(x * step); u < std::min(source.Width, int(std::ceil((x + 1) * step - 1e-9))); ++u) {
            const double weight = (std::min((x + 1) * step, u + 1.0) - std::max(x * step, double(u))) * (std::min((y + 1) * step, v + 1.0) - std::max(y * step, double(v)));
            const auto* p = source.At(u, v);
            for (int i = 0; i < 3; ++i) sum[i] += weight * p[i] * p[3] / 255;
            sum[3] += weight * p[3];
        }
        for (int i = 0; i < 3; ++i) out.At(x, y)[i] = uint8_t(std::lround(sum[3] > 0 ? std::min(255.0, sum[i] * 255 / sum[3]) : 255));
        out.At(x, y)[3] = uint8_t(std::lround(sum[3] / step / step));
    }
    return out;
}
FPicture Sheet(const std::vector<FPicture>& all, const std::vector<int>& sizes, int zoom) {
    int cell = 12, line = 12;
    for (const int size : sizes) { cell += size * zoom + 10; line = std::max(line, size * zoom + 10); }
    const int columns = std::max(1, 1500 / cell), rows = (int(all.size()) + columns - 1) / columns;
    FPicture sheet(columns * cell, rows * line);
    for (int y = 0; y < sheet.Height; ++y) for (int x = 0; x < sheet.Width; ++x) { auto* p = sheet.At(x, y); p[0] = 0x18; p[1] = 0x1C; p[2] = 0x24; p[3] = 255; }
    const auto linear = [](double v) { v /= 255; return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const auto display = [](double v) { return uint8_t(std::lround(255 * (v <= .0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - .055))); };
    for (size_t i = 0; i < all.size(); ++i) {
        int left = int(i) % columns * cell + 6;
        for (const int size : sizes) {
            const auto icon = Resize(all[i], size);
            const int top = int(i) / columns * line + (line - size * zoom) / 2;
            for (int y = 0; y < size * zoom; ++y) for (int x = 0; x < size * zoom; ++x) {
                const auto* from = icon.At(x / zoom, y / zoom);
                auto* to = sheet.At(left + x, top + y);
                const double tint[] = {0xD0, 0xD8, 0xE4}, alpha = from[3] / 255.0;
                for (int k = 0; k < 3; ++k) to[k] = display(linear(from[k]) * linear(tint[k]) * alpha + linear(to[k]) * (1 - alpha));
            }
            left += size * zoom + 10;
        }
    }
    return sheet;
}
}

int main(int argc, char** argv) {
    try {
        wchar_t path[32768]{};
        GetModuleFileNameW(nullptr, path, 32768);
        if (!fs::exists("Engine/assets")) fs::current_path(fs::path(path).parent_path().parent_path());
        const fs::path folder = "Engine/assets/icons";
        std::vector<fs::path> files;
        for (const auto& entry : fs::directory_iterator(folder / "source")) if (entry.path().extension() == ".svg") files.push_back(entry.path());
        std::sort(files.begin(), files.end());
        std::vector<FPicture> drawn;
        int written = 0, failed = 0;
        for (const auto& file : files) {
            std::string text;
            try {
                if (!tool::ReadText(file, text)) throw std::runtime_error("cannot be read");
                drawn.push_back(FSvg(text).Draw(MasterSize));
                written += tool::WriteIfChanged(folder / file.stem().concat(".png"), EncodePng(drawn.back()));
            } catch (const std::exception& error) { std::cerr << file.generic_string() << ": " << error.what() << '\n'; ++failed; }
        }
        if (argc > 2 && std::string(argv[1]) == "--sheet") {
            const int zoom = argc > 3 ? std::max(1, std::atoi(argv[3])) : 1;
            tool::WriteIfChanged(argv[2], EncodePng(Sheet(drawn, zoom > 1 ? std::vector<int>{16} : std::vector<int>{16, 20, 32, 64}, zoom)));
        }
        std::cout << "Icons: " << drawn.size() << " drawn, " << written << " files changed, " << failed << " failed\n";
        return failed ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << "build_icons: " << error.what() << '\n';
        return 1;
    }
}
