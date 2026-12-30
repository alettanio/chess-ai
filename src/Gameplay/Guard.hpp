#pragma once
#include "Gameplay/Api.hpp"
#include <functional>
#include <string>

namespace BPP::Gameplay {
/**
 * @brief Run code of the user. An exception or a wrong memory access ends only this call instead of the whole program.
 * Memory that the code held is lost, so the object must not be used again.
 * @return Empty when everything went well, otherwise the reason.
 */
BPP_GAMEPLAY std::string RunGuarded(const std::function<void()>& run);
}
