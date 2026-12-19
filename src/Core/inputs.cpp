#include "inputs.hpp"
#include "Containers/array.hpp"
#include <unordered_map>


namespace std {
    template <>
    struct hash<BPP::inputs::InputMsg> {
        size_t operator()(const BPP::inputs::InputMsg& msg) const noexcept {
            // Łączymy dwa bajty (type i value) w jedną unikalną liczbę 16-bitową
            uint16_t packed = (static_cast<uint16_t>(msg.type) << 8) | static_cast<uint16_t>(msg.value);
            return std::hash<uint16_t>{}(packed);
        }
    };
}

namespace BPP {
    namespace inputs {

        extern "C" TArray<InputMsg> keys;
        std::unordered_map<InputMsg, FUNC> lupfunction;

        void GetInput(bool get, InputMsg* a) {
            if (get && a != nullptr && !keys.isempty()) {
                *a = keys[0];
                
                size_t size = keys.num();
                for (int i = 0; i < size; i++) {
                    if (keys[i].type == InputType::NONE) break;
                    if (i + 1 == size) {
                        keys[i] = {};
                    }else {
                        keys[i] = keys[i + 1];
                    }
                }
                return;
            }else if(get){
                return;
            }

            for(int i = 0; i < keys.num();i++){
                if(keys[i].type == InputType::NONE) break;

                auto it = lupfunction.find(keys[i]);

                if(it != lupfunction.end()){
                    it->second.Broadcast();
                }

                keys[i] = {};
            }
        }

        void SetInputKF(FUNC func, InputMsg key){
            lupfunction[key] = func;
        }

        void InitInput(){
            // bad function????
        }

    }
}