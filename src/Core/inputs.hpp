#pragma once

#include <cstdint>
#include "DelegateCombinations.h"

#ifdef XBUTTON1
#undef XBUTTON1
#endif
#ifdef XBUTTON2
#undef XBUTTON2
#endif

namespace BPP {
    namespace inputs {
        enum class InputType : uint8_t
        {
            NONE = 0,
            KEY = 1,
            SHIFT = 1 << 1,
            CONTROL = 1 << 2,
            ALT = 1 << 3,
            CAPSLOCK = 1 << 4,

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

        enum class InputValue : uint8_t
        {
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

        struct InputMsg {
            InputType type;
            InputValue value;

            bool operator==(const InputMsg& other) const
            {
                return type == other.type && value == other.value;
            }
        };

        DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUNC);

        void GetInput(bool get, InputMsg* a = nullptr);

        void SetInputKF(FUNC func, InputMsg key);
    }
}
