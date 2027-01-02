#include "Engine/Materials/MaterialLibrary.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Core/Assets/Package.hpp"
#include "Core/Core.h"
#include <algorithm>

namespace { uint64_t HashOf(const std::string& text) { return BPP::HashBytes(text.data(), text.size()); } }

FMaterialLibrary& FMaterialLibrary::Get() { static FMaterialLibrary library; return library; }
uint32_t FMaterialLibrary::Graph(const std::string& name, const FMaterialProgram& program) {
    if (!program.IsValid()) return 0;
    std::string all = program.Code + "\n" + program.Globals;
    for (const auto& p : program.Parameters) all += "\n" + p.Name + "|" + std::to_string(int(p.Kind)) + "|" + p.Texture + "|" + std::to_string(p.Default.x) + "|" + std::to_string(p.Default.y) + "|" + std::to_string(p.Default.z) + "|" + std::to_string(p.Default.w) + "|" + std::to_string(p.Numbers);
    const auto hash = HashOf(all);
    for (size_t i = 0; i < graphs.size(); ++i) if (graphs[i].hash == hash) { graphs[i].name = name; return uint32_t(i) + 1; }
    // Defaults do not change the code, but instances are filled from them, so such a graph has a number of its own.
    graphs.push_back({name, program, hash});
    animated |= all.find("ubo.clock") != std::string::npos;
    ++codeRevision;
    return uint32_t(graphs.size());
}
uint32_t FMaterialLibrary::Preview(const FMaterialProgram& program) {
    if (!previewGraph) { graphs.push_back({"Preview", {}, 0}); previewGraph = uint32_t(graphs.size()); ++codeRevision; }
    if (!program.IsValid()) return previewGraph;
    auto& known = graphs[previewGraph - 1].program;
    // The places of its values depend on the number of parameters.
    if (known.Parameters.size() != program.Parameters.size()) for (size_t i = blocks.size(); i--;) if (blocks[i].graph == previewGraph) { free[blocks[i].size].push_back(blocks[i].place); blocks.erase(blocks.begin() + std::ptrdiff_t(i)); }
    if (known.Code != program.Code || known.Globals != program.Globals) { ++codeRevision; animated |= (program.Code + program.Globals).find("ubo.clock") != std::string::npos; }
    known = program;
    return previewGraph;
}
const std::vector<FMaterialParameter>* FMaterialLibrary::ParametersOf(uint32_t graph) const { return graph && graph <= graphs.size() ? &graphs[graph - 1].program.Parameters : nullptr; }
uint32_t FMaterialLibrary::Take(uint32_t size) {
    if (auto& list = free[size]; !list.empty()) { const auto place = list.back(); list.pop_back(); return place; }
    if (values.size() + size > MaxValues) { LOG_ERR("There is no room for more material parameters"); return 0; }
    const auto place = uint32_t(values.size());
    values.resize(values.size() + size);
    return place;
}
bool FMaterialLibrary::Fill(const FGraph& graph, const FJson& own, uint32_t place) {
    bool changed = false;
    for (size_t i = 0; i < graph.program.Parameters.size(); ++i) {
        const auto& p = graph.program.Parameters[i];
        const auto& value = own[p.Name.c_str()];
        glm::vec4 v = p.Default;
        if (p.Kind == FMaterialParameter::EKind::Texture) {
            const auto& name = value.Kind() == FJson::EKind::String ? value.AsString() : p.Texture;
            const auto id = name.empty() ? UINT32_MAX : FAssets::Get().Texture(name, p.Numbers);
            v = glm::vec4(float(std::min(id, 0x3FFFu)), 0, 0, 0);
        } else if (value.Kind() == FJson::EKind::Number) v = p.Kind == FMaterialParameter::EKind::Scalar ? glm::vec4(float(value.AsNumber()), 0, 0, 0) : glm::vec4(glm::vec3(float(value.AsNumber())), v.w);
        else for (size_t k = 0; k < value.Size() && k < 4; ++k) v[int(k)] = float(value[k].AsNumber(v[int(k)]));
        for (int k = 0; k < 4; ++k) if (!std::isfinite(v[k])) v[k] = p.Default[k];
        auto& target = values[place + i];
        changed |= target != v;
        target = v;
    }
    return changed;
}
uint32_t FMaterialLibrary::Parameters(uint32_t graph, const FJson& own, uint64_t owner) {
    if (!graph || graph > graphs.size()) return 0;
    const auto& g = graphs[graph - 1];
    const auto size = uint32_t(g.program.Parameters.size());
    if (!size) { Release(owner); return 0; }
    const auto hash = owner ? 0 : HashOf(own.ToString(0));
    for (auto& b : blocks) {
        if (owner ? b.owner != owner : b.owner || b.graph != graph || b.hash != hash) continue;
        if (b.graph != graph) { Release(owner); break; }
        if (owner && Fill(g, own, b.place)) ++valueRevision;
        return b.place;
    }
    const auto place = Take(size);
    if (!place) return 0;
    Fill(g, own, place);
    ++valueRevision;
    blocks.push_back({graph, place, size, hash, owner});
    return place;
}
void FMaterialLibrary::Release(uint64_t owner) {
    if (!owner) return;
    for (size_t i = 0; i < blocks.size(); ++i) if (blocks[i].owner == owner) { free[blocks[i].size].push_back(blocks[i].place); blocks.erase(blocks.begin() + std::ptrdiff_t(i)); return; }
}
std::vector<uint32_t> FMaterialLibrary::Textures() const {
    std::vector<uint32_t> list;
    for (const auto& b : blocks) { const auto& p = graphs[b.graph - 1].program.Parameters; for (size_t i = 0; i < p.size(); ++i) if (p[i].Kind == FMaterialParameter::EKind::Texture) if (const auto id = uint32_t(values[b.place + i].x); id < 0x3FFF) list.push_back(id); }
    std::sort(list.begin(), list.end());
    list.erase(std::unique(list.begin(), list.end()), list.end());
    return list;
}
std::string FMaterialLibrary::Code(const std::vector<uint32_t>& broken, uint32_t only) const {
    std::string functions, cases;
    std::map<std::string, uint32_t> written;
    for (uint32_t id = 1; id <= graphs.size(); ++id) {
        if (only && id != only) continue;
        const auto& program = graphs[id - 1].program;
        const bool bad = std::find(broken.begin(), broken.end(), id) != broken.end();
        // Graphs that only differ in the defaults of their parameters use the same function.
        const auto text = bad ? std::string("    o.base = vec3(1.0, 0.0, 0.6);\n    o.glow = vec3(0.5, 0.0, 0.3);\n") : program.Code + program.Globals;
        const auto [entry, fresh] = written.try_emplace(text, id);
        const auto name = "graph_" + std::to_string(entry->second);
        if (fresh) {
            const auto named = [&](std::string s) { for (size_t at = 0; (at = s.find("NAME_", at)) != std::string::npos;) s.replace(at, 5, name + "_"); return s; };
            functions += (bad ? std::string() : named(program.Globals)) + "void " + name + "(uint p, GraphInput i, inout GraphOutput o) {\n" + (bad ? text : named(program.Code)) + "}\n";
        }
        cases += "        case " + std::to_string(id) + "u: " + name + "(p, i, o); break;\n";
    }
    return "#define GRAPHS\n" + functions + "void runGraph(uint id, uint p, GraphInput i, inout GraphOutput o) {\n    switch (id) {\n" + cases + "        default: break;\n    }\n}\n";
}
