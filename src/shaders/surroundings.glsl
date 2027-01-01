// Light from everywhere: the sky, probes and what is visible on the screen.
layout(set = 1, binding = 8) uniform samplerCubeArray surroundings;
layout(std430, set = 1, binding = 9) readonly buffer Irradiance { vec4 harmonics[]; };     // nine per cube
layout(set = 1, binding = 10) uniform sampler2D lastColor;      // half size, with smaller levels
layout(set = 1, binding = 11) uniform sampler2D lastDepth;      // distance along the view
layout(set = 1, binding = 12) uniform sampler2D lastOcclusion;
layout(set = 1, binding = 13) uniform sampler3D fogVolume;

vec3 irradiance(int cube, vec3 n) {
    int i = cube * 9;
    return max(harmonics[i].rgb * 0.282095 + 0.488603 * (harmonics[i + 1].rgb * n.y + harmonics[i + 2].rgb * n.z + harmonics[i + 3].rgb * n.x)
        + 1.092548 * (harmonics[i + 4].rgb * n.x * n.y + harmonics[i + 5].rgb * n.y * n.z + harmonics[i + 7].rgb * n.x * n.z)
        + harmonics[i + 6].rgb * 0.315392 * (3.0 * n.z * n.z - 1.0) + harmonics[i + 8].rgb * 0.546274 * (n.x * n.x - n.y * n.y), vec3(0.0));
}
/** Diffuse and mirrored light. Probes that contain the place replace the sky. */
void surroundingLight(vec3 world, vec3 n, vec3 r, float roughness, out vec3 diffuse, out vec3 mirror) {
    float level = roughness * ubo.skyLight.y;
    diffuse = irradiance(0, n) * ubo.skyLight.x;
    mirror = textureLod(surroundings, vec4(r, 0.0), level).rgb * ubo.skyLight.x;
    for (int i = 0; i < int(ubo.skyLight.z); ++i) {
        vec3 local = world - ubo.probePlace[i].xyz, halfSize = ubo.probeSize[i].xyz, inside = halfSize - abs(local);
        float weight = clamp(min(inside.x, min(inside.y, inside.z)) / max(ubo.probePlace[i].w, 0.001), 0.0, 1.0);
        if (weight <= 0.0) continue;
        // The mirrored picture belongs to the walls of the box and not to something far away.
        vec3 wall = (sign(r) * halfSize - local) / max(abs(r), 1e-5) * sign(r);
        vec3 way = local + r * min(wall.x, min(wall.y, wall.z));
        int cube = int(ubo.probeSize[i].w);
        diffuse = mix(diffuse, irradiance(cube, n), weight);
        mirror = mix(mirror, textureLod(surroundings, vec4(way, float(cube)), level).rgb, weight);
    }
}
/** Where a point was in the last picture. z is its distance. */
vec3 lastPlace(vec3 world) {
    vec4 p = ubo.previousCamera * vec4(world, 1.0);
    float w = ubo.eye.w > 0.5 ? p.w : 1.0;
    return vec3((p.xy / w * 0.5 + 0.5) * ubo.history.xy, ubo.eye.w > 0.5 ? p.w : viewDepth(world));
}
bool outside(vec2 uv) { return any(lessThan(uv, vec2(0.001))) || any(greaterThan(uv, ubo.history.xy - 0.001)); }
float screenOcclusion(vec3 world, float depth) {
    if (!WithScreen || ubo.screenEffects.x <= 0.0 || ubo.history.z < 0.5) return 1.0;
    vec3 p = lastPlace(world);
    if (outside(p.xy) || abs(textureLod(lastDepth, p.xy, 0.0).r - p.z) > 0.05 * p.z + 0.02) return 1.0;
    return pow(textureLod(lastOcclusion, p.xy, 0.0).r, ubo.screenEffects.x);
}
/** 0 when something close to the surface covers the light, up to a small distance. */
float contactVisible(vec3 world, vec3 toLight, float depth, vec2 pixel) {
    float reach = ubo.screenEffects.z;
    if (!WithScreen || reach <= 0.0 || ubo.history.z < 0.5) return 1.0;
    const int Steps = 12;
    float offset = noiseAt(pixel), visible = 1.0;
    for (int i = 0; i < Steps; ++i) {
        float t = (float(i) + offset + 0.3) / float(Steps);
        vec3 p = lastPlace(world + toLight * reach * t);
        if (outside(p.xy)) break;
        float gap = p.z - textureLod(lastDepth, p.xy, 0.0).r;
        if (gap > 0.004 + 0.002 * p.z && gap < reach * 0.6) { visible = smoothstep(0.6, 1.0, t); break; }
    }
    return visible;
}
/** Color of the mirrored picture and how sure it is. */
vec4 screenReflection(vec3 world, vec3 n, vec3 r, float roughness, vec2 pixel) {
    if (!WithScreen || ubo.screenEffects.y <= 0.0 || ubo.history.z < 0.5 || roughness > 0.6 || ubo.eye.w < 0.5) return vec4(0.0);
    const int Steps = 28;
    float start = distance(world, ubo.eye.xyz), size = start * 0.04 + 0.02, travelled = size * noiseAt(pixel), before = 0.0;
    vec3 hit = vec3(-1.0);
    for (int i = 0; i < Steps; ++i) {
        travelled += size;
        size *= 1.13;
        vec3 p = lastPlace(world + n * 0.01 * start + r * travelled);
        if (p.z < 0.05 || outside(p.xy)) return vec4(0.0);
        float gap = p.z - textureLod(lastDepth, p.xy, 0.0).r;
        if (gap > 0.0) {
            if (gap > size * 2.0 + 0.1) { before = travelled; continue; }
            float low = before, high = travelled;
            for (int k = 0; k < 5; ++k) {
                float middle = (low + high) * 0.5;
                hit = lastPlace(world + n * 0.01 * start + r * middle);
                if (hit.z > textureLod(lastDepth, hit.xy, 0.0).r) high = middle; else low = middle;
            }
            break;
        }
        before = travelled;
    }
    if (hit.x < 0.0) return vec4(0.0);
    vec2 edge = min(hit.xy, ubo.history.xy - hit.xy) / ubo.history.xy;
    float sure = smoothstep(0.0, 0.1, min(edge.x, edge.y)) * (1.0 - smoothstep(0.35, 0.6, roughness)) * smoothstep(-0.3, 0.1, 1.0 - max(dot(r, normalize(ubo.eye.xyz - world)), 0.0));
    return vec4(textureLod(lastColor, hit.xy, roughness * 6.0).rgb, sure);
}
/** Fog between the camera and a point that was calculated in the volume. */
vec3 throughFog(vec3 color, vec2 uv, float depth) {
    float slice = sqrt(clamp(depth / ubo.volumetric.y, 0.0, 1.0));
    vec4 fog = textureLod(fogVolume, vec3(uv, slice), 0.0);
    return color * fog.a + fog.rgb;
}
