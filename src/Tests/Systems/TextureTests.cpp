// Texture files: smaller levels, their colors and opacity, both file formats and the BC7 decoder. No GPU is needed.
#include "Check.hpp"
#include "Core/Core.h"
#include "Core/Assets/Package.hpp"
#include "TextureEngine/TextureChain.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <random>
namespace fs = std::filesystem;

namespace {
using FPixels = std::vector<uint8_t>;
FPixels Picture(uint32_t width, uint32_t height, bool holes) {
    FPixels rgba(size_t(width) * height * 4);
    for (uint32_t y = 0; y < height; ++y) for (uint32_t x = 0; x < width; ++x) {
        auto* p = &rgba[(size_t(y) * width + x) * 4];
        const float u = float(x) / float(width), v = float(y) / float(height);
        p[0] = uint8_t(127 + 120 * std::sin(u * 9));
        p[1] = uint8_t(255 * v);
        p[2] = uint8_t(127 + 120 * std::cos(v * 7 + u * 3));
        p[3] = holes ? uint8_t(255 * std::clamp(.5f + std::sin(u * 12) * std::cos(v * 12), 0.f, 1.f)) : 255;
    }
    return rgba;
}
double Error(const FPixels& a, const FPixels& b, int channels = 4) {
    double sum = 0;
    size_t count = 0;
    for (size_t i = 0; i < a.size(); ++i) if (int(i % 4) < channels) { const double d = double(a[i]) - b[i]; sum += d * d; ++count; }
    return std::sqrt(sum / double(std::max<size_t>(1, count)));
}
FPixels Level(const FPixels& file, uint32_t level, FTextureInfo& info) {
    FPixels rgba;
    CHECK(ParseTextureInfo(file.data(), file.size(), file.size(), info));
    if (level < info.Levels.size()) CHECK(UnpackTexture(file.data() + info.Levels[level].Offset, info.Levels[level].Width, info.Levels[level].Height, rgba));
    return rgba;
}
FPixels OldFormat(const FPixels& file, const FTextureInfo& info) {
    const int32_t size[2]{int32_t(info.Width), int32_t(info.Height)};
    FPixels old(8);
    std::memcpy(old.data(), size, 8);
    const auto begin = file.begin() + ptrdiff_t(info.Levels[0].Offset);
    old.insert(old.end(), begin, begin + ptrdiff_t(info.Levels[0].Bytes));
    return old;
}

void Colors() {
    // Half black and half white is half of the light, which is 188 in sRGB and not 128.
    FPixels stripes(16 * 16 * 4, 255);
    for (size_t i = 0; i < 256; ++i) if (i % 2) stripes[i * 4] = stripes[i * 4 + 1] = stripes[i * 4 + 2] = 0;
    const auto gray = HalveImage(stripes.data(), 16, 16);
    CHECK(gray.size() == 8 * 8 * 4);
    CHECK_NEAR(gray[0], 188, 1);
    CHECK(gray[3] == 255);
    // Equal pixels keep their value exactly.
    bool same = true;
    for (int value = 0; value < 256; ++value) {
        FPixels flat(4 * 4 * 4, uint8_t(value));
        for (size_t i = 3; i < flat.size(); i += 4) flat[i] = 255;
        const auto half = HalveImage(flat.data(), 4, 4);
        for (size_t i = 0; i < half.size(); ++i) same &= half[i] == flat[i];
    }
    CHECK(same);
    // Green that cannot be seen does not stain red pixels beside it.
    FPixels leaf(8 * 8 * 4);
    for (size_t i = 0; i < 64; ++i) { const bool solid = i % 2; leaf[i * 4] = solid ? 255 : 0; leaf[i * 4 + 1] = solid ? 0 : 255; leaf[i * 4 + 3] = solid ? 255 : 0; }
    const auto edge = HalveImage(leaf.data(), 8, 8);
    CHECK(edge[0] >= 254 && edge[1] <= 4);
    CHECK_NEAR(edge[3], 128, 1);
    // Odd sizes: all three pixels count.
    FPixels three(3 * 4, 255);
    three[8] = three[9] = three[10] = 0;
    const auto one = HalveImage(three.data(), 3, 1);
    CHECK(one.size() == 4);
    CHECK_NEAR(one[0], 213, 2);     // two thirds of the light
}
void Chains() {
    CHECK(TextureLevelCount(1, 1) == 1 && TextureLevelCount(1024, 16) == 11 && TextureLevelCount(300, 200) == 9);
    for (const auto& [width, height, holes] : {std::tuple{256u, 128u, false}, std::tuple{100u, 60u, true}, std::tuple{4u, 4u, false}, std::tuple{1u, 7u, false}}) {
        const auto rgba = Picture(width, height, holes);
        const auto file = BuildTextureFile(rgba.data(), width, height);
        FTextureInfo info;
        auto expected = rgba;
        double worst = 0;
        uint32_t w = width, h = height;
        for (uint32_t i = 0; i < TextureLevelCount(width, height); ++i) {
            const auto level = Level(file, i, info);
            CHECK(info.Levels[i].Width == w && info.Levels[i].Height == h && level.size() == expected.size());
            // Tiny levels contain the whole picture in one block, which costs quality.
            if (w >= 64 && h >= 32 && !holes) worst = std::max(worst, Error(level, expected, 3));
            expected = HalveImage(expected.data(), w, h);
            w = std::max(1u, w / 2);
            h = std::max(1u, h / 2);
        }
        CHECK(info.Version == 2 && info.IsComplete() && info.bTranslucent == holes && info.Width == width && info.Height == height);
        CHECK(worst < 5);
        // Threads change nothing.
        CHECK(BuildTextureFile(rgba.data(), width, height, nullptr, false) == file);
        // One third more than the first level, plus whole blocks for tiny levels.
        CHECK(file.size() <= info.Levels[0].Bytes * 4 / 3 + 16 * 16 + 64);
    }
    CHECK(BuildTextureFile(nullptr, 4, 4).empty());
}
void Decoder() {
    // The compressor uses modes 1, 5, 6 and 7. Noise and gradients with opacity need all of them.
    std::mt19937 random(5);
    for (const bool holes : {false, true}) {
        const auto rgba = Picture(256, 256, holes);
        const auto file = BuildTextureFile(rgba.data(), 256, 256);
        FTextureInfo info;
        const double error = Error(Level(file, 0, info), rgba);
        std::cout << "  BC7 error of a smooth picture" << (holes ? " with opacity: " : ": ") << error << "\n";
        CHECK(error < 2.5);
        bool modes[9]{};
        for (uint64_t b = 0; b < info.Levels[0].Bytes; b += 16) { int mode = 0; while (mode < 8 && !(file[size_t(info.Levels[0].Offset + b)] >> mode & 1)) ++mode; modes[mode] = true; }
        CHECK(!modes[8] && (holes ? modes[5] || modes[7] : modes[1] || modes[6]));
    }
    // Any bits except a zero first byte are a valid block. Damaged data must not crash.
    FPixels blocks(4096 * 16), rgba;
    for (auto& b : blocks) b = uint8_t(random());
    UnpackTexture(blocks.data(), 256, 256, rgba);
    std::fill(blocks.begin(), blocks.end(), uint8_t(0));
    CHECK(!UnpackTexture(blocks.data(), 256, 256, rgba));
}
void Formats() {
    fs::create_directories("build/texture-test");
    const auto rgba = Picture(200, 120, false);
    const auto file = BuildTextureFile(rgba.data(), 200, 120);
    FTextureInfo info, old;
    CHECK(ParseTextureInfo(file.data(), file.size(), file.size(), info));
    // The smallest level comes first, so the beginning of the file is enough for a small picture.
    CHECK(info.Levels.back().Offset < 64 && info.Levels[0].Offset + info.Levels[0].Bytes == file.size());
    const std::string path = "build/texture-test/new.bc7", oldPath = "build/texture-test/old.bc7";
    CHECK(NwxWriteFile(path, file.data(), file.size()));
    FTextureInfo read;
    CHECK(ReadTextureInfo(path, read) && read.Levels.size() == info.Levels.size());
    FPixels blocks;
    CHECK(ReadTextureLevels(path, read, 2, 3, blocks) && blocks.size() == info.Levels[2].Bytes + info.Levels[3].Bytes + info.Levels[4].Bytes);
    CHECK(!std::memcmp(blocks.data(), file.data() + info.Levels[2].Offset, size_t(info.Levels[2].Bytes)));
    CHECK(!std::memcmp(blocks.data() + info.Levels[2].Bytes, file.data() + info.Levels[3].Offset, size_t(info.Levels[3].Bytes)));
    CHECK(!ReadTextureLevels(path, read, 7, 9, blocks) && !ReadTextureLevels("build/texture-test/none.bc7", read, 0, 1, blocks));
    // Files of earlier versions: one level, which is kept bit by bit when the others are created.
    const auto before = OldFormat(file, info);
    CHECK(NwxWriteFile(oldPath, before.data(), before.size()));
    CHECK(ReadTextureInfo(oldPath, old) && old.Version == 1 && old.Levels.size() == 1 && !old.IsComplete() && old.Width == 200 && old.bTranslucent);
    const auto complete = CompleteTextureFile(before.data(), before.size());
    CHECK(complete.size() == file.size());
    FTextureInfo completed;
    CHECK(ParseTextureInfo(complete.data(), complete.size(), complete.size(), completed) && completed.IsComplete() && !completed.bTranslucent);
    CHECK(!std::memcmp(complete.data() + completed.Levels[0].Offset, file.data() + info.Levels[0].Offset, size_t(info.Levels[0].Bytes)));
    FTextureInfo ignored;
    CHECK(Error(Level(complete, 2, ignored), Level(file, 2, ignored)) < 4);
    std::cout << "  level 2 from compressed and from original pixels differs by " << Error(Level(complete, 2, ignored), Level(file, 2, ignored)) << "\n";
    CHECK(CompleteTextureFile(file.data(), file.size()).empty());
    // Damaged files are refused.
    CHECK(!ParseTextureInfo(file.data(), 10, file.size(), ignored) && !ParseTextureInfo(file.data(), file.size(), file.size() - 1, ignored));
    CHECK(!ParseTextureInfo(before.data(), before.size(), before.size() - 1, ignored) && !ParseTextureInfo("abc", 3, 3, ignored));
    auto wrong = file;
    wrong[16] = 40;
    CHECK(!ParseTextureInfo(wrong.data(), wrong.size(), wrong.size(), ignored));
    fs::remove_all("build/texture-test");
}
void Import() {
    // The file of an imported picture contains all levels.
    if (!fs::exists("huj.png")) return;
    fs::create_directories("build/texture-test");
    CHECK([&] { FImage image; BPP::FPackageWriter package; return LoadImageFile("huj.png", image) && AddTexture(package, "huj", image) && package.Save("build/texture-test/huj.bppasset"); }());
    FTextureInfo info;
    CHECK(ReadTextureInfo("build/texture-test/huj.bppasset", info) && info.Version == 3 && info.IsComplete());
    fs::remove_all("build/texture-test");
}
void Speed() {
    const auto rgba = Picture(2048, 2048, false);
    NwxSetWorkers(std::min(4u, NwxWorkerLimit()));
    FPixels file;
    const double all = Milliseconds([&] { file = BuildTextureFile(rgba.data(), 2048, 2048); });
    FTextureInfo info;
    CHECK(ParseTextureInfo(file.data(), file.size(), file.size(), info));
    const auto old = OldFormat(file, info);
    const double later = Milliseconds([&] { CHECK(!CompleteTextureFile(old.data(), old.size(), false).empty()); });
    std::cout << "  2048x2048: compressed with all levels in " << all << " ms on " << NwxWorkers() << " workers, levels for an old file in " << later << " ms on one thread\n";
    NwxSetWorkers(0);
}
}
int main() {
    std::cout << std::unitbuf;
    Colors();
    Chains();
    Decoder();
    Formats();
    Import();
    Speed();
    return Finish("Textures");
}
