#include "Animation/AnimationAssets.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include <filesystem>
namespace fs = std::filesystem;

namespace {
std::string Whole(const std::string& name, const std::string& package) { return !name.empty() && name[0] == ':' ? package + name : name; }
/** An asset inside of a package is replaced there, and everything else in it stays. */
bool Write(const std::string& name, const std::function<void(BPP::FPackageWriter&, const std::string&)>& add) {
    auto& assets = FAssets::Get();
    const auto colon = name.rfind(':');
    const auto package = name.substr(0, colon), part = colon == std::string::npos ? fs::u8path(name).filename().u8string() : name.substr(colon + 1);
    BPP::FPackageWriter writer;
    std::string file = FProject::Get().Content(package) + BPP::AssetExtension, inside;
    if (const auto known = assets.Find(package); !known.empty()) BPP::SplitAssetPath(known, file, inside);
    if (BPP::FPackageReader old; fs::exists(fs::u8path(file)) && old.Open(file)) for (const auto& record : old.Assets()) if (record.Name != part) { if (!writer.Copy(old, record)) return false; } else add(writer, part);
    add(writer, part);
    return assets.Save(file, writer);
}
}
FAnimationAssets& FAnimationAssets::Get() { static FAnimationAssets assets; return assets; }
FAnimationAssets::FAnimationAssets() : main(std::this_thread::get_id()) {}
bool FAnimationAssets::Main() {
    if (std::this_thread::get_id() != main) return false;
    if (const auto now = FAssets::Get().Revision(); now != seen) { std::lock_guard lock(mutex); seen = now; ++revision; skeletons.clear(); clips.clear(); graphs.clear(); }
    return true;
}
uint64_t FAnimationAssets::Revision() { Main(); return revision; }
std::shared_ptr<const FSkeleton> FAnimationAssets::Skeleton(const std::string& name) {
    const bool own = Main();
    { std::lock_guard lock(mutex); if (const auto found = skeletons.find(name); found != skeletons.end()) return found->second; }
    if (!own || name.empty()) return nullptr;
    auto result = std::make_shared<FSkeleton>();
    const bool good = FAssets::Get().Read(name, EAssetType::Skeleton, [&](const auto& package, const auto& record) { std::string type; FJson json; return BPP::ReadJson(package, record, type, json) && FSkeleton::FromJson(json, *result); });
    if (!good) LOG_ERR("There is no skeleton " + name);
    result->Name = name;
    std::lock_guard lock(mutex);
    return skeletons[name] = good ? result : nullptr;
}
std::shared_ptr<const FAnimationClip> FAnimationAssets::Clip(const std::string& name) {
    const bool own = Main();
    { std::lock_guard lock(mutex); if (const auto found = ownClips.find(name); found != ownClips.end()) return found->second; if (const auto found = clips.find(name); found != clips.end()) return found->second; }
    if (!own || name.empty()) return nullptr;
    auto result = std::make_shared<FAnimationClip>();
    std::string package;
    const bool good = FAssets::Get().Read(name, EAssetType::Animation, [&](const auto& reader, const auto& record) { return BPP::ReadAnimation(reader, record, *result); }, &package);
    if (!good) LOG_ERR("There is no animation " + name);
    result->Name = name;
    result->Skeleton = Whole(result->Skeleton, package);
    if (good && !result->Skeleton.empty()) Skeleton(result->Skeleton);
    std::lock_guard lock(mutex);
    return clips[name] = good ? result : nullptr;
}
std::shared_ptr<const FAnimationGraph> FAnimationAssets::Graph(const std::string& name) {
    const bool own = Main();
    { std::lock_guard lock(mutex); if (const auto found = ownGraphs.find(name); found != ownGraphs.end()) return found->second; if (const auto found = graphs.find(name); found != graphs.end()) return found->second; }
    if (!own || name.empty()) return nullptr;
    auto result = std::make_shared<FAnimationGraph>();
    std::string package;
    const bool good = FAssets::Get().Read(name, EAssetType::AnimationGraph, [&](const auto& reader, const auto& record) { std::string type; FJson json; return BPP::ReadJson(reader, record, type, json) && FAnimationGraph::FromJson(json, *result); }, &package);
    if (!good) LOG_ERR("There is no animation graph " + name);
    result->Name = name;
    result->Skeleton = Whole(result->Skeleton, package);
    if (good) Preload(*result);
    std::lock_guard lock(mutex);
    return graphs[name] = good ? result : nullptr;
}
void FAnimationAssets::Preload(const FAnimationGraph& graph) { for (const auto& clip : graph.Clips()) Clip(clip); if (!graph.Skeleton.empty()) Skeleton(graph.Skeleton); }
void FAnimationAssets::Override(const std::string& name, std::shared_ptr<const FAnimationClip> clip) { std::lock_guard lock(mutex); if (clip) ownClips[name] = std::move(clip); else ownClips.erase(name); }
void FAnimationAssets::Override(const std::string& name, std::shared_ptr<const FAnimationGraph> graph) { { std::lock_guard lock(mutex); if (graph) ownGraphs[name] = graph; else ownGraphs.erase(name); ++revision; } if (graph) Preload(*graph); }
bool FAnimationAssets::Save(const std::string& name, const FAnimationClip& clip) { return Write(name, [&](BPP::FPackageWriter& w, const std::string& part) { BPP::AddAnimation(w, part, clip); }); }
bool FAnimationAssets::Save(const std::string& name, const FAnimationGraph& graph) {
    auto uses = graph.Clips();
    if (!graph.Skeleton.empty()) uses.push_back(graph.Skeleton);
    return Write(name, [&](BPP::FPackageWriter& w, const std::string& part) { BPP::AddJson(w, EAssetType::AnimationGraph, part, "AnimationGraph", graph.ToJson(), uses); });
}
bool FAnimationAssets::Save(const std::string& name, const FSkeleton& skeleton) { return Write(name, [&](BPP::FPackageWriter& w, const std::string& part) { BPP::AddJson(w, EAssetType::Skeleton, part, "Skeleton", skeleton.ToJson()); }); }
