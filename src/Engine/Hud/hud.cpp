#include "Core/winApi32.hpp"
#include "Engine/Hud/hud.hpp"
#include <cstring>
#include <vector>
#include <memory>
#include <unordered_map>
#include <algorithm>
#include <stdexcept>

namespace BPP {

    // Helper: Pack four characters into a 32-bit Magic Header identifier.
    constexpr uint32_t ChTuint32_t(char a, char b, char c, char d) {
        return static_cast<uint32_t>(a) |
              (static_cast<uint32_t>(b) << 8) |
              (static_cast<uint32_t>(c) << 16) |
              (static_cast<uint32_t>(d) << 24);
    }

    // Helper: Safe binary reader advancing the byte offset.
    template<typename T>
    inline T ReadAndAdvance(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        if (data == nullptr || offset > maxOffset || sizeof(T) > maxOffset - offset) {
            throw std::runtime_error("Truncated HUD record");
        }
        T value{};
        std::memcpy(&value, data + offset, sizeof(T));
        offset += static_cast<uint32_t>(sizeof(T));
        return value;
    }

    // Helper: Reads a length-prefixed binary string safely.
    inline std::string ReadStringAndAdvance(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        const uint16_t length = ReadAndAdvance<uint16_t>(data, offset, maxOffset);
        if (offset > maxOffset || length > maxOffset - offset) {
            throw std::runtime_error("Invalid HUD string length");
        }
        std::string str(reinterpret_cast<const char*>(data + offset), length);
        offset += length;
        return str;
    }

    // Helper: Reads 2D Vector (X, Y).
    inline FVector2D ReadVector2D(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        const float x = ReadAndAdvance<float>(data, offset, maxOffset);
        const float y = ReadAndAdvance<float>(data, offset, maxOffset);
        return FVector2D(x, y);
    }

    // Helper: Reads Margin (Left, Top, Right, Bottom).
    inline FMargin ReadMargin(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        const float l = ReadAndAdvance<float>(data, offset, maxOffset);
        const float t = ReadAndAdvance<float>(data, offset, maxOffset);
        const float r = ReadAndAdvance<float>(data, offset, maxOffset);
        const float b = ReadAndAdvance<float>(data, offset, maxOffset);
        return FMargin(l, t, r, b);
    }

    // Helper: Reads Linear RGBA Color.
    inline FLinearColor ReadColor(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        const float r = ReadAndAdvance<float>(data, offset, maxOffset);
        const float g = ReadAndAdvance<float>(data, offset, maxOffset);
        const float b = ReadAndAdvance<float>(data, offset, maxOffset);
        const float a = ReadAndAdvance<float>(data, offset, maxOffset);
        return FLinearColor{r, g, b, a};
    }

    // Declaration of the Version 1.5.0.0 parser function.
    HudDraw ChekV1500(const nwx::MappedView& mapped);

    HudDraw InitHud(const std::string& filename, HResult& result) {
        WinResult result2 = WinResult::FILE_READ_FAILURE;
        auto mapped = nwx::NwxReadfileMapped(filename, &result2);
        
        // Check file access errors.
        if (result2 == WinResult::FILE_FAILURE_CREATEFILEA) {
            result = HResult::WRONG_PATH;
            return {};
        } else if (result2 == WinResult::FILE_EMPTY) {
            result = HResult::FILE_IS_EMPTY;
            return {};
        } else if (result2 != WinResult::FILE_SUCES) {
            result = HResult::FILE_FAILED_TO_LOAD;
            return {};
        }

        if (!mapped || mapped.size < 6) {
            result = HResult::FILE_IS_EMPTY;
            return {};
        }

        if (mapped.size > UINT32_MAX) {
            result = HResult::WRONG_FILE;
            return {};
        }

        const uint8_t* rawData = reinterpret_cast<const uint8_t*>(mapped.data);
        uint32_t offset = 0;

        // Check file magic header ('H', 'U', 'D', '\0').
        uint32_t magic = ReadAndAdvance<uint32_t>(rawData, offset, mapped.size);
        constexpr uint32_t expectedMagic = ChTuint32_t('H', 'U', 'D', '\0');
        
        if (magic != expectedMagic) {
            result = HResult::WRONG_FILE;
            return {};
        }

        // Validate version identifier.
        uint16_t version = ReadAndAdvance<uint16_t>(rawData, offset, mapped.size);
        constexpr uint16_t v1500 = 1500; // v1.5.0

        HudDraw hud;
        if (version == v1500) {
            try {
                hud = ChekV1500(mapped);
            } catch (const std::exception&) {
                result = HResult::WRONG_FILE;
                return {};
            }
        } else {
            result = HResult::WRONG_FILE;
            return {};
        }

        result = HResult::SUCES;
        return hud;
    }

    HResult DestroyHud() {
        return HResult::SUCES;
    }

    /**
     * @brief Binary parser for version 1.5.0.0 supporting full widget hierarchies.
     */
    HudDraw ChekV1500(const nwx::MappedView& mapped) {
        HudDraw hud;
        uint32_t offset = sizeof(uint32_t) + sizeof(uint16_t); // Skip Magic Header and Version
        const uint8_t* rawData = reinterpret_cast<const uint8_t*>(mapped.data);

        // Map linking numeric binary IDs to instantiated Widget pointers.
        std::unordered_map<uint32_t, Widget*> widgetMap;

        // --- PHASE 1: READ AND CREATE ALL WIDGETS ---
        while (offset < mapped.size) {
            // Header for each widget record: WidgetID (4B), ParentID (4B), TypeMarker (1B)
            if (offset + 9 > mapped.size) break;

            uint32_t widgetID = ReadAndAdvance<uint32_t>(rawData, offset, mapped.size);
            uint32_t parentID = ReadAndAdvance<uint32_t>(rawData, offset, mapped.size);
            uint8_t typeMarker = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
            if (widgetID == parentID) {
                throw std::runtime_error("Widget cannot be its own parent");
            }

            std::unique_ptr<Widget> newWidget = nullptr;

            switch (typeMarker) {
                case 1: // CanvasPanel
                    newWidget = std::make_unique<CanvasPanel>();
                    break;

                case 2: // HorizontalBox
                    newWidget = std::make_unique<HorizontalBox>();
                    break;

                case 3: // GridPanel
                    newWidget = std::make_unique<GridPanel>();
                    break;

                case 4: { // ScrollBox
                    auto scrollBox = std::make_unique<ScrollBox>();
                    scrollBox->Orientation = static_cast<EOrientation>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                    scrollBox->ScrollOffset = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    newWidget = std::move(scrollBox);
                    break;
                }

                case 5: { // Button
                    auto btn = std::make_unique<Button>();
                    btn->ColorAndOpacity = ReadColor(rawData, offset, mapped.size);
                    btn->BackgroundColor = ReadColor(rawData, offset, mapped.size);
                    btn->ClickMethod = static_cast<EButtonClickMethod::Type>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                    newWidget = std::move(btn);
                    break;
                }

                case 6: { // TextBlock
                    auto textBlock = std::make_unique<TextBlock>();
                    textBlock->Text = ReadStringAndAdvance(rawData, offset, mapped.size);
                    textBlock->ColorAndOpacity = ReadColor(rawData, offset, mapped.size);
                    textBlock->Font.Size = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    newWidget = std::move(textBlock);
                    break;
                }

                case 7: { // Image
                    auto img = std::make_unique<Image>();
                    img->Brush.ResourceName = ReadStringAndAdvance(rawData, offset, mapped.size);
                    img->Brush.ImageSize = ReadVector2D(rawData, offset, mapped.size);
                    img->ColorAndOpacity = ReadColor(rawData, offset, mapped.size);
                    newWidget = std::move(img);
                    break;
                }

                case 8: { // CheckBox
                    auto checkBox = std::make_unique<CheckBox>();
                    checkBox->CheckedState = static_cast<ECheckBoxState>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                    checkBox->ForegroundColor = ReadColor(rawData, offset, mapped.size);
                    newWidget = std::move(checkBox);
                    break;
                }

                case 9: { // ComboBoxString
                    auto comboBox = std::make_unique<ComboBoxString>();
                    uint16_t optionCount = ReadAndAdvance<uint16_t>(rawData, offset, mapped.size);
                    for (uint16_t o = 0; o < optionCount; ++o) {
                        comboBox->AddOption(ReadStringAndAdvance(rawData, offset, mapped.size));
                    }
                    int32_t selectedIdx = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                    if (selectedIdx >= 0) comboBox->SetSelectedIndex(selectedIdx);
                    newWidget = std::move(comboBox);
                    break;
                }

                case 10: { // EditableTextBox
                    auto editBox = std::make_unique<EditableTextBox>();
                    editBox->Text = ReadStringAndAdvance(rawData, offset, mapped.size);
                    editBox->HintText = ReadStringAndAdvance(rawData, offset, mapped.size);
                    editBox->bIsReadOnly = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                    editBox->bIsPassword = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                    editBox->ForegroundColor = ReadColor(rawData, offset, mapped.size);
                    newWidget = std::move(editBox);
                    break;
                }

                case 11: { // Slider
                    auto slider = std::make_unique<Slider>();
                    slider->MinValue = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    slider->MaxValue = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    slider->SetValue(ReadAndAdvance<float>(rawData, offset, mapped.size));
                    slider->StepSize = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    slider->Orientation = static_cast<EOrientation>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                    newWidget = std::move(slider);
                    break;
                }

                case 12: { // ProgressBar
                    auto progressBar = std::make_unique<ProgressBar>();
                    progressBar->SetPercent(ReadAndAdvance<float>(rawData, offset, mapped.size));
                    progressBar->FillColorAndOpacity = ReadColor(rawData, offset, mapped.size);
                    progressBar->bIsMarquee = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                    newWidget = std::move(progressBar);
                    break;
                }

                default:
                    // Unknown marker / corruption encountered.
                    break;
            }

            if (!newWidget) {
                throw std::runtime_error("Unknown HUD widget type");
            }

            // HudDraw::allWidgets owns every node. Panels loaded from a file
            // must not delete those same nodes a second time.
            if (auto* panel = dynamic_cast<Panel*>(newWidget.get())) {
                panel->SetOwnsChildren(false);
            }

            // Read base Widget properties.
            newWidget->VisibilityState = static_cast<Visibility>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
            newWidget->RenderOpacity = ReadAndAdvance<float>(rawData, offset, mapped.size);
            newWidget->bIsEnabled = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
            newWidget->RenderTransform.Translation = ReadVector2D(rawData, offset, mapped.size);
            newWidget->RenderTransform.Scale = ReadVector2D(rawData, offset, mapped.size);
            newWidget->RenderTransform.Angle = ReadAndAdvance<float>(rawData, offset, mapped.size);

            Widget* rawWidgetPtr = newWidget.get();
            widgetMap[widgetID] = rawWidgetPtr;
            hud.widgetIds.push_back(widgetID);
            hud.allWidgets.push_back(std::move(newWidget));

            // --- PHASE 2: ATTACH TO PARENT & READ SLOT DATA ---
            if (parentID == 0) {
                // Top-level root widget
                hud.rootWidgets.push_back(rawWidgetPtr);
            } else {
                auto parentIt = widgetMap.find(parentID);
                if (parentIt == widgetMap.end()) {
                    throw std::runtime_error("HUD parent record is missing");
                }
                if (parentIt != widgetMap.end()) {
                    Widget* parentWidget = parentIt->second;

                    // 1. Attach to CanvasPanel
                    if (auto canvas = dynamic_cast<CanvasPanel*>(parentWidget)) {
                        CanvasPanelSlot* slot = canvas->AddChildToCanvas(rawWidgetPtr);
                        if (slot) {
                            slot->LayoutData.Offsets = ReadMargin(rawData, offset, mapped.size);
                            slot->LayoutData.Anchors.Minimum = ReadVector2D(rawData, offset, mapped.size);
                            slot->LayoutData.Anchors.Maximum = ReadVector2D(rawData, offset, mapped.size);
                            slot->LayoutData.Alignment = ReadVector2D(rawData, offset, mapped.size);
                            slot->bAutoSize = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                            slot->ZOrder = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                        }
                    }
                    // 2. Attach to GridPanel
                    else if (auto grid = dynamic_cast<GridPanel*>(parentWidget)) {
                        int32_t row = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                        int32_t col = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                        GridSlot* slot = grid->AddChildToGrid(rawWidgetPtr, row, col);
                        if (slot) {
                            slot->RowSpan = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                            slot->ColumnSpan = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                            slot->Padding = ReadMargin(rawData, offset, mapped.size);
                            slot->HorizontalAlignment = static_cast<EHorizontalAlignment>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                            slot->VerticalAlignment = static_cast<EVerticalAlignment>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                        }
                    }
                    // 3. Attach to HorizontalBox
                    else if (auto hbox = dynamic_cast<HorizontalBox*>(parentWidget)) {
                        HorizontalBoxSlot* slot = hbox->AddChildToHorizontalBox(rawWidgetPtr);
                        if (slot) {
                            slot->Padding = ReadMargin(rawData, offset, mapped.size);
                            slot->Size.SizeRule = static_cast<ESlateSizeRule>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                            slot->Size.Value = ReadAndAdvance<float>(rawData, offset, mapped.size);
                            slot->HorizontalAlignment = static_cast<EHorizontalAlignment>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                            slot->VerticalAlignment = static_cast<EVerticalAlignment>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                        }
                    }
                    // 4. Attach to ScrollBox
                    else if (auto scroll = dynamic_cast<ScrollBox*>(parentWidget)) {
                        ScrollBoxSlot* slot = scroll->AddChild(rawWidgetPtr);
                        if (slot) {
                            slot->Padding = ReadMargin(rawData, offset, mapped.size);
                            slot->HorizontalAlignment = static_cast<EHorizontalAlignment>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                            slot->VerticalAlignment = static_cast<EVerticalAlignment>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                        }
                    }
                    // 5. Attach to ContentWidget (Button, CheckBox)
                    else if (auto contentWidget = dynamic_cast<ContentWidget*>(parentWidget)) {
                        if (contentWidget->GetChildrenCount() == 0) contentWidget->SetContent(rawWidgetPtr);
                        else contentWidget->AddChild(rawWidgetPtr);
                    }
                    // 6. Generic Panel attachment fallback
                    else if (auto panel = dynamic_cast<Panel*>(parentWidget)) {
                        panel->AddChild(rawWidgetPtr);
                    }
                }
            }
        }

        if (offset != mapped.size) {
            throw std::runtime_error("Trailing or truncated HUD data");
        }

        return hud;
    }
}