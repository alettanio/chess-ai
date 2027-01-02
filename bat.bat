@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
if errorlevel 1 (
    echo [BLAD] Nie mozna przejsc do katalogu skryptu: "%~dp0"
    pause
    exit /b 1
)
chcp 65001 >nul

rem Menu dla BppBuildTool.exe (UBT). Co i jak kompilowac opisuja pliki *.build w src i tools.
rem Bez menu: bat.bat build app hudeditor   albo   bat.bat test
call :bootstrap
if errorlevel 1 goto cleanup_fail
if not "%~1"=="" (
    .\BppBuildTool.exe %*
    exit /b !errorlevel!
)

echo ============================================================================
echo                         SYSTEM BUDOWANIA SILNIKA
echo ============================================================================
echo   [0] Wszystko (DLL + app.exe + hudeditor.exe)
echo   [1] Wszystkie DLL
echo   [2] app.exe
echo   [3] Engine.dll
echo   [4] TextureEngine.dll
echo   [5] Core.dll
echo   [6] PWidget.dll
echo   [7] Slate.dll
echo   [8] hudeditor.exe
echo   [9] SceneEditor.dll
echo   [11] Physichs.dll
echo   [12] Testy
echo   [13] Zbuduj wszystko od nowa
echo   [10] Generator HUD (nadpisuje hud.hud)
echo ----------------------------------------------------------------------------
echo Mozesz podac kilka celow po spacji, np.: "2 3 5". Potrzebne moduly buduja sie same.
echo ============================================================================
set "CHOICE="
set /p "CHOICE=Wpisz numer(y): "
if "%CHOICE%"=="" (
    echo Nie podano zadnej opcji!
    goto cleanup_fail
)

set "TARGETS="
set RUN_TESTS=0
set REBUILD=0
set GENERATE=0
for %%A in (%CHOICE%) do (
    set KNOWN=0
    if "%%A"=="0" set "TARGETS=!TARGETS! app hudeditor Game" & set KNOWN=1
    if "%%A"=="1" set "TARGETS=!TARGETS! Core PWidget Slate TextureEngine Engine Physichs SceneEditor Gameplay Game" & set KNOWN=1
    if "%%A"=="2" set "TARGETS=!TARGETS! app" & set KNOWN=1
    if "%%A"=="3" set "TARGETS=!TARGETS! Engine" & set KNOWN=1
    if "%%A"=="4" set "TARGETS=!TARGETS! TextureEngine" & set KNOWN=1
    if "%%A"=="5" set "TARGETS=!TARGETS! Core" & set KNOWN=1
    if "%%A"=="6" set "TARGETS=!TARGETS! PWidget" & set KNOWN=1
    if "%%A"=="7" set "TARGETS=!TARGETS! Slate" & set KNOWN=1
    if "%%A"=="8" set "TARGETS=!TARGETS! hudeditor" & set KNOWN=1
    if "%%A"=="9" set "TARGETS=!TARGETS! SceneEditor" & set KNOWN=1
    if "%%A"=="10" set GENERATE=1& set KNOWN=1
    if "%%A"=="11" set "TARGETS=!TARGETS! Physichs" & set KNOWN=1
    if "%%A"=="12" set RUN_TESTS=1& set KNOWN=1
    if "%%A"=="13" set REBUILD=1& set KNOWN=1
    if "!KNOWN!"=="0" (
        echo [BLAD] Nieznana opcja: %%A
        goto cleanup_fail
    )
)

if "%REBUILD%"=="1" (
    .\BppBuildTool.exe rebuild app hudeditor Game
    if errorlevel 1 goto cleanup_fail
)
if defined TARGETS (
    .\BppBuildTool.exe build %TARGETS%
    if errorlevel 1 goto cleanup_fail
)
if "%RUN_TESTS%"=="1" (
    .\BppBuildTool.exe test
    if errorlevel 1 goto cleanup_fail
)
if "%GENERATE%"=="1" (
    set "SURE="
    set /p "SURE=hud.hud zostanie zastapiony domyslnym. Wpisz TAK: "
    if /i "!SURE!"=="TAK" (
        .\BppBuildTool.exe run build_hud
        if errorlevel 1 goto cleanup_fail
    )
)
echo.
echo [OK] Gotowe.
pause
exit /b 0

rem Pierwsze uruchomienie: narzedzia sa kompilowane jednym poleceniem. Potem same sie aktualizuja.
:bootstrap
where g++ >nul 2>nul
if errorlevel 1 (
    echo [BLAD] Brak g++ w PATH. Zainstaluj MinGW-w64.
    exit /b 1
)
if not exist BppHeaderTool.exe (
    echo [INFO] Kompilacja BppHeaderTool.exe
    set "FILES="
    for %%F in (tools\HeaderTool\*.cpp) do set "FILES=!FILES! %%F"
    g++ -std=c++17 -O1 -static -Itools !FILES! -o BppHeaderTool.exe
    if errorlevel 1 exit /b 1
)
rem Starsze narzedzie moze nie znac nowych ustawien z BppEngine.project. Wtedy trzeba je zbudowac od nowa.
if exist BppBuildTool.exe .\BppBuildTool.exe list >nul 2>nul || del BppBuildTool.exe
if not exist BppBuildTool.exe (
    echo [INFO] Kompilacja BppBuildTool.exe
    set "FILES="
    for %%F in (tools\BuildTool\*.cpp) do set "FILES=!FILES! %%F"
    g++ -std=c++17 -O1 -static -Itools -Isrc !FILES! -o BppBuildTool.exe
    if errorlevel 1 exit /b 1
)
rem Podpowiadanie kodu w VS Code potrzebuje tych plikow.
if not exist .vscode\c_cpp_properties.json .\BppBuildTool.exe vscode >nul 2>nul
exit /b 0

:cleanup_fail
echo.
echo [BLAD] Budowanie nie powiodlo sie.
pause
exit /b 1
