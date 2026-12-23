#include "inputs.hpp"

#include <array>
#include <memory>
#include <unordered_map>
#include <utility>

namespace std {
    template <>
    struct hash<BPP::inputs::InputMsg> {
        size_t operator()(const BPP::inputs::InputMsg& msg) const noexcept {
            // Pack the two event bytes into one key for the callback map.
            const uint16_t packed =
                (static_cast<uint16_t>(msg.type) << 8) |
                static_cast<uint16_t>(msg.value);
            return std::hash<uint16_t>{}(packed);
        }
    };
}

namespace BPP {
    namespace inputs {
        extern "C" {
            TArray<InputMsg> keys;
        }

        std::unordered_map<InputMsg, FUNC> lupfunction;

        namespace {
            MouseState g_mouseState;

            InputMsg NormalizeInput(InputMsg msg) {
                const uint8_t rawType = static_cast<uint8_t>(msg.type);
                constexpr uint8_t eventBits =
                    static_cast<uint8_t>(InputType::KEY) |
                    static_cast<uint8_t>(InputType::KEY_UP);

                // Modifier-only masks are convenient callback keys and mean key-down.
                if ((rawType & eventBits) == 0) {
                    msg.type = static_cast<InputType>(
                        rawType | static_cast<uint8_t>(InputType::KEY));
                }
                return msg;
            }
        }

        void GetInput(bool get, InputMsg* a) {
            if (get) {
                if (a == nullptr || keys.isempty()) return;

                *a = keys[0];
                keys.removeat(0);
                return;
            }

            const int32 count = keys.num();
            for (int32 i = 0; i < count; ++i) {
                const auto it = lupfunction.find(NormalizeInput(keys[i]));
                if (it != lupfunction.end()) {
                    it->second.Broadcast();
                }
            }

            // Reset destroys active elements but deliberately retains ArrayMax.
            keys.reset();
        }

        extern "C" void PushInput(uint8_t value, uint8_t type) {
            if (value == 0) return;

            InputMsg msg{
                static_cast<InputType>(type),
                static_cast<InputValue>(value)
            };
            keys.add(NormalizeInput(msg));
        }

        void SetInputKF(FUNC func, InputMsg key) {
            lupfunction.insert_or_assign(NormalizeInput(key), std::move(func));
        }

        void InitInput() {
            // Reserve once; later appends grow the array without shrinking it.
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

// C linkage gives event.asm the stable symbol EventBindings.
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
    std::array<QueuedEvent, kEventCapacity> eventBuffer{};
    size_t eventHead = 0;
    size_t eventCount = 0;

    bool EnqueueEvent(const Eventpointer& event, std::shared_ptr<RECT> rect = {})
    {
        if (eventCount == kEventCapacity) return false;
        const size_t index = (eventHead + eventCount) % kEventCapacity;
        eventBuffer[index].event = event;
        eventBuffer[index].rect = std::move(rect);
        ++eventCount;
        return true;
    }

    bool DequeueEvent(QueuedEvent& event)
    {
        if (eventCount == 0) return false;
        event = eventBuffer[eventHead];
        eventBuffer[eventHead].rect.reset();
        eventHead = (eventHead + 1) % kEventCapacity;
        --eventCount;
        return true;
    }

    uint32_t ModifierFlags()
    {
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
}

extern "C" void PushInputEvent(uint64_t type, uint64_t eventFlags, uint64_t data)
{
    const EventType eventType = static_cast<EventType>(type);
    Eventpointer event;
    event.type = eventType;
    event.code = (ModifierFlags() & 0x1Eu) |
                 (static_cast<uint32_t>(eventFlags) & 0xFFu);
    event.data = data;
    event.Timestamp = static_cast<uint64_t>(GetMessageTime());
    EnqueueEvent(event);

    // Preserve the original keyboard API. Mouse movement has no legacy key.
    if (eventType == MouseMove) return;
    const uint16_t legacyValue = (eventType == MouseDOWN || eventType == MouseUP)
        ? static_cast<uint16_t>(data & 0xFFFFu)
        : static_cast<uint16_t>(data & 0xFFu);
    BPP::inputs::PushInput(static_cast<uint8_t>(legacyValue),
                           static_cast<uint8_t>(event.code));
}

extern "C" void PushWindowEvent(uint64_t type, uint64_t data)
{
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

extern "C" void BroadcastFunc(FUNC* func)
{
    if (func == nullptr) return;
    FUNC copy = *func;
    copy.Broadcast();
}

extern "C" void BroadcastMouseFunc(FMouseFUNC* func, int32_t x, int32_t y)
{
    if (func == nullptr) return;
    FMouseFUNC copy = *func;
    copy.Broadcast(x, y);
}

extern "C" void BroadcastWindowFunc(FWindowFUNC* func, uint64_t data)
{
    if (func == nullptr) return;
    FWindowFUNC copy = *func;
    copy.Broadcast(data);
}

extern "C" void TranslateEvent(Eventpointer& event)
{
#ifndef BPP_HUD_EDITOR_STANDALONE
    DefultEvent(&event, &EventBindings);
#else
    (void)event; // The standalone HUD editor does not link event.obj.
#endif
}

bool DispatchEvent(Eventpointer& event, HANDLE window)
{
    (void)window;
    QueuedEvent queued;
    if (!DequeueEvent(queued)) return false;
    event = queued.event;
#ifndef BPP_HUD_EDITOR_STANDALONE
    // queued.rect keeps event.data alive for the duration of the broadcast.
    DefultEvent(&event, &EventBindings);
#endif
    return true;
}

void DispatchPendingEvents()
{
    Eventpointer event{};
    while (DispatchEvent(event)) {}
}
