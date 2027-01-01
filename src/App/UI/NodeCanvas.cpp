#include "App/UI/NodeCanvas.hpp"
#include "App/UI/Colors.hpp"
#include "Slate/Painter.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP;
using namespace BPP::Slate;

namespace {
FSlateFontInfo Font(float size) { FSlateFontInfo f; f.Size = size; return f; }
constexpr float Width = 168, Title = 26, Row = 21, Picture = 76, PinSize = 5;
float Height(const FNodeView& n) { return Title + (n.Subtitle.empty() ? 0 : 17) + (n.Texture == UINT32_MAX ? 0 : Picture) + float(std::max(n.Inputs.size(), n.Outputs.size())) * Row + (n.Free ? 14 : 6); }
glm::vec2 V(FVector2D p) { return {p.X, p.Y}; }
glm::vec2 PinIn(const NodeCanvas& c, const FNodeView& n, int pin, bool output) {
    const auto r = c.NodeRect(n);
    if (n.Free || pin < 0) return {r.X + r.Width / 2, r.Y + r.Height / 2};
    const float top = Title + (n.Subtitle.empty() ? 0 : 17) + (n.Texture == UINT32_MAX ? 0 : Picture) + 3;
    return {output ? r.X + r.Width : r.X, r.Y + (top + (float(pin) + .5f) * Row) * c.Zoom};
}
/** Where the way between two middles leaves the border of a rectangle. */
glm::vec2 Border(const FRect& r, glm::vec2 from, glm::vec2 to) {
    const auto d = to - from;
    const float x = std::abs(d.x) > 1e-4f ? r.Width / 2 / std::abs(d.x) : 1e9f, y = std::abs(d.y) > 1e-4f ? r.Height / 2 / std::abs(d.y) : 1e9f;
    return from + d * std::min({x, y, 1.f});
}
struct FWay { glm::vec2 a, b; };
FWay WayOf(const NodeCanvas& c, const FLinkView& l) {
    const FNodeView *from = nullptr, *to = nullptr;
    for (const auto& n : c.Nodes) { if (n.Id == l.From) from = &n; if (n.Id == l.To) to = &n; }
    if (!from || !to) return {};
    auto a = PinIn(c, *from, l.Output, true), b = PinIn(c, *to, l.Input, false);
    if (!from->Free) return {a, b};
    // Two states often have a connection in each direction, so both lie a little beside the middle.
    const auto d = b - a;
    const float length = glm::length(d);
    const auto side = length > 1 ? glm::vec2(-d.y, d.x) / length * 7.f * c.Zoom : glm::vec2(0);
    const auto x = Border(c.NodeRect(*from), a, b) + side, y = Border(c.NodeRect(*to), b, a) + side;
    return {x, y};
}
void Paint(FPainter& p, SWidget& widget, FRect r) {
    auto& c = static_cast<NodeCanvas&>(*widget.Source);
    c.area = r;
    if (c.wantsFrame && !c.Nodes.empty()) c.Frame();
    const auto begin = p.Position();
    p.Rect(r, ToColor(Colors::Field));
    // Grid: every fifth line is stronger.
    for (int k = 0; k < 2; ++k) {
        const float step = 20 * c.Zoom * (k ? 5.f : 1.f);
        if (step < 8) continue;
        const glm::vec4 color(1, 1, 1, k ? .018f : .006f);
        for (float x = r.X + std::fmod(c.Pan.X, step); x < r.X + r.Width; x += step) if (x >= r.X) p.Rect({std::floor(x), r.Y, 1, r.Height}, color);
        for (float y = r.Y + std::fmod(c.Pan.Y, step); y < r.Y + r.Height; y += step) if (y >= r.Y) p.Rect({r.X, std::floor(y), r.Width, 1}, color);
    }
    const float z = c.Zoom;
    const auto curve = [&](glm::vec2 a, glm::vec2 b, glm::vec4 color, float width) { const float reach = std::clamp(std::abs(b.x - a.x) * .5f, 24.f * z, 160.f * z); p.Spline(a, a + glm::vec2(reach, 0), b - glm::vec2(reach, 0), b, width, color); };
    for (size_t i = 0; i < c.Links.size(); ++i) {
        const auto& l = c.Links[i];
        const auto way = WayOf(c, l);
        const bool chosen = int(i) == c.SelectedLink;
        const auto color = chosen ? ToColor(Colors::Ink) : ToColor(l.Color);
        if (!l.Arrow) { curve(way.a, way.b, color, chosen ? 3.f : 2.f); continue; }
        p.Line(way.a, way.b, chosen ? 3.f : 2.f, color);
        const auto d = way.b - way.a;
        const float length = glm::length(d);
        if (length < 1) continue;
        const auto along = d / length, side = glm::vec2(-along.y, along.x), middle = (way.a + way.b) * .5f + along * 6.f * z;
        p.Polygon({middle, middle - along * 11.f * z + side * 6.f * z, middle - along * 11.f * z - side * 6.f * z}, color);
        if (!l.Label.empty()) p.Text(l.Label, Font(11), middle + side * 9.f * z - glm::vec2(0, 6), Fade(ToColor(Colors::Soft), .9f));
    }
    if (c.drag == NodeCanvas::EDrag::Link) for (const auto& n : c.Nodes) if (n.Id == c.grabbed.node) {
        const auto a = PinIn(c, n, c.grabbed.pin, c.grabbed.output);
        if (n.Free) p.Line(Border(c.NodeRect(n), a, V(c.mouse)), V(c.mouse), 2, ToColor(Colors::Ink));
        else if (c.grabbed.output) curve(a, V(c.mouse), ToColor(Colors::Ink), 2); else curve(V(c.mouse), a, ToColor(Colors::Ink), 2);
    }
    for (const auto& n : c.Nodes) {
        const auto box = c.NodeRect(n);
        if (box.X > r.X + r.Width || box.Y > r.Y + r.Height || box.X + box.Width < r.X || box.Y + box.Height < r.Y) continue;
        // Everything is drawn in its full size and then scaled, so the text fits at every distance.
        const auto mark = p.Position();
        const FRect full{0, 0, Width, Height(n)};
        const bool selected = c.Selected.count(n.Id);
        p.Shadow(full, 7, 8, {0, 0, 0, .45f});
        p.RoundedRect(full, 7, ToColor(Colors::Panel));
        p.RoundedRect({0, 0, Width, Title}, 7, Fade(ToColor(n.Color), .85f));
        p.Rect({0, Title - 7, Width, 7}, Fade(ToColor(n.Color), .85f));
        p.TextIn({9, 0, Width - 18, Title}, n.Title, Font(12), ToColor(Colors::Ink));
        float y = Title;
        if (!n.Subtitle.empty()) { p.TextIn({9, y, Width - 18, 17}, n.Subtitle, Font(11), ToColor(Colors::Muted)); y += 17; }
        if (n.Texture != UINT32_MAX) { p.TexturedBox({Width / 2 - 34, y + 4, 68, 68}, n.Texture, {1, 1, 1, 1}); y += Picture; }
        y += 3;
        for (int side = 0; side < 2; ++side) {
            const auto& pins = side ? n.Outputs : n.Inputs;
            for (size_t i = 0; i < pins.size(); ++i) {
                const float middle = y + (float(i) + .5f) * Row, x = side ? Width : 0;
                const auto color = ToColor(pins[i].Color);
                if (pins[i].Connected) p.Circle({x, middle}, PinSize, color);
                else { p.Circle({x, middle}, PinSize, ToColor(Colors::Field)); p.Arc({x, middle}, PinSize - .8f, 0, 360, 1.6f, color); }
                p.TextIn({side ? Width / 2 : 11, middle - Row / 2, Width / 2 - 11, Row}, pins[i].Name, Font(11), ToColor(Colors::Soft), side ? 2 : 0);
                if (!side && !pins[i].Connected && !pins[i].Value.empty() && n.Outputs.size() <= i) p.TextIn({Width / 2, middle - Row / 2, Width / 2 - 9, Row}, pins[i].Value, Font(11), ToColor(Colors::Muted), 2);
            }
        }
        const auto edge = !n.Error.empty() ? glm::vec4(.95f, .3f, .3f, 1) : selected ? ToColor(Colors::Accent) : n.Active ? glm::vec4(1, .75f, .25f, 1) : glm::vec4(1, 1, 1, .08f);
        p.Outline(full, 7, selected || n.Active || !n.Error.empty() ? 2.f : 1.f, edge);
        p.Transform(mark, {0, 0}, {z, z});
        // The painter scales around a point, and the place is added to every vertex.
        for (size_t v = mark.vertices; v < p.vertices.size(); ++v) p.vertices[v].pos += glm::vec2(box.X, box.Y);
        if (!n.Error.empty() && z > .5f) p.Text(n.Error, Font(11), {box.X, box.Y + box.Height + 5}, {1, .45f, .4f, 1});
    }
    if (c.drag == NodeCanvas::EDrag::Box) {
        const FRect box{std::min(c.start.X, c.mouse.X), std::min(c.start.Y, c.mouse.Y), std::abs(c.start.X - c.mouse.X), std::abs(c.start.Y - c.mouse.Y)};
        p.Rect(box, Fade(ToColor(Colors::Accent), .12f));
        p.Outline(box, 0, 1, ToColor(Colors::Accent));
    }
    if (c.Nodes.empty() && !c.Hint.empty()) p.TextIn({r.X, r.Y + r.Height / 2 - 12, r.Width, 24}, c.Hint, Font(13), ToColor(Colors::Muted), 1);
    p.Clip(begin, r);
}
}

NodeCanvas::NodeCanvas() { static const bool once = (RegisterWidgetPainter(typeid(NodeCanvas), Paint), true); (void)once; }
FVector2D NodeCanvas::ToGraph(FVector2D w) const { return {(w.X - area.X - Pan.X) / Zoom, (w.Y - area.Y - Pan.Y) / Zoom}; }
FRect NodeCanvas::NodeRect(const FNodeView& n) const { return {area.X + Pan.X + n.Place.X * Zoom, area.Y + Pan.Y + n.Place.Y * Zoom, Width * Zoom, Height(n) * Zoom}; }
FVector2D NodeCanvas::PinPlace(uint32_t id, int pin, bool output) const { for (const auto& n : Nodes) if (n.Id == id) { const auto p = PinIn(*this, n, pin, output); return {p.x, p.y}; } return {}; }
void NodeCanvas::Frame() {
    wantsFrame = false;
    if (Nodes.empty() || area.Width < 10) return;
    FVector2D low{1e9f, 1e9f}, high{-1e9f, -1e9f};
    for (const auto& n : Nodes) { low = {std::min(low.X, n.Place.X), std::min(low.Y, n.Place.Y)}; high = {std::max(high.X, n.Place.X + Width), std::max(high.Y, n.Place.Y + Height(n))}; }
    Zoom = std::clamp(std::min((area.Width - 60) / (high.X - low.X), (area.Height - 60) / (high.Y - low.Y)), .25f, 1.f);
    Pan = {(area.Width - (high.X + low.X) * Zoom) / 2, (area.Height - (high.Y + low.Y) * Zoom) / 2};
}
NodeCanvas::FHit NodeCanvas::Find(FVector2D w) const {
    // The last node lies on top.
    for (size_t i = Nodes.size(); i--;) {
        const auto& n = Nodes[i];
        if (!n.Free) for (int side = 0; side < 2; ++side) {
            const auto count = int(side ? n.Outputs.size() : n.Inputs.size());
            for (int k = 0; k < count; ++k) { const auto p = PinIn(*this, n, k, side); if (glm::length(p - V(w)) < std::max(9.f * Zoom, 7.f)) return {n.Id, k, side != 0}; }
        }
        const auto r = NodeRect(n);
        if (!r.Contains(w)) continue;
        // The lower border of a state begins a connection.
        if (n.Free && w.Y > r.Y + r.Height - 14 * Zoom) return {n.Id, 0, true};
        return {n.Id, -1, false};
    }
    return {};
}
int NodeCanvas::FindLink(FVector2D w) const {
    for (size_t i = Links.size(); i--;) {
        const auto way = WayOf(*this, Links[i]);
        const float reach = Links[i].Arrow ? 0 : std::clamp(std::abs(way.b.x - way.a.x) * .5f, 24.f * Zoom, 160.f * Zoom);
        glm::vec2 old = way.a;
        for (int k = 1; k <= 20; ++k) {
            const float t = float(k) / 20, u = 1 - t;
            const auto p = Links[i].Arrow ? glm::mix(way.a, way.b, t) : u * u * u * way.a + 3 * u * u * t * (way.a + glm::vec2(reach, 0)) + 3 * u * t * t * (way.b - glm::vec2(reach, 0)) + t * t * t * way.b;
            const auto d = p - old;
            const float s = std::clamp(glm::dot(V(w) - old, d) / std::max(glm::dot(d, d), 1e-6f), 0.f, 1.f);
            if (glm::length(V(w) - old - d * s) < 6) return int(i);
            old = p;
        }
    }
    return -1;
}
FReply NodeCanvas::OnMouseButtonDown(const FPointerEvent& e) {
    mouse = start = last = e.Position;
    moved = false;
    if (drag != EDrag::None) return FReply::Handled();
    if (e.Button == 2 || e.Button == 1) { drag = EDrag::Pan; return FReply::Handled().CaptureMouse().SetFocus(); }
    const auto hit = Find(e.Position);
    if (e.Alt && hit.pin >= 0) {
        for (const auto& l : std::vector<FLinkView>(Links)) if (hit.output ? l.From == hit.node && l.Output == hit.pin : l.To == hit.node && l.Input == hit.pin) if (OnDisconnect) OnDisconnect(l);
        return FReply::Handled().SetFocus();
    }
    if (hit.pin >= 0) {
        grabbed = hit;
        // A connected input gives its connection to the mouse.
        if (!hit.output) for (const auto& l : std::vector<FLinkView>(Links)) if (l.To == hit.node && l.Input == hit.pin) { grabbed = {l.From, l.Output, true}; if (OnDisconnect) OnDisconnect(l); break; }
        drag = EDrag::Link;
        return FReply::Handled().CaptureMouse().SetFocus();
    }
    if (hit.node) {
        if (e.ClickCount == 2) { if (OnOpen) OnOpen(hit.node); return FReply::Handled().SetFocus(); }
        SelectedLink = -1;
        if (e.Shift || e.Ctrl) { if (!Selected.erase(hit.node)) Selected.insert(hit.node); }
        else if (!Selected.count(hit.node)) Selected = {hit.node};
        if (OnSelected) OnSelected();
        before.clear();
        for (const auto& n : Nodes) if (Selected.count(n.Id)) before.emplace_back(n.Id, n.Place);
        drag = EDrag::Move;
        return FReply::Handled().CaptureMouse().SetFocus();
    }
    SelectedLink = FindLink(e.Position);
    if (!e.Shift) Selected.clear();
    if (OnSelected) OnSelected();
    if (SelectedLink < 0) { drag = EDrag::Box; return FReply::Handled().CaptureMouse().SetFocus(); }
    return FReply::Handled().SetFocus();
}
FReply NodeCanvas::OnMouseMove(const FPointerEvent& e) {
    const FVector2D step{e.Position.X - last.X, e.Position.Y - last.Y};
    mouse = last = e.Position;
    if (drag == EDrag::None) return FReply::Unhandled();
    if (std::abs(mouse.X - start.X) + std::abs(mouse.Y - start.Y) > 3) moved = true;
    if (drag == EDrag::Pan) Pan = Pan + step;
    if (drag == EDrag::Move && moved) for (auto& n : Nodes) for (const auto& [id, place] : before) if (n.Id == id) {
        const auto snap = [&](float v) { return e.Ctrl ? v : std::round(v / 10) * 10; };
        n.Place = {snap(place.X + (mouse.X - start.X) / Zoom), snap(place.Y + (mouse.Y - start.Y) / Zoom)};
    }
    return FReply::Handled();
}
FReply NodeCanvas::OnMouseButtonUp(const FPointerEvent& e) {
    const auto was = std::exchange(drag, EDrag::None);
    mouse = e.Position;
    if (was == EDrag::Pan && !moved && e.Button == 1) {
        if (const auto hit = Find(e.Position); hit.node && !Selected.count(hit.node)) { Selected = {hit.node}; if (OnSelected) OnSelected(); }
        if (OnMenu) OnMenu(ToGraph(e.Position), 0, 0, true);
    }
    if (was == EDrag::Move && moved && OnMoved) { std::vector<uint32_t> ids; for (const auto& b : before) ids.push_back(b.first); OnMoved(ids); }
    if (was == EDrag::Link) {
        const auto hit = Find(e.Position);
        const FNodeView* from = nullptr;
        for (const auto& n : Nodes) if (n.Id == grabbed.node) from = &n;
        if (from && from->Free) { if (hit.node && hit.node != grabbed.node && OnConnect) OnConnect(grabbed.node, 0, hit.node, 0); }
        else if (hit.pin >= 0 && hit.output != grabbed.output && OnConnect) grabbed.output ? OnConnect(grabbed.node, grabbed.pin, hit.node, hit.pin) : OnConnect(hit.node, hit.pin, grabbed.node, grabbed.pin);
        else if (!hit.node && moved && OnMenu) OnMenu(ToGraph(e.Position), grabbed.node, grabbed.pin, grabbed.output);
    }
    if (was == EDrag::Box && moved) {
        const FRect box{std::min(start.X, mouse.X), std::min(start.Y, mouse.Y), std::abs(start.X - mouse.X), std::abs(start.Y - mouse.Y)};
        for (const auto& n : Nodes) if (const auto r = Intersect(NodeRect(n), box); r.Width > 0 && r.Height > 0) Selected.insert(n.Id);
        if (OnSelected) OnSelected();
    }
    return FReply::Handled();
}
FReply NodeCanvas::OnMouseWheel(const FPointerEvent& e) {
    const auto place = ToGraph(e.Position);
    Zoom = std::clamp(Zoom * std::pow(1.15f, e.WheelDelta), .2f, 2.f);
    Pan = {e.Position.X - area.X - place.X * Zoom, e.Position.Y - area.Y - place.Y * Zoom};
    return FReply::Handled();
}
FReply NodeCanvas::OnKeyDown(const FKeyEvent& e) {
    const auto command = [&](const char* name) { if (OnCommand) OnCommand(name); return FReply::Handled(); };
    if (e.Key == VK_DELETE || e.Key == VK_BACK) {
        if (SelectedLink >= 0 && size_t(SelectedLink) < Links.size()) { const auto l = Links[size_t(SelectedLink)]; SelectedLink = -1; if (OnDisconnect) OnDisconnect(l); }
        else if (!Selected.empty() && OnDelete) OnDelete({Selected.begin(), Selected.end()});
        return FReply::Handled();
    }
    if (e.Key == VK_HOME || (e.Key == 'F' && !e.Ctrl)) { Frame(); return FReply::Handled(); }
    if (e.Key == VK_SPACE || e.Key == VK_TAB) { if (OnMenu) OnMenu(ToGraph(area.Contains(mouse) ? mouse : FVector2D(area.X + area.Width / 2, area.Y + area.Height / 2)), 0, 0, true); return FReply::Handled(); }
    if (!e.Ctrl) return FReply::Unhandled();
    if (e.Key == 'A') { for (const auto& n : Nodes) Selected.insert(n.Id); if (OnSelected) OnSelected(); return FReply::Handled(); }
    if (e.Key == 'C') return command("Copy");
    if (e.Key == 'V') return command("Paste");
    if (e.Key == 'D') return command("Duplicate");
    if (e.Key == 'Z') return command(e.Shift ? "Redo" : "Undo");
    if (e.Key == 'Y') return command("Redo");
    if (e.Key == 'S') return command("Save");
    return FReply::Unhandled();
}
