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

## Poprawki błędów

- Naprawiono przesuwanie indeksów i offsetów przy dodawaniu wielu sześcianów.
- Dodano inicjalizację uchwytów Vulkan i obsługę błędów alokacji buforów.
- Ograniczono `updateObjects` do rzeczywiście zaalokowanej liczby rekordów.
- Usunięto nieużywaną, nieprawidłową ścieżkę tworzenia framebufferów w Engine;
  framebuffery należą do `FxaaPass`.
- Zainicjalizowano stage’e bariery layoutu obrazu i zabezpieczono cleanup po
  zmianie rozdzielczości przed podwójnym zniszczeniem uchwytów.
- Parser HUD sprawdza granice każdego pola i odrzuca uszkodzone rekordy.
- Naprawiono podwójną własność widgetów między `HudDraw` a `Panel`.
- Dodano kontrolę przepełnienia 16-bitowych indeksów w geometrii HUD i tekście.
- `ClearCpuBuffers` zachowuje pojemność zamiast alokować ponownie co klatkę.
- WinAPI zamyka uchwyty plików i sprawdza kompletność odczytu/zapisu.
- Dodano brakujący `include/stb/stb_image.h` i poprawiono jego include.

## Testy

- Kompilacja obiektowa modułów Windows: `Core`, `PWidget`, `PWidgetRenderer`,
  `Engine`, `TextureEngine`, `App`.
- Kompilacja `hudeditor.exe` jako Windows PE.
- Testy natywne kolejki inputów, otwierania `ComboBoxString` oraz renderowania
  CPU HUD. Interaktywne testy okna wymagają uruchomienia na Windows.
