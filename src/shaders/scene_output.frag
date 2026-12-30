#version 450
// Shows the picture of the scene in its area of the window: other size, FXAA for remaining edges and sharpening.
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D scene;

layout(push_constant) uniform Output {
    vec4 area;      // corner in the window and 1 / size
    vec2 used;      // used part of the image
    vec2 texel;
    float smoothing;    // 0 off, 1 only edges, 2 also single pixels
    float sharpen;
} pc;

vec3 load(vec2 uv) { return textureLod(scene, clamp(uv, pc.texel * 0.5, pc.used - pc.texel * 0.5), 0.0).rgb; }
// The image is linear. The eye notices steps in dark colors as well, so brightness is compared like it is displayed.
float luma(vec3 c) { return sqrt(dot(c, vec3(0.299, 0.587, 0.114))); }
float lumaAt(vec2 uv) { return luma(load(uv)); }

// Distances of the search along an edge, in pixels.
const int Steps = 12;
const float Distance[Steps] = float[](1.0, 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0);

/** FXAA 3.11: finds both ends of a step in an edge and moves the lookup towards the other side of it. */
vec3 smoothEdges(vec2 uv, vec3 middle) {
    vec2 t = pc.texel;
    float m = luma(middle);
    float up = lumaAt(uv + vec2(0, -t.y)), down = lumaAt(uv + vec2(0, t.y)), left = lumaAt(uv + vec2(-t.x, 0)), right = lumaAt(uv + vec2(t.x, 0));
    float high = max(m, max(max(up, down), max(left, right))), low = min(m, min(min(up, down), min(left, right)));
    float range = high - low;
    if (range < max(0.03, high * 0.1)) return middle;
    float upLeft = lumaAt(uv - t), downRight = lumaAt(uv + t), upRight = lumaAt(uv + vec2(t.x, -t.y)), downLeft = lumaAt(uv + vec2(-t.x, t.y));

    float acrossRows = abs(upLeft + downLeft - 2.0 * left) + 2.0 * abs(up + down - 2.0 * m) + abs(upRight + downRight - 2.0 * right);
    float acrossColumns = abs(upLeft + upRight - 2.0 * up) + 2.0 * abs(left + right - 2.0 * m) + abs(downLeft + downRight - 2.0 * down);
    bool horizontal = acrossRows >= acrossColumns;

    // The side with the larger change belongs to the other surface.
    float before = horizontal ? up : left, after = horizontal ? down : right;
    float changeBefore = abs(before - m), changeAfter = abs(after - m);
    float side = changeBefore >= changeAfter ? -1.0 : 1.0;
    float edge = 0.5 * (m + (side < 0.0 ? before : after)), limit = 0.25 * max(changeBefore, changeAfter);
    vec2 across = horizontal ? vec2(0, t.y) : vec2(t.x, 0), along = horizontal ? vec2(t.x, 0) : vec2(0, t.y);

    vec2 border = uv + across * side * 0.5;
    float reachA = 0.0, reachB = 0.0, endA = 0.0, endB = 0.0;
    bool doneA = false, doneB = false;
    for (int i = 0; i < Steps && !(doneA && doneB); ++i) {
        if (!doneA) { reachA += Distance[i]; endA = lumaAt(border - along * reachA) - edge; doneA = abs(endA) >= limit; }
        if (!doneB) { reachB += Distance[i]; endB = lumaAt(border + along * reachB) - edge; doneB = abs(endB) >= limit; }
    }
    bool nearA = reachA < reachB;
    // Only the pixels between the end of the step and its middle are blended.
    bool crosses = ((nearA ? endA : endB) < 0.0) != (m < edge);
    float offset = crosses ? 0.5 - min(reachA, reachB) / (reachA + reachB) : 0.0;

    if (pc.smoothing > 1.5) {
        float average = (2.0 * (up + down + left + right) + upLeft + upRight + downLeft + downRight) / 12.0;
        float single = smoothstep(0.0, 1.0, clamp(abs(average - m) / range, 0.0, 1.0));
        offset = max(offset, single * single * 0.75);
    }
    return load(uv + across * side * offset);
}

void main() {
    vec2 uv = (gl_FragCoord.xy - pc.area.xy) * pc.area.zw * pc.used;
    vec3 color = load(uv);
    if (pc.smoothing > 0.5) color = smoothEdges(uv, color);
    if (pc.sharpen > 0.0) {
        vec3 a = load(uv + vec2(0, -pc.texel.y)), b = load(uv + vec2(0, pc.texel.y)), c = load(uv + vec2(-pc.texel.x, 0)), d = load(uv + vec2(pc.texel.x, 0));
        // The neighbours limit the result, so no bright or dark lines appear beside edges.
        color = clamp(color + (color * 4.0 - a - b - c - d) * pc.sharpen * 0.25, min(color, min(min(a, b), min(c, d))), max(color, max(max(a, b), max(c, d))));
    }
    outColor = vec4(color, 1.0);
}
