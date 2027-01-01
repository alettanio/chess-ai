#include "Slate/Painter.hpp"
#include "Slate/Icons.hpp"
#include "PWidget/TextEdit.hpp"
#include <chrono>
#include <cmath>

namespace BPP::Slate {
namespace {
const hvec2 flat = PackHalf2x16Bits(glm::vec2(0.0f));
glm::vec2 Uv(const hvec2& packed) { return glm::unpackHalf2x16(uint32_t(packed.x) | (uint32_t(packed.y) << 16)); }
Vertex_hud Mix(const Vertex_hud& a, const Vertex_hud& b, float t) {
    return {glm::mix(a.pos, b.pos, t), PackHalf2x16Bits(glm::mix(Uv(a.uv), Uv(b.uv), t)), glm::mix(a.color, b.color, t)};
}
double nextRepaint = 1e300;
bool focusOutline = false;
}

double AnimationTime() {
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}
void RequestRepaint(double delay) { nextRepaint = std::min(nextRepaint, AnimationTime() + delay); }
bool IsRepaintDue() { return AnimationTime() >= nextRepaint; }
void ResetRepaint() { nextRepaint = 1e300; }
void SetFocusOutlineVisible(bool visible) { focusOutline = visible; }
bool IsFocusOutlineVisible() { return focusOutline; }

void FPainter::Rect(FRect r, glm::vec4 color) { Gradient(r, color, color, color, color); }
void FPainter::Gradient(FRect r, glm::vec4 a, glm::vec4 b, glm::vec4 c, glm::vec4 d) {
    if (r.Width <= 0 || r.Height <= 0 || std::max({a.a, b.a, c.a, d.a}) * opacity <= 0.001f || !Reserve(4)) return;
    if (pixelScale != 1) {
        // A thin line between two pixels would disappear.
        const float x = std::round(r.X * pixelScale), y = std::round(r.Y * pixelScale);
        const float right = std::max(x + 1, std::round((r.X + r.Width) * pixelScale)), bottom = std::max(y + 1, std::round((r.Y + r.Height) * pixelScale));
        r = {x / pixelScale, y / pixelScale, (right - x) / pixelScale, (bottom - y) / pixelScale};
    }
    const auto base = uint16_t(vertices.size());
    for (auto* color : {&a, &b, &c, &d}) color->a *= opacity;
    vertices.push_back({{r.X, r.Y}, flat, a});
    vertices.push_back({{r.X + r.Width, r.Y}, flat, b});
    vertices.push_back({{r.X + r.Width, r.Y + r.Height}, flat, c});
    vertices.push_back({{r.X, r.Y + r.Height}, flat, d});
    for (const int i : {0, 1, 2, 0, 2, 3}) indices.push_back(uint16_t(base + i));
}
void FPainter::TexturedBox(FRect r, uint32_t texture, glm::vec4 color) {
    if (r.Width <= 0 || r.Height <= 0 || !Reserve(4)) return;
    const auto base = uint16_t(vertices.size());
    color.r = float(texture);
    color.a *= opacity;
    for (int k = 0; k < 4; ++k) {
        const bool right = k == 1 || k == 2, bottom = k >= 2;
        // UVs in [-4,-3] select a bindless texture stored in the red channel.
        vertices.push_back({{r.X + (right ? r.Width : 0), r.Y + (bottom ? r.Height : 0)}, PackHalf2x16Bits({right ? -4.0f : -3.0f, bottom ? 1.0f : 0.0f}), color});
    }
    for (const int i : {0, 1, 2, 0, 2, 3}) indices.push_back(uint16_t(base + i));
}

std::vector<glm::vec2> RoundedPath(FRect r, float radius) {
    radius = std::min({std::max(0.0f, radius), r.Width * 0.5f, r.Height * 0.5f});
    if (radius < 0.5f) return {{r.X, r.Y}, {r.X + r.Width, r.Y}, {r.X + r.Width, r.Y + r.Height}, {r.X, r.Y + r.Height}};
    const int steps = std::clamp(int(radius * 0.6f) + 2, 3, 12);
    std::vector<glm::vec2> path;
    path.reserve(size_t(steps + 1) * 4);
    for (int corner = 0; corner < 4; ++corner) {
        // Clockwise from the top left corner.
        const glm::vec2 center{corner == 0 || corner == 3 ? r.X + radius : r.X + r.Width - radius, corner < 2 ? r.Y + radius : r.Y + r.Height - radius};
        for (int i = 0; i <= steps; ++i) {
            const float angle = (float(corner) + 2.0f + float(i) / float(steps)) * 1.57079633f;
            path.push_back(center + radius * glm::vec2(std::cos(angle), std::sin(angle)));
        }
    }
    return path;
}
void FPainter::FilledShape(const std::vector<glm::vec2>& outline, glm::vec4 color) {
    const size_t count = outline.size();
    color.a *= opacity;
    if (count < 3 || color.a <= 0.001f || !Reserve(count * 2)) return;
    float area = 0;
    for (size_t i = 0; i < count; ++i) { const auto &a = outline[i], &b = outline[(i + 1) % count]; area += a.x * b.y - b.x * a.y; }
    const float side = area > 0 ? 1.0f : -1.0f;
    const auto base = uint16_t(vertices.size());
    const auto clear = Fade(color, 0);
    for (size_t i = 0; i < count; ++i) {
        const auto &before = outline[(i + count - 1) % count], &at = outline[i], &after = outline[(i + 1) % count];
        auto normal = [&](glm::vec2 d) { const float l = glm::length(d); return l > 1e-5f ? side * glm::vec2(d.y, -d.x) / l : glm::vec2(0); };
        auto n = normal(at - before) + normal(after - at);
        const float length = glm::length(n);
        n = length > 1e-4f ? n / length : glm::vec2(0);
        // Half of the fringe lies inside, so the visible size does not change.
        vertices.push_back({at - n * 0.5f, flat, color});
        vertices.push_back({at + n * 0.5f, flat, clear});
    }
    for (size_t i = 1; i + 1 < count; ++i) for (const size_t k : {size_t(0), i, i + 1}) indices.push_back(uint16_t(base + k * 2));
    for (size_t i = 0; i < count; ++i) {
        const auto a = uint16_t(base + i * 2), b = uint16_t(base + ((i + 1) % count) * 2);
        for (const uint16_t k : {a, uint16_t(a + 1), uint16_t(b + 1), a, uint16_t(b + 1), b}) indices.push_back(k);
    }
}
void FPainter::Polygon(const std::vector<glm::vec2>& points, glm::vec4 color) { FilledShape(points, color); }
void FPainter::RoundedRect(FRect r, float radius, glm::vec4 color) {
    if (r.Width <= 0 || r.Height <= 0) return;
    // Straight edges lie on whole pixels and need no fringe.
    if (std::min({radius, r.Width * 0.5f, r.Height * 0.5f}) < 0.5f) Rect(r, color);
    else FilledShape(RoundedPath(r, radius), color);
}
void FPainter::Outline(FRect r, float radius, float thickness, glm::vec4 color) {
    if (r.Width <= 0 || r.Height <= 0 || thickness <= 0) return;
    if (pixelScale < 1) thickness = std::max(thickness, 1 / pixelScale);
    if (radius < 0.5f) {
        const float t = std::min({thickness, r.Width * 0.5f, r.Height * 0.5f});
        Rect({r.X, r.Y, r.Width, t}, color);
        Rect({r.X, r.Y + r.Height - t, r.Width, t}, color);
        Rect({r.X, r.Y + t, t, r.Height - 2 * t}, color);
        Rect({r.X + r.Width - t, r.Y + t, t, r.Height - 2 * t}, color);
        return;
    }
    Polyline(RoundedPath(Inset(r, thickness * 0.5f, thickness * 0.5f), radius - thickness * 0.5f), thickness, color, true);
}
void FPainter::Shadow(FRect r, float radius, float spread, glm::vec4 color) {
    // Two rings approximate a soft falloff at a fraction of the cost of a blur.
    const auto inner = RoundedPath(r, radius), outer = RoundedPath(Inset(r, -spread, -spread), radius + spread);
    if (inner.size() != outer.size() || !Reserve(inner.size() * 3)) { Rect(Inset(r, -spread * 0.4f, -spread * 0.4f), Fade(color, 0.5f)); return; }
    color.a *= opacity;
    const auto base = uint16_t(vertices.size());
    const size_t count = inner.size();
    for (size_t i = 0; i < count; ++i) {
        vertices.push_back({inner[i], flat, color});
        vertices.push_back({glm::mix(inner[i], outer[i], 0.45f), flat, Fade(color, 0.35f)});
        vertices.push_back({outer[i], flat, Fade(color, 0)});
    }
    for (size_t i = 0; i < count; ++i) for (int ring = 0; ring < 2; ++ring) {
        const auto a = uint16_t(base + i * 3 + ring), b = uint16_t(base + ((i + 1) % count) * 3 + ring);
        for (const uint16_t k : {a, uint16_t(a + 1), uint16_t(b + 1), a, uint16_t(b + 1), b}) indices.push_back(k);
    }
    for (size_t i = 1; i + 1 < count; ++i) for (const size_t k : {size_t(0), i, i + 1}) indices.push_back(uint16_t(base + k * 3));
}

void FPainter::Line(glm::vec2 from, glm::vec2 to, float thickness, glm::vec4 color) { Polyline({from, to}, thickness, color); }
void FPainter::Polyline(const std::vector<glm::vec2>& points, float thickness, glm::vec4 color, bool closed) {
    const size_t count = points.size();
    color.a *= opacity;
    if (count < 2 || color.a <= 0.001f || !Reserve(count * 4)) return;
    // A line thinner than a pixel becomes more transparent instead of breaking up.
    if (thickness < 1) { color.a *= std::max(0.0f, thickness); thickness = 1; }
    const float core = std::max(0.0f, thickness * 0.5f - 0.5f), edge = thickness * 0.5f + 0.5f;
    const auto clear = Fade(color, 0);
    const auto base = uint16_t(vertices.size());
    for (size_t i = 0; i < count; ++i) {
        const auto before = i ? points[i - 1] : closed ? points[count - 1] : points[i];
        const auto after = i + 1 < count ? points[i + 1] : closed ? points[0] : points[i];
        auto direction = [](glm::vec2 d) { const float l = glm::length(d); return l > 1e-5f ? d / l : glm::vec2(0); };
        const auto a = direction(points[i] - before), b = direction(after - points[i]);
        auto d = direction(a + b);
        if (d == glm::vec2(0)) d = a == glm::vec2(0) ? b : a;
        const glm::vec2 normal(-d.y, d.x);
        // Limit miters at sharp corners.
        const float cosine = glm::dot(normal, glm::vec2(-b.y, b.x));
        const auto n = normal / (b == glm::vec2(0) || a == glm::vec2(0) ? 1.0f : std::max(0.35f, cosine));
        vertices.push_back({points[i] + n * edge, flat, clear});
        vertices.push_back({points[i] + n * core, flat, color});
        vertices.push_back({points[i] - n * core, flat, color});
        vertices.push_back({points[i] - n * edge, flat, clear});
    }
    for (size_t i = 0; i < count - (closed ? 0 : 1); ++i) for (int strip = 0; strip < 3; ++strip) {
        const auto a = uint16_t(base + i * 4 + strip), b = uint16_t(base + ((i + 1) % count) * 4 + strip);
        for (const uint16_t k : {a, uint16_t(a + 1), uint16_t(b + 1), a, uint16_t(b + 1), b}) indices.push_back(k);
    }
}
void FPainter::Spline(glm::vec2 p0, glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, float thickness, glm::vec4 color) {
    const float length = glm::length(p1 - p0) + glm::length(p2 - p1) + glm::length(p3 - p2);
    const int steps = std::clamp(int(length / 9.0f), 4, 64);
    std::vector<glm::vec2> points;
    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / float(steps), s = 1 - t;
        points.push_back(p0 * (s * s * s) + p1 * (3 * s * s * t) + p2 * (3 * s * t * t) + p3 * (t * t * t));
    }
    Polyline(points, thickness, color);
}
void FPainter::Arc(glm::vec2 center, float radius, float start, float sweep, float thickness, glm::vec4 color) {
    if (radius <= 0 || std::abs(sweep) < 0.05f) return;
    const bool full = std::abs(sweep) >= 359.9f;
    const int steps = std::clamp(int(std::abs(sweep) / 360.0f * (12.0f + radius * 1.2f)), 3, 96);
    std::vector<glm::vec2> points;
    for (int i = 0; i < steps + (full ? 0 : 1); ++i) {
        const float angle = glm::radians(start + sweep * float(i) / float(steps));
        points.push_back(center + radius * glm::vec2(std::cos(angle), std::sin(angle)));
    }
    Polyline(points, thickness, color, full);
}
void FPainter::Circle(glm::vec2 center, float radius, glm::vec4 color) {
    FilledShape(RoundedPath({center.x - radius, center.y - radius, radius * 2, radius * 2}, radius), color);
}
void FPainter::Chevron(glm::vec2 c, float size, int direction, glm::vec4 color) {
    static const std::string names[] = {"chevron_right", "chevron_down", "chevron_left", "chevron_up"};
    if (const auto& name = names[direction & 3]; FIconAtlas::Get().Has(name)) {
        // The arrow takes a little more than half of its picture.
        const float side = std::round(size * 2);
        Icon({c.x - side * .5f, c.y - side * .5f, side, side}, name, color);
        return;
    }
    const float h = size * 0.5f, q = size * 0.28f;
    if (direction == 0) Polyline({{c.x - q, c.y - h}, {c.x + q, c.y}, {c.x - q, c.y + h}}, 1.6f, color);
    else if (direction == 1) Polyline({{c.x - h, c.y - q}, {c.x, c.y + q}, {c.x + h, c.y - q}}, 1.6f, color);
    else if (direction == 2) Polyline({{c.x + q, c.y - h}, {c.x - q, c.y}, {c.x + q, c.y + h}}, 1.6f, color);
    else Polyline({{c.x - h, c.y + q}, {c.x, c.y - q}, {c.x + h, c.y + q}}, 1.6f, color);
}

void FPainter::Text(const std::string& value, const FSlateFontInfo& font, glm::vec2 position, glm::vec4 color) {
    if (!text || value.empty()) return;
    color.a *= opacity;
    if (color.a <= 0.001f) return;
    if (pixelScale == 1) { text(value, font, position, color, vertices, indices, userData); return; }
    // Letters are made for their final size, so they stay sharp.
    const auto from = Position();
    auto large = font;
    large.Size *= pixelScale;
    text(value, large, position * pixelScale, color, vertices, indices, userData);
    Transform(from, {0, 0}, glm::vec2(1 / pixelScale));
}
void FPainter::TextIn(FRect r, const std::string& value, const FSlateFontInfo& font, glm::vec4 color, int justification, bool ellipsis) {
    if (value.empty() || r.Width <= 0 || r.Height <= 0) return;
    std::string shown = value;
    float width = MeasureTextWidth(shown, font);
    if (width > r.Width + 0.5f && ellipsis) {
        const float dots = MeasureTextWidth("...", font);
        size_t end = PositionAt(shown, font, std::max(0.0f, r.Width - dots));
        while (end && MeasureTextWidth(shown.data(), end, font) + dots > r.Width) end = TextEdit::Previous(shown, end);
        shown = shown.substr(0, end) + "...";
        width = MeasureTextWidth(shown, font);
    }
    const float x = justification == 1 ? r.X + (r.Width - width) * 0.5f : justification == 2 ? r.X + r.Width - width : r.X;
    const auto from = Position();
    Text(shown, font, pixelScale == 1 ? glm::vec2(std::round(x), std::round(r.Y + (r.Height - font.Size * 1.3f) * 0.5f)) : glm::vec2(x, r.Y + (r.Height - font.Size * 1.3f) * 0.5f), color);
    if (width > r.Width + 1) Clip(from, r);
}

void FPainter::Clip(Mark from, FRect area) {
    const float left = area.X, top = area.Y, right = area.X + area.Width, bottom = area.Y + area.Height;
    // Most content is entirely visible. Skip the expensive path in that case.
    bool outside = false;
    for (size_t i = from.vertices; i < vertices.size() && !outside; ++i) {
        const auto p = vertices[i].pos;
        outside = p.x < left || p.x > right || p.y < top || p.y > bottom;
    }
    if (!outside) return;
    const std::vector<Vertex_hud> source(vertices.begin() + std::ptrdiff_t(from.vertices), vertices.end());
    const std::vector<uint16_t> triangles(indices.begin() + std::ptrdiff_t(from.indices), indices.end());
    vertices.resize(from.vertices);
    indices.resize(from.indices);
    std::vector<int32_t> kept(source.size(), -1);
    auto keep = [&](uint16_t index) {
        const size_t local = index - from.vertices;
        if (kept[local] < 0) { kept[local] = int32_t(vertices.size()); vertices.push_back(source[local]); }
        indices.push_back(uint16_t(kept[local]));
    };
    std::vector<Vertex_hud> polygon, next;
    for (size_t t = 0; t + 2 < triangles.size(); t += 3) {
        int all = 15, any = 0;
        for (int k = 0; k < 3; ++k) {
            const auto p = source[triangles[t + k] - from.vertices].pos;
            const int code = (p.x < left ? 1 : 0) | (p.x > right ? 2 : 0) | (p.y < top ? 4 : 0) | (p.y > bottom ? 8 : 0);
            all &= code; any |= code;
        }
        if (all) continue;
        if (!any) { for (int k = 0; k < 3; ++k) keep(triangles[t + k]); continue; }
        polygon.clear();
        for (int k = 0; k < 3; ++k) polygon.push_back(source[triangles[t + k] - from.vertices]);
        for (int side = 0; side < 4 && !polygon.empty(); ++side) {
            auto distance = [&](const Vertex_hud& v) { return side == 0 ? v.pos.x - left : side == 1 ? right - v.pos.x : side == 2 ? v.pos.y - top : bottom - v.pos.y; };
            next.clear();
            for (size_t i = 0; i < polygon.size(); ++i) {
                const auto &a = polygon[i], &b = polygon[(i + 1) % polygon.size()];
                const float da = distance(a), db = distance(b);
                if (da >= 0) next.push_back(a);
                if ((da >= 0) != (db >= 0)) next.push_back(Mix(a, b, da / (da - db)));
            }
            polygon.swap(next);
        }
        if (polygon.size() < 3 || !Reserve(polygon.size())) continue;
        const auto base = uint16_t(vertices.size());
        vertices.insert(vertices.end(), polygon.begin(), polygon.end());
        for (size_t i = 1; i + 1 < polygon.size(); ++i) for (const size_t k : {size_t(0), i, i + 1}) indices.push_back(uint16_t(base + k));
    }
}
void FPainter::Transform(Mark from, glm::vec2 origin, glm::vec2 scale) {
    for (size_t i = from.vertices; i < vertices.size(); ++i) vertices[i].pos = origin + (vertices[i].pos - origin) * scale;
}
void FPainter::Rotate(Mark from, glm::vec2 center, float degrees) {
    const float a = glm::radians(degrees);
    const glm::mat2 rotation(std::cos(a), std::sin(a), -std::sin(a), std::cos(a));
    for (size_t i = from.vertices; i < vertices.size(); ++i) vertices[i].pos = center + rotation * (vertices[i].pos - center);
}
}
