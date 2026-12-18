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

struct ObjectData {
    vec3 position;
    int  rotation;
    float scale;
    uint texturePair;
    float radius;
    uint padding;
};

layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
} ubo;

layout(std430, set = 0, binding = 1) readonly buffer ObjectBuffer {
    ObjectData objects[];
};

mat2 rotZ(float a) {
    float c = cos(a);
    float s = sin(a);
    return mat2(c, -s,
                s,  c);
}

void main() {
    ObjectData obj = objects[gl_DrawID];

    uint textureId = obj.texturePair & 0xFFFFu;

    vec3 local = inLocalPosition * obj.scale;

    float angle = radians(float(obj.rotation));
    local.xy = rotZ(angle) * local.xy;

    vec3 worldPos = obj.position + local;

    gl_Position = ubo.proj * ubo.view * vec4(worldPos, 1.0);

    outNoLighting = (inPackedNormal.w < 0.5) ? 1u : 0u;
    outNormal = inPackedNormal.xyz;
    outTextureId = textureId;
    outTexCoord = inUV; // Forward the vertex texture coordinates.
}