#version 460
#extension GL_EXT_nonuniform_qualifier : require
#include "scene.glsl"

layout(location = 0) in vec2 inTexCoord;
layout(location = 1) in vec3 inNormal;
layout(location = 2) flat in uint inTextureId;
layout(location = 3) flat in uint inNoLighting;
layout(location = 4) flat in uint inSelected;
layout(location = 5) in vec3 inWorldPosition;
layout(location = 6) flat in uint inObject;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 2) uniform sampler2D globalTextures[];
layout(set = 1, binding = 1) uniform sampler2DArrayShadow shadowMap;

/** Part of the sun light that arrives: 0 in the shadow, 1 outside. */
float sunVisible(vec3 n, vec3 toSun) {
    int cascades = int(ubo.shadowInfo.x);
    if (cascades == 0) return 1.0;
    float depth = -(ubo.view * vec4(inWorldPosition, 1.0)).z;
    int cascade = 0;
    while (cascade < cascades && depth > ubo.shadowEnd[cascade]) ++cascade;
    if (cascade == cascades) return 1.0;
    mat4 m = ubo.shadowMatrix[cascade];
    // Looking up a little beside the surface keeps it from shading itself.
    float texel = 2.0 * ubo.shadowInfo.w / length(vec3(m[0].x, m[1].x, m[2].x));
    float slope = clamp(1.0 - dot(n, toSun), 0.0, 1.0);
    vec3 place = (m * vec4(inWorldPosition + n * texel * (1.0 + ubo.shadowInfo.y) * (0.5 + 1.5 * slope), 1.0)).xyz;
    place.xy = place.xy * 0.5 + 0.5;
    float sum = 0.0, reach = ubo.shadowInfo.y * ubo.shadowInfo.w;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) sum += texture(shadowMap, vec4(place.xy + vec2(x, y) * reach, float(cascade), place.z));
    float far = cascade == cascades - 1 ? smoothstep(ubo.shadowEnd[cascade] * 0.85, ubo.shadowEnd[cascade], depth) : 0.0;
    return mix(1.0, sum / 9.0, ubo.shadowInfo.z * (1.0 - far));
}
/** Highlight of one light (GGX), already multiplied by the angle to the light. */
vec3 highlight(vec3 n, vec3 v, vec3 l, vec3 f0, float roughness) {
    vec3 h = normalize(v + l);
    float nl = max(dot(n, l), 0.0), nv = max(dot(n, v), 0.001), nh = max(dot(n, h), 0.0), a = roughness * roughness, a2 = a * a;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float spread = a2 / max(3.14159265 * d * d, 1e-7), visible = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-5);
    return (f0 + (1.0 - f0) * pow(1.0 - max(dot(v, h), 0.0), 5.0)) * spread * visible * nl;
}

void main() {
    if (inNoLighting == 2u) {
        outColor = inSelected != 0u ? vec4(1.0,0.36,0.04,1.0) : vec4(1.0,0.83,0.28,1.0);
        return;
    }
    ObjectMaterial material = materials[inObject];
    // Gray when no texture is assigned.
    vec4 base = inTextureId == 0xFFFFu ? vec4(0.5, 0.5, 0.5, 1.0) : texture(globalTextures[nonuniformEXT(inTextureId)], inTexCoord);
    base *= material.color;
    outColor = base;

    if (ubo.sceneInfo.w == 2 && inNoLighting == 0u) {
        outColor.rgb = normalize(inNormal) * 0.5 + 0.5;
    } else if (ubo.sceneInfo.w == 0 && inNoLighting == 0u) {
        vec3 n = normalize(inNormal);
        vec3 v = ubo.eye.w > 0.5 ? normalize(ubo.eye.xyz - inWorldPosition) : normalize(vec3(ubo.view[0].z, ubo.view[1].z, ubo.view[2].z));
        // The normal turns quickly on small round shapes. Rougher highlights do not flicker there.
        vec3 turn = fwidth(n);
        float roughness = clamp(sqrt(material.roughness * material.roughness + min(dot(turn, turn) * 0.25, 0.18)), 0.045, 1.0);
        bool shiny = material.roughness < 0.995 || material.metallic > 0.0, sky = ubo.skyTop.w > 0.5;
        vec3 f0 = mix(vec3(0.04), base.rgb, material.metallic), shine = vec3(0.0);

        vec3 ambient = vec3(ubo.shading.x);
        if (sky) {
            // Light from above has the color of the sky, light from below the color of the ground.
            vec3 around = mix(ubo.skyGround.rgb, ubo.skyTop.rgb + ubo.skyHorizon.rgb, n.y * 0.5 + 0.5);
            ambient *= mix(vec3(1.0), around / max(dot(around, vec3(0.333)), 0.01), 0.6);
        }
        vec3 light = ambient;
        if (sunShines()) {
            vec3 l = normalize(ubo.sunDirection.xyz), sun = ubo.sunColor.rgb * ubo.sunDirection.w;
            float angle = max(dot(n, l), 0.0);
            float visible = angle > 0.0 && (material.flags & 2u) == 0u ? sunVisible(n, l) : 1.0;
            light = max(sun * angle * visible, ambient);
            if (shiny) shine += highlight(n, v, l, f0, roughness) * sun * visible;
        }
        for (int i = 0; i < ubo.sceneInfo.x; ++i) {
            vec3 delta = ubo.lightPositionRange[i].xyz - inWorldPosition;
            float d = max(length(delta), 0.001), falloff = max(1.0 - d / max(ubo.lightPositionRange[i].w, 0.001), 0.0);
            vec3 power = ubo.lightColorPower[i].rgb * ubo.lightColorPower[i].w * falloff * falloff;
            light += power * max(dot(n, delta / d), 0.0);
            if (shiny && falloff > 0.0) shine += highlight(n, v, delta / d, f0, roughness) * power;
        }
        if (shiny) {
            // The surroundings are the sky, or an even light without one.
            float rim = pow(1.0 - max(dot(n, v), 0.0), 5.0) * (1.0 - roughness);
            vec3 mirror = sky ? mix(skyColor(reflect(-v, n)), ambient, roughness * roughness) : ambient * (1.0 + 2.0 * (1.0 - roughness) * smoothstep(-0.2, 0.8, reflect(-v, n).y));
            shine += mirror * (f0 + (1.0 - f0) * rim) * (1.0 - 0.6 * roughness);
        }
        vec3 color = base.rgb * (light * (1.0 - material.metallic) + material.emission) + shine;
        if (ubo.fogColor.w > 0.0) {
            vec3 way = inWorldPosition - ubo.eye.xyz;
            float distance = ubo.eye.w > 0.5 ? length(way) : 0.0, amount = ubo.fogColor.w * distance;
            // Average density between the camera and the surface for fog that thins out with the height.
            if (ubo.fogShape.y > 0.0) {
                float a = max(ubo.eye.y - ubo.fogShape.x, 0.0) * ubo.fogShape.y, b = max(inWorldPosition.y - ubo.fogShape.x, 0.0) * ubo.fogShape.y;
                amount *= abs(b - a) < 0.001 ? exp(-a) : (exp(-a) - exp(-b)) / (b - a);
            }
            color = mix(ubo.fogShape.z > 0.5 ? ubo.skyHorizon.rgb : ubo.fogColor.rgb, color, exp(-amount));
        }
        outColor.rgb = display(color);
    }
    if (inSelected != 0u) outColor.rgb = mix(outColor.rgb, vec3(0.95, 0.58, 0.17), ubo.shading.z);
}
