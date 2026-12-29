#version 450
layout(location = 0) in vec4 inColor;
layout(location = 1) noperspective in vec2 inPlace;
layout(location = 2) flat in vec2 inShape;
layout(location = 0) out vec4 outColor;

void main() {
    outColor = inColor;
    // The last pixel fades out, so edges are smooth without multisampling.
    if (inShape.y > 0.5) outColor.a *= clamp(inShape.x + 0.5 - length(inPlace), 0.0, 1.0);
    if (outColor.a < 0.004) discard;
}
