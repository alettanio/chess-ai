#include "Slate/Animation.hpp"
#include "Slate/Painter.hpp"
#include "PWidget/TextEdit.hpp"
#include <algorithm>
#include <cmath>

namespace BPP::Slate {
namespace {
constexpr float Pi = 3.14159265f;
constexpr const char* EasingNames[]{"Linear", "SineIn", "SineOut", "SineInOut", "QuadIn", "QuadOut", "QuadInOut", "CubicIn", "CubicOut", "CubicInOut",
    "ExpoIn", "ExpoOut", "ExpoInOut", "CircIn", "CircOut", "CircInOut", "BackIn", "BackOut", "BackInOut", "ElasticIn", "ElasticOut", "ElasticInOut",
    "BounceIn", "BounceOut", "BounceInOut", "Step"};
static_assert(std::size(EasingNames) == size_t(EEasing::Count));
constexpr const char* InterpolationNames[]{"Constant", "Linear", "Cubic", "Eased"};

// The start of each family. The other two directions follow by symmetry.
float EaseIn(int family, float t) {
    switch (family) {
        case 0: return 1 - std::cos(t * Pi / 2);
        case 1: return t * t;
        case 2: return t * t * t;
        case 3: return t <= 0 ? 0 : std::pow(2.f, 10 * t - 10);
        case 4: return 1 - std::sqrt(std::max(0.f, 1 - t * t));
        case 5: return t * t * (2.70158f * t - 1.70158f);
        case 6: return t <= 0 ? 0 : t >= 1 ? 1 : -std::pow(2.f, 10 * t - 10) * std::sin((t * 10 - 10.75f) * 2 * Pi / 3);
        default: {
            float u = 1 - t;
            constexpr float n = 7.5625f, d = 2.75f;
            if (u < 1 / d) u = n * u * u;
            else if (u < 2 / d) { u -= 1.5f / d; u = n * u * u + .75f; }
            else if (u < 2.5f / d) { u -= 2.25f / d; u = n * u * u + .9375f; }
            else { u -= 2.625f / d; u = n * u * u + .984375f; }
            return 1 - u;
        }
    }
}
class MemberBinding final : public FPropertyBinding {
public:
    MemberBinding(Widget& widget, std::initializer_list<float*> members) : members(members) { (void)widget; }
    std::vector<float> Get() const override { std::vector<float> v; for (const auto* m : members) v.push_back(*m); return v; }
    void Set(const std::vector<float>& v) override { for (size_t i = 0; i < members.size() && i < v.size(); ++i) *members[i] = v[i]; }
private:
    std::vector<float*> members;
};
class ClassBinding final : public FPropertyBinding {
public:
    ClassBinding(Widget& widget, const FWidgetProperty& property) : widget(widget), property(property) {}
    std::vector<float> Get() const override {
        const auto value = property.Get(widget);
        if (IsNumber()) return {float(value.AsFloat())};
        return ParseNumbers(value.AsString());
    }
    void Set(const std::vector<float>& v) override {
        if (v.empty()) return;
        if (property.Kind == EWidgetPropertyKind::Int) property.Set(widget, BppValue(int64_t(std::lround(v[0]))));
        else if (IsNumber()) property.Set(widget, BppValue(v[0]));
        else if (v.size() == 4) property.Set(widget, BppValue(FormatNumbers({v[0], v[1], v[2], v[3]})));
        else if (v.size() == 2) property.Set(widget, BppValue(FormatNumbers({v[0], v[1]})));
    }
private:
    bool IsNumber() const { return property.Kind == EWidgetPropertyKind::Float || property.Kind == EWidgetPropertyKind::Int; }
    Widget& widget;
    const FWidgetProperty& property;
};
Widget* FindById(Widget& root, uint32_t id) {
    if (!id) return &root;
    const auto* user = dynamic_cast<UserWidget*>(&root);
    if (!user) return nullptr;
    const auto& ids = user->Content.widgetIds;
    const auto it = std::find(ids.begin(), ids.end(), id);
    const auto index = size_t(it - ids.begin());
    return it == ids.end() || index >= user->Content.allWidgets.size() ? nullptr : user->Content.allWidgets[index].get();
}
}

float Ease(EEasing easing, float t) {
    t = std::clamp(t, 0.f, 1.f);
    if (easing == EEasing::Linear || easing >= EEasing::Count) return t;
    if (easing == EEasing::Step) return t < 1 ? 0.f : 1.f;
    const int index = int(easing) - 1, family = index / 3;
    switch (index % 3) {
        case 0: return EaseIn(family, t);
        case 1: return 1 - EaseIn(family, 1 - t);
        default: return t < .5f ? EaseIn(family, t * 2) / 2 : 1 - EaseIn(family, 2 - t * 2) / 2;
    }
}
const char* EasingName(EEasing easing) { return easing < EEasing::Count ? EasingNames[size_t(easing)] : EasingNames[0]; }
EEasing FindEasing(const std::string& name, EEasing fallback) {
    for (size_t i = 0; i < size_t(EEasing::Count); ++i) if (name == EasingNames[i]) return EEasing(i);
    return fallback;
}
bool FSpring::Tick(float seconds, float speed) {
    // Exact solution of a critically damped spring, stable for any time step.
    const float omega = speed * 2, offset = Value - Target, change = (Velocity + omega * offset) * seconds, decay = std::exp(-omega * seconds);
    Value = Target + (offset + change) * decay;
    Velocity = (Velocity - omega * change) * decay;
    if (std::abs(Value - Target) > 1e-3f || std::abs(Velocity) > 1e-2f) return true;
    const bool moved = Value != Target;
    Value = Target;
    Velocity = 0;
    return moved;
}

FCurve::FCurve(float from, float to, float duration, EEasing easing, float delay) {
    if (delay > 0) AddKey(0, from, ECurveInterpolation::Constant);
    AddKey(delay, from, ECurveInterpolation::Eased, easing);
    AddKey(delay + duration, to);
}
FCurve& FCurve::AddKey(float time, float value, ECurveInterpolation interpolation, EEasing easing) {
    const auto at = std::upper_bound(keys.begin(), keys.end(), time, [](float t, const FCurveKey& k) { return t < k.Time; });
    if (at != keys.begin() && std::prev(at)->Time == time) *std::prev(at) = {time, value, interpolation, easing};
    else keys.insert(at, {time, value, interpolation, easing});
    return *this;
}
float FCurve::Tangent(size_t i) const {
    if (i == 0 || i + 1 >= keys.size()) return 0;
    const float before = (keys[i].Value - keys[i - 1].Value) / (keys[i].Time - keys[i - 1].Time);
    const float after = (keys[i + 1].Value - keys[i].Value) / (keys[i + 1].Time - keys[i].Time);
    // A turning point is flat. Otherwise the harmonic mean keeps the curve between its keys.
    return before * after <= 0 ? 0 : 2 * before * after / (before + after);
}
float FCurve::Evaluate(float time) const {
    if (keys.empty()) return 0;
    if (time <= keys.front().Time) return keys.front().Value;
    if (time >= keys.back().Time) return keys.back().Value;
    const auto next = std::upper_bound(keys.begin(), keys.end(), time, [](float t, const FCurveKey& k) { return t < k.Time; });
    const size_t i = size_t(next - keys.begin()) - 1;
    const auto &a = keys[i], &b = keys[i + 1];
    const float length = b.Time - a.Time, t = (time - a.Time) / length;
    switch (a.Interpolation) {
        case ECurveInterpolation::Constant: return a.Value;
        case ECurveInterpolation::Linear: return a.Value + (b.Value - a.Value) * t;
        case ECurveInterpolation::Eased: return a.Value + (b.Value - a.Value) * Ease(a.Easing, t);
        default: break;
    }
    const float t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * a.Value + (t3 - 2 * t2 + t) * length * Tangent(i) + (3 * t2 - 2 * t3) * b.Value + (t3 - t2) * length * Tangent(i + 1);
}

float FWidgetAnimation::Duration() const {
    float duration = 0;
    for (const auto& track : Tracks) for (const auto& curve : track.Curves) duration = std::max(duration, curve.Duration());
    return duration;
}
FWidgetAnimation& FWidgetAnimation::Add(const std::string& property, std::vector<float> from, std::vector<float> to, float duration, EEasing easing, float delay, uint32_t widget) {
    FAnimationTrack track{widget, property, {}};
    for (size_t i = 0; i < std::min(from.size(), to.size()); ++i) track.Curves.emplace_back(from[i], to[i], duration, easing, delay);
    Tracks.push_back(std::move(track));
    return *this;
}
FWidgetAnimation FWidgetAnimation::FadeIn(float duration) { return FWidgetAnimation{"FadeIn", {}}.Add("RenderOpacity", {0}, {1}, duration); }
FWidgetAnimation FWidgetAnimation::FadeOut(float duration) { return FWidgetAnimation{"FadeOut", {}}.Add("RenderOpacity", {1}, {0}, duration, EEasing::CubicIn); }
FWidgetAnimation FWidgetAnimation::PopIn(float duration) {
    return FWidgetAnimation{"PopIn", {}}.Add("RenderOpacity", {0}, {1}, duration * .6f).Add("Scale", {.9f, .9f}, {1, 1}, duration, EEasing::BackOut);
}
FWidgetAnimation FWidgetAnimation::SlideIn(FVector2D from, float duration) {
    return FWidgetAnimation{"SlideIn", {}}.Add("RenderOpacity", {0}, {1}, duration).Add("Translation", {from.X, from.Y}, {0, 0}, duration);
}
FWidgetAnimation FWidgetAnimation::Shake(float distance, float duration) {
    FCurve curve;
    constexpr int swings = 6;
    for (int i = 0; i <= swings; ++i) curve.AddKey(duration * float(i) / swings, i == 0 || i == swings ? 0 : distance * (i % 2 ? 1.f : -1.f) * (1 - float(i) / swings));
    return {"Shake", {{0, "Translation", {curve}}}};
}
FJson FWidgetAnimation::ToJson() const {
    FJson json = FJson::Object(), tracks = FJson::Array();
    json.Set("name", Name);
    for (const auto& track : Tracks) {
        FJson item = FJson::Object(), curves = FJson::Array();
        if (track.Widget) item.Set("widget", int(track.Widget));
        item.Set("property", track.Property);
        for (const auto& curve : track.Curves) {
            FJson keys = FJson::Array();
            for (const auto& key : curve.Keys()) {
                FJson k = FJson::Object();
                k.Set("time", double(key.Time));
                k.Set("value", double(key.Value));
                k.Set("mode", InterpolationNames[size_t(key.Interpolation)]);
                if (key.Interpolation == ECurveInterpolation::Eased) k.Set("easing", EasingName(key.Easing));
                keys.Add(std::move(k));
            }
            curves.Add(std::move(keys));
        }
        item.Set("curves", std::move(curves));
        tracks.Add(std::move(item));
    }
    json.Set("tracks", std::move(tracks));
    return json;
}
bool FWidgetAnimation::FromJson(const FJson& json, FWidgetAnimation& out, std::string* error) {
    const auto fail = [&](const char* text) { if (error) *error = text; return false; };
    if (!json["tracks"].IsArray()) return fail("The animation has no list of tracks");
    FWidgetAnimation result;
    result.Name = json["name"].AsString();
    for (const auto& [unused, item] : json["tracks"].Items()) {
        FAnimationTrack track;
        track.Widget = uint32_t(std::clamp(item["widget"].AsNumber(), 0., 4e9));
        track.Property = item["property"].AsString();
        if (track.Property.empty() || item["curves"].Size() > 4) return fail("A track needs a property and up to four curves");
        for (const auto& [name, keys] : item["curves"].Items()) {
            FCurve curve;
            for (const auto& [index, key] : keys.Items()) {
                const double time = key["time"].AsNumber(-1), value = key["value"].AsNumber();
                if (!(time >= 0 && time < 1e6) || !std::isfinite(value)) return fail("A key has an invalid time or value");
                auto mode = ECurveInterpolation::Cubic;
                for (size_t i = 0; i < std::size(InterpolationNames); ++i) if (key["mode"].AsString() == InterpolationNames[i]) mode = ECurveInterpolation(i);
                curve.AddKey(float(time), float(value), mode, FindEasing(key["easing"].AsString()));
            }
            track.Curves.push_back(std::move(curve));
        }
        result.Tracks.push_back(std::move(track));
    }
    out = std::move(result);
    return true;
}

std::unique_ptr<FPropertyBinding> FPropertyBinding::Create(Widget& w, const std::string& property) {
    auto& t = w.RenderTransform;
    if (property == "RenderOpacity") return std::make_unique<MemberBinding>(w, std::initializer_list<float*>{&w.RenderOpacity});
    if (property == "Translation") return std::make_unique<MemberBinding>(w, std::initializer_list<float*>{&t.Translation.X, &t.Translation.Y});
    if (property == "Scale") return std::make_unique<MemberBinding>(w, std::initializer_list<float*>{&t.Scale.X, &t.Scale.Y});
    if (property == "Shear") return std::make_unique<MemberBinding>(w, std::initializer_list<float*>{&t.Shear.X, &t.Shear.Y});
    if (property == "Angle") return std::make_unique<MemberBinding>(w, std::initializer_list<float*>{&t.Angle});
    const auto* type = ClassOfWidget(w);
    const auto* found = type ? type->FindAnyProperty(property) : nullptr;
    if (!found || !found->Get || !found->Set) return nullptr;
    switch (found->Kind) {
        case EWidgetPropertyKind::Int: case EWidgetPropertyKind::Float: case EWidgetPropertyKind::Color: case EWidgetPropertyKind::Vector2:
            return std::make_unique<ClassBinding>(w, *found);
        default: return nullptr;
    }
}

FWidgetAnimator& FWidgetAnimator::Get() { static FWidgetAnimator animator; return animator; }
FHandle FWidgetAnimator::Play(const FWidgetAnimation& animation, Widget& root, FPlayOptions options) {
    Player player;
    for (const auto& track : animation.Tracks) {
        auto* widget = FindById(root, track.Widget);
        auto binding = widget ? FPropertyBinding::Create(*widget, track.Property) : nullptr;
        if (!binding) continue;
        auto original = binding->Get();
        // Two animations of one property would fight. The new one wins.
        players.ForEach([&](FHandle, Player& other) {
            auto& tracks = other.tracks;
            tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.widget == widget && t.property == track.Property; }), tracks.end());
        });
        player.tracks.push_back({widget, track.Property, std::move(binding), track.Curves, std::move(original)});
    }
    if (player.tracks.empty()) return {};
    player.duration = std::max(animation.Duration(), 1e-4f);
    player.time = std::clamp(options.StartAt, 0.f, player.duration);
    options.Speed = std::max(options.Speed, 0.f);
    player.options = std::move(options);
    Apply(player);
    RequestRepaint();
    return players.Add(std::move(player));
}
void FWidgetAnimator::Apply(Player& player) {
    const auto& o = player.options;
    const bool backwards = o.Mode == EPlayMode::Reverse || (o.Mode == EPlayMode::PingPong && player.loop % 2);
    const float time = backwards ? player.duration - player.time : player.time;
    for (auto& track : player.tracks) {
        auto values = track.binding->Get();
        for (size_t i = 0; i < std::min(values.size(), track.curves.size()); ++i) if (!track.curves[i].Keys().empty()) values[i] = track.curves[i].Evaluate(time);
        track.binding->Set(values);
    }
}
void FWidgetAnimator::Stop(FHandle handle) {
    if (auto* player = players.Get(handle); player && player->options.RestoreState) for (auto& t : player->tracks) t.binding->Set(t.original);
    players.Remove(handle);
}
void FWidgetAnimator::StopAll(const Widget* widget) {
    std::vector<FHandle> empty;
    players.ForEach([&](FHandle handle, Player& player) {
        auto& tracks = player.tracks;
        tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [&](const Track& t) { return t.widget == widget; }), tracks.end());
        if (tracks.empty()) empty.push_back(handle);
    });
    for (const auto handle : empty) players.Remove(handle);
}
void FWidgetAnimator::Pause(FHandle handle, bool paused) { if (auto* player = players.Get(handle)) player->paused = paused; }
bool FWidgetAnimator::IsPlaying(FHandle handle) const { const auto* player = players.Get(handle); return player && !player->paused; }
float FWidgetAnimator::Position(FHandle handle) const { const auto* player = players.Get(handle); return player ? player->time : 0; }
bool FWidgetAnimator::Tick(float seconds) {
    bool changed = false;
    std::vector<FHandle> finished;
    players.ForEach([&](FHandle handle, Player& player) {
        if (player.paused) return;
        player.time += seconds * player.options.Speed;
        bool done = player.tracks.empty();
        while (player.time >= player.duration && !done) {
            if (player.options.Loops > 0 && player.loop + 1 >= player.options.Loops) { player.time = player.duration; done = true; break; }
            player.time -= player.duration;
            // Keep the counter small in endless animations, but remember the direction.
            player.loop = player.options.Loops ? player.loop + 1 : (player.loop + 1) % 2;
        }
        Apply(player);
        changed = true;
        if (done) finished.push_back(handle);
    });
    for (const auto handle : finished) {
        auto* player = players.Get(handle);
        if (!player) continue;
        if (player->options.RestoreState) for (auto& t : player->tracks) t.binding->Set(t.original);
        // The callback may start another animation or delete the widget.
        const auto callback = std::move(player->options.OnFinished);
        players.Remove(handle);
        if (callback) callback();
    }
    if (changed) RequestRepaint();
    return changed;
}
}
