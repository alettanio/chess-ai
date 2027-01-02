#include "Engine/Renderer/PostSettings.hpp"
#include <algorithm>
#include <cmath>

const std::vector<FPostField>& PostFields() {
#define AT(name) #name
#define OF(name) offsetof(FPostProcess, name)
    static const std::vector<FPostField> fields{
        {AT(SkyLight), "Light", "Sky light", "Light and mirrors from the sky, a picture of the surroundings or probes. 0 uses the simple ambient light", OF(SkyLight), 1, 0, 8, .05f, 2, {}},
        {AT(AmbientOcclusion), "Light", "Ambient occlusion", "Darker corners and gaps", OF(AmbientOcclusion), 1, 0, 4, .05f, 2, {}},
        {AT(OcclusionRadius), "Light", "Occlusion radius", "Largest distance of what darkens a place", OF(OcclusionRadius), 1, .05f, 10, .05f, 2, {}},
        {AT(Reflections), "Light", "Screen reflections", "Smooth surfaces mirror what is visible on the screen", OF(Reflections), 1, 0, 1, .05f, 2, {}},
        {AT(ContactShadows), "Light", "Contact shadows", "Length of small shadows where things touch. 0 is off", OF(ContactShadows), 1, 0, 2, .01f, 2, {}},
        {AT(SoftShadows), "Light", "Soft sun shadows", "Width of the sun. Shadows become softer with the distance to what covers them", OF(SoftShadows), 1, 0, 1, .01f, 2, {}},
        {AT(VolumetricFog), "Light", "Volumetric fog", "The sun and lamps shine through the fog of the scene", OF(VolumetricFog), 1, 0, 1, 1, 0, {"Off", "On"}},
        {AT(FogDistance), "Light", "Fog distance", "Depth of the volume", OF(FogDistance), 1, 5, 1000, 1, 0, {}},
        {AT(FogScattering), "Light", "Fog scattering", "Higher values shine mostly towards the camera", OF(FogScattering), 1, -.9f, .9f, .05f, 2, {}},
        {AT(ToneCurve), "Exposure", "Tone curve", "How bright light becomes a color of the screen", OF(ToneCurve), 1, 0, 4, 1, 0, {"As in the settings", "None", "ACES", "Film", "Neutral"}},
        {AT(Exposure), "Exposure", "Exposure", "Brighter or darker. 1 is twice as bright", OF(Exposure), 1, -10, 10, .1f, 2, {}},
        {AT(AutoExposure), "Exposure", "Eye adaptation", "Measures the picture and follows it like an eye", OF(AutoExposure), 1, 0, 1, 1, 0, {"Off", "On"}},
        {AT(MinExposure), "Exposure", "Darkest", "Limit of the measured brightness", OF(MinExposure), 1, -10, 10, .1f, 1, {}},
        {AT(MaxExposure), "Exposure", "Brightest", "Limit of the measured brightness", OF(MaxExposure), 1, -10, 10, .1f, 1, {}},
        {AT(ExposureSpeed), "Exposure", "Speed", "How fast the eye gets used to another brightness", OF(ExposureSpeed), 1, .05f, 20, .1f, 2, {}},
        {AT(MiddleGray), "Exposure", "Middle gray", "Brightness that the measured picture gets", OF(MiddleGray), 1, .02f, 1, .01f, 2, {}},
        {AT(Bloom), "Lens", "Bloom", "Glow around bright places", OF(Bloom), 1, 0, 4, .05f, 2, {}},
        {AT(BloomThreshold), "Lens", "Bloom threshold", "Only brighter places glow", OF(BloomThreshold), 1, 0, 20, .05f, 2, {}},
        {AT(BloomSize), "Lens", "Bloom size", "Width of the glow", OF(BloomSize), 1, 0, 1, .01f, 2, {}},
        {AT(LensFlare), "Lens", "Lens flare", "Reflections of bright places inside of the lens", OF(LensFlare), 1, 0, 4, .05f, 2, {}},
        {AT(FocusDistance), "Lens", "Focus distance", "Distance to the sharp part. 0 keeps everything sharp", OF(FocusDistance), 1, 0, 10000, .1f, 2, {}},
        {AT(FocusRange), "Lens", "Focus range", "Depth of the part that stays sharp", OF(FocusRange), 1, 0, 1000, .1f, 2, {}},
        {AT(FocusBlur), "Lens", "Largest blur", "In pixels of a picture with 1080 lines", OF(FocusBlur), 1, 0, 40, .5f, 1, {}},
        {AT(MotionBlur), "Lens", "Motion blur", "Trace of fast movements. 0.5 is the shutter of a film", OF(MotionBlur), 1, 0, 1, .05f, 2, {}},
        {AT(ChromaticAberration), "Lens", "Color fringes", "Colored edges near the border", OF(ChromaticAberration), 1, 0, 2, .05f, 2, {}},
        {AT(Vignette), "Lens", "Vignette", "Darker corners", OF(Vignette), 1, 0, 1, .05f, 2, {}},
        {AT(Grain), "Lens", "Film grain", "Noise of a film", OF(Grain), 1, 0, 1, .05f, 2, {}},
        {AT(Saturation), "Colors", "Saturation", "0 is black and white", OF(Saturation), 1, 0, 3, .05f, 2, {}},
        {AT(Contrast), "Colors", "Contrast", "Difference between dark and bright", OF(Contrast), 1, .2f, 3, .05f, 2, {}},
        {AT(Temperature), "Colors", "Temperature", "Cold or warm", OF(Temperature), 1, -1, 1, .05f, 2, {}},
        {AT(Tint), "Colors", "Tint", "Green or pink", OF(Tint), 1, -1, 1, .05f, 2, {}},
        {AT(Lift), "Colors", "Dark places", "Color added to dark places", OF(Lift), 3, -.5f, .5f, .01f, 2, {}},
        {AT(Gamma), "Colors", "Middle", "Color of places between dark and bright", OF(Gamma), 3, .2f, 5, .01f, 2, {}},
        {AT(Gain), "Colors", "Bright places", "Color of bright places", OF(Gain), 3, 0, 4, .01f, 2, {}}};
#undef AT
#undef OF
    return fields;
}
bool FPostProcess::operator==(const FPostProcess& o) const {
    for (const auto& f : PostFields()) for (int i = 0; i < f.Parts; ++i) if (f.Of(*this, i) != f.Of(o, i)) return false;
    return true;
}
FJson PostToJson(const FPostProcess& settings) {
    const FPostProcess usual;
    auto json = FJson::Object();
    for (const auto& f : PostFields()) {
        bool differs = false;
        for (int i = 0; i < f.Parts; ++i) differs |= f.Of(settings, i) != f.Of(usual, i);
        if (!differs) continue;
        if (f.Parts == 1) { json.Set(f.Name, double(f.Of(settings))); continue; }
        auto list = FJson::Array();
        for (int i = 0; i < f.Parts; ++i) list.Add(double(f.Of(settings, i)));
        json.Set(f.Name, std::move(list));
    }
    return json;
}
void PostFromJson(const FJson& json, FPostProcess& settings) {
    for (const auto& f : PostFields()) {
        if (!json.Has(f.Name)) continue;
        const auto& value = json[f.Name];
        for (int i = 0; i < f.Parts; ++i) {
            const double number = f.Parts == 1 ? value.AsNumber(f.Of(settings)) : value[size_t(i)].AsNumber(f.Of(settings, i));
            if (std::isfinite(number)) f.Of(settings, i) = std::clamp(float(number), f.Low, f.High);
        }
    }
}
FPostProcess MixPost(const FPostProcess& a, const FPostProcess& b, float weight) {
    if (weight <= 0) return a;
    if (weight >= 1) return b;
    auto result = a;
    for (const auto& f : PostFields()) for (int i = 0; i < f.Parts; ++i) {
        const float x = f.Of(a, i), y = f.Of(b, i);
        // A focus of 0 means that everything is sharp, so there is nothing between it and a distance.
        const bool jumps = !f.Choices.empty() || (f.Offset == offsetof(FPostProcess, FocusDistance) && (x <= 0 || y <= 0));
        f.Of(result, i) = jumps ? (weight < .5f ? x : y) : x + (y - x) * weight;
    }
    return result;
}
bool PostPreset(const std::string& name, FPostProcess& s) {
    FPostProcess p;
    const auto light = [&] { p.SkyLight = 1; p.AmbientOcclusion = 1; p.Reflections = .8f; p.ContactShadows = .15f; p.SoftShadows = .03f; p.ToneCurve = 4; p.Bloom = .15f; };
    if (name == "Neutral") {}
    else if (name == "Realistic") light();
    else if (name == "Cinematic") { light(); p.ToneCurve = 2; p.Exposure = .4f; p.Bloom = .4f; p.LensFlare = .15f; p.Vignette = .35f; p.Grain = .12f; p.Contrast = 1.08f; p.Saturation = 1.05f; p.MotionBlur = .4f; p.Lift = {-.005f, 0, .012f}; p.Gain = {1.04f, 1, .95f}; }
    else if (name == "Night") { light(); p.SkyLight = .25f; p.ToneCurve = 3; p.Bloom = .8f; p.BloomThreshold = .6f; p.Temperature = -.35f; p.Saturation = .85f; p.Vignette = .4f; }
    else if (name == "Dream") { light(); p.Bloom = 1.2f; p.BloomThreshold = .35f; p.BloomSize = .85f; p.Contrast = .88f; p.Saturation = 1.2f; p.Temperature = .15f; p.ChromaticAberration = .3f; }
    else if (name == "OldFilm") { p.ToneCurve = 3; p.Saturation = 0; p.Contrast = 1.2f; p.Grain = .7f; p.Vignette = .7f; p.Gain = {1.05f, 1, .86f}; p.Bloom = .3f; }
    else return false;
    s = p;
    return true;
}
