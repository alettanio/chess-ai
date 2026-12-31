// Quality of generated levels of detail: error, borders, seams, orientation, and the caches of prepared meshes.
#include "Check.hpp"
#include "Shapes.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Engine/Renderer/CacheFiles.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "Engine/Renderer/MeshSimplifier.hpp"
#include <algorithm>
#include <filesystem>
#include <iomanip>
using namespace BPP::Mesh;

namespace {
std::vector<FSimpleMesh> Check(const char* name, const FShape& shape, int levels, bool closed) {
    const size_t triangles = shape.indices.size() / 3;
    std::vector<FSimpleMesh> series;
    const double ms = Milliseconds([&] { series = SimplifySeries(shape.vertices, shape.indices, Halves(triangles, levels), .3f); });
    std::cout << "  " << std::left << std::setw(10) << name << std::right << std::setw(6) << triangles << " triangles, " << shape.vertices.size() << " vertices, " << std::setprecision(3) << ms << " ms:";
    size_t before = shape.vertices.size();
    for (const auto& level : series) {
        std::cout << "  " << level.indices.size() / 3 << "/" << level.vertices.size() << " (" << level.error << ")";
        CHECK(level.vertices.size() < before * 9 / 10);
        before = level.vertices.size();
        int degenerate, turned;
        Triangles(level, degenerate, turned);
        CHECK(degenerate == 0 && turned == 0);
        // Measured with all points, while the level itself used a part of them.
        const float distance = std::max(SurfaceDistance(shape.vertices, shape.indices, level.vertices, level.indices, 200000), SurfaceDistance(level.vertices, level.indices, shape.vertices, shape.indices, 200000));
        CHECK(distance <= level.error * 1.2f + 1e-5f);
        const int open = OpenEdges(level);
        CHECK(closed ? open == 0 : open > 0);
    }
    std::cout << "\n";
    CHECK(series.size() == size_t(levels));
    return series;
}
void Quality() {
    const auto torus = Torus(64, 128);
    const auto series = Check("torus", torus, 6, true);
    // Texture coordinates still belong to the position. The angle around the axis is exactly u.
    for (size_t i = 0; i < 3 && i < series.size(); ++i) {
        float worst = 0;
        for (const auto& v : series[i].vertices) {
            const float u = std::atan2(v.pos.z, v.pos.x) / (2 * pi);
            worst = std::max(worst, std::abs(std::remainder(Uv(v).x - u, 1.f)));
        }
        CHECK(worst < .02f);
    }
    // New vertices in the best places are worth it: the old method reaches a larger distance with as many triangles.
    float reported = 0;
    const auto old = Simplify(torus.vertices, torus.indices, series[2].indices.size(), 1, &reported);
    const float before = std::max(SurfaceDistance(torus.vertices, torus.indices, torus.vertices, old, 200000), SurfaceDistance(torus.vertices, old, torus.vertices, torus.indices, 200000));
    std::cout << "  torus with " << series[2].indices.size() / 3 << " triangles: distance " << series[2].error << ", with existing vertices " << before << " (" << old.size() / 3 << ")\n";
    CHECK(series[2].error < before);

    const auto cube = HardCube(16);
    const auto sides = Check("hard cube", cube, 6, true);
    // Everything is flat, so the shape stays exact and every normal stays the normal of its side.
    CHECK(!sides.empty() && sides.back().error < 1e-3f && sides.back().indices.size() / 3 <= 48);
    for (const auto& level : sides) {
        bool sharp = true;
        for (const auto& v : level.vertices) { const auto n = glm::abs(Normal(v)); sharp &= std::max({n.x, n.y, n.z}) > .995f; }
        CHECK(sharp);
    }
    const auto hills = Hills(80);
    float length = 0;
    FSimpleMesh whole{hills.vertices, hills.indices, 0};
    OpenEdges(whole, &length);
    for (const auto& level : Check("hills", hills, 6, false)) {
        float now = 0;
        OpenEdges(level, &now);
        CHECK_NEAR(now, length, length * .03f);
        for (int side = 0; side < 4; ++side) {
            // The four corners are ends of lines and never move.
            const glm::vec3 corner = hills.vertices[size_t(side / 2 * 80 * 81 + side % 2 * 80)].pos;
            CHECK(std::any_of(level.vertices.begin(), level.vertices.end(), [&](const Vertex& v) { return glm::length(v.pos - corner) < 1e-4f; }));
        }
    }
}
void Special() {
    CHECK(SimplifySeries({}, {}, {10}, 1).empty());
    // Both sides of a plane, and triangles that share one line: nothing can be removed and nothing breaks.
    const uint32_t n = Pack({0, 1, 0});
    const std::vector<Vertex> plane{{{0, 0, 0}, n, {}}, {{0, 0, 1}, n, {}}, {{1, 0, 1}, n, {}}, {{1, 0, 0}, n, {}}};
    CHECK(Cook(plane, {0, 1, 2, 0, 2, 3, 2, 1, 0, 3, 2, 0}).lodCount == 1);
    FShape fan;
    fan.vertices = {{{0, 0, 0}, n, {}}, {{0, 1, 0}, n, {}}};
    for (int i = 0; i < 80; ++i) { fan.vertices.push_back({{std::cos(i * .07f), .5f, std::sin(i * .07f)}, n, {}}); for (const int k : {0, 1, i + 2}) fan.indices.push_back(uint16_t(k)); }
    const auto cooked = Cook(fan.vertices, fan.indices);
    CHECK(cooked.lodCount >= 1 && cooked.lods[0].indexCount == fan.indices.size());
    // Separate triangles, as some files store them, are joined before they are simplified.
    const auto torus = Torus(24, 48);
    FShape soup;
    for (const auto i : torus.indices) { soup.indices.push_back(uint16_t(soup.vertices.size())); soup.vertices.push_back(torus.vertices[i]); }
    const auto joined = Cook(soup.vertices, soup.indices);
    CHECK(joined.lodCount >= 5 && joined.lods[1].indexCount < joined.lods[0].indexCount * .6f);
    CHECK_NEAR(TextureDensity(HardCube(4).vertices, HardCube(4).indices), 1, .01);
}
void Largest() {
    const auto big = Torus(250, 258);
    CHECK(big.vertices.size() > 65000 && big.vertices.size() <= 65536);
    Cooked mesh;
    const double ms = Milliseconds([&] { mesh = Cook(big.vertices, big.indices); });
    std::cout << "  largest mesh: " << ms << " ms, levels";
    for (uint32_t i = 0; i < mesh.lodCount; ++i) std::cout << " " << mesh.lods[i].indexCount / 3 << " (" << mesh.lods[i].error << ")";
    std::cout << "\n  vertices of all levels " << mesh.vertices.size() << ", of the first " << big.vertices.size() << "\n";
    CHECK(mesh.lodCount == MaxMeshLods && mesh.lods[MaxMeshLods - 1].indexCount <= 3 * 40);
    CHECK(mesh.vertices.size() < big.vertices.size() * 8 / 5);
}
bool Same(const Cooked& a, const Cooked& b) {
    return a.lodCount == b.lodCount && a.textureDensity == b.textureDensity && a.indices == b.indices && a.vertices.size() == b.vertices.size() &&
           !std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(Vertex)) && !std::memcmp(a.lods.data(), b.lods.data(), sizeof a.lods);
}
void Caches() {
    namespace fs = std::filesystem;
    fs::remove_all("build/Cache/meshes");
    const auto shape = Torus(100, 120);
    std::vector<Object> objects(3);
    for (auto& o : objects) { o.vertices = shape.vertices; o.indices = shape.indices; }
    objects[2].vertices[0].pos.x += .01f;
    // Meshes that change all the time are passed through and leave nothing behind.
    objects[2].editing = true;
    Library first;
    std::vector<Library::FMesh> cooked;
    const double slow = Milliseconds([&] { cooked = first.Prepare(objects, objects.size()); });
    CHECK(cooked[0] == cooked[1] && first.Num() == 1);
    CHECK(cooked[2]->lodCount == 1 && cooked[2]->indices == shape.indices && cooked[2]->vertices[0].pos == objects[2].vertices[0].pos);
    CHECK(std::distance(fs::directory_iterator("build/Cache/meshes"), {}) == 1);
    Library second;
    std::vector<Library::FMesh> read;
    const double fast = Milliseconds([&] { read = second.Prepare(objects, objects.size()); });
    std::cout << "  " << shape.indices.size() / 3 << " triangles: prepared in " << slow << " ms, read in " << fast << " ms\n";
    CHECK(Same(*cooked[0], *read[0]) && fast < slow);
    // A damaged file is replaced.
    const auto file = fs::directory_iterator("build/Cache/meshes")->path();
    fs::resize_file(file, fs::file_size(file) / 2);
    Library third;
    CHECK(Same(*cooked[0], *third.Prepare(objects, 1)[0]) && fs::file_size(file) > 1000);
    // In the background the mesh is available at once without levels.
    fs::remove_all("build/Cache/meshes");
    Library later;
    std::vector<Library::FMesh> now;
    const double instant = Milliseconds([&] { now = later.Prepare(objects, 2, false); });
    CHECK(now[0] == now[1] && now[0]->lodCount == 1 && later.NumPending() == 1);
    CHECK(later.Prepare(objects, 2, false)[0]->indices.size() == shape.indices.size());
    for (int i = 0; i < 1000 && !later.Poll(); ++i) Sleep(5);
    CHECK(later.NumPending() == 0 && Same(*later.Prepare(objects, 2, false)[0], *cooked[0]));
    std::cout << "  first picture without waiting: " << instant << " ms\n";
    // Forgotten work does not block and does not come back.
    fs::remove_all("build/Cache/meshes");
    Library gone;
    gone.Prepare(objects, 1, false);
    gone.Prepare(objects, 0, false);
    CHECK(gone.NumPending() == 0);
    FTaskGraph::Shutdown();
    fs::remove_all("build/Cache/meshes");
    // Old files go first when the folder becomes too large.
    const std::string data(1000, 'x');
    for (int i = 0; i < 8; ++i) { BPP::Cache::Save("trim-test/" + std::to_string(i), 1, data.data(), data.size()); fs::last_write_time("build/Cache/trim-test/" + std::to_string(i), fs::file_time_type::clock::now() - std::chrono::hours(i)); }
    BPP::Cache::Trim("trim-test", 4200);
    CHECK(fs::exists("build/Cache/trim-test/0") && !fs::exists("build/Cache/trim-test/7") && std::distance(fs::directory_iterator("build/Cache/trim-test"), {}) == 3);
    fs::remove_all("build/Cache/trim-test");
}
}
int main() {
    std::cout << std::unitbuf;
    Quality();
    Special();
    Largest();
    Caches();
    return Finish("Simplification");
}
