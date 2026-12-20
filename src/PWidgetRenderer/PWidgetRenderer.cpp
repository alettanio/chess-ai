#include "PWidgetRenderer/PWidgetRenderer.hpp"
#include <limits>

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
    std::vector<uint16_t>& hudIndices)
{
    if (!widget || !widget->IsVisible()) return;

    FRect myRect;
    if (!widget->Slot) {
        myRect = FRect(0.0f, 0.0f, screenSize.X, screenSize.Y);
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

        if (textCallback && !cbx->GetSelectedOption().empty()) {
            FSlateFontInfo font;
            font.Size = cbx->FontSize;
            glm::vec4 txtCol(cbx->ForegroundColor.R, cbx->ForegroundColor.G, cbx->ForegroundColor.B, cbx->ForegroundColor.A * opacity);
            textCallback(
                cbx->GetSelectedOption(), font,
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
    }
    // 9. ScrollBox
    else if (auto* scroll = dynamic_cast<BPP::ScrollBox*>(widget)) {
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
            GenerateGeometryRecursive(panel->GetChildAt(i), myRect, screenSize, textCallback, userData, hudVertices, hudIndices);
        }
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

    FRect screenRect(0.0f, 0.0f, screenSize.X, screenSize.Y);
    for (auto* root : hud.rootWidgets) {
        GenerateGeometryRecursive(root, screenRect, screenSize, textCallback, userData, s_CpuHudVertices, s_CpuHudIndices);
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