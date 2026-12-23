#include "Events.hpp"


extern "C" RingArray<Eventpointer> Events(1024);

bool DispatchEvent(Eventpointer& event, HANDLE window){
    return Events.Pop(event);
}

