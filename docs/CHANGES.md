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

## Klasy UserWidget, nowy wygląd i klawisze

- Każda zakładka HudEditora jest klasą dziedziczącą po `UserWidget`. Nowa zakładka dostaje pliki C++
  w `Engine/Content/UI`, a zmiana jej nazwy zmienia klasę, pliki i akcje.
- `InitHud` czyta `hud.hud` raz do pamięci. `CreateWidget<T>()` i `CreateWidget("Klasa")` tworzą z niej
  obiekt dokładnej klasy i łączą pola `BppProperty(BindWidget)`.
- Format v1707 przechowuje klasy widgetów. Nazwy dla edytora są w pliku `.names` obok.
- Nowy wygląd całego edytora: pasek narzędzi, outliner ze szczegółami, przeglądarka plików, menu i okna.
- Settings: siedem stron z wyszukiwarką, zapis do `Engine/Config/Studio.json`.
- Key Bindings: zmiana każdego skrótu, wykrywanie konfliktów, zapis do `Engine/Config/KeyBindings.json`.
- Programy testowe są w `Binaries/Tests`, DLL w `Binaries`, a biblioteki importowe w `Binaries/Lib`.
- Widok sceny: tryby Lit, Unlit i Normals, ekspozycja, światło otoczenia, wyłączane FXAA i wybór VSync.

## LOD, Edit Mode, ikony i pliki HUD

- Siatki: do 8 poziomów szczegółowości z nowymi wierzchołkami, przygotowanie w tle i pamięć podręczna na dysku.
- Tekstury: plik `.bc7` w wersji 2 ma wszystkie mniejsze rozmiary, a na karcie są tylko potrzebne. Stare pliki nadal działają.
- Occlusion culling, dokładniejsze pomijanie obiektów poza widokiem i wysyłanie tylko zmienionych siatek.
- Tab włącza Edit Mode: wierzchołki, krawędzie, ściany i ponad 20 narzędzi. Zmienione siatki zapisują się w scenie
  (`BPP_SCENE_2`), a starsze sceny nadal się otwierają.
- Obiekty: łączenie, kopie w rzędzie, lustro, środek obiektu, opuszczanie na podłogę i wpisywanie wartości podczas ruchu.
- Ikony to pliki PNG w `Engine/assets/icons`. Znaki z czcionki Windows usunięto.
- HudEditor zapisuje dwa pliki: `.hud` dla silnika i `.names` z nazwami. Dodano zapis pod dowolną nazwą, ostatnie pliki,
  zapis jednej zakładki i dodawanie zakładek z innego pliku. Silnik wczytuje wszystkie `.hud` z folderu.
- Ścieżki plików w Core są w UTF-8, więc działają polskie znaki w nazwach.

## Play, żywe skrypty, okna i modyfikatory

- Skrypty są osobnym modułem `Binaries/Game.dll`. Play buduje tylko zmienione pliki, a zapis w trakcie gry podmienia kod.
- Nowy moduł `Gameplay`: `AActor`, `APawn`, `ACharacter`, `UWorld`, `FVector`, `FMath`, dźwięk, zapis gry i poziomy.
- Skrypty działają tylko podczas Play. Klasy z `AActor` dodaje się do obiektów w Details, Scripts.
- Błąd w skrypcie zatrzymuje grę, a nie edytor.
- Klawisze gry w kodzie: `AddAction`, `AddAxis` i `BindKey` w `SetupInput`.
- Okna jak w Blenderze: podział, łączenie, zmiana rodzaju, okna nad innymi i przestrzenie robocze.
- Details ma pionowe zakładki. Fizykę dodaje się do obiektu, a nowa płaszczyzna nie ma już kolizji.
- 15 modyfikatorów siatek i plik sceny `BPP_SCENE_3`. Starsze sceny nadal się otwierają.
- `BppBuildTool vscode` włącza podpowiadanie kodu, a `docs/PROGRAMOWANIE.md` opisuje całe API.

## Gładkie krawędzie, cienie i optymalizacje z kodu

- FXAA przesuwało obraz w złą stronę krawędzi, więc prawie nie działało. Jest naprawione, a domyślnie działa MSAA 8x.
- Skala obrazu, wyostrzanie i dynamiczna rozdzielczość.
- Cienie słońca, niebo i mgła. Ustawia się je w Details, Scene, i zapisują się ze sceną.
- Materiały: kolor, chropowatość, metal, blask, przezroczystość i powtarzanie tekstury.
- Cząsteczki: ogień, dym, iskry, wybuch i śnieg, także bez kodu przez `AParticleEmitter`.
- Przezroczyste obiekty są rysowane od najdalszego.
- LOD z uśrednianych wierzchołków, płynne przejścia, zasięg rysowania i własne metody upraszczania.
- Strona Optimization i klasa `UOptimization`: 19 optymalizacji wyłączonych na początku.
- `SpawnActor<AActor>()` tworzy obiekt bez własnej klasy, a `DisableInput()` nie włącza się już samo z powrotem.
- Duże siatki przygotują się raz od nowa przy pierwszym uruchomieniu.

## Modele i jeden format assetów

- Import i eksport FBX, OBJ, GLB i STL oraz import glTF. FBX czyta biblioteka ufbx 0.25 (MIT). Pliki można przeciągać na okno.
- Wszystkie assety są w plikach `.bppasset`: tekstury, siatki, materiały, modele, sceny i dźwięki. Stare formaty nadal się otwierają.
- `FAssets` to jedno miejsce, które szuka i wczytuje assety. Zastąpiło trzy osobne w edytorze, skryptach i interfejsie.
- Skrypty i edytor używają tych samych funkcji sceny: `Create`, `Copy`, `SetTexture`, `SetMaterial`, `SetMeshAsset`, `AddModel`, `Wake`, `Ray`.
- Grupy obiektów (Ctrl+G) i zapisywanie zaznaczenia jako assetu.
- Brakująca tekstura lub model nie blokuje już otwarcia sceny.
- Pamięć karty graficznej przydziela jeden plik, `GpuMemory`, zamiast ośmiu kopii tego samego kodu.

## Projekty i gra bez edytora

- Każda gra jest projektem w swoim folderze: `Content`, `Source`, `Config`, `Saved` i `Binaries`. Silnik zostaje na swoim miejscu.
- `FProject` podaje wszystkie ścieżki edytorowi, grze, skryptom i HudEditorowi. Bez projektu działają foldery silnika.
- Alt+P uruchamia grę w osobnym oknie, a **Package game** tworzy gotową grę z assetami i wszystkimi DLL.
- Edytor i gotowa gra mają tę samą pętlę, sesję i ustawienia (`src/Runtime`).
- `BppBuildTool scripts --project` buduje skrypty w folderze projektu. Ścieżki mogą mieć spacje i polskie litery.
- Poziomy mają nazwy: **Save level as** tworzy kolejny, a pierwszy wybiera się w Game settings.
- Usunięto Project Input. Klawisze ustawia się w skrypcie, w `SetupInput`.
