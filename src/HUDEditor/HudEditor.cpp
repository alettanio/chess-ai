// ============================================================================
// hudeditor.cpp
// Small Win32 HUD editor. PWidget supplies widgets and font rasterization,
// PWidgetRenderer supplies CPU HUD rendering, and Core supplies input events.
// ============================================================================

#include "Core/winApi32.hpp"
#include "Core/inputs.hpp"
#include "Core/Logger.hpp"
#include "PWidget/Pannels.hpp"
#include "PWidget/TextEngine.hpp"
#include "PWidgetRenderer/PWidgetRenderer.hpp"
#include "Engine/Hud/hud.hpp"

#include <windows.h>
#include <commdlg.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    SetUnhandledExceptionFilter(&HudEditorExceptionFilter);
    try {
        EditorLog::Init();
        EditorLog::Write("HUD Editor starting");
        int result = 1;
        {
            HudEditorApp app;
            result = app.Run(instance);
        }
        EditorLog::Shutdown();
        return result;
    } catch (const std::exception& error) {
        EditorLog::ShowError(std::string("HUD Editor startup failed: ") + error.what());
        EditorLog::Shutdown();
        return 1;
    } catch (...) {
        EditorLog::ShowError("HUD Editor startup failed with an unknown exception.");
        EditorLog::Shutdown();
        return 1;
    }
}
