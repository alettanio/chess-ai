#version 460
#include "scene.glsl"
#include "object.glsl"
#include "glide.glsl"
layout(location = 0) in vec3 inLocalPosition;
layout(location = 1) in vec4 inPackedNormal;
layout(push_constant) uniform Cascade { uint cascade; } pc;

void main() {
    ObjectData obj = objects[gl_DrawID];
    // Icons and frames of cameras and lamps are not part of the scene.
    if (inPackedNormal.w < 0.5 || (materials[gl_DrawID].flags & 1u) != 0u) { gl_Position = vec4(2, 2, 2, 1); return; }
    vec3 place = inLocalPosition, normal = vec3(0);
    vec2 uv = vec2(0);
    moveToNextLevel(place, normal, uv);
    vec3 world = obj.position + rotationMatrix(obj.rotation) * (place * obj.scale);
    gl_Position = ubo.shadowMatrix[pc.cascade] * vec4(world, 1.0);
}
