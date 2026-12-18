#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D uInput;

layout(push_constant) uniform Push {
    vec2 rcpFrame; // 1/width, 1/height
} pc;

// ============================================================
// FXAA 3.11 Quality preset, commonly used in real-time games.
// ============================================================
// EDGE_THRESHOLD_MIN  – ignore noise and nearly flat regions.
// EDGE_THRESHOLD      – threshold relative to the local maximum luminance.
// SUBPIX              – sub-pixel antialiasing strength (0.75 is NVIDIA's default).
// SEARCH_STEPS        – maximum search distance for edge endpoints.
// ============================================================
const float FXAA_EDGE_THRESHOLD_MIN = 0.0312; // 1/32
const float FXAA_EDGE_THRESHOLD     = 0.125;  // 1/8
const float FXAA_SUBPIX             = 0.75;
const int   FXAA_SEARCH_STEPS       = 12;

// Quality offsets (NVIDIA QUALITY preset 12)
const float QUALITY[12] = float[](
    1.0, 1.0, 1.0, 1.0, 1.0, 1.5,
    2.0, 2.0, 2.0, 2.0, 4.0, 8.0
);

float luma(vec3 c) {
    // Use the same BT.601 luminance weights as the original FXAA implementation.
    return dot(c, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec2 uv    = vUv;
    vec2 texel = pc.rcpFrame;

    // ----- Center pixel and cross-shaped neighborhood -----
    vec3  rgbM  = textureLod(uInput, uv, 0.0).rgb;
    float lumaM = luma(rgbM);

    float lumaN = luma(textureLod(uInput, uv + vec2( 0.0, -texel.y), 0.0).rgb);
    float lumaS = luma(textureLod(uInput, uv + vec2( 0.0,  texel.y), 0.0).rgb);
    float lumaW = luma(textureLod(uInput, uv + vec2(-texel.x,  0.0), 0.0).rgb);
    float lumaE = luma(textureLod(uInput, uv + vec2( texel.x,  0.0), 0.0).rgb);

    float lumaMin = min(lumaM, min(min(lumaN, lumaW), min(lumaS, lumaE)));
    float lumaMax = max(lumaM, max(max(lumaN, lumaW), max(lumaS, lumaE)));
    float range   = lumaMax - lumaMin;

    // If there is no detectable edge, keep the original pixel unchanged.
    if (range < max(FXAA_EDGE_THRESHOLD_MIN, lumaMax * FXAA_EDGE_THRESHOLD)) {
        outColor = vec4(rgbM, 1.0);
        return;
    }

    // ----- Diagonal neighbors -----
    float lumaNW = luma(textureLod(uInput, uv + vec2(-texel.x, -texel.y), 0.0).rgb);
    float lumaNE = luma(textureLod(uInput, uv + vec2( texel.x, -texel.y), 0.0).rgb);
    float lumaSW = luma(textureLod(uInput, uv + vec2(-texel.x,  texel.y), 0.0).rgb);
    float lumaSE = luma(textureLod(uInput, uv + vec2( texel.x,  texel.y), 0.0).rgb);

    // ----- Sub-pixel blend (a soft 1–2 pixel blend within the pixel) -----
    float lumaL  = (lumaN + lumaW + lumaE + lumaS) * 0.25;
    float rangeL = abs(lumaL - lumaM);
    float blendL = max(0.0, (rangeL / range) - 0.25) * (1.0 / 0.75);
    blendL = min(0.75, blendL);
    // Smoothstep-like shaping for the sub-pixel blend.
    float subpixA = clamp(abs(
        (lumaNW + lumaNE + lumaSW + lumaSE) * 0.25 - lumaL
    ) / range, 0.0, 1.0);
    float subpixB = (-2.0 * subpixA + 3.0) * subpixA * subpixA;
    float subpix  = subpixB * subpixB * FXAA_SUBPIX;

    // ----- Determine the edge direction -----
    float edgeHorz =
        abs(lumaNW + lumaNE - 2.0 * lumaN) +
        abs(lumaW  + lumaE  - 2.0 * lumaM) * 2.0 +
        abs(lumaSW + lumaSE - 2.0 * lumaS);
    float edgeVert =
        abs(lumaNW + lumaSW - 2.0 * lumaW) +
        abs(lumaN  + lumaS  - 2.0 * lumaM) * 2.0 +
        abs(lumaNE + lumaSE - 2.0 * lumaE);

    bool horzSpan = edgeHorz >= edgeVert;

    float luma1 = horzSpan ? lumaN : lumaW;
    float luma2 = horzSpan ? lumaS : lumaE;
    float grad1 = abs(luma1 - lumaM);
    float grad2 = abs(luma2 - lumaM);

    vec2 dir = horzSpan ? vec2(0.0, texel.y) : vec2(texel.x, 0.0);
    if (grad1 < grad2) {
        dir = -dir;
        luma1 = luma2;
        grad1 = grad2;
    }
    float gradThreshold = grad1 * 0.25;

    // Start halfway across the edge.
    vec2  uvEdge     = uv + dir * 0.5;
    float lumaEdge   = 0.5 * (luma1 + lumaM);
    vec2  along      = horzSpan ? vec2(texel.x, 0.0) : vec2(0.0, texel.y);

    // ----- Search for edge endpoints along the edge (1–3+ pixels) -----
    vec2  uvN = uvEdge - along;
    vec2  uvP = uvEdge + along;
    float endN = luma(textureLod(uInput, uvN, 0.0).rgb) - lumaEdge;
    float endP = luma(textureLod(uInput, uvP, 0.0).rgb) - lumaEdge;
    bool  doneN = abs(endN) >= gradThreshold;
    bool  doneP = abs(endP) >= gradThreshold;

    if (!doneN) uvN -= along;
    if (!doneP) uvP += along;

    for (int i = 1; i < FXAA_SEARCH_STEPS; ++i) {
        if (!doneN) {
            endN  = luma(textureLod(uInput, uvN, 0.0).rgb) - lumaEdge;
            doneN = abs(endN) >= gradThreshold;
        }
        if (!doneP) {
            endP  = luma(textureLod(uInput, uvP, 0.0).rgb) - lumaEdge;
            doneP = abs(endP) >= gradThreshold;
        }
        if (doneN && doneP) break;
        if (!doneN) uvN -= along * QUALITY[i];
        if (!doneP) uvP += along * QUALITY[i];
    }

    float distN = horzSpan ? (uv.x - uvN.x) : (uv.y - uvN.y);
    float distP = horzSpan ? (uvP.x - uv.x) : (uvP.y - uv.y);
    bool  spanN = distN < distP;
    float dist  = spanN ? distN : distP;
    float span  = distN + distP;

    // Do not apply a directional offset when the selected span is on the wrong side.
    bool goodSpan = ((spanN ? endN : endP) < 0.0) != (lumaM < lumaEdge);

    float pixelOffset = (span > 1e-5) ? (0.5 - dist / span) : 0.0;
    if (!goodSpan) pixelOffset = 0.0;

    // Combine edge and sub-pixel offsets; the result is typically 0.5–1.5 pixels across.
    float offset = max(pixelOffset, subpix);
    offset = clamp(offset, 0.0, 0.5); // max ~0.5 px w poprzek → bilinear da 1–2 px blendu

    vec2  uvOut  = uv + dir * offset;
    vec3  result = textureLod(uInput, uvOut, 0.0).rgb;

    outColor = vec4(result, 1.0);
}