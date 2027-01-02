// Everything that materials made of nodes can use. FMaterialLibrary puts their functions behind this file.
layout(std430, set = 1, binding = 15) readonly buffer GraphValues { vec4 graphValues[]; };     // parameters of all materials
struct GraphInput { vec2 uv; vec3 world, object, normal, view; };
struct GraphOutput { vec3 base; float metallic, specular, roughness; vec3 glow; float opacity; vec3 normal; float occlusion, coat, coatRoughness; };

vec4 graphTexture(uint place, vec2 uv) {
    uint id = uint(graphValues[place].x);
    return id >= 0x3FFFu ? vec4(0.5, 0.5, 0.5, 1.0) : textureGrad(globalTextures[nonuniformEXT(id)], uv, dFdx(uv), dFdy(uv));
}
vec3 graphNormal(vec4 texel, float strength, float green) {
    vec2 t = (texel.xy * 2.0 - 1.0) * vec2(1.0, green);
    return vec3(t * strength, sqrt(max(1.0 - dot(t, t), 0.0)));
}
vec3 graphNormalize(vec3 v) { float l = dot(v, v); return l > 1e-12 ? v * inversesqrt(l) : vec3(0.0, 0.0, 1.0); }
float graphDivide(float a, float b) { return a / (abs(b) < 1e-6 ? (b < 0.0 ? -1e-6 : 1e-6) : b); }
vec2 graphDivide(vec2 a, vec2 b) { return vec2(graphDivide(a.x, b.x), graphDivide(a.y, b.y)); }
vec3 graphDivide(vec3 a, vec3 b) { return vec3(graphDivide(a.xy, b.xy), graphDivide(a.z, b.z)); }
vec4 graphDivide(vec4 a, vec4 b) { return vec4(graphDivide(a.xy, b.xy), graphDivide(a.zw, b.zw)); }
float graphHash(ivec3 p) {
    uvec3 q = uvec3(p) * uvec3(1597334673u, 3812015801u, 2798796415u);
    uint h = (q.x ^ q.y ^ q.z) * 1597334673u;
    return float(h ^ h >> 16) * (1.0 / 4294967295.0);
}
float graphNoise(vec3 p, int octaves) {
    float sum = 0.0, size = 0.5, total = 0.0;
    for (int o = 0; o < octaves; ++o) {
        ivec3 c = ivec3(floor(p));
        vec3 f = fract(p), u = f * f * (3.0 - 2.0 * f);
        float a = mix(mix(graphHash(c), graphHash(c + ivec3(1,0,0)), u.x), mix(graphHash(c + ivec3(0,1,0)), graphHash(c + ivec3(1,1,0)), u.x), u.y);
        float b = mix(mix(graphHash(c + ivec3(0,0,1)), graphHash(c + ivec3(1,0,1)), u.x), mix(graphHash(c + ivec3(0,1,1)), graphHash(c + ivec3(1,1,1)), u.x), u.y);
        sum += mix(a, b, u.z) * size;
        total += size;
        size *= 0.5;
        p = p * 2.03 + 17.3;
    }
    return sum / total;
}
float graphChecker(vec2 uv) { vec2 c = floor(uv); return mod(c.x + c.y, 2.0); }
