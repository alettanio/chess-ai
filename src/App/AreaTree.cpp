#include "App/AreaTree.hpp"
#include "Core/Text.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <functional>

namespace {
using BPP::Lower;
float Right(const FRect& r) { return r.X + r.Width; }
float Bottom(const FRect& r) { return r.Y + r.Height; }
/** Length of the common part of two ranges. */
float Common(float a0, float a1, float b0, float b1) { return std::min(a1, b1) - std::max(a0, b0); }
/** Borders this close are treated as one line when areas are joined. */
constexpr float Tolerance = 6;
constexpr float MaxPixels = 32768;
}

// ---- Editors ---------------------------------------------------------------
const std::vector<FEditorType>& EditorTypes() {
    static const std::vector<FEditorType> types{
        {ViewportEditor, "3D Viewport", "monitor", "ViewportPanel", 160, 90, "The scene. Only one area can show it"},
        {"Outliner", "Outliner", "list", "OutlinerPanel", 150, 90, "All objects of the scene"},
        {"Properties", "Properties", "details", "DetailsPanel", 240, 110, "Details of the active object"},
        {"Content", "Content Browser", "drawer", "ContentPanel", 200, 110, "Files of the project"},
        {"Text", "Text Editor", "code", "TextPanel", 220, 110, "Scripts and other text files"},
        {"Material", "Material Editor", "material", "MaterialPanel", 260, 160, "Materials made of connected nodes"},
        {"Graph", "Graph Editor", "modifier", "GraphPanel", 260, 160, "Behavior trees and other assets made of nodes"},
        {"Animation", "Animation Editor", "play", "AnimationPanel", 260, 160, "Time line, curves, state machines and blend spaces of characters"},
        {"Console", "Console", "console", "ConsolePanel", 200, 90, "Messages and commands"},
        {"Statistics", "Statistics", "chart", "StatisticsPanel", 200, 90, "Frame times of the processor and the graphics card"}};
    return types;
}
const FEditorType* FindEditorType(const std::string& name) {
    const auto wanted = Lower(name);
    for (const auto& type : EditorTypes()) if (wanted == Lower(type.Id) || wanted == Lower(type.PageClass) || wanted == Lower(type.Label)) return &type;
    return nullptr;
}

// ---- Tree ------------------------------------------------------------------
struct FAreaTree::Node {
    int Id = 0;
    std::string Editor;                 ///< Empty for a split.
    bool Vertical = false;              ///< The border is vertical, so the parts are side by side.
    float First = 1, Second = 1;        ///< Wanted sizes in pixels.
    std::unique_ptr<Node> A, B;
    FRect Rect;

    bool Leaf() const { return !A; }
    std::unique_ptr<Node> Copy() const {
        auto node = std::make_unique<Node>();
        node->Id = Id; node->Editor = Editor; node->Vertical = Vertical; node->First = First; node->Second = Second; node->Rect = Rect;
        if (A) { node->A = A->Copy(); node->B = B->Copy(); }
        return node;
    }
    bool HasViewport() const { return Leaf() ? Editor == ViewportEditor : A->HasViewport() || B->HasViewport(); }
    FVector2D Min() const {
        if (Leaf()) { const auto* type = FindEditorType(Editor); return type ? FVector2D(type->MinWidth, type->MinHeight) : FVector2D(100, 80); }
        const auto a = A->Min(), b = B->Min();
        return Vertical ? FVector2D(a.X + b.X + Gap, std::max(a.Y, b.Y)) : FVector2D(std::max(a.X, b.X), a.Y + b.Y + Gap);
    }
    float Min(bool width) const { const auto size = Min(); return width ? size.X : size.Y; }
    float Length(bool width) const { return width ? Rect.Width : Rect.Height; }

    void Arrange(FRect rect) {
        Rect = rect;
        if (Leaf()) return;
        const float whole = Vertical ? rect.Width : rect.Height, gap = std::min(Gap, whole), length = whole - gap, low = A->Min(Vertical), high = B->Min(Vertical), sum = std::max(1.f, First + Second);
        const bool a = A->HasViewport(), b = B->HasViewport();
        // Panels keep their size. In a small window they take half of it at most, or the share that the user gave them.
        const auto fixed = [&](float pixels) { return std::min(pixels, length * std::max(.5f, pixels / sum)); };
        float first = a && !b ? length - fixed(Second) : b && !a ? fixed(First) : length * First / sum;
        if (low + high > length) first = length * low / std::max(1.f, low + high);
        else first = std::clamp(first, low, length - high);
        first = std::round(first);
        if (Vertical) {
            A->Arrange({rect.X, rect.Y, first, rect.Height});
            B->Arrange({rect.X + first + gap, rect.Y, length - first, rect.Height});
        } else {
            A->Arrange({rect.X, rect.Y, rect.Width, first});
            B->Arrange({rect.X, rect.Y + first + gap, rect.Width, length - first});
        }
    }
    void Freeze() {
        if (Leaf()) return;
        First = std::max(1.f, A->Length(Vertical));
        Second = std::max(1.f, B->Length(Vertical));
        A->Freeze();
        B->Freeze();
    }
    /** @brief Give a part a new length. The areas at the moved edge change first, the others keep their size. */
    void Refit(bool width, float length, bool edgeAtEnd) {
        if (Leaf()) return;
        if (Vertical != width) { A->Refit(width, length, edgeAtEnd); B->Refit(width, length, edgeAtEnd); return; }
        auto &beside = edgeAtEnd ? *B : *A, &other = edgeAtEnd ? *A : *B;
        const float space = std::max(0.f, length - Gap);
        float rest = std::max(space - other.Length(width), beside.Min(width));
        rest = std::min(rest, std::max(0.f, space - other.Min(width)));
        First = std::max(1.f, edgeAtEnd ? space - rest : rest);
        Second = std::max(1.f, edgeAtEnd ? rest : space - rest);
        beside.Refit(width, rest, edgeAtEnd);
        other.Refit(width, space - rest, edgeAtEnd);
    }
    template<class F> void Visit(F&& call) { call(*this); if (A) { A->Visit(call); B->Visit(call); } }
};

FAreaTree::FAreaTree(const std::string& editor) : root(std::make_unique<Node>()) {
    const auto* type = FindEditorType(editor);
    root->Id = nextId++;
    root->Editor = type ? type->Id : ViewportEditor;
}
FAreaTree::~FAreaTree() = default;
FAreaTree::FAreaTree(const FAreaTree& other) : root(other.root->Copy()), nextId(other.nextId) {}
FAreaTree& FAreaTree::operator=(const FAreaTree& other) { if (this != &other) { root = other.root->Copy(); nextId = other.nextId; } return *this; }
FAreaTree::FAreaTree(FAreaTree&& other) noexcept : root(std::move(other.root)), nextId(other.nextId) {}
FAreaTree& FAreaTree::operator=(FAreaTree&& other) noexcept { root = std::move(other.root); nextId = other.nextId; return *this; }

void FAreaTree::Arrange(FRect rect) { root->Arrange({std::round(rect.X), std::round(rect.Y), std::round(std::max(0.f, rect.Width)), std::round(std::max(0.f, rect.Height))}); }
FRect FAreaTree::Bounds() const { return root->Rect; }
FVector2D FAreaTree::MinSize() const { return root->Min(); }
std::vector<FAreaTree::Area> FAreaTree::Areas() const {
    std::vector<Area> list;
    root->Visit([&](Node& node) { if (node.Leaf()) list.push_back({node.Id, node.Editor, node.Rect}); });
    return list;
}
std::vector<FAreaTree::Border> FAreaTree::Borders() const {
    std::vector<Border> list;
    root->Visit([&](Node& node) {
        if (node.Leaf()) return;
        const auto &a = node.A->Rect, &b = node.B->Rect;
        list.push_back({node.Id, node.Vertical, node.Vertical ? FRect{Right(a), a.Y, b.X - Right(a), a.Height} : FRect{a.X, Bottom(a), a.Width, b.Y - Bottom(a)}});
    });
    return list;
}
size_t FAreaTree::Count() const { size_t count = 0; root->Visit([&](Node& node) { count += node.Leaf(); }); return count; }
FAreaTree::Node* FAreaTree::FindNode(int id) const {
    Node* found = nullptr;
    root->Visit([&](Node& node) { if (node.Id == id) found = &node; });
    return found;
}
std::unique_ptr<FAreaTree::Node>* FAreaTree::Find(int id, std::unique_ptr<Node>& from) const {
    if (from->Id == id) return &from;
    if (from->Leaf()) return nullptr;
    auto* found = Find(id, from->A);
    return found ? found : Find(id, from->B);
}
bool FAreaTree::Contains(int id) const { return Get(id).Id != 0; }
FAreaTree::Area FAreaTree::Get(int id) const {
    const auto* node = id > 0 ? FindNode(id) : nullptr;
    return node && node->Leaf() ? Area{node->Id, node->Editor, node->Rect} : Area{};
}
int FAreaTree::FindEditor(const std::string& editor) const {
    const auto* type = FindEditorType(editor);
    if (type) for (const auto& area : Areas()) if (area.Editor == type->Id) return area.Id;
    return 0;
}
int FAreaTree::AreaAt(FVector2D point) const {
    for (const auto& area : Areas()) if (point.X >= area.Rect.X && point.Y >= area.Rect.Y && point.X < Right(area.Rect) && point.Y < Bottom(area.Rect)) return area.Id;
    return 0;
}
int FAreaTree::Largest(const std::string& except) const {
    int best = 0;
    float size = -1;
    for (const auto& area : Areas()) if (area.Editor != except && area.Rect.Width * area.Rect.Height > size) { size = area.Rect.Width * area.Rect.Height; best = area.Id; }
    return best;
}
int FAreaTree::Neighbor(int id, EAreaSide side) const {
    const auto own = Get(id).Rect;
    int best = 0;
    float longest = 1;
    for (const auto& area : Areas()) {
        if (area.Id == id) continue;
        const auto& r = area.Rect;
        const bool beside = side == EAreaSide::Left ? std::abs(Right(r) + Gap - own.X) < 1 : side == EAreaSide::Right ? std::abs(Right(own) + Gap - r.X) < 1
                          : side == EAreaSide::Top ? std::abs(Bottom(r) + Gap - own.Y) < 1 : std::abs(Bottom(own) + Gap - r.Y) < 1;
        const float common = side <= EAreaSide::Right ? Common(own.Y, Bottom(own), r.Y, Bottom(r)) : Common(own.X, Right(own), r.X, Right(r));
        if (beside && common > longest) { longest = common; best = area.Id; }
    }
    return best;
}

// ---- Changes ---------------------------------------------------------------
void FAreaTree::Freeze() { if (root->Rect.Width > 0 && root->Rect.Height > 0) root->Freeze(); }
bool FAreaTree::CanSplit(int id, bool vertical, float position, bool newFirst, const std::string& editor) const {
    const auto* node = FindNode(id);
    const auto* type = FindEditorType(editor);
    if (!node || !node->Leaf() || !type || Count() >= MaxAreas) return false;
    // A second viewport is not possible.
    if (type->Id == std::string(ViewportEditor) && FindEditor(ViewportEditor)) return false;
    const float old = node->Min(vertical), next = vertical ? type->MinWidth : type->MinHeight;
    return position >= (newFirst ? next : old) && node->Length(vertical) - Gap - position >= (newFirst ? old : next);
}
int FAreaTree::Split(int id, bool vertical, float position, bool newFirst, const std::string& editor) {
    if (!CanSplit(id, vertical, position, newFirst, editor)) return 0;
    Freeze();
    auto& place = *Find(id, root);
    auto split = std::make_unique<Node>(), area = std::make_unique<Node>();
    split->Id = nextId++;
    split->Vertical = vertical;
    split->Rect = place->Rect;
    split->First = position;
    split->Second = place->Length(vertical) - Gap - position;
    const int result = area->Id = nextId++;
    area->Editor = FindEditorType(editor)->Id;
    split->A = newFirst ? std::move(area) : std::move(place);
    split->B = newFirst ? std::move(place) : std::move(area);
    place = std::move(split);
    root->Arrange(root->Rect);
    return result;
}
int FAreaTree::Dock(int id, EAreaSide side, float pixels, const std::string& editor) {
    const bool vertical = side <= EAreaSide::Right, first = side == EAreaSide::Left || side == EAreaSide::Top;
    const auto area = Get(id);
    const float length = vertical ? area.Rect.Width : area.Rect.Height;
    // The present area keeps at least a third.
    pixels = std::round(std::min(pixels, length * .66f));
    return area.Id ? Split(id, vertical, first ? pixels : length - Gap - pixels, first, editor) : 0;
}
bool FAreaTree::Close(int id) {
    if (!Contains(id) || root->Leaf()) return false;
    const auto bounds = root->Rect;
    Freeze();
    Node* parent = nullptr;
    root->Visit([&](Node& node) { if (!node.Leaf() && (node.A->Id == id || node.B->Id == id)) parent = &node; });
    auto& place = *Find(parent->Id, root);
    auto rest = std::move(parent->A->Id == id ? parent->B : parent->A);
    place = std::move(rest);
    root->Arrange(bounds);
    return true;
}
std::unique_ptr<FAreaTree::Node> FAreaTree::Build(std::vector<Area> areas, FRect box, bool vertical) {
    auto node = std::make_unique<Node>();
    if (areas.size() == 1) {
        node->Id = areas[0].Id;
        node->Editor = areas[0].Editor;
        return node;
    }
    // Look for a line that crosses no area, first in the old direction.
    for (const bool direction : {vertical, !vertical}) for (const auto& candidate : areas) {
        const auto low = [&](const FRect& r) { return direction ? r.X : r.Y; };
        const auto high = [&](const FRect& r) { return direction ? Right(r) : Bottom(r); };
        const float cut = high(candidate.Rect);
        if (cut >= high(box) - Tolerance) continue;
        std::vector<Area> first, second;
        for (const auto& area : areas) {
            if (high(area.Rect) <= cut + Tolerance) first.push_back(area);
            else if (low(area.Rect) >= cut - Tolerance) second.push_back(area);
        }
        if (first.empty() || second.empty() || first.size() + second.size() != areas.size()) continue;
        FRect a = box, b = box;
        if (direction) { a.Width = cut - box.X; b.X = cut; b.Width = Right(box) - cut; }
        else { a.Height = cut - box.Y; b.Y = cut; b.Height = Bottom(box) - cut; }
        auto one = Build(std::move(first), a, direction), two = Build(std::move(second), b, direction);
        if (!one || !two) return nullptr;
        node->Id = nextId++;
        node->Vertical = direction;
        node->First = std::max(1.f, (direction ? a.Width : a.Height) - Gap);
        node->Second = std::max(1.f, (direction ? b.Width : b.Height) - Gap);
        node->A = std::move(one);
        node->B = std::move(two);
        return node;
    }
    return nullptr;
}
bool FAreaTree::CanJoin(int keep, int remove) const { FAreaTree copy(*this); return copy.Join(keep, remove); }
bool FAreaTree::Join(int keep, int remove) {
    const auto a = Get(keep), b = Get(remove);
    if (!a.Id || !b.Id || a.Id == b.Id) return false;
    Node* common = nullptr;
    // The last hit is the smallest part that contains both.
    root->Visit([&](Node& node) {
        bool hasA = false, hasB = false;
        node.Visit([&](Node& inner) { hasA |= inner.Id == keep; hasB |= inner.Id == remove; });
        if (hasA && hasB) common = &node;
    });
    const auto &p = a.Rect, &q = b.Rect;
    const bool side = std::abs(Right(p) + Gap - q.X) < 1 || std::abs(Right(q) + Gap - p.X) < 1, above = std::abs(Bottom(p) + Gap - q.Y) < 1 || std::abs(Bottom(q) + Gap - p.Y) < 1;
    const bool sameRow = side && std::abs(p.Y - q.Y) <= Tolerance && std::abs(Bottom(p) - Bottom(q)) <= Tolerance;
    const bool sameColumn = above && std::abs(p.X - q.X) <= Tolerance && std::abs(Right(p) - Right(q)) <= Tolerance;
    if (sameRow || sameColumn) {
        Freeze();
        // Every place includes the gap after it, so the parts touch each other.
        const auto grow = [](FRect r) { r.Width += Gap; r.Height += Gap; return r; };
        std::vector<Area> rest;
        common->Visit([&](Node& node) {
            if (!node.Leaf() || node.Id == remove) return;
            auto rect = node.Rect;
            if (node.Id == keep) {
                rect.X = std::min(p.X, q.X); rect.Y = std::min(p.Y, q.Y);
                rect.Width = std::max(Right(p), Right(q)) - rect.X; rect.Height = std::max(Bottom(p), Bottom(q)) - rect.Y;
            }
            rest.push_back({node.Id, node.Editor, grow(rect)});
        });
        if (auto next = Build(std::move(rest), grow(common->Rect), common->Vertical)) {
            const auto bounds = root->Rect;
            *Find(common->Id, root) = std::move(next);
            root->Arrange(bounds);
            return true;
        }
    }
    // Without a common edge the neighbor can still leave its space to a group that contains this area.
    if (common->A->Id != remove && common->B->Id != remove) return false;
    const bool touching = (side && Common(p.Y, Bottom(p), q.Y, Bottom(q)) > 1) || (above && Common(p.X, Right(p), q.X, Right(q)) > 1);
    return touching && Close(remove);
}
bool FAreaTree::Swap(int a, int b) {
    auto *first = FindNode(a), *second = FindNode(b);
    if (!first || !second || first == second || !first->Leaf() || !second->Leaf()) return false;
    Freeze();
    std::swap(first->Id, second->Id);
    std::swap(first->Editor, second->Editor);
    root->Arrange(root->Rect);
    return true;
}
bool FAreaTree::SetEditor(int id, const std::string& editor) {
    auto* node = FindNode(id);
    const auto* type = FindEditorType(editor);
    if (!node || !node->Leaf() || !type || node->Editor == type->Id) return false;
    Freeze();
    if (type->Id == std::string(ViewportEditor)) if (auto* old = FindNode(FindEditor(ViewportEditor))) old->Editor = node->Editor;
    node->Editor = type->Id;
    root->Arrange(root->Rect);
    return true;
}
bool FAreaTree::MoveBorder(int id, float position) {
    auto* node = FindNode(id);
    if (!node || node->Leaf()) return false;
    const bool width = node->Vertical;
    const float length = node->Length(width) - Gap, low = node->A->Min(width), high = node->B->Min(width);
    if (low + high > length) return false;
    const float first = std::round(std::clamp(position - (width ? node->Rect.X : node->Rect.Y), low, length - high));
    if (first == node->A->Length(width)) return false;
    node->A->Refit(width, first, true);
    node->B->Refit(width, length - first, false);
    node->First = std::max(1.f, first);
    node->Second = std::max(1.f, length - first);
    root->Arrange(root->Rect);
    return true;
}

// ---- Storage ---------------------------------------------------------------
FJson FAreaTree::ToJson() const {
    const std::function<FJson(const Node&)> write = [&](const Node& node) {
        auto json = FJson::Object();
        if (node.Leaf()) { json.Set("editor", node.Editor); return json; }
        json.Set("split", node.Vertical ? "vertical" : "horizontal");
        auto sizes = FJson::Array();
        sizes.Add(double(node.First));
        sizes.Add(double(node.Second));
        json.Set("sizes", std::move(sizes));
        json.Set("first", write(*node.A));
        json.Set("second", write(*node.B));
        return json;
    };
    return write(*root);
}
bool FAreaTree::Read(const FJson& json, std::unique_ptr<Node>& out, int depth, size_t& count, bool& viewport) {
    if (!json.IsObject() || depth > int(MaxAreas)) return false;
    out = std::make_unique<Node>();
    out->Id = nextId++;
    if (const auto& editor = json["editor"].AsString(); !editor.empty()) {
        const auto* type = FindEditorType(editor);
        if (!type || ++count > MaxAreas) return false;
        out->Editor = type->Id;
        if (out->Editor != ViewportEditor) return true;
        if (viewport) return false;
        return viewport = true;
    }
    const auto& split = json["split"].AsString();
    if (split != "vertical" && split != "horizontal") return false;
    out->Vertical = split == "vertical";
    const double first = json["sizes"][size_t(0)].AsNumber(-1), second = json["sizes"][size_t(1)].AsNumber(-1);
    if (!(first >= 1 && first <= MaxPixels && second >= 1 && second <= MaxPixels)) return false;
    out->First = float(first);
    out->Second = float(second);
    return Read(json["first"], out->A, depth + 1, count, viewport) && Read(json["second"], out->B, depth + 1, count, viewport);
}
bool FAreaTree::FromJson(const FJson& json) {
    FAreaTree next;
    size_t count = 0;
    bool viewport = false;
    std::unique_ptr<Node> read;
    if (!next.Read(json, read, 0, count, viewport)) return false;
    next.root = std::move(read);
    next.root->Arrange(root->Rect);
    *this = std::move(next);
    return true;
}

// ---- Workspaces ------------------------------------------------------------
const std::vector<std::string>& WorkspaceTemplates() {
    static const std::vector<std::string> names{"Layout", "Modeling", "Scripting", "Debug"};
    return names;
}
FAreaTree MakeWorkspaceTree(const std::string& name) {
    // Sizes for the default window. Panels keep these pixels, the viewport takes the rest.
    FAreaTree tree;
    tree.Arrange({0, 0, 1920, 978});
    const int view = tree.FindEditor(ViewportEditor);
    if (name == "Modeling") {
        const int properties = tree.Dock(view, EAreaSide::Right, 340, "Properties");
        tree.Dock(properties, EAreaSide::Bottom, 260, "Outliner");
    } else if (name == "Scripting") {
        const int text = tree.Dock(view, EAreaSide::Left, 1000, "Text");
        tree.Dock(text, EAreaSide::Bottom, 240, "Console");
        tree.Dock(view, EAreaSide::Bottom, 400, "Content");
    } else if (name == "Debug") {
        const int side = tree.Dock(view, EAreaSide::Right, 360, "Statistics");
        tree.Dock(side, EAreaSide::Bottom, 300, "Outliner");
        tree.Dock(view, EAreaSide::Bottom, 280, "Console");
    } else {
        const int outliner = tree.Dock(view, EAreaSide::Right, 330, "Outliner");
        tree.Dock(outliner, EAreaSide::Bottom, 610, "Properties");
        tree.Dock(view, EAreaSide::Bottom, 232, "Content");
    }
    return tree;
}
void FWorkspaceLayout::Reset() {
    Workspaces.clear();
    for (const auto& name : WorkspaceTemplates()) {
        FWorkspace workspace;
        workspace.Name = workspace.Template = name;
        workspace.Tree = MakeWorkspaceTree(name);
        workspace.Uid = nextUid++;
        Workspaces.push_back(std::move(workspace));
    }
    Active = 0;
}
void FWorkspaceLayout::ResetCurrent() {
    auto& workspace = Current();
    const auto bounds = workspace.Tree.Bounds();
    workspace.Tree = MakeWorkspaceTree(workspace.Template);
    workspace.Tree.Arrange(bounds);
    workspace.Floating.clear();
    workspace.Maximized = 0;
    // The areas have the IDs of others now.
    workspace.Uid = nextUid++;
}
bool FWorkspaceLayout::Select(int index) {
    if (index < 0 || size_t(index) >= Workspaces.size() || index == Active) return false;
    Active = index;
    return true;
}
std::string FWorkspaceLayout::UniqueName(const std::string& name) const {
    const auto used = [&](const std::string& text) { return std::any_of(Workspaces.begin(), Workspaces.end(), [&](const auto& w) { return w.Name == text; }); };
    if (!used(name)) return name;
    // "Layout 2" continues with "Layout 3".
    auto base = name;
    const auto end = base.find_last_not_of("0123456789");
    if (end != std::string::npos && end + 1 < base.size() && base[end] == ' ') base.erase(end);
    for (int i = 2;; ++i) if (const auto next = base + " " + std::to_string(i); !used(next)) return next;
}
bool FWorkspaceLayout::Add(const std::string& name) {
    if (Workspaces.size() >= MaxWorkspaces) return false;
    FWorkspace workspace;
    const auto& templates = WorkspaceTemplates();
    workspace.Template = std::find(templates.begin(), templates.end(), name) == templates.end() ? templates.front() : name;
    workspace.Name = UniqueName(workspace.Template);
    workspace.Tree = MakeWorkspaceTree(workspace.Template);
    workspace.Uid = nextUid++;
    Workspaces.insert(Workspaces.begin() + ++Active, std::move(workspace));
    return true;
}
bool FWorkspaceLayout::Duplicate() {
    if (Workspaces.size() >= MaxWorkspaces) return false;
    auto copy = Current();
    copy.Name = UniqueName(copy.Name);
    copy.Uid = nextUid++;
    Workspaces.insert(Workspaces.begin() + ++Active, std::move(copy));
    return true;
}
bool FWorkspaceLayout::Rename(const std::string& name) {
    const auto first = name.find_first_not_of(' '), last = name.find_last_not_of(' ');
    if (first == std::string::npos) return false;
    Current().Name = name.substr(first, std::min<size_t>(40, last - first + 1));
    return true;
}
bool FWorkspaceLayout::Remove() {
    if (Workspaces.size() < 2) return false;
    Workspaces.erase(Workspaces.begin() + Active);
    Active = std::min(Active, int(Workspaces.size()) - 1);
    return true;
}

FJson FWorkspaceLayout::ToJson() const {
    auto json = FJson::Object();
    json.Set("version", 1);
    json.Set("active", Active);
    auto list = FJson::Array();
    for (const auto& workspace : Workspaces) {
        auto item = FJson::Object();
        item.Set("name", workspace.Name);
        item.Set("template", workspace.Template);
        item.Set("areas", workspace.Tree.ToJson());
        auto floating = FJson::Array();
        for (const auto& area : workspace.Floating) {
            auto entry = FJson::Object();
            entry.Set("editor", area.Editor);
            auto rect = FJson::Array();
            for (const float value : {area.Rect.X, area.Rect.Y, area.Rect.Width, area.Rect.Height}) rect.Add(double(value));
            entry.Set("rect", std::move(rect));
            floating.Add(std::move(entry));
        }
        if (floating.Size()) item.Set("floating", std::move(floating));
        list.Add(std::move(item));
    }
    json.Set("workspaces", std::move(list));
    return json;
}
bool FWorkspaceLayout::FromJson(const FJson& json) {
    if (!json.IsObject() || json["version"].AsNumber() != 1) return false;
    std::vector<FWorkspace> next;
    const auto& templates = WorkspaceTemplates();
    int active = 0;
    const auto& list = json["workspaces"];
    for (size_t i = 0; i < list.Size() && next.size() < MaxWorkspaces; ++i) {
        const auto& item = list[i];
        FWorkspace workspace;
        workspace.Name = item["name"].AsString().substr(0, 40);
        workspace.Template = item["template"].AsString();
        const bool known = std::find(templates.begin(), templates.end(), workspace.Template) != templates.end();
        if (!workspace.Tree.FromJson(item["areas"])) {
            if (!known) continue;
            workspace.Tree = MakeWorkspaceTree(workspace.Template);
        }
        if (!known) workspace.Template = templates.front();
        if (workspace.Name.empty()) workspace.Name = workspace.Template;
        const auto& floating = item["floating"];
        for (size_t k = 0; k < floating.Size() && k < 8; ++k) {
            const auto* type = FindEditorType(floating[k]["editor"].AsString());
            const auto& rect = floating[k]["rect"];
            float numbers[4];
            bool valid = type && type->Id != std::string(ViewportEditor) && rect.Size() == 4;
            for (size_t n = 0; valid && n < 4; ++n) { const double value = rect[n].AsNumber(-1); valid = value >= 0 && value <= MaxPixels; numbers[n] = float(value); }
            // Negative IDs never meet those of the tree.
            if (valid) workspace.Floating.push_back({-int(k) - 1, type->Id, {numbers[0], numbers[1], std::max(type->MinWidth, numbers[2]), std::max(type->MinHeight, numbers[3])}});
        }
        if (double(i) == json["active"].AsNumber()) active = int(next.size());
        workspace.Uid = nextUid++;
        next.push_back(std::move(workspace));
    }
    if (next.empty()) return false;
    Workspaces = std::move(next);
    Active = active;
    return true;
}
bool FWorkspaceLayout::Load(const std::string& path) { FJson json; return FJson::Load(path, json) && FromJson(json); }
bool FWorkspaceLayout::Save(const std::string& path) const {
    namespace fs = std::filesystem;
    std::error_code error;
    fs::create_directories(fs::path(path).parent_path(), error);
    // A complete copy replaces the file in one step, so a crash never leaves half of it.
    const auto copy = path + ".new";
    if (!ToJson().Save(copy)) { fs::remove(copy, error); return false; }
    fs::rename(copy, path, error);
    if (error) { fs::remove(copy, error); return false; }
    return true;
}
