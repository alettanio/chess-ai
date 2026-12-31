#version 460
#include "scene.glsl"
layout(location = 0) out vec3 outDirection;

void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0;
    // The farthest depth, so only pixels without objects are filled.
    gl_Position = vec4(p, 1.0, 1.0);
    mat4 back = inverse(ubo.proj);
    vec4 a = back * vec4(p, 0.0, 1.0), b = back * vec4(p, 1.0, 1.0);
    outDirection = transpose(mat3(ubo.view)) * (b.xyz / b.w - a.xyz / a.w);
}
