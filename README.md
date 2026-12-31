# BPP Engine

Silnik 3D w C++17 na Windows i Vulkan. Ma edytor sceny, edytor interfejsu działający jak Widget Blueprint w Unreal Engine, fizykę, skrypty C++, refleksję i własny system budowania.

| Program | Do czego służy |
| --- | --- |
| `app.exe` | BPP Studio: scena, edycja siatek, fizyka, tekstury, skrypty i ustawienia. |
| `hudeditor.exe` | Edytor interfejsu. Każda zakładka to klasa dziedzicząca po `UserWidget`. |
| `BppBuildTool.exe` (UBT) | Buduje moduły opisane w plikach `*.build` i uruchamia testy. |
| `BppHeaderTool.exe` (UHT) | Czyta `BppClass()`, `BppFunction()` i `BppProperty()` i tworzy kod refleksji. |
| `Binaries/build_hud.exe` | Tworzy od nowa domyślny układ interfejsu. |
| `Binaries/build_docs.exe` | Odświeża listę funkcji w `docs/PROGRAMOWANIE.md`. |
| `Binaries/build_icons.exe` | Tworzy ikony PNG z rysunków SVG. |

## Spis treści

- [Szybki start](#szybki-start)
- [Projekty](#projekty)
- [Edytor sceny](#edytor-sceny)
- [Okna i przestrzenie robocze](#okna-i-przestrzenie-robocze)
- [Details: modyfikatory, fizyka i skrypty](#details-modyfikatory-fizyka-i-skrypty)
- [Modele i assety](#modele-i-assety)
- [Edit Mode](#edit-mode)
- [Ustawienia i klawisze](#ustawienia-i-klawisze)
- [1. Skrypty i Play](#1-skrypty-i-play)
- [2. Klawisze gry](#2-klawisze-gry)
- [3. Scena i obiekty](#3-scena-i-obiekty)
- [4. Kamera i światło](#4-kamera-i-światło)
- [5. Klawiatura, mysz i zdarzenia](#5-klawiatura-mysz-i-zdarzenia)
- [6. Fizyka](#6-fizyka)
- [7. HudEditor](#7-hudeditor)
- [8. Interfejs w C++](#8-interfejs-w-c)
- [9. Ikony](#9-ikony)
- [10. Slate](#10-slate)
- [11. Refleksja](#11-refleksja)
- [12. Renderer, LOD i tekstury](#12-renderer-lod-i-tekstury)
- [13. Systemy Core](#13-systemy-core)
- [14. Konsola i profiler](#14-konsola-i-profiler)
- [15. Budowanie i testy](#15-budowanie-i-testy)
- [16. Pliki i foldery](#16-pliki-i-foldery)
- [17. Ograniczenia](#17-ograniczenia)

## Szybki start

1. Uruchom `bat.bat` i wybierz `0`. Zbudują się wszystkie DLL, `app.exe` i `hudeditor.exe`.
2. Uruchom `app.exe`, wpisz nazwę i kliknij **Create project**. Szablon **Character** ma od razu postać, która chodzi i skacze.
3. Kliknij obiekt, naciśnij **G** i przesuń go myszą. **Tab** otwiera edycję siatki.
4. **F5** uruchamia grę ze skryptami i fizyką, **Shift+F5** przywraca scenę sprzed uruchomienia.
5. W przeglądarce plików wybierz **+ C++ class**, żeby dodać [pierwszy skrypt](#1-skrypty-i-play).

Wymagania: Windows x64, MinGW-w64 g++ (z `windres`), NASM, Vulkan SDK, GLFW i shaderc. Ścieżki do nich są w `BppEngine.project`. `app.exe --demo` pokazuje małą scenę z fizyką bez projektu.

## Projekty

Każda gra jest osobnym projektem w swoim folderze. Silnik zostaje tam, gdzie jest, i służy wszystkim projektom. Bez projektu edytor nie wpuści Cię do sceny.

```text
MojaGra/
  MojaGra.bppproject     nazwa, pierwszy poziom i okno gry
  Content/               assety i poziomy (.bppasset), okna z HudEditora (.hud)
  Source/                skrypty (.hpp i .cpp)
  Config/                wygląd gry, fizyka i jakość obrazu
  Saved/                 zapisy gry
  Binaries/              Game.dll i DLL, których używa gra
  Intermediate/          pliki kompilatora i kosz, można usunąć
```

- **Nowy projekt i otwieranie:** **File → Projects** (Ctrl+Shift+O). Edytor uruchamia się wtedy od nowa. Następnym razem sam otworzy ostatni projekt. Możesz też uruchomić `app.exe ścieżka\MojaGra.bppproject`.
- **Stare pliki:** opcja **Take scripts and assets from Engine/Content** kopiuje do projektu to, co było w silniku. Oryginały zostają.
- **Copy the DLLs:** po zbudowaniu skryptów kopiuje do `Binaries` tylko te DLL, których naprawdę używa Twoja gra. Własne biblioteki DLL też wrzuć do `Binaries`.
- **Poziomy:** Ctrl+S zapisuje otwarty poziom, a **Save level as** (Ctrl+Shift+S) tworzy kolejny.

**Granie bez edytora**

| Przycisk | Co robi |
| --- | --- |
| ▶ (F5) | Gra w oknie edytora. |
| Pad obok (Alt+P) | Gra w osobnym oknie, tak jak zobaczy ją gracz. Esc zamyka, F11 lub Alt+Enter włącza pełny ekran. |
| **File → Game settings → Package game** | Gotowa gra w wybranym folderze: `MojaGra.exe`, assety i wszystkie DLL. Działa bez silnika. |

W **Game settings** wybierzesz też tytuł okna, pierwszy poziom, rozmiar i pełny ekran. To samo bez okna edytora robi `app.exe MojaGra.bppproject --package folder`.

## Edytor sceny

Na początku po prawej jest lista obiektów (**Outliner**) i szczegóły zaznaczonego obiektu, na dole przeglądarka plików, a u góry menu i pasek narzędzi. Układ możesz [dowolnie zmienić](#okna-i-przestrzenie-robocze). Wszystkie klawisze poniżej to wartości domyślne. Zmienisz je w [ustawieniach](#ustawienia-i-klawisze).

**Zaznaczanie i edycja obiektów**

| Klawisz | Działanie |
| --- | --- |
| LPM, Shift+LPM | Zaznacza obiekt, dodaje do zaznaczenia lub z niego usuwa. |
| A / Alt+A | Zaznacza wszystko / nic. |
| G / R / S | Przesuwa, obraca, skaluje. LPM lub Enter zatwierdza, PPM lub Esc anuluje. |
| X, Y, Z w trakcie ruchu | Tylko ta oś. Z Shiftem wszystkie osie oprócz tej. |
| Ctrl+Shift+Tab | Przyciąganie do kroków z ustawień. |
| Alt+G / Alt+R / Alt+S | Zeruje pozycję i obrót, przywraca skalę 1. |
| Shift+D / Delete | Duplikuje / usuwa. |
| H / Shift+H / Alt+H | Ukrywa zaznaczone, ukrywa resztę, pokazuje wszystko. |
| Shift+A | Menu dodawania: siatki, światła, kamery, demo fizyki. |
| Ctrl+Z / Ctrl+Shift+Z lub Ctrl+Y | Cofa / ponawia. |
| Ctrl+S / Ctrl+O | Zapisuje / wczytuje otwarty poziom. |
| Ctrl+Shift+S | Zapisuje poziom pod nową nazwą. |
| Ctrl+Alt+B / H / F / R, X | Łączy obiekty: przegub, zawias, sztywno, lina. X usuwa złącza. |
| Q lub PPM | Menu obiektu. |
| B | Zaznaczanie prostokątem. Shift dodaje, Ctrl odejmuje. |
| Ctrl+J | Łączy zaznaczone siatki w jeden obiekt. |
| Shift+R | Kopie w rzędzie. Kółko zmienia ich liczbę. |
| Ctrl+A / Ctrl+Shift+C | Wtapia obrót i skalę w siatkę / przenosi środek obiektu na środek siatki. |
| Ctrl+M / End | Odbicie lustrzane w osi X / opuszcza obiekt na powierzchnię pod nim. |

W trakcie przesuwania, obracania i skalowania możesz wpisać dokładną wartość, np. **G**, **X**, `2`, Enter.

**Widok**

| Klawisz | Działanie |
| --- | --- |
| Środkowy przycisk myszy | Obraca widok, z Shiftem przesuwa. Kółko przybliża. |
| F lub Num . | Pokazuje zaznaczenie. |
| Home / Shift+Home | Widok początkowy / wszystkie obiekty. |
| Num 1, 3, 7, 9 | Przód, prawo, góra, przeciwna strona. |
| Num 2, 4, 6, 8 | Obrót o 15°. |
| Num 5 | Perspektywa lub widok ortogonalny. |
| C lub Num 0 | Widok z kamery sceny. |
| Alt+V | Lit, Unlit, Normals. |
| F5 / Shift+F5 / F6 | Gra: start i pauza / stop i powrót / jedna klatka. |
| Alt+P | Gra w osobnym oknie. |
| Ctrl+Spacja / Shift+Spacja | Powiększa okno pod myszą / pokazuje lub chowa przeglądarkę plików. |
| Ctrl+, / Ctrl+K / F1 | Ustawienia / klawisze / pomoc. |
| F3 / ~ | Profiler / konsola. |

- **Liczby** w panelu szczegółów wpiszesz po kliknięciu albo zmienisz, przeciągając po polu.
- **Tekstury:** w zakładce Material wybierz **Choose** albo **Import**. Obsługiwane są PNG, JPG, BMP, GIF (pierwsza klatka), TGA, PSD, HDR, PIC i PNM. Import tworzy plik `.bppasset` w folderze, który widać w przeglądarce.
- **Przeglądarka plików** pokazuje `Content` i `Source` projektu. Nowe klasy zawsze trafiają do `Source`. **Engine files** pokazuje cały folder Engine. Prawy przycisk myszy tworzy klasę lub folder, zmienia nazwę i usuwa. Zmiana nazwy klasy poprawia oba jej pliki, ale nie odwołania w innych plikach. Usunięte pliki trafiają do `Intermediate/Trash` w projekcie.

## Okna i przestrzenie robocze

Każde okno można zmienić, podzielić i połączyć, tak jak w Blenderze.

| Czynność | Jak |
| --- | --- |
| Zmiana rodzaju okna | Ikona po lewej w nagłówku: 3D Viewport, Outliner, Properties, Content Browser, Text Editor, Console, Statistics. |
| Zmiana rozmiaru | Przeciągnij krawędź między oknami. |
| Podział | Przeciągnij róg okna do środka. |
| Połączenie | Przeciągnij róg na sąsiednie okno. |
| Zamiana miejscami | Przeciągnij róg z Ctrl. |
| Powiększenie i powrót | Ctrl+Spacja lub dwuklik w nagłówek. |
| Pozostałe | Prawy przycisk na krawędzi albo **…** w nagłówku, także oderwanie okna nad pozostałe. |

- **Przestrzenie robocze** (Layout, Modeling, Scripting, Debug) są na górze. **+** dodaje nową, a prawy przycisk zmienia nazwę, powiela, usuwa i przywraca układ. Ctrl+PageUp i Ctrl+PageDown przełączają.
- **Text Editor** otwiera i zapisuje (Ctrl+S) pliki projektu. Dwuklik na pliku otwiera go tam, jeśli to okno jest widoczne, a z Ctrl w VS Code.
- Widok 3D może być tylko jeden. Wybranie go w innym oknie zamienia oba miejscami.
- Układ zapisuje się w `Engine/Config/Layout.json`.

## Details: modyfikatory, fizyka i skrypty

Zakładki są po lewej stronie panelu:

| Zakładka | Zawartość |
| --- | --- |
| Object | Nazwa, widoczność, położenie, obrót, skala, tagi. |
| Modifiers | Lista modyfikatorów. |
| Physics | Najpierw dodajesz fizykę: Rigid body, Static collider, Kinematic body, Trigger lub Character. Bez niej obiekt nie spada i nie zderza się. |
| Joints | Złącza obiektu, ich ograniczenia, silnik i siła zerwania. |
| Material | Tekstura i jej powtarzanie, kolor, chropowatość, metal, blask, przezroczystość i cienie. |
| Mesh | Poziomy szczegółowości, cieniowanie, środek i statystyki siatki. |
| Scripts | Klasy C++ na obiekcie i ich pola. W trakcie Play zmieniasz działające wartości. |
| Light, Camera | Lampa i kamera. |
| Scene | Grawitacja, słońce, niebo, mgła i zawartość sceny. |

**Modyfikatory** zmieniają wygląd siatki bez niszczenia oryginału. Możesz je wyłączać, przestawiać, powielać i zapisać na stałe przyciskiem **Apply**. Działają po kolei, od góry do dołu.

| Grupa | Modyfikatory |
| --- | --- |
| Tworzenie | Array, Mirror, Subdivision Surface, Bevel, Solidify, Screw, Wireframe, Triangulate, Weld, Decimate |
| Odkształcanie | Simple Deform (Twist, Bend, Taper, Stretch), Displace, Cast, Smooth |
| Cieniowanie | Smooth by Angle |

## Modele i assety

**Import** (Ctrl+I, albo przeciągnij plik na okno programu) przyjmuje:

| Rodzaj | Formaty |
| --- | --- |
| Modele | `.fbx`, `.obj`, `.gltf`, `.glb`, `.stl` |
| Obrazy | PNG, JPG, BMP, GIF, TGA, PSD, HDR, PIC, PNM |
| Dźwięki | `.wav` |

Model od razu pojawia się w scenie. Jego części są grupą: klik zaznacza całość, Alt+klik jedną część. Ctrl+G tworzy grupę, Ctrl+Shift+G ją rozwiązuje.

**Eksport** (Ctrl+E) zapisuje zaznaczone obiekty albo całą scenę jako `.fbx`, `.glb`, `.obj` lub `.stl`, razem z materiałami i teksturami. Prawy przycisk na assecie → **Export asset** zapisuje sam asset, teksturę jako `.png`, a dźwięk jako `.wav`.

**Jeden format: `.bppasset`.** Wszystkie assety zapisują się tak samo: tekstury, siatki, materiały, modele, sceny i dźwięki. Plik jest paczką, więc `Auto.fbx` daje jeden `Auto.bppasset` ze wszystkim w środku. Dane są skompresowane bez strat i mają sumy kontrolne. Karta graficzna doczytuje tylko potrzebne rozmiary tekstur.

- Dwuklik na assecie: model trafia do sceny, tekstura i materiał na zaznaczony obiekt, scena się otwiera, dźwięk gra.
- **File → Save selection as asset** zapisuje zaznaczone obiekty jako model, a **Save material** wygląd obiektu.
- Ponowny import pliku o tej samej nazwie podmienia asset.
- Stare pliki `.bc7`, `.wav` i `.scene` nadal działają. **File → Convert old files** zamienia je na `.bppasset`, a oryginały przenosi do kosza projektu.

FBX czyta biblioteka [ufbx](https://github.com/ufbx/ufbx) (licencja MIT, `third_party/ufbx`). Szkielety, animacje oraz mapy normalnych, chropowatości i metalu nie są importowane, a program mówi o tym po imporcie.

## Edit Mode

**Tab** przełącza zaznaczoną siatkę między Object Mode i Edit Mode, jak w Blenderze. Pod nazwą trybu są narzędzia i liczba zaznaczonych elementów.

| Zaznaczanie | Klawisz |
| --- | --- |
| Wierzchołki / krawędzie / ściany | 1 / 2 / 3 |
| Element, dodanie do zaznaczenia | LPM, Shift+LPM |
| Prostokąt | B lub przeciąganie |
| Pętla / pierścień krawędzi | Alt+LPM / Ctrl+Alt+LPM |
| Wszystko / nic / odwrócenie | A / Alt+A / Ctrl+I |
| Połączone części: pod myszą / z zaznaczeniem | L / Ctrl+L |
| Większe / mniejsze zaznaczenie | Ctrl+Num + / Ctrl+Num − |
| X-ray: elementy z tyłu | Alt+Z |

| Edycja | Klawisz |
| --- | --- |
| Przesuwanie, obrót, skala, osie, wpisywanie wartości | G, R, S jak dla obiektów |
| Wzdłuż normalnych | Alt+S |
| Wyciąganie / każda ściana osobno | E / Alt+E |
| Wstawianie ściany / każda osobno | I / Alt+I |
| Fazowanie krawędzi / wierzchołków | Ctrl+B / Ctrl+Shift+B |
| Cięcie pętlą (Loop Cut) | Ctrl+R |
| Podział | W |
| Scalanie: menu / w środku / po odległości | M / Alt+M / Shift+M |
| Wypełnianie dziury lub nowa ściana | F |
| Połączenie wierzchołków krawędzią | J |
| Usuwanie: menu / według trybu | X / Delete |
| Usunięcie bez dziury (Dissolve) | Ctrl+X |
| Powielenie / wydzielenie do nowego obiektu | Shift+D / P |
| Naprawa / odwrócenie normalnych | Shift+N / Alt+N |
| Trójkąty / czworokąty | Ctrl+T / Alt+J |
| Nowe ułożenie tekstury | U |
| Edycja proporcjonalna, kółko zmienia zasięg | O |
| Menu wszystkich narzędzi | Q lub PPM |

Cofanie w Edit Mode ma własną historię, a po wyjściu cała edycja jest jednym krokiem sceny. Zmienione siatki zapisują się w pliku sceny (`BPP_SCENE_3`). Starsze sceny nadal się otwierają. W fizyce edytowana siatka jest prostopadłościanem, a okrągła kulą.

## Ustawienia i klawisze

Ustawienia (Ctrl+,) mają wyszukiwarkę wszystkich opcji. Zmiana działa od razu, a strzałka obok przywraca wartość domyślną.

| Strona | Opcje |
| --- | --- |
| General | Budowanie skryptów po zapisie, autozapis i jego odstęp, liczba kroków cofania, powiadomienia, hot reload, opóźnienie podpowiedzi. |
| Key Bindings | Wszystkie skróty: po lewej nazwa funkcji, po prawej klawisz. |
| Viewport | Pole widzenia, zasięg, czułość i odwrócenie myszy, przycisk obrotu, kroki przyciągania. |
| Rendering | Wygładzanie krawędzi, skala obrazu, cienie, tryb widoku, ekspozycja, światło otoczenia, podświetlenie zaznaczenia, tło, LOD i tekstury. |
| Physics | Grawitacja, tempo czasu, iteracje, podkroki, próg odbicia, usypianie. |
| Interface | Zakładka Details, rozmiar kafelków, wskazówki, licznik FPS. |
| Performance | Synchronizacja pionowa, limit klatek, liczba wątków. |
| Optimization | Dodatkowe optymalizacje, na początku wyłączone. |

**Zmiana klawisza:** kliknij klawisz po prawej i naciśnij nowy. Delete usuwa przypisanie, Esc anuluje. Jeśli klawisz był zajęty, poprzednia funkcja go traci, a edytor to zgłasza.

Opcje są w `Engine/Config/Studio.json`, układ okien w `Engine/Config/Layout.json`, klawisze w `Engine/Config/KeyBindings.json`, a zmienne konsoli w `Engine/Config/Engine.ini`. Wygląd gry, fizyka i limit klatek należą do projektu i są w jego `Config/Game.json` i `Config/Engine.ini`.

## 1. Skrypty i Play

Pełny opis programowania, z przykładami i listą prawie wszystkich funkcji, jest w osobnym pliku: **[docs/PROGRAMOWANIE.md](docs/PROGRAMOWANIE.md)**.

1. W przeglądarce plików kliknij **+ C++ class**, wpisz nazwę i wybierz rodzaj: Object, Character, Whole game lub Window.
2. Napisz kod w VS Code i zapisz. Skrypt zbuduje się w tle w około 2 sekundy.
3. Dodaj klasę do obiektu w **Details → Scripts** i naciśnij **F5**.

```cpp
#pragma once
#include "Gameplay/Game.hpp"

BppClass()
class Spinner : public AActor {
public:
    BppProperty(Min=0, Max=720)
    float Speed = 90;                                  // Do ustawienia w Details.
protected:
    void Tick(float DeltaTime) override { AddActorWorldRotation({0, Speed * DeltaTime, 0}); }
};
```

- **Skrypty działają tylko podczas Play.** Shift+F5 lub Esc kończy grę i przywraca scenę.
- **Zmiana kodu w trakcie gry** działa bez jej przerywania. Wartości pól `BppProperty()` zostają.
- **Błąd w skrypcie** zatrzymuje grę, ale nie edytor. Błąd kompilacji pokazuje plik i linię.
- **Gotowa postać:** dodaj `ACharacter` do kapsuły. Chodzi, skacze i ma kamerę bez pisania kodu.

## 2. Klawisze gry

Klawisze ustawiasz w skrypcie, w funkcji `SetupInput(FInputComponent& Input)`:

| Funkcja | Do czego |
| --- | --- |
| `Input.AddAction("Jump", {EKeys::SpaceBar})` | Klawisze akcji. Zastępują poprzednie. |
| `Input.BindAction("Jump", IE_Pressed, this, &Player::Jump)` | Funkcja wywoływana po naciśnięciu. |
| `Input.AddAxis("MoveForward", {{EKeys::W, 1.f}, {EKeys::S, -1.f}})` | Klawisze osi z wartościami, także `EKeys::MouseX`, `MouseY` i `MouseWheelAxis`. |
| `Input.BindAxis("MoveForward", this, &Player::MoveForward)` | Funkcja wywoływana co klatkę z wartością osi. |
| `Input.BindKey(EKeys::R, IE_Pressed, this, &Player::Reload)` | Klawisz bez nazwy. |

Gotowe nazwy: `Jump`, `Sprint`, `Fire`, `Use`, `MoveForward`, `MoveRight`, `Turn`, `LookUp` i `Zoom`.

## 3. Scena i obiekty

Nagłówek `SceneEditor/SceneEditor.hpp`, klasa `BPP::SceneEditor::Scene`. Obiekt o indeksie `i` to `objects[i]`, `components[i]` i `names[i]`. Scena mieści 2048 obiektów.

| Funkcja | Działanie |
| --- | --- |
| `Add(primitive, texture)` | Dodaje i zaznacza obiekt przy celu kamery. Zwraca false, gdy brak miejsca. |
| `Remove(i)`, `DeleteSelected()`, `DuplicateSelected()` | Usuwanie i kopiowanie. |
| `Find(name)`, `IndexOf(uid)` | Indeks obiektu lub −1. `components[i].uid` nie zmienia się po usunięciu innych obiektów. |
| `Rename(i, name)`, `Unique(name)` | Nazwy bez powtórzeń. |
| `Select(i, extend)`, `active` | Zaznaczanie. `Select(-1, false)` czyści zaznaczenie. |
| `Translate`, `Rotate`, `Scale`, `SetComponent(kind, axis, value)`, `ClearTransform(kind)` | Zmiana zaznaczonych obiektów. Obrót w stopniach. |
| `Begin(kind, mouse)`, `Constrain(axis)`, `Drag(mouse, w, h)`, `Finish(cancel)` | Interaktywne przesuwanie. |
| `Pick(x, y, w, h)` | Obiekt pod kursorem lub −1. |
| `SetHidden`, `HideSelected`, `UnhideAll` | Widoczność. Ukryty obiekt nadal ma fizykę. |
| `Checkpoint()`, `Undo()`, `Redo()` | Historia. Wywołaj `Checkpoint()` przed własną zmianą. |
| `BeginPlay()`, `StopPlay()`, `Step(dt)` | Zapamiętanie sceny, powrót i krok fizyki. |
| `Impulse`, `SetVelocity`, `Raycast`, `Overlap`, `Connect` | [Fizyka](#6-fizyka). |

`Primitive`: `Cube`, `Sphere`, `Plane`, `Cylinder`, `Cone`, `Torus`, `Capsule`, `Light`, `Camera`. Osie X, Y, Z mają numery 0, 1, 2, a Y wskazuje w górę.

| Pole `objects[i].data` | Znaczenie |
| --- | --- |
| `position`, `rotation`, `scale` | Położenie, obrót XYZ w stopniach, skala. |
| `texturePair` | Tekstura GPU. `UINT32_MAX` oznacza brak. |
| `radius` | Promień do pomijania niewidocznych obiektów. |
| `selected` | 1, gdy obiekt jest zaznaczony. |

Po własnej zmianie `data` ustaw `scene->dataDirty = true`, a po zmianie wierzchołków lub liczby obiektów `scene->geometryDirty = true`. Metody sceny robią to same.

```cpp
using namespace BPP::SceneEditor;
scene->Add(Primitive::Cube);
scene->Translate({1, 0, 0});
scene->Rotate({0, 90, 0});
scene->SetComponent(Transform::Move, 1, 3.f);
```
**Siatki w kodzie.** `EditMesh` z `SceneEditor/MeshEdit.hpp` ma wierzchołki, krawędzie i ściany o dowolnej liczbie boków oraz wszystkie operacje z Edit Mode:

```cpp
#include "SceneEditor/MeshEdit.hpp"

auto mesh = std::make_shared<BPP::SceneEditor::EditMesh>(*scene->Mesh(i));   // Kopia do edycji.
mesh->SelectAll(true);
mesh->Subdivide();
scene->Checkpoint();                 // Żeby Ctrl+Z cofnęło zmianę.
scene->SetMesh(i, mesh);             // False, gdy wyszłoby ponad 65535 wierzchołków.
```

Inne metody sceny: `JoinSelected`, `CenterOrigins`, `ApplyTransforms`, `MirrorSelected`, `ShadeSelected`, `DropSelected`.

## 4. Kamera i światło

`scene->camera` ma pola `target`, `yaw`, `pitch` (radiany), `distance`, `fov`, `farPlane`, `ortho` i `sensitivity`.

| Metoda | Działanie |
| --- | --- |
| `Position()`, `Forward()`, `View()`, `Projection(aspect)` | Położenie, kierunek i macierze. |
| `Orbit(dx,dy)`, `Turn(yaw,pitch)`, `Pan(dx,dy,height)`, `Zoom(steps)` | Ruch kamery. |
| `Align(axis)` | 1 przód, 3 prawo, 7 góra. Ujemne wartości to przeciwna strona. |

- **Kamera sceny** (Add → Camera: Standard 45°, Wide 80°, Telephoto 25°) patrzy wzdłuż lokalnej osi −Z. Kąt jest w `components[i].fov`.
- **Światło punktowe** (Add → Light) ma w `components[i]` pola `color`, `power` i `range`. Renderer liczy do ośmiu lamp. Lampy nie rzucają cieni.
- **Słońce** (Details → Scene, w kodzie `scene->environment`) świeci na wszystko i rzuca cienie. Domyślnie działa tylko wtedy, gdy scena nie ma lamp. Opcja **With lamps** to zmienia.
- **Niebo i mgła** są w tym samym miejscu. Zapisują się razem ze sceną.

## 5. Klawiatura, mysz i zdarzenia

Nagłówek `Core/Events/Events.hpp` (również przez Script.hpp).

| Funkcja | Działanie |
| --- | --- |
| `IsInputKeyDown(key)` | Czy klawisz jest trzymany. |
| `WasInputKeyJustPressed(key)` | Czy został wciśnięty w ostatniej obsłudze zdarzeń. |
| `WasInputKeyJustReleased(key)` | Czy został puszczony. |
| `GetMousePosition()` | Zwraca `FMousePosition` z polami `x` i `y` w pikselach obszaru klienta na wątku obsługującym wejście. |
| `GetInputAxisValue(name)` | Oblicza wartość nazwanej osi. |
| `RequestExit()` | Zleca zamknięcie aplikacji. |

Klawisze: `EKeys::W`, `EKeys::SpaceBar`, `EKeys::Escape`, `EKeys::LeftMouseButton` itd. Zdarzenia: `IE_Pressed` i `IE_Released`. `FInputChord(EModifierKey::Control, EKeys::S)` określa Ctrl+S. Dopasowanie modyfikatorów jest dokładne.

### FInputComponent

Komponent powinien być polem klasy. Destruktor automatycznie usuwa jego powiązania. Funkcje Bind zwracają uchwyt `FInputBindingHandle`.

| Metoda | Callback |
| --- | --- |
| `BindKey(chord,event,...)` | void() lub dla myszy void(int32_t x,int32_t y). |
| `BindMouseButton(button,event,...)` | void(int32_t x,int32_t y). |
| `BindMouseMove(...)` | void(int32_t x,int32_t y). |
| `BindMouseWheel(...)` | void(int32_t delta), 120 jednostek to standardowy krok. |
| `BindWindowEvent(event,...)` | void(uint64_t data). |
| `AddAction(name,{chords})` | Bez callbacku. Akcja ma dokładnie te klawisze. |
| `AddAxis(name,{{key,scale}})` | Bez callbacku. Oś ma dokładnie te klawisze. |
| `BindAction(name,event,...)` | void() lub void(int32_t x,int32_t y). |
| `BindAxis(name,...)` | void(float value), wywoływane przy obsłudze osi. |
| `RemoveBinding(handle)` | Usuwa powiązanie, zwraca bool. |
| `RemoveAll(object)` | Usuwa powiązania wskazanego obiektu z komponentu. |
| `ClearBindings()` | Usuwa wszystkie powiązania komponentu. |
| `GetNumBindings()` | Zwraca ich liczbę. |

Zamiast `this, &Player::SpawnCube` można przekazać lambdę, np. `input.BindKey(EKeys::F2, IE_Pressed, [this]{ SpawnCube(); });`.

### FInputSettings

| Metoda statyczna | Działanie |
| --- | --- |
| `AddActionMapping(name,chord)` | Przypisuje klawisz do akcji. |
| `RemoveActionMapping(name,chord)` | Usuwa przypisanie akcji. |
| `ClearActionMapping(name)` | Usuwa wszystkie klawisze akcji. |
| `AddAxisMapping(name,key,scale=1)` | Przypisuje klawisz i jego mnożnik do osi. |
| `RemoveAxisMapping(name,key)` | Usuwa przypisanie klawisza osi. |
| `ClearAxisMapping(name)` | Usuwa wszystkie klawisze osi. |
| `SetKeyValue(key,value)` | Ruch klawisza takiego jak `EKeys::MouseX`, dodawany do osi. |
| `ClearMappings()` | Czyści globalne mapowania. |

```cpp
// OnStart
FInputSettings::AddAxisMapping("Forward", EKeys::W, 1.f);
FInputSettings::AddAxisMapping("Forward", EKeys::S, -1.f);

// OnUpdate
float movement = GetInputAxisValue("Forward") * dt * 2.f;
```

Wejście jest współdzielone z edytorem. Unikaj kolizji z jego skrótami, np. G, R, S, A.

## 6. Fizyka

`Physichs.dll` liczy bryły sztywne krokiem 1/120 s. Używa drzewa AABB, pamięta impulsy między krokami i usypia nieruchome obiekty.

| Pole `scene->components[i].body` | Znaczenie |
| --- | --- |
| `motion` | `Disabled`, `Static`, `Dynamic`, `Kinematic`. Kinematyczny pcha inne, ale nie reaguje na siły. |
| `mass`, `bounce`, `friction`, `gravityScale` | Masa, odbicie, tarcie, siła grawitacji. |
| `velocity`, `angularVelocity`, `linearDamping`, `angularDamping` | Ruch i tłumienie. |
| `lockRotation`, `trigger` | Blokada obrotu. Trigger zgłasza kontakt bez odbicia. |
| `grounded`, `sleeping` | Stan po ostatnim kroku. |

- **Kształty:** kula, kapsuła (wzdłuż lokalnej osi Y) i obrócony prostopadłościan dla pozostałych siatek. Otwór torusa jest więc w fizyce wypełniony.
- **Kontakty:** `scene->contacts` to wszystkie pary z ostatniego kroku, `scene->beginContacts` tylko nowe. Wpis ma `a`, `b`, `point`, `normal`, `impulse` i `trigger`.
- **Złącza:** `scene->Connect(Physics::JointType::Hinge, a, b, anchor, axis)`. Typy to `Ball`, `Hinge`, `Fixed` i `Distance` (pręt, lina, sprężyna). `b = -1` łączy ze światem. Zwraca uchwyt, przez który `scene->world.FindJoint(handle)` daje dostęp do silnika zawiasu, sztywności i siły zerwania.
- **Dokładność:** `scene->physics` ma liczbę iteracji, podkroków i progi. Są też w ustawieniach.
- **Bez sceny:** `BPP::Physics::World` z `Physichs/Physichs.hpp` działa samodzielnie na tablicy `Collider`.

## 7. HudEditor

**File → HudEditor** albo dwuklik na pliku `.hud` w przeglądarce. Okna gry zapisują się w `Content/UI` projektu. Bez projektu `hudeditor.exe` otwiera okna samego edytora. Działa jak Widget Blueprint: **każda zakładka na górze to osobna klasa dziedzicząca po `UserWidget`**. Korzeń drzewa pokazuje ją jako `SettingsWindow : StudioWindow`.

**Nowe okno**

1. Kliknij **+**, wpisz nazwę i naciśnij Enter. „My inventory” utworzy klasę `MyInventory`.
2. Prawym przyciskiem w obszarze projektu wybierz **Add** i dodaj pierwszy widget, np. CanvasPanel. Kolejne dodasz przez **+** w drzewie.
3. Ctrl+S zapisze układ i utworzy `Source/UI/MyInventory.hpp` i `.cpp`. Okno działa też bez tego kodu.
4. Zaznacz przycisk, kliknij **OnClicked** i wybierz `Open window: My inventory`.

Prawy przycisk na zakładce zmienia nazwę okna razem z klasą, plikami C++ i akcjami, które je otwierają. **−** usuwa zakładkę, ale zostawia pliki C++. Ctrl+Z cofa także to.

**Pliki**

Możesz mieć dowolnie wiele plików `.hud`. Każdy zapis tworzy **dwa pliki**:

| Plik | Zawartość |
| --- | --- |
| `nazwa.hud` | To, czego potrzebuje silnik: klasy, widgety, układ i akcje. |
| `nazwa.names` | Nazwy widgetów i teksty zakładek dla HudEditora. Silnik go nie czyta. Bez niego układ działa, ale w drzewie widać typy zamiast nazw. |

Jest jeden wyjątek. Jeśli kod C++ szuka widgetu po nazwie, ta jedna nazwa trafia też do `.hud`. Odpowiada za to pole **Is Variable** w Properties, tak jak w Unreal. Nazwy z `BppProperty(BindWidget)` włączają je same.

| Menu File | Działanie |
| --- | --- |
| Save (Ctrl+S), Save as (Ctrl+Shift+S), Save a copy | Zapis. Poprzednia wersja trafia do `build/Backup`. |
| Open (Ctrl+O), New (Ctrl+N), Recent, Reload from disk | Otwieranie. |
| Save this tab as a file | Zapisuje jedną klasę do osobnego pliku. |
| Add tabs from a file | Dodaje klasy z innego pliku. Powtórzone dostają nową nazwę. |

`app.exe` wczytuje `Engine/assets/hud/hud.hud` i wszystkie inne `.hud` z tego folderu. Gdy klasa jest w dwóch plikach, wygrywa `hud.hud`. Pliki z innych folderów wczytaj w C++ przez `FWidgetLibrary::Get().Add(plik)`.

**Klawisze**

| Klawisz | Działanie |
| --- | --- |
| LPM, Shift+LPM, przeciąganie | Zaznacza, dodaje do grupy, przesuwa. |
| Strzałki, z Shiftem | Przesuwa o krok / o większy krok. |
| Ctrl+C / X / V / D, Delete | Kopiuje, wycina, wkleja, duplikuje, usuwa. |
| Ctrl+A / Ctrl+L / Ctrl+H | Zaznacza rodzeństwo, blokuje, ukrywa w edytorze. |
| [ i ], z Ctrl | Kolejność rysowania o jeden / na sam spód lub wierzch. |
| F / Ctrl+0 / Ctrl+1 | Pokazuje zaznaczenie / cały ekran / 100%. |
| Ctrl+F / F2 | Szuka w drzewie / zmienia nazwę. |
| F4 / F5 | Pokazuje ukryte widgety / podgląd interaktywny. |

Menu **Align** wyrównuje i rozkłada grupę. **Snap** i **Grid** włączają przyciąganie i siatkę. W drzewie przeciągnij widget na zielony **+**, żeby zmienić rodzica. Podgląd nie wywołuje funkcji gry, tylko wypisuje je na dole.

**Funkcje pod przyciskami**

Przycisk przechowuje klasę, funkcję i argumenty, a kliknięcie wywołuje ją bezpośrednio, bez sprawdzania ID. Oznacz metodę i zbuduj `app.exe`, a pojawi się na liście:

```cpp
BppClass()
class Player : public BppScript {
public:
    BppFunction(Category="Gracz", Tooltip="Leczy gracza")
    void Heal(int amount);
};
```

- Funkcja klasy zakładki działa na oknie, w którym jest przycisk.
- `StudioUI` i skrypty projektu są podłączone same. Inny obiekt podłącz przez `BPP::FHudReflection::BindInstance("Nazwa", obiekt)` i odłącz przez `UnbindInstance("Nazwa")` przed zniszczeniem.
- Zdarzenia: OnClicked, OnPressed, OnReleased, OnHovered, OnUnhovered, OnCheckStateChanged, OnValueChanged, OnTextChanged, OnTextCommitted, OnSelectionChanged, OnOpening, OnScrolled i inne zależne od widgetu. Zdarzenie z wartością przekazuje ją jako pierwszy argument.

Starsze pliki `.hud` nadal się otwierają: zakresy ID stają się klasami, a numery akcji nazwami funkcji. Ekran główny `app.exe` wymaga jednak widgetów o określonych nazwach, więc bardzo starego układu edytora nie przyjmie. Domyślny utworzysz opcją 10 w `bat.bat`.

## 8. Interfejs w C++

Pliki `.hud` są czytane z dysku raz, przy starcie, i zostają w pamięci. `CreateWidget` niczego nie czyta. Tworzy z pamięci obiekt dokładnie tej klasy.

```cpp
// Source/UI/MyInventory.hpp
#include "PWidget/Widgets.hpp"
#include "Core/ReflectionMarkers.hpp"

BppClass()
class MyInventory : public BPP::UserWidget {
public:
    BppProperty(BindWidget)            // Widget o nazwie Title i typie TextBlock.
    BPP::TextBlock* Title = nullptr;

    BppFunction()                      // Do wyboru w OnClicked.
    void Close() { RemoveFromParent(); }
protected:
    void NativeConstruct() override { Title->SetText("Plecak"); }
};
```

```cpp
#include "Engine/Hud/WidgetLibrary.hpp"

auto page = BPP::CreateWidget<MyInventory>();         // Typ z C++.
auto other = BPP::CreateWidget("SettingsWindow");     // Nazwa klasy, wynik ma jej dokładny typ.
page->AddToViewport(20);                              // Większa liczba jest bliżej użytkownika.
page->RemoveFromParent();
```

| Element | Działanie |
| --- | --- |
| `BppProperty(BindWidget)` | Łączy pole z widgetem o tej samej nazwie. `BindWidgetOptional` pozwala, żeby go brakowało. |
| `NativeOnInitialized` | Raz, gdy widgety istnieją i pola są połączone. |
| `NativeConstruct`, `NativeTick(s)`, `NativeDestruct` | Pojawienie się na ekranie, każda klatka, zniknięcie. |
| `GetWidget<T>("Nazwa")` | Szuka widgetu z włączonym Is Variable. |
| `GetClassName()`, `IsA("Klasa")` | Dokładna klasa i dziedziczenie. |
| `MissingWidgets` | Nazwy, których brakuje w układzie. Takiego okna nie pokazuj. |
| `RebuildTree()` | Po dodaniu lub usunięciu widgetów w kodzie. |
| `Viewport::Get().Invalidate()` | Odświeża ekran po zmianie właściwości. |

Zachowaj zwrócony `unique_ptr` przez cały czas wyświetlania.

| Funkcja plików | Działanie |
| --- | --- |
| `InitHud(plik)` | Wczytuje jeden plik. Uszkodzony nie usuwa klas z pamięci. |
| `InitHudFolder(plik)` | Wczytuje plik główny i pozostałe `.hud` z jego folderu. |
| `FWidgetLibrary::Get()` | `Add`, `ClassNames`, `FindClass`, `Documents` i licznik odczytów `FileReads()`. |
| `LoadHudDocument`, `SaveHudDocument` | Odczyt `.hud` i zapis pary `.hud` + `.names`. |
| `LoadHudNames(plik, dokument)` | Dodaje nazwy z `.names`. Używa tego tylko edytor. |
| `DestroyHud()` | Usuwa klasy z pamięci. |

**Widgety**

| Grupa | Klasy |
| --- | --- |
| Układ | CanvasPanel, HorizontalBox, VerticalBox, GridPanel, UniformGridPanel, Overlay, SizeBox, ScaleBox, WrapBox, ScrollBox, Splitter, ExpandableArea, TabControl, WidgetSwitcher, Border, Spacer, Separator, UserWidget |
| Podstawowe | Button, TextBlock, RichTextBlock, Hyperlink, Image, ProgressBar, Throbber, CircularThrobber |
| Pola | CheckBox, ComboBoxString, EditableTextBox, MultiLineEditableTextBox, SpinBox, Slider, RadialSlider, SegmentedControl, ColorPicker, InputKeySelector, MenuAnchor |
| Listy | ListView, TreeView |
| Optymalizacja | InvalidationBox (pamięta układ), RetainerBox (rysuje dzieci do tekstury co kilka klatek) |

W CanvasPanel dziecko ma kotwice, pozycję i rozmiar. W pozostałych układach używa `BoxSlot` z odstępem, wyrównaniem i wypełnieniem. Deklaracje są w `PWidget/Pannels.hpp` i `PWidget/Widgets.hpp`.

## 9. Ikony

Każda ikona to plik PNG w `Engine/assets/icons`. Używasz jej po nazwie pliku bez `.png`, np. `save`.

**Własna ikona:** wrzuć `nazwa.png` do folderu (biały kształt na przezroczystym tle, najlepiej 96×96). W HudEditorze wybierz ją w polu **Icon** przyciskiem **Choose icon** albo użyj w C++:

```cpp
image->SetIcon("nazwa");
button->SetIcon("save");
```

- **Kolor i rozmiar:** ikonę barwi `ColorAndOpacity`. Rozmiar to rozmiar widgetu Image lub `IconSize` przycisku. Kolorowe PNG też działają.
- **Gdzie działają:** Image, Button i EditableTextBox (`Icon`), ListView i TreeView (`ItemIcons`), MenuAnchor (`ItemIcons`), ComboBoxString i SegmentedControl (`OptionIcons`), TabControl (`TabIcons`).
- **Podmiana pliku** jest widoczna od razu w działającym programie.
- **Brakujący plik** to jeden wpis w logu i przekreślony różowy kwadrat.
- **Wbudowane ikony** powstają z rysunków SVG w `Engine/assets/icons/source`. Po zmianie rysunku zbuduj cel `build_icons` i uruchom `Binaries/build_icons.exe`. Program nadpisuje tylko PNG, które mają swój SVG.

Wszystkie ikony trafiają do jednej tekstury (`Slate/Icons.hpp`), więc nie wymagają dodatkowych wywołań rysowania. Małe mają kopię w dokładnym rozmiarze w pikselach i pozostają ostre.

## 10. Slate

`Slate.dll` rysuje interfejs i rozdziela zdarzenia myszy i klawiatury.

| Nagłówek | Zawartość |
| --- | --- |
| `Slate/Application.hpp` | `FSlateApplication`: mysz, klawiatura, fokus, przeciąganie, listy rozwijane i podpowiedzi. |
| `Slate/Declarative.hpp` | Budowanie UI w kodzie przez `SNew<T>()`. |
| `Slate/Animation.hpp` | Krzywe, 26 rodzajów wygładzania, sprężyny i animacje właściwości. Gotowe: FadeIn, FadeOut, PopIn, SlideIn, Shake. |
| `Slate/Style.hpp` | Nazwane style z dziedziczeniem i kolorami, wczytywane z JSON. |
| `Slate/Commands.hpp` | Komendy ze skrótami, konfliktami i zapisem zmian. |
| `Slate/Notifications.hpp` | Powiadomienia w rogu, także z paskiem postępu i przyciskiem. |
| `Slate/DevTools.hpp` | Okno konsoli i nakładka profilera. |
| `Slate/Painter.hpp` | Prostokąty, tekst, linie i obrazy dla własnych widgetów. |

```cpp
using namespace BPP;
using namespace BPP::Slate;
auto page = SNew<VerticalBox>()
    .Child(SText("Zapisać zmiany?"))
    .Child(SNew<Button>().On(EHudEventSlot::OnClicked, [] { Save(); }).Child(SText("Zapisz")));
canvas->AddChildToCanvas(page.Take());

FWidgetAnimator::Get().Play(FWidgetAnimation::PopIn(), *window);
FNotificationManager::Get().Add("Zapisano", ENotification::Success);
```

## 11. Refleksja

Nagłówki `Core/Reflection.hpp` i, jako ostatni, `Core/ReflectionMarkers.hpp`. UHT czyta znaczniki, więc kompilator ich nie widzi.

| Znacznik | Działanie |
| --- | --- |
| `BppClass(Abstract, Category="…")` | Rejestruje klasę przed `main()`. |
| `BppFunction(Category="…", Tooltip="…", Opens="Klasa")` | Udostępnia publiczną metodę. `Opens` mówi HudEditorowi, które okno się otworzy. |
| `BppProperty(Min=0, Max=1)` | Udostępnia pole z ograniczeniem wartości. |
| `BppProperty(BindWidget)` | Łączy pole z widgetem. |
| `BppEnum()` | Rejestruje nazwy wartości. |

Argumenty i wynik funkcji to liczby, `bool`, tekst, typy wyliczeniowe lub wskaźnik. Komentarz nad znacznikiem staje się podpowiedzią.

```cpp
const auto* fn = BppClassRegistry::Get().FindFunction("Player", "Heal");
BppValue args[] = {25};
if (fn) fn->Call(player, args, 1);

const auto* type = BppClassRegistry::Get().FindClass("Player");
if (const auto* speed = type->FindProperty("Speed")) speed->Set(player, BppValue(4.5f));
```

`IsChildOf(klasa, "Baza")` sprawdza dziedziczenie, a `FindEnum("Nazwa")` zwraca wartości typu wyliczeniowego. Kod budowany bez UHT może użyć makr `BPP_CLASS`, `BPP_IMPLEMENT_CLASS` i `BPP_FUNCTION`.

## 12. Renderer, LOD i tekstury

Karta graficzna sama pomija niewidoczne obiekty i wybiera poziom szczegółowości. Wszystkie obiekty rysuje kilka poleceń pośrednich.

**Siatki.** Silnik sam tworzy do 8 uproszczonych wersji każdej siatki. Upraszczanie patrzy na kształt, normalne i ułożenie tekstury i może tworzyć nowe wierzchołki w najlepszych miejscach. Szwy, ostre krawędzie i brzegi zostają. Poziom jest dobierany tak, żeby błąd na ekranie był mniejszy niż `r.LodPixels` (domyślnie 1 piksel). Duże siatki przygotowują się w tle, a wynik trafia do `build/Cache/meshes`.

**Tekstury.** Plik zawiera wszystkie mniejsze rozmiary, każdy osobno. W pamięci karty są tylko te, które widać: dalekie obiekty używają małych tekstur. Po przekroczeniu `r.TextureBudgetMB` wszystkie tekstury zmniejszają się razem. Dla starych plików mniejsze rozmiary powstają w tle w `build/Cache/textures`, a Twoje pliki się nie zmieniają.

**Gładkie krawędzie.** Domyślnie działa MSAA 8x: każdy piksel na krawędzi jest średnią z ośmiu próbek. Średni błąd koloru na krawędziach w teście (0 to obraz idealny):

| Tryb | Błąd |
| --- | --- |
| Bez wygładzania | 18,8 |
| FXAA | 6,2 |
| MSAA 2x / 4x / 8x | 10,6 / 6,1 / 3,8 |

Na słabszej karcie wybierz MSAA 4x albo FXAA (Settings → Rendering → Smooth edges). Interfejs jest rysowany osobno, więc tekst pozostaje ostry.

**Cienie.** Słońce ma do czterech map cieni, od ostrej blisko kamery do szerokich w oddali. Każda ma własne pomijanie obiektów i poziom szczegółowości.

**Wyłączone na początku**, do włączenia w Settings → Optimization, konsoli lub kodzie. Przykłady i pełna lista są w [docs/PROGRAMOWANIE.md](docs/PROGRAMOWANIE.md):

- `r.DynamicResolution` zmniejsza liczbę pikseli sceny, gdy karta nie nadąża za `r.TargetFps`.
- `r.DepthPrepass` najpierw rysuje samą głębię, więc każdy piksel jest oświetlany raz. 200 ścian z 8 lampami: 40 → 15 ms.
- `r.ShadowInterval` odświeża dalekie cienie co kilka klatek.
- `r.LodMethod 1` upraszcza dalekie siatki przez łączenie wierzchołków w ich średniej pozycji, a `r.LodTransition 1` przesuwa je płynnie zamiast skokowo.
- Skrypty i fizyka na wielu rdzeniach, rzadszy `Tick` w oddali, pula obiektów i oszczędzanie w tle.

Zmierzone na i7-8700K, w milisekundach na klatkę:

| Opcja | Przed → po |
| --- | --- |
| `g.TickByDistance`, 1500 aktorów | 3,3 → 0,4 |
| `g.ParallelTick`, rój 1500 aktorów | 5,8 → 1,4 |
| `p.Parallel`, 100 ruchomych stosów | 19,5 → 5,9 |
| `p.ReuseResting`, 1500 leżących pudeł | 5,3 → 2,0 |
| Pula zamiast tworzenia, 20 obiektów na klatkę | 0,80 → 0,13 |

**Pozostałe optymalizacje**

- **Occlusion culling:** obiekty zasłonięte przez inne nie są rysowane. Tryb automatyczny mierzy czas i włącza test tylko wtedy, gdy się opłaca.
- **Zmiana sceny** wysyła na kartę tylko nowe siatki, a przesuwanie wierzchołków w Edit Mode tylko te wierzchołki.
- **Bufory** są osobne dla każdej klatki, więc zmiany nie czekają na kartę graficzną. Shadery i pipeline'y mają pamięć podręczną.
- **InvalidationBox i RetainerBox** ograniczają pracę interfejsu.

Czas rysowania sceny na GTX 1080 w 1920×1080, przed ostatnią przebudową LOD i po niej:

| Scena | Czas GPU | Trójkąty |
| --- | --- | --- |
| 2048 szczegółowych kul z bliska | 1,32 → ok. 0,19 ms | 10,7 mln → 1,07 mln |
| Te same kule z daleka | 1,4 → ok. 0,10 ms | 11,6 mln → 0,55 mln |
| Ulica w mieście | 1,05 → ok. 0,12 ms | 8,1 mln → 0,61 mln |
| 200 ścian jedna za drugą, 8 świateł | 30,2 → ok. 0,4 ms | (tylko occlusion culling) |

W zamian siatki z poziomami zajmują więcej pamięci (kula testowa ok. 1,5 raza więcej wierzchołków), a pierwsze przygotowanie siatki o 24 tys. trójkątów trwa ok. 0,3 s.

| Element API | Działanie |
| --- | --- |
| `BppEngine::rebuildScene(objects, hud)` | Po zmianie siatek lub liczby obiektów. |
| `BppEngine::updateObjects(objects)` | Po zmianie położenia, tekstury lub zaznaczenia. |
| `BppEngine::updateMesh(i, vertices)` | Szybka zmiana wierzchołków obiektu z `editing = true`. False oznacza, że potrzebne jest `rebuildScene`. |
| `FAssets::Get()` | Jedno miejsce dla wszystkich assetów: `Texture`, `Mesh`, `Material`, `Model`, `Scene`, `Sound`, `List`. Używają go edytor, sceny, interfejs i skrypty. |
| `UAssetTools` | `Import`, `Export`, `ExportObjects`, `SaveObjects`, `ConvertOldFiles`. |
| `sceneStats` | Widoczne i zasłonięte obiekty, trójkąty i poziomy. |
| `BPP::Mesh::Cook`, `SimplifySeries` | Przygotowanie i upraszczanie siatek (`Engine/Renderer/MeshOptimizer.hpp`, `MeshSimplifier.hpp`). |
| `LoadImageFile`, `AddTexture`, `EncodePng` | Obrazy i tekstury (`TextureEngine/TextureLoader.hpp`). |
| `BuildTextureFile`, `ReadTextureLevels`, `HalveImage` | Praca na poziomach tekstur (`TextureEngine/TextureChain.hpp`). |

Walidacja Vulkan zapisuje błędy użycia karty graficznej w logu. Zmienna środowiskowa `BPP_VALIDATION=0` ją wyłącza, a wersja Shipping nigdy jej nie używa.

## 13. Systemy Core

| Nagłówek | Zawartość |
| --- | --- |
| `Core/Systems/TaskGraph.hpp` | `FTaskGraph::Run(nazwa, praca, {po})`: zadania w tle z zależnościami. `RunOnMainThread` dla GPU i widgetów. |
| `Core/Systems/Timers.hpp` | `FTimerManager::Get().SetTimer(funkcja, sekundy, powtarzaj)`. |
| `Core/Systems/Memory.hpp` | `FArena` dla danych jednej klatki, `TPool<T>` ze stałymi adresami i bezpiecznymi uchwytami. |
| `Core/Systems/FileWatcher.hpp` | Zgłasza zmiany plików w folderze. |
| `Core/Systems/Console.hpp`, `Profiler.hpp` | [Konsola i profiler](#14-konsola-i-profiler). |
| `Core/Json.hpp` | `FJson`: odczyt, zmiana i zapis JSON. |
| `Core/Value.hpp` | `BppValue`: bool, liczba, tekst lub wskaźnik z zamianą typów. |
| `Core/Containers/array.hpp` | `TArray`, `RingArray` i mapa `Keymapfinder`. |
| `Core/Logger/Logger.hpp` | `LOG_OUT(tekst, true)`, `LOG_WARN(tekst, true)`, `LOG_ERR(tekst)`. `NDEBUG` je wyłącza. |
| `Core/Core.h` | Okna, zdarzenia, pliki, sterta i wątki: `NwxCreateWindow`, `NwxPollEvents`, `NwxReadFile`, `NwxReadfileMapped`, `NwxWriteFile` i inne. Ścieżki są w UTF-8. |

`NwxFor` dzieli jedną pętlę między wątki i wraca, gdy wszystkie skończą. Zadania muszą zapisywać rozłączne dane i nie rzucać wyjątków. Liczbę wątków ustawisz przez `NwxSetWorkers` lub w ustawieniach (0 oznacza pracę bez dodatkowych wątków).

```cpp
auto load = FTaskGraph::Run("Load", [&] { data = Load(path); });
auto parse = FTaskGraph::Run("Parse", [&] { Parse(data); }, {load});
parse.Wait();

FTimerManager::Get().SetTimer([this] { SpawnCube(); }, 2.0, true);
```

## 14. Konsola i profiler

Klawisz `~` otwiera konsolę. Tab uzupełnia nazwy, strzałki pokazują poprzednie linie, a `help` wypisuje wszystko. Sama nazwa zmiennej pokazuje jej wartość, a nazwa z wartością ją zmienia. Każda funkcja `StudioUI` to komenda `Studio.<Nazwa>`, a każdy skrót ma komendę o swojej nazwie.

| Zmienna | Znaczenie |
| --- | --- |
| `r.LodPixels`, `r.MinPixels` | Dopuszczalny błąd uproszczonej siatki i najmniejszy rysowany obiekt, w pikselach. |
| `r.TextureStreaming`, `r.TextureBudgetMB` | Trzymanie w pamięci tylko widocznych rozmiarów i limit pamięci. |
| `r.TextureBias`, `r.MaxTextureSize` | 1 zmniejsza wszystkie tekstury o połowę; największy bok w pikselach. |
| `r.Anisotropy` | Ostrość tekstur pod kątem, od 1 do 16. |
| `r.Occlusion` | Pomijanie zasłoniętych: 0 nigdy, 1 automatycznie, 2 zawsze. |
| `r.MSAA`, `r.FXAA` | Próbki na piksel (1, 2, 4, 8) i wygładzanie gotowego obrazu, gdy `r.MSAA` to 1. |
| `r.RenderScale`, `r.Sharpen` | Rozdzielczość sceny (2 to najlepsza jakość, 0,5 rysuje ćwierć pikseli) i wyostrzanie. |
| `r.DynamicResolution`, `r.TargetFps`, `r.MinRenderScale` | Automatyczna rozdzielczość, docelowe klatki i najniższa skala. |
| `r.DepthPrepass` | Najpierw sama głębia. |
| `r.LodMethod`, `r.LodTransition`, `r.LodBias`, `r.MaxDrawDistance` | Sposób upraszczania (1 to średnia pozycja), płynne przejście, przesunięcie poziomów i zasięg rysowania. |
| `optimize battery`, `balanced`, `performance`, `off` | Gotowe zestawy optymalizacji. |
| `r.Shadows`, `r.ShadowSize`, `r.ShadowCascades`, `r.ShadowDistance`, `r.ShadowSoftness`, `r.ShadowInterval` | Cienie słońca: włączenie, rozmiar i liczba map, zasięg, miękkość, odświeżanie. |
| `r.Textures`, `r.Stats` | Polecenia: lista tekstur i statystyki sceny. |
| `p.TimeScale` | Tempo fizyki i skryptów. |
| `app.HotReload` | Ponowne wczytanie interfejsu, ikon i shaderów po zmianie plików. |

```cpp
static TConsoleVariable<float> CVarSpeed("game.Speed", 4.f, "Prędkość gracza", ConsoleSave, 0, 20);
position += direction * *CVarSpeed * dt;
```

**F3** pokazuje czasy procesora i karty graficznej. Własny fragment zmierzysz przez `BPP_PROFILE_SCOPE("Nazwa")` lub `BPP_PROFILE_FUNCTION()`, a liczbę pokażesz przez `FProfiler::Get().SetCounter`. `BeginCapture()` i `EndCapture(plik)` zapisują przebieg dla ui.perfetto.dev.

## 15. Budowanie i testy

`bat.bat` przy pierwszym uruchomieniu kompiluje UHT i UBT, a potem same się aktualizują. `bat.bat build app` działa bez menu.

```text
BppBuildTool build                         app.exe, hudeditor.exe, BppGame.exe i ich moduły
BppBuildTool build app --config Debug      jeden cel (Release, Debug lub Shipping)
BppBuildTool run app -- --demo             zbuduj i uruchom z argumentami
BppBuildTool test                          zbuduj i uruchom wszystkie testy
BppBuildTool test core-tests --no-gpu      wybrane testy
BppBuildTool rebuild | clean               od nowa / usuń zbudowane pliki
BppBuildTool scripts --project MojaGra     tylko skrypty projektu (folder lub plik .bppproject)
BppBuildTool vscode [--project MojaGra]    podpowiadanie, zadania i skróty kodu dla VS Code
BppBuildTool list | graph | commands       cele, graf modułów, compile_commands.json
```

Opcje: `-j N` (liczba zadań), `-v` (powód każdego kroku), `--keep-going`, `--dry-run`, `--timing`. UBT kompiluje tylko to, co się zmieniło.

Nowy moduł to sekcja w pliku `*.build` w `src` lub `tools`:

```ini
[MojModul]
Type = SharedLibrary
Sources = *.cpp
Depends = Core
Defines = MOJMODUL_EXPORTS
Reflect = src/MojModul
```

`Type` to `SharedLibrary`, `Program` lub `Test`. Inne klucze: Requires, PublicDefines, Includes, Libraries, CompilerFlags, LinkerFlags, Scripts, Windowed, OptimizeAlways, NeedsGpu, RunArguments, Category, OutputFolder, PrecompiledHeader.

| Opcja bat.bat | Cel |
| --- | --- |
| 0 / 1 | Wszystko / wszystkie DLL. |
| 2 / 8 | `app.exe` / `hudeditor.exe`. |
| 3, 4, 5, 6, 7, 9, 11 | Engine, TextureEngine, Core, PWidget, Slate, SceneEditor, Physichs. |
| 12 / 13 | Testy / budowa od nowa. |
| 10 | Domyślny `hud.hud`. Kopia starego trafia do `build/Backup`, a Twoje własne zakładki zostają. |

`app.exe --smoke-test` sam przechodzi przez interfejs, demo i zmianę kamery i kończy po 110 klatkach.

| Testy | Co sprawdzają |
| --- | --- |
| core-tests, reflection-tests, script-tests, workspace-tests | Systemy Core, UHT, pliki klas, konwersja tekstur. |
| physics-tests, mesh-tests, scene-editor-tests | Fizyka, siatki i LOD, operacje na scenie. |
| modifier-tests, area-tests | Modyfikatory, plik sceny w wersji 3 i układ okien. |
| gameplay-tests | Aktorzy, świat, klawisze, podmiana kodu i błędy skryptów. |
| slate-tests, widget-library-tests, hud-history-tests | Slate, klasy widgetów, HudEditor. |
| slate-gpu-tests | Bufory na prawdziwej karcie graficznej. |
| simplify-tests, texture-tests | Upraszczanie siatek i poziomy tekstur. |
| project-tests | Tworzenie i otwieranie projektów, ścieżki i pierwszeństwo assetów projektu. |
| asset-tests | Format `.bppasset` oraz import i eksport każdego typu modelu. Z nazwami plików jako argumentami pokazuje, co z nich odczytano. |
| lod-tests, optimization-tests | Średnie pozycje wierzchołków i optymalizacje z kodu. `optimization-tests.exe --bench` mierzy każdą z nich. |
| renderer-gpu-tests | Gładkość krawędzi, cienie, materiały, LOD, occlusion culling i streaming na prawdziwej karcie. `edges` lub `light` uruchamia tylko tę część. |
| icon-tests | Wczytywanie ikon, tekstura zbiorcza, brakujące pliki. |
| mesh-edit-tests | Wszystkie operacje Edit Mode i setki losowych edycji. |

## 16. Pliki i foldery

```text
app.exe, hudeditor.exe   programy
BppGame.exe              gra bez edytora, pakowanie robi z niego MojaGra.exe
Binaries/                DLL i narzędzia, Lib/ biblioteki importowe, Tests/ testy
Engine/Config/           ustawienia, klawisze edytora, zmienne konsoli, lista projektów
Engine/Content/          assety silnika dostępne w każdym projekcie
Engine/assets/hud/       okna edytora: pliki .hud i .names
Engine/assets/icons/     ikony PNG, source/ rysunki SVG
Engine/assets/texture/   tekstury .bc7 ze starszych wersji
third_party/ufbx/        biblioteka do FBX (MIT)
Engine/assets/Fonts/     fonty
src/App/                 BPP Studio: funkcje, skróty, ustawienia, generator interfejsu
src/App/UI/              klasy okien edytora
src/Runtime/             pętla programu, sesja gry i ustawienia wspólne dla edytora i gotowej gry
src/Core/                refleksja, wejście, Win32, logowanie i systemy
src/Gameplay/            klasy dla gier: AActor, UWorld, ACharacter
src/SceneEditor/         scena, kamera i edycja siatek
src/Physichs/            fizyka
src/Engine/              Vulkan, obiekty, pliki .hud, renderer, antyaliasing
src/PWidget/             widgety i układ
src/Slate/               rysowanie i obsługa interfejsu
src/TextureEngine/       konwersja tekstur
src/HUDEditor/           HudEditor
src/shaders/             shadery kompilowane podczas działania
src/Tests/               testy
tools/                   UHT, UBT i pozostałe narzędzia
build/                   pliki pośrednie, pamięć podręczna, Backup/ i Trash/
```

Więcej o sterowaniu: [docs/SCENE_EDITOR.md](docs/SCENE_EDITOR.md). Lista zmian: [docs/CHANGES.md](docs/CHANGES.md).

## 17. Ograniczenia

- Nie ma padów ani animacji szkieletowych.
- Gotowa gra potrzebuje karty graficznej z Vulkan i Windows x64.
- Nieskończona pętla w skrypcie zawiesza cały program.
- Zapis sceny nie obejmuje historii zmian.
- Cienie rzuca tylko słońce, a przezroczyste obiekty i cząsteczki ich nie rzucają.
- Metal odbija niebo, a nie inne obiekty.
- Bardzo szybkie obiekty mogą przeniknąć przez cienkie powierzchnie.
- Import dużego obrazu wstrzymuje interfejs do końca konwersji.
- Edit Mode nie ma noża (Knife), przesuwania krawędzi (Edge Slide) ani fazowania z wieloma segmentami.
- Jedna siatka może mieć najwyżej 65535 wierzchołków.
- Zmiana poziomu LOD jest natychmiastowa, dopóki nie włączysz `r.LodTransition`.
- Renderer był sprawdzany tylko na karcie NVIDIA GTX 1080.
