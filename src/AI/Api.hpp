#pragma once
#ifdef BPP_AI_EXPORTS
#define BPP_AI __declspec(dllexport)
#else
#define BPP_AI __declspec(dllimport)
#endif
