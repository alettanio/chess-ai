#pragma once
/* Animations as keys over time, and everything that is made of several of them. */
#include "Animation/Skeleton.hpp"
#include "Core/Assets/Package.hpp"
#include <memory>

enum class EKeyMode : uint8_t { Linear, Step, Smooth };   ///< Smooth passes through every key without corners.
template<class T> struct TKeys {
    std::vector<float> Times;
    std::vector<T> Values;
    bool Empty() const { return Times.empty(); }
    /** @brief Add a key or replace the one at the same time. Returns its number. */
    size_t Set(float time, const T& value) {
        size_t i = 0;
        while (i < Times.size() && Times[i] < time - 1e-4f) ++i;
        if (i < Times.size() && Times[i] <= time + 1e-4f) { Values[i] = value; return i; }
        Times.insert(Times.begin() + std::ptrdiff_t(i), time);
        Values.insert(Values.begin() + std::ptrdiff_t(i), value);
        return i;
    }
    bool Remove(float time) { for (size_t i = 0; i < Times.size(); ++i) if (std::abs(Times[i] - time) <= 1e-4f) { Times.erase(Times.begin() + std::ptrdiff_t(i)); Values.erase(Values.begin() + std::ptrdiff_t(i)); return true; } return false; }
};
/** Keys of one bone. A part without keys stays as in the rest pose. */
struct FAnimationTrack { std::string Bone; TKeys<glm::vec3> Position, Scale; TKeys<glm::quat> Rotation; EKeyMode Mode = EKeyMode::Linear; };
/** A number over time. "Morph.Smile" moves the morph target Smile, all others can be read by a game. */
struct FAnimationCurve { std::string Name; TKeys<float> Keys; EKeyMode Mode = EKeyMode::Smooth; };
/** Something happens at a time, for example a footstep. With a length it also has an end. */
struct FAnimationNotify { std::string Name; float Time = 0, Length = 0; };
struct FFiredNotify { std::string Name; enum class EKind : uint8_t { Event, Begin, End } Kind = EKind::Event; };

struct BPP_ANIMATION FAnimationClip {
    std::string Name, Skeleton;                 ///< Assets.
    float Length = 1, Speed = 1;
    float Rate = 30;                            ///< Frames per second for the time line. Keys may lie between them.
    bool Loop = true;
    /** The movement of the root moves the character instead of the mesh. */
    bool RootMotion = false;
    /** The clip is a difference to its first frame and is added to others. */
    bool Additive = false;
    std::vector<FAnimationTrack> Tracks;
    std::vector<FAnimationCurve> Curves;
    std::vector<FAnimationNotify> Notifies;

    FAnimationTrack* Track(const std::string& bone, bool add = false);
    FAnimationCurve* Curve(const std::string& name, bool add = false);
    /** @brief Pose at a time in seconds. Bones without keys take the rest pose. bones limits the work to the first ones for distant characters, or is -1. */
    void Sample(const FSkeleton& skeleton, float time, FPose& pose, int depth = -1) const;
    FBoneTransform SampleBone(const FAnimationTrack& track, float time, const FBoneTransform& rest) const;
    float SampleCurve(const std::string& name, float time, float fallback = 0) const;
    /** @brief Movement of the root between two times. A smaller end means that the clip began again. */
    FBoneTransform RootDelta(const FSkeleton& skeleton, float from, float to) const;
    /** @brief Notifies between two times, in their order. */
    void Collect(float from, float to, bool looped, std::vector<FFiredNotify>& fired) const;
    size_t NumKeys() const;
    void Sort();
    /**
     * @brief Remove keys that others describe well enough.
     * @param distance Largest error of a position in meters.
     * @param degrees Largest error of a rotation.
     * @return Number of keys that were removed.
     */
    size_t Reduce(float distance = .0005f, float degrees = .1f);
};
BPP_ANIMATION float SampleKeys(const TKeys<float>& keys, float time, EKeyMode mode, float fallback);

/** Clips at places of a line or an area, for example standing, walking and running by speed and direction. */
struct BPP_ANIMATION FBlendSpace {
    struct FSample { std::string Clip; glm::vec2 Place{0}; };
    std::string Name, X = "Speed", Y;           ///< Variables. Without Y the space is a line.
    glm::vec2 Low{0}, High{1};
    float Smooth = .15f;                        ///< Seconds until the place has followed most of a change.
    std::vector<FSample> Samples;
    /** @brief Share of every sample at a place. The sum is 1. */
    std::vector<float> Weights(glm::vec2 place) const;
};
/** A clip that a game starts at any time over everything else, for example an attack. */
struct FMontage {
    struct FSection { std::string Name; float Start = 0; std::string Next; };   ///< Next is played afterwards. Its own name repeats it.
    std::string Name, Clip, Slot = "Body";
    float BlendIn = .15f, BlendOut = .2f, Rate = 1;
    std::vector<FSection> Sections;
};

namespace BPP {
/** @brief Keys are stored with 16 bits per number, rotations with 48 bits. */
BPP_ANIMATION void AddAnimation(FPackageWriter& package, const std::string& name, const FAnimationClip& clip);
BPP_ANIMATION bool ReadAnimation(const FPackageReader& package, const FAssetRecord& record, FAnimationClip& clip);
}
