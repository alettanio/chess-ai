#version 460
#extension GL_EXT_nonuniform_qualifier : require

layout(location = 0) in vec2 inTexCoord;
layout(location = 1) in vec3 inNormal;
layout(location = 2) flat in uint inTextureId;
layout(location = 3) flat in uint inNoLighting;
layout(location = 4) flat in uint inSelected;

layout(location = 5) in vec3 inWorldPosition;
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    vec4 lightPositionRange[8];
    vec4 lightColorPower[8];
    ivec4 sceneInfo; // w: 0 lit, 1 unlit, 2 normals
    vec4 shading;    // ambient light, exposure, strength of the selection color
} ubo;

layout(set = 0, binding = 2) uniform sampler2D globalTextures[];

void main() {
    // Read the texture ID provided by the vertex shader from the object SSBO.
    if (inNoLighting == 2u) {
        outColor = inSelected != 0u ? vec4(1.0,0.36,0.04,1.0) : vec4(1.0,0.83,0.28,1.0);
        return;
    }
    uint texIndex = inTextureId;

    if (texIndex == 0xFFFFu) {
        outColor = vec4(0.5, 0.5, 0.5, 1.0); // Use gray when no texture is assigned.
    } else {
        outColor = texture(globalTextures[nonuniformEXT(texIndex)], inTexCoord);
    }

    if (ubo.sceneInfo.w == 2 && inNoLighting == 0u) {
        outColor.rgb = normalize(inNormal) * 0.5 + 0.5;
    } else if (ubo.sceneInfo.w == 0 && inNoLighting == 0u) {
        vec3 n = normalize(inNormal);
        vec3 light = vec3(ubo.shading.x);
        if (ubo.sceneInfo.x == 0)
            light = vec3(max(dot(n, normalize(vec3(0.5, 1.0, 0.3))), ubo.shading.x));
        for (int i=0; i<ubo.sceneInfo.x; ++i) {
            vec3 delta = ubo.lightPositionRange[i].xyz - inWorldPosition;
            float d = max(length(delta), 0.001);
            float falloff = max(1.0 - d / max(ubo.lightPositionRange[i].w, 0.001), 0.0);
            vec4 source = ubo.lightColorPower[i];
            light += source.rgb * source.w * falloff * falloff * max(dot(n, delta/d), 0.0);
        }
        outColor.rgb *= light * ubo.shading.y;
    }
    if (inSelected != 0u) outColor.rgb = mix(outColor.rgb, vec3(0.95, 0.58, 0.17), ubo.shading.z);
}