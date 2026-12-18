#include "inputs.hpp"
#include <vector>

namespace BPP {
    namespace inputs {
        std::vector<InputMsg> keys;

        void GetInput(bool get, InputMsg* a) {
            if (get && a != nullptr && !keys.empty()) {
                *a = keys[0];
                
                size_t size = keys.size();
                for (size_t i = 0; i < size; i++) {
                    if (keys[i].type == InputType::NONE) break;
                    if (i + 1 == size) {
                        keys[i] = {};
                    } else {
                        keys[i] = keys[i + 1];
                    }
                }
                return;
            }
            
        }
    }
}