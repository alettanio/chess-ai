# BPP Engine — programowanie w C++17

## Szybki start

Zbuduj projekt opcją `0` w `bat.bat` i uruchom `app.exe --demo`. Po wylądowaniu kuli naciśnij spację. F5 przełącza pauzę, a Shift+F5 przywraca stan sprzed symulacji i czyści historię zmian. Przejdź do [pierwszego skryptu](#1-pierwszy-skrypt), żeby dodać sterowanie.

**Ctrl+S** zapisuje bieżący układ do `Engine/Content/Studio.scene`, zastępując poprzedni zapis. **Ctrl+O** wczytuje ten plik i zastępuje otwartą scenę. W menu File służą do tego Save i Load. Plik przechowuje parametry obiektów wbudowanych, fizyki, kamery i świateł. Tekstury BC7 pozostają w katalogu tekstur. Zachowaj je razem ze sceną. Stan klas C++ i historia edycji nie są zapisywane.

| Skrót w widoku 3D | Działanie |
| --- | --- |
| Shift+D | Duplikuje zaznaczenie i rozpoczyna przesuwanie. Esc pozostawia kopię na miejscu. |
| Ctrl+Z / Ctrl+Shift+Z | Cofa lub ponawia edycję, do 24 wpisów. |
| Delete | Usuwa zaznaczone obiekty, jeżeli na scenie pozostanie przynajmniej jeden. |
| H / Shift+H / Alt+H | Ukrywa zaznaczone, izoluje zaznaczenie lub przywraca widoczność. Ukrycie nie wyłącza fizyki. |
| Alt+G / Alt+R / Alt+S | Zeruje pozycję lub obrót albo przywraca skalę jednostkową. |
| Ctrl+Shift+Tab | Włącza skoki przesunięcia o 0,25 jednostki, obrotu o 15° i skali o 0,1. |
| Numpad 5 / 0 | Zmienia projekcję edytora lub włącza podgląd kamery. |
| Numpad 2, 4, 6, 8 / 9 | Obraca widok o 15° lub pokazuje obiekt z przeciwnej strony. |
| Shift+Home | Kadruje widoczne obiekty. |

## Edytor i ustawienia

- Podczas orbitowania lub panoramowania środkowym przyciskiem myszy kursor przechodzi na przeciwległy brzeg widoku 3D. Panele edytora pozostają poza obszarem nawigacji.
- Po G, R lub S wybierz X, Y, Z albo Shift z jedną z tych liter. Sam klawisz ogranicza ruch do osi. Shift wyłącza wskazaną oś, np. Shift+Z zostawia X oraz Y. Prowadnice mają kolory czerwony (X), zielony (Y) i niebieski (Z). Powtórzenie skrótu usuwa blokadę.
- Panel po lewej ma zakładki **Details** i **Textures**. Wybierz siatkę i **Textures → Choose texture** albo **File → Import image**. W przeglądarce przycisk Parent folder przechodzi wyżej, a w katalogu głównym dysku dostępne są inne dyski. Lista obsługuje m.in. PNG, JPG, BMP, GIF, TGA, PSD, HDR, PIC i PNM. Dekoder stb_image odczytuje RGBA8, w przypadku animacji pierwszą klatkę. Kompresja BC7 zapisuje osobny plik w `Engine/assets/texture`. Import z zaznaczoną siatką od razu przypisuje jej teksturę. Clear assignment usuwa przypisanie bez kasowania pliku.
- **File → Settings** otwiera okno rysowane przez HUD. Przeciągnij je za pasek tytułowy. Wpisz np. workers lub fps w polu Search. **General** reguluje liczbę wątków, czułość myszy i stronę panelu. **Graphics** przełącza licznik i limit klatek. Ustawienia obowiązują do zamknięcia programu.
- Edytor pokazuje jedno okno narzędziowe naraz, zamykane przez Esc lub X. Pomoc F1 i obsługa klas C++ również używają HUD-u. Dla niezależnych okien systemowych Core udostępnia `NwxCreateToolWindow` z procedurą WNDPROC i kontekstem przekazywanym w WM_NCCREATE. Aplikacja odpowiada za narysowanie wnętrza i zniszczenie okna.

### Praca wielowątkowa

Core współdzieli kolejkę zadań przez `NwxFor`. Funkcja wraca po zakończeniu całej partii. Zadania powinny zapisywać rozłączne dane i nie rzucać wyjątków. `NwxSetWorkers(0)` przełącza obliczenia na wątek wywołujący. Domyślna liczba pracowników wynosi maksymalnie cztery. Limit to liczba dostępnych fizycznych rdzeni w grupie procesora minus jeden. System przydziela każdemu pracownikowi oddzielny rdzeń przez SetThreadAffinityMask.

Kolejka obsługuje kompresję BC7, pakowanie większych siatek, testy trafień w większych scenach i przygotowanie brył kolizji. Pętla zdarzeń, skrypty, rozwiązywanie zderzeń i operacje Vulkan pozostają sekwencyjne. Import dużego obrazu może więc wstrzymać interfejs do końca konwersji.

Po aktualizacji całego zestawu bibliotek wybierz `0` w `bat.bat`. Opcja `10` zastępuje HUD domyślną wersją. Zachowaj kopię własnego układu przed użyciem tej opcji.

## Kamera, światło i fizyka

Uruchom `app.exe --demo` lub wybierz **Add → Physics demo**. Po wylądowaniu kuli naciśnij spację. F5 wstrzymuje i wznawia symulację, C przełącza widok, a F1 wyświetla pomoc. Demo dodaje cztery obiekty do bieżącej sceny. Pauza zachowuje ich pozycje.

- **G** przesuwa zaznaczenie w płaszczyźnie ekranu na głębokości aktywnego obiektu. X, Y lub Z włącza ograniczenie do osi świata. Ponowne naciśnięcie tej samej litery przywraca ruch w płaszczyźnie ekranu.
- **Środkowy przycisk myszy** pozwala obrócić widok o pełne 360° także w pionie. **Home** przywraca widok początkowy bez zmiany czułości.
- **Add → Camera** tworzy kamerę w aktualnej pozycji i orientacji widoku. Wybierz Standard (45°), Wide (80°) lub Telephoto (25°). Zaznacz kamerę, ustaw jej pozycję i obrót, a przyciskami −/+ zmień pole widzenia. Kamera patrzy wzdłuż lokalnej osi −Z.
- **Add → Light** dodaje światło punktowe w wariancie domyślnym, ciepłym lub chłodnym. Płaska ikona słońca jest widoczna wyłącznie w edytorze. Przyciski −/+ zmieniają moc. W skrypcie użyj pól `color`, `power` i `range` w `scene->components[i]`. Renderer obsługuje osiem świateł punktowych bez cieni. Gdy nie ma świateł, używa domyślnego oświetlenia kierunkowego.
- **Body** przełącza tryb obiektu między wyłączonym, statycznym, dynamicznym i kinematycznym. Płaszczyzna jest domyślnie statyczna. Współczynnik odbicia B zmienisz przyciskami −/+. Przy zderzeniu obowiązuje mniejsza z dwóch wartości.
- **Physichs.dll** używa kroku 1/120 s, do ośmiu podkroków, tarcia i impulsów obrotowych. Kule mają kolizję sferyczną o promieniu wyznaczonym przez największą składową skali. Pozostałe siatki mają obrócone prostopadłościany, więc także otwór torusa jest wypełniony w fizyce. Bardzo szybkie obiekty mogą przeniknąć przez cienkie powierzchnie.

`scene->Find("JumpBall")` zwraca indeks lub −1. Indeks odpowiada temu samemu elementowi w `objects`, `components` i `names`. Dodawaj obiekty przez `Scene::Add`. Przykład impulsu po naciśnięciu spacji znajdziesz w [gameloop.cpp](Engine/Content/gameloop.cpp).

Dołączony HUD zawiera nowe przyciski. `app.exe --smoke-test` uruchamia demo, zmienia kamerę po 30 klatkach i kończy pracę po 90 klatkach.

Silnik Windows/Vulkan z edytorem sceny BPP Studio, systemem HUD, wejściem, refleksją i skryptami C++.

## 1. Pierwszy skrypt

1. Uruchom `app.exe` i otwórz Content Browser.
2. Kliknij prawym przyciskiem w `Engine/Content` i wybierz **New C++ class** na pasku akcji, który pojawi się w tym samym panelu. Esc wraca do listy plików.
3. Podaj nazwę klasy, np. `Player`. Powstaną `Player.hpp` oraz `Player.cpp`.
4. Kliknij klasę, aby otworzyć plik CPP. Shift + kliknięcie otwiera HPP.
5. Po zmianie kodu zamknij aplikację, uruchom `bat.bat` i wybierz `2`.

### Player.hpp

```cpp
#pragma once
#include "Core/Script.hpp"

BppClass()
class Player : public BppScript {
public:
    BppFunction()
    void OnStart() override;
    void OnUpdate(float dt) override;

    BppFunction()
    void SpawnCube();

private:
    size_t objectIndex = 0;
    FInputComponent input;
};
```

### Player.cpp

```cpp
#include "Player.hpp"
#include "SceneEditor/SceneEditor.hpp"

void Player::OnStart() {
    SpawnCube();
    input.BindKey(EKeys::F2, IE_Pressed, this, &Player::SpawnCube);
}

void Player::SpawnCube() {
    if (scene->Add(BPP::SceneEditor::Primitive::Cube)) {
        objectIndex = scene->objects.size() - 1;
    }
}

void Player::OnUpdate(float dt) {
    if (objectIndex >= scene->objects.size()) return;
    if (IsInputKeyDown(EKeys::W)) {
        scene->objects[objectIndex].data.position.z += 2.0f * dt;
        scene->dataDirty = true;
    }
    if (IsInputKeyDown(EKeys::S)) {
        scene->objects[objectIndex].data.position.z -= 2.0f * dt;
        scene->dataDirty = true;
    }
}
```

Przykład tworzy kostkę, porusza nią W/S i dodaje kolejną po F2. `dt` zapewnia ruch zależny od czasu.

### Przykład sterowania z fizyką

Utwórz klasę `BallControl`. Wygenerowany nagłówek i pozostałe metody zostaw bez zmian. W pliku `BallControl.cpp` zastąp metodę `OnFixedUpdate` poniższą definicją. Po przebudowie opcją `2` uruchom demo. Strzałki sterują prędkością poziomą kuli, a spacja z istniejącego skryptu gameloop nadal obsługuje skok.

```cpp
void BallControl::OnFixedUpdate(float) {
    const int i = scene->Find("JumpBall");
    if (i < 0) return;
    auto velocity = scene->components[i].body.velocity;
    velocity.x = 2.f * (Down(EKeys::Right) - Down(EKeys::Left));
    velocity.z = 2.f * (Down(EKeys::Down) - Down(EKeys::Up));
    scene->SetVelocity(i, velocity);
}
```

Po usunięciu obiektu albo wczytaniu sceny indeks może wskazywać inny obiekt. Dlatego kod wyszukuje kulę po nazwie. `SetVelocity` przyjmuje prędkość w jednostkach świata na sekundę. Nie mnożymy jej przez czas klatki.

- `scene->Impulse(i, {0, 6, 0})` budzi obiekt dynamiczny. Zmiana prędkości zależy od masy.
- `scene->components[i].body` udostępnia m.in. `friction`, `bounce`, `gravityScale`, `lockRotation` i `trigger`. Trigger zgłasza kontakt bez fizycznego odbicia.
- `scene->contacts` zawiera pary obiektów z ostatniego podkroku. `beginContacts` zawiera nowe pary. Każdy wpis ma indeksy `a` i `b`, punkt, normalną i impuls. Odczyt w OnFixedUpdate dotyczy poprzedniego kroku.
- `BPP::SceneEditor::RayHit hit;` oraz `scene->Raycast({0,5,0}, {0,-1,0}, 20.f, hit, i)` szukają pierwszej przeszkody pod punktem, pomijając obiekt i oraz triggery. Wynik to `hit.object` i `hit.distance`. `scene->Overlap({0,0,0}, 2.f)` zwraca indeksy brył przecinających kulę.

## 2. Skrypty i cykl życia

Nagłówek `Core/Script.hpp`.

| Element | Działanie |
| --- | --- |
| `BppClass()` | Oznacza klasę do automatycznej rejestracji i utworzenia instancji. |
| `BppScript` | Klasa bazowa skryptu. |
| `OnStart()` | Wywoływane raz po inicjalizacji sceny i silnika. |
| `OnFixedUpdate(float dt)` | Przed każdym krokiem aktywnej symulacji. |
| `OnStop()` | Przy normalnym wyjściu z pętli aplikacji. |
| `Down(key)`, `Pressed(key)` | Stan klawisza i moment wciśnięcia. Sprawdzaj w OnUpdate. |
| `OnUpdate(float dt)` | Wywoływane w aktywnej pętli klatki. Delta time w sekundach, ograniczony do 0,1. |
| `scene` | Wskaźnik na aktualną scenę typu `BPP::SceneEditor::Scene*`, ustawiany przed OnStart. |
| `BppFunction()` | Oznacza publiczną metodę do wywołania przez refleksję. |
| `CreateScripts()` | Wewnętrzna fabryka tworząca po jednej instancji każdej wykrytej klasy. |

Konstruktor i destruktor działają zgodnie z C++. W konstruktorze `scene` jest jeszcze pusty. Każda klasa musi mieć dostępny konstruktor domyślny. Nie dodawaj własnego `main()` do Content.

BppHeaderTool przy budowie skanuje wszystkie podfoldery `Engine/Content`. Klasa skryptu musi mieć unikalną nazwę i dziedziczyć po `BppScript`. `BppFunction()` obsługuje publiczne, nieprzeciążone metody z argumentami i wynikiem typu liczba, bool lub tekst. Błędy w nagłówkach są zgłaszane z nazwą pliku i numerem linii.

**Aktualnie skrypty działają od uruchomienia edytora.** Nie ma oddzielnego trybu Play, hot reloadu ani przypisywania instancji skryptu do pojedynczego obiektu przez UI. Kod jest natywnym C++ i działa z uprawnieniami aplikacji. Kompiluj wyłącznie zaufany kod.

## 3. Scena i obiekty

Dołącz `SceneEditor/SceneEditor.hpp`. Wszystkie poniższe metody są w `BPP::SceneEditor::Scene`.

| Funkcja | Działanie |
| --- | --- |
| `Initialize(texture)` | Inicjalizuje scenę z początkowymi obiektami. Wywoływana przez aplikację. |
| `Add(primitive, texture = UINT32_MAX)` | Dodaje obiekt przy celu kamery, zaznacza go, zwraca bool. Limit 256 obiektów. |
| `Select(index, extend)` | Zaznacza obiekt. extend=true przełącza zaznaczenie danego obiektu. -1 z false czyści zaznaczenie. |
| `Pick(x,y,width,height)` | Zwraca indeks obiektu pod kursorem w lokalnych współrzędnych viewportu lub -1. |
| `Focus()` | Ustawia kamerę na aktywnym obiekcie. |
| `Translate(glm::vec3 delta)` | Przesuwa wszystkie zaznaczone obiekty. |
| `Rotate(glm::vec3 degrees)` | Obraca zaznaczenie o podany kąt w stopniach. |
| `Scale(glm::vec3 factors)` | Mnoży skalę zaznaczenia przez współczynniki, ogranicza wynik do 0,01–100. |
| `SetComponent(kind, axis, value)` | Ustawia pojedynczą składową transformacji aktywnego obiektu. |
| `Begin(kind, mouse)` | Rozpoczyna interaktywną transformację i zapamiętuje początkowe dane. |
| `Constrain(axis)` | Przełącza blokadę osi podczas transformacji. |
| `Drag(mouse,width,height)` | Aktualizuje transformację na podstawie kursora. |
| `Finish(cancel)` | Kończy transformację. true przywraca początkowe dane. |

Typy `Primitive::Cube`, `Primitive::Sphere`, `Primitive::Plane`, `Primitive::Cylinder`, `Primitive::Cone`, `Primitive::Torus`, `Primitive::Light`, `Primitive::Camera` i `Transform::None`, `Transform::Move`, `Transform::Rotate`, `Transform::Scale`. Osie X/Y/Z mają indeksy 0/1/2. Y jest osią pionową.

### Dane sceny

| Pole | Znaczenie |
| --- | --- |
| `objects` | Wektor obiektów `Object`. |
| `names` | Nazwy obiektów w tej samej kolejności. |
| `active` | Indeks aktywnego obiektu lub -1. |
| `camera` | Kamera edytora. |
| `mode`, `axis` | Aktualny tryb transformacji i blokada osi (-1 = brak). |
| `dataDirty` | Ustaw true po bezpośredniej zmianie danych obiektu. |
| `geometryDirty` | Ustaw true po zmianie geometrii lub liczby obiektów. |

`Object` (nagłówek `Engine/Objects/Objects.hpp`) zawiera `data`, `vertices`, `indices`, `infocommand`, `offsetofverites` (pisownia z kodu) i `offsetofindices`. `AddCube(position, size=0.5f)` buduje geometrię kostki w obiekcie. Do prostego dodawania do świata używaj Scene::Add.

| Pole `ObjectData` | Znaczenie |
| --- | --- |
| `position` | Pozycja (glm::vec3). |
| `rotation` | Obrót XYZ w stopniach. |
| `scale` | Skala XYZ, domyślnie (1,1,1). |
| `radius` | Promień ograniczający geometrię. |
| `texturePair` | ID tekstury GPU, UINT32_MAX oznacza brak tekstury. |
| `selected` | 0 = niezaznaczony, 1 = zaznaczony. |

```cpp
using namespace BPP::SceneEditor;
scene->Select(0, false);
scene->Translate({1, 0, 0});
scene->Rotate({0, 90, 0});
scene->Scale({2, 1, 1});
scene->SetComponent(Transform::Move, 1, 3.0f);
```

Metody sceny ustawiają właściwe flagi aktualizacji. Przy ręcznej edycji wektora pamiętaj o zgodności indeksów, nazw i zaznaczenia. Dodawanie obiektów może unieważnić wskaźniki i referencje do elementów wektora.

## 4. Kamera

Dostęp przez `scene->camera`. Pola `target` (punkt obserwowany), `yaw`, `pitch` (radiany), `distance`, `sensitivity`.

| Metoda | Działanie |
| --- | --- |
| `Position()` | Oblicza pozycję kamery. |
| `View()` | Macierz widoku. |
| `Projection(aspect)` | Macierz perspektywy dla podanej proporcji viewportu. |
| `Orbit(dx,dy)` | Obraca kamerę wokół celu o przesunięcie myszy w pikselach. |
| `Pan(dx,dy,height)` | Przesuwa cel kamery w płaszczyźnie widoku. |
| `Zoom(steps)` | Zmienia odległość kamery, dodatnie wartości przybliżają. |
| `Align(axis)` | Widoki osiowe 1 (przód), 3 (bok), 7 (góra). |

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
| `AddAxisMapping(name,key,scale=1)` | Przypisuje klawisz i jego mnożnik do osi. |
| `RemoveAxisMapping(name,key)` | Usuwa przypisanie klawisza osi. |
| `ClearMappings()` | Czyści globalne mapowania. |

```cpp
// OnStart
FInputSettings::AddAxisMapping("Forward", EKeys::W, 1.f);
FInputSettings::AddAxisMapping("Forward", EKeys::S, -1.f);

// OnUpdate
float movement = GetInputAxisValue("Forward") * dt * 2.f;
```

Wejście jest współdzielone z edytorem. Unikaj kolizji z jego skrótami, np. G, R, S, A.

## 6. Refleksja

Nagłówek `Core/Reflection.hpp`. Refleksja umożliwia wyszukanie klasy i funkcji po nazwie.

| Element | Działanie |
| --- | --- |
| `BppClassRegistry::Get()` | Globalny rejestr klas z Core.dll. |
| `RegisterClass(metadata)` | Rejestruje metadane klasy. |
| `FindClass(name)` | Zwraca BppClass* lub nullptr. |
| `GetAllClasses()` | Zwraca kontener wszystkich klas. |
| `BppClass::FindFunction(name)` | Zwraca BppFunction* lub nullptr. |
| `BppClass::RegisterFunction(name,exec)` | Rejestruje metodę wykonawczą. |
| `BppFunction::Invoke(instance,params=nullptr)` | Wywołuje funkcję na istniejącej instancji. |
| `BppClassAutoRegistrar`, `BppFunctionAutoRegistrar` | Automatyczna rejestracja metadanych. |
| `BppInvokeExecAdapter` | Adapter wywołania metody void() lub void(void*). |

```cpp
// W metodzie Player; this musi wskazywać na poprawną instancję.
auto* cls = BppClassRegistry::Get().FindClass("Player");
if (cls) {
    auto* fn = cls->FindFunction("SpawnCube");
    if (fn) fn->Invoke(this);
}
```

Dla ręcznej refleksji poza generatorem istnieją makra `BPP_CLASS(Nazwa)` (w klasie, deklaruje StaticClass), `BPP_IMPLEMENT_CLASS(Nazwa)` (w CPP), `BPP_FUNCTION(Nazwa, Metoda)` (w CPP). Nie trzeba ich używać w klasach oznaczonych BppClass(). `BppProperty()` udostępnia pola klasy po nazwie.

## 7. HUD i UI

Plik edytora `Engine/assets/hud/hud.hud`. `hudeditor.exe` służy do zmiany układu, kotwic, wyglądu i powiązań zdarzeń. F4 pokazuje ukryte widgety w głównej zakładce HUD.

Każdy widget zapisywany w `hud.hud` ma unikalny 32-bitowy identyfikator `WidgetId` (`uint32_t`). Nazwy elementów nadawane w panelu **Properties → Name** (tylko dla HUD Editora) są zapisywane w osobnym pliku obok (`Engine/assets/hud/hud.names`, w formacie `<WidgetId>=<Nazwa>`). `app.exe` oraz `InitHud()` w ogóle nie czytają pliku `.names`.

Zakładki File, Add, Mesh, Light i Camera pokazują osobno menu rozwijane. Settings, Textures, Help i Scripts mają własne zakładki. Textures i Import image korzystają ze wspólnej zakładki i zachowują swoje układy. Najpierw zaznacz tło lub pasek tytułowy, potem przeciągnij go ponownym kliknięciem. Alt z przeciąganiem dowolnego elementu także przenosi całe okno. Przeciąganie pojedynczej kontrolki zmienia jej pozycję w układzie.

**Własne okna w HUD Editorze**

1. Kliknij **+**, wpisz nazwę i zatwierdź Enterem. Powstanie pusty UserWidget. Prawy przycisk na jego zakładce pozwala zmienić nazwę. Esc anuluje wpisywanie.
2. Przewijaj pasek kółkiem myszy lub strzałkami. **−** usuwa również wbudowane okna. Tylko główna zakładka HUD jest chroniona. Textures i Import image należą do jednej zakładki, więc zostaną usunięte razem. Ctrl+Z przywraca usunięte okno i powiązania. Limit wynosi 128 własnych okien.
3. Na wybranym przycisku otwórz prawym przyciskiem właściwości **Button**. W polu **OnClicked** wybierz `StudioUI.OpenWindow` i numer okna. Ta operacja zastępuje wcześniejszą akcję.
4. Kliknij przycisk prawym i wybierz **Preview**. W Settings sprawdzisz tak General, Graphics i zmiany wartości. Podgląd nie zmienia ustawień uruchomionej aplikacji. Polecenia systemowe i dowolne metody skryptów nie są uruchamiane w podglądzie.

**Ctrl+Z** cofa ostatnią zmianę, **Ctrl+Shift+Z** ponawia ją, a **Ctrl+S** zapisuje wszystkie zakładki w jednym pliku. Historia obejmuje do 64 zmian w bieżącej sesji. Przeciągnięcie liczy się jako jedna zmiana. Przełączenie zakładki nie tworzy wpisu historii.

Uruchomiony app.exe wczyta zapisany plik automatycznie. Pozycje okien narzędziowych są domyślnie liczone od środka widoku. Aplikacja ogranicza je do dostępnego obszaru. Przesunięcie okna w samej aplikacji jest tymczasowe.

### Funkcje pod przyciskami

Przycisk przechowuje nazwę klasy i funkcji, a kliknięcie wywołuje ją bezpośrednio. Kod nie sprawdza numerów ani identyfikatorów widgetów.

1. Oznacz publiczną metodę w nagłówku i zbuduj projekt. Funkcja pojawi się na liście w HudEditorze:

```cpp
BppClass()
class Player : public BppScript {
public:
    BppFunction(Category="Gracz", Tooltip="Leczy gracza")
    void Heal(int amount);
};
```

2. W HudEditorze zaznacz przycisk, kliknij pole **OnClicked** i wybierz funkcję. Listę można filtrować, pisząc. Argumenty wpisujesz w polach pod funkcją.
3. Zapisz przez Ctrl+S. Uruchomiony app.exe sam wczyta nowy układ.

Klasa musi mieć działającą instancję. `StudioUI` i skrypty z `Engine/Content` są podłączane automatycznie, własny obiekt podłączysz przez `BPP::FHudReflection::BindInstance("Nazwa", obiekt)`.

Starsze pliki z numerami akcji nadal działają. Są zamieniane na nazwy przy wczytaniu, a na dysku dopiero po zapisie w HudEditorze.

### Tworzenie widżetu i warstwy viewportu

W pustym UserWidget wybierz **PPM → Add**, żeby dodać jeden korzeń. Kolejne elementy dodawaj przez **Add Children** albo **+** przy kontenerze w drzewku. Starsze układy korzystają ze wspólnego korzenia CanvasPanel. CanvasPanel ma w edytorze tylko obrys. W aplikacji odpowiada wyłącznie za układ.

W panelu **Widget Tree** po lewej przeciągnij nazwę elementu na **+** nowego rodzica i puść przycisk myszy. Zielony plus wskazuje dozwolony cel. Przenosi się cała gałąź wraz z identyfikatorami i zdarzeniami. Esc lub puszczenie poza plusem anuluje operację. Ctrl+Z cofa zmianę rodzica, a Ctrl+Shift+Z ją ponawia. W trakcie przeciągania możesz przewijać drzewo kółkiem myszy.

**Properties** po prawej pokazuje ostatnio wybrany element. Pierwsze kliknięcie zaznacza. Po zwolnieniu przycisku przeciągnij zaznaczony element. **Shift + kliknięcie** dodaje lub usuwa element z grupy. Ctrl+Z cofa przesunięcie grupy w jednym kroku.

Po wybraniu dziecka HorizontalBox w sekcji **Data** ustawisz HorizontalAlignment i VerticalAlignment jego slotu.

| Kontener | Działanie |
| --- | --- |
| Border | Jeden element z tłem, odstępem i wyrównaniem zawartości. W C++ użyj `SetBrushColor` oraz `SetPadding`. |
| WidgetSwitcher | Pokazuje jedno dziecko. W Data ustaw Active, licząc od zera. W C++ użyj `SetActiveWidgetIndex(i)` lub `SetActiveWidget(widget)`. |
| InvalidationBox | Cache zachowuje obliczone prostokąty. Zmiany układu są wykrywane przy następnym rysowaniu. Tekst i kolor są rysowane z aktualnych danych. `InvalidateCache()` wymusza ponowne obliczenie układu. |
| RetainerBox | Frames określa odstęp w klatkach. Domyślnie co 3 klatki silnik rasteryzuje dzieci do obrazu RGBA na CPU i przesyła go do tekstury Vulkan. `RequestRender()` wymusza odświeżenie przy najbliższym rysowaniu. Dla ikon i miniatur dostępnych tylko na GPU oraz powierzchni powyżej 4096 pikseli na osi silnik rysuje dzieci bezpośrednio. |
| UserWidget | Zawiera `WidgetTree->RootWidget`, `WidgetTree->AllWidgets`, mnożnik `ColorAndOpacity`, kolor tekstu `ForegroundColor` i margines `Padding`. |

```cpp
#include "Engine/Hud/hud.hpp"

class Menu {
    std::unique_ptr<BPP::UserWidget> source;
public:
    bool Open() {
        if (!source) source = BPP::CreateWidget("Engine/assets/hud/hud.hud");
        if (!source) return false;
        source->Padding = BPP::FMargin(8.f);
        source->AddToViewport(20);
        BPP::Viewport::Get().Invalidate();
        return true;
    }
    void Close() {
        if (source) source->RemoveFromParent();
    }
};
```

`CreateWidget` czyta plik raz i zwraca właściciela drzewa źródłowego. Zachowaj go przez cały czas wyświetlania. `AddToViewport` zwraca `BPP::Slate::SLayer*`. Każdy węzeł `SWidget` przechowuje powiązanie z widżetem źródłowym, geometrię i indeksy dzieci. Tekst, kolory i funkcje obsługi zdarzeń zmieniaj na źródle. Po zmianach strukturalnych wywołaj `source->RebuildTree()` przed kolejnym rysowaniem lub obsługą wejścia.

Kolejne wywołanie `AddToViewport` aktualizuje Z tej samej warstwy. Wyższe Z umieszcza warstwę bliżej użytkownika. `RemoveFromParent` zwalnia drzewo Slate i unieważnia zwrócony wskaźnik. Zmiany w źródle pozostają po ponownym otwarciu.

`Slate.dll` tworzy geometrię interfejsu, potok Vulkan HUD-u i zapisuje polecenia rysowania. Silnik zarządza urządzeniem, pamięcią i sceną 3D. Siatki oraz tekstury współdzielą bufor przesyłania na wątku renderującym. Bufor rośnie w razie potrzeby i zachowuje pojemność do zamknięcia silnika.

`Viewport::Get().Draw()` udostępnia warstwy rendererowi. Po zmianie właściwości w C++ wywołaj `Viewport::Get().Invalidate()`. `HitTest` sprawdza przyciski od najwyższej warstwy i pomija nieaktywne strony. `Clear()` odpina wszystkie warstwy.

Nagłówek `Engine/Hud/hud.hpp`, przestrzeń nazw BPP.

| Funkcja | Działanie |
| --- | --- |
| `InitHud(filename,result)` | Ładuje HUD, zwraca HudDraw i status HResult. |
| `SaveHud(filename,records)` | Zapisuje rekordy FHudSaveRecord (v1705, 32-bitowe ID). |
| `LoadHudRecords(filename,records)` | Wczytuje rekordy HUD (v1500/v1600/v1700–1705). |
| `DestroyHud()` | Funkcja sprzątania zasobów HUD. |
| `RegisterHudFunction(id,callback)` | Rejestruje funkcję typu `void()`. |
| `LookupHudFunction(id)` | Wyszukuje callback po ID. |
| `ClearHudFunctions()` | Czyści wszystkie callbacki, również edytora. |

Zdarzenia HUD wywołują funkcje bez argumentów. Współrzędne możesz pobrać wewnątrz funkcji. Starsze pliki HUD nadal się wczytują, a dawne argumenty są pomijane.

```cpp
#include "Core/Events/Events.hpp"
#include "Engine/Hud/hud.hpp"

void RegisterMyActions() {
    BPP::RegisterHudFunction(2000, [] {
        const auto [x, y] = GetMousePosition();
        // Use the client coordinates here.
    });
}
```

Powiązanie `FHudEventBinding` przechowuje m.in. `EventSlot`, `FuncId` lub `ClassName` oraz `FunctionName`.

`FHudReflection::BindInstance(className,instance)` wiąże żywy obiekt z nazwą klasy. `UnbindInstance(className)` usuwa powiązanie, `FindInstance(className)` je odczytuje, `ClearInstances()` czyści rejestr instancji, a `InvokeReflected(className,functionName)` wywołuje metodę. Skrypty Content nie są automatycznie powiązane z HUD. Należy zarejestrować instancję ręcznie i usunąć powiązanie przed jej zniszczeniem.

Dostępne sloty zdarzeń: OnClicked, OnPressed, OnReleased, OnHovered, OnUnhovered, OnCheckStateChanged, OnValueChanged, OnTextChanged, OnTextCommitted, OnSelectionChanged, OnOpening. To, które są obsługiwane przy interakcji, zależy od widgetu i kodu aplikacji.

### Widgety (PWidget/Pannels.hpp)

| Klasa | Główne funkcje |
| --- | --- |
| Widget | SetVisibility, SetRenderOpacity, SetIsEnabled, IsVisible. |
| Panel | AddChild, RemoveChild, ClearChildren, GetChildAt, SetOwnsChildren. |
| CanvasPanel | AddChildToCanvas i slot z SetPosition, SetSize, SetAnchors, SetAlignment, SetAutoSize, SetZOrder. |
| GridPanel | AddChildToGrid, SetColumnFill, SetRowFill. |
| HorizontalBox | AddChildToHorizontalBox. |
| ScrollBox | AddChild, SetScrollOffset, GetScrollOffset. |
| ContentWidget | SetContent, GetContent. |
| Button | Delegaty OnClicked, OnPressed, OnReleased, OnHovered, OnUnhovered. |
| TextBlock | SetText, SetFont. |
| Image | SetBrush. |
| CheckBox | IsChecked, SetCheckedState. |
| ComboBoxString | AddOption, RemoveOption, GetOptionAtIndex, ClearOptions, ClearSelection, SetSelectedOption, SetSelectedIndex, GetSelectedOption, IsOpen. |
| EditableTextBox | SetText, SetHintText, SetIsReadOnly, SetIsPassword. |
| Slider | GetValue, SetValue, GetNormalizedValue, SetMinAndMaxValues, SetLocked, SetStepSize. |
| ProgressBar | SetPercent, GetPercent, SetIsMarquee, SetFillColorAndOpacity. |

Szczegóły typów parametrów, dodatkowe metody układu i delegaty znajdują się w nagłówku Pannels.hpp. Dostęp do aktywnego HudDraw i BppEngine nie jest obecnie przechowywany w BppScript. Rozbudowa HUD w aplikacji odbywa się w `src/App/StudioUI.cpp` i `src/App/GenerateHud.cpp`.

## 8. Core i zasoby

`Core/Core.h` udostępnia funkcje podstawowe. W zwykłym skrypcie nie wywołuj ponownie inicjalizacji i sprzątania aplikacji.

| Funkcja | Działanie |
| --- | --- |
| Nwxinit / NwxDestroy | Inicjalizacja i zamknięcie Core. |
| NwxCreateWindow / NwxDestroyWindow | Tworzenie i niszczenie okna. |
| NwxSetMinWindowSize / GetWindowSize | Minimalny i aktualny rozmiar okna. |
| NwxPollEvents | Obsługa zdarzeń. |
| ibox / iboxClear | Ustawianie i czyszczenie stref okna. |
| NwxReadFile | Wczytuje plik do stringa. |
| NwxReadfileMapped | Mapuje plik do pamięci (MappedView zwalnia mapowanie). |
| NwxWriteFile | Zapisuje bufor do pliku. |
| getfilesize | Rozmiar pliku. |
| NwxAlocateHeap / NwxReAllocHeap / NwxFreeHeap | Alokacja, realokacja i zwolnienie pamięci sterty. |
| NwxCreateThread / NwxWaitforThread / NwxCloseThread | Tworzenie wątku, oczekiwanie i zamknięcie uchwytu. |
| NwxThreadEnterCS / NwxThreadLeaveCS | Wejście i wyjście z sekcji krytycznej. |
| NwxGetCurrentThread / NwxSetIdealCoreToThread | Uchwyt wątku i preferowany rdzeń. |
| PackHalf2x16Bits | Pakuje dwie wartości float do 16-bitowych współrzędnych UV. |

Logowanie (`Core/Logger/Logger.hpp`), domyślnie do `bpp-engine.log`:
```cpp
LOG_OUT("Player initialized", true);
LOG_WARN("Missing object", true);
LOG_ERR("Invalid object");
```
`LOG_INITLOGGER(filename)` i `LOG_DESTROYLOGGER()` zarządzają loggerem, który inicjalizuje aplikacja. Makra logowania są wyłączane przez NDEBUG.

### Niskopoziomowe API renderera

`Engine/Engine.hpp` — publiczne metody BppEngine, przeznaczone do kodu aplikacji.

| Metoda | Działanie |
| --- | --- |
| initEngine(objects,hud) | Inicjalizacja Vulkan i przesłanie geometrii. |
| recordCommandBuffer(commandBuffer,imageIndex,currentFrame) | Zapis poleceń jednej klatki. |
| recswapchain() | Odtwarza zasoby zależne od rozmiaru okna. |
| loadCachedTextureFromGPU(filepath) | Ładuje BC7, zwraca ID lub UINT32_MAX. |
| unloadTextureFromGPU(textureID) | Zwalnia teksturę, zachowuje pozostałe ID. |
| uploadFontTexture(pixelData,width,height,existingTextureID) | Przesyła lub aktualizuje maskę R8. |
| updateObjects(objects) | Aktualizuje dane i polecenia obiektów GPU. |
| rebuildScene(objects,hud) | Odtwarza bufory geometrii sceny. |
| updateHud(hud) | Aktualizuje bufory HUD. |
| cleanup() | Zwalnia zasoby GPU. |

`TextureEngine/TextureLoader.hpp`: `ConvertAndSaveTextureBC7(inputPath,outputFolder)` konwertuje obraz na BC7 i zwraca bool. Tekstury znajdują się w `Engine/assets/texture`. Aplikacja ładuje teksturę huj.bc7 dla początkowych dwóch kostek.

## 9. Budowanie i pliki

Wymagania: Windows x64, MinGW-w64 g++ (z windres), NASM, Vulkan SDK, GLFW i shaderc.

Projekt budują dwa programy z folderu `tools`. `bat.bat` kompiluje je przy pierwszym uruchomieniu, a potem same się aktualizują.

- **BppHeaderTool.exe (UHT)** czyta nagłówki z `BppClass()`, `BppFunction()` i `BppProperty()`, sprawdza je i tworzy kod refleksji oraz `build/Reflection.json`, czyli listę funkcji dla HudEditora.
- **BppBuildTool.exe (UBT)** czyta pliki `*.build`, uruchamia UHT i kompiluje równolegle tylko to, co się zmieniło.

```text
BppBuildTool build                         wszystko, co potrzebne do app.exe i hudeditor.exe
BppBuildTool build app --config Debug      jeden cel w wersji Debug (także Release i Shipping)
BppBuildTool run app -- --demo             zbuduj i uruchom z argumentami
BppBuildTool test                          zbuduj i uruchom testy
BppBuildTool list | graph | commands       cele, graf modułów, compile_commands.json
```

Nowy moduł to sekcja w pliku `*.build`:

```ini
[MojModul]
Type = Module
Sources = *.cpp
Depends = Core
```

| Opcja bat.bat | Cel |
| --- | --- |
| 0 | Wszystkie DLL, app.exe i hudeditor.exe. |
| 1 | Wszystkie DLL. |
| 2 / 8 | app.exe / hudeditor.exe. |
| 3, 4, 5, 6, 7, 9, 11 | Engine, TextureEngine, Core, PWidget, Slate, SceneEditor, Physichs. |
| 12 / 13 | Testy / budowa od nowa. |
| 10 | Regeneruje domyślny hud.hud (nadpisuje aktualny HUD, pyta o potwierdzenie). |

```text
Engine/Content/          skrypty użytkownika
Engine/assets/           HUD, tekstury, fonty
src/App/                 main, UI, Content Browser, generator HUD
src/Core/                refleksja, skrypty, wejście, Win32 i logowanie
src/SceneEditor/         scena i kamera
src/Physichs/            fizyka, kolizje OBB i sfery
src/Engine/              Vulkan, obiekty, HUD, renderer i antyaliasing
src/PWidget/             widgety i układ
src/Slate/               drzewo wizualne i renderer HUD Vulkan
src/TextureEngine/       konwersja tekstur
src/HUDEditor/           edytor HUD
src/shaders/             shadery ładowane podczas działania
src/Tests/               testy
tools/HeaderTool/        BppHeaderTool.exe (UHT)
tools/BuildTool/         BppBuildTool.exe (UBT)
build/                   pliki generowane i kopie usuniętych klas
```

Content Browser: Show Engine pokazuje pozostałe foldery w Engine. Zmiana nazwy aktualizuje parę CPP/HPP i odwołania do klasy wewnątrz niej. Odwołania w innych plikach trzeba zmienić samemu. Usunięta para i poprzednie wersje przy zmianie nazwy trafiają do build/Trash.

Więcej o sterowaniu edytorem w [docs/SCENE_EDITOR.md](docs/SCENE_EDITOR.md). Powyższa dokumentacja obejmuje publiczne API programowania skryptów i najważniejsze API modułów silnika. Szczegóły implementacji wewnętrznych funkcji Vulkan, kontenerów i układu widgetów pozostają w ich nagłówkach.

## 10. Systemy silnika

| Nagłówek | Zawartość |
| --- | --- |
| `Core/Systems/Profiler.hpp` | `BPP_PROFILE_SCOPE("Nazwa")`, liczniki i zapis do formatu chrome://tracing. |
| `Core/Systems/TaskGraph.hpp` | Zadania na wielu rdzeniach z zależnościami i `ParallelFor`. |
| `Core/Systems/Memory.hpp` | Alokatory liniowe i pule. |
| `Core/Systems/Console.hpp` | Zmienne `TConsoleVariable<T>` i komendy, zapis do `Engine/Config/Engine.ini`. |
| `Core/Systems/Timers.hpp`, `FileWatcher.hpp` | Opóźnione wywołania i obserwowanie plików. |
| `Physichs/World.hpp` | Drzewo AABB, usypianie ciał, kapsuły, złącza (kula, zawias, sztywne, lina) i promienie. |
| `Engine/Renderer/MeshOptimizer.hpp` | Kolejność wierzchołków i cztery poziomy szczegółowości siatek. |
| `Slate/Animation.hpp` | Krzywe, sprężyny i animacje właściwości widgetów, zapis do JSON. |
| `Slate/Style.hpp`, `Declarative.hpp` | Style z dziedziczeniem oraz budowanie UI przez `SNew<Button>()`. |
| `Slate/Commands.hpp`, `Notifications.hpp` | Komendy ze skrótami i powiadomienia. |

W app.exe klawisz `~` otwiera konsolę (Tab uzupełnia nazwy), a **F3** pokazuje profiler. Każda funkcja `StudioUI` jest też komendą `Studio.<Nazwa>`.

| Skrót lub zmienna | Działanie |
| --- | --- |
| Ctrl+Alt+B / H / F / R | Łączy dwa zaznaczone obiekty: przegub kulowy, zawias, sztywno, lina. |
| Ctrl+Alt+X | Usuwa złącza zaznaczonych obiektów. |
| `r.LodPixels`, `r.MinPixels` | Dopuszczalny błąd uproszczonej siatki i najmniejszy rysowany obiekt, w pikselach. |
| `p.TimeScale` | Szybkość fizyki i skryptów. |
| `app.HotReload` | Przeładowanie shaderów i hud.hud po zapisie. |
