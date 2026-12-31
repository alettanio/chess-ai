// Data that the shaders of the scene share. Same layouts as UniformBufferObject, ObjectData and ObjectMaterial in C++.
layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    vec4 lightPositionRange[8];
    vec4 lightColorPower[8];
    ivec4 sceneInfo;    // lamps, preview camera, 1 + object to hide, view mode: 0 lit, 1 unlit, 2 normals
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
} ubo;

struct ObjectMaterial {
    vec4 color;         // w opacity
    float roughness, metallic, emission;
    uint flags;         // 1 casts no shadow, 2 receives none
    vec2 tiling, offset;
};
layout(std430, set = 1, binding = 0) readonly buffer MaterialBuffer { ObjectMaterial materials[]; };

bool sunShines() { return ubo.sunDirection.w > 0.0 && (ubo.sunColor.w < 0.5 || ubo.sceneInfo.x == 0); }

/** Color of the sky in a direction, without the sun. */
vec3 skyColor(vec3 d) {
    vec3 up = mix(ubo.skyHorizon.rgb, ubo.skyTop.rgb, pow(clamp(d.y, 0.0, 1.0), 0.5));
    return mix(up, ubo.skyGround.rgb, smoothstep(0.0, 0.12, -d.y));
}
vec3 display(vec3 color) {
    color *= ubo.shading.y;
    // Bright colors approach white slowly instead of being cut off (ACES curve of Narkowicz).
    if (ubo.shading.w > 0.5) color = clamp(color * (2.51 * color + 0.03) / (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);
    return color;
}
