#pragma once
/* Bones, poses and the mathematics between them. A pose has one local transform for every bone of a skeleton. */
#include "Core/Json.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef BPP_ANIMATION_EXPORTS
#define BPP_ANIMATION __declspec(dllexport)
#else
#define BPP_ANIMATION __declspec(dllimport)
#endif

struct FBoneTransform {
    glm::vec3 Position{0};
    glm::quat Rotation{1, 0, 0, 0};
    glm::vec3 Scale{1};
    glm::mat4 Matrix() const { auto m = glm::mat4_cast(Rotation); m[0] *= Scale.x; m[1] *= Scale.y; m[2] *= Scale.z; m[3] = glm::vec4(Position, 1); return m; }
    glm::vec3 Apply(glm::vec3 p) const { return Position + Rotation * (Scale * p); }
    /** @brief First the other one, then this. Uneven scales of a turned child are approximated. */
    FBoneTransform operator*(const FBoneTransform& child) const { return {Apply(child.Position), glm::normalize(Rotation * child.Rotation), Scale * child.Scale}; }
    BPP_ANIMATION FBoneTransform Inverse() const;
    /** @brief Position, rotation and scale of a matrix without shear. */
    BPP_ANIMATION static FBoneTransform FromMatrix(const glm::mat4& m);
};
BPP_ANIMATION FBoneTransform Mix(const FBoneTransform& a, const FBoneTransform& b, float amount);

struct FBone { std::string Name; int Parent = -1; FBoneTransform Rest; };
using FPose = std::vector<FBoneTransform>;

/** @brief Hierarchy of bones. A parent always stands before its children. */
struct BPP_ANIMATION FSkeleton {
    std::string Name;                           ///< Of the asset.
    std::vector<FBone> Bones;
    int Find(const std::string& name) const;
    /** @brief Add a bone. Returns -1 when the parent does not exist or the name is used. */
    int Add(const std::string& name, int parent, const FBoneTransform& rest);
    size_t Num() const { return Bones.size(); }
    FPose RestPose() const;
    bool IsBelow(int bone, int ancestor) const;
    int Depth(int bone) const;
    /** @brief 1 for a bone and everything below it, 0 for others. With a falloff the first bones of the branch take part only a little. */
    std::vector<float> Mask(const std::string& bone, int falloff = 0) const;
    /** @brief The bone that carries all others and moves with the character. */
    int Root() const { return Bones.empty() ? -1 : 0; }
    /** @brief Hips: the first bone from the root with several children. */
    int Hips() const;
    /** @brief Transform of every bone relative to the object. */
    void ToObject(const FPose& local, FPose& object) const;
    void ToLocal(const FPose& object, FPose& local) const;
    /** @brief Height of the rest pose, for example to compare two characters. */
    float Height() const;
    FJson ToJson() const;
    static bool FromJson(const FJson& json, FSkeleton& skeleton);
};

// ---- Poses -----------------------------------------------------------------
/** @param mask Share of the second pose for every bone, or null for all. */
BPP_ANIMATION void BlendPose(FPose& pose, const FPose& other, float amount, const std::vector<float>* mask = nullptr);
/** @brief Difference between a pose and a reference, for AddPose. */
BPP_ANIMATION FPose MakeAdditive(const FPose& pose, const FPose& reference);
BPP_ANIMATION void AddPose(FPose& pose, const FPose& difference, float amount, const std::vector<float>* mask = nullptr);

// ---- Inverse kinematics. All places are relative to the object. -------------
/**
 * @brief Bend two bones, so the third one reaches a point: hip, knee, foot.
 * @param pole Direction in which the middle joint bends. A zero vector keeps the present direction.
 */
BPP_ANIMATION bool SolveTwoBones(const FSkeleton& skeleton, FPose& local, int end, glm::vec3 target, glm::vec3 pole, float amount = 1);
/** @brief Move a chain of bones with FABRIK until its last one reaches a point. bones is the number of links above the end. */
BPP_ANIMATION bool SolveChain(const FSkeleton& skeleton, FPose& local, int end, int bones, glm::vec3 target, float amount = 1, int iterations = 12);
/**
 * @brief Turn a bone, so one of its axes points at a target.
 * @param forward Axis in the rest pose of the object, usually {0, 0, 1}.
 * @param limit Largest angle in degrees between the animation and the target.
 */
BPP_ANIMATION bool SolveLookAt(const FSkeleton& skeleton, FPose& local, int bone, glm::vec3 target, glm::vec3 forward = {0, 0, 1}, float limit = 80, float amount = 1);

// ---- Retargeting -------------------------------------------------------------
/** @brief Plays poses of one skeleton on another one with other proportions and names. */
class BPP_ANIMATION FRetarget {
public:
    /** @brief Bones are matched by name and by their role in the body, for example "mixamorig:LeftArm" and "upperarm_l". */
    FRetarget(const FSkeleton& from, const FSkeleton& to);
    /** @brief Pair of bones that the names do not show. An empty source name removes a pair. */
    void Map(const std::string& to, const std::string& from);
    void Apply(const FPose& from, FPose& to) const;
    int SourceOf(int bone) const { return source[size_t(bone)]; }
    size_t NumMatched() const;
    /** @brief The role of a bone from its name: "leftarm", "spine1", ... or the simplified name. */
    static std::string RoleOf(const std::string& name);
private:
    FSkeleton a, b;
    FPose restA, restB;
    std::vector<int> source;
    float scale = 1;
};
