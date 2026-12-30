#version 460
#extension GL_ARB_shader_draw_parameters : enable
#include "scene.glsl"
#include "object.glsl"
#include "glide.glsl"

// Vertex inputs; location 2 contains the texture coordinates.
layout(location = 0) in vec3 inLocalPosition;
layout(location = 1) in vec4 inPackedNormal;
layout(location = 2) in vec2 inUV;

// Values passed to the fragment shader.
layout(location = 0) out vec2 outTexCoord;
layout(location = 1) out vec3 outNormal;
layout(location = 2) flat out uint outTextureId;
layout(location = 3) flat out uint outNoLighting;
layout(location = 4) flat out uint outSelected;

layout(location = 5) out vec3 outWorldPosition;
layout(location = 6) flat out uint outObject;

// The depth prepass and the scene must calculate equal positions.
invariant gl_Position;

layout(push_constant) uniform First { uint first; } pc;    // object of the first command

void main() {
    uint id = gl_DrawID + pc.first;
    ObjectData obj = objects[id];
    vec3 localPosition = inLocalPosition, packedNormal = inPackedNormal.xyz;
    vec2 uv = inUV;
    moveToNextLevel(localPosition, packedNormal, uv);
    mat3 rotation = rotationMatrix(obj.rotation);
    bool icon = inPackedNormal.w > 0.2 && inPackedNormal.w < 0.45;
    if (icon) rotation = transpose(mat3(ubo.view));
    vec3 worldPos = obj.position + rotation * (localPosition * obj.scale);
    gl_Position = ubo.proj * ubo.view * vec4(worldPos, 1.0);
    outWorldPosition = worldPos;
    if (int(id) == ubo.sceneInfo.y || int(id) == ubo.sceneInfo.z - 1 || (icon && ubo.sceneInfo.y >= 0)) gl_Position = vec4(2,2,2,1);
    outNoLighting = icon ? 2u : (inPackedNormal.w < 0.5) ? 1u : 0u;
    outNormal = rotation * ((packedNormal * 2.0 - 1.0) / max(obj.scale, vec3(0.001)));
    outTextureId = obj.texturePair & 0xFFFFu;
    outTexCoord = uv * materials[id].tiling + materials[id].offset;
    outObject = id;
    outSelected = obj.selected;
}