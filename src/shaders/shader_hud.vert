#version 450

// Lokacje zgodne w 100% z Vertex_hud w C++
layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;

layout(location = 0) out vec2 fragUV;
layout(location = 1) out vec4 fragColor;

layout(push_constant) uniform HudPush {
    vec2 size;      // Rozmiar ekranu przekazywany z CPU
    uint fontTexId; uint iconTexId; // ID atlasu fontu w bindless textures[]
} screen;

void main() {
    // Przeliczenie współrzędnych pikselowych [0, screen] na przestrzeń Vulkan NDC [-1, 1]
    vec2 ndc = (inPosition / screen.size) * 2.0 - 1.0;

    gl_Position = vec4(ndc, 0.0, 1.0);
    fragUV = inUV;
    fragColor = inColor;
}