#pragma once

#include <cstdint>
#include <cstddef>
#include <new>
#include <type_traits>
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

/** Modifier and key-state bits shared by the legacy and event APIs. */
enum class InputFlags : uint8_t {
    NONE = 0,
    KEY = 1 << 0,
    SHIFT = 1 << 1,
    CONTROL = 1 << 2,
    ALT = 1 << 3,
    CAPSLOCK = 1 << 4,
    KEY_UP = 1 << 7,

    SHIFT_CONTROL = (1 << 1) | (1 << 2),
    SHIFT_ALT = (1 << 1) | (1 << 3),
    CONTROL_ALT = (1 << 2) | (1 << 3),
    SHIFT_CONTROL_ALT = (1 << 1) | (1 << 2) | (1 << 3),
    CAPSLOCK_SHIFT = (1 << 4) | (1 << 1),
    CAPSLOCK_CONTROL = (1 << 4) | (1 << 2),
    CAPSLOCK_ALT = (1 << 4) | (1 << 3),
    CAPSLOCK_SHIFT_CONTROL = (1 << 4) | (1 << 1) | (1 << 2),
    CAPSLOCK_SHIFT_ALT = (1 << 4) | (1 << 1) | (1 << 3),
    CAPSLOCK_CONTROL_ALT = (1 << 4) | (1 << 2) | (1 << 3),
    CAPSLOCK_SHIFT_CONTROL_ALT = (1 << 4) | (1 << 1) | (1 << 2) | (1 << 3),
};

constexpr InputFlags operator|(InputFlags lhs, InputFlags rhs) noexcept {
    return static_cast<InputFlags>(static_cast<uint8_t>(lhs) | static_cast<uint8_t>(rhs));
}
constexpr InputFlags operator&(InputFlags lhs, InputFlags rhs) noexcept {
    return static_cast<InputFlags>(static_cast<uint8_t>(lhs) & static_cast<uint8_t>(rhs));
}

using InputType = InputFlags;

/** Virtual-key or mouse-button identifier. */
enum class InputValue : uint8_t {
    NONE = 0,
    LBUTTON = 1,
    RBUTTON = 2,
    MBUTTON = 4,
    XBUTTON1 = 5,
    XBUTTON2 = 6,
    BACK = 8,
    TAB = 9,
    RETURN = 13,
    PAUSE = 19,
    ESC = 27,
    SPACE = 32,
    PRIOR = 33,
    NEXT = 34,
    END = 35,
    HOME = 36,
    LEFT = 37,
    UP = 38,
    RIGHT = 39,
    DOWN = 40,
    SNAPSHOT = 44,
    INSERT = 45,
    DEL = 46,
    K_0 = 48, K_1 = 49, K_2 = 50, K_3 = 51, K_4 = 52,
    K_5 = 53, K_6 = 54, K_7 = 55, K_8 = 56, K_9 = 57,
    A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71,
    H = 72, I = 73, J = 74, K = 75, L = 76, M = 77, N = 78,
    O = 79, P = 80, Q = 81, R = 82, S = 83, T = 84, U = 85,
    V = 86, W = 87, X = 88, Y = 89, Z = 90,
    F1 = 112, F2 = 113, F3 = 114, F4 = 115, F5 = 116, F6 = 117,
    F7 = 118, F8 = 119, F9 = 120, F10 = 121, F11 = 122, F12 = 123,
    OEM_1 = 186, OEM_PLUS = 187, OEM_COMMA = 188, OEM_MINUS = 189,
    OEM_PERIOD = 190, OEM_2 = 191, OEM_3 = 192, OEM_4 = 219,
    OEM_5 = 220, OEM_6 = 221, OEM_7 = 222,
};

/** Compact legacy input message: two bytes, with the original field names. */
struct InputMsg {
    InputFlags type = InputFlags::NONE;
    InputValue value = InputValue::NONE;

    bool operator==(const InputMsg& other) const {
        return type == other.type && value == other.value;
    }
};

/** Keyboard binding: modifier/event bits in flags and key/button in value. */
struct InputEvent {
    InputFlags flags = InputFlags::NONE;
    InputValue value = InputValue::NONE;

    bool operator==(const InputEvent& other) const {
        return flags == other.flags && value == other.value;
    }
};

struct MouseState {
    int32_t x = 0;
    int32_t y = 0;
    uint8_t buttons = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUNC);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(FMouseFUNC, int32_t, int32_t);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(FWindowFUNC, uint64_t);

enum EventType : uint8_t {
    Null = 0,
    KeyBoardDOWN = 1,
    KeyBoardUP = 2,
    MouseDOWN = 3,
    MouseUP = 4,
    MouseMove = 5,
    WindowClose = 16,
    WindowSize = 17,
    WindowEnterResize = 20,
    WindowExitResize = 21,
    WindowResize = 22,
};

/** Layout shared with event.asm: type +0, code +4, data +8, Timestamp +16. */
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

struct InputEventHash {
    size_t operator()(const InputEvent& event) const {
        return (static_cast<size_t>(static_cast<uint8_t>(event.flags)) << 8) |
               static_cast<size_t>(static_cast<uint8_t>(event.value));
    }
};

/** A binding table whose first member is TArray; NASM reads Data/ArrayNum. */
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
};

/** Keyboard, mouse and window bindings occupy +0, +16 and +32 respectively. */
class KeyMapfinder {
public:
    TBindingTable<FUNC> Keyboard;
    TBindingTable<FMouseFUNC> Mouse;
    TBindingTable<FWindowFUNC> Window;

    KeyMapfinder() = default;
    KeyMapfinder(const KeyMapfinder&) = delete;
    KeyMapfinder& operator=(const KeyMapfinder&) = delete;
    ~KeyMapfinder() { Empty(); }

    static uint32_t MouseKey(EventType type, uint16_t button = 0) {
        return (static_cast<uint32_t>(type) << 16) | button;
    }

    FUNC* Add(const InputEvent& event) { return Keyboard.Add(event); }
    FMouseFUNC* AddMouse(EventType type, uint16_t button = 0) {
        return Mouse.Add(MouseKey(type, button));
    }
    FWindowFUNC* AddWindow(EventType type) {
        return Window.Add(static_cast<uint32_t>(type));
    }

    FUNC* FindBinding(const InputEvent& event) const { return Keyboard.FindBinding(event); }
    FMouseFUNC* FindBinding(EventType type, uint16_t button) const {
        return Mouse.FindBinding(MouseKey(type, button));
    }
    FWindowFUNC* FindBinding(EventType type) const {
        return Window.FindBinding(static_cast<uint32_t>(type));
    }

    void Remove(const InputEvent& event) { Keyboard.Remove(event); }
    void RemoveMouse(EventType type, uint16_t button = 0) {
        Mouse.Remove(MouseKey(type, button));
    }
    void RemoveWindow(EventType type) { Window.Remove(static_cast<uint32_t>(type)); }
    void Empty() { Keyboard.Empty(); Mouse.Empty(); Window.Empty(); }

    // Lower-case aliases keep the first Events.hpp draft source-compatible.
    FUNC* add(const InputEvent& event) { return Add(event); }
    FUNC* find(const InputEvent& event) const { return FindBinding(event); }
    void remove(const InputEvent& event) { Remove(event); }
    void empty() { Empty(); }
};

static_assert(sizeof(TBindingTable<FUNC>) == 16, "Unexpected binding table size");
static_assert(offsetof(KeyMapfinder, Keyboard) == 0, "Keyboard table must be at +0");
static_assert(offsetof(KeyMapfinder, Mouse) == 16, "Mouse table must be at +16");
static_assert(offsetof(KeyMapfinder, Window) == 32, "Window table must be at +32");

extern "C" {
    extern INPUTS_API KeyMapfinder EventBindings;
}

inline FUNC* AddKeyBinding(const InputEvent& event) { return EventBindings.Add(event); }
inline FMouseFUNC* AddMouseBinding(EventType type, uint16_t button = 0) {
    return EventBindings.AddMouse(type, button);
}
inline FWindowFUNC* AddWindowBinding(EventType type) {
    return EventBindings.AddWindow(type);
}
inline FUNC* FindBinding(const InputEvent& event) { return EventBindings.FindBinding(event); }
inline FMouseFUNC* FindBinding(EventType type, uint16_t button) {
    return EventBindings.FindBinding(type, button);
}
inline FWindowFUNC* FindBinding(EventType type) { return EventBindings.FindBinding(type); }

extern "C" {
    INPUTS_API uint32_t DefultEvent(const Eventpointer* event, KeyMapfinder* map);
    INPUTS_API void PushInputEvent(uint64_t type, uint64_t eventFlags, uint64_t data);
    INPUTS_API void PushWindowEvent(uint64_t type, uint64_t data);
    INPUTS_API void BroadcastFunc(FUNC* func);
    INPUTS_API void BroadcastMouseFunc(FMouseFUNC* func, int32_t x, int32_t y);
    INPUTS_API void BroadcastWindowFunc(FWindowFUNC* func, uint64_t data);
    INPUTS_API void TranslateEvent(Eventpointer& event);
}

bool DispatchEvent(Eventpointer& event, HANDLE window = nullptr);
void DispatchPendingEvents();

/** Original BPP::inputs API, backed by the same EventBindings registry. */
namespace BPP {
    namespace inputs {
        using InputType = ::InputFlags;
        using InputFlags = ::InputFlags;
        using InputValue = ::InputValue;
        using InputMsg = ::InputMsg;
        using InputEvent = ::InputEvent;
        using MouseState = ::MouseState;
        using EventType = ::EventType;
        using Eventpointer = ::Eventpointer;
        using KeyMapfinder = ::KeyMapfinder;
        using FUNC = ::FUNC;
        using FMouseFUNC = ::FMouseFUNC;
        using FWindowFUNC = ::FWindowFUNC;

        extern "C" {
            extern INPUTS_API TArray<InputMsg> keys;
        }
        extern "C" INPUTS_API void PushInput(uint8_t value, uint8_t type);
        INPUTS_API void GetInput(bool get, InputMsg* a = nullptr);
        INPUTS_API void SetInputKF(FUNC func, InputMsg key);
        INPUTS_API void InitInput();
        INPUTS_API void SetMousePosition(int32_t x, int32_t y, uint8_t buttons = 0);
        INPUTS_API MouseState GetMouseState();
    }
}
