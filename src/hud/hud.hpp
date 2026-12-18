#pragma once

#include "../Engine.hpp"
#include "../Pannels.hpp"
#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include <optional>

namespace BPP {

    /**
     * @brief Error codes returned by HUD initialization and cleanup functions.
     */
    enum class HResult : uint16_t {
        SUCES = 0,               ///< Operation completed successfully.
        WRONG_PATH = 1,          ///< File path is invalid or file does not exist.
        WRONG_FILE = 2,          ///< Header magic number or version mismatch.
        FILE_FAILED_TO_LOAD = 3, ///< Failed to read file content into memory.
        FILE_IS_EMPTY = 4,       ///< File size is below minimum binary header requirements.
        FAILED_TO_DESTROY = 5,   ///< Failed to release allocated HUD resources.
        MAX = UINT16_MAX
    };

    /**
     * @brief Loads and parses a binary HUD file into a UI hierarchy.
     * @param filename Path to the binary file (.hud).
     * @param result Output result status code.
     * @return HudDraw object containing the loaded widgets.
     */
    BPP_ENGINE struct HudDraw InitHud(const std::string& filename, HResult& result);

    /**
     * @brief Releases allocated HUD resources if needed.
     * @return Status code indicating cleanup result.
     */
    BPP_ENGINE HResult DestroyHud();
}