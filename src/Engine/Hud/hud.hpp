#pragma once

#include "Engine/Api.hpp"
#include "PWidget/Pannels.hpp"
#include "PWidget/WidgetEvents.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace BPP {

    /**
     * @brief Error codes returned by HUD initialization and cleanup functions.
     */
    enum class HResult : uint16_t {
        SUCES = 0,               ///< Operation completed successfully.
        WRONG_PATH = 1,          ///< File path is invalid or file does not exist.
        WRONG_FILE = 2,          ///< Header magic number or version mismatch.
        FILE_FAILED_TO_LOAD = 3, ///< Failed to read file content into memory.
        FILE_IS_EMPTY = 4,       ///< File size is below minimum binary header requirements.
        FAILED_TO_DESTROY = 5,   ///< Failed to release allocated HUD resources.
        MAX = UINT16_MAX
    };

    /**
     * @brief One event of a widget connected to a reflected function.
     * The function is resolved once while the HUD loads; the event then calls it directly.
     */
    struct FHudEventBinding {
        EHudEventSlot EventSlot = EHudEventSlot::None;
        std::string ClassName;     ///< Reflected BppClass name (e.g. "PlayerController").
        std::string FunctionName;  ///< Reflected BppFunction name (e.g. "OnPlayClicked").
        std::vector<BppValue> Args;///< Constant arguments chosen in HudEditor.
        /** Numeric ID from files older than v1706. It is never called; an upgrade step replaces it with a name. */
        uint32_t LegacyId = 0;

        FHudEventBinding() = default;
        FHudEventBinding(EHudEventSlot slot, std::string cls, std::string function, std::vector<BppValue> args = {})
            : EventSlot(slot), ClassName(std::move(cls)), FunctionName(std::move(function)), Args(std::move(args)) {}
        bool IsBound() const { return !ClassName.empty() && !FunctionName.empty(); }
    };

    /** @brief Slot settings of box, grid, scroll and overlay parents. Canvas slots use anchors and offsets. */
    struct FHudBoxSlot {
        FMargin Padding{};
        bool Fill = false;
        float Weight = 1.0f;
        int32_t Row = 0, Column = 0, RowSpan = 1, ColumnSpan = 1, Layer = 0;
    };

    /** Flat serialization record used by SaveHud() and LoadHudRecords() (v1707, 32-bit IDs). */
    struct FHudSaveRecord {
        /** Unique inside its page. HudEditor keeps all names in the .names file next to the .hud file. */
        std::string Name;
        /** C++ code finds the widget by its name (BindWidget, GetWidget). Only such names are stored in the .hud file. */
        bool bIsVariable = false;
        uint32_t WidgetId = 0;
        uint32_t ParentId = 0;
        uint8_t TypeMarker = 0; // See WidgetClasses() in PWidget/WidgetClass.hpp.
        FHudBoxSlot BoxSlot;
        std::string ToolTip;
        /** Named properties from FWidgetClass::Properties. Only values different from the defaults are needed. */
        std::vector<std::pair<std::string, BppValue>> Props;
        int32_t ActiveWidgetIndex=0;
        uint32_t PhaseCount=3;
        bool CanCache=true;
        FMargin Padding{};
        FLinearColor ForegroundColor{};
        EHorizontalAlignment SlotHorizontal=EHorizontalAlignment::HAlign_Fill;
        EVerticalAlignment SlotVertical=EVerticalAlignment::VAlign_Fill;
        EHorizontalAlignment ContentAlignment=EHorizontalAlignment::HAlign_Fill;
        FSlateBrush Brush{};
        FVector2D DesiredSizeScale{1,1};
        bool ShowDisabled=true;

        // Common widget properties
        Visibility VisibilityState = Visibility::Visible;
        float RenderOpacity = 1.0f;
        bool bIsEnabled = true;
        FVector2D Translation{0.0f, 0.0f};
        FVector2D Scale{1.0f, 1.0f};
        float Angle = 0.0f;

        // Visual border (v1700)
        float BorderThickness = 0.0f;
        FLinearColor BorderColor{0.85f, 0.88f, 0.94f, 1.0f};

        // Canvas slot layout (used when ParentId != 0 and parent is CanvasPanel)
        FMargin Offsets{0.0f, 0.0f, 100.0f, 40.0f};
        FVector2D AnchorMin{0.0f, 0.0f};
        FVector2D AnchorMax{0.0f, 0.0f};
        FVector2D Alignment{0.0f, 0.0f};
        bool bAutoSize = false;
        int32_t ZOrder = 0;

        // Type-specific fields
        FLinearColor Color{1.0f, 1.0f, 1.0f, 1.0f};
        FLinearColor BackgroundColor{0.2f, 0.45f, 0.75f, 1.0f};
        uint8_t ClickMethod = 0;
        std::string Text;
        std::string HintText;
        std::string FontPath = "segoeui/segoeui.ttf"; // relative to Engine/assets/Fonts/
        float FontSize = 16.0f;
        int32_t LetterSpacing = 0;
        std::string ResourceName;
        FVector2D ImageSize{128.0f, 128.0f};
        uint8_t CheckedState = 0;
        std::vector<std::string> ComboOptions;
        int32_t SelectedIndex = 0;
        bool bIsReadOnly = false;
        bool bIsPassword = false;
        float SliderMin = 0.0f;
        float SliderMax = 1.0f;
        float SliderValue = 0.5f;
        float SliderStep = 0.01f;
        uint8_t Orientation = 0;
        float ScrollOffset = 0.0f;
        float ProgressPercent = 0.5f;
        bool bIsMarquee = false;

        // Functions called by this widget
        std::vector<FHudEventBinding> Events;
    };

    /**
     * Binds live C++ object instances to reflected BppClass names so InitHud()
     * can invoke BppFunction delegates loaded from .hud files.
     * Widgets keep a pointer to the instance slot, so an object may be bound,
     * replaced or removed at any time without reloading the HUD.
     */
    class BPP_ENGINE FHudReflection {
    public:
        static void BindInstance(const std::string& className, void* instance);
        static void UnbindInstance(const std::string& className);
        static void* FindInstance(const std::string& className);
        static void ClearInstances();
        /** @brief Address that always holds the current instance of a class, or null. Never moves. */
        static void* const* InstanceSlot(const std::string& className);
        static bool InvokeReflected(const std::string& className,
                                    const std::string& functionName,
                                    const std::vector<BppValue>& args = {});
        /** @brief Warnings about unknown functions. HudEditor disables them because it does not contain the game. */
        static void SetReportMissing(bool enabled);
    };

    /**
     * @brief Connect a widget event straight to a reflected function.
     * When the function takes more parameters than the binding supplies, the current value of the
     * widget (text, number, selection) is passed first.
     * @param owner Page that contains the widget. Its own functions run on this object.
     * @return False when the function or the event does not exist.
     */
    BPP_ENGINE bool BindHudEvent(Widget& widget, const FHudEventBinding& binding, UserWidget* owner = nullptr);

    /**
     * @brief Read a .hud file (v1500..v1707) into memory. Call it once when the program starts.
     * From then on CreateWidget<T>() in WidgetLibrary.hpp builds pages from memory and no file is opened.
     */
    BPP_ENGINE HResult InitHud(const std::string& filename);

    /** @brief Build the same widget tree for unsaved editor records. */
    BPP_ENGINE std::unique_ptr<UserWidget> CreateWidget(const std::vector<FHudSaveRecord>& records);

    /**
     * @brief Serializes HUD records to a binary .hud file (v1707, 32-bit widget IDs).
     */
    BPP_ENGINE bool SaveHud(const std::string& filename, const std::vector<FHudSaveRecord>& records);

    /**
     * @brief Reads a binary .hud file (v1500..v1707) back into flat FHudSaveRecord entries
     *        (used by HudEditor to restore the saved project on startup).
     */
    BPP_ENGINE bool LoadHudRecords(const std::string& filename, std::vector<FHudSaveRecord>& outRecords);

    /**
     * @brief Forget the classes loaded by InitHud(). Destroy the widgets created from them first.
     * @return Status code indicating cleanup result.
     */
    BPP_ENGINE HResult DestroyHud();
}
