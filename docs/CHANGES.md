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
- Target `[8]` now builds a standalone `hudeditor.exe` with the HUD parser,
  widgets, renderer and required Core code; project DLLs are not required.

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
- Logowanie startu korzysta z `Core/Logger.cpp`; plik `hudeditor.log` jest
  tworzony obok executable (z fallbackiem do katalogu roboczego), a wiadomości
  są mirrorowane do `OutputDebugString`. Usunięto zbędne logi informacyjne,
  zostawiając kluczowe etapy `CreateUi` i błędy.
- Target `[8]` buduje samodzielny edytor ze statycznym runtime MinGW. Eliminuje
  to cross-DLL problemy `std::string`/`TArray` oraz zależności od projektowych
  DLL, GLFW, Vulkan i shaderc przy ładowaniu.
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
- Zweryfikowano samodzielny build `hudeditor.exe` bez importów projektowych DLL.
- Natywny test sekwencji tworzenia UI z ASan/UBSan przeszedł (canvas, tekst,
  obraz, 12 opcji combo i przycisk z etykietą).
- Testy natywne parsera/hierarchii wszystkich 12 typów HUD, round-trip zapisu
  edytora do `InitHud`, konwersji/odtwarzania modelu widgetów oraz zapisu i
  odczytu `.events`. Testy natywne kolejki inputów, otwierania `ComboBoxString`
  i renderowania CPU HUD dotyczą wcześniejszego stanu kodu. Interaktywne testy
  okna wymagają uruchomienia na Windows.

## HudEditor, UBT/UHT i systemy silnika

- `BppHeaderTool.exe` (UHT) i `BppBuildTool.exe` (UBT) zastępują polecenia g++ z `bat.bat`.
- Przyciski HUD wywołują funkcje po nazwie klasy i metody. Numery akcji i sprawdzanie `WidgetId`
  zostały usunięte, a starsze pliki są zamieniane przy wczytaniu.
- Slate: animacje, style, komendy ze skrótami, powiadomienia, konsola i nakładka profilera.
- Renderer: bufory na klatkę, cztery poziomy szczegółowości, pomijanie bardzo małych obiektów,
  pamięć podręczna shaderów i pomiar czasu GPU.
- Fizyka: drzewo AABB, usypianie, kapsuły i złącza.
- Rdzeń: profiler, graf zadań, alokatory, konsola, timery i obserwator plików.
- Nowa kamera nie zasłania już widoku własną ikoną od środka.
