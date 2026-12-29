#pragma once
#ifdef BPP_SCENE_EDITOR_EXPORTS
#define BPP_SCENE_EDITOR __declspec(dllexport)
#else
#define BPP_SCENE_EDITOR __declspec(dllimport)
#endif
