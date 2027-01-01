#version 460
#extension GL_EXT_nonuniform_qualifier : require
#include "scene.glsl"
#include "lighting.glsl"
#include "surroundings.glsl"

layout(location = 0) in vec2 inTexCoord;
layout(location = 1) in vec3 inNormal;
layout(location = 2) flat in uint inTextureId;
layout(location = 3) flat in uint inNoLighting;
layout(location = 4) flat in uint inSelected;
layout(location = 5) in vec3 inWorldPosition;
layout(location = 6) flat in uint inObject;
layout(location = 8) flat in vec3 inOrigin;
layout(location = 9) flat in uint inLevel;
layout(location = 0) out vec4 outColor;
#ifdef VELOCITY
layout(location = 7) in vec4 inBefore;
layout(location = 1) out vec2 outVelocity;
#endif

layout(set = 0, binding = 2) uniform sampler2D globalTextures[];

#include "graph.glsl"
// MATERIAL GRAPHS
#ifndef GRAPHS
void runGraph(uint id, uint p, GraphInput i, inout GraphOutput o) {}
#endif

/** Everything about the surface that the lamps need. */
struct Surface { vec3 n, v, base, f0; float roughness, metallic, coat, coatRoughness; vec3 smoothNormal; };

vec2 waysX, waysY;      // change of the texture coordinates per pixel, before parallax moves them
uint mapOf(ObjectMaterial m, uint map) { return !WithMaps ? 0xFFFFu : m.maps[map >> 1] >> ((map & 1u) * 16u) & 0xFFFFu; }
bool has(uint map) { return map != 0xFFFFu; }
vec4 look(uint map, vec2 uv) { return textureGrad(globalTextures[nonuniformEXT(map & 0x3FFFu)], uv, waysX, waysY); }
float value(uint map, vec2 uv) { return look(map, uv)[map >> 14]; }

/** Directions of the texture on the surface, from the change of place and coordinates between pixels. */
mat3 textureAxes(vec3 n, vec3 p) {
    vec3 px = dFdx(p), py = dFdy(p), across = cross(py, n), along = cross(n, px);
    vec3 t = across * waysX.x + along * waysY.x, b = across * waysX.y + along * waysY.y;
    float scale = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-20));
    return mat3(t * scale, -b * scale, n);
}
/** Follow the view into the depth of the surface. */
vec2 parallax(uint map, vec2 uv, vec3 view, float height, float fade) {
    int steps = int(mix(28.0, 8.0, abs(view.z)));
    vec2 way = vec2(view.x, -view.y) / max(abs(view.z), 0.15) * height * fade;
    float layer = 0.0, size = 1.0 / float(steps), depth = 1.0 - value(map, uv), before = depth;
    for (int i = 0; i < steps && layer < depth; ++i) {
        uv -= way * size;
        layer += size;
        before = depth;
        depth = 1.0 - value(map, uv);
    }
    float after = layer - depth, ahead = before - layer + size;
    return uv + way * size * clamp(after / max(after + ahead, 1e-4), 0.0, 1.0);
}
/** Highlight of one light (GGX), already multiplied by the angle to the light. */
vec3 highlight(vec3 n, vec3 v, vec3 l, vec3 f0, float roughness) {
    vec3 h = normalize(v + l);
    float nl = max(dot(n, l), 0.0), nv = max(dot(n, v), 0.001), nh = max(dot(n, h), 0.0), a = roughness * roughness, a2 = a * a;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float spread = a2 / max(3.14159265 * d * d, 1e-7), visible = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-5);
    return (f0 + (1.0 - f0) * pow(1.0 - max(dot(v, h), 0.0), 5.0)) * spread * visible * nl;
}
vec3 shine(Surface s, vec3 l) {
    vec3 result = highlight(s.n, s.v, l, s.f0, s.roughness);
    if (s.coat <= 0.0) return result;
    float covered = s.coat * (0.04 + 0.96 * pow(1.0 - max(dot(s.v, normalize(s.v + l)), 0.0), 5.0));
    return result * (1.0 - covered) + highlight(s.smoothNormal, s.v, l, vec3(0.04), s.coatRoughness) * s.coat;
}
/** Part of the surroundings that is mirrored at this angle (fit of Karis). */
vec3 mirrored(vec3 f0, float roughness, float nv) {
    vec4 r = roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a + r.zw;
    return f0 * ab.x + ab.y;
}
/** A shining rectangle: exact for the diffuse part, the point nearest to the mirrored ray for the highlight. */
void rectangle(Light light, Surface s, vec3 world, bool shiny, float visible, inout vec3 diffuse, inout vec3 gloss) {
    vec3 middle = light.place.xyz - world, right = light.side.xyz, up = cross(right, light.direction.xyz);
    if (dot(middle, light.direction.xyz) >= 0.0) return;
    vec3 x = right * light.side.w, y = up * light.more.y, corner[4] = vec3[](normalize(middle - x - y), normalize(middle + x - y), normalize(middle + x + y), normalize(middle - x + y));
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        vec3 a = corner[i], b = corner[(i + 1) & 3];
        float c = clamp(dot(a, b), -0.9999, 0.9999);
        sum += cross(a, b) * (acos(c) * inversesqrt(max(1.0 - c * c, 1e-7)));
    }
    sum *= 0.15915494;
    if (dot(sum, middle) < 0.0) sum = -sum;
    float amount = length(sum), form = max((amount * amount + dot(sum, s.n)) / (amount + 1.0), 0.0);
    float falloff = max(1.0 - length(middle) / light.place.w, 0.0);
    vec3 power = light.color.rgb * 4.0 * min(falloff * 2.0, 1.0) * visible;
    diffuse += power * form;
    if (!shiny) return;
    vec3 r = reflect(-s.v, s.n);
    float toPlane = dot(middle, light.direction.xyz) / min(dot(r, light.direction.xyz), -1e-4);
    vec3 hit = r * max(toPlane, 0.0) - middle;
    if (toPlane <= 0.0) hit = r * length(middle) - middle;
    vec3 nearest = middle + right * clamp(dot(hit, right), -light.side.w, light.side.w) + up * clamp(dot(hit, up), -light.more.y, light.more.y);
    float a = s.roughness * s.roughness, wider = clamp(a + (light.side.w + light.more.y) * 0.25 / max(length(nearest), 0.01), 0.0, 1.0);
    gloss += shine(s, normalize(nearest)) * power * (a / wider) * (a / wider) * clamp(form * 8.0, 0.0, 1.0);
}
vec3 cookie(Light light, vec3 toLight) {
    if (light.more.w < 0.0 || light.color.w > 1.5) return vec3(1.0);
    vec3 d = -normalize(toLight);
    vec2 uv;
    if (light.color.w > 0.5) uv = vec2(dot(d, light.side.xyz), -dot(d, cross(light.side.xyz, light.direction.xyz))) / max(dot(d, light.direction.xyz), 0.001) / light.side.w * 0.5 + 0.5;
    else uv = vec2(atan(d.z, d.x) * 0.15915494 + 0.5, acos(clamp(d.y, -1.0, 1.0)) * 0.31830989);
    return textureLod(globalTextures[nonuniformEXT(uint(light.more.w))], uv, 0.0).rgb;
}

/** From blue over green and yellow to red, then white. */
vec3 heat(float x) {
    x = clamp(x, 0.0, 1.0) * 5.0;
    const vec3 steps[6] = vec3[](vec3(0.02, 0.05, 0.35), vec3(0.0, 0.45, 0.75), vec3(0.05, 0.6, 0.1), vec3(0.95, 0.75, 0.05), vec3(0.85, 0.08, 0.03), vec3(1.0));
    int i = min(int(x), 4);
    return mix(steps[i], steps[i + 1], x - float(i));
}
/** Pictures for looking at the parts of a scene, see EViewMode in Engine/Renderer/ViewModes.hpp. */
vec4 inspect(int mode, ObjectMaterial material, vec4 base, vec2 uv, vec3 n, vec3 v, float depth, bool graphed) {
    if (mode == 2) return vec4(n * 0.5 + 0.5, base.a);
    if (mode == 3) return vec4(inSelected != 0u ? vec3(1.0, 0.45, 0.06) : vec3(0.62, 0.74, 0.85), 1.0);
    if (mode == 4) return vec4(vec3(1.0 / (1.0 + depth * 0.12)), 1.0);
    if (mode == 5) {
        // Red to the right and green downwards, with squares of a tenth.
        vec2 place = fract(uv), cell = floor(uv * 10.0);
        return vec4(vec3(place, 0.15) * (mod(cell.x + cell.y, 2.0) < 0.5 ? 1.0 : 0.6), 1.0);
    }
    if (mode == 6) {
        const vec3 levels[8] = vec3[](vec3(0.85), vec3(0.15, 0.75, 0.2), vec3(0.1, 0.45, 0.95), vec3(0.95, 0.8, 0.1), vec3(0.95, 0.4, 0.05), vec3(0.85, 0.08, 0.1), vec3(0.6, 0.1, 0.8), vec3(0.25, 0.1, 0.3));
        return vec4(levels[min(inLevel, 7u)] * (0.35 + 0.65 * abs(dot(n, v))), 1.0);
    }
    if (mode == 9) return vec4(mix(vec3(0.3, 0.55, 0.8), vec3(1.0), pow(1.0 - abs(dot(n, v)), 2.0)), 0.12 + 0.3 * pow(1.0 - abs(dot(n, v)), 2.0));
    // How many lamps reach the pixel, or an estimate of the work for it: maps, nodes, lamps and their shadows.
    uint first = 0u, count = WithLamps ? uint(ubo.clusterInfo.w) : 0u, reaching = 0u, shadowed = 0u;
    bool sorted = WithLamps && ubo.clusterInfo.z > 0.5;
    if (sorted) {
        uint slice = uint(clamp(log(depth / ubo.clusterInfo.x) / log(ubo.clusterInfo.y / ubo.clusterInfo.x), 0.0, 0.9999) * float(Clusters.z));
        uvec2 cell = min(uvec2(gl_FragCoord.xy * ubo.screen.zw * vec2(Clusters.xy)), Clusters.xy - 1u);
        first = ((slice * Clusters.y + cell.y) * Clusters.x + cell.x) * ClusterStride;
        count = clusters[first];
    }
    for (uint i = 0u; WithLamps && i < count; ++i) {
        Light lamp = lights[sorted ? clusters[first + 1u + i] : i];
        vec3 way, power = lampPower(lamp, inWorldPosition, way);
        if (max(power.r, max(power.g, power.b)) <= 0.0) continue;
        ++reaching;
        if (lamp.extra.y > 0.5) ++shadowed;
    }
    if (mode == 7) return vec4(reaching == 0u ? vec3(0.03) : heat(float(reaching) / 10.0), 1.0);
    float work = 6.0 + (inTextureId != 0xFFFFu ? 1.0 : 0.0) + float(count) * 0.5 + float(reaching) * 2.0 + float(shadowed) * 4.0 + (graphed ? 12.0 : 0.0);
    for (uint map = 0u; WithMaps && map < 8u; ++map) if (has(mapOf(material, map))) work += map == HeightMap && material.height > 0.0 ? 14.0 : 2.0;
    if (material.clearCoat > 0.0) work += 4.0;
    return vec4(heat(work / 64.0), 1.0);
}

void main() {
#ifdef VELOCITY
    vec4 now = ubo.camera * vec4(inWorldPosition, 1.0);
    outVelocity = (now.xy / now.w - inBefore.xy / inBefore.w) * 0.5;
#endif
    if (inNoLighting == 2u) {
        outColor = inSelected != 0u ? vec4(1.0,0.36,0.04,1.0) : vec4(1.0,0.83,0.28,1.0);
        return;
    }
    ObjectMaterial material = materials[inObject];
    vec2 uv = inTexCoord;
    waysX = dFdx(uv);
    waysY = dFdy(uv);
    vec3 n = normalize(inNormal);
    vec3 v = ubo.eye.w > 0.5 ? normalize(ubo.eye.xyz - inWorldPosition) : normalize(vec3(ubo.view[0].z, ubo.view[1].z, ubo.view[2].z));
    // The normal turns quickly on small round shapes. Rougher highlights do not flicker there.
    vec3 turn = fwidth(n);
#ifdef SPECIAL
    if (!gl_FrontFacing && (material.flags & TwoSided) != 0u) n = -n;
    else if (!gl_FrontFacing) discard;
#endif
    float depth = viewDepth(inWorldPosition);
    uint normalMap = mapOf(material, NormalMap), heightMap = mapOf(material, HeightMap);
    mat3 axes = mat3(1.0);
    if (has(normalMap) || has(heightMap)) axes = textureAxes(n, inWorldPosition);
    if (has(heightMap) && material.height > 0.0) uv = parallax(heightMap, uv, normalize(transpose(axes) * v), material.height, clamp(2.0 - depth / 15.0, 0.0, 1.0));
    // Gray when no texture is assigned.
    vec4 base = inTextureId == 0xFFFFu ? vec4(0.5, 0.5, 0.5, 1.0) : textureGrad(globalTextures[nonuniformEXT(inTextureId)], uv, waysX, waysY);
    base *= material.color;
    uint opacityMap = mapOf(material, OpacityMap);
    if (has(opacityMap)) base.a *= value(opacityMap, uv);
    // A graph replaces the values of the material. Nodes see the direction of the surface without its bumps.
    GraphOutput graph;
    bool graphed = WithGraphs && material.graph != 0u && inNoLighting == 0u;
    if (graphed) {
        graph = GraphOutput(base.rgb, 0.0, 0.5, 0.6, vec3(0.0), 1.0, vec3(0.0, 0.0, 1.0), 1.0, 0.0, 0.1);
        runGraph(material.graph, material.parameters, GraphInput(uv, inWorldPosition, inOrigin, n, v), graph);
        base = vec4(clamp(graph.base, 0.0, 1.0), clamp(graph.opacity, 0.0, 1.0));
    }
#ifdef SPECIAL
    if ((material.flags & Masked) != 0u) { if (base.a < material.alphaCut) discard; base.a = 1.0; }
#endif
    vec3 smoothNormal = n;
    if (has(normalMap)) {
        vec3 t;
        t.xy = (look(normalMap, uv).xy * 2.0 - 1.0) * vec2(1.0, (material.flags & FlipGreen) != 0u ? -1.0 : 1.0);
        t.z = sqrt(max(1.0 - dot(t.xy, t.xy), 0.0));
        t.xy *= material.normalStrength;
        n = normalize(axes * t);
    }
    if (graphed && dot(graph.normal.xy, graph.normal.xy) > 1e-8) {
        if (!has(normalMap) && !has(heightMap)) axes = textureAxes(smoothNormal, inWorldPosition);
        n = normalize(axes * graph.normal);
    }
    outColor = base;

    if (ubo.sceneInfo.w >= 2 && (inNoLighting == 0u || ubo.sceneInfo.w == 3)) {
        outColor = inspect(ubo.sceneInfo.w, material, base, uv, n, v, depth, graphed);
        if (ubo.sceneInfo.w == 3) return;
    } else if (ubo.sceneInfo.w == 0 && inNoLighting == 0u) {
        Surface s;
        float rough = material.roughness, metallic = material.metallic, occlusion = 1.0;
        uint map = mapOf(material, RoughnessMap);
        if (has(map)) rough *= value(map, uv);
        map = mapOf(material, MetallicMap);
        if (has(map)) metallic *= value(map, uv);
        map = mapOf(material, OcclusionMap);
        if (has(map)) occlusion = mix(1.0, value(map, uv), material.occlusionStrength);
        float specular = material.specular, coat = WithMaps ? material.clearCoat : 0.0, coatRough = material.coatRoughness;
        if (graphed) { rough = clamp(graph.roughness, 0.0, 1.0); metallic = clamp(graph.metallic, 0.0, 1.0); occlusion = clamp(graph.occlusion, 0.0, 1.0); specular = clamp(graph.specular, 0.0, 1.0); coat = clamp(graph.coat, 0.0, 1.0); coatRough = clamp(graph.coatRoughness, 0.0, 1.0); }
        s.n = n; s.v = v; s.base = base.rgb; s.metallic = metallic; s.smoothNormal = smoothNormal;
        float flicker = min(dot(turn, turn) * 0.25, 0.18);
        s.roughness = clamp(sqrt(rough * rough + flicker), 0.045, 1.0);
        s.coat = coat;
        s.coatRoughness = clamp(sqrt(coatRough * coatRough + flicker), 0.045, 1.0);
        s.f0 = mix(vec3(0.08 * specular), base.rgb, metallic);
        bool shiny = rough < 0.995 || metallic > 0.0 || s.coat > 0.0, sky = ubo.skyTop.w > 0.5, surrounded = WithSurroundings && ubo.skyLight.w > 0.5;
        occlusion = min(occlusion, screenOcclusion(inWorldPosition, depth));
        vec3 gloss = vec3(0.0), ambient = vec3(ubo.shading.x), r = reflect(-v, n), mirror = vec3(0.0);
        if (surrounded) surroundingLight(inWorldPosition, n, r, s.roughness, ambient, mirror);
        else if (sky) {
            // Light from above has the color of the sky, light from below the color of the ground.
            vec3 around = mix(ubo.skyGround.rgb, ubo.skyTop.rgb + ubo.skyHorizon.rgb, n.y * 0.5 + 0.5);
            ambient *= mix(vec3(1.0), around / max(dot(around, vec3(0.333)), 0.01), 0.6);
        }
        ambient *= occlusion;
        vec3 light = ambient;
        bool receives = (material.flags & ReceivesNoShadow) == 0u;
        if (sunShines()) {
            vec3 l = normalize(ubo.sunDirection.xyz), sun = ubo.sunColor.rgb * ubo.sunDirection.w;
            float angle = max(dot(n, l), 0.0);
            float visible = angle > 0.0 && receives ? sunVisible(inWorldPosition, smoothNormal, l, gl_FragCoord.xy) : 1.0;
            if (angle > 0.0 && visible > 0.0 && receives) visible *= contactVisible(inWorldPosition, l, depth, gl_FragCoord.xy);
            light = surrounded ? ambient + sun * angle * visible : max(sun * angle * visible, ambient);
            if (shiny) gloss += shine(s, l) * sun * visible;
        }
        // With many lamps only those of the box around this pixel are visited.
        uint first = 0u, count = WithLamps ? uint(ubo.clusterInfo.w) : 0u;
        bool sorted = WithLamps && ubo.clusterInfo.z > 0.5;
        if (sorted) {
            uint slice = uint(clamp(log(depth / ubo.clusterInfo.x) / log(ubo.clusterInfo.y / ubo.clusterInfo.x), 0.0, 0.9999) * float(Clusters.z));
            uvec2 cell = min(uvec2(gl_FragCoord.xy * ubo.screen.zw * vec2(Clusters.xy)), Clusters.xy - 1u);
            first = ((slice * Clusters.y + cell.y) * Clusters.x + cell.x) * ClusterStride;
            count = clusters[first];
        }
        for (uint i = 0u; WithLamps && i < count; ++i) {
            Light lamp = lights[sorted ? clusters[first + 1u + i] : i];
            vec3 way, power = lampPower(lamp, inWorldPosition, way);
            if (max(power.r, max(power.g, power.b)) <= 0.0) continue;
            vec3 l = normalize(way);
            float angle = max(dot(n, l), 0.0);
            if (angle <= 0.0 && lamp.color.w < 1.5) continue;
            float visible = receives ? lampVisible(lamp, inWorldPosition, smoothNormal, way, gl_FragCoord.xy) : 1.0;
            if (visible > 0.0 && lamp.extra.y > 0.5 && receives) visible *= contactVisible(inWorldPosition, l, depth, gl_FragCoord.xy);
            if (visible <= 0.0) continue;
            if (lamp.color.w > 1.5) { rectangle(lamp, s, inWorldPosition, shiny, visible, light, gloss); continue; }
            power *= visible * cookie(lamp, way);
            light += power * angle;
            if (shiny) gloss += shine(s, l) * power;
        }
        if (shiny) {
            float nv = max(dot(n, v), 0.0);
            if (surrounded) {
                vec4 seen = screenReflection(inWorldPosition, smoothNormal, r, s.roughness, gl_FragCoord.xy);
                float open = clamp(pow(nv + occlusion, exp2(-16.0 * s.roughness - 1.0)) - 1.0 + occlusion, 0.0, 1.0);
                mirror = mix(mirror * open, seen.rgb, seen.a * ubo.screenEffects.y);
                gloss += mirror * mirrored(s.f0, s.roughness, nv);
                if (s.coat > 0.0) {
                    vec3 other, clear;
                    surroundingLight(inWorldPosition, smoothNormal, reflect(-v, smoothNormal), s.coatRoughness, other, clear);
                    vec3 coat = mirrored(vec3(0.04), s.coatRoughness, max(dot(smoothNormal, v), 0.0)) * s.coat;
                    gloss = gloss * (1.0 - coat) + clear * coat;
                }
            } else {
                // The surroundings are the sky, or an even light without one.
                float rim = pow(1.0 - nv, 5.0) * (1.0 - s.roughness);
                vec3 reflected = sky ? mix(skyColor(r), ambient, s.roughness * s.roughness) : ambient * (1.0 + 2.0 * (1.0 - s.roughness) * smoothstep(-0.2, 0.8, r.y));
                vec4 seen = screenReflection(inWorldPosition, smoothNormal, r, s.roughness, gl_FragCoord.xy);
                reflected = mix(reflected * occlusion, seen.rgb, seen.a * ubo.screenEffects.y);
                gloss += reflected * (s.f0 + (1.0 - s.f0) * rim) * (1.0 - 0.6 * s.roughness);
                if (s.coat > 0.0) {
                    float edge = 0.04 + 0.96 * pow(1.0 - max(dot(smoothNormal, v), 0.0), 5.0);
                    gloss += (sky ? skyColor(reflect(-v, smoothNormal)) : ambient * 2.0) * edge * s.coat;
                }
            }
        }
        vec3 glow = material.glow * material.emission;
        map = mapOf(material, GlowMap);
        vec3 shown = has(map) ? look(map, uv).rgb : base.rgb;
        vec3 color = base.rgb * light * (1.0 - metallic) + (graphed ? max(graph.glow, 0.0) : shown * glow) + gloss;
        if (WithFogVolume && ubo.volumetric.x > 0.5) color = throughFog(color, gl_FragCoord.xy * ubo.screen.zw, depth);
        else if (ubo.fogColor.w > 0.0) {
            vec3 way = inWorldPosition - ubo.eye.xyz;
            float distance = ubo.eye.w > 0.5 ? length(way) : 0.0, amount = ubo.fogColor.w * distance;
            // Average density between the camera and the surface for fog that thins out with the height.
            if (ubo.fogShape.y > 0.0) {
                float a = max(ubo.eye.y - ubo.fogShape.x, 0.0) * ubo.fogShape.y, b = max(inWorldPosition.y - ubo.fogShape.x, 0.0) * ubo.fogShape.y;
                amount *= abs(b - a) < 0.001 ? exp(-a) : (exp(-a) - exp(-b)) / (b - a);
            }
            color = mix(ubo.fogShape.z > 0.5 ? ubo.skyHorizon.rgb : ubo.fogColor.rgb, color, exp(-amount));
        }
        outColor.rgb = store(display(color));
    }
    if (inSelected != 0u) outColor.rgb = mix(outColor.rgb, vec3(0.95, 0.58, 0.17), ubo.shading.z);
}
