#version 450
#extension GL_EXT_nonuniform_qualifier : require

layout(location = 0) in vec2 fragUV;
layout(location = 1) in vec4 fragColor;

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 2) uniform sampler2D textures[];

layout(push_constant) uniform HudPush {
    vec2 size;
    uint fontTexId; uint iconTexId;
} pc;

void main() {
    // Solidne prostokaty UI maja UV = (0, 0); glify fontu maja wspolrzedne w atlasie > 0.
    if (fragUV.x < -2.5) {
        uint textureIndex = uint(round(fragColor.r));
        outColor = texture(textures[nonuniformEXT(textureIndex)],vec2(-fragUV.x-3.0,fragUV.y));
        outColor.a *= fragColor.a;
    } else if (fragUV.x < -0.5 && pc.iconTexId != 0xFFFFFFFFu) {
        // Icon atlas: white pictures take the color of the widget. Its colors are stored as sRGB.
        vec4 icon = texture(textures[nonuniformEXT(pc.iconTexId)], vec2(-fragUV.x-1.0,fragUV.y));
        outColor = fragColor * vec4(pow(icon.rgb, vec3(2.2)), icon.a);
    } else if (fragUV.x == 0.0 && fragUV.y == 0.0) {
        outColor = fragColor;
    } else if (pc.fontTexId != 0xFFFFFFFFu) {
        float coverage = texture(textures[nonuniformEXT(pc.fontTexId)], fragUV).r;
        // Delikatna kompensacja gamma dla wyraźnych, gładkich krawędzi tekstu na swapchainie sRGB.
        coverage = pow(clamp(coverage, 0.0, 1.0), 0.78);
        outColor = vec4(fragColor.rgb, fragColor.a * coverage);
    } else {
        outColor = fragColor;
    }
}
