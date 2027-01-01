#pragma once
#include "Engine/Api.hpp"
#include "Core/Json.hpp"
#include <glm/glm.hpp>
#include <cstddef>
#include <vector>

/**
 * How the finished picture looks. Every scene has one, and volumes can change it in a part of the world.
 * All values are numbers, so two of them can be mixed. PostFields describes each one for the editor, files and scripts.
 */
struct FPostProcess {
    float ToneCurve = 0;            ///< 0 as in the settings of the program, 1 none, 2 ACES, 3 film, 4 neutral.
    float Exposure = 0;             ///< Brighter or darker in stops. 1 is twice as bright.
    float AutoExposure = 0;         ///< 1 measures the picture and follows it like an eye.
    float MinExposure = -4, MaxExposure = 4;    ///< Limits of the measured brightness in stops.
    float ExposureSpeed = 1.5f;     ///< How fast the eye gets used to another brightness.
    float MiddleGray = .18f;        ///< Brightness that the measured picture gets.
    float Bloom = 0;                ///< Glow around bright places.
    float BloomThreshold = 1;       ///< Only brighter places glow. 0 lets everything glow a little.
    float BloomSize = .65f;
    float LensFlare = 0;            ///< Reflections of bright places inside of the lens.
    float Saturation = 1, Contrast = 1;
    float Temperature = 0, Tint = 0;            ///< -1 is cold or green, 1 is warm or pink.
    glm::vec3 Lift{0}, Gamma{1}, Gain{1};       ///< Color of dark, middle and bright places.
    float Vignette = 0;             ///< Darker corners.
    float Grain = 0;                ///< Noise of a film.
    float ChromaticAberration = 0;  ///< Colored edges near the border.
    float FocusDistance = 0;        ///< Distance to the sharp part. 0 keeps everything sharp.
    float FocusRange = 1;           ///< Depth of the part that stays sharp.
    float FocusBlur = 10;           ///< Largest blur in pixels of a picture with 1080 lines.
    float MotionBlur = 0;           ///< Trace of fast movements. .5 is the shutter of a film.
    float AmbientOcclusion = 0;     ///< Darker corners and gaps, calculated from the picture (GTAO).
    float OcclusionRadius = .6f;    ///< Largest distance of what darkens a place.
    float Reflections = 0;          ///< Mirrors what is visible on the screen (SSR).
    float ContactShadows = 0;       ///< Length of small shadows that shadow maps miss.
    float SoftShadows = 0;          ///< Width of the sun. Edges become softer with the distance to what covers them.
    float SkyLight = 0;             ///< Light and mirrors from the sky, a picture or probes (IBL). 0 uses the simple ambient light.
    float VolumetricFog = 0;        ///< 1 lets lamps and the sun shine through the fog of the scene.
    float FogDistance = 80;         ///< Depth of the volume.
    float FogScattering = .5f;      ///< Positive values shine mostly towards the camera.
    BPP_ENGINE bool operator==(const FPostProcess& o) const;
    bool operator!=(const FPostProcess& o) const { return !(*this == o); }
};
/** One value of FPostProcess. */
struct FPostField {
    const char *Name, *Group, *Label, *Tooltip;
    size_t Offset = 0;
    int Parts = 1;
    float Low = 0, High = 1, Step = .01f;
    int Digits = 2;
    std::vector<const char*> Choices;           ///< Texts for a value that is a choice.
    float& Of(FPostProcess& p, int part = 0) const { return reinterpret_cast<float*>(reinterpret_cast<char*>(&p) + Offset)[part]; }
    float Of(const FPostProcess& p, int part = 0) const { return Of(const_cast<FPostProcess&>(p), part); }
};
BPP_ENGINE const std::vector<FPostField>& PostFields();
/** @brief Only what differs from the default. */
BPP_ENGINE FJson PostToJson(const FPostProcess& settings);
BPP_ENGINE void PostFromJson(const FJson& json, FPostProcess& settings);
/** @brief Mix two looks. Choices change in the middle. */
BPP_ENGINE FPostProcess MixPost(const FPostProcess& a, const FPostProcess& b, float weight);
/** @brief A complete look by name: "Neutral", "Realistic", "Cinematic", "Night", "Dream", "OldFilm". False for unknown ones. */
BPP_ENGINE bool PostPreset(const std::string& name, FPostProcess& settings);
