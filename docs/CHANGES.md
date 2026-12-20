# Wprowadzone poprawki

## Struktura i renderer

- Kod podzielono na moduły `Core`, `PWidget`, `PWidgetRenderer`, `TextureEngine`,
  `Engine`, `App` i `HUDEditor`.
- Usunięto nieużywane duplikaty `Engine/Engine.cpp` i `objectsfiles`.
- Renderowanie zostało rozdzielone na `Engine/Renderer/SceneRenderer.cpp` (3D)
  i `Engine/Renderer/HudRenderer.cpp` (HUD).
- Typy `Vertex_hud`/`HudQuadData` przeniesiono do `PWidgetRenderer/Types.hpp`,
  a makra eksportu Engine do `Engine/Api.hpp`.
- Dodano cel `[8] hudeditor.exe` w `bat.bat`; edytor jest oknem Win32 i korzysta z `Core`, `PWidget` oraz `PWidgetRenderer` DLL.


## HUD editor expansion

- The editor now loads `Engine/assets/hud/hud.hud` through `InitHud`, handles
  empty/invalid files, and preserves widget IDs from v1500 records.
- Added auto-fitting Arial 10 px dropdowns and owner-drawn right-click menus,
  widget properties, bottom-positioned **Usuń**, left-button dragging and
  no-op clicks on empty canvas.
- Added common/type-specific property editing, event function signatures with
  default argument fields, and child widgets for panels, buttons, check boxes
  and string dropdowns.
- Event bindings are persisted in a companion `.events` file, leaving the HUD
  v1500 payload unchanged. Grid/box desired sizes are not invented in v1500;
  non-canvas sizing uses the serialized render scale.
- Target `[8]` now compiles `src/Engine/Hud/hud.cpp` into `hudeditor.exe` and
  still builds the required Core/PWidget/PWidgetRenderer DLLs.

## Poprawki błędów

- Naprawiono przesuwanie indeksów i offsetów przy dodawaniu wielu sześcianów.
- Dodano inicjalizację uchwytów Vulkan i obsługę błędów alokacji buforów.
- Ograniczono `updateObjects` do rzeczywiście zaalokowanej liczby rekordów.
- Usunięto nieużywaną, nieprawidłową ścieżkę tworzenia framebufferów w Engine;
  framebuffery należą do `FxaaPass`.
- Zainicjalizowano stage’e bariery layoutu obrazu i zabezpieczono cleanup po
  zmianie rozdzielczości przed podwójnym zniszczeniem uchwytów.
- Parser HUD sprawdza granice każdego pola i odrzuca uszkodzone rekordy.
- Naprawiono start `hudeditor.exe`: usunięto niepotrzebny import vtable
  `ITextEngine`, a wczytywanie fontu jest nieobowiązkowe i nie blokuje okna.
- Dodano `hudeditor.log` obok executable (z fallbackiem do katalogu tymczasowego)
  oraz logi `OutputDebugString` dla etapów startu i błędów Win32.
- Target `[8]` statycznie linkuje biblioteki runtime MinGW w edytorze i jego
  wymaganych DLL, ograniczając problemy z brakującymi runtime DLL. DLL edytora
  nie wymagają już GLFW, Vulkan ani shaderc przy ładowaniu.
- Naprawiono podwójną własność widgetów między `HudDraw` a `Panel`.
- Dodano kontrolę przepełnienia 16-bitowych indeksów w geometrii HUD i tekście.
- `ClearCpuBuffers` zachowuje pojemność zamiast alokować ponownie co klatkę.
- WinAPI zamyka uchwyty plików i sprawdza kompletność odczytu/zapisu.
- Dodano brakujący `include/stb/stb_image.h` i poprawiono jego include.

## Testy

- Kompilacja obiektowa modułów Windows: `Core`, `PWidget`, `PWidgetRenderer`,
  `Engine`, `TextureEngine`, `App`.
- Kompilacja `hudeditor.exe` jako Windows PE, również z `-Wall -Wextra`.
- Sprawdzono czysty cross-build `PWidget`, `PWidgetRenderer` i edytora po
  poprawkach startu oraz logowania; nie uruchamiano GUI bez Windowsa/Wine.
- Testy natywne parsera/hierarchii wszystkich 12 typów HUD, round-trip zapisu
  edytora do `InitHud`, konwersji/odtwarzania modelu widgetów oraz zapisu i
  odczytu `.events`. Testy natywne kolejki inputów, otwierania `ComboBoxString`
  i renderowania CPU HUD dotyczą wcześniejszego stanu kodu. Interaktywne testy
  okna wymagają uruchomienia na Windows.
