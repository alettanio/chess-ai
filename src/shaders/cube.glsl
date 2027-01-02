/** Direction through a texel of a cube face, in the order of Vulkan. */
vec3 cubeDirection(uint face, vec2 uv) {
    vec2 p = uv * 2.0 - 1.0;
    return normalize(face == 0u ? vec3(1, -p.y, -p.x) : face == 1u ? vec3(-1, -p.y, p.x) : face == 2u ? vec3(p.x, 1, p.y) : face == 3u ? vec3(p.x, -1, -p.y) : face == 4u ? vec3(p.x, -p.y, 1) : vec3(-p.x, -p.y, -1));
}
