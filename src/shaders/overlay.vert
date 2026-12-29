#version 450
// One instance is a dot, a line or a triangle. Six vertices without a vertex buffer cover it.
layout(location = 0) in vec3 inA;
layout(location = 1) in vec4 inColorA;
layout(location = 2) in vec3 inB;
layout(location = 3) in vec4 inColorB;
layout(location = 4) in vec3 inC;
layout(location = 5) in float inSize;

layout(location = 0) out vec4 outColor;
layout(location = 1) noperspective out vec2 outPlace;   // pixels from the center of a dot or line
layout(location = 2) flat out vec2 outShape;            // radius, 0 triangle 1 line 2 dot

layout(push_constant) uniform Overlay {
    mat4 matrix;
    vec2 screen;
    float strength;
} view;

const vec2 corners[6] = vec2[](vec2(0,-1), vec2(1,-1), vec2(1,1), vec2(0,-1), vec2(1,1), vec2(0,1));

void main() {
    outPlace = vec2(0);
    if (inSize <= 0.0) {
        vec3 p = gl_VertexIndex == 0 ? inA : gl_VertexIndex == 1 ? inB : inC;
        gl_Position = view.matrix * vec4(p, 1.0);
        outColor = inColorA;
        outShape = vec2(0);
        outColor.a *= view.strength;
        return;
    }
    vec4 a = view.matrix * vec4(inA, 1.0), b = view.matrix * vec4(inB, 1.0);
    vec2 corner = corners[gl_VertexIndex];
    float radius = inSize * 0.5 + 1.0;
    outShape = vec2(inSize * 0.5, inA == inB ? 2.0 : 1.0);
    if (outShape.y > 1.5) {
        vec2 place = vec2(corner.x * 2.0 - 1.0, corner.y) * radius;
        gl_Position = a.w > 0.0 ? a : vec4(2, 2, 2, 1);
        gl_Position.xy += place / view.screen * 2.0 * gl_Position.w;
        outPlace = place;
        outColor = inColorA;
    } else {
        // Points behind the camera cannot be projected, so the line ends just in front of it.
        const float limit = 0.001;
        vec4 colorA = inColorA, colorB = inColorB;
        if (a.w < limit && b.w < limit) { gl_Position = vec4(2, 2, 2, 1); outColor = vec4(0); return; }
        if (a.w < limit) { float t = (limit - a.w) / (b.w - a.w); a = mix(a, b, t); colorA = mix(colorA, colorB, t); }
        if (b.w < limit) { float t = (limit - b.w) / (a.w - b.w); b = mix(b, a, t); colorB = mix(colorB, colorA, t); }
        vec2 along = (b.xy / b.w - a.xy / a.w) * view.screen;
        along = length(along) > 0.0001 ? normalize(along) : vec2(1, 0);
        gl_Position = corner.x < 0.5 ? a : b;
        gl_Position.xy += vec2(-along.y, along.x) * corner.y * radius / view.screen * 2.0 * gl_Position.w;
        outPlace = vec2(0, corner.y * radius);
        outColor = corner.x < 0.5 ? colorA : colorB;
    }
    outColor.a *= view.strength;
}
