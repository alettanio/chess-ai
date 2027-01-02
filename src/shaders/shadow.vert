#version 460
#include "scene.glsl"
#include "object.glsl"
#include "glide.glsl"
#include "instance.glsl"
struct LampView { mat4 matrix; vec4 rect; };
layout(std430, set = 1, binding = 5) readonly buffer LampViewBuffer { LampView lampViews[]; };
layout(location = 0) in vec3 inLocalPosition;
layout(location = 1) in vec4 inPackedNormal;
#ifdef SPECIAL
layout(location = 2) in vec2 inUV;
#endif
layout(push_constant) uniform Cascade { uint cascade; } pc;     // from 4 on: a view of a lamp
#ifdef SPECIAL
layout(location = 0) out vec2 outTexCoord;
layout(location = 1) flat out uint outObject;
layout(location = 2) flat out uint outTexture;
#endif

void main() {
    ObjectData obj = objects[gl_DrawID];
    // Icons and frames of cameras and lamps are not part of the scene.
    if (inPackedNormal.w < 0.5 || (materials[gl_DrawID].flags & 1u) != 0u) { gl_Position = vec4(2, 2, 2, 1); return; }
    vec3 place = inLocalPosition, normal = vec3(0);
#ifdef SPECIAL
    vec2 uv = inUV;
#else
    vec2 uv = vec2(0);
#endif
    vec3 world;
    if ((materials[gl_DrawID].flags & Instanced) != 0u) { vec3 origin; placeInstance(place, normal, obj.position, origin); world = obj.position + place; }
    else { moveToNextLevel(place, normal, uv); world = obj.position + rotationMatrix(obj.rotation) * (place * obj.scale); }
    gl_Position = (pc.cascade < 4u ? ubo.shadowMatrix[pc.cascade] : lampViews[pc.cascade - 4u].matrix) * vec4(world, 1.0);
#ifdef SPECIAL
    outTexCoord = uv * materials[gl_DrawID].tiling + materials[gl_DrawID].offset;
    outObject = gl_DrawID;
    outTexture = obj.texturePair & 0xFFFFu;
#endif
}
