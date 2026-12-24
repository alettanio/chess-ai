@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
if errorlevel 1 (
    echo [BLAD] Nie mozna przejsc do katalogu skryptu: "%~dp0"
    pause
    exit /b 1
)
chcp 65001 >nul

set "NAME=app.exe"
set INC=-I"src" -I"include" -I"C:\glfw-3.4\include" -I"%VULKAN_SDK%\Include" -I"third_party\glm"
set LIBS=-L. -L"%VULKAN_SDK%\Lib" -L"C:\glfw-3.4\lib-mingw-w64"
set "SYS_LIBS=-lglfw3 -lvulkan-1 -lshaderc_shared -luser32 -lkernel32 -lgdi32 -lwinmm"
set "HUD_SYS_LIBS=-luser32 -lkernel32 -lgdi32"

echo [INFO] Katalog projektu: "%CD%"

echo ============================================================================
echo                         SYSTEM BUDOWANIA SILNIKA
echo ============================================================================
echo   [0] Wszystko (DLL + %NAME% + hudeditor.exe)
echo   [1] Wszystkie DLL (Core, PWidget, PWidgetRenderer, TextureEngine, Engine)
echo   [2] %NAME%
echo   [3] Engine.dll
echo   [4] TextureEngine.dll
echo   [5] Core.dll
echo   [6] PWidget.dll
echo   [7] PWidgetRenderer.dll
echo   [8] hudeditor.exe (samodzielny, bez projektowych DLL)
echo ----------------------------------------------------------------------------
echo Mozesz podac maksymalnie 5 celow po spacji, np.: "2 3 5" lub "3 2 4 5 6"
echo ============================================================================
set "CHOICE="
set /p "CHOICE=Wpisz numer(y): "
if "%CHOICE%"=="" (
    echo Nie podano zadnej opcji!
    goto cleanup_fail
)

set DO_ALL=0
set DO_ALL_DLL=0
set DO_MAIN=0
set DO_ENGINE=0
set DO_TEXTURE=0
set DO_CORE=0
set DO_PWIDGET=0
set DO_PWIDGETRENDERER=0
set DO_HUDEDITOR=0
set COUNT=0

for %%A in (%CHOICE%) do (
    set /a COUNT+=1
    if !COUNT! GTR 5 (
        echo [BLAD] Podano za duzo opcji ^(!COUNT!^)! Maksymalnie 5 celow naraz.
        goto cleanup_fail
    )
    if "%%A"=="0" ( set DO_ALL=1
    ) else if "%%A"=="1" ( set DO_ALL_DLL=1
    ) else if "%%A"=="2" ( set DO_MAIN=1
    ) else if "%%A"=="3" ( set DO_ENGINE=1
    ) else if "%%A"=="4" ( set DO_TEXTURE=1
    ) else if "%%A"=="5" ( set DO_CORE=1
    ) else if "%%A"=="6" ( set DO_PWIDGET=1
    ) else if "%%A"=="7" ( set DO_PWIDGETRENDERER=1
    ) else if "%%A"=="8" ( set DO_HUDEDITOR=1
    ) else (
        echo [BLAD] Nieprawidlowy wybor: "%%A"
        goto cleanup_fail
    )
)

if %DO_ALL%==1 (
    set DO_CORE=1
    set DO_PWIDGETRENDERER=1
    set DO_PWIDGET=1
    set DO_TEXTURE=1
    set DO_ENGINE=1
    set DO_MAIN=1
    set DO_HUDEDITOR=1
) else if %DO_ALL_DLL%==1 (
    set DO_CORE=1
    set DO_PWIDGETRENDERER=1
    set DO_PWIDGET=1
    set DO_TEXTURE=1
    set DO_ENGINE=1
)
if %DO_PWIDGETRENDERER%==1 set DO_PWIDGET=1
if %DO_HUDEDITOR%==1 (
    if %DO_MAIN%==1 (
        set DO_CORE=1
        set DO_PWIDGET=1
        set DO_PWIDGETRENDERER=1
    )
)

if %DO_CORE%==1 (
    call :build_core_dll
    if errorlevel 1 goto cleanup_fail
)
if %DO_PWIDGET%==1 (
    call :build_pwidget_dll
    if errorlevel 1 goto cleanup_fail
)
if %DO_PWIDGETRENDERER%==1 (
    call :build_pwidget_renderer_dll
    if errorlevel 1 goto cleanup_fail
)
if %DO_TEXTURE%==1 (
    call :build_texture_dll
    if errorlevel 1 goto cleanup_fail
)
if %DO_ENGINE%==1 (
    call :build_engine_dll
    if errorlevel 1 goto cleanup_fail
)
if %DO_MAIN%==1 (
    call :compile_exe
    if errorlevel 1 goto cleanup_fail
)
if %DO_HUDEDITOR%==1 (
    call :build_hudeditor
    if errorlevel 1 goto cleanup_fail
)
goto end

:build_core_dll
echo.
echo === [5] Kompilacja Core.dll ===
if not exist event.obj (
    echo [INFO] Kompilowanie event.asm...
    nasm -f win64 src/Core/event.asm -o event.obj
    if errorlevel 1 (
        echo [BLAD] Nie udalo sie skompilowac event.asm. Sprawdz, czy nasm jest w PATH.
        exit /b 1
    )
)
set "core_files=src/Core/winApi32.cpp src/Core/Logger/Logger.cpp src/Core/Functions.cpp src/Core/Events/Events.cpp"
g++ -std=c++17 -O3 -static-libgcc -static-libstdc++ -shared -DBPP_CORE_EXPORTS %core_files% event.obj -o Core.dll %INC% %LIBS% %HUD_SYS_LIBS% -Wl,--out-implib,libCore.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji Core.dll
    exit /b 1
)
echo Core.dll skompilowany pomyslnie.
exit /b 0

:build_pwidget_renderer_dll
echo.
echo === [7] Kompilacja PWidgetRenderer.dll ===
set "pwidget_renderer_files=src/PWidgetRenderer/PWidgetRenderer.cpp"
g++ -std=c++17 -O3 -static-libgcc -static-libstdc++ -shared -DBPP_PWIDGET_RENDERER_EXPORTS %pwidget_renderer_files% -o PWidgetRenderer.dll %INC% %LIBS% -lCore -lPWidget %HUD_SYS_LIBS% -Wl,--out-implib,libPWidgetRenderer.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji PWidgetRenderer.dll
    exit /b 1
)
echo PWidgetRenderer.dll skompilowany pomyslnie.
exit /b 0

:build_pwidget_dll
echo.
echo === [6] Kompilacja PWidget.dll ===
set "pwidget_files=src/PWidget/Pannels.cpp src/PWidget/TextEngine.cpp"
g++ -std=c++17 -O3 -static-libgcc -static-libstdc++ -shared -DBUILD_PANNELS_DLL %pwidget_files% -o PWidget.dll %INC% %LIBS% -lCore %HUD_SYS_LIBS% -Wl,--out-implib,libPWidget.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji PWidget.dll
    exit /b 1
)
echo PWidget.dll skompilowany pomyslnie.
exit /b 0

:build_texture_dll
echo.
echo === [4] Kompilacja TextureEngine.dll ===
set "texture_files=src/TextureEngine/BC7/BC7.cpp src/TextureEngine/BC7/bc7enc.c src/TextureEngine/TextureLoader.cpp"
g++ -std=c++17 -O3 -shared -DBPP_TEXTURE_API_EXPORTS %texture_files% -o TextureEngine.dll %INC% %LIBS% -lCore %SYS_LIBS% -Wl,--out-implib,libTextureEngine.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji TextureEngine.dll
    exit /b 1
)
echo TextureEngine.dll skompilowany pomyslnie.
exit /b 0

:build_engine_dll
echo.
echo === [3] Kompilacja Engine.dll ===
set "engine_files=src/Engine/Hud/hud.cpp src/Engine/Engine.cpp src/Engine/fxaa.cpp src/Engine/Objects/Objects.cpp src/Engine/Renderer/SceneRenderer.cpp src/Engine/Renderer/HudRenderer.cpp src/Engine/Renderer/Shajdercompilation.cpp"
g++ -std=c++17 -O3 -shared -DBPP_ENGINE_EXPORTS %engine_files% -o Engine.dll %INC% %LIBS% -lCore -lPWidget -lPWidgetRenderer -lTextureEngine %SYS_LIBS% -Wl,--out-implib,libEngine.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji Engine.dll
    exit /b 1
)
echo Engine.dll skompilowany pomyslnie.
exit /b 0

:compile_exe
echo.
echo === [2] Kompilacja %NAME% ===
set "exe_files=src/App/main.cpp"
g++ -std=c++17 -O3 %exe_files% -o %NAME% %INC% %LIBS% -lEngine -lTextureEngine -lPWidget -lPWidgetRenderer -lCore %SYS_LIBS%
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji %NAME%
    exit /b 1
)
echo %NAME% skompilowany pomyslnie.
exit /b 0

:build_hudeditor
echo.
echo === [8] Kompilacja hudeditor.exe ===
set "hudeditor_files=src/HUDEditor/HudEditor.cpp src/Engine/Hud/hud.cpp src/PWidget/Pannels.cpp src/PWidget/TextEngine.cpp src/PWidgetRenderer/PWidgetRenderer.cpp src/Core/winApi32.cpp src/Core/Logger/Logger.cpp src/Core/Functions.cpp src/Core/Events/Events.cpp"
g++ -std=c++17 -O3 -static-libgcc -static-libstdc++ -DBPP_HUD_EDITOR_STANDALONE -DBPP_CORE_EXPORTS -DBUILD_PANNELS_DLL -DBPP_PWIDGET_RENDERER_EXPORTS -DBPP_ENGINE_EXPORTS -mwindows -Wl,--subsystem,windows %hudeditor_files% -o hudeditor.exe %INC% -luser32 -lgdi32 -lcomdlg32 -lkernel32
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji hudeditor.exe
    exit /b 1
)
echo hudeditor.exe skompilowany pomyslnie.
echo [INFO] Log startowy: hudeditor.log obok hudeditor.exe (fallback: katalog tymczasowy).
exit /b 0

:cleanup_fail
if exist event.obj del event.obj
pause
exit /b 1

:end
if exist event.obj del event.obj
echo.
echo === Gotowe ===
if %DO_MAIN%==1 (
    %NAME%
)
pause
