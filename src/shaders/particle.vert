#version 460
#include "scene.glsl"
layout(location = 0) in vec4 inPlace;       // position and size
layout(location = 1) in vec4 inColor;
layout(location = 2) in vec2 inTurnGlow;
layout(location = 3) in uint inTexture;
layout(location = 4) in float inHardness;
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outPlace;
layout(location = 2) flat out uint outTexture;
layout(location = 3) flat out vec2 outGlowHardness;

const vec2 corners[6] = vec2[](vec2(-1,-1), vec2(1,-1), vec2(1,1), vec2(-1,-1), vec2(1,1), vec2(-1,1));

void main() {
    vec2 corner = corners[gl_VertexIndex];
    float c = cos(inTurnGlow.x), s = sin(inTurnGlow.x);
    vec4 center = ubo.view * vec4(inPlace.xyz, 1.0);
    center.xy += mat2(c, s, -s, c) * corner * inPlace.w * 0.5;
    gl_Position = ubo.proj * center;
    outColor = inColor;
    outPlace = corner;
    outTexture = inTexture;
    outGlowHardness = vec2(inTurnGlow.y, inHardness);
}
