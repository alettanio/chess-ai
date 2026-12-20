#pragma once

#include <cstdint>
#include "DelegateCombinations.h"
#include "Containers/array.hpp"

#ifdef _WIN32
    #if defined(BPP_CORE_EXPORTS)
        #define INPUTS_API __declspec(dllexport)
    #else
        #define INPUTS_API __declspec(dllimport)
    #endif
#else
    #define INPUTS_API
#endif

#ifdef XBUTTON1
#undef XBUTTON1
#endif
#ifdef XBUTTON2
#undef XBUTTON2
#endif

namespace BPP {
    namespace inputs {
        /**
         * Bit mask describing the event and the modifier state.
         *
         * KEY marks a key-down event and KEY_UP marks a key-up event. SHIFT,
         * CONTROL, ALT, and CAPSLOCK can be combined with either event bit.
         * The composite values below are modifier-only masks for convenience.
         */
        enum class InputType : uint8_t
        {
            NONE = 0,
            KEY = 1 << 0,
            SHIFT = 1 << 1,
            CONTROL = 1 << 2,
            ALT = 1 << 3,
            CAPSLOCK = 1 << 4,
            KEY_UP = 1 << 7,

            SHIFT_CONTROL = SHIFT | CONTROL,
            SHIFT_ALT = SHIFT | ALT,
            CONTROL_ALT = CONTROL | ALT,
            SHIFT_CONTROL_ALT = SHIFT | CONTROL | ALT,

            CAPSLOCK_SHIFT = CAPSLOCK | SHIFT,
            CAPSLOCK_CONTROL = CAPSLOCK | CONTROL,
            CAPSLOCK_ALT = CAPSLOCK | ALT,
            CAPSLOCK_SHIFT_CONTROL = CAPSLOCK | SHIFT | CONTROL,
            CAPSLOCK_SHIFT_ALT = CAPSLOCK | SHIFT | ALT,
            CAPSLOCK_CONTROL_ALT = CAPSLOCK | CONTROL | ALT,
            CAPSLOCK_SHIFT_CONTROL_ALT = CAPSLOCK | SHIFT | CONTROL | ALT
        };

        /** Returns the bitwise union of two input type masks. */
        constexpr InputType operator|(InputType lhs, InputType rhs) noexcept
        {
            return static_cast<InputType>(static_cast<uint8_t>(lhs) |
                                          static_cast<uint8_t>(rhs));
        }

        /** Returns the intersection of two input type masks. */
        constexpr InputType operator&(InputType lhs, InputType rhs) noexcept
        {
            return static_cast<InputType>(static_cast<uint8_t>(lhs) &
                                          static_cast<uint8_t>(rhs));
        }

        /** Virtual-key or mouse-button identifier stored with an input event. */
        enum class InputValue : uint8_t
        {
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

            K_0 = 48,
            K_1 = 49,
            K_2 = 50,
            K_3 = 51,
            K_4 = 52,
            K_5 = 53,
            K_6 = 54,
            K_7 = 55,
            K_8 = 56,
            K_9 = 57,

            A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71,
            H = 72, I = 73, J = 74, K = 75, L = 76, M = 77, N = 78,
            O = 79, P = 80, Q = 81, R = 82, S = 83, T = 84, U = 85,
            V = 86, W = 87, X = 88, Y = 89, Z = 90,

            F1 = 112, F2 = 113, F3 = 114, F4 = 115, F5 = 116, F6 = 117,
            F7 = 118, F8 = 119, F9 = 120, F10 = 121, F11 = 122, F12 = 123,

            OEM_1 = 186,
            OEM_PLUS = 187,
            OEM_COMMA = 188,
            OEM_MINUS = 189,
            OEM_PERIOD = 190,
            OEM_2 = 191,
            OEM_3 = 192,
            OEM_4 = 219,
            OEM_5 = 220,
            OEM_6 = 221,
            OEM_7 = 222
        };

        /** A compact input event: modifier/event mask plus a key or button ID. */
        struct InputMsg {
            InputType type = InputType::NONE;
            InputValue value = InputValue::NONE;

            bool operator==(const InputMsg& other) const
            {
                return type == other.type && value == other.value;
            }
        };

        /** Last client-area mouse position and button state. */
        struct MouseState {
            int32_t x = 0;
            int32_t y = 0;
            uint8_t buttons = 0;
        };

        DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUNC);

        /** FIFO queue filled by the Win32 event dispatcher in event.asm. */
        extern "C" INPUTS_API TArray<InputMsg> keys;

        /**
         * Appends one event to keys, growing its capacity when necessary.
         * The value and type arguments use the Windows x64 integer ABI.
         */
        extern "C" INPUTS_API void PushInput(uint8_t value, uint8_t type);

        /**
         * Returns and removes the oldest event when get is true.
         * When get is false, broadcasts all pending events and empties the queue
         * without releasing its allocated capacity.
         */
        INPUTS_API void GetInput(bool get, InputMsg* a = nullptr);

        /** Registers or replaces the callback for an input event. */
        INPUTS_API void SetInputKF(FUNC func, InputMsg key);

        /** Reserves initial queue storage without clearing existing events. */
        INPUTS_API void InitInput();

        /** Updates the client-area cursor position and button mask. */
        INPUTS_API void SetMousePosition(int32_t x, int32_t y, uint8_t buttons = 0);

        /** Returns the latest cursor position and button mask. */
        INPUTS_API MouseState GetMouseState();
    }
}
