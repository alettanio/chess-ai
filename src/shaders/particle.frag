#version 460
#extension GL_EXT_nonuniform_qualifier : require
#include "scene.glsl"
layout(location = 0) in vec4 inColor;
layout(location = 1) in vec2 inPlace;
layout(location = 2) flat in uint inTexture;
layout(location = 3) flat in vec2 inGlowHardness;
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 2) uniform sampler2D globalTextures[];

void main() {
    vec4 color = inColor;
    if (inTexture != 0xFFFFFFFFu) color *= texture(globalTextures[nonuniformEXT(inTexture)], inPlace * vec2(0.5, -0.5) + 0.5);
    else {
        float fade = clamp((1.0 - length(inPlace)) / max(1.0 - inGlowHardness.y, 0.03), 0.0, 1.0);
        color.a *= fade * fade * (3.0 - 2.0 * fade);
    }
    if (color.a < 0.002) discard;
    outColor = vec4(store(display(color.rgb)) * color.a, color.a * (1.0 - inGlowHardness.x));
}
