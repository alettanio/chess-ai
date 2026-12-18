#pragma once
#include <string>

// Select the appropriate import/export annotation for this DLL build.
#ifdef BPP_TEXTURE_API_EXPORTS
    #define BPP_TEXTURE_API __declspec(dllexport)
#else
    #define BPP_TEXTURE_API __declspec(dllimport)
#endif

// Convert an image file to BC7 and save it in the output folder.
BPP_TEXTURE_API bool ConvertAndSaveTextureBC7(const std::string& inputPath, const std::string& outputFolder);