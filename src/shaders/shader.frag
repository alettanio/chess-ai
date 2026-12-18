#version 460
#extension GL_EXT_nonuniform_qualifier : require

layout(location = 0) in vec2 inTexCoord;
layout(location = 1) in vec3 inNormal;
layout(location = 2) flat in uint inTextureId;
layout(location = 3) flat in uint inNoLighting;

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 2) uniform sampler2D globalTextures[];

void main() {
    // Read the texture ID provided by the vertex shader from the object SSBO.
    uint texIndex = inTextureId;

    if (texIndex == 0xFFFFFFFFu) {
        outColor = vec4(0.5, 0.5, 0.5, 1.0); // Use gray when no texture is assigned.
    } else {
        outColor = texture(globalTextures[nonuniformEXT(texIndex)], inTexCoord);
    }

    if (inNoLighting == 0u) {
        float simpleLight = max(dot(normalize(inNormal), normalize(vec3(0.5, 1.0, 0.3))), 0.2);
        outColor.rgb *= simpleLight;
    }
}