// Lamps, shadows and the light of the surroundings. Same layouts as FGpuLight and FLampView in C++.
struct Light {
    vec4 place;         // position, range
    vec4 color;         // with its power, w: 0 all directions, 1 cone, 2 rectangle
    vec4 direction;     // where it shines, cosine of the outer angle
    vec4 side;          // to the right, half width of a rectangle or tangent of the outer angle
    vec4 more;          // 1 / (cosine inside - outside), half height, first shadow view or -1, picture or -1
    vec4 extra;         // size of the source for soft shadows, contact shadows, strength in fog
};
struct LampView { mat4 matrix; vec4 rect; };    // rect: corner and size in the shadow map
const uvec3 Clusters = uvec3(16, 9, 24);
const uint ClusterStride = 64u;                 // number of lamps, then their indices

layout(set = 1, binding = 1) uniform sampler2DArrayShadow shadowMap;
layout(set = 1, binding = 2) uniform sampler2DShadow lampShadowMap;
layout(std430, set = 1, binding = 3) readonly buffer LightBuffer { Light lights[]; };
layout(std430, set = 1, binding = 4) readonly buffer ClusterBuffer { uint clusters[]; };
layout(std430, set = 1, binding = 5) readonly buffer LampViewBuffer { LampView lampViews[]; };
layout(set = 1, binding = 6) uniform sampler2D lampDepth;
layout(set = 1, binding = 7) uniform sampler2DArray sunDepth;

float noiseAt(vec2 pixel) { return fract(52.9829189 * fract(dot(pixel + ubo.history.w * 5.588238, vec2(0.06711056, 0.00583715)))); }
vec2 disk(int i, int count, float turn) {
    float r = sqrt((float(i) + 0.5) / float(count)), a = float(i) * 2.39996323 + turn * 6.2831853;
    return r * vec2(cos(a), sin(a));
}
float viewDepth(vec3 world) { return -(ubo.view * vec4(world, 1.0)).z; }

/** Part of the sun light that arrives: 0 in the shadow, 1 outside. */
float sunVisible(vec3 world, vec3 n, vec3 toSun, vec2 pixel) {
    int cascades = int(ubo.shadowInfo.x);
    if (cascades == 0) return 1.0;
    float depth = viewDepth(world);
    int cascade = 0;
    while (cascade < cascades && depth > ubo.shadowEnd[cascade]) ++cascade;
    if (cascade == cascades) return 1.0;
    mat4 m = ubo.shadowMatrix[cascade];
    // Looking up a little beside the surface keeps it from shading itself.
    float perUnit = length(vec3(m[0].x, m[1].x, m[2].x)), texel = 2.0 * ubo.shadowInfo.w / perUnit;
    float slope = clamp(1.0 - dot(n, toSun), 0.0, 1.0);
    vec3 place = (m * vec4(world + n * texel * (1.0 + ubo.shadowInfo.y) * (0.5 + 1.5 * slope), 1.0)).xyz;
    place.xy = place.xy * 0.5 + 0.5;
    float sum = 0.0, reach = ubo.shadowInfo.y * ubo.shadowInfo.w;
    if (WithSoftSun && ubo.screenEffects.w > 0.0) {
        // The distance to what covers the sun decides how wide the edge is.
        float turn = noiseAt(pixel), search = min(ubo.screenEffects.w * 4.0 * perUnit * 0.5, 0.05), covers = 0.0, count = 0.0;
        // On a slanted surface the depth changes inside of the searched circle. Only what lies above its plane covers the sun.
        vec3 side = mat3(m) * (n - toSun * dot(n, toSun)), deep = mat3(m) * toSun;
        vec2 ramp = dot(n, toSun) > 0.02 ? -deep.z * side.xy / (perUnit * perUnit) / dot(n, toSun) * 2.0 : vec2(0.0);
        for (int i = 0; i < 12; ++i) {
            vec2 o = disk(i, 12, turn) * search;
            float d = textureLod(sunDepth, vec3(place.xy + o, float(cascade)), 0.0).r;
            if (d < place.z + min(dot(o, ramp), 0.0) - 0.0005 - abs(dot(o, ramp)) * 0.1) { covers += d; count += 1.0; }
        }
        if (count < 0.5) return 1.0;
        float range = 1.0 / max(length(vec3(m[0].z, m[1].z, m[2].z)), 1e-6), gap = max(place.z - covers / count, 0.0) * range;
        reach = clamp(gap * ubo.screenEffects.w * perUnit * 0.5, ubo.shadowInfo.w, search);
        for (int i = 0; i < 20; ++i) { vec2 o = disk(i, 20, turn) * reach; sum += texture(shadowMap, vec4(place.xy + o, float(cascade), place.z + min(dot(o, ramp), 0.0) - 0.0002 - abs(dot(o, ramp)) * 0.1)); }
        sum /= 20.0;
    } else {
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) sum += texture(shadowMap, vec4(place.xy + vec2(x, y) * reach, float(cascade), place.z));
        sum /= 9.0;
    }
    float far = cascade == cascades - 1 ? smoothstep(ubo.shadowEnd[cascade] * 0.85, ubo.shadowEnd[cascade], depth) : 0.0;
    return mix(1.0, sum, ubo.shadowInfo.z * (1.0 - far));
}
int faceOf(vec3 d) {
    vec3 a = abs(d);
    return a.x >= a.y && a.x >= a.z ? (d.x > 0.0 ? 0 : 1) : a.y >= a.z ? (d.y > 0.0 ? 2 : 3) : (d.z > 0.0 ? 4 : 5);
}
/** The same for a lamp. */
float lampVisible(Light light, vec3 world, vec3 n, vec3 toLight, vec2 pixel) {
    int view = int(light.more.z);
    if (view < 0) return 1.0;
    if (light.color.w < 0.5) view += faceOf(-toLight);
    LampView v = lampViews[view];
    if (v.rect.z <= 0.0) return 1.0;
    float away = length(toLight), texels = v.rect.z / ubo.volumetric.w;
    vec4 p = v.matrix * vec4(world + n * away * (3.0 / texels) * (1.5 - max(dot(n, toLight / away), 0.0)), 1.0);
    if (p.w <= 0.0) return 1.0;
    vec3 q = p.xyz / p.w;
    vec2 uv = q.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return 1.0;
    float texel = ubo.volumetric.w, turn = noiseAt(pixel), reach = texel * 1.25;
    vec2 low = v.rect.xy + texel, high = v.rect.xy + v.rect.z - texel, at = v.rect.xy + uv * v.rect.z;
    if (light.extra.x > 0.0) {
        float search = clamp(light.extra.x / away * 0.5, 0.0, 0.08) * v.rect.z, covers = 0.0, count = 0.0;
        for (int i = 0; i < 10; ++i) {
            float d = textureLod(lampDepth, clamp(at + disk(i, 10, turn) * search, low, high), 0.0).r;
            if (d < q.z - 0.0002) { covers += d; count += 1.0; }
        }
        if (count < 0.5) return 1.0;
        // Back from the depth of a projection with the planes near and range.
        float near = max(light.place.w * 0.004, 0.02), far = light.place.w, d = covers / count;
        float cover = near * far / max(far - d * (far - near), 1e-5);
        reach = clamp(light.extra.x * max(p.w - cover, 0.0) / max(cover, 0.01) / p.w * 0.5 * v.rect.z, reach, search);
    }
    if (reach > texel * 1.3) {
        // A wide edge also looks at the surface beside this point, which must not cover it.
        float wide = reach / v.rect.z * 2.0 * p.w / length(vec3(v.matrix[0].x, v.matrix[1].x, v.matrix[2].x)), slant = 1.0 - max(dot(n, toLight / away), 0.0);
        p = v.matrix * vec4(world + n * (away * 3.0 / texels + wide * (0.4 + slant)), 1.0);
        q = p.xyz / max(p.w, 1e-4);
        at = v.rect.xy + (q.xy * 0.5 + 0.5) * v.rect.z;
    }
    float sum = 0.0;
    for (int i = 0; i < 12; ++i) sum += texture(lampShadowMap, vec3(clamp(at + disk(i, 12, turn) * reach, low, high), q.z));
    return sum / 12.0;
}
/** Light that reaches a point, before the angle of the surface. toLight receives the way to the middle of the lamp. */
vec3 lampPower(Light light, vec3 world, out vec3 toLight) {
    toLight = light.place.xyz - world;
    float d = max(length(toLight), 0.001), falloff = max(1.0 - d / max(light.place.w, 0.001), 0.0);
    vec3 power = light.color.rgb * falloff * falloff;
    if (light.color.w > 0.5 && light.color.w < 1.5) {
        float inside = clamp((dot(-toLight / d, light.direction.xyz) - light.direction.w) * light.more.x, 0.0, 1.0);
        power *= inside * inside;
    }
    return power;
}
