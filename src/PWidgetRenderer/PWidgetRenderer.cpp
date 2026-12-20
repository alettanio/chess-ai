#include "PWidgetRenderer/PWidgetRenderer.hpp"
#include <cmath>
#include <limits>
#include <unordered_set>

namespace BPP {
namespace PWidgetRenderer {

static std::vector<Vertex_hud> s_CpuHudVertices;
static std::vector<uint16_t>   s_CpuHudIndices;

HudQuadData AppendQuad(const glm::vec2& pos, const glm::vec2& size, const glm::vec4& color, uint16_t baseIndex) {
    HudQuadData quad;
    if (baseIndex > static_cast<uint16_t>(std::numeric_limits<uint16_t>::max() - 3)) return quad;
    quad.vertices.reserve(4);

    hvec2 flatUV = PackHalf2x16Bits(glm::vec2(0.0f, 0.0f));

    quad.vertices.push_back({ pos, flatUV, color });
    quad.vertices.push_back({ glm::vec2(pos.x + size.x, pos.y), flatUV, color });
    quad.vertices.push_back({ glm::vec2(pos.x + size.x, pos.y + size.y), flatUV, color });
    quad.vertices.push_back({ glm::vec2(pos.x, pos.y + size.y), flatUV, color });

    quad.indices = {
        static_cast<uint16_t>(0 + baseIndex), static_cast<uint16_t>(1 + baseIndex), static_cast<uint16_t>(2 + baseIndex),
        static_cast<uint16_t>(0 + baseIndex), static_cast<uint16_t>(2 + baseIndex), static_cast<uint16_t>(3 + baseIndex)
    };
    return quad;
}

static inline void PushQuad(const glm::vec2& pos, const glm::vec2& size, const glm::vec4& color,
                            std::vector<Vertex_hud>& verts, std::vector<uint16_t>& indices)
{
    if (size.x <= 0.0f || size.y <= 0.0f || color.a <= 0.001f) return;
    if (verts.size() > static_cast<size_t>(std::numeric_limits<uint16_t>::max() - 3)) return;
    const uint16_t base = static_cast<uint16_t>(verts.size());
    HudQuadData q = AppendQuad(pos, size, color, base);
    verts.insert(verts.end(), q.vertices.begin(), q.vertices.end());
    indices.insert(indices.end(), q.indices.begin(), q.indices.end());
}

/**
 * @brief Recursively generates geometry for every widget and panel type.
 */
static void GenerateGeometryRecursive(
    BPP::Widget* widget,
    FRect parentRect,
    FVector2D screenSize,
    FTextRenderCallback textCallback,
    void* userData,
    std::vector<Vertex_hud>& hudVertices,
    std::vector<uint16_t>& hudIndices,
    std::unordered_set<const Widget*>& activeWidgets)
{
    if (!widget || !widget->IsVisible() || !activeWidgets.insert(widget).second) return;

    FRect myRect;
    if (!widget->Slot) {
        myRect = parentRect;
        myRect.X += widget->RenderTransform.Translation.X;
        myRect.Y += widget->RenderTransform.Translation.Y;
        myRect.Width *= widget->RenderTransform.Scale.X;
        myRect.Height *= widget->RenderTransform.Scale.Y;
    } else {
        FVector2D desiredSize(100.0f, 32.0f);
        if (auto* img = dynamic_cast<BPP::Image*>(widget)) {
            desiredSize = img->Brush.ImageSize;
        } else if (auto* tb = dynamic_cast<BPP::TextBlock*>(widget)) {
            desiredSize = FVector2D(tb->Font.Size * tb->GetText().length() * 0.6f, tb->Font.Size * 1.2f);
        }

        FVector2D parentSize(parentRect.Width, parentRect.Height);
        FRect localRect = BPP::CalculateChildGeometry(parentSize, widget->Slot, desiredSize);

        myRect.X = parentRect.X + localRect.X + widget->RenderTransform.Translation.X;
        myRect.Y = parentRect.Y + localRect.Y + widget->RenderTransform.Translation.Y;
        myRect.Width = localRect.Width * widget->RenderTransform.Scale.X;
        myRect.Height = localRect.Height * widget->RenderTransform.Scale.Y;
    }

    const float opacity = std::clamp(widget->RenderOpacity, 0.0f, 1.0f);

    // 1. TextBlock
    if (auto* tb = dynamic_cast<BPP::TextBlock*>(widget)) {
        if (!tb->GetText().empty() && textCallback) {
            if (tb->ShadowColorAndOpacity.A > 0.001f && (tb->ShadowOffset.X != 0.0f || tb->ShadowOffset.Y != 0.0f)) {
                glm::vec4 shadowCol(
                    tb->ShadowColorAndOpacity.R,
                    tb->ShadowColorAndOpacity.G,
                    tb->ShadowColorAndOpacity.B,
                    tb->ShadowColorAndOpacity.A * opacity
                );
                textCallback(
                    tb->GetText(),
                    tb->Font,
                    glm::vec2(myRect.X + tb->ShadowOffset.X, myRect.Y + tb->ShadowOffset.Y),
                    shadowCol,
                    hudVertices,
                    hudIndices,
                    userData
                );
            }

            glm::vec4 textCol(
                tb->ColorAndOpacity.R,
                tb->ColorAndOpacity.G,
                tb->ColorAndOpacity.B,
                tb->ColorAndOpacity.A * opacity
            );
            textCallback(
                tb->GetText(),
                tb->Font,
                glm::vec2(myRect.X, myRect.Y),
                textCol,
                hudVertices,
                hudIndices,
                userData
            );
        }
    }
    // 2. Button
    else if (auto* btn = dynamic_cast<BPP::Button*>(widget)) {
        glm::vec4 col(
            btn->BackgroundColor.R,
            btn->BackgroundColor.G,
            btn->BackgroundColor.B,
            btn->BackgroundColor.A * opacity
        );
        if (btn->BackgroundColor.A <= 0.01f) {
            col = glm::vec4(0.20f, 0.45f, 0.70f, 0.95f * opacity);
        }
        PushQuad(glm::vec2(myRect.X, myRect.Y), glm::vec2(myRect.Width, myRect.Height), col, hudVertices, hudIndices);
    }
    // 3. Image
    else if (auto* img = dynamic_cast<BPP::Image*>(widget)) {
        glm::vec4 col(
            img->Brush.TintColor.R * img->ColorAndOpacity.R,
            img->Brush.TintColor.G * img->ColorAndOpacity.G,
            img->Brush.TintColor.B * img->ColorAndOpacity.B,
            img->Brush.TintColor.A * img->ColorAndOpacity.A * opacity
        );
        PushQuad(glm::vec2(myRect.X, myRect.Y), glm::vec2(myRect.Width, myRect.Height), col, hudVertices, hudIndices);
    }
    // 4. ProgressBar
    else if (auto* pb = dynamic_cast<BPP::ProgressBar*>(widget)) {
        glm::vec4 bgCol(0.12f, 0.12f, 0.12f, 0.85f * opacity);
        PushQuad(glm::vec2(myRect.X, myRect.Y), glm::vec2(myRect.Width, myRect.Height), bgCol, hudVertices, hudIndices);

        float fillW = (myRect.Width - pb->BorderPadding.X * 2.0f) * pb->GetPercent();
        if (fillW > 0.0f) {
            glm::vec4 fillCol(
                pb->FillColorAndOpacity.R,
                pb->FillColorAndOpacity.G,
                pb->FillColorAndOpacity.B,
                pb->FillColorAndOpacity.A * opacity
            );
            PushQuad(
                glm::vec2(myRect.X + pb->BorderPadding.X, myRect.Y + pb->BorderPadding.Y),
                glm::vec2(fillW, myRect.Height - pb->BorderPadding.Y * 2.0f),
                fillCol, hudVertices, hudIndices
            );
        }
    }
    // 5. CheckBox
    else if (auto* cb = dynamic_cast<BPP::CheckBox*>(widget)) {
        float boxSize = std::min(myRect.Height, 20.0f);
        glm::vec4 frameCol(0.18f, 0.18f, 0.18f, 0.95f * opacity);
        PushQuad(glm::vec2(myRect.X, myRect.Y + (myRect.Height - boxSize) * 0.5f), glm::vec2(boxSize, boxSize), frameCol, hudVertices, hudIndices);

        if (cb->IsChecked()) {
            glm::vec4 checkCol(0.15f, 0.75f, 0.30f, 0.95f * opacity);
            float innerPad = 4.0f;
            PushQuad(
                glm::vec2(myRect.X + innerPad, myRect.Y + (myRect.Height - boxSize) * 0.5f + innerPad),
                glm::vec2(boxSize - innerPad * 2.0f, boxSize - innerPad * 2.0f),
                checkCol, hudVertices, hudIndices
            );
        } else if (cb->GetCheckedState() == ECheckBoxState::Undetermined) {
            glm::vec4 undetCol(0.70f, 0.70f, 0.20f, 0.95f * opacity);
            float innerPad = 5.0f;
            PushQuad(
                glm::vec2(myRect.X + innerPad, myRect.Y + (myRect.Height - 4.0f) * 0.5f),
                glm::vec2(boxSize - innerPad * 2.0f, 4.0f),
                undetCol, hudVertices, hudIndices
            );
        }
    }
    // 6. Slider
    else if (auto* slider = dynamic_cast<BPP::Slider*>(widget)) {
        glm::vec4 barCol = (slider->SliderBarColor.A > 0.01f)
            ? glm::vec4(slider->SliderBarColor.R, slider->SliderBarColor.G, slider->SliderBarColor.B, slider->SliderBarColor.A * opacity)
            : glm::vec4(0.25f, 0.25f, 0.25f, 0.90f * opacity);

        float barThick = std::max(slider->WidgetStyle.BarThickness, 4.0f);

        if (slider->Orientation == EOrientation::Orient_Horizontal) {
            PushQuad(
                glm::vec2(myRect.X, myRect.Y + (myRect.Height - barThick) * 0.5f),
                glm::vec2(myRect.Width, barThick),
                barCol, hudVertices, hudIndices
            );

            float handleW = 12.0f;
            float handleX = myRect.X + (myRect.Width - handleW) * slider->GetNormalizedValue();
            glm::vec4 handleCol = (slider->SliderHandleColor.A > 0.01f)
                ? glm::vec4(slider->SliderHandleColor.R, slider->SliderHandleColor.G, slider->SliderHandleColor.B, slider->SliderHandleColor.A * opacity)
                : glm::vec4(0.85f, 0.85f, 0.85f, 1.0f * opacity);

            PushQuad(glm::vec2(handleX, myRect.Y), glm::vec2(handleW, myRect.Height), handleCol, hudVertices, hudIndices);
        } else {
            PushQuad(
                glm::vec2(myRect.X + (myRect.Width - barThick) * 0.5f, myRect.Y),
                glm::vec2(barThick, myRect.Height),
                barCol, hudVertices, hudIndices
            );

            float handleH = 12.0f;
            float handleY = myRect.Y + (myRect.Height - handleH) * slider->GetNormalizedValue();
            glm::vec4 handleCol = (slider->SliderHandleColor.A > 0.01f)
                ? glm::vec4(slider->SliderHandleColor.R, slider->SliderHandleColor.G, slider->SliderHandleColor.B, slider->SliderHandleColor.A * opacity)
                : glm::vec4(0.85f, 0.85f, 0.85f, 1.0f * opacity);

            PushQuad(glm::vec2(myRect.X, handleY), glm::vec2(myRect.Width, handleH), handleCol, hudVertices, hudIndices);
        }
    }
    // 7. EditableTextBox
    else if (auto* etb = dynamic_cast<BPP::EditableTextBox*>(widget)) {
        glm::vec4 bgCol = (etb->BackgroundColor.A > 0.01f)
            ? glm::vec4(etb->BackgroundColor.R, etb->BackgroundColor.G, etb->BackgroundColor.B, etb->BackgroundColor.A * opacity)
            : glm::vec4(0.10f, 0.10f, 0.10f, 0.90f * opacity);

        PushQuad(glm::vec2(myRect.X, myRect.Y), glm::vec2(myRect.Width, myRect.Height), bgCol, hudVertices, hudIndices);

        if (textCallback) {
            FSlateFontInfo font;
            font.Size = etb->WidgetStyle.FontSize;

            if (!etb->GetText().empty()) {
                std::string displayText = etb->bIsPassword ? std::string(etb->GetText().length(), '*') : etb->GetText();
                glm::vec4 txtCol(etb->ForegroundColor.R, etb->ForegroundColor.G, etb->ForegroundColor.B, etb->ForegroundColor.A * opacity);
                textCallback(
                    displayText, font,
                    glm::vec2(myRect.X + etb->Padding.Left, myRect.Y + etb->Padding.Top),
                    txtCol, hudVertices, hudIndices, userData
                );
            } else if (!etb->HintText.empty()) {
                glm::vec4 hintCol(0.5f, 0.5f, 0.5f, 0.6f * opacity);
                textCallback(
                    etb->HintText, font,
                    glm::vec2(myRect.X + etb->Padding.Left, myRect.Y + etb->Padding.Top),
                    hintCol, hudVertices, hudIndices, userData
                );
            }
        }
    }
    // 8. ComboBoxString
    else if (auto* cbx = dynamic_cast<BPP::ComboBoxString*>(widget)) {
        glm::vec4 bgCol(0.18f, 0.22f, 0.28f, 0.95f * opacity);
        PushQuad(glm::vec2(myRect.X, myRect.Y), glm::vec2(myRect.Width, myRect.Height), bgCol, hudVertices, hudIndices);

        const std::string selected = cbx->GetSelectedOption();
        const std::string displayText = selected.empty() ? cbx->Placeholder : selected;
        if (textCallback && !displayText.empty()) {
            FSlateFontInfo font;
            font.Size = cbx->FontSize;
            glm::vec4 txtCol(cbx->ForegroundColor.R, cbx->ForegroundColor.G, cbx->ForegroundColor.B, cbx->ForegroundColor.A * opacity);
            textCallback(
                displayText, font,
                glm::vec2(myRect.X + cbx->ContentPadding.Left, myRect.Y + cbx->ContentPadding.Top),
                txtCol, hudVertices, hudIndices, userData
            );
        }

        if (cbx->bHasDownArrow) {
            float arrowSize = 8.0f;
            float arrowX = myRect.X + myRect.Width - arrowSize - 8.0f;
            float arrowY = myRect.Y + (myRect.Height - arrowSize) * 0.5f;
            glm::vec4 arrowCol(0.8f, 0.8f, 0.8f, 0.8f * opacity);
            PushQuad(glm::vec2(arrowX, arrowY), glm::vec2(arrowSize, arrowSize * 0.5f), arrowCol, hudVertices, hudIndices);
        }

        // The open list is real PWidget geometry, so the same renderer draws
        // both the closed combo box and every visible dropdown option.
        if (cbx->bIsOpen && cbx->GetOptionCount() > 0) {
            const float optionHeight = 18.0f;
            const int32 optionCount = cbx->GetOptionCount();
            const int32 visibleCount = (std::min)(
                optionCount,
                (std::max)(1, static_cast<int32>(cbx->MaxListHeight / optionHeight))
            );
            const float listHeight = visibleCount * optionHeight;
            const glm::vec2 listPos(myRect.X, myRect.Y + myRect.Height);
            PushQuad(listPos, glm::vec2(myRect.Width, listHeight),
                     glm::vec4(0.10f, 0.13f, 0.18f, 0.98f * opacity), hudVertices, hudIndices);

            for (int32 i = 0; i < visibleCount; ++i) {
                const float optionY = listPos.y + i * optionHeight;
                const glm::vec4 optionColor = (i % 2 == 0)
                    ? glm::vec4(0.20f, 0.27f, 0.36f, 0.98f * opacity)
                    : glm::vec4(0.16f, 0.22f, 0.30f, 0.98f * opacity);
                PushQuad(glm::vec2(listPos.x, optionY),
                         glm::vec2(myRect.Width, optionHeight), optionColor,
                         hudVertices, hudIndices);

                if (textCallback) {
                    FSlateFontInfo optionFont;
                    optionFont.Size = cbx->FontSize;
                    textCallback(
                        cbx->GetOptionAtIndex(i), optionFont,
                        glm::vec2(listPos.x + cbx->ContentPadding.Left, optionY + 2.0f),
                        glm::vec4(cbx->ForegroundColor.R, cbx->ForegroundColor.G,
                                  cbx->ForegroundColor.B, cbx->ForegroundColor.A * opacity),
                        hudVertices, hudIndices, userData
                    );
                }
            }
        }
    }
    // 9. Layout panels have a visible surface when placed inside another panel.
    // Synthetic root panels stay transparent so editor and application layers
    // can be composed without painting over one another.
    else if (dynamic_cast<BPP::CanvasPanel*>(widget) ||
             dynamic_cast<BPP::GridPanel*>(widget) ||
             dynamic_cast<BPP::HorizontalBox*>(widget)) {
        if (widget->Slot) {
            PushQuad(glm::vec2(myRect.X, myRect.Y), glm::vec2(myRect.Width, myRect.Height),
                     glm::vec4(0.12f, 0.16f, 0.21f, 0.72f * opacity),
                     hudVertices, hudIndices);
        }
    }
    // 10. ScrollBox
    else if (auto* scroll = dynamic_cast<BPP::ScrollBox*>(widget)) {
        PushQuad(glm::vec2(myRect.X, myRect.Y), glm::vec2(myRect.Width, myRect.Height),
                 glm::vec4(0.12f, 0.16f, 0.21f, 0.72f * opacity), hudVertices, hudIndices);
        if (scroll->ScrollBarVisibility == Visibility::Visible || scroll->bAlwaysShowScrollbar) {
            float barThick = scroll->WidgetStyle.ScrollBarThickness;
            if (scroll->Orientation == EOrientation::Orient_Vertical) {
                glm::vec4 barBg(0.1f, 0.1f, 0.1f, 0.4f * opacity);
                PushQuad(glm::vec2(myRect.X + myRect.Width - barThick, myRect.Y), glm::vec2(barThick, myRect.Height), barBg, hudVertices, hudIndices);
            } else {
                glm::vec4 barBg(0.1f, 0.1f, 0.1f, 0.4f * opacity);
                PushQuad(glm::vec2(myRect.X, myRect.Y + myRect.Height - barThick), glm::vec2(myRect.Width, barThick), barBg, hudVertices, hudIndices);
            }
        }
    }

    // Process child widgets after the current widget.
    if (auto* panel = dynamic_cast<BPP::Panel*>(widget)) {
        for (int32_t i = 0; i < panel->GetChildrenCount(); ++i) {
            GenerateGeometryRecursive(panel->GetChildAt(i), myRect, screenSize, textCallback, userData,
                                      hudVertices, hudIndices, activeWidgets);
        }
    }
    activeWidgets.erase(widget);
}

void AppendHudGeometry(
    const BPP::HudDraw& hud,
    FRect rootRect,
    FTextRenderCallback textCallback,
    void* userData)
{
    const FVector2D screenSize(rootRect.Width, rootRect.Height);
    std::unordered_set<const Widget*> activeWidgets;
    for (auto* root : hud.rootWidgets) {
        GenerateGeometryRecursive(root, rootRect, screenSize, textCallback, userData,
                                  s_CpuHudVertices, s_CpuHudIndices, activeWidgets);
    }
}

void BuildHudGeometry(
    const BPP::HudDraw& hud,
    FVector2D screenSize,
    FTextRenderCallback textCallback,
    void* userData)
{
    s_CpuHudVertices.clear();
    s_CpuHudIndices.clear();
    AppendHudGeometry(hud, FRect(0.0f, 0.0f, screenSize.X, screenSize.Y),
                      textCallback, userData);
}

namespace {

float Edge(const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)
{
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

glm::vec2 UnpackUv(const hvec2& packed)
{
    const uint32_t value = static_cast<uint32_t>(packed.x) |
                           (static_cast<uint32_t>(packed.y) << 16);
    return glm::unpackHalf2x16(value);
}

uint32_t PackRgb(float r, float g, float b)
{
    const auto channel = [](float value) {
        return static_cast<uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return (channel(r) << 16) | (channel(g) << 8) | channel(b);
}

void BlendPixel(uint32_t* pixels, uint32_t width, uint32_t height,
                int x, int y, const glm::vec4& color, float coverage)
{
    if (x < 0 || y < 0 || x >= static_cast<int>(width) || y >= static_cast<int>(height)) return;

    const float alpha = std::clamp(color.a * coverage, 0.0f, 1.0f);
    if (alpha <= 0.0f) return;

    uint32_t& destination = pixels[static_cast<size_t>(y) * width + static_cast<size_t>(x)];
    const float dstR = static_cast<float>((destination >> 16) & 0xFF) / 255.0f;
    const float dstG = static_cast<float>((destination >> 8) & 0xFF) / 255.0f;
    const float dstB = static_cast<float>(destination & 0xFF) / 255.0f;
    const float inverse = 1.0f - alpha;

    destination = PackRgb(
        color.r * alpha + dstR * inverse,
        color.g * alpha + dstG * inverse,
        color.b * alpha + dstB * inverse
    );
}

void RasterizeTriangle(
    const Vertex_hud& v0,
    const Vertex_hud& v1,
    const Vertex_hud& v2,
    uint32_t* pixels,
    uint32_t width,
    uint32_t height,
    FFontAlphaCallback fontAlphaCallback,
    void* userData)
{
    const glm::vec2 p0 = v0.pos;
    const glm::vec2 p1 = v1.pos;
    const glm::vec2 p2 = v2.pos;
    const float area = Edge(p0, p1, p2);
    if (std::abs(area) < 0.0001f) return;

    const int minX = (std::max)(0, static_cast<int>(std::floor(
        (std::min)(p0.x, (std::min)(p1.x, p2.x)))));
    const int maxX = (std::min)(static_cast<int>(width) - 1, static_cast<int>(std::ceil(
        (std::max)(p0.x, (std::max)(p1.x, p2.x)))));
    const int minY = (std::max)(0, static_cast<int>(std::floor(
        (std::min)(p0.y, (std::min)(p1.y, p2.y)))));
    const int maxY = (std::min)(static_cast<int>(height) - 1, static_cast<int>(std::ceil(
        (std::max)(p0.y, (std::max)(p1.y, p2.y)))));
    if (minX > maxX || minY > maxY) return;

    const glm::vec2 uv0 = UnpackUv(v0.uv);
    const glm::vec2 uv1 = UnpackUv(v1.uv);
    const glm::vec2 uv2 = UnpackUv(v2.uv);
    // Solid quads use a flat (0,0) UV. Font glyphs have atlas coordinates.
    const bool textured = uv0 != glm::vec2(0.0f) || uv1 != glm::vec2(0.0f) ||
                          uv2 != glm::vec2(0.0f);
    const float inverseArea = 1.0f / area;

    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            const glm::vec2 sample(static_cast<float>(x) + 0.5f,
                                   static_cast<float>(y) + 0.5f);
            const float w0 = Edge(p1, p2, sample) * inverseArea;
            const float w1 = Edge(p2, p0, sample) * inverseArea;
            const float w2 = Edge(p0, p1, sample) * inverseArea;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

            const glm::vec4 color = v0.color * w0 + v1.color * w1 + v2.color * w2;
            const glm::vec2 uv = uv0 * w0 + uv1 * w1 + uv2 * w2;
            float coverage = 1.0f;
            if (textured && fontAlphaCallback) {
                coverage = std::clamp(fontAlphaCallback(uv.x, uv.y, userData), 0.0f, 1.0f);
            }
            BlendPixel(pixels, width, height, x, y, color, coverage);
        }
    }
}

} // namespace

void RenderCpuHud(
    uint32_t* outPixels,
    uint32_t width,
    uint32_t height,
    FFontAlphaCallback fontAlphaCallback,
    void* userData)
{
    if (!outPixels || width == 0 || height == 0) return;

    std::fill(outPixels, outPixels + static_cast<size_t>(width) * height,
              PackRgb(0.055f, 0.070f, 0.090f));

    for (size_t i = 0; i + 2 < s_CpuHudIndices.size(); i += 3) {
        const uint16_t i0 = s_CpuHudIndices[i];
        const uint16_t i1 = s_CpuHudIndices[i + 1];
        const uint16_t i2 = s_CpuHudIndices[i + 2];
        if (i0 >= s_CpuHudVertices.size() || i1 >= s_CpuHudVertices.size() ||
            i2 >= s_CpuHudVertices.size()) continue;
        RasterizeTriangle(s_CpuHudVertices[i0], s_CpuHudVertices[i1], s_CpuHudVertices[i2],
                          outPixels, width, height, fontAlphaCallback, userData);
    }
}

const Vertex_hud* GetVertexData() {
    return s_CpuHudVertices.data();
}

size_t GetVertexCount() {
    return s_CpuHudVertices.size();
}

size_t GetVertexDataSizeBytes() {
    return sizeof(Vertex_hud) * s_CpuHudVertices.size();
}

const uint16_t* GetIndexData() {
    return s_CpuHudIndices.data();
}

size_t GetIndexCount() {
    return s_CpuHudIndices.size();
}

size_t GetIndexDataSizeBytes() {
    return sizeof(uint16_t) * s_CpuHudIndices.size();
}

bool HasData() {
    return !s_CpuHudVertices.empty() && !s_CpuHudIndices.empty();
}

void ClearCpuBuffers() {
    // Retain capacity between frames instead of reallocating on every upload.
    s_CpuHudVertices.clear();
    s_CpuHudIndices.clear();
}

} // namespace PWidgetRenderer
} // namespace BPP