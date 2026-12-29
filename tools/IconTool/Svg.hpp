#pragma once
/*
 * Draws the part of SVG that simple icons need: path, rect, circle, ellipse, line, polyline and polygon with
 * fill, stroke, stroke-width, opacity and rotate(). Every edge is smoothed with its exact distance to the pixel.
 * Lines always have round ends and corners. "currentColor" is white, so the engine can give the icon any color.
 */
#include "IconTool/Png.hpp"
#include <cmath>
#include <map>
#include <stdexcept>

namespace icons {
struct FPoint { double X = 0, Y = 0; };
using FLine = std::vector<FPoint>;

/** Reads the numbers and commands of attributes. */
class FReader {
public:
    explicit FReader(const std::string& text) : at(text.c_str()) {}
    bool Skip() { while (*at == ' ' || *at == ',' || *at == '\n' || *at == '\r' || *at == '\t') ++at; return *at != 0; }
    bool IsNumber() { return Skip() && ((*at >= '0' && *at <= '9') || *at == '-' || *at == '+' || *at == '.'); }
    char Letter() { return Skip() ? *at++ : '\0'; }
    double Number() {
        if (!IsNumber()) throw std::runtime_error("number expected before \"" + std::string(at).substr(0, 12) + "\"");
        // strtod also reads hexadecimal numbers and names, which never appear in a valid file.
        char* end = nullptr;
        const double value = std::strtod(at, &end);
        at = end;
        return value;
    }
    /** Flags of an arc may be written without spaces: "a1 1 0 01.5.5". */
    bool Flag() { const char c = Letter(); if (c != '0' && c != '1') throw std::runtime_error("flag of an arc expected"); return c == '1'; }
private:
    const char* at;
};

inline void AddArc(FLine& line, FPoint to, double rx, double ry, double degrees, bool large, bool sweep) {
    constexpr double pi = 3.14159265358979323846;
    const FPoint from = line.back();
    rx = std::abs(rx); ry = std::abs(ry);
    if (rx < 1e-9 || ry < 1e-9 || (from.X == to.X && from.Y == to.Y)) { line.push_back(to); return; }
    const double c = std::cos(degrees * pi / 180), s = std::sin(degrees * pi / 180), dx = (from.X - to.X) / 2, dy = (from.Y - to.Y) / 2;
    const double x = c * dx + s * dy, y = -s * dx + c * dy;
    // Radii that are too small grow until the ellipse reaches both points.
    const double grow = x * x / (rx * rx) + y * y / (ry * ry);
    if (grow > 1) { rx *= std::sqrt(grow); ry *= std::sqrt(grow); }
    const double under = rx * rx * y * y + ry * ry * x * x;
    const double k = (large == sweep ? -1 : 1) * std::sqrt(std::max(0.0, (rx * rx * ry * ry - under) / under));
    const double cx = k * rx * y / ry, cy = -k * ry * x / rx;
    const double start = std::atan2((y - cy) / ry, (x - cx) / rx);
    double turn = std::atan2((-y - cy) / ry, (-x - cx) / rx) - start;
    if (sweep && turn < 0) turn += 2 * pi;
    if (!sweep && turn > 0) turn -= 2 * pi;
    const int steps = std::max(4, int(std::abs(turn) * 14));
    for (int i = 1; i < steps; ++i) {
        const double a = start + turn * i / steps, px = cx + rx * std::cos(a), py = cy + ry * std::sin(a);
        line.push_back({c * px - s * py + (from.X + to.X) / 2, s * px + c * py + (from.Y + to.Y) / 2});
    }
    line.push_back(to);
}
inline std::vector<FLine> ReadPath(const std::string& text) {
    std::vector<FLine> lines;
    FReader in(text);
    FPoint at, start, control;
    char command = 0, last = 0;
    const auto curve = [&](FPoint a, FPoint b, FPoint c) {
        const FPoint from = at;
        for (int i = 1; i <= 24; ++i) {
            const double t = i / 24.0, s = 1 - t;
            lines.back().push_back({from.X * s * s * s + 3 * a.X * s * s * t + 3 * b.X * s * t * t + c.X * t * t * t, from.Y * s * s * s + 3 * a.Y * s * s * t + 3 * b.Y * s * t * t + c.Y * t * t * t});
        }
        control = b;
        at = c;
    };
    while (in.Skip()) {
        if (!in.IsNumber()) command = in.Letter();
        else if (command == 'M') command = 'L';
        else if (command == 'm') command = 'l';
        const char kind = char(command & ~32);
        const bool relative = command & 32;
        const FPoint base = relative ? at : FPoint{};
        const auto point = [&] { const double x = in.Number(), y = in.Number(); return FPoint{base.X + x, base.Y + y}; };
        if (kind == 'M') { at = start = point(); lines.push_back({at}); last = kind; continue; }
        if (lines.empty()) throw std::runtime_error("a path starts with M");
        // After "z" the next command continues from the first point.
        if (last == 'Z' && kind != 'Z') lines.push_back({at});
        const bool smooth = kind == 'S' ? last == 'C' || last == 'S' : last == 'Q' || last == 'T';
        const FPoint mirror = smooth ? FPoint{2 * at.X - control.X, 2 * at.Y - control.Y} : at;
        switch (kind) {
            case 'L': at = point(); lines.back().push_back(at); break;
            case 'H': at.X = base.X + in.Number(); lines.back().push_back(at); break;
            case 'V': at.Y = base.Y + in.Number(); lines.back().push_back(at); break;
            case 'C': { const auto a = point(), b = point(), c = point(); curve(a, b, c); break; }
            case 'S': { const auto b = point(), c = point(); curve(mirror, b, c); break; }
            case 'Q': case 'T': {
                const auto q = kind == 'Q' ? point() : mirror, c = point();
                curve({at.X + (q.X - at.X) * 2 / 3, at.Y + (q.Y - at.Y) * 2 / 3}, {c.X + (q.X - c.X) * 2 / 3, c.Y + (q.Y - c.Y) * 2 / 3}, c);
                control = q;
                break;
            }
            case 'A': {
                const double rx = in.Number(), ry = in.Number(), angle = in.Number();
                const bool large = in.Flag(), sweep = in.Flag();
                at = point();
                AddArc(lines.back(), at, rx, ry, angle, large, sweep);
                break;
            }
            case 'Z': at = start; lines.back().push_back(at); break;
            default: throw std::runtime_error(std::string("unknown path command ") + command);
        }
        last = kind;
    }
    return lines;
}

struct FShape {
    std::vector<FLine> Lines;
    bool Fill = false, Stroke = false;
    double Width = 1, FillAlpha = 1, StrokeAlpha = 1;
    uint32_t FillColor = 0xFFFFFF, StrokeColor = 0xFFFFFF;
};

class FSvg {
public:
    explicit FSvg(const std::string& text) {
        std::map<std::string, std::string> inherited;
        for (size_t at = 0; (at = text.find('<', at)) != std::string::npos;) {
            if (text.compare(at, 4, "<!--") == 0) { at = std::min(text.size(), text.find("-->", at)); continue; }
            const size_t end = text.find('>', at);
            if (end == std::string::npos) throw std::runtime_error("a tag is not closed");
            Element(text.substr(at + 1, end - at - 1), inherited);
            at = end;
        }
        if (width <= 0 || height <= 0) throw std::runtime_error("viewBox is missing");
    }
    FPicture Draw(int size) const {
        FPicture picture(size, size);
        const double scale = size / std::max(width, height), offsetX = left - (std::max(width, height) - width) / 2, offsetY = top - (std::max(width, height) - height) / 2;
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const FPoint p{(x + .5) / scale + offsetX, (y + .5) / scale + offsetY};
            double color[4] = {};
            for (const auto& shape : shapes) {
                double distance = 1e9;
                int winding = 0;
                for (const auto& line : shape.Lines) for (size_t i = 0; i < line.size(); ++i) {
                    const auto &a = line[i], &b = i + 1 < line.size() ? line[i + 1] : line[shape.Fill ? 0 : i];
                    // The closing edge of an open area is filled but has no line.
                    if (i + 1 < line.size() || line.size() == 1 || !shape.Stroke) distance = std::min(distance, Distance(p, a, b));
                    if ((a.Y <= p.Y) != (b.Y <= p.Y) && (b.X - a.X) * (p.Y - a.Y) / (b.Y - a.Y) + a.X > p.X) winding += a.Y < b.Y ? 1 : -1;
                }
                const auto cover = [&](double inside) { return std::clamp(inside * scale + .5, 0.0, 1.0); };
                if (shape.Fill) Blend(color, shape.FillColor, shape.FillAlpha * cover(winding ? distance : -distance));
                if (shape.Stroke) Blend(color, shape.StrokeColor, shape.StrokeAlpha * cover(shape.Width / 2 - distance));
            }
            auto* out = picture.At(x, y);
            for (int i = 0; i < 3; ++i) out[i] = uint8_t(std::lround(color[3] > 0 ? color[i] * 255 : 255));
            out[3] = uint8_t(std::lround(color[3] * 255));
        }
        return picture;
    }
private:
    std::vector<FShape> shapes;
    double left = 0, top = 0, width = 0, height = 0;

    static double Distance(FPoint p, FPoint a, FPoint b) {
        const double x = b.X - a.X, y = b.Y - a.Y, length = x * x + y * y;
        const double t = length > 0 ? std::clamp(((p.X - a.X) * x + (p.Y - a.Y) * y) / length, 0.0, 1.0) : 0;
        return std::hypot(p.X - a.X - x * t, p.Y - a.Y - y * t);
    }
    static void Blend(double (&under)[4], uint32_t rgb, double alpha) {
        const double sum = alpha + under[3] * (1 - alpha);
        if (sum <= 0) return;
        for (int i = 0; i < 3; ++i) under[i] = ((rgb >> (16 - 8 * i) & 255) / 255.0 * alpha + under[i] * under[3] * (1 - alpha)) / sum;
        under[3] = sum;
    }
    static bool Color(const std::string& text, uint32_t& out) {
        if (text.empty() || text == "none") return false;
        out = 0xFFFFFF;
        if (text == "currentColor" || text == "white") return true;
        if (text == "black") { out = 0; return true; }
        if (text[0] != '#' || (text.size() != 4 && text.size() != 7)) throw std::runtime_error("unknown color " + text);
        out = uint32_t(std::stoul(text.substr(1), nullptr, 16));
        if (text.size() == 4) out = (out >> 8 & 15) * 0x110000 | (out >> 4 & 15) * 0x1100 | (out & 15) * 0x11;
        return true;
    }
    void Element(const std::string& tag, std::map<std::string, std::string>& inherited) {
        if (tag.empty() || tag[0] == '/' || tag[0] == '?' || tag[0] == '!') return;
        const std::string name = tag.substr(0, tag.find_first_of(" \t\r\n/"));
        std::map<std::string, std::string> values;
        for (size_t at = name.size(); (at = tag.find('=', at)) != std::string::npos;) {
            const size_t first = tag.find_last_of(" \t\r\n", at) + 1, open = tag.find_first_of("\"'", at);
            const size_t close = open == std::string::npos ? open : tag.find(tag[open], open + 1);
            if (close == std::string::npos) throw std::runtime_error("an attribute of <" + name + "> has no quotes");
            values[tag.substr(first, at - first)] = tag.substr(open + 1, close - open - 1);
            at = close;
        }
        if (name == "svg") {
            inherited = values;
            FReader box(values["viewBox"]);
            left = box.Number(); top = box.Number(); width = box.Number(); height = box.Number();
            return;
        }
        const auto text = [&](const char* key, const char* standard) {
            if (const auto it = values.find(key); it != values.end()) return it->second;
            const auto it = inherited.find(key);
            return it != inherited.end() ? it->second : std::string(standard);
        };
        const auto number = [&](const char* key, double standard = 0) { const auto value = text(key, ""); return value.empty() ? standard : FReader(value).Number(); };
        const auto own = [&](const char* key, double standard = 0) { return values.count(key) ? FReader(values[key]).Number() : standard; };
        FShape shape;
        const auto ellipse = [&](double x, double y, double rx, double ry) {
            FLine line{{x + rx, y}};
            AddArc(line, {x - rx, y}, rx, ry, 0, false, true);
            AddArc(line, {x + rx, y}, rx, ry, 0, false, true);
            shape.Lines.push_back(line);
        };
        if (name == "path") shape.Lines = ReadPath(values["d"]);
        else if (name == "circle") ellipse(own("cx"), own("cy"), own("r"), own("r"));
        else if (name == "ellipse") ellipse(own("cx"), own("cy"), own("rx"), own("ry"));
        else if (name == "rect") {
            const double x = own("x"), y = own("y"), w = own("width"), h = own("height"), r = std::min({own("rx", own("ry")), w / 2, h / 2});
            FLine line{{x + r, y}, {x + w - r, y}};
            AddArc(line, {x + w, y + r}, r, r, 0, false, true); line.push_back({x + w, y + h - r});
            AddArc(line, {x + w - r, y + h}, r, r, 0, false, true); line.push_back({x + r, y + h});
            AddArc(line, {x, y + h - r}, r, r, 0, false, true); line.push_back({x, y + r});
            AddArc(line, {x + r, y}, r, r, 0, false, true);
            shape.Lines.push_back(line);
        } else if (name == "line") shape.Lines.push_back({{own("x1"), own("y1")}, {own("x2"), own("y2")}});
        else if (name == "polyline" || name == "polygon") {
            FReader in(values["points"]);
            FLine line;
            while (in.Skip()) { const double x = in.Number(); line.push_back({x, in.Number()}); }
            if (name == "polygon" && !line.empty()) line.push_back(line.front());
            shape.Lines.push_back(line);
        } else if (name[0] == '/' || name[0] == '?' || name[0] == '!' || name == "title" || name == "desc") return;
        else throw std::runtime_error("<" + name + "> is not supported");
        if (const auto turn = values.find("transform"); turn != values.end()) {
            if (turn->second.compare(0, 7, "rotate(") != 0) throw std::runtime_error("only rotate() is supported");
            FReader in(turn->second.substr(7));
            const double angle = in.Number() * 3.14159265358979323846 / 180, x = in.IsNumber() ? in.Number() : 0, y = in.IsNumber() ? in.Number() : 0;
            for (auto& line : shape.Lines) for (auto& p : line) p = {x + (p.X - x) * std::cos(angle) - (p.Y - y) * std::sin(angle), y + (p.X - x) * std::sin(angle) + (p.Y - y) * std::cos(angle)};
        }
        const double opacity = number("opacity", 1);
        shape.Fill = Color(text("fill", "black"), shape.FillColor);
        shape.Stroke = Color(text("stroke", "none"), shape.StrokeColor);
        shape.Width = number("stroke-width", 1);
        shape.FillAlpha = opacity * number("fill-opacity", 1);
        shape.StrokeAlpha = opacity * number("stroke-opacity", 1);
        shapes.push_back(std::move(shape));
    }
};
}
