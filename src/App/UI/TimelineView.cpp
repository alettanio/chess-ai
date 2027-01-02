#include "App/UI/TimelineView.hpp"
#include "App/UI/Colors.hpp"
#include "Slate/Painter.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP;
using namespace BPP::Slate;

namespace {
FSlateFontInfo Font(float size) { FSlateFontInfo f; f.Size = size; return f; }
glm::vec4 White(float alpha) { return {1, 1, 1, alpha}; }
std::string Short(float v, int digits = 2) { char text[24]; std::snprintf(text, sizeof text, "%.*f", digits, double(v)); return text; }
/** Distance between marks that leaves room for their text. */
float StepOf(float perPixel, float pixels) { const float wanted = std::max(perPixel * pixels, 1e-5f), base = std::pow(10.f, std::floor(std::log10(wanted))); for (const float k : {1.f, 2.f, 5.f, 10.f}) if (base * k >= wanted) return base * k; return base * 10; }
void Diamond(FPainter& p, glm::vec2 c, float r, glm::vec4 color) { p.Polygon({{c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}}, color); }

void PaintTimeline(FPainter& p, SWidget& node, FRect r) {
    auto& t = static_cast<TimelineView&>(*node.Source);
    t.area = r;
    const auto begin = p.Position();
    p.Rect(r, ToColor(Colors::Field));
    const float left = r.X + TimelineView::Names, top = r.Y + TimelineView::Ruler;
    const auto keysFrom = p.Position();
    for (int i = 0; i < int(t.Rows.size()); ++i) {
        const float y = t.RowY(i);
        if (y + TimelineView::RowHeight < top || y > r.Y + r.Height) continue;
        const auto& row = t.Rows[size_t(i)];
        if (i == t.Selected) p.Rect({r.X, y, r.Width, TimelineView::RowHeight}, Fade(ToColor(Colors::Accent), .16f));
        else if (i % 2) p.Rect({r.X, y, r.Width, TimelineView::RowHeight}, White(.012f));
        const float middle = y + TimelineView::RowHeight / 2;
        for (size_t k = 0; k < row.Times.size(); ++k) {
            const float x = t.ToX(row.Times[k]);
            const bool chosen = t.Keys.count({i, int(k)});
            const auto color = chosen ? ToColor(Colors::Ink) : row.Kind == FTimeRow::EKind::Event ? glm::vec4(.95f, .65f, .2f, 1) : row.Kind == FTimeRow::EKind::Curve ? ToColor(Colors::AxisY) : ToColor(Colors::Accent);
            if (k < row.Lengths.size() && row.Lengths[k] > 0) p.RoundedRect({x, middle - 5, std::max(3.f, t.ToX(row.Times[k] + row.Lengths[k]) - x), 10}, 3, Fade(color, .4f));
            if (x < left - 6 || x > r.X + r.Width + 6) continue;
            Diamond(p, {x, middle}, chosen ? 5.5f : 4.5f, color);
            if (k < row.Labels.size()) p.Text(row.Labels[k], Font(10), {x + 8, middle - 6}, ToColor(Colors::Soft));
        }
    }
    p.Clip(keysFrom, {r.X, top, r.Width, std::max(0.f, r.Height - TimelineView::Ruler)});
    // The names lie over keys that were scrolled below them.
    const auto namesFrom = p.Position();
    p.Rect({r.X, r.Y, TimelineView::Names, r.Height}, ToColor(Colors::Panel));
    for (int i = 0; i < int(t.Rows.size()); ++i) {
        const float y = t.RowY(i);
        if (y + TimelineView::RowHeight < top || y > r.Y + r.Height) continue;
        const auto& row = t.Rows[size_t(i)];
        if (i == t.Selected) p.Rect({r.X, y, TimelineView::Names, TimelineView::RowHeight}, ToColor(Colors::AccentDark));
        const float indent = 8 + float(std::min(row.Depth, 9)) * 7;
        p.TextIn({r.X + indent, y, TimelineView::Names - indent - 6, TimelineView::RowHeight}, row.Name, Font(11), ToColor(row.Times.empty() ? Colors::Muted : Colors::Ink));
    }
    p.Clip(namesFrom, {r.X, top, r.Width, std::max(0.f, r.Height - TimelineView::Ruler)});
    // Ruler
    p.Rect({r.X, r.Y, r.Width, TimelineView::Ruler}, ToColor(Colors::Raised));
    const float perPixel = t.ToTime(left + 1) - t.ToTime(left), step = StepOf(perPixel, 58);
    const auto rulerFrom = p.Position();
    for (float s = std::max(0.f, std::floor(t.ToTime(left) / step) * step); s <= t.Length + step * .5f; s += step) {
        const float x = t.ToX(s);
        if (x > r.X + r.Width) break;
        p.Rect({x, r.Y + 13, 1, 9}, White(.3f));
        p.Text(Short(s, step < .1f ? 2 : 1), Font(10), {x + 3, r.Y + 3}, ToColor(Colors::Muted));
        p.Rect({x, top, 1, r.Height}, White(.03f));
    }
    const float end = t.ToX(t.Length);
    p.Rect({end, r.Y, r.X + r.Width - end, r.Height}, glm::vec4(0, 0, 0, .35f));
    const float now = t.ToX(t.Time);
    p.Rect({now - .5f, r.Y, 1.5f, r.Height}, ToColor(Colors::Danger));
    p.Polygon({{now - 5, r.Y}, {now + 5, r.Y}, {now + 5, r.Y + 7}, {now, r.Y + 13}, {now - 5, r.Y + 7}}, ToColor(Colors::Danger));
    p.Clip(rulerFrom, {left, r.Y, std::max(0.f, r.Width - TimelineView::Names), r.Height});
    p.TextIn({r.X + 8, r.Y, TimelineView::Names - 12, TimelineView::Ruler}, Short(t.Time, 3) + " s   " + std::to_string(int(std::lround(t.Time * t.Rate))), Font(11), ToColor(Colors::Soft));
    if (t.drag == TimelineView::EDrag::Box) { const FRect box{std::min(t.from.X, t.mouse.X), std::min(t.from.Y, t.mouse.Y), std::abs(t.from.X - t.mouse.X), std::abs(t.from.Y - t.mouse.Y)}; p.Rect(box, Fade(ToColor(Colors::Accent), .12f)); p.Outline(box, 0, 1, ToColor(Colors::Accent)); }
    p.Clip(begin, r);
}
void PaintCurves(FPainter& p, SWidget& node, FRect r) {
    auto& c = static_cast<CurveView&>(*node.Source);
    c.area = r;
    const auto begin = p.Position();
    p.Rect(r, ToColor(Colors::Field));
    if (c.Fit) {
        float low = 1e30f, high = -1e30f;
        for (const auto& l : c.Lines) { for (const float v : l.Values) { low = std::min(low, v); high = std::max(high, v); } if (l.Sample) for (int i = 0; i <= 40; ++i) { const float v = l.Sample(c.Length * float(i) / 40); low = std::min(low, v); high = std::max(high, v); } }
        if (low > high) { low = 0; high = 1; }
        const float room = std::max((high - low) * .15f, high - low < 1e-4f ? .5f : 0.f);
        c.Low = low - room;
        c.High = high + room;
    }
    const float step = StepOf((c.High - c.Low) / std::max(r.Height, 1.f), 26);
    for (float v = std::ceil(c.Low / step) * step; v < c.High; v += step) { const float y = c.At(0, v).y; p.Rect({r.X, y, r.Width, 1}, White(std::abs(v) < step * .01f ? .09f : .03f)); p.Text(Short(v, step < .1f ? 2 : step < 1 ? 1 : 0), Font(10), {r.X + 5, y - 13}, ToColor(Colors::Muted)); }
    for (size_t i = 0; i < c.Lines.size(); ++i) {
        const auto& l = c.Lines[i];
        const auto color = ToColor(l.Color);
        if (l.Sample) {
            std::vector<glm::vec2> points;
            const int count = std::clamp(int(r.Width / 5), 8, 400);
            for (int k = 0; k <= count; ++k) { const float t = c.Length * float(k) / float(count); points.push_back(c.At(t, l.Sample(t))); }
            p.Polyline(points, 1.6f, color);
        }
        for (size_t k = 0; k < l.Times.size(); ++k) { const auto at = c.At(l.Times[k], l.Values[k]); const bool picked = c.Picked == std::pair<int, int>(int(i), int(k)); p.Circle(at, picked ? 5.f : 3.5f, picked ? ToColor(Colors::Ink) : color); }
        p.Text(l.Name, Font(11), {r.X + r.Width - 74 , r.Y + 6 + float(i) * 15}, color);
    }
    p.Rect({c.At(c.Time, 0).x - .5f, r.Y, 1.5f, r.Height}, Fade(ToColor(Colors::Danger), .8f));
    if (c.Lines.empty()) p.TextIn(r, "Choose a bone or curve with keys", Font(12), ToColor(Colors::Muted), 1);
    p.Clip(begin, r);
}
void PaintSpace(FPainter& p, SWidget& node, FRect r) {
    auto& s = static_cast<SpaceView&>(*node.Source);
    s.area = r;
    const auto begin = p.Position();
    p.Rect(r, ToColor(Colors::Field));
    const auto low = s.At(s.Low), high = s.At(s.High);
    for (int i = 0; i <= 4; ++i) { const float x = low.x + (high.x - low.x) * float(i) / 4, y = low.y + (high.y - low.y) * float(i) / 4; p.Rect({x, high.y, 1, std::max(1.f, low.y - high.y)}, White(.05f)); if (!s.Line) p.Rect({low.x, y, high.x - low.x, 1}, White(.05f)); }
    p.TextIn({r.X, r.Y + r.Height - 18, r.Width, 16}, s.X + "   " + Short(s.Low.x) + " to " + Short(s.High.x), Font(11), ToColor(Colors::Muted), 1);
    if (!s.Line) p.Text(s.Y, Font(11), {r.X + 6, r.Y + 5}, ToColor(Colors::Muted));
    for (size_t i = 0; i < s.Points.size(); ++i) {
        const auto at = s.At(s.Points[i].Place);
        p.Circle(at, 5 + 9 * s.Points[i].Weight, Fade(ToColor(Colors::Accent), .22f));
        Diamond(p, at, int(i) == s.Selected ? 7.f : 5.5f, int(i) == s.Selected ? ToColor(Colors::Ink) : ToColor(Colors::Accent));
        p.Text(s.Points[i].Name, Font(10), at + glm::vec2(9, -13), ToColor(Colors::Soft));
    }
    const auto now = s.At(s.Value);
    p.Line(now - glm::vec2(8, 0), now + glm::vec2(8, 0), 1.6f, ToColor(Colors::Danger));
    p.Line(now - glm::vec2(0, 8), now + glm::vec2(0, 8), 1.6f, ToColor(Colors::Danger));
    p.Clip(begin, r);
}
}

// ---- Time line ---------------------------------------------------------------
TimelineView::TimelineView() { static const bool once = (RegisterWidgetPainter(typeid(TimelineView), PaintTimeline), true); (void)once; }
float TimelineView::ToX(float time) const { const float width = std::max(area.Width - Names - 16, 1.f), scale = Zoom > 0 ? Zoom : width / std::max(Length, 1e-3f); return area.X + Names + 6 + (time - Start) * scale; }
float TimelineView::ToTime(float x) const { const float width = std::max(area.Width - Names - 16, 1.f), scale = Zoom > 0 ? Zoom : width / std::max(Length, 1e-3f); return (x - area.X - Names - 6) / scale + Start; }
float TimelineView::RowY(int row) const { return area.Y + Ruler + float(row) * RowHeight - Scroll; }
void TimelineView::Reveal(int row) { const float y = float(row) * RowHeight, height = std::max(area.Height - Ruler, RowHeight); if (y < Scroll) Scroll = y; else if (y + RowHeight > Scroll + height) Scroll = y + RowHeight - height; }
float TimelineView::Snap(float time) const { return Rate > 0 ? std::round(time * Rate) / Rate : time; }
std::pair<int, int> TimelineView::KeyAt(FVector2D m) const {
    if (m.Y < area.Y + Ruler || m.X < area.X + Names) return {-1, -1};
    const int row = int((m.Y - area.Y - Ruler + Scroll) / RowHeight);
    if (row < 0 || row >= int(Rows.size())) return {-1, -1};
    int best = -1;
    float distance = 7;
    for (size_t k = 0; k < Rows[size_t(row)].Times.size(); ++k) if (const float d = std::abs(ToX(Rows[size_t(row)].Times[k]) - m.X); d < distance) { distance = d; best = int(k); }
    return {row, best};
}
FReply TimelineView::OnMouseButtonDown(const FPointerEvent& e) {
    from = mouse = e.Position;
    moved = false;
    last = 0;
    if (e.Button == 2) { drag = EDrag::Pan; return FReply::Handled().CaptureMouse().SetFocus(); }
    if (e.Button != 0) return FReply::Handled().SetFocus();
    if (e.Position.Y < area.Y + Ruler) { drag = EDrag::Time; if (OnTime) OnTime(std::clamp(Snap(ToTime(e.Position.X)), 0.f, Length)); return FReply::Handled().CaptureMouse().SetFocus(); }
    const auto [row, key] = KeyAt(e.Position);
    const int named = e.Position.X < area.X + Names ? int((e.Position.Y - area.Y - Ruler + Scroll) / RowHeight) : row;
    if (named >= 0 && named < int(Rows.size()) && named != Selected) { Selected = named; if (OnRow) OnRow(named); }
    if (key >= 0) {
        if (e.Shift || e.Ctrl) { if (!Keys.erase({row, key})) Keys.insert({row, key}); }
        else if (!Keys.count({row, key})) Keys = {{row, key}};
        drag = EDrag::Keys;
        return FReply::Handled().CaptureMouse().SetFocus();
    }
    if (e.ClickCount == 2 && row >= 0) { if (OnAdd) OnAdd(row, std::clamp(Snap(ToTime(e.Position.X)), 0.f, Length)); return FReply::Handled().SetFocus(); }
    if (!e.Shift) Keys.clear();
    if (e.Position.X >= area.X + Names) { drag = EDrag::Box; return FReply::Handled().CaptureMouse().SetFocus(); }
    return FReply::Handled().SetFocus();
}
FReply TimelineView::OnMouseMove(const FPointerEvent& e) {
    const auto old = mouse;
    mouse = e.Position;
    if (drag == EDrag::None) return FReply::Unhandled();
    if (std::abs(mouse.X - from.X) + std::abs(mouse.Y - from.Y) > 3) moved = true;
    if (drag == EDrag::Time && OnTime) OnTime(std::clamp(Snap(ToTime(mouse.X)), 0.f, Length));
    if (drag == EDrag::Pan) { Start = std::max(0.f, Start - (ToTime(mouse.X) - ToTime(old.X))); Scroll = std::clamp(Scroll - (mouse.Y - old.Y), 0.f, std::max(0.f, float(Rows.size()) * RowHeight - area.Height + Ruler)); }
    if (drag == EDrag::Keys && moved && OnMove) if (const float by = Snap(ToTime(mouse.X) - ToTime(from.X)); by != last) { last = by; OnMove(by, false); }
    return FReply::Handled();
}
FReply TimelineView::OnMouseButtonUp(const FPointerEvent& e) {
    const auto was = std::exchange(drag, EDrag::None);
    mouse = e.Position;
    if (was == EDrag::Keys && moved && OnMove) OnMove(last, true);
    if (was == EDrag::Box && moved) {
        const FRect box{std::min(from.X, mouse.X), std::min(from.Y, mouse.Y), std::abs(from.X - mouse.X), std::abs(from.Y - mouse.Y)};
        for (int i = 0; i < int(Rows.size()); ++i) for (size_t k = 0; k < Rows[size_t(i)].Times.size(); ++k) if (box.Contains({ToX(Rows[size_t(i)].Times[k]), RowY(i) + RowHeight / 2})) Keys.insert({i, int(k)});
    }
    return FReply::Handled();
}
FReply TimelineView::OnMouseWheel(const FPointerEvent& e) {
    if (e.Ctrl) {
        const float time = ToTime(e.Position.X), whole = std::max(area.Width - Names - 16, 1.f) / std::max(Length, 1e-3f);
        Zoom = std::clamp((Zoom > 0 ? Zoom : whole) * std::pow(1.2f, e.WheelDelta), whole, whole * 60);
        if (Zoom <= whole * 1.001f) Zoom = Start = 0; else Start = std::max(0.f, time - (e.Position.X - area.X - Names - 6) / Zoom);
    } else Scroll = std::clamp(Scroll - e.WheelDelta * RowHeight * 3, 0.f, std::max(0.f, float(Rows.size()) * RowHeight - area.Height + Ruler));
    return FReply::Handled();
}
FReply TimelineView::OnKeyDown(const FKeyEvent& e) {
    const auto command = [&](const char* name) { if (OnCommand) OnCommand(name); return FReply::Handled(); };
    if (e.Key == VK_DELETE) { if (OnDelete) OnDelete(); return FReply::Handled(); }
    if (e.Key == VK_SPACE) return command("Play");
    if ((e.Key == VK_LEFT || e.Key == VK_RIGHT) && OnTime) { OnTime(std::clamp(Snap(Time) + (e.Key == VK_LEFT ? -1 : 1) / std::max(Rate, 1.f), 0.f, Length)); return FReply::Handled(); }
    if (e.Key == VK_HOME && OnTime) { OnTime(0); return FReply::Handled(); }
    if (e.Key == VK_END && OnTime) { OnTime(Length); return FReply::Handled(); }
    if (!e.Ctrl) return FReply::Unhandled();
    if (e.Key == 'A') { for (int i = 0; i < int(Rows.size()); ++i) for (size_t k = 0; k < Rows[size_t(i)].Times.size(); ++k) Keys.insert({i, int(k)}); return FReply::Handled(); }
    if (e.Key == 'C') return command("Copy");
    if (e.Key == 'V') return command("Paste");
    if (e.Key == 'Z') return command(e.Shift ? "Redo" : "Undo");
    if (e.Key == 'Y') return command("Redo");
    if (e.Key == 'S') return command("Save");
    return FReply::Unhandled();
}

// ---- Curves ------------------------------------------------------------------
CurveView::CurveView() { static const bool once = (RegisterWidgetPainter(typeid(CurveView), PaintCurves), true); (void)once; }
glm::vec2 CurveView::At(float time, float value) const { return {area.X + 40 + time / std::max(Length, 1e-3f) * std::max(area.Width - 56, 1.f), area.Y + area.Height - (value - Low) / std::max(High - Low, 1e-6f) * area.Height}; }
std::pair<float, float> CurveView::Values(FVector2D m) const { return {(m.X - area.X - 40) / std::max(area.Width - 56, 1.f) * Length, Low + (area.Y + area.Height - m.Y) / std::max(area.Height, 1.f) * (High - Low)}; }
FReply CurveView::OnMouseButtonDown(const FPointerEvent& e) {
    last = e.Position;
    if (e.Button == 2) { drag = EDrag::Pan; Fit = false; return FReply::Handled().CaptureMouse().SetFocus(); }
    if (e.Button != 0) return FReply::Handled().SetFocus();
    Picked = {-1, -1};
    float best = 9;
    for (size_t i = 0; i < Lines.size(); ++i) for (size_t k = 0; k < Lines[i].Times.size(); ++k) if (const float d = glm::length(At(Lines[i].Times[k], Lines[i].Values[k]) - glm::vec2(e.Position.X, e.Position.Y)); d < best) { best = d; Picked = {int(i), int(k)}; }
    if (Picked.first >= 0) { drag = EDrag::Key; Fit = false; return FReply::Handled().CaptureMouse().SetFocus(); }
    const auto [time, value] = Values(e.Position);
    if (e.ClickCount == 2 && !Lines.empty() && OnAdd) {
        // The closest line gets the key.
        int line = 0;
        for (size_t i = 1; i < Lines.size(); ++i) if (Lines[i].Sample && std::abs(Lines[i].Sample(time) - value) < std::abs(Lines[size_t(line)].Sample(time) - value)) line = int(i);
        OnAdd(line, std::clamp(time, 0.f, Length), value);
        return FReply::Handled().SetFocus();
    }
    drag = EDrag::Time;
    if (OnTime) OnTime(std::clamp(time, 0.f, Length));
    return FReply::Handled().CaptureMouse().SetFocus();
}
FReply CurveView::OnMouseMove(const FPointerEvent& e) {
    if (drag == EDrag::None) return FReply::Unhandled();
    const auto [time, value] = Values(e.Position);
    if (drag == EDrag::Time && OnTime) OnTime(std::clamp(time, 0.f, Length));
    if (drag == EDrag::Pan) { const float by = (e.Position.Y - last.Y) / std::max(area.Height, 1.f) * (High - Low); Low += by; High += by; }
    if (drag == EDrag::Key && OnKey && Picked.first < int(Lines.size())) OnKey(Picked.first, Picked.second, std::clamp(Rate > 0 ? std::round(time * Rate) / Rate : time, 0.f, Length), value, false);
    last = e.Position;
    return FReply::Handled();
}
FReply CurveView::OnMouseButtonUp(const FPointerEvent&) { if (std::exchange(drag, EDrag::None) == EDrag::Key && OnKey) OnKey(-1, -1, 0, 0, true); return FReply::Handled(); }
FReply CurveView::OnMouseWheel(const FPointerEvent& e) {
    const float value = Values(e.Position).second, scale = std::pow(.85f, e.WheelDelta);
    Fit = false;
    Low = value + (Low - value) * scale;
    High = value + (High - value) * scale;
    return FReply::Handled();
}
FReply CurveView::OnKeyDown(const FKeyEvent& e) {
    if (e.Key == VK_DELETE && Picked.first >= 0 && OnDelete) { const auto picked = std::exchange(Picked, {-1, -1}); OnDelete(picked.first, picked.second); return FReply::Handled(); }
    if (e.Key == 'F' && !e.Ctrl) { Fit = true; return FReply::Handled(); }
    return FReply::Unhandled();
}

// ---- Blend space ---------------------------------------------------------------
SpaceView::SpaceView() { static const bool once = (RegisterWidgetPainter(typeid(SpaceView), PaintSpace), true); (void)once; }
glm::vec2 SpaceView::At(glm::vec2 v) const {
    const auto t = (v - Low) / glm::max(High - Low, glm::vec2(1e-5f));
    return {area.X + 24 + t.x * std::max(area.Width - 90, 1.f), Line ? area.Y + area.Height / 2 : area.Y + area.Height - 30 - t.y * std::max(area.Height - 60, 1.f)};
}
glm::vec2 SpaceView::From(FVector2D m) const {
    const glm::vec2 t((m.X - area.X - 24) / std::max(area.Width - 90, 1.f), Line ? 0 : (area.Y + area.Height - 30 - m.Y) / std::max(area.Height - 60, 1.f));
    return Low + glm::clamp(t, glm::vec2(0), glm::vec2(1)) * (High - Low);
}
FReply SpaceView::OnMouseButtonDown(const FPointerEvent& e) {
    if (e.Button != 0) return FReply::Unhandled();
    held = -1;
    for (size_t i = 0; i < Points.size(); ++i) if (glm::length(At(Points[i].Place) - glm::vec2(e.Position.X, e.Position.Y)) < 9) held = int(i);
    if (held >= 0) { Selected = held; if (OnSelect) OnSelect(held); }
    else { value = true; if (OnValue) OnValue(From(e.Position)); }
    return FReply::Handled().CaptureMouse();
}
FReply SpaceView::OnMouseMove(const FPointerEvent& e) {
    if (held >= 0 && OnPoint) OnPoint(held, From(e.Position), false);
    else if (value && OnValue) OnValue(From(e.Position));
    else return FReply::Unhandled();
    return FReply::Handled();
}
FReply SpaceView::OnMouseButtonUp(const FPointerEvent& e) { if (held >= 0 && OnPoint) OnPoint(held, From(e.Position), true); held = -1; value = false; return FReply::Handled(); }
