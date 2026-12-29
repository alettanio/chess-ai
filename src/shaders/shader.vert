#version 460
#extension GL_ARB_shader_draw_parameters : enable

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

struct ObjectData {
    vec3 position; float radius;
    vec3 rotation; uint texturePair;
    vec3 scale; uint selected;
};

layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    vec4 lightPositionRange[8];
    vec4 lightColorPower[8];
    ivec4 sceneInfo;
} ubo;

layout(std430, set = 0, binding = 1) readonly buffer ObjectBuffer {
    ObjectData objects[];
};

mat3 rotationMatrix(vec3 deg) {
    vec3 a = radians(deg), c = cos(a), s = sin(a);
    mat3 rx = mat3(1,0,0, 0,c.x,s.x, 0,-s.x,c.x);
    mat3 ry = mat3(c.y,0,-s.y, 0,1,0, s.y,0,c.y);
    mat3 rz = mat3(c.z,s.z,0, -s.z,c.z,0, 0,0,1);
    return rz * ry * rx;
}
void main() {
    ObjectData obj = objects[gl_DrawID];
    mat3 rotation = rotationMatrix(obj.rotation);
    bool icon = inPackedNormal.w > 0.2 && inPackedNormal.w < 0.45;
    if (icon) rotation = transpose(mat3(ubo.view));
    vec3 worldPos = obj.position + rotation * (inLocalPosition * obj.scale);
    gl_Position = ubo.proj * ubo.view * vec4(worldPos, 1.0);
    outWorldPosition = worldPos;
    if (gl_DrawID == ubo.sceneInfo.y || gl_DrawID == ubo.sceneInfo.z - 1 || (icon && ubo.sceneInfo.y >= 0)) gl_Position = vec4(2,2,2,1);
    outNoLighting = icon ? 2u : (inPackedNormal.w < 0.5) ? 1u : 0u;
    outNormal = rotation * ((inPackedNormal.xyz * 2.0 - 1.0) / max(obj.scale, vec3(0.001)));
    outTextureId = obj.texturePair & 0xFFFFu;
    outTexCoord = inUV;
    outSelected = obj.selected;
}