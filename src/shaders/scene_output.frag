#version 450
// Shows the picture of the scene in its area of the window: glow, lens, brightness and colors, then other size, FXAA and sharpening.
#include "tonemap.glsl"
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D scene;

layout(set = 0, binding = 1) uniform sampler2D glow;
layout(std430, set = 0, binding = 2) readonly buffer Exposure { float exposure, measured; } eye;
layout(set = 0, binding = 3) uniform Look {
    vec4 lift, gamma, gain;     // w: saturation, contrast, light from the measured brightness (1) or fixed (0)
    vec4 lens;                  // glow, ghosts of the lens, colored edges, dark corners
    vec4 film;                  // grain, number of the frame, factor of the brightness, curve of toneMap
    vec4 balance;               // factors for a warmer or colder picture, w: 1 when the colors are changed at all
    vec4 glowPlace;             // used part of the glow, width / height of the picture, 1 for edge aware scaling
} look;

layout(push_constant) uniform Output {
    vec4 area;      // corner in the window and 1 / size
    vec2 used;      // used part of the image
    vec2 texel;
    float smoothing;    // 0 off, 1 only edges, 2 also single pixels
    float sharpen;
} pc;

float brightnessOfEye = 1.0;
vec3 load(vec2 uv) { return toneMap(restore(textureLod(scene, clamp(uv, pc.texel * 0.5, pc.used - pc.texel * 0.5), 0.0).rgb) * brightnessOfEye, int(look.film.w)); }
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

/** Enlarges the picture along its edges instead of across them. After the first part of AMD FidelityFX FSR 1.0 (MIT license). */
vec3 enlarge(vec2 uv) {
    vec2 p = uv / pc.texel - 0.5, base = floor(p), f = p - base;
    vec3 c[12];
    float l[12];
    const ivec2 at[12] = ivec2[](ivec2(0,-1), ivec2(1,-1), ivec2(-1,0), ivec2(0,0), ivec2(1,0), ivec2(2,0), ivec2(-1,1), ivec2(0,1), ivec2(1,1), ivec2(2,1), ivec2(0,2), ivec2(1,2));
    for (int i = 0; i < 12; ++i) { c[i] = sqrt(load((base + vec2(at[i]) + 0.5) * pc.texel)); l[i] = c[i].g + 0.5 * (c[i].r + c[i].b); }
    // Direction and strength of the edge at the four pixels around, by their distance.
    vec2 way = vec2(0.0);
    float straight = 0.0;
    const ivec4 around[4] = ivec4[](ivec4(0, 2, 4, 7), ivec4(1, 3, 5, 8), ivec4(3, 6, 8, 10), ivec4(4, 7, 9, 11));   // up, left, right, down
    const int own[4] = int[](3, 4, 7, 8);
    for (int i = 0; i < 4; ++i) {
        float w = (i % 2 == 0 ? 1.0 - f.x : f.x) * (i < 2 ? 1.0 - f.y : f.y), m = l[own[i]], up = l[around[i].x], left = l[around[i].y], right = l[around[i].z], down = l[around[i].w];
        vec2 d = vec2(right - left, down - up);
        way += d * w;
        vec2 most = vec2(max(abs(right - m), abs(m - left)), max(abs(down - m), abs(m - up))), part = clamp(abs(d) / max(most, 1e-5), 0.0, 1.0);
        straight += dot(part * part, vec2(0.5)) * w;
    }
    float size = dot(way, way);
    way = size < 1.0 / 32768.0 ? vec2(1.0, 0.0) : way * inversesqrt(size);
    straight = straight * straight;
    float stretch = 1.0 / max(abs(way.x), abs(way.y));
    vec2 scale = vec2(1.0 + (stretch - 1.0) * straight, 1.0 - 0.5 * straight);
    float lobe = 0.5 - 0.29 * straight, cut = 1.0 / lobe;
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int i = 0; i < 12; ++i) {
        vec2 o = vec2(at[i]) - f, v = vec2(dot(o, way), dot(o, vec2(-way.y, way.x))) * scale;
        float d = min(dot(v, v), cut), a = 0.4 * d - 1.0, b = lobe * d - 1.0;
        a *= a; b *= b;
        a = 1.5625 * a - 0.5625;
        float w = a * b;
        sum += c[i] * w;
        total += w;
    }
    vec3 low = min(min(c[3], c[4]), min(c[7], c[8])), high = max(max(c[3], c[4]), max(c[7], c[8]));
    vec3 result = clamp(sum / total, low, high);
    return result * result;
}
vec3 glowAt(vec2 uv) { return textureLod(glow, clamp(uv, vec2(0.002), vec2(0.998)) * look.glowPlace.xy, 0.0).rgb; }
/** Mirrored pictures of bright places between the glasses of a lens. */
vec3 ghosts(vec2 uv) {
    vec2 turned = 1.0 - uv, way = (vec2(0.5) - turned) * 0.38;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 5; ++i) {
        vec2 p = fract(turned + way * float(i));
        float w = pow(max(1.0 - length(vec2(0.5) - p) / 0.707, 0.0), 6.0);
        vec2 shift = normalize(way + 1e-5) * 0.006;
        sum += vec3(glowAt(p - shift).r, glowAt(p).g, glowAt(p + shift).b) * w;
    }
    vec2 ring = turned + normalize(vec2(0.5) - turned + 1e-5) * 0.42;
    float w = pow(max(1.0 - abs(length(vec2(0.5) - ring)) / 0.707, 0.0), 5.0);
    return (sum + glowAt(ring) * w) * 0.35;
}
void main() {
    vec2 place = (gl_FragCoord.xy - pc.area.xy) * pc.area.zw, uv = place * pc.used;
    brightnessOfEye = look.film.z * (look.gain.w > 0.5 ? eye.exposure : 1.0);
    vec3 color = load(uv);
    if (pc.smoothing > 0.5) color = smoothEdges(uv, color);
    else if (look.glowPlace.w > 0.5) color = enlarge(uv);
    if (look.lens.z > 0.0) {
        vec2 shift = (place - 0.5) * dot(place - 0.5, place - 0.5) * look.lens.z * 0.06;
        color.r = load((place - shift) * pc.used).r;
        color.b = load((place + shift) * pc.used).b;
    }
    if (pc.sharpen > 0.0) {
        vec3 a = load(uv + vec2(0, -pc.texel.y)), b = load(uv + vec2(0, pc.texel.y)), c = load(uv + vec2(-pc.texel.x, 0)), d = load(uv + vec2(pc.texel.x, 0));
        // The neighbours limit the result, so no bright or dark lines appear beside edges.
        color = clamp(color + (color * 4.0 - a - b - c - d) * pc.sharpen * 0.25, min(color, min(min(a, b), min(c, d))), max(color, max(max(a, b), max(c, d))));
    }
    if (look.lens.x > 0.0 || look.lens.y > 0.0) {
        vec3 light = vec3(0.0);
        if (look.lens.x > 0.0) light += glowAt(place) * look.lens.x;
        if (look.lens.y > 0.0) light += ghosts(place) * look.lens.y;
        // Glow is added to the light. The curve is flatter where the picture is bright already.
        light = toneMap(light * brightnessOfEye, int(look.film.w));
        color = color + light * (1.0 - color);
    }
    if (look.balance.w > 0.5) {
        color *= look.balance.rgb;
        color = pow(max(look.gain.rgb * (color + look.lift.rgb * (1.0 - color)), 0.0), 1.0 / max(look.gamma.rgb, 0.01));
        color = mix(vec3(brightness(color)), color, look.lift.w);
        // Around middle gray as it is displayed.
        color = pow(max(color, 0.0) / 0.18, vec3(look.gamma.w)) * 0.18;
    }
    if (look.lens.w > 0.0) {
        vec2 d = (place - 0.5) * vec2(mix(1.0, look.glowPlace.z, 0.5), 1.0);
        color *= mix(1.0, smoothstep(0.85, 0.25, length(d)), look.lens.w);
    }
    if (look.film.x > 0.0) {
        float noise = fract(sin(dot(gl_FragCoord.xy + fract(look.film.y * 0.618) * 100.0, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
        color += color * noise * look.film.x * 0.6 * (1.0 - color * 0.5) + noise * look.film.x * 0.01;
    }
    outColor = vec4(color, 1.0);
}
