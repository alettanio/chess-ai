#pragma once
#include "Animation/AnimationGraph.hpp"
#include <mutex>
#include <thread>

/** @brief Loaded skeletons, clips and graphs. Files are only read on the main thread. Other threads get what is loaded already. */
class BPP_ANIMATION FAnimationAssets {
public:
    static FAnimationAssets& Get();
    std::shared_ptr<const FSkeleton> Skeleton(const std::string& name);
    std::shared_ptr<const FAnimationClip> Clip(const std::string& name);
    std::shared_ptr<const FAnimationGraph> Graph(const std::string& name);
    /** @brief Load everything a graph needs, so players on other threads find it. */
    void Preload(const FAnimationGraph& graph);
    /** @brief Changes when files were changed. Players have to be set up again then. */
    uint64_t Revision();
    /** @brief Show this version of a clip or graph instead of the file, for editors. Null shows the file again. */
    void Override(const std::string& name, std::shared_ptr<const FAnimationClip> clip);
    void Override(const std::string& name, std::shared_ptr<const FAnimationGraph> graph);

    static bool Save(const std::string& name, const FAnimationClip& clip);
    static bool Save(const std::string& name, const FAnimationGraph& graph);
    static bool Save(const std::string& name, const FSkeleton& skeleton);
private:
    FAnimationAssets();
    bool Main();
    std::mutex mutex;
    std::thread::id main;
    uint64_t seen = 0, revision = 1;
    std::map<std::string, std::shared_ptr<const FSkeleton>> skeletons;
    std::map<std::string, std::shared_ptr<const FAnimationClip>> clips, ownClips;
    std::map<std::string, std::shared_ptr<const FAnimationGraph>> graphs, ownGraphs;
};
