#include "Core/MessageBus.hpp"
// The list belongs to Core.dll, so every module uses the same one. It is never destroyed, because other modules may still hold subscriptions.
FMessageBus& GlobalMessages() { static auto* bus = new FMessageBus; return *bus; }
