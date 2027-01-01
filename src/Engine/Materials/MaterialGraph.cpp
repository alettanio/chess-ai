#include "Engine/Materials/MaterialGraph.hpp"
#include "Core/Assets/Package.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

namespace {
using ESet = FMaterialSetting::EKind;
FMaterialPin Pin(const char* name, int width = 0, glm::vec4 value = glm::vec4(0)) { return {name, width, value}; }
FMaterialSetting Setting(const char* name, const char* label, ESet kind, glm::vec4 value = glm::vec4(0), int parts = 1, std::vector<std::string> choices = {}, const char* tip = "") { return {name, label, tip, kind, value, std::move(choices), parts}; }
const glm::vec4 One(1);

std::vector<FMaterialNodeType> MakeTypes() {
    std::vector<FMaterialNodeType> t;
    const auto add = [&](const char* name, const char* category, const char* tip, std::vector<FMaterialPin> in, std::vector<FMaterialPin> out, std::vector<FMaterialSetting> settings = {}) { t.push_back({name, category, tip, std::move(in), std::move(out), std::move(settings)}); };
    const std::vector<FMaterialPin> any{Pin("Result")};
    add("Surface", "Output", "The finished material", {Pin("Base Color", 3, {.5f, .5f, .5f, 1}), Pin("Metallic", 1), Pin("Specular", 1, glm::vec4(.5f)), Pin("Roughness", 1, glm::vec4(.6f)), Pin("Emission", 3), Pin("Opacity", 1, One), Pin("Normal", 3, {0, 0, 1, 0}),
        Pin("Ambient Occlusion", 1, One), Pin("Clear Coat", 1), Pin("Coat Roughness", 1, glm::vec4(.1f))}, {});
    // Values
    add("Number", "Values", "A fixed number", {}, {Pin("Value", 1)}, {Setting("Value", "Value", ESet::Number)});
    add("Vector", "Values", "Three fixed numbers, for example a color", {}, {Pin("RGB", 3), Pin("R", 1), Pin("G", 1), Pin("B", 1)}, {Setting("Value", "Value", ESet::Vector, One, 3)});
    add("Scalar Parameter", "Parameters", "A number that instances and games can change", {}, {Pin("Value", 1)}, {Setting("Name", "Name", ESet::Text), Setting("Value", "Default", ESet::Number)});
    add("Vector Parameter", "Parameters", "A color or vector that instances and games can change", {}, {Pin("RGB", 3), Pin("R", 1), Pin("G", 1), Pin("B", 1), Pin("A", 1)}, {Setting("Name", "Name", ESet::Text), Setting("Value", "Default", ESet::Vector, One, 3), Setting("Alpha", "Fourth number", ESet::Number, One)});
    add("Texture Sample", "Textures", "Color of a picture at a place", {Pin("UV", 2)}, {Pin("RGB", 3), Pin("R", 1), Pin("G", 1), Pin("B", 1), Pin("A", 1)},
        {Setting("Texture", "Picture", ESet::Texture), Setting("Name", "Parameter", ESet::Text, {}, 1, {}, "With a name, instances and games can use another picture"), Setting("Content", "Content", ESet::Choice, {}, 1, {"Colors", "Numbers"}, "Roughness, height and masks are numbers")});
    add("Normal Map", "Textures", "Small bumps for the input Normal", {Pin("UV", 2), Pin("Strength", 1, One)}, {Pin("Normal", 3)},
        {Setting("Texture", "Picture", ESet::Texture), Setting("Name", "Parameter", ESet::Text), Setting("FlipGreen", "DirectX", ESet::Toggle, {}, 1, {}, "Turn it on when bumps look like dents")});
    // Mathematics
    const std::vector<FMaterialPin> two{Pin("A"), Pin("B")};
    add("Add", "Math", "A + B", two, any);
    add("Subtract", "Math", "A - B", two, any);
    add("Multiply", "Math", "A * B", {Pin("A", 0, One), Pin("B", 0, One)}, any);
    add("Divide", "Math", "A / B. A division by zero gives a very large number", {Pin("A", 0, One), Pin("B", 0, One)}, any);
    add("Power", "Math", "Base to the power of Exponent", {Pin("Base", 0, One), Pin("Exponent", 1, glm::vec4(2))}, any);
    add("Clamp", "Math", "Keep a value between two others", {Pin("Value"), Pin("Min", 1), Pin("Max", 1, One)}, any);
    add("Lerp", "Math", "A when Alpha is 0, B when it is 1", {Pin("A"), Pin("B", 0, One), Pin("Alpha", 1, glm::vec4(.5f))}, any);
    add("Min", "Math", "The smaller value", two, any);
    add("Max", "Math", "The larger value", two, any);
    add("One Minus", "Math", "1 - Value", {Pin("Value")}, any);
    add("Absolute", "Math", "Without its sign", {Pin("Value")}, any);
    add("Floor", "Math", "Next lower whole number", {Pin("Value")}, any);
    add("Fraction", "Math", "Part behind the point", {Pin("Value")}, any);
    add("Square Root", "Math", "", {Pin("Value", 0, One)}, any);
    add("Sine", "Math", "Wave between -1 and 1. A value of 1 is a whole turn", {Pin("Value")}, any);
    add("Cosine", "Math", "Wave between -1 and 1. A value of 1 is a whole turn", {Pin("Value")}, any);
    add("Step", "Math", "0 below the edge, 1 from there on", {Pin("Edge", 1, glm::vec4(.5f)), Pin("Value")}, any);
    add("Smooth Step", "Math", "Soft change from 0 to 1", {Pin("From", 1), Pin("To", 1, One), Pin("Value")}, any);
    add("Normalize", "Vectors", "Same direction with the length 1", {Pin("Vector", 3, {0, 0, 1, 0})}, {Pin("Result", 3)});
    add("Dot Product", "Vectors", "How much two directions agree", {Pin("A", 3), Pin("B", 3)}, {Pin("Result", 1)});
    add("Cross Product", "Vectors", "Direction at right angles to both", {Pin("A", 3), Pin("B", 3)}, {Pin("Result", 3)});
    add("Length", "Vectors", "", {Pin("Vector", 3)}, {Pin("Result", 1)});
    add("Distance", "Vectors", "Between two places", {Pin("A", 3), Pin("B", 3)}, {Pin("Result", 1)});
    add("Combine", "Vectors", "Make a vector of numbers", {Pin("X", 1), Pin("Y", 1), Pin("Z", 1), Pin("W", 1)}, {Pin("XY", 2), Pin("XYZ", 3), Pin("XYZW", 4)});
    add("Split", "Vectors", "Numbers of a vector", {Pin("Vector", 4)}, {Pin("X", 1), Pin("Y", 1), Pin("Z", 1), Pin("W", 1)});
    // What the surface knows
    add("Time", "Scene", "Seconds since the start", {Pin("Speed", 1, One)}, {Pin("Seconds", 1)});
    add("UV Coordinates", "Scene", "Place on the texture", {}, {Pin("UV", 2)}, {Setting("Tiling", "Repeat", ESet::Vector, One, 2)});
    add("World Position", "Scene", "Place of the pixel in the world", {}, {Pin("Position", 3)});
    add("Object Position", "Scene", "Origin of the object", {}, {Pin("Position", 3)});
    add("Camera Position", "Scene", "", {}, {Pin("Position", 3)});
    add("Surface Normal", "Scene", "Direction of the surface in the world", {}, {Pin("Normal", 3)});
    add("View Direction", "Scene", "From the surface to the camera", {}, {Pin("Direction", 3)});
    add("Camera Distance", "Scene", "", {}, {Pin("Distance", 1)});
    // Effects
    add("Noise", "Effects", "Irregular pattern between 0 and 1", {Pin("Position", 3), Pin("Scale", 1, glm::vec4(5))}, {Pin("Value", 1)}, {Setting("Octaves", "Details", ESet::Number, glm::vec4(3))});
    add("Checker", "Effects", "Squares of 0 and 1", {Pin("UV", 2), Pin("Squares", 1, glm::vec4(8))}, {Pin("Value", 1)});
    add("Panner", "Effects", "Coordinates that move", {Pin("UV", 2), Pin("Speed U", 1, glm::vec4(.1f)), Pin("Speed V", 1)}, {Pin("UV", 2)});
    add("Fresnel", "Effects", "1 at the outline, 0 where the surface faces the camera", {Pin("Exponent", 1, glm::vec4(5)), Pin("Smallest", 1)}, {Pin("Value", 1)});
    add("Custom Code", "Effects", "GLSL. a, b, c and d are the inputs, i knows the surface. End with return", {Pin("a", 4), Pin("b", 4), Pin("c", 4), Pin("d", 4)}, {Pin("Result", 4)},
        {Setting("Code", "Code", ESet::Code), Setting("Width", "Numbers", ESet::Number, glm::vec4(3), 1, {}, "Size of the result, 1 to 4")});
    add("Function", "Functions", "Another graph as one node", {}, {}, {Setting("Function", "Function", ESet::Function)});
    add("Function Input", "Functions", "Something the function receives", {}, {Pin("Value", 4)}, {Setting("Name", "Name", ESet::Text), Setting("Width", "Numbers", ESet::Number, glm::vec4(3)), Setting("Value", "Default", ESet::Vector, {}, 3)});
    add("Function Output", "Functions", "Something the function gives back", {Pin("Value", 0)}, {}, {Setting("Name", "Name", ESet::Text)});
    return t;
}
int Whole(const FJson& value, int fallback, int low, int high) { return std::clamp(int(value.AsNumber(fallback)), low, high); }
glm::vec4 Numbers(const FJson& value, glm::vec4 fallback) {
    if (value.Kind() == FJson::EKind::Number) return glm::vec4(float(value.AsNumber()));
    for (size_t i = 0; i < value.Size() && i < 4; ++i) fallback[int(i)] = float(value[i].AsNumber(fallback[int(i)]));
    for (int i = 0; i < 4; ++i) if (!std::isfinite(fallback[i])) fallback[i] = 0;
    return fallback;
}
std::string Text(float v) { char t[40]; std::snprintf(t, sizeof t, "%.9g", double(std::isfinite(v) ? v : 0)); std::string s = t; if (s.find_first_of(".e") == std::string::npos) s += ".0"; return "(" + s + ")"; }
std::string Text(glm::vec4 v, int width) {
    if (width <= 1) return Text(v.x);
    std::string s = "vec" + std::to_string(width) + "(";
    for (int i = 0; i < width; ++i) s += (i ? ", " : "") + Text(v[i]);
    return s + ")";
}
const char* TypeOf(int width) { static const char* names[]{"float", "float", "vec2", "vec3", "vec4"}; return names[std::clamp(width, 0, 4)]; }

/** Turns a graph into statements. Every node is calculated once and only when something needs it. */
struct FCompiler {
    struct FValue { std::string text; int width = 1; };
    /** The graph itself, or a function that one of its nodes uses. */
    struct FScope {
        const FMaterialGraph& graph;
        std::string prefix;
        const FScope* parent = nullptr;
        std::string name;                                   ///< Of the function.
        uint32_t caller = 0;                                ///< Node of the outermost graph, for messages.
        std::map<std::string, FValue> given;                ///< Inputs of the function.
        std::map<uint32_t, std::vector<FValue>> done;
        std::set<uint32_t> busy;
        int depth = 0;
    };
    const FMaterialFunctionLoader& load;
    FMaterialProgram out;
    bool live = false;
    /** A number of the graph: written into the code, or a hidden parameter while the graph is edited. */
    std::string Constant(const FScope& scope, const FMaterialNode& node, const std::string& name, glm::vec4 value, int width) {
        if (!live || out.Parameters.size() >= 400) return Text(value, width);
        FMaterialParameter p;
        p.Name = "#" + scope.prefix + std::to_string(node.Id) + "." + name;
        p.Kind = FMaterialParameter::EKind::Vector;
        p.Default = value;
        p.Shown = false;
        return "graphValues[p + " + std::to_string(Parameter(std::move(p), scope, node.Id)) + "u]." + std::string("xyzw").substr(0, size_t(std::max(width, 1)));
    }

    void Problem(const FScope& scope, uint32_t node, const std::string& text, bool warning = false) { out.Problems.push_back({scope.caller ? scope.caller : node, scope.name.empty() ? text : scope.name + ": " + text, warning}); }
    static std::string To(const FValue& v, int width) {
        if (v.width == width) return v.text;
        if (v.width == 1) return std::string(TypeOf(width)) + "(" + v.text + ")";
        if (v.width > width) return v.text + "." + std::string("xyzw").substr(0, size_t(width));
        // Missing numbers: 0, and 1 for the opacity.
        std::string s = std::string(TypeOf(width)) + "(" + v.text;
        for (int i = v.width; i < width; ++i) s += i == 3 ? ", 1.0" : ", 0.0";
        return s + ")";
    }
    int Parameter(FMaterialParameter p, const FScope& scope, uint32_t node) {
        for (size_t i = 0; i < out.Parameters.size(); ++i) {
            const auto& known = out.Parameters[i];
            if (known.Name != p.Name || known.Kind != p.Kind || known.Numbers != p.Numbers || (!p.Shown && known.Texture != p.Texture)) { if (p.Shown && known.Shown && known.Name == p.Name) { Problem(scope, node, "Two parameters of different kinds have the name " + p.Name); return int(i); } continue; }
            return int(i);
        }
        out.Parameters.push_back(std::move(p));
        return int(out.Parameters.size()) - 1;
    }
    FValue Input(FScope& scope, const FMaterialNode& node, const FMaterialNodeType& type, int index) {
        const auto& pin = type.Inputs[size_t(index)];
        if (const auto* link = scope.graph.LinkTo(node.Id, index)) {
            const auto values = Evaluate(scope, link->From);
            if (link->Output >= 0 && size_t(link->Output) < values.size()) return values[size_t(link->Output)];
            Problem(scope, node.Id, "The input " + pin.Name + " is connected with something that no longer exists");
        }
        const auto& own = node.Values[pin.Name.c_str()];
        const int width = pin.Width ? pin.Width : own.Size() > 1 ? std::min(int(own.Size()), 4) : 1;
        return {Constant(scope, node, pin.Name, Numbers(own, pin.Default), width), width};
    }
    std::string Sample(const FScope& scope, const FMaterialNode& node, const std::string& uv, bool numbers) {
        const auto texture = node.Values["Texture"].AsString(), name = node.Values["Name"].AsString();
        if (texture.empty()) { Problem(scope, node.Id, "Choose a picture", true); if (name.empty()) return "vec4(0.5, 0.5, 0.5, 1.0)"; }
        FMaterialParameter p;
        p.Name = name.empty() ? texture : name;
        p.Kind = FMaterialParameter::EKind::Texture;
        p.Texture = texture;
        p.Numbers = numbers;
        p.Shown = !name.empty();
        return "graphTexture(p + " + std::to_string(Parameter(std::move(p), scope, node.Id)) + "u, " + uv + ")";
    }
    std::vector<FValue> Evaluate(FScope& scope, uint32_t id) {
        if (const auto known = scope.done.find(id); known != scope.done.end()) return known->second;
        const auto* node = scope.graph.Find(id);
        if (!node) return {};
        if (!scope.busy.insert(id).second) { Problem(scope, id, "The connections form a circle"); return {}; }
        auto result = Calculate(scope, *node);
        scope.busy.erase(id);
        return scope.done[id] = std::move(result);
    }
    std::vector<FValue> Calculate(FScope& scope, const FMaterialNode& node) {
        const auto* known = FindMaterialNode(node.Type);
        if (!known) { Problem(scope, node.Id, "There is no node " + node.Type); return {}; }
        const auto type = PinsOf(node, load);
        const auto& name = node.Type;
        std::vector<FValue> in;
        for (int i = 0; i < int(type.Inputs.size()); ++i) in.push_back(Input(scope, node, type, i));
        const std::string variable = scope.prefix + std::to_string(node.Id);
        const auto let = [&](const std::string& text, int width) { out.Code += std::string("    ") + TypeOf(width) + " " + variable + " = " + text + ";\n"; return FValue{variable, width}; };
        const auto is = [&](const char* text) { return name == text; };
        const auto parts = [&](const FValue& v, int count) { std::vector<FValue> r; for (int i = 0; i < count; ++i) r.push_back({v.text + "." + "xyzw"[i], 1}); return r; };
        const auto withParts = [&](const FValue& v, int count) { auto r = parts(v, count); r.insert(r.begin(), {v.text + ".xyz", 3}); return r; };
        // Inputs with an open width take the largest one of them.
        int width = 1;
        for (size_t i = 0; i < in.size(); ++i) if (!type.Inputs[i].Width) width = std::max(width, in[i].width);
        const auto a = [&](size_t i) { return To(in[i], type.Inputs[i].Width ? type.Inputs[i].Width : width); };
        const auto wide = [&](size_t i) { return To(in[i], width); };

        if (is("Number")) return {{Constant(scope, node, "Value", Numbers(node.Values["Value"], {}), 1), 1}};
        if (is("Vector")) return withParts(let(Constant(scope, node, "Value", Numbers(node.Values["Value"], One), 3), 3), 3);
        if (is("Scalar Parameter") || is("Vector Parameter")) {
            FMaterialParameter p;
            p.Name = node.Values["Name"].AsString();
            if (p.Name.empty()) { Problem(scope, node.Id, "A parameter needs a name"); p.Name = variable; }
            const bool scalar = is("Scalar Parameter");
            p.Kind = scalar ? FMaterialParameter::EKind::Scalar : FMaterialParameter::EKind::Vector;
            p.Default = scalar ? glm::vec4(Numbers(node.Values["Value"], {}).x, 0, 0, 0) : glm::vec4(glm::vec3(Numbers(node.Values["Value"], One)), Numbers(node.Values["Alpha"], One).x);
            const auto slot = "graphValues[p + " + std::to_string(Parameter(std::move(p), scope, node.Id)) + "u]";
            if (scalar) return {{slot + ".x", 1}};
            return withParts(let(slot, 4), 4);
        }
        if (is("Texture Sample")) return withParts(let(Sample(scope, node, scope.graph.LinkTo(node.Id, 0) ? a(0) : "i.uv", node.Values["Content"].AsNumber() > .5), 4), 4);
        if (is("Normal Map")) {
            const auto sample = Sample(scope, node, scope.graph.LinkTo(node.Id, 0) ? a(0) : "i.uv", true);
            return {let(node.Values["Texture"].AsString().empty() && node.Values["Name"].AsString().empty() ? "vec3(0.0, 0.0, 1.0)" : "graphNormal(" + sample + ", " + a(1) + ", " + (node.Values["FlipGreen"].AsBool() ? "-1.0" : "1.0") + ")", 3)};
        }
        if (is("Add")) return {let(wide(0) + " + " + wide(1), width)};
        if (is("Subtract")) return {let(wide(0) + " - " + wide(1), width)};
        if (is("Multiply")) return {let(wide(0) + " * " + wide(1), width)};
        if (is("Divide")) return {let("graphDivide(" + wide(0) + ", " + wide(1) + ")", width)};
        if (is("Power")) return {let("pow(max(" + a(0) + ", 0.0), " + std::string(TypeOf(width)) + "(" + a(1) + "))", width)};
        if (is("Clamp")) return {let("clamp(" + a(0) + ", " + a(1) + ", max(" + a(1) + ", " + a(2) + "))", width)};
        if (is("Lerp")) return {let("mix(" + a(0) + ", " + a(1) + ", " + a(2) + ")", width)};
        if (is("Min")) return {let("min(" + wide(0) + ", " + wide(1) + ")", width)};
        if (is("Max")) return {let("max(" + wide(0) + ", " + wide(1) + ")", width)};
        if (is("One Minus")) return {let("1.0 - " + a(0), width)};
        if (is("Absolute")) return {let("abs(" + a(0) + ")", width)};
        if (is("Floor")) return {let("floor(" + a(0) + ")", width)};
        if (is("Fraction")) return {let("fract(" + a(0) + ")", width)};
        if (is("Square Root")) return {let("sqrt(max(" + a(0) + ", 0.0))", width)};
        if (is("Sine")) return {let("sin(" + a(0) + " * 6.2831853)", width)};
        if (is("Cosine")) return {let("cos(" + a(0) + " * 6.2831853)", width)};
        if (is("Step")) return {let("step(" + a(0) + ", " + a(1) + ")", width)};
        if (is("Smooth Step")) return {let("smoothstep(" + a(0) + ", max(" + a(1) + ", " + a(0) + " + 1e-5), " + a(2) + ")", width)};
        if (is("Normalize")) return {let("graphNormalize(" + a(0) + ")", 3)};
        if (is("Dot Product")) return {let("dot(" + a(0) + ", " + a(1) + ")", 1)};
        if (is("Cross Product")) return {let("cross(" + a(0) + ", " + a(1) + ")", 3)};
        if (is("Length")) return {let("length(" + a(0) + ")", 1)};
        if (is("Distance")) return {let("distance(" + a(0) + ", " + a(1) + ")", 1)};
        if (is("Combine")) { const auto v = let("vec4(" + a(0) + ", " + a(1) + ", " + a(2) + ", " + a(3) + ")", 4); return {{v.text + ".xy", 2}, {v.text + ".xyz", 3}, v}; }
        if (is("Split")) return parts(let(a(0), 4), 4);
        if (is("Time")) return {let("ubo.clock.x * " + a(0), 1)};
        if (is("UV Coordinates")) { const auto scale = Numbers(node.Values["Tiling"], One); return {let("i.uv * " + Constant(scope, node, "Tiling", scale, 2), 2)}; }
        if (is("World Position")) return {{"i.world", 3}};
        if (is("Object Position")) return {{"i.object", 3}};
        if (is("Camera Position")) return {{"ubo.eye.xyz", 3}};
        if (is("Surface Normal")) return {{"i.normal", 3}};
        if (is("View Direction")) return {{"i.view", 3}};
        if (is("Camera Distance")) return {let("distance(ubo.eye.xyz, i.world)", 1)};
        if (is("Noise")) return {let("graphNoise(" + (scope.graph.LinkTo(node.Id, 0) ? a(0) : std::string("i.world")) + " * " + a(1) + ", " + std::to_string(Whole(node.Values["Octaves"], 3, 1, 8)) + ")", 1)};
        if (is("Checker")) return {let("graphChecker(" + (scope.graph.LinkTo(node.Id, 0) ? a(0) : std::string("i.uv")) + " * " + a(1) + ")", 1)};
        if (is("Panner")) return {let((scope.graph.LinkTo(node.Id, 0) ? a(0) : std::string("i.uv")) + " + fract(vec2(" + a(1) + ", " + a(2) + ") * ubo.clock.x)", 2)};
        if (is("Fresnel")) return {let("mix(pow(1.0 - clamp(dot(i.normal, i.view), 0.0, 1.0), max(" + a(0) + ", 0.01)), 1.0, " + a(1) + ")", 1)};
        if (is("Custom Code")) {
            const auto code = node.Values["Code"].AsString();
            const int size = Whole(node.Values["Width"], 3, 1, 4);
            if (code.find("return") == std::string::npos) { Problem(scope, node.Id, "The code has to end with return"); return {{Text({}, size), size}}; }
            // A brace that does not belong to the code would end the function of the material.
            int open = 0;
            for (const char c : code) { open += (c == '{') - (c == '}'); if (open < 0) break; }
            if (open || code.find('#') != std::string::npos) { Problem(scope, node.Id, "The braces do not fit together, or a line begins with #"); return {{Text({}, size), size}}; }
            const auto function = "NAME_" + variable;
            out.Globals += std::string(TypeOf(size)) + " " + function + "(vec4 a, vec4 b, vec4 c, vec4 d, GraphInput i) {\n" + code + "\n}\n";
            return {let(function + "(" + a(0) + ", " + a(1) + ", " + a(2) + ", " + a(3) + ", i)", size)};
        }
        if (is("Function Input")) {
            const auto label = node.Values["Name"].AsString();
            const int size = Whole(node.Values["Width"], 3, 1, 4);
            if (const auto given = scope.given.find(label); given != scope.given.end()) return {{To(given->second, size), size}};
            return {{Text(Numbers(node.Values["Value"], {}), size), size}};
        }
        if (is("Function")) return Call(scope, node, type, in);
        Problem(scope, node.Id, "The node " + name + " cannot be used here");
        return {};
    }
    std::vector<FValue> Call(FScope& scope, const FMaterialNode& node, const FMaterialNodeType& type, const std::vector<FValue>& in) {
        const auto asset = node.Values["Function"].AsString();
        FMaterialGraph graph;
        if (asset.empty()) { Problem(scope, node.Id, "Choose a function"); return {}; }
        if (!load || !load(asset, graph) || !graph.IsFunction) { Problem(scope, node.Id, "There is no material function " + asset); return {}; }
        for (const auto* s = &scope; s; s = s->parent) if (s->name == asset) { Problem(scope, node.Id, "The function " + asset + " uses itself"); return {}; }
        if (scope.depth > 12) { Problem(scope, node.Id, "Too many functions inside of each other"); return {}; }
        if (std::find(out.Functions.begin(), out.Functions.end(), asset) == out.Functions.end()) out.Functions.push_back(asset);
        FScope inner{graph, scope.prefix + std::to_string(node.Id) + "_", &scope, asset, scope.caller ? scope.caller : node.Id, {}, {}, {}, scope.depth + 1};
        for (size_t i = 0; i < in.size(); ++i) inner.given[type.Inputs[i].Name] = in[i];
        std::vector<FValue> result;
        for (const auto& pin : type.Outputs) for (const auto& n : graph.Nodes) if (n.Type == "Function Output" && n.Values["Name"].AsString() == pin.Name) {
            result.push_back(Input(inner, n, *FindMaterialNode("Function Output"), 0));
            break;
        }
        return result;
    }
};
}

const std::vector<FMaterialNodeType>& MaterialNodeTypes() { static const auto types = MakeTypes(); return types; }
const FMaterialNodeType* FindMaterialNode(const std::string& name) { for (const auto& t : MaterialNodeTypes()) if (t.Name == name) return &t; return nullptr; }
FMaterialNodeType PinsOf(const FMaterialNode& node, const FMaterialFunctionLoader& load) {
    const auto* type = FindMaterialNode(node.Type);
    if (!type) return {node.Type, "Unknown", "", {}, {}, {}};
    auto result = *type;
    if (node.Type == "Custom Code") result.Outputs[0].Width = Whole(node.Values["Width"], 3, 1, 4);
    if (node.Type == "Function Input") result.Outputs[0].Width = Whole(node.Values["Width"], 3, 1, 4);
    if (node.Type != "Function" || !load) return result;
    FMaterialGraph graph;
    if (!load(node.Values["Function"].AsString(), graph)) return result;
    // From top to bottom, as they are placed in the function.
    std::vector<const FMaterialNode*> order;
    for (const auto& n : graph.Nodes) order.push_back(&n);
    std::stable_sort(order.begin(), order.end(), [](const auto* a, const auto* b) { return a->Place.y < b->Place.y; });
    std::set<std::string> names;
    for (const auto* n : order) {
        const auto name = n->Values["Name"].AsString();
        if (n->Type == "Function Input" && names.insert("i" + name).second) result.Inputs.push_back({name, Whole(n->Values["Width"], 3, 1, 4), Numbers(n->Values["Value"], {})});
        if (n->Type == "Function Output" && names.insert("o" + name).second) result.Outputs.push_back({name, 0, {}});
    }
    return result;
}

FMaterialGraph FMaterialGraph::Create(bool function) {
    FMaterialGraph graph;
    graph.IsFunction = function;
    if (!function) { graph.Add("Surface", {600, 100}); return graph; }
    const auto in = graph.Add("Function Input", {0, 100}), out = graph.Add("Function Output", {500, 100});
    graph.Find(in)->Values.Set("Name", "In");
    graph.Find(out)->Values.Set("Name", "Out");
    graph.Connect(in, 0, out, 0);
    return graph;
}
FMaterialNode* FMaterialGraph::Find(uint32_t id) { for (auto& n : Nodes) if (n.Id == id) return &n; return nullptr; }
uint32_t FMaterialGraph::Add(const std::string& type, glm::vec2 place) {
    if (!FindMaterialNode(type)) return 0;
    if (type == "Surface" && (IsFunction || std::any_of(Nodes.begin(), Nodes.end(), [](const auto& n) { return n.Type == "Surface"; }))) return 0;
    if (!IsFunction && (type == "Function Input" || type == "Function Output")) return 0;
    FMaterialNode node;
    node.Id = 1;
    for (const auto& n : Nodes) node.Id = std::max(node.Id, n.Id + 1);
    node.Type = type;
    node.Place = place;
    // Parameters need different names, so new ones get one at once.
    if (type == "Scalar Parameter" || type == "Vector Parameter" || type == "Function Input" || type == "Function Output") node.Values.Set("Name", (type == "Scalar Parameter" ? "Number" : type == "Vector Parameter" ? "Color" : type == "Function Input" ? "In" : "Out") + std::to_string(node.Id));
    Nodes.push_back(std::move(node));
    return Nodes.back().Id;
}
bool FMaterialGraph::Remove(uint32_t id) {
    const auto* node = Find(id);
    if (!node || node->Type == "Surface") return false;
    Links.erase(std::remove_if(Links.begin(), Links.end(), [&](const auto& l) { return l.From == id || l.To == id; }), Links.end());
    Nodes.erase(std::remove_if(Nodes.begin(), Nodes.end(), [&](const auto& n) { return n.Id == id; }), Nodes.end());
    return true;
}
bool FMaterialGraph::Reaches(uint32_t from, uint32_t to) const {
    std::vector<uint32_t> open{from};
    std::set<uint32_t> seen{from};
    while (!open.empty()) {
        const auto id = open.back();
        open.pop_back();
        if (id == to) return true;
        for (const auto& l : Links) if (l.From == id && seen.insert(l.To).second) open.push_back(l.To);
    }
    return false;
}
std::string FMaterialGraph::Connect(uint32_t from, int output, uint32_t to, int input) {
    const auto *a = Find(from), *b = Find(to);
    if (!a || !b || output < 0 || input < 0) return "One of the nodes does not exist";
    const auto *source = FindMaterialNode(a->Type), *target = FindMaterialNode(b->Type);
    if (!source || !target) return "One of the nodes has an unknown type";
    if (a->Type != "Function" && size_t(output) >= source->Outputs.size()) return "The node has no such output";
    if (b->Type != "Function" && size_t(input) >= target->Inputs.size()) return "The node has no such input";
    if (Reaches(to, from)) return "This would form a circle";
    Disconnect(to, input);
    Links.push_back({from, output, to, input});
    return {};
}
bool FMaterialGraph::Disconnect(uint32_t to, int input) {
    const auto old = Links.size();
    Links.erase(std::remove_if(Links.begin(), Links.end(), [&](const auto& l) { return l.To == to && l.Input == input; }), Links.end());
    return Links.size() != old;
}
const FMaterialLink* FMaterialGraph::LinkTo(uint32_t id, int input) const { for (const auto& l : Links) if (l.To == id && l.Input == input) return &l; return nullptr; }
FJson FMaterialGraph::ToJson() const {
    auto json = FJson::Object(), nodes = FJson::Array(), links = FJson::Array();
    json.Set("Blend", int(Blend));
    if (TwoSided) json.Set("TwoSided", true);
    if (IsFunction) json.Set("Function", true);
    for (const auto& n : Nodes) {
        auto node = FJson::Object();
        node.Set("Id", double(n.Id)); node.Set("Type", n.Type); node.Set("X", double(n.Place.x)); node.Set("Y", double(n.Place.y));
        if (n.Values.Size()) node.Set("Values", n.Values);
        nodes.Add(std::move(node));
    }
    for (const auto& l : Links) { auto link = FJson::Array(); for (const double v : {double(l.From), double(l.Output), double(l.To), double(l.Input)}) link.Add(v); links.Add(std::move(link)); }
    json.Set("Nodes", std::move(nodes));
    json.Set("Links", std::move(links));
    return json;
}
bool FMaterialGraph::FromJson(const FJson& json, FMaterialGraph& graph) {
    graph = {};
    if (!json.IsObject() || !json["Nodes"].IsArray()) return false;
    graph.Blend = EMaterialBlend(Whole(json["Blend"], 0, 0, 2));
    graph.TwoSided = json["TwoSided"].AsBool();
    graph.IsFunction = json["Function"].AsBool();
    std::set<uint32_t> ids;
    for (const auto& entry : json["Nodes"].Items()) {
        const auto& n = entry.second;
        FMaterialNode node;
        node.Id = uint32_t(std::max(0., n["Id"].AsNumber()));
        node.Type = n["Type"].AsString();
        node.Place = {float(n["X"].AsNumber()), float(n["Y"].AsNumber())};
        if (n["Values"].IsObject()) node.Values = n["Values"];
        if (!node.Id || !ids.insert(node.Id).second || graph.Nodes.size() >= 2000) return false;
        graph.Nodes.push_back(std::move(node));
    }
    // Links are checked like those a person makes, so a damaged file cannot contain a circle.
    for (const auto& l : json["Links"].Items()) if (l.second.Size() == 4) graph.Connect(uint32_t(l.second[size_t(0)].AsNumber()), int(l.second[size_t(1)].AsNumber()), uint32_t(l.second[size_t(2)].AsNumber()), int(l.second[size_t(3)].AsNumber()));
    return true;
}

FMaterialProgram CompileMaterial(const FMaterialGraph& graph, const FMaterialFunctionLoader& load, bool live) {
    FCompiler compiler{load, {}, live};
    FCompiler::FScope scope{graph, "n", nullptr, {}, 0, {}, {}, {}, 0};
    const auto root = std::find_if(graph.Nodes.begin(), graph.Nodes.end(), [&](const auto& n) { return n.Type == (graph.IsFunction ? "Function Output" : "Surface"); });
    if (root == graph.Nodes.end()) { compiler.out.Problems.push_back({0, graph.IsFunction ? "The function has no output" : "The node Surface is missing"}); return std::move(compiler.out); }
    if (graph.IsFunction) {
        // A function alone is only checked. Its first output becomes the color of the preview.
        const auto value = compiler.Input(scope, *root, *FindMaterialNode("Function Output"), 0);
        compiler.out.Code += "    o.base = " + FCompiler::To(value, 3) + ";\n";
        for (const auto& n : graph.Nodes) if (n.Type == "Function Output" && &n != &*root) compiler.Input(scope, n, *FindMaterialNode("Function Output"), 0);
        return std::move(compiler.out);
    }
    const auto& type = *FindMaterialNode("Surface");
    static const char* targets[]{"base", "metallic", "specular", "roughness", "glow", "opacity", "normal", "occlusion", "coat", "coatRoughness"};
    for (int i = 0; i < int(type.Inputs.size()); ++i) {
        const auto value = compiler.Input(scope, *root, type, i);
        compiler.out.Code += std::string("    o.") + targets[i] + " = " + FCompiler::To(value, type.Inputs[size_t(i)].Width) + ";\n";
    }
    if (std::count_if(compiler.out.Parameters.begin(), compiler.out.Parameters.end(), [](const auto& p) { return p.Name[0] != '#'; }) > 64) compiler.out.Problems.push_back({root->Id, "A material can have 64 parameters and pictures"});
    return std::move(compiler.out);
}
