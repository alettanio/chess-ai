#include "inputs.hpp"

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
