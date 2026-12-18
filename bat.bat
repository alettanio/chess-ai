@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
if errorlevel 1 (
    echo [BLAD] Nie mozna przejsc do katalogu skryptu: "%~dp0"
    pause
    exit /b 1
)
chcp 65001 >nul

set folder=src/
set NAME=app.exe

:: Wspólne ścieżki include i bibliotek
set INC=-I"src" -I"include" -I"C:\glfw-3.4\include" -I"%VULKAN_SDK%\Include" -I"third_party\glm"
set LIBS=-L. -L"%VULKAN_SDK%\Lib" -L"C:\glfw-3.4\lib-mingw-w64"
set SYS_LIBS=-lglfw3 -lvulkan-1 -lshaderc_shared -luser32 -lkernel32 -lgdi32

echo [INFO] Katalog projektu: "%CD%"
echo [INFO] Kompilowanie event.asm...
nasm -f win64 src/event.asm -o event.obj
if errorlevel 1 (
    echo [BLAD] Nie udalo sie skompilowac event.asm. Sprawdz, czy nasm jest w PATH.
    pause
    exit /b 1
)

:: ============================================================================
:: 2. MENU WYBORU CELÓW KOMPILACJI
:: ============================================================================
echo ============================================================================
echo                         SYSTEM BUDOWANIA SILNIKA
echo ============================================================================
echo   [0] Wszystko (Wszystkie DLL + %NAME%)
echo   [1] Wszystkie DLL (Core, PWidget, TextureEngine, Engine)
echo   [2] %NAME% (main)
echo   [3] Engine.dll
echo   [4] TextureEngine.dll
echo   [5] Core.dll
echo   [6] PWidget.dll
echo   [7] PWidgetRenderer.dll
echo ----------------------------------------------------------------------------
echo   Mozesz podac maksymalnie 5 cele po spacji, np.: "2 3 5" lub "3 2 4 5 6"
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
set COUNT=0

for %%A in (%CHOICE%) do (
    set /a COUNT+=1
    if !COUNT! GTR 5 (
        echo [BLAD] Podano za duzo opcji ^(!COUNT!^)! Maksymalnie 3 cele naraz.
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
) else if %DO_ALL_DLL%==1 (
    set DO_CORE=1
    set DO_PWIDGETRENDERER=1
    set DO_PWIDGET=1
    set DO_TEXTURE=1
    set DO_ENGINE=1
)

if %DO_PWIDGETRENDERER%==1 set DO_PWIDGET=1

:: ============================================================================
:: 3. WYKONANIE KOMPILACJI W KOLEJNOŚCI ZALEŻNOŚCI
:: ============================================================================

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

goto end

:: ============================================================================
:: FUNKCJE BUDUJĄCE POSZCZEGÓLNE MODUŁY
:: ============================================================================

:build_core_dll
echo.
echo === [5] Kompilacja Core.dll ===
set "core_files=%folder%winApi32.cpp %folder%logger/logger.cpp"
g++ -O3 -shared -DBPP_CORE_EXPORTS %core_files% event.obj -o Core.dll %INC% %LIBS% %SYS_LIBS% -Wl,--out-implib,libCore.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji Core.dll
    exit /b 1
)
echo Core.dll skompilowany pomyslnie.
exit /b 0

:build_pwidget_renderer_dll
echo.
echo === [7] Kompilacja PWidgetRenderer.dll ===
set "pwidget_renderer_files=%folder%PWidgetrenderer.cpp"
g++ -O3 -shared -DBPP_PWIDGET_RENDERER_EXPORTS %pwidget_renderer_files% -o PWidgetRenderer.dll %INC% %LIBS% -lCore -lPWidget %SYS_LIBS% -Wl,--out-implib,libPWidgetRenderer.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji PWidgetRenderer.dll
    exit /b 1
)
echo PWidgetRenderer.dll skompilowany pomyslnie.
exit /b 0

:build_pwidget_dll
echo.
echo === [6] Kompilacja PWidget.dll ===
set "pwidget_files=%folder%Pannels.cpp %folder%TextEngine.cpp"
g++ -O3 -shared -DBUILD_PANNELS_DLL %pwidget_files% -o PWidget.dll %INC% %LIBS% -lCore %SYS_LIBS% -Wl,--out-implib,libPWidget.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji PWidget.dll
    exit /b 1
)
echo PWidget.dll skompilowany pomyslnie.
exit /b 0

:build_texture_dll
echo.
echo === [4] Kompilacja TextureEngine.dll ===
set "texture_files=%folder%BC7/BC7.cpp %folder%BC7/bc7enc.c %folder%TextureLoader.cpp"
g++ -O3 -shared -DBPP_TEXTURE_API_EXPORTS %texture_files% -o TextureEngine.dll %INC% %LIBS% -lCore %SYS_LIBS% -Wl,--out-implib,libTextureEngine.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji TextureEngine.dll
    exit /b 1
)
echo TextureEngine.dll skompilowany pomyslnie.
exit /b 0

:build_engine_dll
echo.
echo === [3] Kompilacja Engine.dll ===
set "engine_files=%folder%hud/hud.cpp %folder%Engine.cpp %folder%fxaa.cpp %folder%objectsfiles/createobj.cpp"
g++ -O3 -shared -DBPP_ENGINE_EXPORTS %engine_files% -o Engine.dll %INC% %LIBS% -lCore -lPWidget -lPWidgetRenderer -lTextureEngine %SYS_LIBS% -Wl,--out-implib,libEngine.a
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji Engine.dll
    exit /b 1
)
echo Engine.dll skompilowany pomyslnie.
exit /b 0

:compile_exe
echo.
echo === [2] Kompilacja %NAME% ===
set "exe_files=%folder%main.cpp"
g++ -O3 %exe_files% -o %NAME% %INC% %LIBS% -lEngine -lTextureEngine -lPWidget -lCore %SYS_LIBS%
if errorlevel 1 (
    echo [BLAD] Blad podczas kompilacji %NAME%
    exit /b 1
)
echo %NAME% skompilowany pomyslnie.
exit /b 0

:: ============================================================================
:: ZAKOŃCZENIE I SPRZĄTANIE
:: ============================================================================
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
