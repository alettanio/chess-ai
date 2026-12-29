#include "Core/Core.h"
#include "Core/Events/Events.hpp"
#include "Engine/Hud/hud.hpp"
#include "PWidget/WidgetClass.hpp"
#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace BPP {

    namespace {
        /** Nodes of this map never move and are never erased, so bindings may keep pointers to the values. */
        std::unordered_map<std::string, void*>& HudInstances() {
            static std::unordered_map<std::string, void*> Map;
            return Map;
        }
        bool ReportMissing = true;
        constexpr uint16_t HudVersion = 1706;
        bool IsSupportedVersion(uint16_t version) {
            return version == 1500 || version == 1600 || (version >= 1700 && version <= HudVersion);
        }
    }

    // ---- FHudReflection ----------------------------------------------------
    void FHudReflection::BindInstance(const std::string& className, void* instance) {
        if (className.empty() || !instance) return;
        HudInstances()[className] = instance;
    }

    void FHudReflection::UnbindInstance(const std::string& className) {
        auto found = HudInstances().find(className);
        if (found != HudInstances().end()) found->second = nullptr;
    }

    void* FHudReflection::FindInstance(const std::string& className) {
        const auto found = HudInstances().find(className);
        return found == HudInstances().end() ? nullptr : found->second;
    }

    void FHudReflection::ClearInstances() {
        for (auto& entry : HudInstances()) entry.second = nullptr;
    }

    void* const* FHudReflection::InstanceSlot(const std::string& className) { return &HudInstances()[className]; }
    void FHudReflection::SetReportMissing(bool enabled) { ReportMissing = enabled; }

    bool FHudReflection::InvokeReflected(const std::string& className, const std::string& functionName, const std::vector<BppValue>& args) {
        const auto* fn = BppClassRegistry::Get().FindFunction(className, functionName);
        return fn && fn->Call(FindInstance(className), args.data(), args.size());
    }

    bool BindHudEvent(Widget& widget, const FHudEventBinding& binding) {
        if (!binding.IsBound()) return false;
        auto* event = widget.FindEvent(binding.EventSlot);
        const auto* fn = BppClassRegistry::Get().FindFunction(binding.ClassName, binding.FunctionName);
        if (!event || !fn) {
            if (ReportMissing) LOG_WARN("HUD: " + (event ? "function " + binding.ClassName + "::" + binding.FunctionName + " does not exist"
                                                         : std::string("widget has no event ") + EventSlotName(binding.EventSlot)), true);
            return false;
        }
        // Everything is resolved here. A click only follows these pointers.
        void* const* instance = FHudReflection::InstanceSlot(binding.ClassName);
        if (fn->Params.size() > binding.Args.size()) {
            Widget* source = &widget;
            const auto slot = binding.EventSlot;
            event->Add([fn, instance, source, slot, args = binding.Args]() {
                std::vector<BppValue> values{source->EventValue(slot)};
                values.insert(values.end(), args.begin(), args.end());
                fn->Call(*instance, values.data(), values.size());
            });
        } else event->Add([fn, instance, args = binding.Args]() { fn->Call(*instance, args.data(), args.size()); });
        return true;
    }

    // Helper: Pack four characters into a 32-bit Magic Header identifier.
    constexpr uint32_t ChTuint32_t(char a, char b, char c, char d) {
        return static_cast<uint32_t>(a) |
              (static_cast<uint32_t>(b) << 8) |
              (static_cast<uint32_t>(c) << 16) |
              (static_cast<uint32_t>(d) << 24);
    }

    // ---- Binary Read Helpers -----------------------------------------------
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

    inline std::string ReadStringAndAdvance(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        const uint16_t length = ReadAndAdvance<uint16_t>(data, offset, maxOffset);
        if (offset > maxOffset || length > maxOffset - offset) {
            throw std::runtime_error("Invalid HUD string length");
        }
        std::string str(reinterpret_cast<const char*>(data + offset), length);
        offset += length;
        return str;
    }

    inline FVector2D ReadVector2D(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        const float x = ReadAndAdvance<float>(data, offset, maxOffset);
        const float y = ReadAndAdvance<float>(data, offset, maxOffset);
        return FVector2D(x, y);
    }

    inline FMargin ReadMargin(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        const float l = ReadAndAdvance<float>(data, offset, maxOffset);
        const float t = ReadAndAdvance<float>(data, offset, maxOffset);
        const float r = ReadAndAdvance<float>(data, offset, maxOffset);
        const float b = ReadAndAdvance<float>(data, offset, maxOffset);
        return FMargin(l, t, r, b);
    }

    inline FLinearColor ReadColor(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        const float r = ReadAndAdvance<float>(data, offset, maxOffset);
        const float g = ReadAndAdvance<float>(data, offset, maxOffset);
        const float b = ReadAndAdvance<float>(data, offset, maxOffset);
        const float a = ReadAndAdvance<float>(data, offset, maxOffset);
        return FLinearColor{r, g, b, a};
    }

    // ---- Binary Write Helpers ----------------------------------------------
    template<typename T>
    inline void WriteValue(std::vector<uint8_t>& out, const T& value) {
        const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
        out.insert(out.end(), bytes, bytes + sizeof(T));
    }

    inline void WriteString(std::vector<uint8_t>& out, const std::string& str) {
        const uint16_t len = static_cast<uint16_t>(std::min<size_t>(str.size(), UINT16_MAX));
        WriteValue<uint16_t>(out, len);
        out.insert(out.end(), str.data(), str.data() + len);
    }

    inline void WriteVector2D(std::vector<uint8_t>& out, const FVector2D& v) {
        WriteValue<float>(out, v.X);
        WriteValue<float>(out, v.Y);
    }

    inline void WriteMargin(std::vector<uint8_t>& out, const FMargin& m) {
        WriteValue<float>(out, m.Left);
        WriteValue<float>(out, m.Top);
        WriteValue<float>(out, m.Right);
        WriteValue<float>(out, m.Bottom);
    }

    inline void WriteColor(std::vector<uint8_t>& out, const FLinearColor& c) {
        WriteValue<float>(out, c.R);
        WriteValue<float>(out, c.G);
        WriteValue<float>(out, c.B);
        WriteValue<float>(out, c.A);
    }

    inline void WriteTyped(std::vector<uint8_t>& out, const BppValue& value) {
        WriteValue<uint8_t>(out, static_cast<uint8_t>(value.Type()));
        switch (value.Type()) {
            case EBppType::Bool: WriteValue<uint8_t>(out, value.AsBool()); break;
            case EBppType::Int: WriteValue<int64_t>(out, value.AsInt()); break;
            case EBppType::Float: WriteValue<double>(out, value.AsFloat()); break;
            case EBppType::String: WriteString(out, value.AsString()); break;
            default: break;
        }
    }
    inline BppValue ReadTyped(const uint8_t* data, uint32_t& offset, size_t maxOffset) {
        switch (static_cast<EBppType>(ReadAndAdvance<uint8_t>(data, offset, maxOffset))) {
            case EBppType::None: case EBppType::Object: return {};
            case EBppType::Bool: return BppValue(ReadAndAdvance<uint8_t>(data, offset, maxOffset) != 0);
            case EBppType::Int: return BppValue(ReadAndAdvance<int64_t>(data, offset, maxOffset));
            case EBppType::Float: return BppValue(ReadAndAdvance<double>(data, offset, maxOffset));
            case EBppType::String: return BppValue(ReadStringAndAdvance(data, offset, maxOffset));
        }
        throw std::runtime_error("Unknown HUD value type");
    }

    // Shared parser that decodes v1500..v1706 into flat FHudSaveRecord entries.
    static std::vector<FHudSaveRecord> DecodeHudRecords(const nwx::MappedView& mapped, uint16_t version) {
        const bool isV1600 = (version >= 1600);
        const bool isV1700 = (version >= 1700);
        const bool isV1701 = (version >= 1701);
        const bool isV1702 = (version >= 1702);
        const bool isV1703 = (version == 1703);
        uint32_t offset = sizeof(uint32_t) + sizeof(uint16_t);
        const uint8_t* rawData = reinterpret_cast<const uint8_t*>(mapped.data);

        std::vector<FHudSaveRecord> records;
        Keymapfinder<uint32_t, uint8_t> typeById;

        // Older custom windows used a different reserved ID range.
        auto mapLegacyId = [version](uint32_t id){
            return version<1703&&id>=100000&&id<112800?id-50000:id;
        };

        const size_t minHeader = isV1703 ? 5u : 9u;
        while (offset < mapped.size) {
            if (offset + minHeader > mapped.size) break;

            FHudSaveRecord rec;
            if (isV1703) {
                rec.WidgetId = ReadAndAdvance<uint16_t>(rawData, offset, mapped.size);
                rec.ParentId = ReadAndAdvance<uint16_t>(rawData, offset, mapped.size);
            } else {
                rec.WidgetId = mapLegacyId(ReadAndAdvance<uint32_t>(rawData, offset, mapped.size));
                rec.ParentId = mapLegacyId(ReadAndAdvance<uint32_t>(rawData, offset, mapped.size));
            }
            rec.TypeMarker = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
            if(!rec.WidgetId||typeById.Find(rec.WidgetId))
                throw std::runtime_error("HUD widget IDs must be unique and nonzero");
            if (rec.WidgetId == rec.ParentId) {
                throw std::runtime_error("Widget cannot be its own parent");
            }

            switch (rec.TypeMarker) {
                case 1: // CanvasPanel
                case 2: // HorizontalBox
                case 3: // GridPanel
                    break;
                case 4: // ScrollBox
                    rec.Orientation = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    rec.ScrollOffset = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    break;
                case 5: // Button
                    rec.Color = ReadColor(rawData, offset, mapped.size);
                    rec.BackgroundColor = ReadColor(rawData, offset, mapped.size);
                    rec.ClickMethod = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    break;
                case 6: // TextBlock
                    rec.Text = ReadStringAndAdvance(rawData, offset, mapped.size);
                    rec.Color = ReadColor(rawData, offset, mapped.size);
                    rec.FontSize = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    if (isV1600) {
                        rec.FontPath = ReadStringAndAdvance(rawData, offset, mapped.size);
                        rec.LetterSpacing = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                    }
                    break;
                case 7: // Image
                    rec.ResourceName = ReadStringAndAdvance(rawData, offset, mapped.size);
                    rec.ImageSize = ReadVector2D(rawData, offset, mapped.size);
                    rec.Color = ReadColor(rawData, offset, mapped.size);
                    break;
                case 8: // CheckBox
                    rec.CheckedState = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    rec.Color = ReadColor(rawData, offset, mapped.size);
                    break;
                case 9: { // ComboBoxString
                    uint16_t optionCount = ReadAndAdvance<uint16_t>(rawData, offset, mapped.size);
                    for (uint16_t o = 0; o < optionCount; ++o) {
                        rec.ComboOptions.push_back(ReadStringAndAdvance(rawData, offset, mapped.size));
                    }
                    rec.SelectedIndex = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                    break;
                }
                case 10: // EditableTextBox
                    rec.Text = ReadStringAndAdvance(rawData, offset, mapped.size);
                    rec.HintText = ReadStringAndAdvance(rawData, offset, mapped.size);
                    rec.bIsReadOnly = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                    rec.bIsPassword = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                    rec.Color = ReadColor(rawData, offset, mapped.size);
                    break;
                case 11: // Slider
                    rec.SliderMin = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    rec.SliderMax = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    rec.SliderValue = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    rec.SliderStep = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    rec.Orientation = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    break;
                case 13: rec.ActiveWidgetIndex=ReadAndAdvance<int32_t>(rawData,offset,mapped.size);break;
                case 14: rec.CanCache=ReadAndAdvance<uint8_t>(rawData,offset,mapped.size)!=0;break;
                case 15: rec.PhaseCount=ReadAndAdvance<uint32_t>(rawData,offset,mapped.size);break;
                case 17:
                    rec.Padding=ReadMargin(rawData,offset,mapped.size);
                    rec.ForegroundColor=ReadColor(rawData,offset,mapped.size);
                    rec.ContentAlignment=EHorizontalAlignment(ReadAndAdvance<uint8_t>(rawData,offset,mapped.size));
                    rec.DesiredSizeScale=ReadVector2D(rawData,offset,mapped.size);
                    rec.ShowDisabled=ReadAndAdvance<uint8_t>(rawData,offset,mapped.size)!=0;
                    rec.Brush.ResourceName=ReadStringAndAdvance(rawData,offset,mapped.size);
                    rec.Brush.ImageSize=ReadVector2D(rawData,offset,mapped.size);
                    rec.Brush.Margin=ReadMargin(rawData,offset,mapped.size);
                    rec.Brush.TintColor=ReadColor(rawData,offset,mapped.size);
                    break;
                case 16:
                    rec.Padding=ReadMargin(rawData,offset,mapped.size);
                    rec.ForegroundColor=ReadColor(rawData,offset,mapped.size);break;
                case 12: // ProgressBar
                    rec.ProgressPercent = ReadAndAdvance<float>(rawData, offset, mapped.size);
                    rec.Color = ReadColor(rawData, offset, mapped.size);
                    rec.bIsMarquee = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                    break;
                default:
                    // Newer types keep all their values in named properties.
                    if (version < 1706 || !FindWidgetClass(rec.TypeMarker)) throw std::runtime_error("Unknown HUD widget type");
            }

            // Base Widget properties
            rec.VisibilityState = static_cast<Visibility>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
            rec.RenderOpacity = ReadAndAdvance<float>(rawData, offset, mapped.size);
            rec.bIsEnabled = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
            rec.Translation = ReadVector2D(rawData, offset, mapped.size);
            rec.Scale = ReadVector2D(rawData, offset, mapped.size);
            rec.Angle = ReadAndAdvance<float>(rawData, offset, mapped.size);

            if (isV1700) {
                rec.BorderThickness = ReadAndAdvance<float>(rawData, offset, mapped.size);
                rec.BorderColor = ReadColor(rawData, offset, mapped.size);
            }
            if (isV1701) {
                // Preserves Color for all widget types (including CanvasPanel, GridPanel, HorizontalBox, ScrollBox, Slider, ComboBox).
                rec.Color = ReadColor(rawData, offset, mapped.size);
            }
            if (isV1702) {
                // Preserves anchors/alignment/zOrder for ALL widgets regardless of parent type.
                rec.AnchorMin = ReadVector2D(rawData, offset, mapped.size);
                rec.AnchorMax = ReadVector2D(rawData, offset, mapped.size);
                rec.Alignment = ReadVector2D(rawData, offset, mapped.size);
                rec.ZOrder = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
            }

            if(version>=1705)rec.Offsets=ReadMargin(rawData,offset,mapped.size);
            if (version >= 1706) {
                rec.bAutoSize = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                auto& slot = rec.BoxSlot;
                slot.Padding = ReadMargin(rawData, offset, mapped.size);
                slot.Fill = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                slot.Weight = ReadAndAdvance<float>(rawData, offset, mapped.size);
                rec.SlotHorizontal = EHorizontalAlignment(std::min<uint8_t>(3, ReadAndAdvance<uint8_t>(rawData, offset, mapped.size)));
                rec.SlotVertical = EVerticalAlignment(std::min<uint8_t>(3, ReadAndAdvance<uint8_t>(rawData, offset, mapped.size)));
                for (auto* value : {&slot.Row, &slot.Column, &slot.RowSpan, &slot.ColumnSpan, &slot.Layer})
                    *value = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                // Grids allocate a cell per row and column, so a damaged file must not ask for millions.
                slot.Row = std::clamp(slot.Row, 0, 1023);
                slot.Column = std::clamp(slot.Column, 0, 1023);
                slot.RowSpan = std::clamp(slot.RowSpan, 1, 1024);
                slot.ColumnSpan = std::clamp(slot.ColumnSpan, 1, 1024);
                rec.ToolTip = ReadStringAndAdvance(rawData, offset, mapped.size);
                const uint16_t propCount = ReadAndAdvance<uint16_t>(rawData, offset, mapped.size);
                for (uint16_t p = 0; p < propCount; ++p) {
                    auto name = ReadStringAndAdvance(rawData, offset, mapped.size);
                    rec.Props.emplace_back(std::move(name), ReadTyped(rawData, offset, mapped.size));
                }
                const uint8_t evCount = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                for (uint8_t e = 0; e < evCount; ++e) {
                    FHudEventBinding b;
                    b.EventSlot = static_cast<EHudEventSlot>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                    b.ClassName = ReadStringAndAdvance(rawData, offset, mapped.size);
                    b.FunctionName = ReadStringAndAdvance(rawData, offset, mapped.size);
                    const uint8_t argCount = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    for (uint8_t a = 0; a < argCount; ++a) b.Args.push_back(ReadTyped(rawData, offset, mapped.size));
                    // An old numeric binding that nobody replaced is kept as "#id".
                    if (b.ClassName.empty() && !b.FunctionName.empty() && b.FunctionName[0] == '#') {
                        b.LegacyId = static_cast<uint32_t>(std::strtoul(b.FunctionName.c_str() + 1, nullptr, 10));
                        b.FunctionName.clear();
                    }
                    rec.Events.push_back(std::move(b));
                }
                typeById.Insert(rec.WidgetId, rec.TypeMarker);
                if (rec.ParentId != 0 && !typeById.Find(rec.ParentId)) throw std::runtime_error("HUD parent record is missing");
                records.push_back(std::move(rec));
                continue;
            }
            if (isV1600) {
                const uint8_t evCount = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                for (uint8_t e = 0; e < evCount; ++e) {
                    FHudEventBinding b;
                    b.EventSlot = static_cast<EHudEventSlot>(ReadAndAdvance<uint8_t>(rawData, offset, mapped.size));
                    b.LegacyId = ReadAndAdvance<uint32_t>(rawData, offset, mapped.size);
                    if (isV1700) {
                        b.ClassName = ReadStringAndAdvance(rawData, offset, mapped.size);
                        b.FunctionName = ReadStringAndAdvance(rawData, offset, mapped.size);
                    }
                    // Consume the retired argument slots to preserve v1600/v1700 alignment.
                    ReadAndAdvance<float>(rawData, offset, mapped.size);
                    ReadAndAdvance<float>(rawData, offset, mapped.size);
                    ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    if (b.IsBound()) b.LegacyId = 0;
                    rec.Events.push_back(std::move(b));
                }
            }

            typeById.Insert(rec.WidgetId, rec.TypeMarker);

            // Slot payload matching parent type
            if (rec.ParentId != 0) {
                uint8_t* pType = typeById.Find(rec.ParentId);
                if (!pType) throw std::runtime_error("HUD parent record is missing");
                if (*pType == 1 || *pType>=13) { // CanvasPanelSlot
                    rec.Offsets = ReadMargin(rawData, offset, mapped.size);
                    rec.AnchorMin = ReadVector2D(rawData, offset, mapped.size);
                    rec.AnchorMax = ReadVector2D(rawData, offset, mapped.size);
                    rec.Alignment = ReadVector2D(rawData, offset, mapped.size);
                    rec.bAutoSize = ReadAndAdvance<uint8_t>(rawData, offset, mapped.size) != 0;
                    rec.ZOrder = ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                } else if (*pType == 3) { // GridSlot
                    (void)ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<int32_t>(rawData, offset, mapped.size);
                    (void)ReadMargin(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                } else if (*pType == 2) { // HorizontalBoxSlot
                    (void)ReadMargin(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<float>(rawData, offset, mapped.size);
                    rec.SlotHorizontal=EHorizontalAlignment(ReadAndAdvance<uint8_t>(rawData,offset,mapped.size));
                    rec.SlotVertical=EVerticalAlignment(ReadAndAdvance<uint8_t>(rawData,offset,mapped.size));
                } else if (*pType == 4) { // ScrollBoxSlot
                    (void)ReadMargin(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                    (void)ReadAndAdvance<uint8_t>(rawData, offset, mapped.size);
                }
            }

            records.push_back(std::move(rec));
        }

        if (offset != mapped.size) {
            throw std::runtime_error("Trailing or truncated HUD data");
        }
        return records;
    }

    static HudDraw InstantiateHudRecords(const std::vector<FHudSaveRecord>& records) {
        HudDraw hud;
        Keymapfinder<uint32_t, Widget*> widgetMap;

        for (const auto& rec : records) {
            std::unique_ptr<Widget> newWidget = nullptr;

            switch (rec.TypeMarker) {
                case 1: newWidget = std::make_unique<CanvasPanel>(); break;
                case 2: newWidget = std::make_unique<HorizontalBox>(); break;
                case 3: newWidget = std::make_unique<GridPanel>(); break;
                case 4: {
                    auto sb = std::make_unique<ScrollBox>();
                    sb->Orientation = static_cast<EOrientation>(rec.Orientation);
                    sb->ScrollOffset = rec.ScrollOffset;
                    newWidget = std::move(sb);
                    break;
                }
                case 5: {
                    auto btn = std::make_unique<Button>();
                    btn->ColorAndOpacity = rec.Color;
                    btn->BackgroundColor = rec.BackgroundColor;
                    btn->ClickMethod = static_cast<EButtonClickMethod::Type>(rec.ClickMethod);
                    newWidget = std::move(btn);
                    break;
                }
                case 6: {
                    auto tb = std::make_unique<TextBlock>();
                    tb->Text = rec.Text;
                    tb->ColorAndOpacity = rec.Color;
                    tb->Font.Size = rec.FontSize;
                    tb->Font.FontPath = rec.FontPath;
                    tb->Font.LetterSpacing = rec.LetterSpacing;
                    newWidget = std::move(tb);
                    break;
                }
                case 7: {
                    auto img = std::make_unique<Image>();
                    img->Brush.ResourceName = rec.ResourceName;
                    img->Brush.ImageSize = rec.ImageSize;
                    img->ColorAndOpacity = rec.Color;
                    newWidget = std::move(img);
                    break;
                }
                case 8: {
                    auto cb = std::make_unique<CheckBox>();
                    cb->CheckedState = static_cast<ECheckBoxState>(rec.CheckedState);
                    cb->ForegroundColor = rec.Color;
                    newWidget = std::move(cb);
                    break;
                }
                case 9: {
                    auto combo = std::make_unique<ComboBoxString>();
                    for (const auto& opt : rec.ComboOptions) combo->AddOption(opt);
                    if (rec.SelectedIndex >= 0) combo->SetSelectedIndex(rec.SelectedIndex);
                    newWidget = std::move(combo);
                    break;
                }
                case 10: {
                    auto etb = std::make_unique<EditableTextBox>();
                    etb->Text = rec.Text;
                    etb->HintText = rec.HintText;
                    etb->bIsReadOnly = rec.bIsReadOnly;
                    etb->bIsPassword = rec.bIsPassword;
                    etb->ForegroundColor = rec.Color;
                    newWidget = std::move(etb);
                    break;
                }
                case 11: {
                    auto sl = std::make_unique<Slider>();
                    sl->MinValue = rec.SliderMin;
                    sl->MaxValue = rec.SliderMax;
                    sl->SetValue(rec.SliderValue);
                    sl->StepSize = rec.SliderStep;
                    sl->Orientation = static_cast<EOrientation>(rec.Orientation);
                    newWidget = std::move(sl);
                    break;
                }
                case 13: {
                    auto w=std::make_unique<WidgetSwitcher>();w->ActiveWidgetIndex=rec.ActiveWidgetIndex;
                    newWidget=std::move(w);break;
                }
                case 14: {
                    auto w=std::make_unique<InvalidationBox>();w->CanCache=rec.CanCache;
                    newWidget=std::move(w);break;
                }
                case 15: {
                    auto w=std::make_unique<RetainerBox>();w->PhaseCount=std::max(1u,rec.PhaseCount);
                    newWidget=std::move(w);break;
                }
                case 17: {
                    auto w=std::make_unique<Border>();
                    w->Brush=rec.Brush;w->BrushColor=rec.Color;w->ContentColorAndOpacity=rec.ForegroundColor;
                    w->SetPadding(rec.Padding);w->HorizontalAlignment=rec.ContentAlignment;
                    w->DesiredSizeScale=rec.DesiredSizeScale;w->bShowEffectWhenDisable=rec.ShowDisabled;
                    newWidget=std::move(w);break;
                }
                case 16: {
                    auto w=std::make_unique<UserWidget>();w->Padding=rec.Padding;
                    w->ColorAndOpacity=rec.Color;w->ForegroundColor=rec.ForegroundColor;
                    newWidget=std::move(w);break;
                }
                case 12: {
                    auto pb = std::make_unique<ProgressBar>();
                    pb->SetPercent(rec.ProgressPercent);
                    pb->FillColorAndOpacity = rec.Color;
                    pb->bIsMarquee = rec.bIsMarquee;
                    newWidget = std::move(pb);
                    break;
                }
                default: {
                    const auto* info = FindWidgetClass(rec.TypeMarker);
                    if (!info) throw std::runtime_error("Unknown HUD widget type");
                    newWidget = info->Create();
                    break;
                }
            }
            if (!rec.Props.empty()) {
                const auto* info = FindWidgetClass(rec.TypeMarker);
                for (const auto& [name, value] : rec.Props) {
                    if (const auto* property = info ? info->FindProperty(name) : nullptr) property->Set(*newWidget, value);
                    else if (ReportMissing) LOG_WARN("HUD: widget " + std::to_string(rec.WidgetId) + " has unknown property " + name, true);
                }
            }
            newWidget->ToolTipText = rec.ToolTip;
            newWidget->FrameThickness = rec.BorderThickness;
            newWidget->FrameColor = rec.BorderColor;

            if (auto* panel = dynamic_cast<Panel*>(newWidget.get())) {
                panel->SetOwnsChildren(false);
            }

            newWidget->VisibilityState = rec.VisibilityState;
            newWidget->RenderOpacity = rec.RenderOpacity;
            newWidget->bIsEnabled = rec.bIsEnabled;
            newWidget->RenderTransform.Translation = rec.Translation;
            newWidget->RenderTransform.Scale = rec.Scale;
            newWidget->RenderTransform.Angle = rec.Angle;

            for (const auto& ev : rec.Events) {
                if (ev.LegacyId && !ev.IsBound() && ReportMissing)
                    LOG_WARN("HUD: widget " + std::to_string(rec.WidgetId) + " uses the old numeric action " + std::to_string(ev.LegacyId) + ". Choose a function in HudEditor.", true);
                BindHudEvent(*newWidget, ev);
            }

            Widget* rawPtr = newWidget.get();
            widgetMap.Insert(rec.WidgetId, rawPtr);
            hud.widgetIds.push_back(rec.WidgetId);
            hud.allWidgets.push_back(std::move(newWidget));

            if (rec.ParentId == 0) {
                hud.rootWidgets.push_back(rawPtr);
            } else {
                Widget** parentFound = widgetMap.Find(rec.ParentId);
                if (!parentFound || !*parentFound) continue;
                Widget* parentWidget = *parentFound;

                if (auto canvas = dynamic_cast<CanvasPanel*>(parentWidget)) {
                    if (CanvasPanelSlot* slot = canvas->AddChildToCanvas(rawPtr)) {
                        slot->LayoutData.Offsets = rec.Offsets;
                        slot->LayoutData.Anchors.Minimum = rec.AnchorMin;
                        slot->LayoutData.Anchors.Maximum = rec.AnchorMax;
                        slot->LayoutData.Alignment = rec.Alignment;
                        slot->bAutoSize = rec.bAutoSize;
                        slot->ZOrder = rec.ZOrder;
                    }
                } else if (auto grid = dynamic_cast<GridPanel*>(parentWidget)) {
                    if (auto* slot = grid->AddChildToGrid(rawPtr, rec.BoxSlot.Row, rec.BoxSlot.Column)) {
                        slot->RowSpan = rec.BoxSlot.RowSpan;
                        slot->ColumnSpan = rec.BoxSlot.ColumnSpan;
                        slot->Layer = rec.BoxSlot.Layer;
                        slot->Padding = rec.BoxSlot.Padding;
                        slot->HorizontalAlignment = rec.SlotHorizontal;
                        slot->VerticalAlignment = rec.SlotVertical;
                        slot->DesiredSize = {rec.Offsets.Right, rec.Offsets.Bottom};
                    }
                } else if (auto arranged = dynamic_cast<ArrangedPanel*>(parentWidget)) {
                    if (auto* slot = arranged->AddChild(rawPtr)) {
                        slot->Padding = rec.BoxSlot.Padding;
                        slot->Size = {rec.BoxSlot.Fill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic, rec.BoxSlot.Weight};
                        slot->HorizontalAlignment = rec.SlotHorizontal;
                        slot->VerticalAlignment = rec.SlotVertical;
                        slot->Row = rec.BoxSlot.Row;
                        slot->Column = rec.BoxSlot.Column;
                        slot->RowSpan = rec.BoxSlot.RowSpan;
                        slot->ColumnSpan = rec.BoxSlot.ColumnSpan;
                        slot->Layer = rec.BoxSlot.Layer;
                        // Automatic size lets text and containers measure themselves.
                        if (!rec.bAutoSize) slot->DesiredSize = {rec.Offsets.Right, rec.Offsets.Bottom};
                    }
                } else if (auto hbox = dynamic_cast<HorizontalBox*>(parentWidget)) {
                    if(auto* slot=hbox->AddChildToHorizontalBox(rawPtr)){
                        slot->HorizontalAlignment=rec.SlotHorizontal;
                        slot->VerticalAlignment=rec.SlotVertical;
                        slot->Padding=rec.BoxSlot.Padding;
                        slot->Size={rec.BoxSlot.Fill?ESlateSizeRule::Fill:ESlateSizeRule::Automatic,rec.BoxSlot.Weight};
                        slot->DesiredSize=rec.bAutoSize?FVector2D(0,0):FVector2D(rec.Offsets.Right,rec.Offsets.Bottom);
                    }
                } else if (auto scroll = dynamic_cast<ScrollBox*>(parentWidget)) {
                    if (auto* slot = scroll->AddChild(rawPtr)) {
                        slot->Padding = rec.BoxSlot.Padding;
                        slot->HorizontalAlignment = rec.SlotHorizontal;
                        slot->VerticalAlignment = rec.SlotVertical;
                        if (!rec.bAutoSize) slot->DesiredSize = {rec.Offsets.Right, rec.Offsets.Bottom};
                    }
                } else if (auto contentWidget = dynamic_cast<ContentWidget*>(parentWidget)) {
                    if (contentWidget->GetChildrenCount() == 0) contentWidget->SetContent(rawPtr);
                    else contentWidget->AddChild(rawPtr);
                } else if (auto panel = dynamic_cast<Panel*>(parentWidget)) {
                    panel->AddChild(rawPtr);
                }
            }
        }
        for(auto& widget:hud.allWidgets)
            if(auto* user=dynamic_cast<UserWidget*>(widget.get()))user->RebuildTree();
        return hud;
    }

    std::unique_ptr<UserWidget> CreateWidget(const std::vector<FHudSaveRecord>& records){
        auto source=std::make_unique<UserWidget>();
        source->Content=InstantiateHudRecords(records);
        source->RebuildTree();
        return source;
    }
    std::unique_ptr<UserWidget> CreateWidget(const std::string& filename,HResult& result){
        auto source=std::make_unique<UserWidget>();
        source->Content=InitHud(filename,result);
        if(result!=HResult::SUCES)return nullptr;
        source->RebuildTree();
        return source;
    }
    std::unique_ptr<UserWidget> CreateWidget(const std::string& filename){
        HResult result;
        return CreateWidget(filename,result);
    }

    bool LoadHudRecords(const std::string& filename, std::vector<FHudSaveRecord>& outRecords) {
        outRecords.clear();
        WinResult res = WinResult::FILE_READ_FAILURE;
        auto mapped = NwxReadfileMapped(filename, &res);
        if (res != WinResult::FILE_SUCES || !mapped || mapped.size < 6 || mapped.size > UINT32_MAX) {
            return false;
        }

        const uint8_t* rawData = reinterpret_cast<const uint8_t*>(mapped.data);
        uint32_t offset = 0;
        const uint32_t magic = ReadAndAdvance<uint32_t>(rawData, offset, mapped.size);
        if (magic != ChTuint32_t('H', 'U', 'D', '\0')) return false;

        const uint16_t version = ReadAndAdvance<uint16_t>(rawData, offset, mapped.size);
        if (!IsSupportedVersion(version)) return false;

        try {
            outRecords = DecodeHudRecords(mapped, version);
            return true;
        } catch (const std::exception&) {
            outRecords.clear();
            return false;
        }
    }

    HudDraw InitHud(const std::string& filename, HResult& result) {
        WinResult result2 = WinResult::FILE_READ_FAILURE;
        auto mapped = NwxReadfileMapped(filename, &result2);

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

        if (!mapped || mapped.size < 6 || mapped.size > UINT32_MAX) {
            result = HResult::WRONG_FILE;
            return {};
        }

        const uint8_t* rawData = reinterpret_cast<const uint8_t*>(mapped.data);
        uint32_t offset = 0;

        const uint32_t magic = ReadAndAdvance<uint32_t>(rawData, offset, mapped.size);
        if (magic != ChTuint32_t('H', 'U', 'D', '\0')) {
            result = HResult::WRONG_FILE;
            return {};
        }

        const uint16_t version = ReadAndAdvance<uint16_t>(rawData, offset, mapped.size);
        if (!IsSupportedVersion(version)) {
            result = HResult::WRONG_FILE;
            return {};
        }

        try {
            const auto records = DecodeHudRecords(mapped, version);
            HudDraw hud = InstantiateHudRecords(records);
            result = HResult::SUCES;
            return hud;
        } catch (const std::exception&) {
            result = HResult::WRONG_FILE;
            return {};
        }
    }

    bool SaveHud(const std::string& filename, const std::vector<FHudSaveRecord>& records) {
        std::vector<uint8_t> out;
        out.reserve(64 + records.size() * 128);

        // Header: Magic ('H','U','D','\0') + version (32-bit widget IDs)
        WriteValue<uint32_t>(out, ChTuint32_t('H', 'U', 'D', '\0'));
        WriteValue<uint16_t>(out, HudVersion);

        for (const auto& rec : records) {
            WriteValue<uint32_t>(out, rec.WidgetId);
            WriteValue<uint32_t>(out, rec.ParentId);
            WriteValue<uint8_t>(out, rec.TypeMarker);

            switch (rec.TypeMarker) {
                case 1: // CanvasPanel
                case 2: // HorizontalBox
                case 3: // GridPanel
                    break;
                case 4: // ScrollBox
                    WriteValue<uint8_t>(out, rec.Orientation);
                    WriteValue<float>(out, rec.ScrollOffset);
                    break;
                case 5: // Button
                    WriteColor(out, rec.Color);
                    WriteColor(out, rec.BackgroundColor);
                    WriteValue<uint8_t>(out, rec.ClickMethod);
                    break;
                case 6: // TextBlock (v1600+ includes FontPath + LetterSpacing)
                    WriteString(out, rec.Text);
                    WriteColor(out, rec.Color);
                    WriteValue<float>(out, rec.FontSize);
                    WriteString(out, rec.FontPath);
                    WriteValue<int32_t>(out, rec.LetterSpacing);
                    break;
                case 7: // Image
                    WriteString(out, rec.ResourceName);
                    WriteVector2D(out, rec.ImageSize);
                    WriteColor(out, rec.Color);
                    break;
                case 8: // CheckBox
                    WriteValue<uint8_t>(out, rec.CheckedState);
                    WriteColor(out, rec.Color);
                    break;
                case 9: // ComboBoxString
                    WriteValue<uint16_t>(out, static_cast<uint16_t>(rec.ComboOptions.size()));
                    for (const auto& opt : rec.ComboOptions) WriteString(out, opt);
                    WriteValue<int32_t>(out, rec.SelectedIndex);
                    break;
                case 10: // EditableTextBox
                    WriteString(out, rec.Text);
                    WriteString(out, rec.HintText);
                    WriteValue<uint8_t>(out, rec.bIsReadOnly ? 1 : 0);
                    WriteValue<uint8_t>(out, rec.bIsPassword ? 1 : 0);
                    WriteColor(out, rec.Color);
                    break;
                case 11: // Slider
                    WriteValue<float>(out, rec.SliderMin);
                    WriteValue<float>(out, rec.SliderMax);
                    WriteValue<float>(out, rec.SliderValue);
                    WriteValue<float>(out, rec.SliderStep);
                    WriteValue<uint8_t>(out, rec.Orientation);
                    break;
                case 13: WriteValue<int32_t>(out,rec.ActiveWidgetIndex);break;
                case 14: WriteValue<uint8_t>(out,rec.CanCache);break;
                case 15: WriteValue<uint32_t>(out,rec.PhaseCount);break;
                case 17:
                    WriteMargin(out,rec.Padding);WriteColor(out,rec.ForegroundColor);
                    WriteValue<uint8_t>(out,uint8_t(rec.ContentAlignment));
                    WriteVector2D(out,rec.DesiredSizeScale);WriteValue<uint8_t>(out,rec.ShowDisabled);
                    WriteString(out,rec.Brush.ResourceName);WriteVector2D(out,rec.Brush.ImageSize);
                    WriteMargin(out,rec.Brush.Margin);WriteColor(out,rec.Brush.TintColor);break;
                case 16: WriteMargin(out,rec.Padding);WriteColor(out,rec.ForegroundColor);break;
                case 12: // ProgressBar
                    WriteValue<float>(out, rec.ProgressPercent);
                    WriteColor(out, rec.Color);
                    WriteValue<uint8_t>(out, rec.bIsMarquee ? 1 : 0);
                    break;
                default:
                    if (!FindWidgetClass(rec.TypeMarker)) return false;
            }

            // Base Widget properties
            WriteValue<uint8_t>(out, static_cast<uint8_t>(rec.VisibilityState));
            WriteValue<float>(out, rec.RenderOpacity);
            WriteValue<uint8_t>(out, rec.bIsEnabled ? 1 : 0);
            WriteVector2D(out, rec.Translation);
            WriteVector2D(out, rec.Scale);
            WriteValue<float>(out, rec.Angle);

            // v1700+: Border properties + common widget color + universal anchors/zOrder
            WriteValue<float>(out, rec.BorderThickness);
            WriteColor(out, rec.BorderColor);
            WriteColor(out, rec.Color);
            WriteVector2D(out, rec.AnchorMin);
            WriteVector2D(out, rec.AnchorMax);
            WriteVector2D(out, rec.Alignment);
            WriteValue<int32_t>(out, rec.ZOrder);

            WriteMargin(out,rec.Offsets);
            WriteValue<uint8_t>(out, rec.bAutoSize);
            const auto& slot = rec.BoxSlot;
            WriteMargin(out, slot.Padding);
            WriteValue<uint8_t>(out, slot.Fill);
            WriteValue<float>(out, slot.Weight);
            WriteValue<uint8_t>(out, static_cast<uint8_t>(rec.SlotHorizontal));
            WriteValue<uint8_t>(out, static_cast<uint8_t>(rec.SlotVertical));
            for (const int32_t value : {slot.Row, slot.Column, slot.RowSpan, slot.ColumnSpan, slot.Layer}) WriteValue<int32_t>(out, value);
            WriteString(out, rec.ToolTip);
            const uint16_t propCount = static_cast<uint16_t>(std::min<size_t>(rec.Props.size(), UINT16_MAX));
            WriteValue<uint16_t>(out, propCount);
            for (uint16_t p = 0; p < propCount; ++p) {
                WriteString(out, rec.Props[p].first);
                WriteTyped(out, rec.Props[p].second);
            }
            // Functions are stored by name with their arguments.
            const uint8_t evCount = static_cast<uint8_t>(std::min<size_t>(rec.Events.size(), 255));
            WriteValue<uint8_t>(out, evCount);
            for (uint8_t e = 0; e < evCount; ++e) {
                const auto& ev = rec.Events[e];
                WriteValue<uint8_t>(out, static_cast<uint8_t>(ev.EventSlot));
                WriteString(out, ev.ClassName);
                WriteString(out, !ev.IsBound() && ev.LegacyId ? "#" + std::to_string(ev.LegacyId) : ev.FunctionName);
                const uint8_t argCount = static_cast<uint8_t>(std::min<size_t>(ev.Args.size(), 255));
                WriteValue<uint8_t>(out, argCount);
                for (uint8_t a = 0; a < argCount; ++a) WriteTyped(out, ev.Args[a]);
            }
        }

        return NwxWriteFile(filename, out.data(), out.size());
    }

    HResult DestroyHud() {
        return HResult::SUCES;
    }
}
