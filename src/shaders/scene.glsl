// Data that the shaders of the scene share. Same layouts as UniformBufferObject, ObjectData and ObjectMaterial in C++.
layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    vec4 lightPositionRange[8];
    vec4 lightColorPower[8];
    ivec4 sceneInfo;    // lamps, preview camera, 1 + object to hide, view mode, see ViewModes.hpp
    vec4 shading;       // ambient light, exposure, strength of the selection color, 1 for soft highlights
    vec4 sunDirection;  // towards the sun, w strength
    vec4 sunColor;      // w: 1 only shines while there are no lamps
    vec4 skyTop;        // w: 1 when the sky is visible
    vec4 skyHorizon;    // w: size of the sun in the sky, 0 hides it
    vec4 skyGround;
    vec4 fogColor;      // w density
    vec4 fogShape;      // height where it begins to thin out, how fast, 1 to use the color of the horizon
    vec4 eye;           // position of the camera, w: 1 for a perspective
    mat4 shadowMatrix[4];
    vec4 shadowEnd;     // distance from the camera where each cascade ends
    vec4 shadowInfo;    // cascades, softness in texels, strength, 1 / size of the map
    mat4 camera;            // projection and view without the movement for temporal smoothing
    mat4 previousCamera;    // the same of the last frame
    vec4 screen;            // size of the picture in pixels and 1 / size
    vec4 history;           // used part of the images of the last frame, 1 when they are valid, number of the frame
    vec4 screenEffects;     // strength of ambient occlusion and reflections, length of contact shadows, soft shadows with a real width
    vec4 clusterInfo;       // nearest and farthest distance, 1 when the clusters are used, number of lamps
    vec4 skyLight;          // strength, last level of the cube, number of probes, 1 when there is a cube
    vec4 volumetric;        // 1 when the volume is used, farthest distance, scattering direction, 1 / width of the lamp shadow map
    vec4 probePlace[8];     // position, distance over which it fades out
    vec4 probeSize[8];      // half size of the box, layer of the cube
    vec4 clock;             // seconds since the start
} ubo;

struct ObjectMaterial {
    vec4 color;         // w opacity
    float roughness, metallic, emission;
    uint flags;         // 1 casts no shadow, 2 receives none
    vec2 tiling, offset;
    vec3 glow; float alphaCut;
    float normalStrength, occlusionStrength, height, specular;
    uint maps[4];       // two textures each: 14 bits number, 2 bits channel, 0xFFFF is none. See EMaterialMap
    float clearCoat, coatRoughness;
    uint graph, parameters;     // material made of nodes, 0 for none, and the place of its values
};
const uint NoShadow = 1u, ReceivesNoShadow = 2u, TwoSided = 4u, Masked = 8u, FlipGreen = 16u;
const uint NormalMap = 0u, MetallicMap = 1u, RoughnessMap = 2u, OcclusionMap = 3u, HeightMap = 4u, GlowMap = 5u, OpacityMap = 6u, ColorMap = 7u;
layout(std430, set = 1, binding = 0) readonly buffer MaterialBuffer { ObjectMaterial materials[]; };

// Parts of the surface shader that the scene does not use are left out of its pipeline, see ESceneFeatures in C++.
layout(constant_id = 0) const bool WithLamps = true;
layout(constant_id = 1) const bool WithScreen = true;       // occlusion, reflections and contact shadows of the last picture
layout(constant_id = 2) const bool WithSurroundings = true;
layout(constant_id = 3) const bool WithFogVolume = true;
layout(constant_id = 4) const bool WithMaps = true;         // and varnish
layout(constant_id = 5) const bool WithSoftSun = true;
layout(constant_id = 6) const bool WithGraphs = true;

bool sunShines() { return ubo.sunDirection.w > 0.0 && (ubo.sunColor.w < 0.5 || ubo.sceneInfo.x == 0); }

/** Color of the sky in a direction, without the sun. */
vec3 skyColor(vec3 d) {
    vec3 up = mix(ubo.skyHorizon.rgb, ubo.skyTop.rgb, pow(clamp(d.y, 0.0, 1.0), 0.5));
    return mix(up, ubo.skyGround.rgb, smoothstep(0.0, 0.12, -d.y));
}
vec3 display(vec3 color) { return color * ubo.shading.y; }

// The images of the scene contain light without a limit. Values above 1 are stored on a flat curve, so averaging the
// samples of an edge gives a smooth step even beside a lamp. scene_output.frag turns it back.
vec3 store(vec3 color) {
#ifdef PREVIEW
    // The picture of an asset goes straight to a widget.
    color = max(color, 0.0);
    return clamp(color * (2.51 * color + 0.03) / (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);
#elif defined(RAW)
    color = clamp(color, 0.0, 200.0);
    return color;
#elif defined(DIRECT)
    color = max(color, 0.0);
    return ubo.shading.w > 0.5 ? clamp(color * (2.51 * color + 0.03) / (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0) : color;
#else
    color = clamp(color, 0.0, 1000.0);
    float most = max(color.r, max(color.g, color.b));
    return most <= 1.0 ? color : color * ((2.0 - 1.0 / most) / most);
#endif
}
