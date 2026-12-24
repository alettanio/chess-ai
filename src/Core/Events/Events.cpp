#include "Events.hpp"

#include <memory>
#include <utility>

// C linkage gives event.asm the stable EventBindings symbol.
extern "C" {
    KeyMapfinder EventBindings;
}

namespace {
    constexpr size_t kEventCapacity = 1024;

    struct QueuedEvent {
        Eventpointer event{};
        // Keeps a WM_SIZING RECT copy alive through DefultEvent.
        std::shared_ptr<RECT> rect;
    };

    RingArray<QueuedEvent> Events(kEventCapacity);

    bool EnqueueEvent(const Eventpointer& event, std::shared_ptr<RECT> rect = {}) {
        return Events.Push(QueuedEvent{event, std::move(rect)});
    }

    bool DequeueEvent(QueuedEvent& queued) {
        return Events.Pop(queued);
    }

    InputMsg NormalizeInput(InputMsg msg) {
        const uint8_t rawType = static_cast<uint8_t>(msg.type);
        constexpr uint8_t eventBits =
            static_cast<uint8_t>(InputFlags::KEY) |
            static_cast<uint8_t>(InputFlags::KEY_UP);
        if ((rawType & eventBits) == 0) {
            msg.type = static_cast<InputFlags>(
                rawType | static_cast<uint8_t>(InputFlags::KEY));
        }
        return msg;
    }

    uint32_t ModifierFlags() {
        uint8_t state[256]{};
        if (!GetKeyboardState(state)) return 0;

        const auto isDown = [&state](int key) {
            return (state[key] & 0x80u) != 0;
        };

        uint32_t flags = 0;
        if (isDown(VK_SHIFT) || isDown(VK_LSHIFT) || isDown(VK_RSHIFT))
            flags |= static_cast<uint32_t>(InputFlags::SHIFT);
        if (isDown(VK_CONTROL) || isDown(VK_LCONTROL) || isDown(VK_RCONTROL))
            flags |= static_cast<uint32_t>(InputFlags::CONTROL);
        if (isDown(VK_MENU) || isDown(VK_LMENU) || isDown(VK_RMENU))
            flags |= static_cast<uint32_t>(InputFlags::ALT);
        if ((state[VK_CAPITAL] & 1u) != 0)
            flags |= static_cast<uint32_t>(InputFlags::CAPSLOCK);
        return flags;
    }

    int16_t SignedWord(uint64_t data, unsigned shift) {
        return static_cast<int16_t>((data >> shift) & 0xFFFFu);
    }

    uint8_t MouseButtonMask(uint16_t button) {
        switch (button) {
            case 1: return 1;  // left
            case 2: return 2;  // right
            case 4: return 4;  // middle
            case 5: return 8;  // XButton1
            case 6: return 16; // XButton2
            default: return 0;
        }
    }
}

namespace BPP {
    namespace inputs {
        extern "C" {
            TArray<InputMsg> keys;
        }

        namespace {
            MouseState g_mouseState;
        }

        void GetInput(bool get, InputMsg* a) {
            if (get) {
                if (a == nullptr || keys.isempty()) return;
                *a = keys[0];
                keys.removeat(0);
                return;
            }

            // Use the same delegate registry as the NASM dispatcher.  Do not
            // keep a second, independent delegate map.
            const int32 count = keys.num();
            for (int32 i = 0; i < count; ++i) {
                const InputMsg msg = NormalizeInput(keys[i]);
                FUNC* binding = EventBindings.FindBinding(
                    InputEvent{msg.type, msg.value});
                if (binding != nullptr) BroadcastFunc(binding);
            }
            keys.reset();
        }

        extern "C" void PushInput(uint8_t value, uint8_t type) {
            if (value == 0) return;
            keys.add(NormalizeInput(InputMsg{
                static_cast<InputFlags>(type),
                static_cast<InputValue>(value)
            }));
        }

        void SetInputKF(FUNC func, InputMsg key) {
            key = NormalizeInput(key);
            FUNC* binding = EventBindings.Add(InputEvent{key.type, key.value});
            if (binding != nullptr) *binding = std::move(func);
        }

        void InitInput() {
            keys.reserve(16);
        }

        void SetMousePosition(int32_t x, int32_t y, uint8_t buttons) {
            g_mouseState.x = x;
            g_mouseState.y = y;
            g_mouseState.buttons = buttons;
        }

        MouseState GetMouseState() {
            return g_mouseState;
        }
    }
}

static_assert(sizeof(BPP::inputs::InputMsg) == 2,
              "InputMsg must remain a compact two-byte event");
static_assert(std::is_trivially_copyable_v<BPP::inputs::InputMsg>,
              "InputMsg must be trivially copyable for TArray reallocation");

extern "C" void PushInputEvent(uint64_t type, uint64_t eventFlags, uint64_t data) {
    const EventType eventType = static_cast<EventType>(type);
    Eventpointer event;
    event.type = eventType;
    event.code = (ModifierFlags() & 0x1Eu) |
                 (static_cast<uint32_t>(eventFlags) & 0xFFu);
    event.data = data;
    event.Timestamp = static_cast<uint64_t>(GetMessageTime());
    EnqueueEvent(event);

    if (eventType == MouseMove) {
        BPP::inputs::SetMousePosition(SignedWord(data, 0), SignedWord(data, 16),
                                      BPP::inputs::GetMouseState().buttons);
        return;
    }

    if (eventType == MouseDOWN || eventType == MouseUP) {
        MouseState state = BPP::inputs::GetMouseState();
        state.x = SignedWord(data, 16);
        state.y = SignedWord(data, 32);
        const uint8_t button = MouseButtonMask(static_cast<uint16_t>(data));
        if (eventType == MouseDOWN) state.buttons |= button;
        else state.buttons &= static_cast<uint8_t>(~button);
        BPP::inputs::SetMousePosition(state.x, state.y, state.buttons);
    }

    // Preserve the original keyboard/mouse-button API. Mouse movement has no
    // legacy key and window events use PushWindowEvent instead.
    const uint16_t legacyValue = (eventType == MouseDOWN || eventType == MouseUP)
        ? static_cast<uint16_t>(data & 0xFFFFu)
        : static_cast<uint16_t>(data & 0xFFu);
    BPP::inputs::PushInput(static_cast<uint8_t>(legacyValue),
                           static_cast<uint8_t>(event.code));
}

extern "C" void PushWindowEvent(uint64_t type, uint64_t data) {
    Eventpointer event;
    event.type = static_cast<EventType>(type);
    event.code = 0;
    event.data = data;
    event.Timestamp = static_cast<uint64_t>(GetMessageTime());

    std::shared_ptr<RECT> rect;
    if (event.type == WindowResize && data != 0) {
        // WM_SIZING supplies a temporary RECT pointer in lParam. Own a copy
        // until the queued callback has finished using it.
        rect = std::make_shared<RECT>(*reinterpret_cast<const RECT*>(data));
        event.data = reinterpret_cast<uint64_t>(rect.get());
    }
    EnqueueEvent(event, std::move(rect));
}

extern "C" void BroadcastFunc(FUNC* func) {
    if (func == nullptr) return;
    FUNC copy = *func;
    copy.Broadcast();
}

extern "C" void BroadcastMouseFunc(FMouseFUNC* func, int32_t x, int32_t y) {
    if (func == nullptr) return;
    FMouseFUNC copy = *func;
    copy.Broadcast(x, y);
}

extern "C" void BroadcastWindowFunc(FWindowFUNC* func, uint64_t data) {
    if (func == nullptr) return;
    FWindowFUNC copy = *func;
    copy.Broadcast(data);
}

extern "C" void TranslateEvent(Eventpointer& event) {
#ifndef BPP_HUD_EDITOR_STANDALONE
    DefultEvent(&event, &EventBindings);
#else
    (void)event; // The standalone HUD editor does not link event.obj.
#endif
}

bool DispatchEvent(Eventpointer& event, HANDLE window) {
    (void)window;
    QueuedEvent queued;
    if (!DequeueEvent(queued)) return false;
    event = queued.event;
#ifndef BPP_HUD_EDITOR_STANDALONE
    // queued.rect remains alive until this function returns, after broadcast.
    DefultEvent(&event, &EventBindings);
#endif
    return true;
}

void DispatchPendingEvents() {
    Eventpointer event{};
    while (DispatchEvent(event)) {}
}
