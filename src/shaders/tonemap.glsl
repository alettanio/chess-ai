// Turns stored light back into real light, and real light into colors of the screen.
vec3 restore(vec3 color) {
    float most = max(color.r, max(color.g, color.b));
    return most <= 1.0 ? color : color * (1.0 / max(2.0 - most, 0.001) / most);
}
float brightness(vec3 color) { return dot(color, vec3(0.2126, 0.7152, 0.0722)); }
/** 0 cut off, 1 ACES (curve of Narkowicz), 2 film (Hable), 3 neutral (Khronos): keeps the color of bright surfaces. */
vec3 toneMap(vec3 color, int kind) {
    color = max(color, 0.0);
    if (kind == 1) return clamp(color * (2.51 * color + 0.03) / (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);
    if (kind == 2) {
        const float A = 0.22, B = 0.3, C = 0.1, D = 0.2, E = 0.01, F = 0.3, White = 11.2;
        vec3 x = color * 2.0;
        vec3 curve = (x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F) - E / F;
        const float top = (White * (A * White + C * B) + D * E) / (White * (A * White + B) + D * F) - E / F;
        return clamp(curve / top, 0.0, 1.0);
    }
    if (kind == 3) {
        const float Start = 0.8 - 0.04, Desaturation = 0.15;
        float low = min(color.r, min(color.g, color.b)), offset = low < 0.08 ? low - 6.25 * low * low : 0.04;
        color -= offset;
        float peak = max(color.r, max(color.g, color.b));
        if (peak < Start) return color;
        const float d = 1.0 - Start;
        float next = 1.0 - d * d / (peak + d - Start);
        color *= next / peak;
        return mix(vec3(next), color, 1.0 / (Desaturation * (peak - next) + 1.0));
    }
    return min(color, 1.0);
}
