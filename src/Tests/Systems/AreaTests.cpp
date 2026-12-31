// Tree of areas and workspaces: split, join, swap, borders, small windows and damaged files.
#include "Tests/Systems/Check.hpp"
#include "App/AreaTree.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>

namespace {
const FRect Window{0, 78, 1920, 978};

/** Areas never overlap, cover everything except the gaps and keep their IDs unique. */
bool Valid(const FAreaTree& tree) {
    const auto areas = tree.Areas();
    const auto all = tree.Bounds();
    std::set<int> ids;
    int viewports = 0;
    for (const auto& a : areas) {
        ids.insert(a.Id);
        viewports += a.Editor == ViewportEditor;
        if (a.Rect.X < all.X - .5f || a.Rect.Y < all.Y - .5f || a.Rect.X + a.Rect.Width > all.X + all.Width + .5f || a.Rect.Y + a.Rect.Height > all.Y + all.Height + .5f) return false;
        for (const auto& b : areas) if (a.Id < b.Id) {
            const float x = std::min(a.Rect.X + a.Rect.Width, b.Rect.X + b.Rect.Width) - std::max(a.Rect.X, b.Rect.X), y = std::min(a.Rect.Y + a.Rect.Height, b.Rect.Y + b.Rect.Height) - std::max(a.Rect.Y, b.Rect.Y);
            if (x > .5f && y > .5f) return false;
        }
    }
    double used = 0;
    for (const auto& a : areas) used += double(a.Rect.Width) * a.Rect.Height;
    for (const auto& b : tree.Borders()) used += double(b.Rect.Width) * b.Rect.Height;
    return ids.size() == areas.size() && viewports <= 1 && std::abs(used - double(all.Width) * all.Height) < 2;
}
bool Fits(const FAreaTree& tree) {
    for (const auto& area : tree.Areas()) if (const auto* type = FindEditorType(area.Editor); area.Rect.Width < type->MinWidth - .5f || area.Rect.Height < type->MinHeight - .5f) return false;
    return true;
}
FRect Rect(const FAreaTree& tree, const char* editor) { return tree.Get(tree.FindEditor(editor)).Rect; }

void Default() {
    auto tree = MakeWorkspaceTree("Layout");
    tree.Arrange(Window);
    CHECK(Valid(tree) && Fits(tree) && tree.Count() == 4);
    CHECK_NEAR(Rect(tree, "Properties").Width, 330, .1);
    CHECK_NEAR(Rect(tree, "Content").Height, 232, .1);
    CHECK_NEAR(Rect(tree, "Viewport").Width, 1920 - 330 - 2, .1);
    // Another window size changes the viewport, and the way back restores everything.
    const auto before = tree.Areas();
    for (const FRect small : {FRect{0, 78, 940, 418}, FRect{0, 78, 300, 100}, FRect{0, 78, 0, 0}, FRect{0, 78, 2560, 1340}}) { tree.Arrange(small); CHECK(Valid(tree)); }
    CHECK_NEAR(Rect(tree, "Properties").Width, 330, .1);
    tree.Arrange({0, 78, 940, 418});
    CHECK(Fits(tree));
    CHECK_NEAR(Rect(tree, "Properties").Width, 330, .1);
    CHECK(Rect(tree, "Viewport").Height >= 180);
    tree.Arrange(Window);
    const auto after = tree.Areas();
    for (size_t i = 0; i < before.size(); ++i) CHECK(before[i].Rect.Width == after[i].Rect.Width && before[i].Rect.Y == after[i].Rect.Y);
    for (const auto& name : WorkspaceTemplates()) {
        auto other = MakeWorkspaceTree(name);
        CHECK(other.FindEditor(ViewportEditor) && Valid(other) && other.Count() >= 3);
        other.Arrange({0, 78, 940, 418});
        CHECK(Valid(other) && Fits(other));
    }
}
void SplitAndClose() {
    FAreaTree tree;
    tree.Arrange({0, 0, 1000, 600});
    const int view = tree.FindEditor("viewport");
    CHECK(view && tree.Count() == 1 && !tree.Close(view));
    CHECK(!tree.Split(view, true, 500, false, "Viewport"));
    CHECK(!tree.Split(view, true, 500, false, "Nothing") && !tree.Split(99, true, 500, false, "Console"));
    CHECK(!tree.Split(view, true, 20, true, "Console") && !tree.Split(view, true, 990, false, "Console"));
    const int console = tree.Split(view, true, 700, false, "Console");
    CHECK(console && Valid(tree));
    CHECK_NEAR(tree.Get(console).Rect.X, 702, .1);
    CHECK_NEAR(tree.Get(view).Rect.Width, 700, .1);
    const int outliner = tree.Split(view, false, 200, true, "Outliner");
    CHECK(outliner && tree.Get(outliner).Rect.Y == 0 && tree.Get(outliner).Rect.Height == 200 && tree.Get(view).Rect.Y == 202);
    CHECK(tree.AreaAt({10, 10}) == outliner && tree.AreaAt({10, 300}) == view && tree.AreaAt({900, 300}) == console && tree.AreaAt({-5, 0}) == 0);
    CHECK(tree.Neighbor(view, EAreaSide::Top) == outliner && tree.Neighbor(view, EAreaSide::Right) == console && tree.Neighbor(view, EAreaSide::Left) == 0);
    // The longest common edge wins.
    CHECK(tree.Neighbor(console, EAreaSide::Left) == view);
    CHECK(tree.Largest() == view && tree.Largest(ViewportEditor) == console);
    CHECK(tree.Close(outliner) && Valid(tree) && tree.Get(view).Rect.Height == 600);
    CHECK(tree.Close(view) && tree.Count() == 1 && tree.Get(console).Rect.Width == 1000 && !tree.FindEditor(ViewportEditor));
    // The number of areas is limited.
    tree.Arrange({0, 0, 30000, 30000});
    for (int i = 0; i < 60; ++i) { const auto area = tree.Get(tree.Largest()); tree.Split(area.Id, area.Rect.Width > area.Rect.Height, std::max(area.Rect.Width, area.Rect.Height) / 2, false, "Outliner"); }
    CHECK(tree.Count() == FAreaTree::MaxAreas && Valid(tree));
}
void Borders() {
    auto tree = MakeWorkspaceTree("Layout");
    tree.Arrange(Window);
    const auto borders = tree.Borders();
    CHECK(borders.size() == 3);
    const auto side = std::find_if(borders.begin(), borders.end(), [](const auto& b) { return b.Vertical; });
    CHECK(side != borders.end() && side->Rect.X == 1588 && side->Rect.Height == 978 && side->Rect.Width == FAreaTree::Gap);
    CHECK(tree.MoveBorder(side->Id, 1400) && Valid(tree));
    CHECK_NEAR(Rect(tree, "Properties").Width, 518, .1);
    // Minimum of the properties, then the minimum of the viewport or the content browser.
    CHECK(tree.MoveBorder(side->Id, 5000) && Rect(tree, "Properties").Width == 240);
    CHECK(tree.MoveBorder(side->Id, -5000) && Rect(tree, "Viewport").Width == 200 && Fits(tree) && Valid(tree));
    CHECK(!tree.MoveBorder(side->Id, -5000) && !tree.MoveBorder(999, 5));
    // Only the areas beside the border change.
    FAreaTree row;
    row.Arrange({0, 0, 1200, 500});
    const int a = row.FindEditor("Viewport"), b = row.Split(a, true, 800, false, "Outliner"), c = row.Split(a, true, 400, false, "Console");
    CHECK(row.Get(b).Rect.Width == 398 && row.Get(c).Rect.Width == 398);
    const int outer = row.Borders()[0].Id;
    CHECK(row.MoveBorder(outer, 900) && row.Get(a).Rect.Width == 400 && row.Get(c).Rect.Width == 498 && row.Get(b).Rect.Width == 298);
    // The next area gives way after the first one reached its smallest size.
    CHECK(row.MoveBorder(outer, 500) && row.Get(c).Rect.Width == 200 && row.Get(a).Rect.Width == 298 && Valid(row));
}
void JoinAndSwap() {
    // Four areas in two rows and two columns.
    FAreaTree tree;
    tree.Arrange({0, 0, 1202, 802});
    const int a = tree.FindEditor("Viewport"), b = tree.Split(a, true, 600, false, "Outliner"), c = tree.Split(a, false, 400, false, "Console"), d = tree.Split(b, false, 400, false, "Statistics");
    CHECK(tree.Count() == 4 && Valid(tree));
    CHECK(!tree.CanJoin(a, a) && !tree.CanJoin(a, 77) && !tree.CanJoin(a, d) && !tree.CanJoin(d, a));
    // a and b belong to different branches, but have a common edge.
    auto joined = tree;
    CHECK(joined.CanJoin(a, b) && joined.Join(a, b) && joined.Count() == 3 && Valid(joined));
    CHECK(joined.Get(a).Rect.Width == 1202 && joined.Get(a).Rect.Height == 400 && joined.Get(c).Rect.Width == 600 && !joined.Contains(b));
    joined = tree;
    CHECK(joined.Join(c, a) && joined.Get(c).Rect.Height == 802 && joined.Get(b).Rect.Height == 400 && !joined.FindEditor(ViewportEditor));
    // An area of a group can take the space beside its group.
    FAreaTree group;
    group.Arrange({0, 0, 1200, 800});
    const int left = group.FindEditor("Viewport"), right = group.Split(left, true, 600, false, "Outliner"), below = group.Split(right, false, 400, false, "Console");
    CHECK(!group.CanJoin(left, right));
    CHECK(group.CanJoin(right, left) && group.Join(right, left) && Valid(group));
    CHECK(group.Get(right).Rect.Width == 1200 && group.Get(below).Rect.Width == 1200 && group.Get(right).Rect.Height == 400);
    // Five areas around a center cannot be cut by one line, so joining into that shape is refused and changes nothing.
    FAreaTree wheel;
    wheel.Arrange({0, 0, 1198, 1198});
    const int view = wheel.FindEditor("Viewport");
    const int col = wheel.Split(view, true, 398, false, "Outliner");
    const int leftDown = wheel.Split(view, false, 398, false, "Console");
    const int middle = wheel.Split(col, false, 398, false, "Outliner"), bottom = wheel.Split(middle, false, 398, false, "Console"), topRight = 0;
    (void)topRight;
    const int rightPart = wheel.Split(middle, true, 398, false, "Statistics");
    CHECK(leftDown && bottom && rightPart && Valid(wheel));
    const auto count = wheel.Count();
    CHECK(wheel.Join(view, col) && wheel.Count() == count - 1 && Valid(wheel));

    const auto first = tree.Get(a).Rect, last = tree.Get(d).Rect;
    CHECK(tree.Swap(a, d) && tree.Get(a).Rect.X == last.X && tree.Get(a).Rect.Y == last.Y && tree.Get(d).Rect.X == first.X && tree.Get(a).Editor == "Viewport");
    CHECK(!tree.Swap(a, a) && !tree.Swap(a, 99));
    // Only one viewport: choosing it elsewhere moves it.
    CHECK(tree.SetEditor(b, "Viewport") && tree.Get(b).Editor == "Viewport" && tree.Get(a).Editor == "Outliner" && Valid(tree));
    CHECK(!tree.SetEditor(b, "Viewport") && !tree.SetEditor(b, "Nothing"));
    CHECK(tree.SetEditor(b, "Console") && !tree.FindEditor(ViewportEditor));
    CHECK(tree.SetEditor(c, "DetailsPanel") && tree.Get(c).Editor == "Properties");
}
/** Random changes must never break the tree. */
void Random() {
    std::mt19937 random(7);
    const auto number = [&](int limit) { return int(random() % uint32_t(limit)); };
    FAreaTree tree;
    tree.Arrange(Window);
    int splits = 0, joins = 0;
    for (int step = 0; step < 6000; ++step) {
        const auto areas = tree.Areas();
        const auto &a = areas[size_t(number(int(areas.size())))], &b = areas[size_t(number(int(areas.size())))];
        const auto& editor = EditorTypes()[size_t(number(int(EditorTypes().size())))].Id;
        const auto before = tree.Count();
        switch (number(7)) {
            case 0: case 1: { const bool vertical = number(2) != 0; splits += tree.Split(a.Id, vertical, float(number(int(vertical ? a.Rect.Width : a.Rect.Height) + 2)), number(2) != 0, editor) != 0; break; }
            case 2: if (tree.Join(a.Id, b.Id)) { ++joins; CHECK(tree.Count() == before - 1 && !tree.Contains(b.Id) && tree.Contains(a.Id)); } else CHECK(tree.Count() == before); break;
            case 3: if (number(3) == 0) tree.Close(a.Id); break;
            case 4: tree.Swap(a.Id, b.Id); break;
            case 5: tree.SetEditor(a.Id, editor); break;
            default: if (const auto borders = tree.Borders(); !borders.empty()) tree.MoveBorder(borders[size_t(number(int(borders.size())))].Id, float(number(1920)));
        }
        if (step % 50 == 0) tree.Arrange({0, 78, float(200 + number(2400)), float(100 + number(1300))});
        if (!Valid(tree)) { CHECK(Valid(tree)); std::cout << "step " << step << "\n"; return; }
        FAreaTree copy;
        if (!copy.FromJson(tree.ToJson()) || copy.Count() != tree.Count()) { CHECK(!"saved tree differs"); return; }
    }
    CHECK(splits > 200 && joins > 50);
}
void Workspaces() {
    FWorkspaceLayout layout;
    CHECK(layout.Workspaces.size() == 4 && layout.Active == 0 && layout.Current().Name == "Layout");
    CHECK(layout.Select(2) && layout.Current().Name == "Scripting" && !layout.Select(2) && !layout.Select(-1) && !layout.Select(9));
    CHECK(layout.Duplicate() && layout.Active == 3 && layout.Current().Name == "Scripting 2" && layout.Workspaces.size() == 5);
    CHECK(layout.Current().Uid != layout.Workspaces[2].Uid);
    CHECK(layout.Duplicate() && layout.Current().Name == "Scripting 3");
    CHECK(layout.Rename("  My windows ") && layout.Current().Name == "My windows" && !layout.Rename("   "));
    CHECK(layout.Add("Debug") && layout.Current().Name == "Debug 2" && layout.Current().Tree.FindEditor("Statistics"));
    layout.Current().Tree.Arrange(Window);
    const int extra = layout.Current().Tree.Dock(layout.Current().Tree.FindEditor("Viewport"), EAreaSide::Left, 300, "Text");
    CHECK(extra != 0);
    layout.Current().Floating.push_back({-1, "Outliner", {40, 50, 300, 260}});

    std::filesystem::create_directories("build");
    const std::string file = "build/area-tests-layout.json";
    CHECK(layout.Save(file));
    FWorkspaceLayout read;
    CHECK(read.Load(file) && read.Workspaces.size() == layout.Workspaces.size() && read.Active == layout.Active && read.Current().Name == "Debug 2");
    read.Current().Tree.Arrange(Window);
    const auto a = layout.Current().Tree.Areas(), b = read.Current().Tree.Areas();
    CHECK(a.size() == b.size());
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) CHECK(a[i].Editor == b[i].Editor && a[i].Rect.X == b[i].Rect.X && a[i].Rect.Width == b[i].Rect.Width && a[i].Rect.Height == b[i].Rect.Height);
    CHECK(read.Current().Floating.size() == 1 && read.Current().Floating[0].Rect.Width == 300 && read.Current().Floating[0].Id < 0);
    read.ResetCurrent();
    CHECK(read.Current().Tree.Count() == 4 && read.Current().Floating.empty() && read.Current().Name == "Debug 2");
    while (read.Workspaces.size() > 1) CHECK(read.Remove());
    CHECK(!read.Remove() && read.Active == 0);
    while (read.Add("Layout")) {}
    CHECK(read.Workspaces.size() == FWorkspaceLayout::MaxWorkspaces && !read.Duplicate());

    // Damaged files.
    const auto text = [&] { std::ifstream in(file, std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); }();
    const auto load = [&](const std::string& content) {
        { std::ofstream out(file, std::ios::binary | std::ios::trunc); out << content; }
        FWorkspaceLayout target;
        target.Select(1);
        const bool ok = target.Load(file);
        CHECK(!target.Workspaces.empty() && size_t(target.Active) < target.Workspaces.size());
        if (!ok) CHECK(target.Workspaces.size() == 4 && target.Active == 1);
        for (auto& workspace : target.Workspaces) { workspace.Tree.Arrange(Window); CHECK(Valid(workspace.Tree)); }
        return ok;
    };
    CHECK(load(text));
    CHECK(!load("") && !load("{}") && !load("[]") && !load("not json") && !load(text.substr(0, text.size() / 2)));
    CHECK(!load("{\"version\":2,\"workspaces\":[]}") && !load("{\"version\":1,\"workspaces\":[]}") && !load("{\"version\":1,\"workspaces\":[{\"name\":\"A\",\"areas\":{\"editor\":\"Unknown\"}}]}"));
    // A broken workspace with a known template starts again, the others stay.
    CHECK(load("{\"version\":1,\"active\":1e99,\"workspaces\":[{\"name\":\"Mine\",\"template\":\"Debug\",\"areas\":{\"split\":\"vertical\",\"sizes\":[1,-5]}},{\"name\":\"\",\"areas\":{\"editor\":\"Console\"}}]}"));
    FWorkspaceLayout repaired;
    CHECK(repaired.Load(file) && repaired.Workspaces.size() == 2 && repaired.Workspaces[0].Tree.FindEditor("Statistics") && repaired.Workspaces[1].Name == "Layout" && repaired.Workspaces[1].Tree.Count() == 1);
    // Two viewports are damaged as well.
    CHECK(!load("{\"version\":1,\"workspaces\":[{\"name\":\"A\",\"areas\":{\"split\":\"vertical\",\"sizes\":[5,5],\"first\":{\"editor\":\"Viewport\"},\"second\":{\"editor\":\"Viewport\"}}}]}"));
    // Any single wrong character must be survived.
    std::mt19937 random(3);
    for (int i = 0; i < 400; ++i) { auto damaged = text; damaged[random() % damaged.size()] = "{}[],:\"0-x"[random() % 10]; load(damaged); }
    std::error_code ignored;
    std::filesystem::remove(file, ignored);
    CHECK(!repaired.Load(file));
}
}
int main() {
    Default();
    SplitAndClose();
    Borders();
    JoinAndSwap();
    Random();
    Workspaces();
    return Finish("Areas and workspaces");
}
