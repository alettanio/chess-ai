// Copies of a mesh. They lie in the vertex buffer behind all meshes, see FInstance in Objects.hpp. compute.comp writes the number
// of the first record into the first instance of the command, so gl_InstanceIndex is the record.
const uint Instanced = 64u;
vec3 turnBy(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
/** Place of a vertex relative to the object. origin gets the foot of the copy in the world. */
void placeInstance(inout vec3 position, inout vec3 normal, vec3 object, out vec3 origin) {
    uint at = uint(gl_InstanceIndex) * 10u;
    vec3 foot = uintBitsToFloat(uvec3(vertexData[at], vertexData[at + 1u], vertexData[at + 2u]));
    float scale = uintBitsToFloat(vertexData[at + 3u]), farthest = uintBitsToFloat(vertexData[at + 6u]), wind = uintBitsToFloat(vertexData[at + 7u]), random = uintBitsToFloat(vertexData[at + 8u]);
    vec4 q = vec4(unpackSnorm2x16(vertexData[at + 4u]), unpackSnorm2x16(vertexData[at + 5u]));
    origin = object + foot;
    // The last fifth of the distance makes them smaller, so they do not appear at once.
    if (farthest > 0.0) scale *= clamp((farthest - distance(ubo.eye.xyz, origin)) / (farthest * 0.2), 0.0, 1.0);
    float above = max(position.y, 0.0) * scale;
    position = turnBy(q, position * scale);
    normal = turnBy(q, normal);
    if (wind > 0.0) {
        float t = ubo.clock.x, place = dot(origin.xz, vec2(0.13, 0.21));
        float gust = 0.6 + 0.4 * sin(t * 0.7 + place * 0.35);
        vec2 sway = vec2(sin(t * 1.9 + place + random * 6.28), cos(t * 1.3 + place * 0.8 + random * 3.1)) * 0.35 + vec2(0.55, 0.25) * gust;
        sway += 0.12 * vec2(sin(t * 6.1 + random * 40.0 + position.x * 3.0), cos(t * 5.3 + random * 30.0 + position.z * 3.0));
        float bend = wind * above * above / (1.0 + above);
        position.xz += sway * bend;
        position.y -= dot(sway, sway) * bend * bend * 0.35 / max(above, 0.2);
    }
    position += foot;
}
