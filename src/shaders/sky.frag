#version 460
#extension GL_EXT_nonuniform_qualifier : require
#include "scene.glsl"
#include "lighting.glsl"
#include "surroundings.glsl"
layout(set = 0, binding = 2) uniform sampler2D globalTextures[];
layout(location = 0) in vec3 inDirection;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 d = normalize(inDirection), color = skyColor(d);
    // A picture of the surroundings replaces the painted sky.
    int picture = int(ubo.skyGround.w) - 1;
    if (picture >= 0) {
        float turn = ubo.fogShape.w;
        color = textureLod(globalTextures[nonuniformEXT(picture)], vec2(fract(atan(d.z, d.x) * 0.15915494 + 0.5 + turn), acos(clamp(d.y, -1.0, 1.0)) * 0.31830989), 0.0).rgb * max(ubo.skyLight.x, 0.0);
    } else if (sunShines() && ubo.skyHorizon.w > 0.0) {
        float c = dot(d, normalize(ubo.sunDirection.xyz)), edge = cos(radians(ubo.skyHorizon.w));
        vec3 sun = ubo.sunColor.rgb * ubo.sunDirection.w;
        color += sun * (smoothstep(edge, mix(edge, 1.0, 0.2), c) * 4.0 + pow(max(c, 0.0), 200.0) * 0.35) * step(-0.05, d.y);
    }
    // Fog without a height covers the horizon, so it has to cover the sky there as well.
    if (ubo.fogColor.w > 0.0 && ubo.volumetric.x < 0.5) color = mix(color, ubo.fogShape.z > 0.5 ? ubo.skyHorizon.rgb : ubo.fogColor.rgb, exp(-max(d.y, 0.0) * 12.0) * (1.0 - exp(-ubo.fogColor.w * 60.0)));
    if (ubo.volumetric.x > 0.5) color = throughFog(color, gl_FragCoord.xy * ubo.screen.zw, ubo.volumetric.y);
    outColor = vec4(store(display(color)), 1.0);
}
