#pragma once
#ifdef BPP_GAMEPLAY_EXPORTS
#define BPP_GAMEPLAY __declspec(dllexport)
#else
#define BPP_GAMEPLAY __declspec(dllimport)
#endif
