#pragma once
#include "PWidget/Pannels.hpp"
#include <cmath>
/** Palette of the editor. The renderer works with linear values, the comments of a designer use sRGB. */
namespace Colors {
inline float Linear(int value) { const float s = float(value) / 255.f; return s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f); }
inline BPP::FLinearColor Rgb(uint32_t hex, float alpha = 1) { return {Linear(int(hex >> 16 & 255)), Linear(int(hex >> 8 & 255)), Linear(int(hex & 255)), alpha}; }
inline const BPP::FLinearColor None{0, 0, 0, 0}, Black = Rgb(0x0B0D11), Title = Rgb(0x12151B), Panel = Rgb(0x181C24), Raised = Rgb(0x212733), Field = Rgb(0x0F1218), Line = Rgb(0x2B3240),
    Ink = Rgb(0xE8ECF2), Soft = Rgb(0xB9C1CD), Muted = Rgb(0x98A3B5), Accent = Rgb(0x35C6AA), AccentDark = Rgb(0x1D4F4B), Danger = Rgb(0xE5646E),
    AxisX = Rgb(0xF0616D), AxisY = Rgb(0x6CCB7A), AxisZ = Rgb(0x5C9DF5), Dim = Rgb(0x05070A, .55f);
}
