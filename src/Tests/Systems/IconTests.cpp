// Icon files, their texture, lookup by name, painting and the Icon properties of widgets. Works without a GPU.
#include "Check.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"
#include "Engine/Hud/hud.hpp"
#include "IconTool/Svg.hpp"
#include "PWidget/WidgetClass.hpp"
#include "Slate/Icons.hpp"
#include "Slate/Painter.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <thread>
using namespace BPP;
using namespace BPP::Slate;
namespace fs = std::filesystem;

namespace {
const fs::path folder = "build/test-icons";
void NoText(const std::string&, const FSlateFontInfo&, glm::vec2, glm::vec4, std::vector<Vertex_hud>&, std::vector<uint16_t>&, void*) {}
glm::vec2 Uv(const Vertex_hud& v) { return glm::unpackHalf2x16(uint32_t(v.uv.x) | uint32_t(v.uv.y) << 16); }
std::string Read(const fs::path& path) { std::ifstream file(path, std::ios::binary); std::ostringstream text; text << file.rdbuf(); return text.str(); }
void Write(const std::string& name, const std::string& bytes) { std::ofstream(folder / (name + ".png"), std::ios::binary) << bytes; }
icons::FPicture Plain(int width, int height, uint32_t rgba) {
    icons::FPicture picture(width, height);
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) for (int c = 0; c < 4; ++c) picture.At(x, y)[c] = uint8_t(rgba >> (24 - 8 * c));
    return picture;
}
uint32_t Pixel(const FRect& area, int x, int y) {
    const int s = FIconAtlas::Size;
    return FIconAtlas::Get().Pixels()[size_t(std::lround(area.Y * s) + y) * s + size_t(std::lround(area.X * s) + x)];
}

/** Every name used by the editor has a picture that shows something in the sizes of the interface. */
void Files() {
    auto& atlas = FIconAtlas::Get();
    const auto header = Read("src/App/UI/Icons.hpp");
    const std::regex pattern("= \"([a-z_]+)\"");
    int names = 0;
    for (std::sregex_iterator it(header.begin(), header.end(), pattern), end; it != end; ++it, ++names) {
        const auto name = (*it)[1].str();
        FRect area;
        const bool found = atlas.Find(name, 16, area);
        CHECK(found);
        if (!found) { std::cout << "  icon " << name << "\n"; continue; }
        int visible = 0;
        for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) visible += Pixel(area, x, y) >> 24 > 100;
        CHECK(visible >= 8 && visible < 200);
    }
    CHECK(names > 90);
    // Pictures are drawn from the vector files by build_icons.
    int vectors = 0;
    for (const auto& entry : fs::directory_iterator(atlas.Folder() + "/source")) { ++vectors; CHECK(atlas.Has(entry.path().stem().string())); }
    CHECK(vectors > 90 && atlas.Names().size() >= size_t(vectors));
    for (const char* used : {"chevron_up", "chevron_down", "chevron_left", "chevron_right", "check", "close", "info", "success", "warning", "error", "progress"}) CHECK(atlas.Has(used));
}
void Atlas() {
    auto& atlas = FIconAtlas::Get();
    fs::remove_all(folder);
    fs::create_directories(folder);
    // A picture with the size of the icon arrives unchanged.
    icons::FPicture exact(16, 16);
    for (size_t i = 0; i < exact.Pixels.size(); ++i) exact.Pixels[i] = uint8_t(i * 37 % 251);
    for (size_t i = 3; i < exact.Pixels.size(); i += 4) exact.Pixels[i] = uint8_t(100 + i % 150);
    Write("exact", icons::EncodePng(exact));
    Write("red", icons::EncodePng(Plain(64, 64, 0xFF0000FF)));
    Write("wide", icons::EncodePng(Plain(64, 32, 0xFFFFFFFF)));
    Write("damaged", "this is not a picture");
    atlas.SetFolder(folder.string());
    CHECK(atlas.Names() == std::vector<std::string>({"damaged", "exact", "red", "wide"}));

    FRect a, b, c;
    atlas.ConsumeUpload();
    CHECK(atlas.Find("exact", 16, a) && atlas.ConsumeUpload());
    bool same = true;
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) { const auto* p = exact.At(x, y); same &= Pixel(a, x, y) == (p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24); }
    CHECK(same);
    // The second use needs no work, another size gets its own copy.
    CHECK(atlas.Find("exact", 16, b) && !atlas.ConsumeUpload() && a.X == b.X && a.Y == b.Y);
    CHECK(atlas.Find("exact", 20, c) && atlas.ConsumeUpload() && std::lround(c.Width * FIconAtlas::Size) == 20 && (c.X >= a.X + a.Width || c.Y >= a.Y + a.Height));
    // Pictures that are not square keep their shape and stand in the middle.
    CHECK(atlas.Find("wide", 16, a) && Pixel(a, 8, 1) >> 24 == 0 && Pixel(a, 8, 8) >> 24 == 255 && Pixel(a, 0, 8) >> 24 == 255 && Pixel(a, 8, 14) >> 24 == 0);
    // Colors survive, and empty pixels around them do not darken the edge.
    CHECK(atlas.Find("red", 16, a) && Pixel(a, 8, 8) == 0xFF0000FF && Pixel(a, -1, 8) == 0x000000FF);
    const auto color = atlas.Sample(a.X + a.Width / 2, a.Y + a.Height / 2);
    CHECK(color.r > .99f && color.g < .01f && color.a > .99f);

    // Missing and damaged files are reported, not fatal.
    CHECK(!atlas.Has("nothing") && !atlas.Find("nothing", 16, a) && !atlas.Find("damaged", 16, a) && !atlas.Find("", 16, a) && !atlas.Find("red", 0, a));

    // More sizes than fit: the next picture starts with an empty texture.
    int fits = 0;
    for (int copy = 0; copy < 60; ++copy) {
        const auto name = "big" + std::to_string(copy);
        Write(name, icons::EncodePng(Plain(256, 256, 0xFFFFFFFF)));
        fits += atlas.Find(name, 256, a) && a.Width > 0;
    }
    CHECK(fits > 5 && fits < 60);
    atlas.BeginPaint();
    CHECK(atlas.Find("red", 24, a) && std::lround(a.Width * FIconAtlas::Size) == 24);
}
void Reloading() {
    auto& atlas = FIconAtlas::Get();
    const auto before = atlas.Refresh();
    CHECK(!atlas.Has("later") && atlas.Refresh() == before);
    Write("later", icons::EncodePng(Plain(32, 32, 0x00FF00FF)));
    for (int i = 0; i < 100 && atlas.Refresh() == before; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(atlas.Refresh() != before && atlas.Has("later"));
}
void Painting() {
    std::vector<Vertex_hud> vertices;
    std::vector<uint16_t> indices;
    FPainter painter(vertices, indices, NoText, nullptr);
    painter.Icon({10.3f, 20.4f, 40, 16}, "red", {1, .5f, .25f, .5f});
    CHECK(vertices.size() == 4 && indices.size() == 6);
    // The largest square in the middle, on whole pixels, in the range of the icon texture.
    CHECK(vertices[0].pos == glm::vec2(22, 20) && vertices[2].pos == glm::vec2(38, 36));
    FRect area;
    FIconAtlas::Get().Find("red", 16, area);
    CHECK(Uv(vertices[0]).x == -1 - area.X && Uv(vertices[2]).x == -1 - area.X - area.Width && Uv(vertices[2]).y == area.Y + area.Height);
    CHECK(vertices[0].color == glm::vec4(1, .5f, .25f, .5f));
    painter.Icon({0, 0, 16, 16}, "", {1, 1, 1, 1});
    CHECK(vertices.size() == 4);
    painter.Icon({0, 0, 16, 16}, "nothing", {1, 1, 1, 1});
    CHECK(vertices.size() > 4 && Uv(vertices.back()).x == 0);

    // The same picture through a widget and the software renderer.
    UserWidget page;
    auto* image = new Image();
    image->SetIcon("red");
    page.AddChildToCanvas(image)->LayoutData = {{4, 4, 16, 16}, {0, 0, 0, 0}, {0, 0}};
    HudDraw draw;
    draw.rootWidgets.push_back(&page);
    BuildHudGeometry(draw, {32, 32}, NoText, nullptr, nullptr);
    CHECK(GetVertexCount() == 4);
    std::vector<uint32_t> pixels(32 * 32);
    RenderCpuHud(pixels.data(), 32, 32);
    CHECK((pixels[12 * 32 + 12] & 0xFFFFFF) == 0xFF0000 && pixels[2 * 32 + 2] == pixels[30 * 32 + 30] && pixels[2 * 32 + 2] != pixels[12 * 32 + 12]);
    ClearCpuBuffers();
}
void Widgets() {
    Button button;
    CHECK(button.ComputeDesiredSize().X == 100);
    button.SetIcon("save");
    button.ContentPadding = FMargin(4);
    CHECK(button.ComputeDesiredSize().X == 24 && button.ComputeDesiredSize().Y == 24);
    FRect icon, content;
    button.ContentRects({40, 30}, {}, icon, content);
    CHECK(icon.X == 12 && icon.Y == 7 && icon.Width == 16);
    auto* text = new TextBlock();
    button.AddChild(text);
    button.ContentRects({100, 30}, {40, 16}, icon, content);
    // Icon, gap and text are centered together.
    CHECK_NEAR(icon.X, 100 - (content.X + content.Width), 1e-3);
    CHECK(content.X == icon.X + 24 && content.Width == 40 && content.Y == 7);

    ListView list;
    list.Items = {"a", "b", "c"};
    list.ItemIcons = {"save", "open"};
    CHECK(list.RowIcon(0) == "save" && list.RowIcon(2).empty());
    CHECK(list.MoveRow(0, 3) && list.Items.back() == "a" && list.RowIcon(2) == "save" && list.RowIcon(0) == "open");
    TreeView tree;
    tree.Items = {"World", "World/Sun", "Camera"};
    tree.ItemIcons = {"scene", "sun", "camera"};
    tree.ToggleRow(0);
    CHECK(tree.RowCount() == 2 && tree.RowIcon(1) == "camera");
}
/** Icons are ordinary properties, so files and HudEditor know them without changes. */
void Properties() {
    const std::string file = "build/icon-tests.hud";
    const std::pair<const char*, const char*> cases[] = {{"Image", "Icon"}, {"Button", "Icon"}, {"EditableTextBox", "Icon"}, {"ComboBoxString", "OptionIcons"}, {"ListView", "ItemIcons"},
        {"TreeView", "ItemIcons"}, {"MenuAnchor", "ItemIcons"}, {"TabControl", "TabIcons"}, {"SegmentedControl", "OptionIcons"}};
    FHudDocument document, loaded;
    document.Classes.push_back({1, "Icons", "IconPage", "UserWidget"});
    const auto add = [&](uint32_t id, uint32_t parent, uint8_t type, const std::string& name) {
        FHudSaveRecord record;
        record.WidgetId = id; record.ParentId = parent; record.TypeMarker = type; record.Name = name; record.bIsVariable = true;
        document.Records.push_back(record);
        return &document.Records.back();
    };
    add(1, 0, 16, "");
    add(2, 1, 1, "Root");
    uint32_t id = 3;
    for (const auto& [type, property] : cases) {
        const auto* info = FindWidgetClass(std::string(type));
        CHECK(info && info->FindProperty(property));
        if (info) add(id++, 2, info->Marker, type)->Props = {{property, BppValue(info->FindProperty(property)->Kind == EWidgetPropertyKind::List ? "save\n\nopen" : "save")}};
    }
    CHECK(SaveHudDocument(file, document) && LoadHudDocument(file, loaded) == HResult::SUCES);
    CHECK(InitHud(file) == HResult::SUCES);
    {
        auto page = CreateWidget("IconPage");
        CHECK(page != nullptr);
        if (page) for (const auto& [type, property] : cases) {
            const auto* widget = page->GetWidgetFromName(type);
            const auto* info = FindWidgetClass(std::string(type));
            const auto value = widget ? info->FindProperty(property)->Get(*widget).AsString() : std::string();
            CHECK(value == "save" || value == "save\n\nopen");
        }
        if (page) CHECK(page->GetWidget<Image>("Image")->Icon == "save" && page->GetWidget<ListView>("ListView")->RowIcon(2) == "open");
    }
    DestroyHud();
    fs::remove(file);
}
void Vectors() {
    // Half covered pixels of a straight edge are half transparent, and curves of every kind are closed.
    const auto draw = [](const std::string& body) { return icons::FSvg("<svg viewBox=\"0 0 8 8\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\">" + body + "</svg>").Draw(8); };
    const auto edge = draw("<rect fill=\"#ff0000\" stroke=\"none\" x=\"2.5\" y=\"2\" width=\"3\" height=\"4\"/>");
    CHECK_NEAR(edge.At(2, 4)[3], 128, 1);
    CHECK(edge.At(4, 4)[3] == 255 && edge.At(4, 4)[0] == 255 && edge.At(4, 4)[1] == 0 && edge.At(0, 4)[3] == 0);
    const auto line = draw("<path d=\"M1 4h6\"/>");
    CHECK(line.At(4, 3)[3] == 255 && line.At(4, 4)[3] == 255 && line.At(4, 1)[3] == 0);
    const auto arc = draw("<path d=\"M1 4a3 3 0 0 1 6 0a3 3 0 01-6 0z\"/>"), circle = draw("<circle cx=\"4\" cy=\"4\" r=\"3\"/>");
    int difference = 0;
    for (size_t i = 0; i < arc.Pixels.size(); ++i) difference = std::max(difference, std::abs(arc.Pixels[i] - circle.Pixels[i]));
    CHECK(difference <= 3);
    bool refused = false;
    try { draw("<text>A</text>"); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
}
}

int main() {
    LOG_INITLOGGER("build/icon-tests.log");
    Files();
    Atlas();
    Reloading();
    Painting();
    Widgets();
    Properties();
    Vectors();
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    return Finish("icon-tests");
}
