#pragma once

// Export/import annotation for the Engine DLL. Keep this header lightweight so
// tools such as HUDEditor can use HUD types without including Vulkan.
#ifdef _WIN32
#  if defined(BPP_ENGINE_EXPORTS)
#    define BPP_ENGINE __declspec(dllexport)
#  else
#    define BPP_ENGINE __declspec(dllimport)
#  endif
#else
#  define BPP_ENGINE
#endif
