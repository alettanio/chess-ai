// Lamps, reflection probes and volumes with a look of their own.
#include "Engine/Assets/Assets.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>

namespace BPP::SceneEditor {
namespace {
constexpr const char* Types[] = {"Point", "Spot", "Area", "Probe", "Look"};
struct FNumber { const char* name; float FLampSettings::* member; float low, high; };
constexpr FNumber Numbers[]{{"Inner", &FLampSettings::inner, 0, 85}, {"Outer", &FLampSettings::outer, 1, 85}, {"Width", &FLampSettings::width, .01f, 1000}, {"Height", &FLampSettings::height, .01f, 1000},
    {"Fade", &FLampSettings::fade, 0, 1000}, {"Softness", &FLampSettings::softness, 0, 10}, {"Fog", &FLampSettings::fog, 0, 100}};
}
bool FLampSettings::operator==(const FLampSettings& o) const {
    for (const auto& n : Numbers) if (this->*n.member != o.*n.member) return false;
    return type == o.type && box == o.box && shadows == o.shadows && contact == o.contact && picture == o.picture && look == o.look;
}
FJson LampToJson(const FLampSettings& lamp) {
    static const FLampSettings usual;
    auto json = FJson::Object();
    if (lamp.type != usual.type) json.Set("Type", Types[size_t(lamp.type)]);
    for (const auto& n : Numbers) if (lamp.*n.member != usual.*n.member) json.Set(n.name, double(lamp.*n.member));
    if (lamp.box != usual.box) { auto box = FJson::Array(); for (int i = 0; i < 3; ++i) box.Add(double(lamp.box[i])); json.Set("Box", std::move(box)); }
    if (lamp.shadows) json.Set("Shadows", true);
    if (lamp.contact) json.Set("Contact", true);
    if (!lamp.picture.empty()) json.Set("Picture", lamp.picture);
    if (lamp.look != usual.look) json.Set("Look", PostToJson(lamp.look));
    return json;
}
void LampFromJson(const FJson& json, FLampSettings& lamp) {
    if (json.Has("Type")) for (size_t i = 0; i < std::size(Types); ++i) if (json["Type"].AsString() == Types[i]) lamp.type = ELightType(i);
    for (const auto& n : Numbers) if (json.Has(n.name)) if (const auto v = float(json[n.name].AsNumber()); std::isfinite(v)) lamp.*n.member = std::clamp(v, n.low, n.high);
    if (const auto& box = json["Box"]; box.Size() == 3) for (size_t i = 0; i < 3; ++i) lamp.box[int(i)] = std::clamp(float(box[i].AsNumber()), .01f, 100000.f);
    if (json.Has("Shadows")) lamp.shadows = json["Shadows"].AsBool();
    if (json.Has("Contact")) lamp.contact = json["Contact"].AsBool();
    if (json.Has("Picture")) lamp.picture = json["Picture"].AsString();
    if (json.Has("Look")) { lamp.look = {}; PostFromJson(json["Look"], lamp.look); }
}

void Scene::CollectLights(glm::vec3 eye, std::vector<FSceneLight>& lights, std::vector<FSceneProbe>& probes, FPostProcess& look) const {
    lights.clear();
    probes.clear();
    look = environment.look;
    struct FVolume { const FLampSettings* lamp; float size, weight; };
    std::vector<FVolume> volumes;
    for (size_t i = 0; i < components.size(); ++i) {
        const auto& c = components[i];
        if (c.kind != Primitive::Light || c.hidden) continue;
        const auto& data = objects[i].data;
        const auto turn = glm::quat(glm::radians(data.rotation));
        const auto& s = c.lamp;
        // The scale of a lamp belongs to its icon.
        const auto box = s.box;
        if (s.type == ELightType::Probe) { probes.push_back({data.position, box, s.fade, c.uid ? c.uid : uint32_t(i) + 1}); continue; }
        if (s.type == ELightType::Look) {
            const auto away = glm::abs(glm::inverse(turn) * (eye - data.position)) - box;
            const float outside = glm::length(glm::max(away, glm::vec3(0)));
            const float weight = s.fade > 0 ? 1 - outside / s.fade : outside > 0 ? 0.f : 1.f;
            if (weight > 0) volumes.push_back({&s, box.x * box.y * box.z, weight});
            continue;
        }
        if (c.power <= 0) continue;
        FSceneLight l;
        l.position = data.position;
        l.range = c.range;
        l.color = c.color;
        l.power = c.power;
        l.type = s.type;
        l.direction = turn * glm::vec3(0, -1, 0);
        l.right = turn * glm::vec3(1, 0, 0);
        l.inner = std::min(s.inner, s.outer);
        l.outer = s.outer;
        l.width = s.width;
        l.height = s.height;
        l.shadows = s.shadows;
        l.contact = s.contact;
        l.softness = s.softness;
        l.fog = s.fog;
        if (!s.picture.empty()) l.picture = FAssets::Get().Texture(s.picture);
        l.id = c.uid ? c.uid : uint32_t(i) + 1;
        lights.push_back(std::move(l));
    }
    // With more lamps than the renderer can take, the nearest ones shine.
    if (lights.size() > MaxSceneLights) {
        const auto reach = [&](const FSceneLight& l) { return glm::length(l.position - eye) - l.range; };
        std::nth_element(lights.begin(), lights.begin() + MaxSceneLights, lights.end(), [&](const auto& a, const auto& b) { return reach(a) < reach(b); });
        lights.resize(MaxSceneLights);
    }
    // A small volume lies inside of a larger one, so it comes last.
    std::stable_sort(volumes.begin(), volumes.end(), [](const FVolume& a, const FVolume& b) { return a.size > b.size; });
    for (const auto& v : volumes) look = MixPost(look, v.lamp->look, v.weight);
}
}
