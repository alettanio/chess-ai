#pragma once

/*
 * BPP input/event system (Unreal-style front end over event.asm).
 *
 *   WindowProc (event.asm)  --PushRing-->  Events ring (24-byte Eventpointer)
 *   NwxPollEvents -> DispatchPendingEvents (C++) pops each event, updates the
 *   input state and calls DefultEvent (event.asm), which looks the event up in
 *   EventBindings and calls BroadcastFunc / BroadcastMouseFunc /
 *   BroadcastWindowFunc for the matching delegate.
 *
 * High-level usage (similar to UInputComponent / UInputSettings):
 *
 *   class APlayer {
 *   public:
 *       FInputComponent Input;              // unbinds everything in its destructor
 *
 *       void SetupInput() {
 *           Input.BindKey(EKeys::Escape, IE_Pressed, this, &APlayer::Quit);
 *           Input.BindKey(FInputChord(EModifierKey::Control, EKeys::S), IE_Pressed,
 *                         this, &APlayer::Save);
 *           Input.BindMouseButton(EKeys::LeftMouseButton, IE_Pressed, this, &APlayer::Click);
 *           Input.BindMouseMove(this, &APlayer::Look);
 *           Input.BindWindowEvent(EWindowEvent::Close, this, &APlayer::OnClose);
 *
 *           Input.AddAction("Jump", {EKeys::SpaceBar});
 *           Input.BindAction("Jump", IE_Pressed, this, &APlayer::Jump);
 *
 *           Input.AddAxis("MoveForward", {{EKeys::W, 1.f}, {EKeys::S, -1.f}});
 *           Input.BindAxis("MoveForward", this, &APlayer::MoveForward);   // every frame
 *
 *           Input.BindKey(EKeys::F1, IE_Pressed, [] { LOG_OUT("F1", false); });
 *       }
 *       void Quit(); void Save(); void Jump();
 *       void Click(int32_t x, int32_t y); void Look(int32_t x, int32_t y);
 *       void OnClose(uint64_t data); void MoveForward(float value);
 *   };
 *
 * BindKey matches modifiers exactly (Ctrl+S does not fire a plain S binding), a plain key of AddAction works with all of them.
 * Caps Lock is ignored by the dispatcher.
 */

#include <cstdint>
#include <cstddef>
#include <new>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>
#include <functional>
#include <type_traits>
#include <utility>
#include "Core/Core.h"

#ifndef INPUTS_API
    #define INPUTS_API BPP_CORE
#endif

#ifdef XBUTTON1
#undef XBUTTON1
#endif
#ifdef XBUTTON2
#undef XBUTTON2
#endif

// ============================================================================
//  Low level layer (layouts shared with event.asm, do not change)
// ============================================================================

/** Modifier and key-state bits; identical to the asm `modstate` bits. */
enum class InputFlags : uint8_t {
    NONE     = 0,
    KEY      = 1 << 0,
    SHIFT    = 1 << 1,
    CONTROL  = 1 << 2,
    ALT      = 1 << 3,
    CAPSLOCK = 1 << 4,
    KEY_UP   = 1 << 7,
};

constexpr InputFlags operator|(InputFlags lhs, InputFlags rhs) noexcept {
    return static_cast<InputFlags>(static_cast<uint8_t>(lhs) | static_cast<uint8_t>(rhs));
}
constexpr InputFlags operator&(InputFlags lhs, InputFlags rhs) noexcept {
    return static_cast<InputFlags>(static_cast<uint8_t>(lhs) & static_cast<uint8_t>(rhs));
}

/** Win32 virtual-key / mouse-button code (mouse buttons use VK_xBUTTON values). */
enum class InputValue : uint8_t {
    NONE = 0,
    LBUTTON = 1, RBUTTON = 2, MBUTTON = 4, XBUTTON1 = 5, XBUTTON2 = 6,
    BACK = 8, TAB = 9, RETURN = 13,
    SHIFT = 16, CONTROL = 17, MENU = 18, PAUSE = 19, CAPITAL = 20,
    ESC = 27, SPACE = 32,
    PRIOR = 33, NEXT = 34, END = 35, HOME = 36,
    LEFT = 37, UP = 38, RIGHT = 39, DOWN = 40,
    SNAPSHOT = 44, INSERT = 45, DEL = 46,
    K_0 = 48, K_1 = 49, K_2 = 50, K_3 = 51, K_4 = 52,
    K_5 = 53, K_6 = 54, K_7 = 55, K_8 = 56, K_9 = 57,
    A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71,
    H = 72, I = 73, J = 74, K = 75, L = 76, M = 77, N = 78,
    O = 79, P = 80, Q = 81, R = 82, S = 83, T = 84, U = 85,
    V = 86, W = 87, X = 88, Y = 89, Z = 90,
    NUMPAD0 = 96, NUMPAD1 = 97, NUMPAD2 = 98, NUMPAD3 = 99, NUMPAD4 = 100,
    NUMPAD5 = 101, NUMPAD6 = 102, NUMPAD7 = 103, NUMPAD8 = 104, NUMPAD9 = 105,
    F1 = 112, F2 = 113, F3 = 114, F4 = 115, F5 = 116, F6 = 117,
    F7 = 118, F8 = 119, F9 = 120, F10 = 121, F11 = 122, F12 = 123,
    OEM_1 = 186, OEM_PLUS = 187, OEM_COMMA = 188, OEM_MINUS = 189,
    OEM_PERIOD = 190, OEM_2 = 191, OEM_3 = 192, OEM_4 = 219,
    OEM_5 = 220, OEM_6 = 221, OEM_7 = 222,
    // Codes without a key in Windows: movement of the mouse for axes.
    MOUSE_X = 58, MOUSE_Y = 59, MOUSE_WHEEL = 60,
};

/** Keyboard binding key: flags (KEY/KEY_UP + modifiers) and virtual key. */
struct InputEvent {
    InputFlags flags = InputFlags::NONE;
    InputValue value = InputValue::NONE;

    bool operator==(const InputEvent& other) const {
        return flags == other.flags && value == other.value;
    }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUNC);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(FMouseFUNC, int32_t, int32_t);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(FWindowFUNC, uint64_t);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(FAxisFUNC, float);

/** Event type byte written by event.asm (index into its `types` jump table). */
enum EventType : uint8_t {
    Null = 0,
    KeyBoardDOWN = 1,
    KeyBoardUP = 2,
    MouseDOWN = 3,
    MouseUP = 4,
    MouseMove = 5,
    MouseWheel = 6,
    WindowClose = 16,
    WindowSize = 17,
    WindowEnterResize = 20,
    WindowExitResize = 21,
    WindowResize = 22,
};

/**
 * Ring element written by PushRing: type +0, code +4, data +8, Timestamp +16.
 *  KeyBoardDOWN/UP : data = virtual key (wParam & 0xFFFF)
 *  MouseDOWN/UP    : data = button | x << 16 | y << 32
 *  MouseMove       : data = x | y << 16
 *  WindowSize      : data = WM_SIZE wParam (SIZE_RESTORED, SIZE_MINIMIZED, ...)
 *  WindowResize    : data = left | top << 16 | right << 32 | bottom << 48,
 *                    code = WM_SIZING edge
 */
struct Eventpointer {
    EventType type = Null;
    uint32_t code = 0;
    uint64_t data = 0;
    uint64_t Timestamp = 0;
};

static_assert(offsetof(Eventpointer, code) == 4, "Invalid Eventpointer::code offset");
static_assert(offsetof(Eventpointer, data) == 8, "Invalid Eventpointer::data offset");
static_assert(offsetof(Eventpointer, Timestamp) == 16, "Invalid Eventpointer::Timestamp offset");
static_assert(sizeof(Eventpointer) == 24, "Eventpointer must remain 24 bytes");

/** Ring read by PushRing: Data +0, Capacity +8, Head +12, Tail +16. */
struct FEventRing {
    Eventpointer* Data;
    uint32_t Capacity;
    uint32_t Head;      // written by event.asm
    uint32_t Tail;      // written by DispatchPendingEvents
};

static_assert(offsetof(FEventRing, Capacity) == 8, "FEventRing::Capacity must be at +8");
static_assert(offsetof(FEventRing, Head) == 12, "FEventRing::Head must be at +12");
static_assert(offsetof(FEventRing, Tail) == 16, "FEventRing::Tail must be at +16");

/** A binding table whose only member is TArray; event.asm reads Data/ArrayNum. */
template<typename DelegateType>
class TBindingTable {
private:
    struct Entry {
        uint32_t Key;
        DelegateType* Func;
    };

    static_assert(sizeof(Entry) == 16 && offsetof(Entry, Func) == 8,
                  "NASM binding entries must remain 16 bytes");
    static_assert(sizeof(TArray<Entry>) == 16,
                  "NASM requires the x64 TArray layout");

    TArray<Entry> Entries;

    static uint32_t MakeKey(const InputEvent& event) {
        uint8_t flags = static_cast<uint8_t>(event.flags);
        constexpr uint8_t eventBits =
            static_cast<uint8_t>(InputFlags::KEY) |
            static_cast<uint8_t>(InputFlags::KEY_UP);
        if ((flags & eventBits) == 0) flags |= static_cast<uint8_t>(InputFlags::KEY);
        return (static_cast<uint32_t>(flags) << 8) |
               static_cast<uint32_t>(static_cast<uint8_t>(event.value));
    }

    int32_t FindIndex(uint32_t key) const {
        for (int32_t i = 0; i < Entries.num(); ++i) {
            if (Entries[i].Key == key) return i;
        }
        return -1;
    }

public:
    TBindingTable() = default;
    TBindingTable(const TBindingTable&) = delete;
    TBindingTable& operator=(const TBindingTable&) = delete;
    ~TBindingTable() { Empty(); }

    /** Returns the delegate for key, creating it when missing. */
    DelegateType* Add(uint32_t key) {
        if (DelegateType* existing = FindBinding(key)) return existing;
        DelegateType* func = new (std::nothrow) DelegateType();
        if (func == nullptr) return nullptr;
        if (!Entries.add(Entry{key, func})) {
            delete func;
            return nullptr;
        }
        return func;
    }
    DelegateType* Add(const InputEvent& event) { return Add(MakeKey(event)); }

    DelegateType* FindBinding(uint32_t key) const {
        const int32_t index = FindIndex(key);
        return index == -1 ? nullptr : Entries[index].Func;
    }
    DelegateType* FindBinding(const InputEvent& event) const {
        return FindBinding(MakeKey(event));
    }

    void Remove(uint32_t key) {
        const int32_t index = FindIndex(key);
        if (index == -1) return;
        delete Entries[index].Func;
        Entries.removeatswap(index);
    }
    void Remove(const InputEvent& event) { Remove(MakeKey(event)); }

    void Empty() {
        for (int32_t i = 0; i < Entries.num(); ++i) delete Entries[i].Func;
        Entries.empty();
    }

    int32_t Num() const { return Entries.num(); }
};

/** Keyboard, mouse and window tables at +0, +16 and +32 (read by event.asm). */
class KeyMapfinder {
public:
    TBindingTable<FUNC> Keyboard;      // key = flags << 8 | vk
    TBindingTable<FMouseFUNC> Mouse;   // key = EventType << 16 | button
    TBindingTable<FWindowFUNC> Window; // key = EventType

    KeyMapfinder() = default;
    KeyMapfinder(const KeyMapfinder&) = delete;
    KeyMapfinder& operator=(const KeyMapfinder&) = delete;
    ~KeyMapfinder() { Empty(); }

    static uint32_t MouseKey(EventType type, uint16_t button = 0) {
        return (static_cast<uint32_t>(type) << 16) | button;
    }

    void Empty() { Keyboard.Empty(); Mouse.Empty(); Window.Empty(); }
};

static_assert(sizeof(TBindingTable<FUNC>) == 16, "Unexpected binding table size");
static_assert(offsetof(KeyMapfinder, Keyboard) == 0, "Keyboard table must be at +0");
static_assert(offsetof(KeyMapfinder, Mouse) == 16, "Mouse table must be at +16");
static_assert(offsetof(KeyMapfinder, Window) == 32, "Window table must be at +32");

extern "C" {
    extern INPUTS_API KeyMapfinder EventBindings;
    extern INPUTS_API uint8_t windowshuldclose;
    extern INPUTS_API uint8_t minimalized;
    extern INPUTS_API uint8_t boundssize;

    // event.asm
    INPUTS_API uint32_t DefultEvent(const Eventpointer* event, KeyMapfinder* map);
    INPUTS_API void TranslateEvent(Eventpointer& event);

    // Called by event.asm for a matched binding.
    INPUTS_API void BroadcastFunc(FUNC* func);
    INPUTS_API void BroadcastMouseFunc(FMouseFUNC* func, int32_t x, int32_t y);
    INPUTS_API void BroadcastWindowFunc(FWindowFUNC* func, uint64_t data);
}

// ============================================================================
//  Hierarchical 4-Quadrant UI Hit-Test Tree (shared directly with event.asm)
// ============================================================================

enum class EUiHitKind : uint8_t {
    Panel  = 0, ///< Pruning container panel (holds interactive descendants).
    Widget = 1, ///< Interactive leaf/control (Button, CheckBox, Slider, etc.).
};

namespace EUiHitFlags {
    constexpr uint8_t None       = 0;
    constexpr uint8_t Enabled    = 1 << 0;
    constexpr uint8_t LeftClick  = 1 << 1;
    constexpr uint8_t RightClick = 1 << 2;
    constexpr uint8_t Hover      = 1 << 3;
}

/**
 * 32-byte cache-aligned node read directly by HitTestUiTree in event.asm.
 * Only panels with interactive descendants and interactive widgets are stored
 * (never empty/decorative elements).
 */
struct alignas(8) FUiHitNode {
    int16_t  Left = 0;         // +0
    int16_t  Top = 0;          // +2
    int16_t  Right = 0;        // +4
    int16_t  Bottom = 0;       // +6
    uint8_t  QuadMask = 0;     // +8  bit 0=TL, 1=TR, 2=BL, 3=BR
    uint8_t  Kind = 0;         // +9  0=Panel, 1=Interactive Widget
    uint8_t  Flags = 0;        // +10 EUiHitFlags bitmask
    uint8_t  Reserved = 0;     // +11
    int16_t  FirstChild = -1;  // +12 index of first child (-1 if none)
    int16_t  NextSibling = -1; // +14 index of next sibling (-1 if none)
    void*    Target = nullptr; // +16 optional BPP::Widget* / user pointer
    uint32_t ZOrder = 0;       // +24 higher ZOrder wins on overlap
    uint32_t CallbackIdx = 0xFFFFFFFFu; // +28 index into C++ callback table
};

static_assert(sizeof(FUiHitNode) == 32, "FUiHitNode must remain 32 bytes for event.asm");
static_assert(offsetof(FUiHitNode, QuadMask) == 8, "Invalid QuadMask offset");
static_assert(offsetof(FUiHitNode, FirstChild) == 12, "Invalid FirstChild offset");
static_assert(offsetof(FUiHitNode, Target) == 16, "Invalid Target offset");
static_assert(offsetof(FUiHitNode, ZOrder) == 24, "Invalid ZOrder offset");

/** Global 32-byte header read by HitTestUiTree in event.asm. */
struct alignas(8) FUiHitTree {
    FUiHitNode* Nodes = nullptr; // +0
    uint32_t    NodeCount = 0;   // +8
    int16_t     HalfWidth = 0;   // +12 windowWidth / 2
    int16_t     HalfHeight = 0;  // +14 windowHeight / 2
    int16_t     RootHead = -1;   // +16 index of first root node (-1 if empty)
    uint16_t    Pad0 = 0;        // +18
    uint32_t    Pad1 = 0;        // +20
    uint64_t    Pad2 = 0;        // +24
};

static_assert(sizeof(FUiHitTree) == 32, "FUiHitTree must remain 32 bytes for event.asm");
static_assert(offsetof(FUiHitTree, NodeCount) == 8, "Invalid NodeCount offset");
static_assert(offsetof(FUiHitTree, HalfWidth) == 12, "Invalid HalfWidth offset");
static_assert(offsetof(FUiHitTree, RootHead) == 16, "Invalid RootHead offset");

extern "C" {
    extern INPUTS_API FUiHitTree UiHitTree;

    /** Implemented in event.asm: 4-quadrant + Parent->Child AABB hit test. */
    INPUTS_API FUiHitNode* HitTestUiTree(int32_t x, int32_t y, uint8_t requiredFlag);

    /** Called by event.asm inside DefultEvent when HitTestUiTree matches a widget.
     *  Returns 1 if the UI consumed the mouse event, 0 otherwise. */
    INPUTS_API uint32_t DispatchUiHit(FUiHitNode* hit, uint32_t eventType,
                                      uint32_t button, int32_t x, int32_t y);
}

/** Callback signature invoked by DispatchUiHit for interactive UI widgets.
 *  Return true to consume the click (blocks click-through to canvas/world). */
using FUiHitCallback = std::function<bool(uint32_t eventType, uint32_t button, int32_t x, int32_t y)>;

/**
 * Builds and publishes a pruned 4-quadrant hierarchical FUiHitTree for DefultEvent.
 * Empty panels (panels with no interactive descendants) are automatically omitted.
 */
class INPUTS_API FUiHitTreeBuilder {
public:
    void Reset(uint32_t windowWidth, uint32_t windowHeight);

    /** Adds a pruning container panel (omitted on Commit if no interactive child is added). */
    int16_t AddPanel(int16_t parentIdx, int16_t left, int16_t top,
                     int16_t right, int16_t bottom, uint32_t zOrder = 0);

    /** Adds an interactive widget (e.g. Button, invisible right-click Button, CheckBox). */
    int16_t AddWidget(int16_t parentIdx, int16_t left, int16_t top,
                      int16_t right, int16_t bottom, uint32_t zOrder,
                      uint8_t flags, void* target, FUiHitCallback callback);

    /** Prunes empty panels, computes 4-quadrant masks, and publishes UiHitTree to event.asm. */
    void Commit();

    /** Clears the published UiHitTree so DefultEvent skips UI hit-testing. */
    static void ClearPublishedTree();

private:
    struct PendingNode {
        int16_t ParentIdx = -1;
        FUiHitNode Node{};
        bool HasInteractive = false;
    };

    uint32_t WindowW = 0;
    uint32_t WindowH = 0;
    std::vector<PendingNode> Pending;
    std::vector<FUiHitCallback> Callbacks;
};

/** Pops every queued event and dispatches it; called by NwxPollEvents. */
INPUTS_API void DispatchPendingEvents();

namespace BPP {
    namespace inputs {
        /** Resets the input state; called by NwxCreateWindow. */
        INPUTS_API void InitInput();
    }
}

// ============================================================================
//  Unreal-style layer
// ============================================================================

/** A keyboard key or mouse button (like Unreal's FKey). */
struct FKey {
    InputValue Value = InputValue::NONE;

    constexpr FKey() = default;
    constexpr FKey(InputValue InValue) : Value(InValue) {}

    constexpr uint8_t GetCode() const { return static_cast<uint8_t>(Value); }
    constexpr bool IsValid() const { return Value != InputValue::NONE; }
    constexpr bool IsMouseButton() const {
        return Value == InputValue::LBUTTON || Value == InputValue::RBUTTON ||
               Value == InputValue::MBUTTON || Value == InputValue::XBUTTON1 ||
               Value == InputValue::XBUTTON2;
    }
    constexpr bool IsModifierKey() const {
        return Value == InputValue::SHIFT || Value == InputValue::CONTROL ||
               Value == InputValue::MENU;
    }
    constexpr bool operator==(FKey Other) const { return Value == Other.Value; }
    constexpr bool operator!=(FKey Other) const { return Value != Other.Value; }
};

namespace EKeys {
    inline constexpr FKey Invalid{InputValue::NONE};

    inline constexpr FKey LeftMouseButton{InputValue::LBUTTON};
    inline constexpr FKey RightMouseButton{InputValue::RBUTTON};
    inline constexpr FKey MiddleMouseButton{InputValue::MBUTTON};
    inline constexpr FKey ThumbMouseButton{InputValue::XBUTTON1};
    inline constexpr FKey ThumbMouseButton2{InputValue::XBUTTON2};

    inline constexpr FKey BackSpace{InputValue::BACK};
    inline constexpr FKey Tab{InputValue::TAB};
    inline constexpr FKey Enter{InputValue::RETURN};
    inline constexpr FKey Shift{InputValue::SHIFT};
    inline constexpr FKey Control{InputValue::CONTROL};
    inline constexpr FKey Alt{InputValue::MENU};
    inline constexpr FKey Pause{InputValue::PAUSE};
    inline constexpr FKey CapsLock{InputValue::CAPITAL};
    inline constexpr FKey Escape{InputValue::ESC};
    inline constexpr FKey SpaceBar{InputValue::SPACE};
    inline constexpr FKey PageUp{InputValue::PRIOR};
    inline constexpr FKey PageDown{InputValue::NEXT};
    inline constexpr FKey End{InputValue::END};
    inline constexpr FKey Home{InputValue::HOME};
    inline constexpr FKey Left{InputValue::LEFT};
    inline constexpr FKey Up{InputValue::UP};
    inline constexpr FKey Right{InputValue::RIGHT};
    inline constexpr FKey Down{InputValue::DOWN};
    inline constexpr FKey PrintScreen{InputValue::SNAPSHOT};
    inline constexpr FKey Insert{InputValue::INSERT};
    inline constexpr FKey Delete{InputValue::DEL};

    inline constexpr FKey Zero{InputValue::K_0};
    inline constexpr FKey One{InputValue::K_1};
    inline constexpr FKey Two{InputValue::K_2};
    inline constexpr FKey Three{InputValue::K_3};
    inline constexpr FKey Four{InputValue::K_4};
    inline constexpr FKey Five{InputValue::K_5};
    inline constexpr FKey Six{InputValue::K_6};
    inline constexpr FKey Seven{InputValue::K_7};
    inline constexpr FKey Eight{InputValue::K_8};
    inline constexpr FKey Nine{InputValue::K_9};

    inline constexpr FKey A{InputValue::A}; inline constexpr FKey B{InputValue::B};
    inline constexpr FKey C{InputValue::C}; inline constexpr FKey D{InputValue::D};
    inline constexpr FKey E{InputValue::E}; inline constexpr FKey F{InputValue::F};
    inline constexpr FKey G{InputValue::G}; inline constexpr FKey H{InputValue::H};
    inline constexpr FKey I{InputValue::I}; inline constexpr FKey J{InputValue::J};
    inline constexpr FKey K{InputValue::K}; inline constexpr FKey L{InputValue::L};
    inline constexpr FKey M{InputValue::M}; inline constexpr FKey N{InputValue::N};
    inline constexpr FKey O{InputValue::O}; inline constexpr FKey P{InputValue::P};
    inline constexpr FKey Q{InputValue::Q}; inline constexpr FKey R{InputValue::R};
    inline constexpr FKey S{InputValue::S}; inline constexpr FKey T{InputValue::T};
    inline constexpr FKey U{InputValue::U}; inline constexpr FKey V{InputValue::V};
    inline constexpr FKey W{InputValue::W}; inline constexpr FKey X{InputValue::X};
    inline constexpr FKey Y{InputValue::Y}; inline constexpr FKey Z{InputValue::Z};

    inline constexpr FKey NumPadZero{InputValue::NUMPAD0};
    inline constexpr FKey NumPadOne{InputValue::NUMPAD1};
    inline constexpr FKey NumPadTwo{InputValue::NUMPAD2};
    inline constexpr FKey NumPadThree{InputValue::NUMPAD3};
    inline constexpr FKey NumPadFour{InputValue::NUMPAD4};
    inline constexpr FKey NumPadFive{InputValue::NUMPAD5};
    inline constexpr FKey NumPadSix{InputValue::NUMPAD6};
    inline constexpr FKey NumPadSeven{InputValue::NUMPAD7};
    inline constexpr FKey NumPadEight{InputValue::NUMPAD8};
    inline constexpr FKey NumPadNine{InputValue::NUMPAD9};

    inline constexpr FKey F1{InputValue::F1};   inline constexpr FKey F2{InputValue::F2};
    inline constexpr FKey F3{InputValue::F3};   inline constexpr FKey F4{InputValue::F4};
    inline constexpr FKey F5{InputValue::F5};   inline constexpr FKey F6{InputValue::F6};
    inline constexpr FKey F7{InputValue::F7};   inline constexpr FKey F8{InputValue::F8};
    inline constexpr FKey F9{InputValue::F9};   inline constexpr FKey F10{InputValue::F10};
    inline constexpr FKey F11{InputValue::F11}; inline constexpr FKey F12{InputValue::F12};

    inline constexpr FKey Semicolon{InputValue::OEM_1};
    inline constexpr FKey Equals{InputValue::OEM_PLUS};
    inline constexpr FKey Comma{InputValue::OEM_COMMA};
    inline constexpr FKey Hyphen{InputValue::OEM_MINUS};
    inline constexpr FKey Period{InputValue::OEM_PERIOD};
    inline constexpr FKey Slash{InputValue::OEM_2};
    inline constexpr FKey Tilde{InputValue::OEM_3};
    inline constexpr FKey LeftBracket{InputValue::OEM_4};
    inline constexpr FKey Backslash{InputValue::OEM_5};
    inline constexpr FKey RightBracket{InputValue::OEM_6};
    inline constexpr FKey Apostrophe{InputValue::OEM_7};

    /** Movement of the mouse, only for axes. These keys are never down. */
    inline constexpr FKey MouseX{InputValue::MOUSE_X};
    inline constexpr FKey MouseY{InputValue::MOUSE_Y};
    inline constexpr FKey MouseWheelAxis{InputValue::MOUSE_WHEEL};
}

/** Pressed / released, like Unreal's EInputEvent. */
enum EInputEvent : uint8_t {
    IE_Pressed = 0,
    IE_Released = 1,
};

namespace EModifierKey {
    enum Type : uint32_t {
        None    = 0,
        Shift   = 1 << 0,
        Control = 1 << 1,
        Alt     = 1 << 2,
    };
}

/** Key plus required modifiers (like Unreal's FInputChord). */
struct FInputChord {
    FKey Key;
    bool bShift = false;
    bool bCtrl = false;
    bool bAlt = false;

    constexpr FInputChord() = default;
    constexpr FInputChord(FKey InKey, bool InShift = false, bool InCtrl = false, bool InAlt = false)
        : Key(InKey), bShift(InShift), bCtrl(InCtrl), bAlt(InAlt) {}
    constexpr FInputChord(uint32_t Modifiers, FKey InKey)
        : Key(InKey),
          bShift((Modifiers & EModifierKey::Shift) != 0),
          bCtrl((Modifiers & EModifierKey::Control) != 0),
          bAlt((Modifiers & EModifierKey::Alt) != 0) {}

    constexpr bool operator==(const FInputChord& O) const {
        return Key == O.Key && bShift == O.bShift && bCtrl == O.bCtrl && bAlt == O.bAlt;
    }
};

/** Window events that can be bound; values equal EventType. */
enum class EWindowEvent : uint8_t {
    Close       = WindowClose,        // WM_CLOSE    (data = 0)
    Size        = WindowSize,         // WM_SIZE     (data = SIZE_* flag)
    EnterResize = WindowEnterResize,  // WM_ENTERSIZEMOVE
    ExitResize  = WindowExitResize,   // WM_EXITSIZEMOVE
    Resizing    = WindowResize,       // WM_SIZING   (data = packed rect, see DecodeResizeRect)
};

struct FWindowRect {
    int16_t Left = 0, Top = 0, Right = 0, Bottom = 0;
};

/** Unpacks the rectangle stored by event.asm for EWindowEvent::Resizing. */
inline FWindowRect DecodeResizeRect(uint64_t Data) {
    FWindowRect R;
    R.Left   = static_cast<int16_t>(Data & 0xFFFFu);
    R.Top    = static_cast<int16_t>((Data >> 16) & 0xFFFFu);
    R.Right  = static_cast<int16_t>((Data >> 32) & 0xFFFFu);
    R.Bottom = static_cast<int16_t>((Data >> 48) & 0xFFFFu);
    return R;
}

/** Identifies one binding created by an FInputComponent; 0 = invalid. */
struct FInputBindingHandle {
    uint32_t Id = 0;
    bool IsValid() const { return Id != 0; }
};

class FInputBinding; // implementation detail (Events.cpp)

/**
 * Owns a set of bindings, like Unreal's UInputComponent. All bindings are
 * removed when the component is destroyed, so binding `this` is safe as long
 * as the component is a member of the bound object.
 */
class INPUTS_API FInputComponent {
public:
    FInputComponent();
    ~FInputComponent();
    FInputComponent(const FInputComponent&) = delete;
    FInputComponent& operator=(const FInputComponent&) = delete;

    // ---- keys (keyboard or mouse button), callback: void() or void(int32 x, int32 y)
    template<typename UserClass, typename MethodPtr>
    FInputBindingHandle BindKey(const FInputChord& Chord, EInputEvent Event,
                                UserClass* Object, MethodPtr Method) {
        if constexpr (std::is_invocable_v<MethodPtr, UserClass*, int32_t, int32_t>) {
            return BindKeyWithMouseImpl(Chord, Event, Object,
                [Object, Method](int32_t X, int32_t Y) { (Object->*Method)(X, Y); });
        } else {
            return BindKeyImpl(Chord, Event, Object, [Object, Method] { (Object->*Method)(); });
        }
    }
    template<typename FuncType>
    FInputBindingHandle BindKey(const FInputChord& Chord, EInputEvent Event, FuncType&& Func) {
        if constexpr (std::is_invocable_v<FuncType, int32_t, int32_t>) {
            return BindKeyWithMouseImpl(Chord, Event, nullptr,
                std::function<void(int32_t, int32_t)>(std::forward<FuncType>(Func)));
        } else {
            return BindKeyImpl(Chord, Event, nullptr,
                std::function<void()>(std::forward<FuncType>(Func)));
        }
    }

    // ---- mouse buttons with cursor position, callback: void(int32 x, int32 y) -
    template<typename UserClass, typename MethodPtr>
    FInputBindingHandle BindMouseButton(FKey Button, EInputEvent Event,
                                        UserClass* Object, MethodPtr Method) {
        return BindMouseButtonImpl(Button, Event, Object,
            [Object, Method](int32_t X, int32_t Y) { (Object->*Method)(X, Y); });
    }
    FInputBindingHandle BindMouseButton(FKey Button, EInputEvent Event,
                                        std::function<void(int32_t, int32_t)> Func) {
        return BindMouseButtonImpl(Button, Event, nullptr, std::move(Func));
    }

    // ---- mouse movement, callback: void(int32 x, int32 y) ---------------------
    template<typename UserClass, typename MethodPtr>
    FInputBindingHandle BindMouseMove(UserClass* Object, MethodPtr Method) {
        return BindMouseMoveImpl(Object,
            [Object, Method](int32_t X, int32_t Y) { (Object->*Method)(X, Y); });
    }
    FInputBindingHandle BindMouseMove(std::function<void(int32_t, int32_t)> Func) {
        return BindMouseMoveImpl(nullptr, std::move(Func));
    }

    // ---- mouse wheel, callback: void(int32 delta) -----------------------------
    template<typename UserClass, typename MethodPtr>
    FInputBindingHandle BindMouseWheel(UserClass* Object, MethodPtr Method) {
        return BindMouseWheelImpl(Object,
            [Object, Method](int32_t Delta) { (Object->*Method)(Delta); });
    }
    FInputBindingHandle BindMouseWheel(std::function<void(int32_t)> Func) {
        return BindMouseWheelImpl(nullptr, std::move(Func));
    }

    // ---- window events, callback: void(uint64 data) ---------------------------
    template<typename UserClass, typename MethodPtr>
    FInputBindingHandle BindWindowEvent(EWindowEvent Event, UserClass* Object, MethodPtr Method) {
        return BindWindowEventImpl(Event, Object,
            [Object, Method](uint64_t Data) { (Object->*Method)(Data); });
    }
    FInputBindingHandle BindWindowEvent(EWindowEvent Event, std::function<void(uint64_t)> Func) {
        return BindWindowEventImpl(Event, nullptr, std::move(Func));
    }

    // ---- keys of names for BindAction and BindAxis, shared by the whole game ------
    /** Gives an action exactly these keys. A key without modifiers also works while Shift, Ctrl or Alt is held. */
    void AddAction(const std::string& Name, std::initializer_list<FInputChord> Keys);
    /** Gives an axis exactly these keys with their values, also EKeys::MouseX, MouseY and MouseWheelAxis. */
    void AddAxis(const std::string& Name, std::initializer_list<std::pair<FKey, float>> Keys);

    // ---- named actions (see AddAction), void() or void(int32 x, int32 y)
    template<typename UserClass, typename MethodPtr>
    FInputBindingHandle BindAction(const std::string& ActionName, EInputEvent Event,
                                   UserClass* Object, MethodPtr Method) {
        if constexpr (std::is_invocable_v<MethodPtr, UserClass*, int32_t, int32_t>) {
            return BindActionWithMouseImpl(ActionName, Event, Object,
                [Object, Method](int32_t X, int32_t Y) { (Object->*Method)(X, Y); });
        } else {
            return BindActionImpl(ActionName, Event, Object, [Object, Method] { (Object->*Method)(); });
        }
    }
    template<typename FuncType>
    FInputBindingHandle BindAction(const std::string& ActionName, EInputEvent Event,
                                   FuncType&& Func) {
        if constexpr (std::is_invocable_v<FuncType, int32_t, int32_t>) {
            return BindActionWithMouseImpl(ActionName, Event, nullptr,
                std::function<void(int32_t, int32_t)>(std::forward<FuncType>(Func)));
        } else {
            return BindActionImpl(ActionName, Event, nullptr,
                std::function<void()>(std::forward<FuncType>(Func)));
        }
    }

    // ---- named axes (see AddAxis), void(float) every frame
    template<typename UserClass, typename MethodPtr>
    FInputBindingHandle BindAxis(const std::string& AxisName, UserClass* Object, MethodPtr Method) {
        return BindAxisImpl(AxisName, Object, [Object, Method](float Value) { (Object->*Method)(Value); });
    }
    FInputBindingHandle BindAxis(const std::string& AxisName, std::function<void(float)> Func) {
        return BindAxisImpl(AxisName, nullptr, std::move(Func));
    }

    /** Removes one binding. Safe to call from inside a callback. */
    bool RemoveBinding(FInputBindingHandle Handle);
    /** Removes every binding whose callback targets Object (like RemoveAll(this)). */
    void RemoveAll(const void* Object);
    /** Removes every binding owned by this component. */
    void ClearBindings();
    int32_t GetNumBindings() const;
    /** False keeps all bindings but calls none of them, for example while a game is paused. */
    bool bEnabled = true;

private:
    FInputBindingHandle BindKeyImpl(const FInputChord& Chord, EInputEvent Event,
                                    const void* Object, std::function<void()> Func);
    FInputBindingHandle BindKeyWithMouseImpl(const FInputChord& Chord, EInputEvent Event,
                                             const void* Object,
                                             std::function<void(int32_t, int32_t)> Func);
    FInputBindingHandle BindMouseButtonImpl(FKey Button, EInputEvent Event, const void* Object,
                                            std::function<void(int32_t, int32_t)> Func);
    FInputBindingHandle BindMouseMoveImpl(const void* Object,
                                          std::function<void(int32_t, int32_t)> Func);
    FInputBindingHandle BindMouseWheelImpl(const void* Object,
                                           std::function<void(int32_t)> Func);
    FInputBindingHandle BindWindowEventImpl(EWindowEvent Event, const void* Object,
                                            std::function<void(uint64_t)> Func);
    FInputBindingHandle BindActionImpl(const std::string& ActionName, EInputEvent Event,
                                       const void* Object, std::function<void()> Func);
    FInputBindingHandle BindActionWithMouseImpl(const std::string& ActionName, EInputEvent Event,
                                                const void* Object,
                                                std::function<void(int32_t, int32_t)> Func);
    FInputBindingHandle BindAxisImpl(const std::string& AxisName, const void* Object,
                                     std::function<void(float)> Func);
    FInputBindingHandle Register(std::unique_ptr<FInputBinding> Binding);

    std::vector<std::unique_ptr<FInputBinding>> Bindings;
};

/** Project-wide action / axis mappings (like Unreal's UInputSettings). */
class INPUTS_API FInputSettings {
public:
    /** Maps a key/chord to an action; IE_Pressed and IE_Released both fire. */
    static void AddActionMapping(const std::string& ActionName, const FInputChord& Chord);
    static void RemoveActionMapping(const std::string& ActionName, const FInputChord& Chord);
    static void ClearActionMapping(const std::string& ActionName);
    /** Maps a key to an axis; the axis value is the sum of Scale for held keys. */
    static void AddAxisMapping(const std::string& AxisName, FKey Key, float Scale = 1.0f);
    static void RemoveAxisMapping(const std::string& AxisName, FKey Key);
    static void ClearAxisMapping(const std::string& AxisName);
    static void ClearMappings();
    /** Adds a value that comes from no key, such as mouse movement, to an axis. It stays until it is set again. */
    static void SetAnalogValue(const std::string& AxisName, float Value);
    /** Movement of a key such as EKeys::MouseX. Every axis with this key adds it times its scale. It stays until it is set again. */
    static void SetKeyValue(FKey Key, float Value);
};

// ---- input state queries (valid after NwxPollEvents) ---------------------------
INPUTS_API bool IsInputKeyDown(FKey Key);
/** True when the key went down during the last NwxPollEvents. */
INPUTS_API bool WasInputKeyJustPressed(FKey Key);
/** True when the key went up during the last NwxPollEvents. */
INPUTS_API bool WasInputKeyJustReleased(FKey Key);
struct FMousePosition { int32_t x, y; };
/** @brief Return client coordinates from the last mouse event on this input thread. */
INPUTS_API FMousePosition GetMousePosition();
INPUTS_API float GetInputAxisValue(const std::string& AxisName);
/** Sets windowshuldclose; the default action for an unbound EWindowEvent::Close. */
INPUTS_API void RequestExit();

// ============================================================================
//  16-bit event flags (bind events to free bits, test with `flags == Event::X`)
// ============================================================================

enum class EEventTagKind : uint8_t {
    None = 0,
    Key,
    MouseButton,
    MouseMove,
    Window,
    Action,
};

/** Identifies an event that can be bound to a bit in FEventFlags. */
struct FEventTag {
    EEventTagKind Kind = EEventTagKind::None;
    FInputChord Chord{};
    EInputEvent InputEvent = IE_Pressed;
    EWindowEvent WindowEvent = EWindowEvent::Close;
    std::string ActionName;

    FEventTag() = default;
    FEventTag(EWindowEvent Ev)
        : Kind(EEventTagKind::Window), WindowEvent(Ev) {}
    FEventTag(FKey Key, EInputEvent Ev = IE_Pressed)
        : Kind(Key.IsMouseButton() ? EEventTagKind::MouseButton : EEventTagKind::Key),
          Chord(Key), InputEvent(Ev) {}
    FEventTag(const FInputChord& InChord, EInputEvent Ev = IE_Pressed)
        : Kind(InChord.Key.IsMouseButton() ? EEventTagKind::MouseButton : EEventTagKind::Key),
          Chord(InChord), InputEvent(Ev) {}

    static FEventTag MakeWindow(EWindowEvent Ev) {
        return FEventTag(Ev);
    }
    static FEventTag MakeKey(const FInputChord& InChord, EInputEvent Ev = IE_Pressed) {
        FEventTag T;
        T.Kind = EEventTagKind::Key;
        T.Chord = InChord;
        T.InputEvent = Ev;
        return T;
    }
    static FEventTag MakeMouseButton(FKey Button, EInputEvent Ev = IE_Pressed) {
        FEventTag T;
        T.Kind = EEventTagKind::MouseButton;
        T.Chord = FInputChord(Button);
        T.InputEvent = Ev;
        return T;
    }
    static FEventTag MakeMouseMove() {
        FEventTag T;
        T.Kind = EEventTagKind::MouseMove;
        return T;
    }
    static FEventTag MakeAction(const std::string& Name, EInputEvent Ev = IE_Pressed) {
        FEventTag T;
        T.Kind = EEventTagKind::Action;
        T.InputEvent = Ev;
        T.ActionName = Name;
        return T;
    }

    bool operator==(const FEventTag& O) const {
        if (Kind != O.Kind) return false;
        switch (Kind) {
            case EEventTagKind::Key:
                return Chord == O.Chord && InputEvent == O.InputEvent;
            case EEventTagKind::MouseButton:
                return Chord.Key == O.Chord.Key && InputEvent == O.InputEvent;
            case EEventTagKind::MouseMove:
                return true;
            case EEventTagKind::Window:
                return WindowEvent == O.WindowEvent;
            case EEventTagKind::Action:
                return InputEvent == O.InputEvent && ActionName == O.ActionName;
            default:
                return true;
        }
    }
    bool operator!=(const FEventTag& O) const { return !(*this == O); }
};

/** Predefined event tags for use with FEventFlags (`obj.flags == Event::WindowClose`). */
namespace Event {
    inline const FEventTag WindowClose       = FEventTag::MakeWindow(EWindowEvent::Close);
    inline const FEventTag WindowSize        = FEventTag::MakeWindow(EWindowEvent::Size);
    inline const FEventTag WindowEnterResize = FEventTag::MakeWindow(EWindowEvent::EnterResize);
    inline const FEventTag WindowExitResize  = FEventTag::MakeWindow(EWindowEvent::ExitResize);
    inline const FEventTag WindowResize      = FEventTag::MakeWindow(EWindowEvent::Resizing);

    inline const FEventTag MouseMove       = FEventTag::MakeMouseMove();
    inline const FEventTag MouseLeftDown   = FEventTag::MakeMouseButton(EKeys::LeftMouseButton, IE_Pressed);
    inline const FEventTag MouseLeftUp     = FEventTag::MakeMouseButton(EKeys::LeftMouseButton, IE_Released);
    inline const FEventTag MouseRightDown  = FEventTag::MakeMouseButton(EKeys::RightMouseButton, IE_Pressed);
    inline const FEventTag MouseRightUp    = FEventTag::MakeMouseButton(EKeys::RightMouseButton, IE_Released);
    inline const FEventTag MouseMiddleDown = FEventTag::MakeMouseButton(EKeys::MiddleMouseButton, IE_Pressed);
    inline const FEventTag MouseMiddleUp   = FEventTag::MakeMouseButton(EKeys::MiddleMouseButton, IE_Released);

    inline FEventTag KeyDown(const FInputChord& Chord) { return FEventTag::MakeKey(Chord, IE_Pressed); }
    inline FEventTag KeyUp(const FInputChord& Chord)   { return FEventTag::MakeKey(Chord, IE_Released); }
    inline FEventTag MouseDown(FKey Button)            { return FEventTag::MakeMouseButton(Button, IE_Pressed); }
    inline FEventTag MouseUp(FKey Button)              { return FEventTag::MakeMouseButton(Button, IE_Released); }
    inline FEventTag Action(const std::string& Name, EInputEvent Ev = IE_Pressed) {
        return FEventTag::MakeAction(Name, Ev);
    }
}

/**
 * 16-bit event flag container usable standalone or as a class member.
 *
 *   FEventFlags Flags;
 *   Flags.Bind(Event::WindowClose);
 *   Flags.Bind(Event::KeyDown(EKeys::Escape));
 *   while (Flags != Event::WindowClose && Flags != Event::KeyDown(EKeys::Escape)) {
 *       NwxPollEvents();
 *   }
 *
 * Each Bind() allocates a free bit (0..15) from UsedMask and registers a binding
 * in EventBindings so DefultEvent sets that bit to 1 when the event arrives.
 */
class INPUTS_API FEventFlags {
public:
    static constexpr uint8_t MaxBits = 16;
    static constexpr int8_t InvalidBit = -1;

    FEventFlags() = default;
    ~FEventFlags();
    FEventFlags(const FEventFlags&) = delete;
    FEventFlags& operator=(const FEventFlags&) = delete;

    /** Binds an event to the first free bit (0..15). Returns bit index or -1 if full/invalid. */
    int8_t Bind(const FEventTag& Tag);
    /** Binds an event to a specific bit (0..15) if that bit is free. */
    bool BindBit(uint8_t Bit, const FEventTag& Tag);

    /** Unbinds an event and frees its bit in UsedMask. */
    bool Unbind(const FEventTag& Tag);
    /** Unbinds all events and resets both Bits and UsedMask to 0. */
    void UnbindAll();

    /** Returns true if the event is bound and its bit is currently 1. */
    bool IsSet(const FEventTag& Tag) const;
    /** Returns true if the event is bound and its bit is 1, then clears that bit to 0. */
    bool Consume(const FEventTag& Tag);
    /** Manually sets (or clears) the bit of a bound event. Returns false if not bound. */
    bool Set(const FEventTag& Tag, bool Value = true);
    /** Resets the bit of the bound event to 0 (keeps the binding active). */
    void Clear(const FEventTag& Tag);
    /** Resets all 16 flag bits to 0 (keeps all bindings active). */
    void ClearAll() { Bits = 0; }

    bool operator==(const FEventTag& Tag) const { return IsSet(Tag); }
    bool operator!=(const FEventTag& Tag) const { return !IsSet(Tag); }
    FEventFlags& operator|=(const FEventTag& Tag) { Set(Tag, true); return *this; }

    /** Returns the bit index (0..15) assigned to Tag, or -1 if not bound. */
    int8_t GetBitIndex(const FEventTag& Tag) const;
    bool GetBit(uint8_t Bit) const { return Bit < MaxBits && (Bits & static_cast<uint16_t>(1u << Bit)) != 0; }
    void SetBit(uint8_t Bit, bool Value = true) {
        if (Bit >= MaxBits) return;
        const uint16_t Mask = static_cast<uint16_t>(1u << Bit);
        if (Value) Bits |= Mask;
        else Bits &= static_cast<uint16_t>(~Mask);
    }
    void ClearBit(uint8_t Bit) { if (Bit < MaxBits) Bits &= static_cast<uint16_t>(~(1u << Bit)); }

    uint16_t GetBits() const { return Bits; }
    uint16_t GetUsedMask() const { return UsedMask; }

private:
    int8_t FindFreeBit() const;
    bool AttachToBit(uint8_t Bit, const FEventTag& Tag);

    uint16_t Bits = 0;        // 16 event flag bits
    uint16_t UsedMask = 0;    // 16 allocation bits tracking which flag bits are in use
    FEventTag Slots[MaxBits]{};
    FInputBindingHandle Handles[MaxBits]{};
    FInputComponent Input;
};
