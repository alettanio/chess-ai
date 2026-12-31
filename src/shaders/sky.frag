#version 460
#include "scene.glsl"
layout(location = 0) in vec3 inDirection;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 d = normalize(inDirection), color = skyColor(d);
    if (sunShines() && ubo.skyHorizon.w > 0.0) {
        float c = dot(d, normalize(ubo.sunDirection.xyz)), edge = cos(radians(ubo.skyHorizon.w));
        vec3 sun = ubo.sunColor.rgb * ubo.sunDirection.w;
        color += sun * (smoothstep(edge, mix(edge, 1.0, 0.2), c) * 4.0 + pow(max(c, 0.0), 200.0) * 0.35) * step(-0.05, d.y);
    }
    // Fog without a height covers the horizon, so it has to cover the sky there as well.
    if (ubo.fogColor.w > 0.0) color = mix(color, ubo.fogShape.z > 0.5 ? ubo.skyHorizon.rgb : ubo.fogColor.rgb, exp(-max(d.y, 0.0) * 12.0) * (1.0 - exp(-ubo.fogColor.w * 60.0)));
    outColor = vec4(display(color), 1.0);
}
