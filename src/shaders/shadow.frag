#version 460
// Holes in leaves and grids let the light through. Only used while such a material is in the scene.
#extension GL_EXT_nonuniform_qualifier : require
#include "scene.glsl"
layout(location = 0) in vec2 inTexCoord;
layout(location = 1) flat in uint inObject;
layout(location = 2) flat in uint inTexture;
layout(set = 0, binding = 2) uniform sampler2D globalTextures[];

void main() {
    ObjectMaterial m = materials[inObject];
    if ((m.flags & Masked) == 0u) return;
    float a = m.color.a;
    if (inTexture != 0xFFFFu) a *= texture(globalTextures[nonuniformEXT(inTexture)], inTexCoord).a;
    uint map = m.maps[OpacityMap >> 1] >> ((OpacityMap & 1u) * 16u) & 0xFFFFu;
    if (map != 0xFFFFu) a *= texture(globalTextures[nonuniformEXT(map & 0x3FFFu)], inTexCoord)[map >> 14];
    if (a < m.alphaCut) discard;
}
