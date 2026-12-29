#pragma once
/*
 * Animation curves and widget animations (Unreal FCurveSequence and UWidgetAnimation).
 * Any numeric or color property listed in WidgetClass.cpp can be animated by name, and so can the render transform.
 */
#include "Core/Json.hpp"
#include "Core/Systems/Memory.hpp"
#include "PWidget/WidgetClass.hpp"
#include "Slate/Slate.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace BPP::Slate {
enum class EEasing : uint8_t {
    Linear, SineIn, SineOut, SineInOut, QuadIn, QuadOut, QuadInOut, CubicIn, CubicOut, CubicInOut, ExpoIn, ExpoOut, ExpoInOut,
    CircIn, CircOut, CircInOut, BackIn, BackOut, BackInOut, ElasticIn, ElasticOut, ElasticInOut, BounceIn, BounceOut, BounceInOut, Step, Count
};
/** @brief Eased progress for t between 0 and 1. Back and elastic curves leave that range on purpose. */
SLATE_API float Ease(EEasing easing, float t);
SLATE_API const char* EasingName(EEasing easing);
SLATE_API EEasing FindEasing(const std::string& name, EEasing fallback = EEasing::Linear);

/** @brief Value that follows a target like a damped spring. It does not depend on the frame rate. */
struct FSpring {
    float Value = 0, Velocity = 0, Target = 0;
    /** @brief Returns true while the value still moves. Speed is about the inverse of the time to arrive. */
    SLATE_API bool Tick(float seconds, float speed = 12.0f);
};

enum class ECurveInterpolation : uint8_t { Constant, Linear, Cubic, Eased };
struct FCurveKey {
    float Time = 0, Value = 0;
    /** Used from this key to the next one. */
    ECurveInterpolation Interpolation = ECurveInterpolation::Cubic;
    EEasing Easing = EEasing::Linear;
};
/** @brief Curve through sorted keys. Cubic segments use automatic tangents that never overshoot. */
class SLATE_API FCurve {
public:
    FCurve() = default;
    /** @brief One eased segment. */
    FCurve(float from, float to, float duration, EEasing easing = EEasing::CubicOut, float delay = 0);
    FCurve& AddKey(float time, float value, ECurveInterpolation interpolation = ECurveInterpolation::Cubic, EEasing easing = EEasing::Linear);
    float Evaluate(float time) const;
    float Duration() const { return keys.empty() ? 0 : keys.back().Time; }
    const std::vector<FCurveKey>& Keys() const { return keys; }
private:
    float Tangent(size_t index) const;
    std::vector<FCurveKey> keys;
};

/** @brief Curves for one property. A color or vector has one curve per component; missing curves keep the value. */
struct FAnimationTrack {
    /** Widget ID in the .hud file. 0 is the widget the animation was started on. */
    uint32_t Widget = 0;
    /** RenderOpacity, Translation, Scale, Angle or the name of a property of the widget class. */
    std::string Property;
    std::vector<FCurve> Curves;
};
struct SLATE_API FWidgetAnimation {
    std::string Name;
    std::vector<FAnimationTrack> Tracks;

    float Duration() const;
    /** @brief Add an eased change of a property. Returns *this, so calls can be chained. */
    FWidgetAnimation& Add(const std::string& property, std::vector<float> from, std::vector<float> to, float duration,
                          EEasing easing = EEasing::CubicOut, float delay = 0, uint32_t widget = 0);
    FJson ToJson() const;
    static bool FromJson(const FJson& json, FWidgetAnimation& out, std::string* error = nullptr);

    static FWidgetAnimation FadeIn(float duration = 0.18f);
    static FWidgetAnimation FadeOut(float duration = 0.18f);
    static FWidgetAnimation PopIn(float duration = 0.22f);
    static FWidgetAnimation SlideIn(FVector2D from, float duration = 0.25f);
    static FWidgetAnimation Shake(float distance = 8.0f, float duration = 0.4f);
};

/** @brief Reads and writes animated properties. Null when the widget has no such property. */
class SLATE_API FPropertyBinding {
public:
    static std::unique_ptr<FPropertyBinding> Create(Widget& widget, const std::string& property);
    virtual ~FPropertyBinding() = default;
    virtual std::vector<float> Get() const = 0;
    virtual void Set(const std::vector<float>& values) = 0;
};

enum class EPlayMode : uint8_t { Forward, Reverse, PingPong };
struct FPlayOptions {
    int32_t Loops = 1;              ///< 0 repeats until it is stopped.
    float Speed = 1, StartAt = 0;
    EPlayMode Mode = EPlayMode::Forward;
    bool RestoreState = false;      ///< Give properties their old values back at the end.
    std::function<void()> OnFinished;
};

/** @brief Runs widget animations. Call Tick once per frame. */
class SLATE_API FWidgetAnimator {
public:
    static FWidgetAnimator& Get();
    /** @brief Start an animation. Older animations of the same properties are replaced. Widget IDs are looked up in the user widget. */
    FHandle Play(const FWidgetAnimation& animation, Widget& widget, FPlayOptions options = {});
    /** @brief Stop without calling OnFinished. */
    void Stop(FHandle handle);
    /** @brief Forget a widget. Call it before an animated widget is deleted. */
    void StopAll(const Widget* widget);
    void Pause(FHandle handle, bool paused);
    bool IsPlaying(FHandle handle) const;
    float Position(FHandle handle) const;
    /** @brief Advance all animations. Returns true when a property changed. */
    bool Tick(float seconds);
    size_t Num() const { return players.Num(); }
private:
    struct Track { Widget* widget; std::string property; std::unique_ptr<FPropertyBinding> binding; std::vector<FCurve> curves; std::vector<float> original; };
    struct Player { std::vector<Track> tracks; FPlayOptions options; float duration = 0, time = 0; int32_t loop = 0; bool paused = false; };
    TPool<Player> players;
    static void Apply(Player& player);
};
}
