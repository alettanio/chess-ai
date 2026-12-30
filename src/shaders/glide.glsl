// The vertex buffer again, five values per vertex, see Vertex in Objects.hpp.
layout(std430, set = 2, binding = 0) readonly buffer VertexBuffer { uint vertexData[]; };

// Smooth levels of detail: move the vertex towards its place in the next level. compute.comp writes the first instance:
// 0, or the way in the low 15 bits and the distance to the vertex with that place above them.
void moveToNextLevel(inout vec3 position, inout vec3 normal, inout vec2 uv) {
    uint morph = uint(gl_InstanceIndex);
    if (morph == 0u) return;
    uint at = (uint(gl_VertexIndex) + (morph >> 15)) * 5u;
    float way = float(morph & 32767u) / 32767.0;
    uint n = vertexData[at + 3u];
    position = mix(position, uintBitsToFloat(uvec3(vertexData[at], vertexData[at + 1u], vertexData[at + 2u])), way);
    normal = mix(normal, vec3(n & 1023u, n >> 10 & 1023u, n >> 20 & 1023u) / 1023.0, way);
    uv = mix(uv, unpackHalf2x16(vertexData[at + 4u]), way);
}
