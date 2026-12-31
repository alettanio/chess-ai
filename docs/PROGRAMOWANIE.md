# Programowanie gier w BPP Engine

Ten plik opisuje samo pisanie kodu w C++. Edytor i narzędzia opisuje [README](../README.md).

- **Część 1** uczy krok po kroku. Każdy przykład możesz wkleić do projektu.
- **Część 2** to lista prawie wszystkich publicznych klas i funkcji silnika. Tworzy ją program z nagłówków, więc opisy są po angielsku, tak jak w kodzie.

## Spis treści

- [Pierwszy skrypt w 2 minuty](#pierwszy-skrypt-w-2-minuty)
- [Play i żywe skrypty](#play-i-żywe-skrypty)
- [VS Code i podpowiadanie](#vs-code-i-podpowiadanie)
- [Rodzaje klas](#rodzaje-klas)
- [Znaczniki](#znaczniki)
- [Życie aktora](#życie-aktora)
- [Położenie i ruch](#położenie-i-ruch)
- [Klawisze i funkcje do nich](#klawisze-i-funkcje-do-nich)
- [Gotowa postać](#gotowa-postać)
- [Fizyka i zderzenia](#fizyka-i-zderzenia)
- [Tworzenie i usuwanie obiektów](#tworzenie-i-usuwanie-obiektów)
- [Szukanie obiektów i promienie](#szukanie-obiektów-i-promienie)
- [Czas i liczniki](#czas-i-liczniki)
- [Kamera i mysz](#kamera-i-mysz)
- [Wygląd, światło i siatki](#wygląd-światło-i-siatki)
- [Słońce, niebo, mgła i cząsteczki](#słońce-niebo-mgła-i-cząsteczki)
- [Interfejs gry](#interfejs-gry)
- [Dźwięk](#dźwięk)
- [Zapis gry i poziomy](#zapis-gry-i-poziomy)
- [Szukanie błędów](#szukanie-błędów)
- [Matematyka](#matematyka)
- [Praca w tle](#praca-w-tle)
- [Modele i assety](#modele-i-assety)
- [Mniej wierzchołków z daleka](#mniej-wierzchołków-z-daleka)
- [Optymalizacje włączane z kodu](#optymalizacje-włączane-z-kodu)
- [Unreal Engine a BPP Engine](#unreal-engine-a-bpp-engine)
- [Czego jeszcze nie ma](#czego-jeszcze-nie-ma)
- [Lista funkcji](#lista-funkcji)

## Pierwszy skrypt w 2 minuty

Najpierw utwórz projekt w **File → Projects**, jeśli jeszcze go nie masz. Skrypty są w jego folderze `Source`, a assety w `Content`.

1. W przeglądarce plików kliknij **+ C++ class**, wpisz `Coin`, zostaw **Object** i kliknij **Create**. VS Code otworzy nowy plik.
2. Wklej do `Coin.hpp`:

```cpp
#pragma once
#include "Gameplay/Game.hpp"

BppClass()
class Coin : public AActor {
public:
    /** Stopnie na sekundę. */
    BppProperty(Min=0, Max=720)
    float TurnSpeed = 180;

protected:
    void Tick(float DeltaTime) override;
    void OnBeginOverlap(AActor* Other) override;
};
```

3. Wklej do `Coin.cpp` i zapisz:

```cpp
#include "Coin.hpp"

void Coin::Tick(float DeltaTime) {
    AddActorWorldRotation({0, TurnSpeed * DeltaTime, 0});
}

void Coin::OnBeginOverlap(AActor* Other) {
    Print(Other->GetName() + " ma monetę");
    Destroy();
}
```

4. Zaznacz obiekt, w **Details → Scripts** dodaj `Coin` i ustaw `TurnSpeed`.
5. Naciśnij **F5**.

`#include "Gameplay/Game.hpp"` wystarcza zawsze. Dołącza wszystko, co jest w tym pliku.

## Play i żywe skrypty

| Klawisz | Działanie |
| --- | --- |
| F5 | Uruchamia grę, potem wstrzymuje i wznawia. |
| Shift+F5 lub Esc | Kończy grę i przywraca scenę oraz kamerę. |
| F6 | Jedna klatka. |
| Shift+F1 | Oddaje mysz i klawisze edytorowi. Kliknięcie w widok oddaje je grze. |
| Ctrl+Alt+F11 | Buduje skrypty od razu. |
| Alt+P | Uruchamia grę w osobnym oknie, bez edytora. |

- **Bez budowania silnika.** Skrypty są osobnym modułem `Binaries/Game.dll` w folderze projektu. Pierwsze przygotowanie trwa kilkanaście sekund, później zmieniony plik jest gotowy w około 2 sekundy. Dzieje się to w tle po każdym zapisie.
- **Zmiana w trakcie gry.** Zapisz plik, a działająca gra przejdzie na nowy kod. Pola z `BppProperty()` zachowują wartości. Zwykłe pola zaczynają od początku, a `BeginPlay` nie jest wywoływane drugi raz.
- **Liczniki czasu** uruchamiaj w `SetupTimers()`, a klawisze w `SetupInput()`. Obie funkcje są wywoływane ponownie po zmianie kodu.
- **Błąd kompilacji** pokazuje plik i linię, a **Open** otwiera to miejsce. Gra działa dalej na starym kodzie.
- **Błąd w trakcie gry** (pusty wskaźnik, wyjątek, dzielenie przez zero) zatrzymuje tylko grę. Edytor i scena zostają. Nieskończona pętla zawiesi jednak cały program.

W **Settings → General → Scripts** wyłączysz budowanie po zapisie albo wybierzesz, żeby gra po zmianie kodu zaczynała się od nowa.

## VS Code i podpowiadanie

Nowy projekt ma od razu ustawienia dla VS Code. Otwórz w nim **cały folder projektu**, a nie pojedynczy plik. Robi to też edytor, gdy otwierasz skrypt. Do pracy nad samym silnikiem służy `BppBuildTool vscode`. Potrzebne jest rozszerzenie C/C++ od Microsoftu.

- **Podpowiadanie:** po `GetActor` zobaczysz wszystkie pasujące funkcje, a po `Input.` wszystkie sposoby przypisania klawisza. Nowe pliki są dodawane do podpowiadania przy każdym budowaniu.
- **Ctrl+Shift+B** buduje skrypty i pokazuje błędy na liście.
- **Skróty kodu:** wpisz `bpactor`, `bpactorcpp`, `bpprop`, `bpfunc`, `bpbind`, `bpaxis`, `bpkey`, `bptimer`, `bpspawn`, `bptrace` lub `bpwidget` i naciśnij Tab.
- **F5 w VS Code** uruchamia edytor w debuggerze.

## Rodzaje klas

| Klasa bazowa | Do czego | Kiedy powstaje |
| --- | --- | --- |
| `AActor` | Kod jednego obiektu na scenie. | Dla każdego obiektu, który ma ją w Details → Scripts, albo przez `SpawnActor`. |
| `APawn` | Aktor sterowany przez gracza lub kod. | Tak samo. |
| `ACharacter` | Postać, która chodzi, skacze i ma kamerę. | Tak samo. Działa też bez własnego kodu. |
| `BppScript` | Kod całej gry: punkty, fale wrogów, zasady. | Zawsze jeden, razem z Play. |
| `BPP::UserWidget` | Okno interfejsu z HudEditora. | Gdy wywołasz `CreateWidget`. |

Skrypt całej gry ma inne nazwy funkcji:

```cpp
#pragma once
#include "Gameplay/Game.hpp"

BppClass()
class MyGame : public BppScript {
public:
    BppProperty()
    int Score = 0;

    void OnStart() override { Print("Start gry"); }
    void OnUpdate(float DeltaTime) override {}
    void OnStop() override {}

    BppFunction()
    void AddScore(int Points) { Score += Points; }
};
```

Z każdego aktora sięgniesz do niego przez `GetWorld()->GetScript<MyGame>()->AddScore(10);`.

## Znaczniki

Znacznik stoi tuż przed klasą, funkcją lub polem. Czyta go BppHeaderTool, a kompilator go nie widzi.

| Znacznik | Co daje |
| --- | --- |
| `BppClass()` | Klasa jest widoczna w edytorze. Bez niego skrypt nie zadziała. |
| `BppProperty(Min=0, Max=10, Category="Ruch")` | Pole w Details, zapisywane ze sceną i zachowywane po zmianie kodu. Typy: liczby, `bool`, `std::string`, enum z `BppEnum()`. |
| `BppProperty(BindWidget)` | Wskaźnik na widget o tej samej nazwie w oknie. |
| `BppFunction()` | Funkcję można wybrać dla przycisku w HudEditorze i wywołać po nazwie. |
| `BppEnum()` | Enum można używać w polach i argumentach. |

Komentarz `/** … */` nad znacznikiem staje się podpowiedzią w edytorze. Jeden `BppProperty()` dotyczy jednego pola.

## Życie aktora

| Funkcja | Kiedy |
| --- | --- |
| `SetupInput(FInputComponent& Input)` | Przed `BeginPlay`. Tu przypisujesz klawisze. |
| `SetupTimers()` | Przed `BeginPlay`. Tu uruchamiasz liczniki. |
| `BeginPlay()` | Raz, na początku. |
| `Tick(float DeltaTime)` | Co klatkę. Ruch mnoż przez `DeltaTime`. |
| `FixedTick(float DeltaTime)` | 120 razy na sekundę, przed krokiem fizyki. Tu dodawaj siły. |
| `OnHit(Other, Hit)` | Obiekt zderzył się z innym. |
| `OnBeginOverlap(Other)`, `OnEndOverlap(Other)` | Coś weszło w trigger lub z niego wyszło. |
| `OnClicked()` | Gracz kliknął obiekt. |
| `EndPlay()` | Obiekt znika albo gra się kończy. |

`SetActorTickEnabled(false)` wyłącza `Tick` i `FixedTick`. Wskaźnik na innego aktora może przestać być ważny, gdy obiekt zniknie, więc nie przechowuj go między klatkami. Szukaj obiektu od nowa.

## Położenie i ruch

Osie: **X** w prawo, **Y** w górę, **−Z** do przodu. Jednostka to metr, kąty są w stopniach. `FRotator` ma kolejność `Pitch` (góra/dół), `Yaw` (lewo/prawo), `Roll`.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Patrol : public AActor {
public:
    BppProperty(Min=0, Max=20)
    float Speed = 3;
protected:
    FVector Start;
    void BeginPlay() override { Start = GetActorLocation(); }
    void Tick(float DeltaTime) override {
        // Do przodu, w kierunku, w który patrzy obiekt.
        AddActorWorldOffset(GetActorForwardVector() * Speed * DeltaTime);
        // Zawróć po 10 metrach.
        if (FVector::Dist(GetActorLocation(), Start) > 10) {
            LookAt(Start);
            Start = GetActorLocation();
        }
    }
};
```

| Funkcja | Działanie |
| --- | --- |
| `GetActorLocation()`, `SetActorLocation(v)` | Położenie. |
| `GetActorRotation()`, `SetActorRotation(r)` | Obrót. |
| `GetActorScale3D()`, `SetActorScale3D(v)` | Skala. |
| `AddActorWorldOffset(v)`, `AddActorLocalOffset(v)` | Przesunięcie według osi świata / obiektu. |
| `AddActorWorldRotation(r)`, `AddActorLocalRotation(r)` | Obrót według osi świata / obiektu. |
| `GetActorForwardVector()`, `…RightVector()`, `…UpVector()` | Kierunki obiektu. |
| `LookAt(punkt)`, `GetDistanceTo(aktor)` | Obrót w stronę punktu, odległość. |
| `AttachToActor(rodzic)` | Porusza się razem z innym obiektem. `nullptr` odłącza. |

Obiekt z fizyką przesuwaj prędkością lub siłą. `SetActorLocation` przenosi go przez ściany.

## Klawisze i funkcje do nich

Klawisze ustawiasz w kodzie, w funkcji `SetupInput(FInputComponent& Input)`. Zapisz plik podczas gry, a nowe klawisze zadziałają od razu.

**Sposób 1: akcje i osie.** Nadajesz klawiszom nazwę, a potem łączysz nazwę z funkcją.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Ship : public AActor {
public:
    BppProperty(Min=0, Max=50)
    float Speed = 8;
protected:
    void SetupInput(FInputComponent& Input) override {
        Input.AddAction("Fire", {EKeys::LeftMouseButton, EKeys::F});    // klawisze akcji
        Input.BindAction("Fire", IE_Pressed, this, &Ship::Fire);        // naciśnięcie
        Input.AddAction("Boost", {EKeys::Shift});
        Input.BindAction("Boost", IE_Pressed, this, &Ship::Boost);
        Input.BindAction("Boost", IE_Released, this, &Ship::Normal);    // puszczenie
        Input.AddAxis("Drive", {{EKeys::W, 1.f}, {EKeys::S, -1.f}});    // klawisze osi i ich wartości
        Input.BindAxis("Drive", this, &Ship::Drive);                    // co klatkę, od -1 do 1
        Input.AddAxis("Steer", {{EKeys::MouseX, .1f}});                 // ruch myszy
        Input.BindAxis("Steer", this, &Ship::Steer);
    }
    void Drive(float Value) { AddActorLocalOffset(FVector(0, 0, -Value * Speed * GetWorld()->GetDeltaSeconds())); }
    void Steer(float Value) { AddActorLocalRotation(FRotator(0, -Value, 0)); }
    void Fire() { Print("Strzał"); }
    void Boost() { Speed = 16; }
    void Normal() { Speed = 8; }
};
```

| Funkcja | Działanie |
| --- | --- |
| `AddAction(nazwa, {klawisze})` | Akcja ma dokładnie te klawisze. Poprzednie znikają. |
| `AddAxis(nazwa, {{klawisz, wartość}, …})` | Oś ma dokładnie te klawisze. Wartości trzymanych klawiszy się sumują. |
| `BindAction(nazwa, IE_Pressed lub IE_Released, this, &Klasa::Funkcja)` | Wywołuje funkcję po naciśnięciu lub puszczeniu. |
| `BindAxis(nazwa, this, &Klasa::Funkcja)` | Wywołuje funkcję co klatkę z wartością osi. |
| `BindKey(klawisz, IE_Pressed, this, &Klasa::Funkcja)` | Łączy klawisz z funkcją bez nazwy. |

Te nazwy działają od razu, bez `AddAction` i `AddAxis`:

| Nazwa | Klawisze |
| --- | --- |
| `Jump`, `Sprint`, `Fire`, `Use` | Spacja, Shift, lewy przycisk myszy, E |
| `MoveForward`, `MoveRight` | W i S lub strzałki, D i A lub strzałki |
| `Turn`, `LookUp`, `Zoom` | Ruch myszy w poziomie, w pionie i kółko |

Aby je zmienić, podaj nowe klawisze. Nazwy są wspólne dla całej gry, więc zmiana działa też w innych skryptach i w `ACharacter`:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ArrowKeys : public AActor {
protected:
    void SetupInput(FInputComponent& Input) override {
        Input.AddAction("Jump", {EKeys::RightMouseButton, EKeys::NumPadZero});
        Input.AddAxis("MoveForward", {{EKeys::Up, 1.f}, {EKeys::Down, -1.f}});
    }
};
```

**Sposób 2: klawisz bez nazwy.**

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class KeyExamples : public AActor {
protected:
    void SetupInput(FInputComponent& Input) override {
        Input.BindKey(EKeys::R, IE_Pressed, this, &KeyExamples::Reload);
        Input.BindKey(FInputChord(EModifierKey::Control, EKeys::G), IE_Pressed, [this] { Print("Ctrl+G"); });
        Input.BindMouseButton(EKeys::RightMouseButton, IE_Pressed, [this](int32_t X, int32_t Y) { Print(X + Y); });
        Input.BindMouseWheel([this](int32_t Delta) { Print(Delta / 120); });
    }
    void Tick(float) override {
        if (Down(EKeys::W)) Print("W jest trzymane");
        if (Pressed(EKeys::Enter)) Print("Enter właśnie wciśnięty");
    }
    void Reload() {}
};
```

Nazwy klawiszy zobaczysz po wpisaniu `EKeys::`, na przykład `A`, `One`, `SpaceBar`, `Enter`, `Shift`, `Control`, `Alt`, `Up`, `F1`, `NumPadZero`, `LeftMouseButton`. Osie mają dodatkowo `MouseX`, `MouseY` i `MouseWheelAxis`. W `AddAction` sam klawisz działa też z wciśniętym Shift, Ctrl lub Alt, więc można skakać podczas biegu. `BindKey` wymaga dokładnie podanych klawiszy. Esc zawsze kończy Play w edytorze.

## Gotowa postać

Dodaj `ACharacter` do kapsuły i naciśnij Play. Chodzisz WASD, patrzysz myszą, skaczesz spacją i biegniesz z Shiftem. Szybkość, skok, podwójny skok, kamerę i czułość ustawisz w Details. `CameraDistance = 0` daje widok z oczu.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Hero : public ACharacter {
public:
    BppProperty(Min=0, Max=200)
    int Health = 100;

    BppFunction()
    void TakeDamage(int Amount) {
        Health = FMath::Max(0, Health - Amount);
        if (!Health) GetWorld()->RestartLevel();
    }
protected:
    void SetupInput(FInputComponent& Input) override {
        ACharacter::SetupInput(Input);    // Chodzenie, skok i kamera zostają.
        Input.BindAction("Fire", IE_Pressed, this, &Hero::Fire);
    }
    void Fire() {
        FVector Start, Direction;                 // Od kamery przez środek ekranu.
        GetWorld()->DeprojectMousePositionToWorld(Start, Direction);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingle(Hit, Start, Start + Direction * 100, this)) Hit.GetActor()->AddImpulse(Direction * 3);
    }
    void OnLanded() override { Print("Lądowanie"); }
};
```

Postać bez gracza: ustaw `bPlayerControlled = false` i poruszaj nią przez `AddMovementInput(kierunek)` oraz `Jump()`.

## Fizyka i zderzenia

Fizykę dodajesz w Details → Physics albo z kodu przez `SetMotion`.

| `EMotion` | Zachowanie |
| --- | --- |
| `Disabled` | Brak fizyki. Inne obiekty przez niego przechodzą. |
| `Static` | Stoi w miejscu, inne się o niego opierają. |
| `Dynamic` | Grawitacja, odbicia i popychanie. |
| `Kinematic` | Porusza się prędkością i pcha inne, ale nic nie zmienia jego ruchu. |

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class JumpPad : public AActor {
public:
    BppProperty(Min=0, Max=50)
    float Power = 12;
protected:
    void BeginPlay() override {
        SetMotion(EMotion::Static);
        SetTrigger(true);                       // Zgłasza wejście, ale nie zatrzymuje.
    }
    void OnBeginOverlap(AActor* Other) override {
        Other->AddImpulse(FVector(0, Power, 0) * Other->GetMass());
    }
    void OnHit(AActor* Other, const FHitResult& Hit) override {
        if (Hit.Impulse > 5) Print("Mocne uderzenie w " + Other->GetName());
    }
};
```

| Funkcja | Działanie |
| --- | --- |
| `AddImpulse(v)` | Jednorazowe pchnięcie. Zmiana prędkości to impuls podzielony przez masę. |
| `AddForce(v)`, `AddTorque(v)` | Ciągła siła i obrót. Wywołuj w `FixedTick`. |
| `GetVelocity()`, `SetVelocity(v)`, `SetAngularVelocity(v)` | Prędkość. |
| `SetMass`, `SetBounce`, `SetFriction`, `SetGravityScale`, `SetLockRotation` | Ustawienia ciała. |
| `IsOnGround()` | Czy stoi na czymś. |
| `GetBody()` | Wszystkie ustawienia, także tłumienie. |
| `GetWorld()->SetGravity({0, -3, 0})` | Grawitacja całej gry. |

Złącza tworzy scena: `GetWorld()->GetScene().Connect(BPP::Physics::JointType::Hinge, a, b, punkt, oś)`, gdzie `a` i `b` to `GetIndex()` obiektów.

## Tworzenie i usuwanie obiektów

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Bullet : public AActor {
protected:
    void OnHit(AActor* Other, const FHitResult& Hit) override { Destroy(); }
};

BppClass()
class Turret : public AActor {
public:
    BppProperty(Min=0.1, Max=10)
    float Interval = 1;
protected:
    void SetupTimers() override { SetTimer(&Turret::Shoot, Interval, true); }
    void Shoot() {
        FActorSpawnParameters Settings;
        Settings.Shape = EPrimitive::Sphere;
        Settings.Scale = FVector(.3f);
        Settings.Motion = EMotion::Dynamic;
        Settings.LifeSpan = 5;                  // Sam zniknie po 5 sekundach.
        const auto Place = GetActorLocation() + GetActorForwardVector() * 1.5f;
        if (auto* Shot = GetWorld()->SpawnActor<Bullet>(Place, GetActorRotation(), Settings))
            Shot->SetVelocity(GetActorForwardVector() * 20);
    }
};
```

- **Prefab:** przygotuj obiekt w scenie, ukryj go i kopiuj przez `GetWorld()->SpawnCopy("Wrog", polozenie)`. Kopia ma siatkę, teksturę, fizykę i skrypty oryginału.
- **Usuwanie:** `Destroy()` usuwa obiekt na końcu klatki, `SetLifeSpan(s)` po czasie.
- Scena mieści 2048 obiektów i 8 świateł. `SpawnActor` zwraca `nullptr`, gdy brakuje miejsca.
- Obiekty utworzone w grze znikają po zatrzymaniu Play.

## Szukanie obiektów i promienie

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Guard : public AActor {
public:
    BppProperty(Min=1, Max=50)
    float Range = 10;
protected:
    void Tick(float) override {
        AActor* Player = GetWorld()->FindActor("Hero");                    // po nazwie obiektu
        if (!IsValid(Player) || GetDistanceTo(Player) > Range) return;
        FHitResult Hit;
        const bool Blocked = GetWorld()->LineTraceSingle(Hit, GetActorLocation(), Player->GetActorLocation(), this);
        if (Blocked && Hit.GetActor() == Player) LookAt(Player->GetActorLocation());
        for (AActor* Near : GetWorld()->SphereOverlapActors(GetActorLocation(), 2, this))
            if (Near->ActorHasTag("Loot")) Near->Destroy();
    }
};
```

| Funkcja świata | Wynik |
| --- | --- |
| `FindActor("Nazwa")`, `FindActor<T>("Nazwa")` | Obiekt o nazwie z Outlinera. |
| `GetAllActorsOfClass<T>()`, `GetActorOfClass<T>()` | Wszystkie / pierwszy obiekt klasy. |
| `GetAllActorsWithTag("Loot")` | Obiekty z tagiem. |
| `LineTraceSingle(Hit, od, do, pomin)` | Pierwszy obiekt z fizyką na linii. |
| `SphereOverlapActors(srodek, promien, pomin)` | Obiekty z fizyką w kuli. |
| `GetActorUnderCursor()` | Obiekt pod myszą, także bez fizyki. |

`Cast<Hero>(aktor)` zamienia wskaźnik na inną klasę lub zwraca `nullptr`. `aktor->GetScript<Hero>()` znajduje inny skrypt tego samego obiektu.

## Czas i liczniki

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Bomb : public AActor {
protected:
    FTimerHandle Beeps;
    int Left = 5;
    void SetupTimers() override { Beeps = SetTimer(&Bomb::Beep, 1, true); }
    void Beep() {
        Print(--Left);
        if (Left > 0) return;
        ClearTimer(Beeps);
        GetWorld()->SetGlobalTimeDilation(.3f);            // zwolnione tempo
        SetTimer([this] { GetWorld()->SetGlobalTimeDilation(1); Destroy(); }, .5f);
    }
};
```

`GetWorld()->GetTimeSeconds()` to czas gry, `GetDeltaSeconds()` czas klatki. `SetGamePaused(true)` zatrzymuje skrypty, fizykę, liczniki i klawisze gry. Okna interfejsu działają dalej, więc przycisk „Wznów” może wywołać `UGameplayStatics::SetGamePaused(false)`.

## Kamera i mysz

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class FlyCamera : public APawn {
protected:
    void BeginPlay() override { GetWorld()->SetMouseLocked(true); }
    void SetupInput(FInputComponent& Input) override {
        Input.BindAxis("Turn", [this](float Value) { AddControllerYawInput(-Value * .1f); });
        Input.BindAxis("LookUp", [this](float Value) { AddControllerPitchInput(-Value * .1f); });
        Input.BindAxis("MoveForward", [this](float Value) { AddMovementInput(GetControlRotation().Vector(), Value); });
    }
    void Tick(float DeltaTime) override {
        AddActorWorldOffset(ConsumeMovementInputVector() * 8 * DeltaTime);
        GetWorld()->SetCameraLocationAndRotation(GetActorLocation(), GetControlRotation(), 75);
    }
};
```

| Funkcja | Działanie |
| --- | --- |
| `SetViewTarget("Camera")` | Patrzy przez kamerę ze sceny. |
| `SetCameraLocationAndRotation(p, r, kąt)` | Dowolne ustawienie. |
| `SetCameraOrbit(cel, r, odległość, kąt)` | Kamera za plecami. |
| `SetMouseLocked(true)` | Chowa mysz i trzyma ją w widoku. |
| `GetMouseDelta()`, `GetMousePositionInView()` | Ruch i miejsce myszy. |
| `DeprojectMousePositionToWorld(start, kierunek)` | Promień od kamery przez mysz. |

## Wygląd, światło i siatki

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Lamp : public AActor {
protected:
    void OnClicked() override {
        SetLightIntensity(GetLightIntensity() > 0 ? 0.f : 8.f);
        SetLightColor({1, .6f, .2f, 1});
    }
};

/** Siatka zmieniana w trakcie gry. */
BppClass()
class Bumpy : public AActor {
protected:
    void BeginPlay() override {
        auto& Scene = GetWorld()->GetScene();
        const auto Source = Scene.Mesh(GetIndex());
        if (!Source) return;
        auto Mesh = std::make_shared<BPP::SceneEditor::EditMesh>(*Source);
        Mesh->SelectAll(true);
        Mesh->Subdivide();
        for (auto& Vertex : Mesh->vertices) Vertex.pos *= FMath::RandRange(.95f, 1.05f);
        Scene.SetMesh(GetIndex(), Mesh);
        SetTexture("huj");                      // Nazwa assetu.
    }
};
```

`SetActorHiddenInGame(true)` ukrywa obiekt, ale jego fizyka działa dalej.

**Materiał** zmienisz jedną funkcją lub cały naraz przez `GetMaterial()` i `SetMaterial()`:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class GoldBall : public AActor {
protected:
    void BeginPlay() override {
        SetTexture("");                         // Bez tekstury, sam kolor.
        SetColor({1, .7f, .3f, 1});             // Ostatnia liczba to krycie, .3f jest jak szkło.
        SetMetallic(1);
        SetRoughness(.2f);                      // 0 lustro, 1 bez połysku.
    }
    void OnClicked() override { SetEmission(3); }   // Świeci bez lampy.
};
```

| Funkcja | Działanie |
| --- | --- |
| `SetColor`, `SetOpacity` | Kolor mnożony przez teksturę i krycie. |
| `SetRoughness`, `SetMetallic`, `SetEmission` | Połysk, metal i blask. |
| `SetTextureTiling(u, v, przesunięcieU, przesunięcieV)` | Powtarzanie tekstury. Przesuwaj ją w `Tick`, a powstanie płynąca woda. |
| `SetCastShadow(false)` | Obiekt nie rzuca cienia. |

**Modyfikatory** z kodu mają te same nazwy i opcje co w Details:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Fence : public AActor {
public:
    BppFunction()
    void SetPosts(int Count) {
        auto& Scene = GetWorld()->GetScene();
        const int Object = GetIndex();
        if (Post < 0) Post = Scene.AddModifier(Object, "Array");
        Scene.SetModifierOption(Object, Post, "Count", Count);
    }
protected:
    int Post = -1;
    void BeginPlay() override { SetPosts(8); }
};
```

## Słońce, niebo, mgła i cząsteczki

```cpp
#include "Gameplay/Game.hpp"

/** Dzień i noc oraz wybuch pod klawiszem. */
BppClass()
class Weather : public AActor {
public:
    /** Minuty jednej doby. */
    BppProperty(Min=0.1, Max=60, Category="Pogoda")
    float DayLength = 2;

    void Explode() {
        GetWorld()->SpawnEmitterAtLocation(FParticleSettings::Explosion(), GetActorLocation());
    }
protected:
    void SetupInput(FInputComponent& Input) override { Input.BindKey(EKeys::E, IE_Pressed, this, &Weather::Explode); }
    void BeginPlay() override {
        auto* World = GetWorld();
        World->SetSkyVisible(true);
        World->SetFog(.01f, {.6f, .7f, .8f, 1});
        World->SpawnEmitterAttached(FParticleSettings::Smoke(), this, {0, 1, 0});
    }
    void Tick(float) override {
        const float Angle = GetWorld()->GetTimeSeconds() / (DayLength * 60) * 360;
        GetWorld()->SetSun(60 * FMath::SinD(Angle), Angle);
    }
};
```

- Bez kodu: dodaj do obiektu klasę **AParticleEmitter** w Details → Scripts. `Effect` to 0 ogień, 1 dym, 2 iskry, 3 wybuch, 4 śnieg.
- Gotowe efekty: `Fire()`, `Smoke()`, `Sparks()`, `Explosion()`, `Snow()`. Możesz zmienić dowolne pole, na przykład `Rate`, `LifeTimeMax`, `StartColor` czy `Texture`.
- `StopEmitter(uchwyt)` kończy efekt. Cząsteczki, które już są, znikają po swoim czasie.
- Stop przywraca słońce, niebo i mgłę sprzed Play.

## Interfejs gry

Okno robisz w HudEditorze (**+**, nazwa `GameHud`). W C++ łączysz je z klasą:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class GameHud : public BPP::UserWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* ScoreText = nullptr;        // Widget o tej nazwie musi być w zakładce.
    BppProperty(BindWidgetOptional)
    BPP::ProgressBar* HealthBar = nullptr;

    void Show(int Score, float Health) {
        ScoreText->SetText("Punkty: " + std::to_string(Score));
        if (HealthBar) HealthBar->SetPercent(Health);
        BPP::Viewport::Get().Invalidate();
    }
    BppFunction()                               // Do wyboru dla przycisku.
    void Resume() { UGameplayStatics::SetGamePaused(false); RemoveFromParent(); }
};

BppClass()
class HudOwner : public BppScript {
public:
    std::unique_ptr<GameHud> Page;              // Okno żyje tak długo jak ten wskaźnik.
    void OnStart() override {
        Page = BPP::CreateWidget<GameHud>();
        if (Page && Page->MissingWidgets.empty()) { Page->AddToViewport(); Page->Show(0, 1); }
    }
};
```

W trakcie Play okna gry wypełniają widok 3D, a nie całe okno edytora. Przycisk może wywołać też funkcję skryptu, np. `MyGame.AddScore`. Animacje: `BPP::Slate::FWidgetAnimator::Get().Play(BPP::Slate::FWidgetAnimation::FadeIn(), *Page);`. Wszystkie widgety są w [liście funkcji](#lista-funkcji).

## Dźwięk

Zaimportuj plik `.wav` (Ctrl+I) i używaj jego nazwy.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Radio : public AActor {
protected:
    uint32_t Music = 0;
    void BeginPlay() override { Music = UGameplayStatics::PlaySound2D("music", .4f, 1, true); }    // w pętli
    void OnClicked() override {
        UGameplayStatics::PlaySoundAtLocation("click", GetActorLocation());                       // cichszy z daleka
        UGameplayStatics::StopSound(Music);
    }
};
```

Jednocześnie gra do 32 dźwięków. `SetMasterVolume(0.5f)` zmienia głośność wszystkiego.

## Zapis gry i poziomy

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Progress : public BppScript {
public:
    BppProperty()
    int Level = 1;
    BppProperty()
    std::string PlayerName = "Gracz";

    BppFunction()
    void Save() {
        FJson Data = FJson::Object();
        Data.Set("progress", UGameplayStatics::SaveProperties(*this));    // Wszystkie pola BppProperty.
        Data.Set("time", double(UGameplayStatics::GetTimeSeconds()));
        UGameplayStatics::SaveGameToSlot(Data, "slot1");
    }
    BppFunction()
    void Load() {
        FJson Data;
        if (UGameplayStatics::LoadGameFromSlot(Data, "slot1")) UGameplayStatics::LoadProperties(*this, Data["progress"]);
    }
    BppFunction()
    void NextLevel() { GetWorld()->OpenLevel("Level" + std::to_string(++Level)); }
};
```

Zapisy są w folderze `Saved` projektu. `OpenLevel("Level2")` otwiera `Content/Level2.bppasset`, który zrobisz przez **File → Save level as**, a skrypty zaczynają od nowa. Po zatrzymaniu Play wraca scena, od której zaczynałeś.

## Szukanie błędów

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class DebugExample : public AActor {
protected:
    void Tick(float) override {
        Print(GetActorLocation());                                                   // liczba, tekst, bool lub wektor
        GetWorld()->PrintString("Prędkość " + GetVelocity().ToString(), 1, FColor::Yellow, 1);    // klucz 1: ta sama linia
        GetWorld()->DrawDebugArrow(GetActorLocation(), GetActorLocation() + GetActorForwardVector() * 2);
        GetWorld()->DrawDebugSphere(GetActorLocation(), 3, FColor::Red);
        GetWorld()->DrawDebugBox(GetActorLocation(), GetActorExtent(), GetActorRotation());
        BPP_PROFILE_SCOPE("Moj kod");                                                 // czas w profilerze (F3)
        if (GetActorLocation().Y < -50) LOG_ERR("Obiekt spadł ze sceny");             // bpp-engine.log
    }
};
```

W konsoli (`~`) działają też własne zmienne:

```cpp
#include "Gameplay/Game.hpp"

static TConsoleVariable<float> CVarEnemySpeed("game.EnemySpeed", 3.f, "Predkosc wrogow", ConsoleSave, 0, 20);

float EnemySpeed() { return *CVarEnemySpeed; }
```

## Matematyka

| Funkcja | Działanie |
| --- | --- |
| `FVector(x, y, z)` | Dodawanie, mnożenie, `Size()`, `GetSafeNormal()`, `Dist(a, b)`, `DotProduct`, `CrossProduct`. |
| `FRotator(pitch, yaw, roll)` | `Vector()`, `RotateVector(v)`, `GetNormalized()`. |
| `FMath::FInterpTo(teraz, cel, dt, szybkość)` | Płynne dojście do celu. `VInterpTo` dla wektorów, `RInterpTo` dla obrotów. |
| `FMath::FInterpConstantTo(…)` | Dojście ze stałą prędkością. |
| `FMath::RandRange(a, b)`, `VRand()`, `RandBool()` | Losowość. |
| `FMath::Lerp`, `Clamp`, `GetMappedRangeValueClamped`, `SmoothStep` | Przeliczanie wartości. |
| `FMath::SinD(stopnie)`, `CosD(stopnie)` | Funkcje dla stopni. |

`FVector` i `glm::vec3` zamieniają się same.

## Praca w tle

Długie obliczenia zrób poza główną pętlą. Sceny, aktorów i widgetów używaj tylko w głównym wątku.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Planner : public BppScript {
public:
    void OnStart() override {
        auto Result = std::make_shared<std::vector<FVector>>();
        auto Work = FTaskGraph::Run("Sciezka", [Result] { for (int i = 0; i < 1000; ++i) Result->push_back(FMath::VRand()); });
        FTaskGraph::RunOnMainThread("Gotowe", [Result] { Print("Punktów: " + std::to_string(Result->size())); }, {Work});
    }
};
```

Zadanie powinno skończyć się przed zmianą kodu i przed końcem gry, więc nie przechwytuj w nim `this`.

## Modele i assety

Asset ma jedną nazwę w całym silniku: w skryptach, scenach i edytorze. `"Auto"` to `Content/Auto.bppasset` w projekcie, a `"Auto:Kolo"` to część tej paczki. Folder możesz pominąć, jeśli nazwa się nie powtarza.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Garage : public AActor {
protected:
    void BeginPlay() override {
        // Cały model. Pozostałe części są przyczepione do pierwszej.
        Car = GetWorld()->SpawnModel("Auto", {0, 0, -5});
        // Pojedyncza siatka jako nowy obiekt z fizyką.
        FActorSpawnParameters Wheel;
        Wheel.Mesh = "Auto:Kolo";
        if (auto* Spare = GetWorld()->SpawnActor<AActor>({2, 1, 0}, {}, Wheel)) Spare->AddBody(EBody::Dynamic);
    }
    void OnClicked() override {
        SetMesh("Auto:Kolo");           // Inna siatka na tym obiekcie.
        ApplyMaterial("Zloto");         // Kolor, połysk i tekstura z materiału.
    }
private:
    AActor* Car = nullptr;
};
```

Import i eksport z kodu to te same funkcje, których używa edytor:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ModelTools : public BppScript {
public:
    BppFunction()
    void ImportCar() {
        std::string Message;
        const auto Name = UAssetTools::Import("C:/Modele/Auto.fbx", "Pojazdy", Message);
        Print(Name.empty() ? Message : "Gotowe: " + Name);
    }
    BppFunction()
    void ExportScene() {
        std::string Message;
        if (!UAssetTools::ExportObjects(GetWorld()->GetScene(), {}, "C:/Modele/Scena.fbx", Message)) Print(Message);
    }
    void OnStart() override {
        for (const auto& Item : FAssets::Get().List(EAssetType::Model)) Print(Item.Name);
    }
    void OnUpdate(float) override {}
    void OnStop() override {}
};
```

| Funkcja | Działanie |
| --- | --- |
| `SpawnModel(nazwa, miejsce, obrót, skala)` | Wstawia model i zwraca jego pierwszą część. |
| `SetMesh`, `SetTexture`, `ApplyMaterial` | Siatka, tekstura i materiał obiektu. Zwracają `false`, gdy assetu nie ma. |
| `UAssetTools::Import`, `Export` | Pliki innych programów: FBX, GLB, OBJ, STL, obrazy i dźwięki. |
| `FAssets::Get().List(typ)` | Lista assetów projektu. |

**Skrypty i edytor używają tych samych funkcji.** `SetTexture`, `AddImpulse`, `AddBody` czy `SpawnActor` tylko wywołują `Scene`, tak jak przyciski w edytorze. `GetWorld()->GetScene()` daje Ci więc wszystko, co umie edytor.

## Mniej wierzchołków z daleka

Silnik zawsze upraszcza dalekie siatki. Własne zasady ustawisz dla każdego obiektu. Metoda `AveragePosition` łączy sąsiednie wierzchołki w jeden, a jego pozycja, normalna i UV to średnia starych.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class FarTree : public AActor {
protected:
    void BeginPlay() override {
        FLodSettings Lod;
        Lod.method = ELodMethod::AveragePosition;
        Lod.share = {.5f, .25f, .1f};               // Zostaje 50%, 25% i 10% wierzchołków.
        Lod.distance = {10, 25, 60};                // Od tylu metrów.
        Lod.transition = ELodTransition::Smooth;    // Wierzchołki płyną na nowe miejsca.
        SetLodSettings(Lod);
        SetMaxDrawDistance(200);                    // Dalej obiekt znika.
    }
};
```

| Funkcja lub pole | Działanie |
| --- | --- |
| `SetForcedLod(n)` | Zawsze ten poziom. 0 to pełna siatka, −1 znowu wybiera sam. |
| `GetCurrentLod()`, `GetNumLods()`, `GetNumVertices(poziom)` | Co jest teraz rysowane. |
| `bias` | Dodatni szybciej upraszcza, ujemny dłużej trzyma szczegóły. |
| `areaWeighted` | `true` liczy średnią ważoną polem trójkątów, `false` zwykłą. |
| `builder` | Nazwa Twojej własnej metody. |

- Metodę, udziały i przejście ustaw w `BeginPlay`, bo ich zmiana przelicza siatkę. Odległości i `bias` możesz zmieniać w każdej klatce.
- To samo jest w Details → Mesh, a dla wszystkich obiektów w konsoli: `r.LodMethod 1`, `r.LodTransition 1`, `r.LodBias`, `r.MaxDrawDistance`.
- Bez `distance` poziom wybiera się sam, żeby błąd na ekranie był mniejszy niż `r.LodPixels`.
- Przy tej samej liczbie wierzchołków domyślna metoda jest zwykle dokładniejsza. Średnia wygrywa tam, gdzie siatka ma ostre ścianki na okrągłym kształcie.

**Własna metoda** dostaje siatkę i docelową liczbę wierzchołków, a oddaje prostszą. Ta poniżej dzieli przestrzeń na kostki i liczy średnią w każdej z nich:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class CellRock : public AActor {
    static BPP::Mesh::FSimpleMesh Cells(const std::vector<Vertex>& Vertices, const std::vector<uint16_t>& Indices, size_t Target) {
        BPP::Mesh::FSimpleMesh Mesh;
        const float Size = 2.5f / std::sqrt(float(Target));
        std::map<std::array<int, 3>, uint16_t> Cells;
        std::vector<float> Count;
        for (const auto& V : Vertices) {
            const auto C = glm::ivec3(glm::floor(V.pos / Size));
            const auto [Cell, bNew] = Cells.try_emplace({C.x, C.y, C.z}, uint16_t(Mesh.vertices.size()));
            if (bNew) { Mesh.vertices.push_back(V); Count.push_back(1); }
            else { Mesh.vertices[Cell->second].pos += V.pos; ++Count[Cell->second]; }
            Mesh.parents.push_back(Cell->second);       // Dokąd trafił stary wierzchołek.
        }
        for (size_t i = 0; i < Count.size(); ++i) Mesh.vertices[i].pos /= Count[i];
        for (size_t t = 0; t < Indices.size(); t += 3) {
            const auto A = Mesh.parents[Indices[t]], B = Mesh.parents[Indices[t + 1]], C = Mesh.parents[Indices[t + 2]];
            if (A != B && B != C && C != A) for (const auto I : {A, B, C}) Mesh.indices.push_back(uint16_t(I));
        }
        return Mesh;
    }
    void Use() {
        BPP::Mesh::SetLodBuilder("Kostki", Cells);
        FLodSettings Lod;
        Lod.method = ELodMethod::Custom;
        Lod.builder = "Kostki";
        SetLodSettings(Lod);
    }
protected:
    void BeginPlay() override { Use(); }
    void OnReloaded() override { Use(); }               // Nowy kod usuwa stare metody.
};
```

Funkcja działa w tle na innym wątku, więc nie może używać sceny.

## Optymalizacje włączane z kodu

Są wyłączone, dopóki ich nie włączysz, bo każda coś oddaje: dokładność w oddali, ostrość albo swobodę pisania.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class FastGame : public BppScript {
public:
    void OnStart() override {
        UOptimization::ApplyPreset(EOptimizationPreset::Balanced);
        UOptimization::Set(EOptimization::TickByDistance, true);
        UOptimization::SetValue("g.TickFar", 80);
    }
};
```

Zestawy to `Off`, `Battery`, `Balanced` i `MaxPerformance`. `Balanced` zawiera tylko to, czego nie widać. Po Stop wracają poprzednie wartości. To samo jest w Settings → Optimization, a w konsoli działa `optimize balanced`.

| Nazwa w `EOptimization` | Zmienna | Co robi |
| --- | --- | --- |
| `TickByDistance` | `g.TickByDistance` | Dalecy i niewidoczni aktorzy mają rzadszy `Tick` z sumą czasu. |
| `TickBudget` | `g.TickBudgetMs` | Limit czasu na `Tick` w klatce. Reszta aktorów czeka na następną. |
| `ParallelTick` | `g.ParallelTick` | Liczy `ParallelTick` na wielu rdzeniach. |
| `ParallelPhysics` | `p.Parallel` | Osobne grupy ciał liczą się naraz. Wynik jest identyczny. |
| `ReuseRestingContacts` | `p.ReuseResting` | Leżące obiekty nie są sprawdzane od nowa. Wynik jest identyczny. |
| `SleepSooner` | `p.SleepScale` | Wolne ciała szybciej zasypiają. |
| `SimpleFarPhysics` | `p.FarDistance` | Prostsza fizyka od tej odległości. |
| `FreezeFarPhysics` | `p.FreezeDistance` | Dalekie ciała stoją, aż podejdziesz. |
| `PhysicsRate` | `p.StepRate` | 60 zamiast 120 kroków na sekundę. |
| `DynamicResolution`, `RenderScale` | `r.DynamicResolution`, `r.RenderScale` | Mniej pikseli sceny. |
| `DepthPrepass` | `r.DepthPrepass` | Każdy piksel jest oświetlany raz. |
| `DistantShadows` | `r.ShadowInterval` | Dalekie cienie co kilka klatek. |
| `LodMethod`, `LodTransition`, `LodBias` | `r.LodMethod`, `r.LodTransition`, `r.LodBias` | [Mniej wierzchołków z daleka](#mniej-wierzchołków-z-daleka). |
| `MaxDrawDistance` | `r.MaxDrawDistance` | Dalej nic nie jest rysowane. |
| `InactiveFrameRate`, `DrawOnlyChanges` | `app.InactiveFps`, `app.DrawOnlyChanges` | Mniej klatek w tle i brak nowych, gdy nic się nie zmienia. |

**Pociski bez tworzenia i niszczenia.** Pula oddaje używane wcześniej obiekty:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class PoolBullet : public AActor {
public:
    FVector Velocity;
protected:
    void OnAcquired() override { Velocity = {}; }       // Za każdym wzięciem z puli.
    void Tick(float DeltaTime) override { AddActorWorldOffset(Velocity * DeltaTime); }
};

BppClass()
class PoolGun : public AActor {
protected:
    static FActorSpawnParameters Shape() {
        FActorSpawnParameters P;
        P.Shape = EPrimitive::Sphere;
        P.Scale = FVector(.1f);
        P.LifeSpan = 2;                                 // Potem wraca do puli.
        return P;
    }
    void BeginPlay() override {
        GetWorld()->PrepareActors<PoolBullet>(50, Shape());
        SetTimer(&PoolGun::Shoot, .1f, true);
    }
    void Shoot() {
        if (auto* Bullet = GetWorld()->AcquireActor<PoolBullet>(GetActorLocation(), GetActorRotation(), Shape()))
            Bullet->Velocity = GetActorForwardVector() * 40;
    }
};
```

**Wiele rdzeni.** Licz w `ParallelTick`, a zmieniaj świat w `Tick`:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class SwarmEnemy : public AActor {
public:
    SwarmEnemy() { SetParallelTick(true); }
protected:
    void ParallelTick(float) override {
        Push = {};
        for (auto* Other : GetWorld()->GetActorsInRadius<SwarmEnemy>(GetActorLocation(), 2, this))
            Push += GetActorLocation() - Other->GetActorLocation();
    }
    void Tick(float DeltaTime) override { AddActorWorldOffset(Push * DeltaTime); }
private:
    FVector Push;
};
```

W `ParallelTick` czytaj tylko dane, których nikt wtedy nie zmienia, i zapisuj tylko własne pola. `SpawnActor`, `Destroy`, `Print`, `SetTimer` i rysowanie kształtów zatrzymają tam grę z jasnym opisem błędu.

| Narzędzie | Do czego |
| --- | --- |
| `GetActorsInRadius<T>(miejsce, promień)`, `GetNearestActor<T>(miejsce)` | Szybkie szukanie aktorów, także bez fizyki. |
| `SetTickInterval(s)`, `SetAlwaysTick(true)`, `GetSignificance(odległość)` | Własne zasady `Tick` dla aktora. |
| `ParallelFor(n, funkcja)`, `ParallelReduce(…)` | Pętla na wielu rdzeniach. |
| `TSoaArray<A, B>` | Tysiące prostych danych ułożonych kolumnami. |
| `TArenaVector<T> v(GetWorld()->GetFrameArena())` | Pamięć tylko na tę klatkę. |
| `BPP_SCOPE_TIMER("Nazwa")`, `BPP_COUNT("Nazwa", n)` | Czas i liczba w oknie Statistics. |

## Unreal Engine a BPP Engine

| Unreal | BPP Engine |
| --- | --- |
| `UCLASS()`, `UPROPERTY()`, `UFUNCTION()` | `BppClass()`, `BppProperty()`, `BppFunction()`. `GENERATED_BODY()` nie jest potrzebne. |
| `AActor`, `APawn`, `ACharacter` | Te same nazwy i główne funkcje. |
| `SetupPlayerInputComponent(UInputComponent*)` | `SetupInput(FInputComponent& Input)`, dalej `Input.BindAction(…)`. |
| `NotifyHit`, `NotifyActorBeginOverlap` | `OnHit`, `OnBeginOverlap`. |
| `AGameModeBase` | Klasa z `BppScript`. |
| `UUserWidget`, `meta=(BindWidget)` | `BPP::UserWidget`, `BppProperty(BindWidget)`. |
| `GEngine->AddOnScreenDebugMessage` | `Print(…)` lub `GetWorld()->PrintString(…)`. |
| `UE_LOG` | `LOG_OUT`, `LOG_WARN`, `LOG_ERR`. |
| `FString`, `TEXT("…")` | `std::string`, zwykły tekst. |
| `TArray`, `TMap` | `std::vector`, `std::map`. |
| `UKismetMathLibrary`, `UGameplayStatics` | `FMath`, `UGameplayStatics`. |
| Oś Z w górę, centymetry | Oś Y w górę, metry, −Z do przodu. |
| `Super::BeginPlay()` | Nazwa klasy bazowej: `ACharacter::BeginPlay()`. |

## Czego jeszcze nie ma

- Animacji szkieletowych, nawigacji (NavMesh), sieci i padów.

## Lista funkcji

Funkcje pogrupowane według nagłówków. Lista powstaje z kodu: po zmianie silnika uruchom `Binaries/build_docs.exe`.

<!-- API: poczatek, tworzy Binaries/build_docs.exe -->

### Gra i skrypty

**`Gameplay/Actor.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `UWorld* GetWorld()` | The world of the running game. Null while nothing plays. |
| `template<class T> T* Cast(AActor* Actor)` | Object with another type, or null. |
| `template<class T> const T* Cast(const AActor* Actor)` |  |
| `bool IsValid(const AActor* Actor)` |  |
| `bool IsActorClass(const BppClass& Class)` | True for classes that can be added to an object. |
| `std::vector<std::pair<std::string, BppValue>> DefaultValues(const BppClass& Class)` | All properties with the values of a new object, by name. |

#### FHitResult

What a line or a collision touched.

| Deklaracja | Opis |
| --- | --- |
| `bool bBlockingHit = false` |  |
| `FVector ImpactPoint, ImpactNormal` |  |
| `float Distance = 0` |  |
| `float Impulse = 0` | Strength of a collision. 0 for a line. |
| `AActor* Actor = nullptr` |  |
| `AActor* GetActor() const` |  |

#### AActor

`class AActor : public BppScript`

Base class of code for objects. Add it to an object in Details > Scripts or create it with SpawnActor.

| Deklaracja | Opis |
| --- | --- |
| `void BeginPlay()` | Once at the start of the game or when the actor is spawned. |
| `void Tick(float DeltaTime)` | Every frame. DeltaTime is in seconds. |
| `void ParallelTick(float DeltaTime)` | Work before Tick that may run on another thread at the same time as that of other actors. Call SetParallelTick(true) to receive it. Write only members of this object, and read only things that no ParallelTick changes. Spawn, Destroy, Print, timers and moving belong into Tick, which follows on the main thread. |
| `float GetSignificance(float Distance) const` | How important it is that this actor is up to date, from 1 (every frame) to 0 (rarely). Used by g.TickByDistance. *Distance*: To the camera. It is already larger for actors that are not in the view. |
| `void OnAcquired()` | The actor was taken by AcquireActor. Set health and similar values here, because BeginPlay runs only once. |
| `void OnReleased()` | The actor goes back to the pool: hidden, without physics and without Tick until it is taken again. |
| `void FixedTick(float DeltaTime)` | Before every step of physics (120 times per second). The right place for forces. |
| `void EndPlay()` | When the actor is destroyed or the game ends. |
| `void SetupInput(FInputComponent& Input)` | Connect keys to functions. Called before BeginPlay and again after new code was loaded. |
| `void SetupTimers()` | Start timers here. Called before BeginPlay and again after new code was loaded, because that ends all timers. |
| `void OnHit(AActor* Other, const FHitResult& Hit)` | The object started to touch another one. |
| `void OnBeginOverlap(AActor* Other)` | Something entered or left. One of both objects is a trigger. |
| `void OnEndOverlap(AActor* Other)` |  |
| `void OnClicked()` | The left mouse button was pressed over the object. |
| `void OnReloaded()` | New code was loaded while the game runs. Properties have their old values, other members start again. |
| `bool IsValid() const` | False after the object was destroyed. |
| `static bool IsValid(const AActor* Actor)` | False for null and for destroyed objects. |
| `std::string GetName() const` |  |
| `bool SetName(const std::string& Name)` |  |
| `std::string GetClassName() const` |  |
| `bool IsA(const std::string& ClassName) const` | True for the class itself and everything that derives from it. |
| `EPrimitive GetPrimitive() const` |  |
| `bool ActorHasTag(const std::string& Tag) const` |  |
| `void AddTag(const std::string& Tag)` |  |
| `void RemoveTag(const std::string& Tag)` |  |
| `template<class T> T* GetScript() const` | Another script of the same object. |
| `UWorld* GetWorld() const` |  |
| `FVector GetActorLocation() const` |  |
| `FRotator GetActorRotation() const` |  |
| `FVector GetActorScale3D() const` |  |
| `FTransform GetActorTransform() const` |  |
| `void SetActorLocation(const FVector& Location)` |  |
| `void SetActorRotation(const FRotator& Rotation)` |  |
| `void SetActorScale3D(const FVector& Scale)` |  |
| `void SetActorLocationAndRotation(const FVector& Location, const FRotator& Rotation)` |  |
| `void SetActorTransform(const FTransform& Transform)` |  |
| `void AddActorWorldOffset(const FVector& Offset)` |  |
| `void AddActorLocalOffset(const FVector& Offset)` | Offset along the own axes: X right, Y up, -Z forward. |
| `void AddActorWorldRotation(const FRotator& Rotation)` |  |
| `void AddActorLocalRotation(const FRotator& Rotation)` |  |
| `FVector GetActorForwardVector() const` |  |
| `FVector GetActorRightVector() const` |  |
| `FVector GetActorUpVector() const` |  |
| `void LookAt(const FVector& Target)` |  |
| `float GetDistanceTo(const AActor* Other) const` |  |
| `FVector GetActorExtent() const` | Size of the box around the object, half of each side. |
| `void AttachToActor(AActor* Parent)` | Move with another actor from now on. Null ends it. |
| `AActor* GetAttachParentActor() const` |  |
| `void SetActorHiddenInGame(bool bHidden)` |  |
| `bool IsHidden() const` |  |
| `bool SetTexture(const std::string& Asset)` | Texture asset, for example "grass" or "Car:paint". Empty removes the texture. See Engine/Assets/Assets.hpp for names. |
| `bool SetMesh(const std::string& Asset)` | Show another mesh, for example "Car:Wheel". |
| `bool ApplyMaterial(const std::string& Asset)` | Take color, shine and texture from a material asset. |
| `FMaterial GetMaterial() const` | Color, roughness, metal and everything else of the surface at once. |
| `void SetMaterial(const FMaterial& Material)` |  |
| `void SetColor(const BPP::FLinearColor& Color)` | Multiplied with the texture. A is the opacity. |
| `void SetOpacity(float Opacity)` |  |
| `void SetRoughness(float Roughness)` | 0 is polished, 1 has no highlight. |
| `void SetMetallic(float Metallic)` |  |
| `void SetEmission(float Emission)` | The surface glows. 1 is as bright as its color. |
| `void SetTextureTiling(float U, float V, float OffsetU = 0, float OffsetV = 0)` | How often the texture repeats, and where it begins. Change the offset in Tick for flowing water. |
| `void SetCastShadow(bool bCast)` |  |
| `void SetLodSettings(const FLodSettings& Settings)` | How the object looks from a distance: method, number of vertices and distances of the levels. |
| `FLodSettings GetLodSettings() const` |  |
| `void SetForcedLod(int Level)` | Always draw this level. 0 is the full mesh, -1 chooses by distance again. |
| `void SetMaxDrawDistance(float Distance)` | Do not draw the object when the camera is farther away. 0 has no limit. |
| `int GetCurrentLod() const` | Level in the last picture, 0 is the full mesh. -1 if the object is hidden, too small or too far away. |
| `int GetNumLods() const` | Levels with the full mesh. New levels of large meshes appear a moment after SetLodSettings. |
| `int GetNumVertices(int Level = 0) const` |  |
| `int GetNumTriangles(int Level = 0) const` |  |
| `void SetLightIntensity(float Power)` | Only for lights. |
| `float GetLightIntensity() const` |  |
| `void SetLightColor(const BPP::FLinearColor& Color)` |  |
| `void SetLightRange(float Range)` |  |
| `void SetFieldOfView(float Degrees)` | Only for cameras, in degrees. |
| `bool AddBody(EBody Kind)` | Give the object physics like the buttons in Details, for example EBody::Dynamic or EBody::Character. |
| `bool RemoveBody()` |  |
| `void SetMotion(EMotion Motion)` | Disabled: no collision. Static: does not move. Dynamic: gravity and impacts. Kinematic: moves by velocity and pushes. |
| `EMotion GetMotion() const` |  |
| `void SetSimulatePhysics(bool bSimulate)` |  |
| `bool IsSimulatingPhysics() const` |  |
| `void SetTrigger(bool bTrigger)` | A trigger reports overlaps and lets everything through. |
| `FVector GetVelocity() const` | Units per second. |
| `void SetVelocity(const FVector& Velocity)` |  |
| `FVector GetAngularVelocity() const` | Radians per second around the world axes. |
| `void SetAngularVelocity(const FVector& Velocity)` |  |
| `void AddImpulse(const FVector& Impulse)` | Sudden push. The change of the velocity is the impulse divided by the mass. |
| `void AddForce(const FVector& Force)` | Continuous push. Call it in every FixedTick. |
| `void AddTorque(const FVector& Torque)` |  |
| `float GetMass() const` |  |
| `void SetMass(float Mass)` |  |
| `void SetGravityScale(float Scale)` |  |
| `void SetBounce(float Bounce)` |  |
| `void SetFriction(float Friction)` |  |
| `void SetLockRotation(bool bLock)` |  |
| `bool IsOnGround() const` | Standing on something. |
| `BPP::Physics::Body* GetBody() const` | Every setting of the body. |
| `void Destroy()` | Remove the object at the end of the frame. |
| `void SetLifeSpan(float Seconds)` | Destroy the object after some seconds. 0 stops the countdown. |
| `float GetLifeSpan() const` |  |
| `bool IsPendingKill() const` |  |
| `void SetActorTickEnabled(bool bEnabled)` | False skips Tick and FixedTick. |
| `void SetTickInterval(float Seconds)` | Seconds between two calls of Tick. DeltaTime is then the whole time since the last one. 0 is every frame. |
| `float GetTickInterval() const` |  |
| `void SetAlwaysTick(bool bAlways)` | Tick every frame even if g.TickByDistance or g.TickBudgetMs would wait. Pawns begin with true. |
| `void SetParallelTick(bool bParallel)` | Receive ParallelTick. The threads are used while g.ParallelTick is on, otherwise it runs on the main thread. |
| `bool IsPooled() const` | Waiting in the pool of AcquireActor. |
| `void DisableInput()` |  |
| `void EnableInput()` |  |
| `FTimerManager& GetWorldTimerManager() const` | Timers stop by themselves together with the game. |
| `template<class T> FTimerHandle SetTimer(void (T::*Function)(), float Seconds, bool bLoop = false)` | Call a member function later. The timer ends when the actor is destroyed. |
| `FTimerHandle SetTimer(std::function<void()> Function, float Seconds, bool bLoop = false)` |  |
| `void ClearTimer(FTimerHandle& Handle)` |  |
| `bool bCanEverTick = true` |  |
| `std::unique_ptr<FInputComponent> InputComponent` | Bindings of this actor. They are removed together with it. |
| `int GetIndex() const` | Place of the object in the scene arrays, or -1. It changes when other objects are removed. Entry in Component::scripts. SIZE_MAX for scripts added by code. |

**`Gameplay/World.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `void PrintString(const std::string& Text, float Seconds = 3, const FLinearColor& Color = FColor::Cyan)` | Text on the screen of the game and in the console. |
| `template<class T> void Print(const T& Value)` |  |

#### FColor

| Deklaracja | Opis |
| --- | --- |
| `const FLinearColor White{1, 1, 1, 1}, Black{0, 0, 0, 1}, Red{1, .05f, .05f, 1}, Green{.05f, .8f, .1f, 1}, Blue{.1f, .3f, 1, 1}, Yellow{1, .85f, .05f, 1}, Orange{1, .4f, .02f, 1}, Cyan{.05f, .9f, .9f, 1}, Purple{.6f, ....` |  |

#### FActorSpawnParameters

| Deklaracja | Opis |
| --- | --- |
| `EPrimitive Shape = EPrimitive::Cube` |  |
| `FVector Scale{1, 1, 1}` |  |
| `std::string Name, Texture` |  |
| `std::string Mesh` | Mesh asset instead of the shape, for example "Car:Wheel". |
| `EMotion Motion = EMotion::Disabled` |  |
| `float LifeSpan = 0` | Seconds until it is destroyed. 0 keeps it. |

#### UWorld

| Deklaracja | Opis |
| --- | --- |
| `template<class T> T* SpawnActor(const FVector& Location = {}, const FRotator& Rotation = {}, const FActorSpawnParameters& Parameters = {})` | New object with this class. Null when the scene is full. BeginPlay has already run. |
| `AActor* SpawnActor(const std::string& ClassName, const FVector& Location = {}, const FRotator& Rotation = {}, const FActorSpawnParameters& Parameters = {})` |  |
| `AActor* SpawnCopy(const AActor* Original, const FVector& Location, const FRotator& Rotation = {})` | Copy of an object with its mesh, physics and scripts, like a prefab. Put a hidden original into the scene. |
| `AActor* SpawnCopy(const std::string& Name, const FVector& Location, const FRotator& Rotation = {})` |  |
| `AActor* SpawnModel(const std::string& Asset, const FVector& Location = {}, const FRotator& Rotation = {}, const FVector& Scale = FVector(1))` | Place a model asset. Returns its first part, and all others are attached to it. |
| `bool DestroyActor(AActor* Actor)` |  |
| `AActor* FindActor(const std::string& Name)` | Object with this name. Works for objects without scripts as well. |
| `template<class T> T* FindActor(const std::string& Name)` |  |
| `template<class T> std::vector<T*> GetAllActorsOfClass()` |  |
| `template<class T> T* GetActorOfClass()` |  |
| `std::vector<AActor*> GetAllActorsWithTag(const std::string& Tag)` |  |
| `std::vector<AActor*> GetActors() const` | Every script that belongs to an object. |
| `AActor* ActorOf(int Index)` | First script of an object. An object without scripts gets a plain AActor. |
| `template<class T> T* GetScript() const` | Global script (a class deriving from BppScript). |
| `size_t GetNumActors() const` |  |
| `template<class T> T* AcquireActor(const FVector& Location = {}, const FRotator& Rotation = {}, const FActorSpawnParameters& Parameters = {})` | Like SpawnActor, but takes an actor that was released before. That is much faster for bullets, effects and waves of enemies, because the scene keeps its size. BeginPlay runs only for a really new actor, OnAcquired every time. |
| `AActor* AcquireActor(const std::string& ClassName, const FVector& Location = {}, const FRotator& Rotation = {}, const FActorSpawnParameters& Parameters = {})` |  |
| `void ReleaseActor(AActor* Actor)` | Put an actor back into its pool. The end of its LifeSpan does the same. One that never came from there is destroyed. |
| `template<class T> size_t PrepareActors(size_t Count, const FActorSpawnParameters& Parameters = {})` | Create actors for later, for example while the level starts. Returns how many wait now. |
| `size_t GetNumPooledActors() const` |  |
| `bool LineTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, const AActor* Ignore = nullptr)` | First object with physics between two points. |
| `std::vector<AActor*> SphereOverlapActors(const FVector& Center, float Radius, const AActor* Ignore = nullptr)` |  |
| `std::vector<AActor*> GetActorsInRadius(const FVector& Center, float Radius, const AActor* Ignore = nullptr)` | All objects in a ball, in the order of the scene. |
| `template<class T> std::vector<T*> GetActorsInRadius(const FVector& Center, float Radius, const AActor* Ignore = nullptr)` |  |
| `template<class T = AActor> T* GetNearestActor(const FVector& Center, float MaxDistance = 1e6f, const AActor* Ignore = nullptr)` | Nearest object with a script of this class, or null. |
| `void DeprojectMousePositionToWorld(FVector& Location, FVector& Direction) const` | Ray from the camera through the mouse. |
| `AActor* GetActorUnderCursor()` | Object under the mouse, also without physics. |
| `float GetTimeSeconds() const` |  |
| `float GetDeltaSeconds() const` |  |
| `void SetGlobalTimeDilation(float Scale)` | 0.5 is slow motion. |
| `float GetGlobalTimeDilation() const` |  |
| `void SetGravity(const FVector& Gravity)` |  |
| `FVector GetGravity() const` |  |
| `void SetGamePaused(bool bPaused)` | Stops Tick, physics and timers. Interface pages and SetupInput bindings marked for it go on. |
| `bool IsGamePaused() const` |  |
| `void RestartLevel()` | Start the scene again at the end of the frame. |
| `void OpenLevel(const std::string& Name)` | Open another scene of the project, for example "Level2". |
| `void QuitGame()` | End Play. |
| `FTimerManager& GetTimerManager()` |  |
| `FArena& GetFrameArena()` | Memory for this frame only: TArenaVector<int> List(GetWorld()->GetFrameArena()); It is empty again at the next Tick. |
| `static float PhysicsStep()` | Seconds of one step of physics, 1/120 unless p.StepRate was changed. |
| `void SetViewTarget(const AActor* Actor)` | Look through a camera object, or from the place of any other object. |
| `bool SetViewTarget(const std::string& Name)` |  |
| `void SetCameraLocationAndRotation(const FVector& Location, const FRotator& Rotation, float FieldOfView = 0)` | Place the view freely. Field of view 0 keeps the present one. |
| `void SetCameraOrbit(const FVector& Target, const FRotator& Rotation, float Distance, float FieldOfView = 0)` | Look at a point from a distance. Yaw 0 looks along -Z. |
| `FVector GetCameraLocation() const` |  |
| `FRotator GetCameraRotation() const` |  |
| `BPP::SceneEditor::FEnvironment& GetEnvironment()` | Direct access to everything in Details, Scene. Stop gives the old values back. |
| `void SetSun(float Height, float Direction, float Strength = 1, const FLinearColor& Color = FColor::White)` | Height above the horizon and direction around the vertical axis in degrees. |
| `void SetSkyVisible(bool bVisible)` |  |
| `void SetSkyColors(const FLinearColor& Zenith, const FLinearColor& Horizon, const FLinearColor& Ground)` |  |
| `void SetFog(float Density, const FLinearColor& Color, float FromHeight = 0, float Falloff = 0)` | Density 0.02 hides things after about 100 units, 0 removes the fog. |
| `uint32_t SpawnEmitterAtLocation(const FParticleSettings& Settings, const FVector& Location, const FRotator& Rotation = {})` | Start a particle effect, for example FParticleSettings::Explosion(). Include Gameplay/Particles.hpp. |
| `uint32_t SpawnEmitterAttached(const FParticleSettings& Settings, AActor* Parent, const FVector& Offset = {})` | The effect follows an actor. Particles that exist already stay where they are. |
| `void StopEmitter(uint32_t Handle, bool bRemove = false)` | No new particles appear. bRemove also removes the present ones. |
| `bool SetEmitterLocation(uint32_t Handle, const FVector& Location, const FRotator& Rotation = {})` |  |
| `bool IsEmitterActive(uint32_t Handle) const` |  |
| `size_t GetNumParticles() const` |  |
| `void SetMouseLocked(bool bLocked)` | Hide the mouse and keep it in the view, for games that turn the camera with it. |
| `bool IsMouseLocked() const` |  |
| `FVector2D GetMouseDelta() const` | Movement since the last frame in pixels. |
| `FVector2D GetMousePositionInView() const` | Position in the view in pixels. |
| `FVector2D GetViewportSize() const` |  |
| `void PrintString(const std::string& Text, float Seconds = 3, const FLinearColor& Color = FColor::Cyan, int Key = -1)` | Text in the corner of the view and in the console. The same key replaces the last text. |
| `void DrawDebugLine(const FVector& Start, const FVector& End, const FLinearColor& Color = FColor::Green, float Seconds = 0, float Thickness = 2)` | Seconds 0 shows a shape for one frame. |
| `void DrawDebugPoint(const FVector& Location, float Size = 8, const FLinearColor& Color = FColor::Green, float Seconds = 0)` |  |
| `void DrawDebugSphere(const FVector& Center, float Radius, const FLinearColor& Color = FColor::Green, float Seconds = 0, float Thickness = 2)` |  |
| `void DrawDebugBox(const FVector& Center, const FVector& Extent, const FRotator& Rotation = {}, const FLinearColor& Color = FColor::Green, float Seconds = 0, float Thickness = 2)` |  |
| `void DrawDebugArrow(const FVector& Start, const FVector& End, const FLinearColor& Color = FColor::Yellow, float Seconds = 0, float Thickness = 2)` |  |
| `BPP::SceneEditor::Scene& GetScene() const` |  |
| `BppEngine* GetEngine() const` |  |
| `void BeginPlay(std::vector<std::unique_ptr<BppScript>> global)` | Create all scripts and start them. The scene must already have its play state. |
| `void Tick(float real, bool playing, bool focused)` | *real*: Seconds of real time. The mouse and pages go on while the game is paused. |
| `void FixedTick(float step)` |  |
| `void AfterStep()` | Report touches of the last physics step. |
| `void EndPlay()` |  |
| `void MousePressed()` |  |
| `void BeginReload()` | Remove all script objects and remember their properties, because their code is replaced. |
| `void EndReload(std::vector<std::unique_ptr<BppScript>> global)` |  |
| `void* Running(int object, size_t slot) const` | Running script of an entry in Details, or null. |
| `int CallFunction(const std::string& className, const std::string& function, const std::vector<BppValue>& arguments)` | Call a reflected function on every running object of a class. |
| `const std::string& Failure() const` | Why the game has to stop: a script failed. Empty while everything is fine. |
| `float Dilation() const` |  |
| `const std::vector<FMessage>& Messages() const` |  |
| `uint64_t ShapeRevision() const` | Changes whenever debug shapes changed. |
| `void CollectShapes(std::vector<OverlayShape>& out) const` |  |
| `bool UsesCamera() const` | True after the game placed the camera, which then has to be given back. |
| `bool WantsRestart() const` |  |
| `bool WantsQuit() const` |  |
| `std::string TakeNextLevel()` |  |

#### UWorld::FMessage

| Deklaracja | Opis |
| --- | --- |
| `std::string Text` |  |
| `FLinearColor Color` |  |
| `float Left` |  |
| `int Key` |  |

#### UGameplayStatics

Functions without an object, with the names of Unreal Engine.

| Deklaracja | Opis |
| --- | --- |
| `static float GetTimeSeconds()` |  |
| `static void SetGamePaused(bool bPaused)` |  |
| `static void SetGlobalTimeDilation(float Scale)` |  |
| `static void OpenLevel(const std::string& Name)` |  |
| `static void QuitGame()` |  |
| `static bool SaveGameToSlot(const FJson& Data, const std::string& Slot)` | Write data to Saved/<Slot>.json in the project. |
| `static bool LoadGameFromSlot(FJson& Data, const std::string& Slot)` |  |
| `static bool DoesSaveGameExist(const std::string& Slot)` |  |
| `static bool DeleteGameInSlot(const std::string& Slot)` |  |
| `static FJson SaveProperties(const BppScript& Script)` | Every BppProperty of an object as data, and back. |
| `static void LoadProperties(BppScript& Script, const FJson& Data)` |  |
| `static uint32_t PlaySound2D(const std::string& Asset, float Volume = 1, float Pitch = 1, bool bLoop = false)` | Play a sound asset. Several sounds may play at once. Returns a handle or 0. |
| `static uint32_t PlaySoundAtLocation(const std::string& Asset, const FVector& Location, float Volume = 1, float Pitch = 1)` | Quieter with the distance to the camera. |
| `static void StopSound(uint32_t Handle)` |  |
| `static void StopAllSounds()` |  |
| `static void SetMasterVolume(float Volume)` |  |

**`Gameplay/Character.hpp`**

#### APawn

`class APawn : public AActor`

Actor that is moved by a player or by code.

| Deklaracja | Opis |
| --- | --- |
| `APawn()` | Input and the camera need every frame. |
| `void AddMovementInput(const FVector& Direction, float Scale = 1)` | Ask for a movement in a direction of the world. The scale is usually an axis value. |
| `FVector ConsumeMovementInputVector()` | Sum of all requests since the last call, at most 1 long. |
| `void AddControllerYawInput(float Degrees)` | Turn the view. The object itself does not turn. |
| `void AddControllerPitchInput(float Degrees)` |  |
| `FRotator GetControlRotation() const` |  |
| `void SetControlRotation(const FRotator& Rotation)` |  |

#### ACharacter

`class ACharacter : public APawn`

Character that walks, runs, jumps and has a camera. It works without any code: add it to a capsule and press Play. Keys: MoveForward, MoveRight, LookUp, Turn, Jump and Sprint. Change them in SetupInput with Input.AddAction and Input.AddAxis.

| Deklaracja | Opis |
| --- | --- |
| `float WalkSpeed = 5` | Units per second. |
| `float SprintSpeed = 9` |  |
| `float JumpSpeed = 5.5f` | Upward speed of a jump. |
| `float AirControl = .3f` | How well it can be steered in the air. 0 is not at all. |
| `int JumpMaxCount = 1` | Jumps without touching the ground, 2 is a double jump. |
| `bool bPlayerControlled = true` | False for characters that are not moved by the player. |
| `float CameraDistance = 5` | Distance of the camera. 0 is the view from the eyes. |
| `float CameraHeight = .8f` | Height of the camera target above the middle of the object. |
| `float MouseSensitivity = .12f` |  |
| `float FieldOfView = 70` |  |
| `void Jump()` |  |
| `void StopJumping()` |  |
| `void Sprint()` |  |
| `void StopSprinting()` |  |
| `bool IsFalling() const` |  |
| `bool IsSprinting() const` |  |
| `void MoveForward(float Value)` |  |
| `void MoveRight(float Value)` |  |
| `void LookUp(float Value)` |  |
| `void Turn(float Value)` |  |
| `void SetupInput(FInputComponent& Input)` |  |
| `void BeginPlay()` |  |
| `void Tick(float DeltaTime)` |  |
| `void FixedTick(float DeltaTime)` |  |
| `void OnLanded()` | The character left or reached the ground. |
| `void OnJumped()` |  |

**`Gameplay/Particles.hpp`**

#### FParticleSettings

Look and movement of the particles of one effect. The functions at the end return finished effects.

| Deklaracja | Opis |
| --- | --- |
| `float Rate = 30` | New particles per second. |
| `int Burst = 0` | Particles that appear at once at the start. |
| `float Duration = 0` | Seconds until no new ones appear. 0 never ends. An effect with only a burst ends by itself. |
| `int MaxParticles = 2000` |  |
| `float LifeTimeMin = 1, LifeTimeMax = 2` |  |
| `FVector Velocity{0, 1, 0}` | Along the axes of the effect, in units per second. |
| `float Spread = .3f` | Random speed in every direction. |
| `float SpawnRadius = .1f` | They appear inside of this ball. |
| `FVector Acceleration` | In the world, for example {0, -9.81, 0} for heavy sparks. |
| `float Drag = 0` | Part of the speed that is lost per second. |
| `float StartSize = .2f, EndSize = .4f` |  |
| `FLinearColor StartColor{1, 1, 1, 1}, EndColor{1, 1, 1, 0}` |  |
| `float Brightness = 1` | Above 1 it glows. |
| `float Glow = 0` | 1 adds light like fire, 0 covers like smoke. |
| `float Spin = 0` | Largest random turn in degrees per second. |
| `float Hardness = 0` | 1 are round dots with a sharp edge. |
| `std::string Texture` | Texture asset. Empty is a soft dot. |
| `static FParticleSettings Fire()` |  |
| `static FParticleSettings Smoke()` |  |
| `static FParticleSettings Sparks()` |  |
| `static FParticleSettings Explosion()` |  |
| `static FParticleSettings Snow()` |  |

#### AParticleEmitter

`class AParticleEmitter : public AActor`

Effect that can be added to any object in Details, without code. Subclasses can change Settings in BeginPlay before they call AParticleEmitter::BeginPlay.

| Deklaracja | Opis |
| --- | --- |
| `int Effect = 0` | 0 fire, 1 smoke, 2 sparks, 3 explosion, 4 snow. |
| `float Scale = 1` | Size of the whole effect. |
| `float Amount = 1` | Factor for the number of particles. |
| `bool bAutoActivate = true` | Begin together with the game. |
| `bool bHideObject = true` | The object itself is not visible. |
| `void Activate()` |  |
| `void Deactivate()` | No new particles appear. The present ones live on. |
| `FParticleSettings Settings` |  |
| `void BeginPlay()` |  |
| `void EndPlay()` |  |
| `void OnReloaded()` |  |
| `void OnAcquired()` |  |
| `void OnReleased()` |  |

**`Gameplay/Optimization.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EOptimization { DepthPrepass, RenderScale, DynamicResolution, LodMethod, LodTransition, LodBias, MaxDrawDistance, DistantShadows, TickByDistance, TickBudget, ParallelTick, ParallelPhysics, ReuseRestingContacts, S...` |  |
| `enum EOptimizationPreset { Off, Battery, Balanced, MaxPerformance }` |  |
| `void WatchSettings()` | Start to remember the settings that scripts change. Called when Play starts. |
| `void RestoreSettings()` | Give back the values from before. A setting that the user changed after the script keeps the value of the user. |

#### FOptimizationInfo

| Deklaracja | Opis |
| --- | --- |
| `EOptimization Id` |  |
| `std::string Name` | As in EOptimization, for example "TickByDistance". |
| `std::string Variable` | Name of the console variable. |
| `std::string Group, Help, Value` |  |
| `bool bEnabled = false` | The value differs from the default. |
| `bool bAvailable = false` | This version of the engine has the variable. |

#### UOptimization

| Deklaracja | Opis |
| --- | --- |
| `static bool Set(EOptimization Optimization, bool bEnabled)` | Turn one on with its usual value, or off. False when this version of the engine does not have it. |
| `static bool IsEnabled(EOptimization Optimization)` |  |
| `static bool SetValue(const std::string& Variable, const BppValue& Value)` | Change any console variable by name, for example a limit such as "g.TickFar". False for an unknown name. |
| `static BppValue GetValue(const std::string& Variable)` | Value of a console variable. An empty value for an unknown name. |
| `static void ApplyPreset(EOptimizationPreset Preset)` | Turn everything off and then on what belongs to the preset. |
| `static std::vector<FOptimizationInfo> GetAll()` |  |
| `static const char* GetVariable(EOptimization Optimization)` |  |

#### FScriptScope

Everything below is code of the game. Settings that change meanwhile belong to it.

**`Gameplay/Math.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `const FVector FVector::ZeroVector{0, 0, 0}, FVector::OneVector{1, 1, 1}, FVector::UpVector{0, 1, 0}, FVector::ForwardVector{0, 0, -1}, FVector::RightVector{1, 0, 0}` |  |
| `const FRotator FRotator::ZeroRotator{}` |  |
| `FRotator FVector::Rotation() const` |  |
| `std::string FVector::ToString() const` |  |

#### FVector

| Deklaracja | Opis |
| --- | --- |
| `float X = 0, Y = 0, Z = 0` |  |
| `operator glm::vec3() const` |  |
| `FVector operator-() const` |  |
| `FVector& operator+=(const FVector& b)` |  |
| `FVector& operator-=(const FVector& b)` |  |
| `FVector& operator*=(float s)` |  |
| `FVector& operator/=(float s)` |  |
| `bool operator==(const FVector& b) const` |  |
| `bool operator!=(const FVector& b) const` |  |
| `float& operator[](int axis)` |  |
| `float operator[](int axis) const` |  |
| `float Size() const` |  |
| `float Length() const` |  |
| `float SizeSquared() const` |  |
| `float SizeHorizontal() const` | Length on the ground, without the height. |
| `bool IsNearlyZero(float tolerance = 1e-4f) const` |  |
| `bool Equals(const FVector& b, float tolerance = 1e-4f) const` |  |
| `FVector GetSafeNormal() const` | Length 1, or zero for a zero vector. |
| `FVector GetClampedToMaxSize(float most) const` |  |
| `FVector GetHorizontal() const` | The same vector without the height. |
| `FRotator Rotation() const` | Rotation that looks along this direction. |
| `std::string ToString() const` |  |
| `static float DotProduct(const FVector& a, const FVector& b)` |  |
| `static FVector CrossProduct(const FVector& a, const FVector& b)` |  |
| `static float Dist(const FVector& a, const FVector& b)` |  |
| `static float DistSquared(const FVector& a, const FVector& b)` |  |
| `static const FVector ZeroVector, OneVector, UpVector, ForwardVector, RightVector` |  |

#### FRotator

Pitch turns around X (up is positive), Yaw around Y (left is positive) and Roll around Z.

| Deklaracja | Opis |
| --- | --- |
| `float Pitch = 0, Yaw = 0, Roll = 0` |  |
| `glm::vec3 Euler() const` |  |
| `glm::quat Quaternion() const` |  |
| `FRotator& operator+=(const FRotator& b)` |  |
| `FRotator& operator-=(const FRotator& b)` |  |
| `bool operator==(const FRotator& b) const` |  |
| `bool operator!=(const FRotator& b) const` |  |
| `FVector Vector() const` | Direction this rotation looks at. |
| `FVector RotateVector(const FVector& v) const` |  |
| `FVector UnrotateVector(const FVector& v) const` |  |
| `static float NormalizeAxis(float angle)` | Angle between -180 and 180. |
| `FRotator GetNormalized() const` |  |
| `std::string ToString() const` |  |
| `static const FRotator ZeroRotator` |  |

#### FTransform

| Deklaracja | Opis |
| --- | --- |
| `FVector Location` |  |
| `FRotator Rotation` |  |
| `FVector Scale3D{1, 1, 1}` |  |
| `FVector TransformPosition(const FVector& local) const` | Point of the local space in the world. |
| `FVector InverseTransformPosition(const FVector& world) const` |  |

#### FMath

Numbers, interpolation and random values.

| Deklaracja | Opis |
| --- | --- |
| `static float PI = 3.14159265358979f` |  |
| `static float DegreesToRadians(float v)` |  |
| `static float RadiansToDegrees(float v)` |  |
| `static float SinD(float degrees)` | Sine and the others take degrees. |
| `static float CosD(float degrees)` |  |
| `static float Sin(float radians)` |  |
| `static float Cos(float radians)` |  |
| `static float Tan(float radians)` |  |
| `static float Atan2(float y, float x)` |  |
| `static float Sqrt(float v)` |  |
| `static float Pow(float a, float b)` |  |
| `static float Exp(float v)` |  |
| `static float Fmod(float a, float b)` |  |
| `static int32_t FloorToInt(float v)` |  |
| `static int32_t CeilToInt(float v)` |  |
| `static int32_t RoundToInt(float v)` |  |
| `static float Frac(float v)` |  |
| `template<class T> static T Abs(T v)` |  |
| `template<class T> static T Square(T v)` |  |
| `template<class T> static T Sign(T v)` |  |
| `template<class T> static T Min(T a, T b)` |  |
| `template<class T> static T Max(T a, T b)` |  |
| `template<class T> static T Clamp(T v, T low, T high)` |  |
| `static bool IsNearlyEqual(float a, float b, float tolerance = 1e-4f)` |  |
| `static bool IsNearlyZero(float v, float tolerance = 1e-4f)` |  |
| `template<class T> static T Lerp(const T& a, const T& b, float alpha)` |  |
| `static float InverseLerp(float a, float b, float v)` |  |
| `static float GetMappedRangeValueClamped(float inLow, float inHigh, float outLow, float outHigh, float v)` |  |
| `static float SmoothStep(float a, float b, float v)` |  |
| `static float FInterpTo(float current, float target, float deltaTime, float speed)` | Approach a target quickly at first, independent of the frame rate. Speed 0 jumps. |
| `static FVector VInterpTo(const FVector& current, const FVector& target, float deltaTime, float speed)` |  |
| `static FRotator RInterpTo(const FRotator& current, const FRotator& target, float deltaTime, float speed)` |  |
| `static float FInterpConstantTo(float current, float target, float deltaTime, float speed)` | Approach a target with a constant speed per second. |
| `static FVector VInterpConstantTo(const FVector& current, const FVector& target, float deltaTime, float speed)` |  |
| `static float FindDeltaAngleDegrees(float from, float to)` |  |
| `static FRotator FindLookAtRotation(const FVector& from, const FVector& to)` | Rotation at the first point that looks at the second one. |
| `static std::mt19937& RandomGenerator()` |  |
| `static void SeedRandom(uint32_t seed)` |  |
| `static float FRand()` | Between 0 and 1. |
| `static float RandRange(float low, float high)` |  |
| `static int32_t RandRange(int32_t low, int32_t high)` | Both limits are possible results. |
| `static bool RandBool()` |  |
| `static FVector VRand()` | Random direction with length 1. |
| `static FVector RandPointInBox(const FVector& center, const FVector& extent)` |  |

**`Gameplay/Guard.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `std::string RunGuarded(const std::function<void()>& run)` | Run code of the user. An exception or a wrong memory access ends only this call instead of the whole program. Memory that the code held is lost, so the object must not be used again. Returns: Empty when everything went well, otherwise the reason. |

**`Core/Script.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `BppScripts CreateScripts()` | One object of every script class that does not belong to an object in the scene (see AActor). |

#### BppScript

| Deklaracja | Opis |
| --- | --- |
| `BPP::SceneEditor::Scene* scene = nullptr` |  |
| `const BppClass* Class = nullptr` | Set by generated code: reflected class and the most derived object pointer. |
| `void* Self = nullptr` |  |
| `void OnStart()` |  |
| `void OnUpdate(float)` |  |
| `void OnFixedUpdate(float)` |  |
| `void OnStop()` |  |
| `bool Down(FKey key) const` |  |
| `bool Pressed(FKey key) const` |  |

**`Core/Project.hpp`**

#### FProjectSettings

Written to the .bppproject file.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::string Title` | Text of the window. Empty is the name. |
| `std::string StartLevel = "Main"` | Scene that opens first, in the editor and in the game. |
| `int Width = 1280, Height = 720` |  |
| `bool bFullscreen = false` |  |
| `bool bCopyLibraries = true` | Copy the DLLs of the engine that the game uses to Binaries whenever the scripts were built. |
| `std::string Template` | What the first start of the editor puts into the empty project: "" or "Character". |

#### FNewProject

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::string Folder` | The project is a new folder with its name inside of this one. |
| `std::string Template` |  |
| `bool bCopyLibraries = true` |  |
| `bool bCopyEngineContent = false` | Copy scripts and assets that older versions kept in Engine/Content. |

#### FRecentProject

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, File` |  |
| `bool bExists = false` | False after the folder was moved or deleted. |

#### FProject

| Deklaracja | Opis |
| --- | --- |
| `static const char* Extension = ".bppproject"` |  |
| `static FProject& Get()` |  |
| `bool Open(const std::string& Path, std::string& Error)` | Use a project from now on. Takes the .bppproject file or its folder. Nothing changes when it fails. |
| `void Close()` |  |
| `bool IsOpen() const` |  |
| `bool IsPackaged() const` | True in a finished game, where the engine is inside of the folder of the game. |
| `bool Save() const` | Write the settings to the .bppproject file. |
| `FProjectSettings Settings` |  |
| `const std::string& Name() const` |  |
| `std::string Title() const` |  |
| `std::string File() const` | Full paths in UTF-8 with "/". Folders end with "/". A file name can be added directly. |
| `std::string Folder() const` |  |
| `std::string Content(const std::string& Name = {}) const` |  |
| `std::string Source(const std::string& Name = {}) const` |  |
| `std::string Config(const std::string& Name = {}) const` |  |
| `std::string Saved(const std::string& Name = {}) const` |  |
| `std::string Binaries(const std::string& Name = {}) const` |  |
| `std::string Intermediate(const std::string& Name = {}) const` |  |
| `std::string Trash(const std::string& Name = {}) const` | Removed files. The user can take them back from here. |
| `std::string Cache(const std::string& Name = {}) const` | Results of slow work, such as compiled shaders. All projects share them. Deleting the folder is always safe. |
| `static bool Create(const FNewProject& Project, std::string& File, std::string& Error)` | Make the folder with all files of an empty project. File is the new .bppproject. Existing files are never replaced. |
| `static std::string CheckName(const std::string& Name)` | Empty when Name can be used. Otherwise the reason. Names consist of letters, digits and "_". |
| `static std::string DefaultFolder()` | Suggested place of new projects: "BPP Projects" in the documents of the user. |
| `static std::vector<FRecentProject> Recent()` | Projects that were opened on this computer, the last one first. |
| `static void Remember(const std::string& File)` | Put a project to the front of the list. |
| `static void Forget(const std::string& File)` | Remove a project from the list. Its files stay. |
| `static size_t EngineFiles()` | Number of scripts and assets in Engine/Content that can be taken into a new project. |

### Assety, import i eksport

**`Engine/Assets/Assets.hpp`**

#### FAssetItem

One asset of the project, as listed without loading it.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` | For every function that takes a name. |
| `std::string File` | Path of the file. |
| `EAssetType Type = EAssetType::None` |  |
| `bool bMain = true` | False for the parts of a package. |

#### FAssets

Use it on the main thread.

| Deklaracja | Opis |
| --- | --- |
| `static FAssets& Get()` |  |
| `std::string Find(const std::string& name, EAssetType type = EAssetType::None)` | Path of the file and the asset in it, for example "C:/MyGame/Content/Car.bppasset:Wheel". Empty if there is none. |
| `static std::string NameOf(const std::string& path)` | The shortest name for a path. The opposite of Find. |
| `static EAssetType TypeOf(const std::string& file)` | Type of the main asset of a file, also for old formats. |
| `std::vector<FAssetItem> List(EAssetType type = EAssetType::None, bool parts = false)` | All assets of one type, or all of them, sorted by name. |
| `uint32_t Texture(const std::string& name)` | Index of a texture on the graphics card, or UINT32_MAX. It is loaded once and then stays. An empty name is no texture. |
| `std::string TextureName(uint32_t texture) const` | Name of a texture that was loaded with Texture. Empty for UINT32_MAX and unknown ones. |
| `std::shared_ptr<const FMeshAsset> Mesh(const std::string& name)` |  |
| `bool Material(const std::string& name, FMaterialAsset& material)` |  |
| `bool Model(const std::string& name, FModelAsset& model)` | The parts have complete names afterwards. A single mesh is a model with one part. |
| `bool Scene(const std::string& name, std::string& text)` |  |
| `std::shared_ptr<const FSoundAsset> Sound(const std::string& name)` |  |
| `std::string Free(const std::string& name)` | The name, or the name with a number when an asset has it already. |
| `bool Save(const std::string& file, const BPP::FPackageWriter& package)` | Write a package and forget what was loaded from the old file. |
| `void Refresh()` | Files were added, removed or changed by somebody else. |
| `void SetTextureLoader(std::function<uint32_t(const std::string& path)> load)` | How textures reach the graphics card. BppEngine sets it. Without it Texture returns UINT32_MAX. |
| `void SetTexture(const std::string& name, uint32_t texture)` | Give a texture that already exists a name, such as "@default". |

**`Engine/Assets/AssetData.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `bool AddMesh(FPackageWriter& package, const std::string& name, const FMeshAsset& mesh)` | Vertices and indices are stored as small differences, which compress far better and are exact. |
| `bool ReadMesh(const FPackageReader& package, const FAssetRecord& record, FMeshAsset& mesh)` |  |
| `void AddMaterial(FPackageWriter& package, const std::string& name, const FMaterialAsset& material)` |  |
| `bool ReadMaterial(const FAssetRecord& record, FMaterialAsset& material)` |  |
| `bool AddModel(FPackageWriter& package, const std::string& name, const FModelAsset& model)` |  |
| `bool ReadModel(const FAssetRecord& record, FModelAsset& model)` |  |
| `void AddScene(FPackageWriter& package, const std::string& name, const std::string& text)` |  |
| `bool ReadScene(const FPackageReader& package, const FAssetRecord& record, std::string& text)` |  |
| `bool AddSound(FPackageWriter& package, const std::string& name, const FSoundAsset& sound)` |  |
| `bool ReadSound(const FPackageReader& package, const FAssetRecord& record, FSoundAsset& sound)` |  |
| `bool ParseWave(const std::string& data, FSoundAsset& sound)` | PCM with 8 to 32 bits or floating point, mono or stereo. |

#### FMeshAsset

Triangles that are ready for the graphics card.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Vertex> Vertices` |  |
| `std::vector<uint16_t> Indices` |  |
| `glm::vec3 Low{0}, High{0}` | Box around the vertices, set by FindBounds and by reading a file. |
| `void FindBounds()` |  |
| `bool IsValid() const` |  |

#### FMaterialAsset

Look of a surface together with its texture.

| Deklaracja | Opis |
| --- | --- |
| `ObjectMaterial Values` |  |
| `std::string Texture` | Name of a texture asset, or empty. |

#### FModelAsset

Several meshes at their places, for example a car with its wheels.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FPart> Parts` |  |

#### FModelAsset::FPart

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, Mesh, Material` | Names of assets. ":Name" is one of the same package. |
| `glm::vec3 Position{0}, Rotation{0}, Scale{1}` |  |

#### FSoundAsset

Sound with 16 bits per sample.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Channels = 1, Rate = 44100` |  |
| `std::vector<int16_t> Samples` |  |
| `size_t Length() const` |  |

**`AssetTools/AssetTools.hpp`**

#### UAssetTools

| Deklaracja | Opis |
| --- | --- |
| `static bool CanImport(const std::string& file)` | True for models, pictures and sounds that Import can read. |
| `static std::string Import(const std::string& file, const std::string& folder, std::string& message)` | Read a file of another program and write one package with everything in it. *folder*: Folder inside of Content. Empty is Content itself. *message*: What went wrong, or what could not be taken over although the import worked. Returns: Name of the new asset, or empty. An asset with this name is replaced, so a changed model can be imported again. |
| `static bool Export(const std::string& name, const std::string& file, std::string& message)` | Write an asset for another program. Models and meshes: .fbx .glb .obj .stl, textures: .png, sounds: .wav. |
| `static bool ExportObjects(const BPP::SceneEditor::Scene& scene, std::vector<int> objects, const std::string& file, std::string& message)` | The same for objects of a scene with their modifiers. An empty list means all meshes. |
| `static std::string SaveObjects(const BPP::SceneEditor::Scene& scene, std::vector<int> objects, const std::string& name, std::string& message)` | Save objects of a scene as one model. Their middle on the ground becomes the origin. Returns the name of the asset. |
| `static std::string SaveMaterial(const BPP::SceneEditor::Scene& scene, int object, const std::string& name, std::string& message)` | Save the color, shine and texture of an object as a material. |
| `static int ConvertOldFiles(std::string& message)` | Write .bc7, .wav and .scene files of older versions as packages. The old files move to the trash of the project. Returns their number. |
| `static bool Pack(const FModelData& model, BPP::FPackageWriter& package, const std::string& name, std::string& message)` |  |
| `static bool Unpack(const std::string& name, FModelData& model, std::string& message)` |  |
| `static FModelData FromScene(const BPP::SceneEditor::Scene& scene, const std::vector<int>& objects)` |  |

**`AssetTools/ModelData.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `bool ReadModelFile(const std::string& path, FModelData& model, std::string& error)` | Read .fbx, .obj, .gltf, .glb or .stl. Paths are UTF-8. The result is in meters with Y upwards. |
| `bool WriteModelFile(const std::string& path, const FModelData& model, std::string& error)` | Write .fbx, .obj, .glb or .stl. Pictures are inside of .fbx and .glb, and beside an .obj. |
| `bool ReadUfbx(const std::string& path, FModelData& model, std::string& error)` |  |
| `bool ReadGltf(const std::string& path, FModelData& model, std::string& error)` |  |
| `bool ReadStl(const std::string& path, FModelData& model, std::string& error)` |  |
| `bool WriteFbx(const std::string& path, const FModelData& model)` |  |
| `bool WriteGlb(const std::string& path, const FModelData& model)` |  |
| `bool WriteObj(const std::string& path, const FModelData& model)` |  |
| `bool WriteStl(const std::string& path, const FModelData& model)` |  |
| `std::vector<uint8_t> FindPicture(const std::string& modelFile, const std::string& name)` | Contents of a picture that a model names, searched beside the model as well. |
| `const char* PictureExtension(const std::vector<uint8_t>& file)` | ".jpg" or ".png", from the first bytes of a picture. |
| `std::vector<uint8_t> ReadBytes(const std::string& path)` |  |
| `bool WriteBytes(const std::string& path, const std::vector<uint8_t>& bytes)` |  |
| `int AddPicture(FModelData& model, const std::string& name, std::vector<uint8_t> file)` | Number of a picture in the model. Equal ones are stored once. -1 for no data. |

#### FModelData

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FMesh> Meshes` |  |
| `std::vector<FPicture> Pictures` |  |
| `std::vector<FMaterial> Materials` |  |
| `std::vector<FPart> Parts` |  |
| `std::vector<std::string> Warnings` | Things that could not be taken over, for the person who imports. |
| `void Warn(const std::string& text)` |  |
| `static void Finish(FMesh& mesh)` | Join equal vertices and give a mesh without normals flat ones. |
| `static bool Place(FPart& part, const glm::mat4& matrix)` | Set place, rotation and scale of a part from a matrix. Returns: False if they cannot describe it, for example a mirrored or sheared one. The matrix then belongs into the vertices. |
| `static void Bake(FMesh& mesh, const glm::mat4& matrix)` | Write a matrix into the vertices. Mirrored triangles are turned around. |

#### FModelData::FVertex

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 Position{0}, Normal{0}` |  |
| `glm::vec2 UV{0}` |  |

#### FModelData::FMesh

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::vector<FVertex> Vertices` |  |
| `std::vector<uint32_t> Indices` |  |

#### FModelData::FPicture

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::vector<uint8_t> File` | Contents of a PNG, JPG or other image file. |

#### FModelData::FMaterial

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `ObjectMaterial Values` |  |
| `int Picture = -1` |  |

#### FModelData::FPart

One mesh with one material at its place.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `int Mesh = -1, Material = -1` |  |
| `glm::vec3 Position{0}, Rotation{0}, Scale{1}` |  |

**`Core/Assets/Package.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EAssetType { None, Texture, Mesh, Material, Model, Scene, Sound, Count }` | New types are appended, because files store the number. |
| `const char* AssetTypeName(EAssetType type)` | Name of a type for people, for example "Texture". |
| `const char* AssetExtension = ".bppasset"` |  |
| `uint64_t HashBytes(const void* data, size_t bytes, uint64_t seed = 0xCBF29CE484222325ull)` | 64 bit checksum. Fast, but no protection against people. |
| `enum EPackageCodec { None, Fast, Small }` |  |
| `bool SplitAssetPath(const std::string& path, std::string& file, std::string& name)` | Split "Cars/Car.bppasset:Wheel" into the file and the name of the asset. False if the path is no package. |
| `std::vector<uint8_t> PackBytes(const std::vector<uint8_t>& bytes, EPackageCodec codec)` | Compress a block. The result is empty when it would not become smaller. |
| `bool UnpackBytes(const uint8_t* data, size_t stored, EPackageCodec codec, uint8_t* result, size_t bytes)` |  |

#### FByteWriter

Appends numbers, texts and lists to a block of bytes.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<uint8_t> Bytes` |  |
| `void Raw(const void* data, size_t size)` |  |
| `template<class T> void Put(const T& value)` |  |
| `void Text(const std::string& text)` |  |
| `template<class T> void List(const std::vector<T>& items)` |  |

#### FByteReader

Reads what FByteWriter wrote. After the first missing byte Ok is false and all results are empty.

| Deklaracja | Opis |
| --- | --- |
| `bool Ok = true` |  |
| `size_t Left() const` |  |
| `const uint8_t* Take(size_t size)` |  |
| `template<class T> T Get()` |  |
| `std::string Text()` |  |
| `template<class T> std::vector<T> List()` |  |

#### FAssetChunk

| Deklaracja | Opis |
| --- | --- |
| `uint64_t Offset = 0, Stored = 0, Bytes = 0, Hash = 0` |  |
| `EPackageCodec Codec = EPackageCodec::None` |  |
| `uint32_t Unused = 0` |  |

#### FAssetRecord

One asset as described by the table of a package.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` | Unique within the package. The main asset has the name of the file. |
| `EAssetType Type = EAssetType::None` |  |
| `std::vector<std::string> Uses` | Other assets it needs. ":Name" is one of the same package. |
| `std::vector<uint8_t> Meta` | Small values, readable without a chunk. |
| `std::vector<FAssetChunk> Chunks` |  |
| `uint64_t Stored() const` |  |
| `uint64_t Bytes() const` |  |

#### FPackageReader

Reads a package. Damaged files are refused, so a result is always complete. All paths are UTF-8.

| Deklaracja | Opis |
| --- | --- |
| `bool Open(const std::string& path)` | Read the table. False if the file is missing, damaged or written by a newer program. |
| `const std::vector<FAssetRecord>& Assets() const` |  |
| `const FAssetRecord* Find(const std::string& name) const` | An empty name is the main asset: the first one. |
| `bool Read(const FAssetRecord& record, uint32_t first, uint32_t count, std::vector<uint8_t>& bytes) const` | Unpack neighbouring chunks one after the other. Several threads may read at the same time. |
| `const std::string& Path() const` |  |

#### FPackageWriter

Collects assets and writes them as one package.

| Deklaracja | Opis |
| --- | --- |
| `void Add(FAssetRecord record, const std::vector<std::vector<uint8_t>>& chunks, EPackageCodec codec = EPackageCodec::Fast)` | The first asset is the main one. Adding a name again replaces it. |
| `bool Copy(const FPackageReader& from, const FAssetRecord& record)` | Take an asset from another package as it is, without unpacking it. |
| `void Append(const FPackageWriter& other)` | Add everything that another writer has collected. |
| `bool Save(const std::string& path) const` | Write through a temporary file, so a crash never leaves half a package. |
| `size_t Num() const` |  |

### Klawiatura i mysz

**`Core/Events/Events.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum InputFlags { NONE = 0, KEY = 1 << 0, SHIFT = 1 << 1, CONTROL = 1 << 2, ALT = 1 << 3, CAPSLOCK = 1 << 4, KEY_UP = 1 << 7, }` | Modifier and key-state bits; identical to the asm `modstate` bits. |
| `InputFlags operator\|(InputFlags lhs, InputFlags rhs) noexcept` |  |
| `InputFlags operator&(InputFlags lhs, InputFlags rhs) noexcept` |  |
| `enum InputValue { NONE = 0, LBUTTON = 1, RBUTTON = 2, MBUTTON = 4, XBUTTON1 = 5, XBUTTON2 = 6, BACK = 8, TAB = 9, RETURN = 13, SHIFT = 16, CONTROL = 17, MENU = 18, PAUSE = 19, CAPITAL = 20, ESC = 27, SPACE = 32, PRIOR...` | Win32 virtual-key / mouse-button code (mouse buttons use VK_xBUTTON values). |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FUNC)` |  |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(FMouseFUNC, int32_t, int32_t)` |  |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(FWindowFUNC, uint64_t)` |  |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE_PARAMS(FAxisFUNC, float)` |  |
| `enum EventType { Null = 0, KeyBoardDOWN = 1, KeyBoardUP = 2, MouseDOWN = 3, MouseUP = 4, MouseMove = 5, MouseWheel = 6, WindowClose = 16, WindowSize = 17, WindowEnterResize = 20, WindowExitResize = 21, WindowResize = ...` | Event type byte written by event.asm (index into its `types` jump table). |
| `uint8_t None = 0` |  |
| `uint8_t Enabled = 1 << 0` |  |
| `uint8_t LeftClick = 1 << 1` |  |
| `uint8_t RightClick = 1 << 2` |  |
| `uint8_t Hover = 1 << 3` |  |
| `struct alignas(8) FUiHitNode` | 32-byte cache-aligned node read directly by HitTestUiTree in event.asm. Only panels with interactive descendants and interactive widgets are stored (never empty/decorative elements). |
| `struct alignas(8) FUiHitTree` | Global 32-byte header read by HitTestUiTree in event.asm. |
| `void DispatchPendingEvents()` | Pops every queued event and dispatches it; called by NwxPollEvents. |
| `void InitInput()` | Resets the input state; called by NwxCreateWindow. |
| `FKey Invalid{InputValue::NONE}` |  |
| `FKey LeftMouseButton{InputValue::LBUTTON}` |  |
| `FKey RightMouseButton{InputValue::RBUTTON}` |  |
| `FKey MiddleMouseButton{InputValue::MBUTTON}` |  |
| `FKey ThumbMouseButton{InputValue::XBUTTON1}` |  |
| `FKey ThumbMouseButton2{InputValue::XBUTTON2}` |  |
| `FKey BackSpace{InputValue::BACK}` |  |
| `FKey Tab{InputValue::TAB}` |  |
| `FKey Enter{InputValue::RETURN}` |  |
| `FKey Shift{InputValue::SHIFT}` |  |
| `FKey Control{InputValue::CONTROL}` |  |
| `FKey Alt{InputValue::MENU}` |  |
| `FKey Pause{InputValue::PAUSE}` |  |
| `FKey CapsLock{InputValue::CAPITAL}` |  |
| `FKey Escape{InputValue::ESC}` |  |
| `FKey SpaceBar{InputValue::SPACE}` |  |
| `FKey PageUp{InputValue::PRIOR}` |  |
| `FKey PageDown{InputValue::NEXT}` |  |
| `FKey End{InputValue::END}` |  |
| `FKey Home{InputValue::HOME}` |  |
| `FKey Left{InputValue::LEFT}` |  |
| `FKey Up{InputValue::UP}` |  |
| `FKey Right{InputValue::RIGHT}` |  |
| `FKey Down{InputValue::DOWN}` |  |
| `FKey PrintScreen{InputValue::SNAPSHOT}` |  |
| `FKey Insert{InputValue::INSERT}` |  |
| `FKey Delete{InputValue::DEL}` |  |
| `FKey Zero{InputValue::K_0}` |  |
| `FKey One{InputValue::K_1}` |  |
| `FKey Two{InputValue::K_2}` |  |
| `FKey Three{InputValue::K_3}` |  |
| `FKey Four{InputValue::K_4}` |  |
| `FKey Five{InputValue::K_5}` |  |
| `FKey Six{InputValue::K_6}` |  |
| `FKey Seven{InputValue::K_7}` |  |
| `FKey Eight{InputValue::K_8}` |  |
| `FKey Nine{InputValue::K_9}` |  |
| `FKey A{InputValue::A}` |  |
| `FKey B{InputValue::B}` |  |
| `FKey C{InputValue::C}` |  |
| `FKey D{InputValue::D}` |  |
| `FKey E{InputValue::E}` |  |
| `FKey F{InputValue::F}` |  |
| `FKey G{InputValue::G}` |  |
| `FKey H{InputValue::H}` |  |
| `FKey I{InputValue::I}` |  |
| `FKey J{InputValue::J}` |  |
| `FKey K{InputValue::K}` |  |
| `FKey L{InputValue::L}` |  |
| `FKey M{InputValue::M}` |  |
| `FKey N{InputValue::N}` |  |
| `FKey O{InputValue::O}` |  |
| `FKey P{InputValue::P}` |  |
| `FKey Q{InputValue::Q}` |  |
| `FKey R{InputValue::R}` |  |
| `FKey S{InputValue::S}` |  |
| `FKey T{InputValue::T}` |  |
| `FKey U{InputValue::U}` |  |
| `FKey V{InputValue::V}` |  |
| `FKey W{InputValue::W}` |  |
| `FKey X{InputValue::X}` |  |
| `FKey Y{InputValue::Y}` |  |
| `FKey Z{InputValue::Z}` |  |
| `FKey NumPadZero{InputValue::NUMPAD0}` |  |
| `FKey NumPadOne{InputValue::NUMPAD1}` |  |
| `FKey NumPadTwo{InputValue::NUMPAD2}` |  |
| `FKey NumPadThree{InputValue::NUMPAD3}` |  |
| `FKey NumPadFour{InputValue::NUMPAD4}` |  |
| `FKey NumPadFive{InputValue::NUMPAD5}` |  |
| `FKey NumPadSix{InputValue::NUMPAD6}` |  |
| `FKey NumPadSeven{InputValue::NUMPAD7}` |  |
| `FKey NumPadEight{InputValue::NUMPAD8}` |  |
| `FKey NumPadNine{InputValue::NUMPAD9}` |  |
| `FKey F1{InputValue::F1}` |  |
| `FKey F2{InputValue::F2}` |  |
| `FKey F3{InputValue::F3}` |  |
| `FKey F4{InputValue::F4}` |  |
| `FKey F5{InputValue::F5}` |  |
| `FKey F6{InputValue::F6}` |  |
| `FKey F7{InputValue::F7}` |  |
| `FKey F8{InputValue::F8}` |  |
| `FKey F9{InputValue::F9}` |  |
| `FKey F10{InputValue::F10}` |  |
| `FKey F11{InputValue::F11}` |  |
| `FKey F12{InputValue::F12}` |  |
| `FKey Semicolon{InputValue::OEM_1}` |  |
| `FKey Equals{InputValue::OEM_PLUS}` |  |
| `FKey Comma{InputValue::OEM_COMMA}` |  |
| `FKey Hyphen{InputValue::OEM_MINUS}` |  |
| `FKey Period{InputValue::OEM_PERIOD}` |  |
| `FKey Slash{InputValue::OEM_2}` |  |
| `FKey Tilde{InputValue::OEM_3}` |  |
| `FKey LeftBracket{InputValue::OEM_4}` |  |
| `FKey Backslash{InputValue::OEM_5}` |  |
| `FKey RightBracket{InputValue::OEM_6}` |  |
| `FKey Apostrophe{InputValue::OEM_7}` |  |
| `FKey MouseX{InputValue::MOUSE_X}` | Movement of the mouse, only for axes. These keys are never down. |
| `FKey MouseY{InputValue::MOUSE_Y}` |  |
| `FKey MouseWheelAxis{InputValue::MOUSE_WHEEL}` |  |
| `enum EInputEvent { IE_Pressed = 0, IE_Released = 1, }` | Pressed / released, like Unreal's EInputEvent. |
| `enum Type { None = 0, Shift = 1 << 0, Control = 1 << 1, Alt = 1 << 2, }` |  |
| `enum EWindowEvent { Close = WindowClose, Size = WindowSize, EnterResize = WindowEnterResize, ExitResize = WindowExitResize, Resizing = WindowResize, }` | Window events that can be bound; values equal EventType. |
| `FWindowRect DecodeResizeRect(uint64_t Data)` | Unpacks the rectangle stored by event.asm for EWindowEvent::Resizing. |
| `bool IsInputKeyDown(FKey Key)` |  |
| `bool WasInputKeyJustPressed(FKey Key)` | True when the key went down during the last NwxPollEvents. |
| `bool WasInputKeyJustReleased(FKey Key)` | True when the key went up during the last NwxPollEvents. |
| `FMousePosition GetMousePosition()` | Return client coordinates from the last mouse event on this input thread. |
| `float GetInputAxisValue(const std::string& AxisName)` |  |
| `void RequestExit()` | Sets windowshuldclose; the default action for an unbound EWindowEvent::Close. |
| `enum EEventTagKind { None = 0, Key, MouseButton, MouseMove, Window, Action, }` |  |
| `const FEventTag WindowClose = FEventTag::MakeWindow(EWindowEvent::Close)` |  |
| `const FEventTag WindowSize = FEventTag::MakeWindow(EWindowEvent::Size)` |  |
| `const FEventTag WindowEnterResize = FEventTag::MakeWindow(EWindowEvent::EnterResize)` |  |
| `const FEventTag WindowExitResize = FEventTag::MakeWindow(EWindowEvent::ExitResize)` |  |
| `const FEventTag WindowResize = FEventTag::MakeWindow(EWindowEvent::Resizing)` |  |
| `const FEventTag MouseMove = FEventTag::MakeMouseMove()` |  |
| `const FEventTag MouseLeftDown = FEventTag::MakeMouseButton(EKeys::LeftMouseButton, IE_Pressed)` |  |
| `const FEventTag MouseLeftUp = FEventTag::MakeMouseButton(EKeys::LeftMouseButton, IE_Released)` |  |
| `const FEventTag MouseRightDown = FEventTag::MakeMouseButton(EKeys::RightMouseButton, IE_Pressed)` |  |
| `const FEventTag MouseRightUp = FEventTag::MakeMouseButton(EKeys::RightMouseButton, IE_Released)` |  |
| `const FEventTag MouseMiddleDown = FEventTag::MakeMouseButton(EKeys::MiddleMouseButton, IE_Pressed)` |  |
| `const FEventTag MouseMiddleUp = FEventTag::MakeMouseButton(EKeys::MiddleMouseButton, IE_Released)` |  |
| `FEventTag KeyDown(const FInputChord& Chord)` |  |
| `FEventTag KeyUp(const FInputChord& Chord)` |  |
| `FEventTag MouseDown(FKey Button)` |  |
| `FEventTag MouseUp(FKey Button)` |  |
| `FEventTag Action(const std::string& Name, EInputEvent Ev = IE_Pressed)` |  |

#### InputEvent

Keyboard binding key: flags (KEY/KEY_UP + modifiers) and virtual key.

| Deklaracja | Opis |
| --- | --- |
| `InputFlags flags = InputFlags::NONE` |  |
| `InputValue value = InputValue::NONE` |  |
| `bool operator==(const InputEvent& other) const` |  |

#### Eventpointer

Ring element written by PushRing: type +0, code +4, data +8, Timestamp +16. KeyBoardDOWN/UP : data = virtual key (wParam & 0xFFFF) MouseDOWN/UP : data = button | x << 16 | y << 32 MouseMove : data = x | y << 16 WindowSize : data = WM_SIZE wParam (SIZE_RESTORED, SIZE_MINIMIZED, ...) WindowResize : data = left | top << 16 | right << 32 | bottom << 48, code = WM_SIZING edge

| Deklaracja | Opis |
| --- | --- |
| `EventType type = Null` |  |
| `uint32_t code = 0` |  |
| `uint64_t data = 0` |  |
| `uint64_t Timestamp = 0` |  |

#### FEventRing

Ring read by PushRing: Data +0, Capacity +8, Head +12, Tail +16.

| Deklaracja | Opis |
| --- | --- |
| `Eventpointer* Data` |  |
| `uint32_t Capacity` |  |
| `uint32_t Head` |  |
| `uint32_t Tail` |  |

#### TBindingTable

A binding table whose only member is TArray; event.asm reads Data/ArrayNum.

| Deklaracja | Opis |
| --- | --- |
| `DelegateType* Add(uint32_t key)` | Returns the delegate for key, creating it when missing. |
| `DelegateType* Add(const InputEvent& event)` |  |
| `DelegateType* FindBinding(uint32_t key) const` |  |
| `DelegateType* FindBinding(const InputEvent& event) const` |  |
| `void Remove(uint32_t key)` |  |
| `void Remove(const InputEvent& event)` |  |
| `void Empty()` |  |
| `int32_t Num() const` |  |

#### KeyMapfinder

Keyboard, mouse and window tables at +0, +16 and +32 (read by event.asm).

| Deklaracja | Opis |
| --- | --- |
| `TBindingTable<FUNC> Keyboard` |  |
| `TBindingTable<FMouseFUNC> Mouse` |  |
| `TBindingTable<FWindowFUNC> Window` |  |
| `static uint32_t MouseKey(EventType type, uint16_t button = 0)` |  |
| `void Empty()` |  |

#### FUiHitTreeBuilder

Builds and publishes a pruned 4-quadrant hierarchical FUiHitTree for DefultEvent. Empty panels (panels with no interactive descendants) are automatically omitted.

| Deklaracja | Opis |
| --- | --- |
| `void Reset(uint32_t windowWidth, uint32_t windowHeight)` |  |
| `int16_t AddPanel(int16_t parentIdx, int16_t left, int16_t top, int16_t right, int16_t bottom, uint32_t zOrder = 0)` | Adds a pruning container panel (omitted on Commit if no interactive child is added). |
| `int16_t AddWidget(int16_t parentIdx, int16_t left, int16_t top, int16_t right, int16_t bottom, uint32_t zOrder, uint8_t flags, void* target, FUiHitCallback callback)` | Adds an interactive widget (e.g. Button, invisible right-click Button, CheckBox). |
| `void Commit()` | Prunes empty panels, computes 4-quadrant masks, and publishes UiHitTree to event.asm. |
| `static void ClearPublishedTree()` | Clears the published UiHitTree so DefultEvent skips UI hit-testing. |

#### FKey

A keyboard key or mouse button (like Unreal's FKey).

| Deklaracja | Opis |
| --- | --- |
| `InputValue Value = InputValue::NONE` |  |
| `uint8_t GetCode() const` |  |
| `bool IsValid() const` |  |
| `bool IsMouseButton() const` |  |
| `bool IsModifierKey() const` |  |
| `bool operator==(FKey Other) const` |  |
| `bool operator!=(FKey Other) const` |  |

#### FInputChord

Key plus required modifiers (like Unreal's FInputChord).

| Deklaracja | Opis |
| --- | --- |
| `FKey Key` |  |
| `bool bShift = false` |  |
| `bool bCtrl = false` |  |
| `bool bAlt = false` |  |
| `bool operator==(const FInputChord& O) const` |  |

#### FWindowRect

| Deklaracja | Opis |
| --- | --- |
| `int16_t Left = 0, Top = 0, Right = 0, Bottom = 0` |  |

#### FInputBindingHandle

Identifies one binding created by an FInputComponent; 0 = invalid.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Id = 0` |  |
| `bool IsValid() const` |  |

#### FInputComponent

Owns a set of bindings, like Unreal's UInputComponent. All bindings are removed when the component is destroyed, so binding `this` is safe as long as the component is a member of the bound object.

| Deklaracja | Opis |
| --- | --- |
| `template<typename UserClass, typename MethodPtr> FInputBindingHandle BindKey(const FInputChord& Chord, EInputEvent Event, UserClass* Object, MethodPtr Method)` |  |
| `template<typename FuncType> FInputBindingHandle BindKey(const FInputChord& Chord, EInputEvent Event, FuncType&& Func)` |  |
| `template<typename UserClass, typename MethodPtr> FInputBindingHandle BindMouseButton(FKey Button, EInputEvent Event, UserClass* Object, MethodPtr Method)` |  |
| `FInputBindingHandle BindMouseButton(FKey Button, EInputEvent Event, std::function<void(int32_t, int32_t)> Func)` |  |
| `template<typename UserClass, typename MethodPtr> FInputBindingHandle BindMouseMove(UserClass* Object, MethodPtr Method)` |  |
| `FInputBindingHandle BindMouseMove(std::function<void(int32_t, int32_t)> Func)` |  |
| `template<typename UserClass, typename MethodPtr> FInputBindingHandle BindMouseWheel(UserClass* Object, MethodPtr Method)` |  |
| `FInputBindingHandle BindMouseWheel(std::function<void(int32_t)> Func)` |  |
| `template<typename UserClass, typename MethodPtr> FInputBindingHandle BindWindowEvent(EWindowEvent Event, UserClass* Object, MethodPtr Method)` |  |
| `FInputBindingHandle BindWindowEvent(EWindowEvent Event, std::function<void(uint64_t)> Func)` |  |
| `void AddAction(const std::string& Name, std::initializer_list<FInputChord> Keys)` | Gives an action exactly these keys. A key without modifiers also works while Shift, Ctrl or Alt is held. |
| `void AddAxis(const std::string& Name, std::initializer_list<std::pair<FKey, float>> Keys)` | Gives an axis exactly these keys with their values, also EKeys::MouseX, MouseY and MouseWheelAxis. |
| `template<typename UserClass, typename MethodPtr> FInputBindingHandle BindAction(const std::string& ActionName, EInputEvent Event, UserClass* Object, MethodPtr Method)` |  |
| `template<typename FuncType> FInputBindingHandle BindAction(const std::string& ActionName, EInputEvent Event, FuncType&& Func)` |  |
| `template<typename UserClass, typename MethodPtr> FInputBindingHandle BindAxis(const std::string& AxisName, UserClass* Object, MethodPtr Method)` |  |
| `FInputBindingHandle BindAxis(const std::string& AxisName, std::function<void(float)> Func)` |  |
| `bool RemoveBinding(FInputBindingHandle Handle)` | Removes one binding. Safe to call from inside a callback. |
| `void RemoveAll(const void* Object)` | Removes every binding whose callback targets Object (like RemoveAll(this)). |
| `void ClearBindings()` | Removes every binding owned by this component. |
| `int32_t GetNumBindings() const` |  |
| `bool bEnabled = true` | False keeps all bindings but calls none of them, for example while a game is paused. |

#### FInputSettings

Project-wide action / axis mappings (like Unreal's UInputSettings).

| Deklaracja | Opis |
| --- | --- |
| `static void AddActionMapping(const std::string& ActionName, const FInputChord& Chord)` | Maps a key/chord to an action; IE_Pressed and IE_Released both fire. |
| `static void RemoveActionMapping(const std::string& ActionName, const FInputChord& Chord)` |  |
| `static void ClearActionMapping(const std::string& ActionName)` |  |
| `static void AddAxisMapping(const std::string& AxisName, FKey Key, float Scale = 1.0f)` | Maps a key to an axis; the axis value is the sum of Scale for held keys. |
| `static void RemoveAxisMapping(const std::string& AxisName, FKey Key)` |  |
| `static void ClearAxisMapping(const std::string& AxisName)` |  |
| `static void ClearMappings()` |  |
| `static void SetAnalogValue(const std::string& AxisName, float Value)` | Adds a value that comes from no key, such as mouse movement, to an axis. It stays until it is set again. |
| `static void SetKeyValue(FKey Key, float Value)` | Movement of a key such as EKeys::MouseX. Every axis with this key adds it times its scale. It stays until it is set again. |

#### FMousePosition

| Deklaracja | Opis |
| --- | --- |
| `int32_t x, y` |  |

#### FEventTag

Identifies an event that can be bound to a bit in FEventFlags.

| Deklaracja | Opis |
| --- | --- |
| `EEventTagKind Kind = EEventTagKind::None` |  |
| `FInputChord Chord{}` |  |
| `EInputEvent InputEvent = IE_Pressed` |  |
| `EWindowEvent WindowEvent = EWindowEvent::Close` |  |
| `std::string ActionName` |  |
| `static FEventTag MakeWindow(EWindowEvent Ev)` |  |
| `static FEventTag MakeKey(const FInputChord& InChord, EInputEvent Ev = IE_Pressed)` |  |
| `static FEventTag MakeMouseButton(FKey Button, EInputEvent Ev = IE_Pressed)` |  |
| `static FEventTag MakeMouseMove()` |  |
| `static FEventTag MakeAction(const std::string& Name, EInputEvent Ev = IE_Pressed)` |  |
| `bool operator==(const FEventTag& O) const` |  |
| `bool operator!=(const FEventTag& O) const` |  |

#### FEventFlags

16-bit event flag container usable standalone or as a class member. FEventFlags Flags; Flags.Bind(Event::WindowClose); Flags.Bind(Event::KeyDown(EKeys::Escape)); while (Flags != Event::WindowClose && Flags != Event::KeyDown(EKeys::Escape)) { NwxPollEvents(); } Each Bind() allocates a free bit (0..15) from UsedMask and registers a binding in EventBindings so DefultEvent sets that bit to 1 when the event arrives.

| Deklaracja | Opis |
| --- | --- |
| `static uint8_t MaxBits = 16` |  |
| `static int8_t InvalidBit = -1` |  |
| `int8_t Bind(const FEventTag& Tag)` | Binds an event to the first free bit (0..15). Returns bit index or -1 if full/invalid. |
| `bool BindBit(uint8_t Bit, const FEventTag& Tag)` | Binds an event to a specific bit (0..15) if that bit is free. |
| `bool Unbind(const FEventTag& Tag)` | Unbinds an event and frees its bit in UsedMask. |
| `void UnbindAll()` | Unbinds all events and resets both Bits and UsedMask to 0. |
| `bool IsSet(const FEventTag& Tag) const` | Returns true if the event is bound and its bit is currently 1. |
| `bool Consume(const FEventTag& Tag)` | Returns true if the event is bound and its bit is 1, then clears that bit to 0. |
| `bool Set(const FEventTag& Tag, bool Value = true)` | Manually sets (or clears) the bit of a bound event. Returns false if not bound. |
| `void Clear(const FEventTag& Tag)` | Resets the bit of the bound event to 0 (keeps the binding active). |
| `void ClearAll()` | Resets all 16 flag bits to 0 (keeps all bindings active). |
| `bool operator==(const FEventTag& Tag) const` |  |
| `bool operator!=(const FEventTag& Tag) const` |  |
| `FEventFlags& operator\|=(const FEventTag& Tag)` |  |
| `int8_t GetBitIndex(const FEventTag& Tag) const` | Returns the bit index (0..15) assigned to Tag, or -1 if not bound. |
| `bool GetBit(uint8_t Bit) const` |  |
| `void SetBit(uint8_t Bit, bool Value = true)` |  |
| `void ClearBit(uint8_t Bit)` |  |
| `uint16_t GetBits() const` |  |
| `uint16_t GetUsedMask() const` |  |

### Scena, siatki i modyfikatory

**`SceneEditor/SceneEditor.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum Primitive { Cube, Sphere, Plane, Camera, Light, Cylinder, Cone, Torus, Capsule, Model }` |  |
| `int PrimitiveCount = int(Primitive::Model) + 1` |  |
| `size_t MaxObjects = 2048` |  |
| `bool IsMesh(Primitive p)` |  |
| `enum EBodyShape { Automatic, Box, Sphere, Capsule }` | Form that collides. Automatic takes a ball or a capsule for these shapes and a box for all others. |
| `enum EBodyKind { None, Dynamic, Static, Kinematic, Trigger, Character }` | Starting values for AddBody. None means that an object has no physics. |
| `enum Transform { None, Move, Rotate, Scale }` |  |

#### FScriptSlot

C++ class that runs on an object during Play. It is chosen by name, so it survives a new build of the scripts.

| Deklaracja | Opis |
| --- | --- |
| `std::string className` |  |
| `bool enabled = true` |  |
| `std::vector<std::pair<std::string, BppValue>> values` | Values of BppProperty members that differ from the class. They are set before BeginPlay. |

#### Component

| Deklaracja | Opis |
| --- | --- |
| `Primitive kind = Primitive::Cube` |  |
| `Physics::Body body` |  |
| `glm::vec3 half{.5f}` |  |
| `glm::vec3 color{1.f,.82f,.58f}` |  |
| `float power = 6.f, range = 6.f, fov = 45.f` |  |
| `bool hidden = false` |  |
| `uint32_t uid = 0` |  |
| `std::vector<FScriptSlot> scripts` |  |
| `std::vector<std::string> tags` |  |
| `std::string asset` | Mesh asset whose triangles the object shows, see Scene::SetMeshAsset. Empty after the shape was edited. |
| `uint32_t group = 0` | Objects with the same number belong together, for example the parts of a model. 0 is no group. |
| `std::shared_ptr<const EditMesh> mesh` |  |
| `glm::vec3 center{0}` |  |
| `bool round = false` |  |
| `EBodyShape shape = EBodyShape::Automatic` |  |
| `std::vector<FModifier> modifiers` | Changes of the shape, see Modifiers.hpp. Call Scene::UpdateModifiers after editing the list directly. |
| `std::shared_ptr<const FModifiedShape> modified` |  |
| `std::shared_ptr<const FBaseShape> base` |  |
| `glm::vec3 ShapeCenter() const` | Middle and half size of the shape that is visible, before the scale. |
| `glm::vec3 ShapeHalf() const` |  |

#### FEnvironment

Sun, sky and fog of a scene.

| Deklaracja | Opis |
| --- | --- |
| `float sunHeight = 60, sunTurn = 59` | Direction to the sun in degrees above the horizon and around the vertical axis. |
| `float sunPower = 1` |  |
| `glm::vec3 sunColor{1}` |  |
| `bool sunAlways = false` | Also shines when the scene has lamps. Without this it only lights scenes that have none. |
| `bool sky = false` | False shows the background color of the settings. |
| `glm::vec3 skyTop{.12f, .28f, .62f}, horizon{.62f, .74f, .85f}, ground{.16f, .15f, .14f}` |  |
| `float sunSize = 1.2f` | Radius of the sun in the sky in degrees. 0 hides it. |
| `float fog = 0` | Density. 0.02 hides things after about 100 units. |
| `glm::vec3 fogColor{.6f, .7f, .8f}` |  |
| `float fogHeight = 0, fogFalloff = 0` | Above this height the fog becomes thinner. A falloff of 0 is the same everywhere. |
| `bool fogFromSky = true` | Use the color of the horizon while the sky is visible. |
| `glm::vec3 ToSun() const` |  |

#### Camera

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 target{0.f}` |  |
| `float yaw = 0.6f, pitch = 0.35f, distance = 4.8f, sensitivity = 1.f` |  |
| `bool ortho = false` |  |
| `float fov = 45.f, farPlane = 500.f, zoomSpeed = 1.f` |  |
| `bool invertX = false, invertY = false` |  |
| `glm::vec3 Position() const` |  |
| `glm::vec3 Forward() const` |  |
| `glm::mat4 View() const` |  |
| `glm::mat4 Projection(float aspect) const` |  |
| `void Orbit(float dx,float dy)` |  |
| `void Turn(float yawRadians,float pitchRadians)` |  |
| `void Pan(float dx,float dy,float height)` |  |
| `void Zoom(float steps)` |  |
| `void Align(int axis)` |  |

#### ContactEvent

| Deklaracja | Opis |
| --- | --- |
| `int a = -1, b = -1` |  |
| `glm::vec3 point{0}, normal{0,1,0}` |  |
| `float impulse = 0.f` |  |
| `bool trigger = false` |  |

#### RayHit

| Deklaracja | Opis |
| --- | --- |
| `int object = -1` |  |
| `glm::vec3 point{0}, normal{0}` |  |
| `float distance = 0.f` |  |

#### Scene

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Object> objects` |  |
| `std::vector<std::string> names` |  |
| `Camera camera` |  |
| `std::vector<Component> components` |  |
| `std::vector<ContactEvent> contacts` |  |
| `std::vector<ContactEvent> beginContacts` |  |
| `Physics::Settings physics` |  |
| `Physics::World world` |  |
| `int preview = -1` |  |
| `bool playing = false` |  |
| `bool snap = false` |  |
| `float snapMove = .25f, snapRotate = 15.f, snapScale = .1f` |  |
| `size_t undoLimit = 24` |  |
| `float time = 0.f` |  |
| `glm::vec3 gravity{0,-9.81f,0}` |  |
| `FEnvironment environment` |  |
| `int Find(const std::string& name) const` |  |
| `bool Impulse(int index, glm::vec3 impulse)` |  |
| `bool SetVelocity(int index, glm::vec3 velocity)` |  |
| `void Step(float dt)` |  |
| `bool Raycast(glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, int ignore = -1) const` |  |
| `std::vector<int> Overlap(glm::vec3 center, float radius) const` |  |
| `uint32_t Connect(Physics::JointType type, int a, int b, glm::vec3 anchor, glm::vec3 axis = {0,1,0})` | Connect two objects where they are now. b = -1 connects to the world. Returns a joint handle or 0. |
| `int IndexOf(uint32_t uid) const` |  |
| `void EnsureIds()` |  |
| `bool Demo()` |  |
| `glm::mat4 View() const` |  |
| `glm::mat4 Projection(float aspect) const` |  |
| `int active = -1` |  |
| `bool geometryDirty = false, dataDirty = false` |  |
| `bool lodDirty = false` | Only values that choose a level of detail were changed. |
| `int movedMesh = -1` | Object in Edit Mode whose vertices only moved. The renderer replaces them without building the scene again. |
| `Transform mode = Transform::None` |  |
| `int axis = -1` |  |
| `TypedNumber typed` |  |
| `void Initialize(uint32_t texture)` |  |
| `int Create(Primitive primitive, const std::string& name = {}, uint32_t texture = UINT32_MAX)` | New object where the camera looks. It is not selected. Returns its index, or -1 when the scene is full. |
| `bool Add(Primitive primitive, uint32_t texture = UINT32_MAX)` | Create an object and select it. |
| `int Copy(int index)` | Copy an object with everything that belongs to it. It is not selected. Returns its index or -1. |
| `std::vector<int> AddModel(const std::string& asset, glm::vec3 position, glm::vec3 rotation = {}, glm::vec3 scale = glm::vec3(1))` | Place all parts of a model or mesh asset. They form a group. Empty when it does not exist or does not fit. |
| `bool SetMeshAsset(int index, const std::string& asset)` | Show the triangles of a mesh asset. Modifiers, material and physics stay. |
| `bool SetTexture(int index, const std::string& asset)` | Use a texture asset. An empty name removes the texture. |
| `bool SetMaterial(int index, const ObjectMaterial& material)` |  |
| `bool ApplyMaterial(int index, const std::string& asset)` | Take color, shine and texture from a material asset. |
| `void Wake(int index)` | Call it after an object was moved or changed directly. Resting bodies start to move again. |
| `bool Save(const std::string& asset) const` | Write the scene as an asset, or read one. Old .scene files can be read as well. |
| `bool Load(const std::string& asset)` |  |
| `bool Remove(int index)` |  |
| `int DeleteSelected()` |  |
| `int DuplicateSelected()` |  |
| `bool SetHidden(int index, bool hidden)` |  |
| `int HideSelected(bool unselected = false)` |  |
| `int UnhideAll()` |  |
| `void ClearTransform(Transform kind)` |  |
| `bool Rename(int index, const std::string& name)` |  |
| `std::string Unique(const std::string& name) const` |  |
| `size_t Triangles() const` |  |
| `void Select(int index, bool extend)` |  |
| `void SelectGroup(int index, bool extend)` | The same for all objects of its group. |
| `int GroupSelected(bool group)` | Give the selected objects a number of their own, or none. Returns how many there are. |
| `void Ray(float x, float y, float width, float height, glm::vec3& origin, glm::vec3& direction) const` | Line from the camera through a pixel of the view. |
| `int Pick(float x,float y,float width,float height) const` |  |
| `void Focus()` |  |
| `void FrameAll()` |  |
| `void Translate(glm::vec3 delta)` |  |
| `void Rotate(glm::vec3 degrees)` |  |
| `void Scale(glm::vec3 factors)` |  |
| `void SetComponent(Transform kind,int axis,float value)` |  |
| `bool Begin(Transform kind,glm::vec2 mouse)` |  |
| `void Constrain(int newAxis)` |  |
| `bool Drag(glm::vec2 mouse,float width,float height)` |  |
| `void Finish(bool cancel)` |  |
| `std::shared_ptr<const EditMesh> Mesh(int index) const` | Polygons of an object. Null for lights and cameras. |
| `bool SetMesh(int index, std::shared_ptr<const EditMesh> mesh)` | Replace the shape of an object together with its bounds and collision. False if it has too many vertices. |
| `int AddModifier(int object, const std::string& type)` | Add a modifier to the end of the list, for example "Array". Returns its index or -1. |
| `bool SetModifierOption(int object, int modifier, const std::string& option, const BppValue& value)` | Change an option by its name in the table. A choice may be given as text. |
| `bool SetModifierOption(int object, int modifier, const std::string& option, glm::vec3 value)` | Change the three parts of an option, for example "Relative". |
| `BppValue ModifierOption(int object, int modifier, const std::string& option) const` |  |
| `bool EnableModifier(int object, int modifier, bool enabled)` |  |
| `bool MoveModifier(int object, int from, int to)` |  |
| `int DuplicateModifier(int object, int modifier)` |  |
| `bool RemoveModifier(int object, int modifier)` |  |
| `bool ApplyModifier(int object, int modifier)` | Write this modifier and the active ones above it into the mesh. What is visible stays the same. |
| `bool ApplyAllModifiers(int object)` |  |
| `int CopyModifiersToSelected(int object)` | Copy the list of one object to all other selected meshes. Returns their number. |
| `void UpdateModifiers(int object)` | Calculate the visible shape again if something changed. |
| `std::shared_ptr<const EditMesh> ModifiedMesh(int object) const` | Polygons after all modifiers. Without modifiers the same as Mesh. |
| `const FLodSettings& GetLodSettings(int object) const` | How an object is drawn from a distance. |
| `bool SetLodSettings(int object, const FLodSettings& settings)` | Change it. Distances, bias, forced level and largest distance work at once, all other values calculate the levels again. Records no undo step. |
| `bool AddBody(int object, EBodyKind kind)` | Give an object physics, or change its kind. |
| `bool RemoveBody(int object)` | Take the physics away together with the joints that need it. |
| `bool HasBody(int object) const` |  |
| `std::vector<uint32_t> JointsOf(int object) const` | Handles of all joints of an object. |
| `glm::vec3 Center(int index) const` | World position of the middle of the shape. |
| `int JoinSelected()` | Add the other selected meshes to the active one. |
| `int CenterOrigins()` | Move the origin to the middle of the shape. Nothing moves on the screen. |
| `int ApplyTransforms(bool position = false)` | Write rotation and scale, or also the position, into the vertices. |
| `int MirrorSelected(int axis)` |  |
| `int ShadeSelected(bool smooth)` |  |
| `bool BeginArray(int copies, glm::vec2 mouse)` | Copy the selection several times and move it. Each copy moves one distance further. Finish(true) removes the copies. |
| `bool SetArrayCount(int copies, glm::vec2 mouse, float width, float height)` | Other number of copies while BeginArray is active. |
| `int ArrayCount() const` |  |
| `int DropSelected()` | Put selected objects on the surface below them, or on the plane y = 0. |
| `int SelectBox(glm::vec2 a, glm::vec2 b, float width, float height, bool extend, bool remove = false)` | Select objects inside of a rectangle in pixels. Returns their number. |
| `void Checkpoint()` |  |
| `std::function<void()> beforeCheckpoint` | Called once before the next Checkpoint. Edit Mode uses it, so both histories never mix. |
| `bool Undo()` |  |
| `bool Redo()` |  |
| `bool CanUndo() const` |  |
| `bool CanRedo() const` |  |
| `void BeginPlay()` |  |
| `bool StopPlay()` |  |
| `bool HasPlayState() const` |  |
| `std::shared_ptr<void> TakePlayState()` | Keep the state that StopPlay returns to while another level is loaded into this scene. |
| `void GivePlayState(std::shared_ptr<void> state)` |  |

**`SceneEditor/MeshEdit.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum ESelect { Vertex, Edge, Face }` |  |
| `uint32_t NoIndex = UINT32_MAX` |  |
| `size_t MaxMeshVertices = 65535` | Objects use 16 bit indices. |
| `std::vector<uint32_t> WeldPositions(const std::vector<glm::vec3>& positions, float distance)` | Index of the first vertex within the distance for each position. |
| `std::vector<uint32_t> TriangulatePolygon(const std::vector<glm::vec3>& points)` | Ear clipping. Returns indices into the polygon, three for each triangle. |

#### EditVertex

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 pos{0}` |  |
| `bool selected = false` |  |

#### EditCorner

| Deklaracja | Opis |
| --- | --- |
| `uint32_t vertex = 0` |  |
| `glm::vec2 uv{0}` |  |

#### EditFace

Polygon with at least 3 corners. They run counterclockwise when seen from outside.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t first = 0, count = 0` |  |
| `bool smooth = false, selected = false` |  |

#### EditEdge

| Deklaracja | Opis |
| --- | --- |
| `uint32_t a = 0, b = 0` |  |
| `uint32_t faces[2]{NoIndex, NoIndex}` | The first two faces that use it. |
| `uint32_t count = 0` | Number of faces. 0 is a wire, 1 a border. |
| `bool selected = false` |  |

#### EditTriangle

Triangle of a face as indices of corners.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t corner[3]` |  |
| `uint32_t face` |  |

#### MeshOffset

Movement of vertices and texture coordinates per unit of a mouse drag, for inset and bevel.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<glm::vec3> vertices` |  |
| `std::vector<glm::vec2> corners` |  |
| `float limit = FLT_MAX` | A larger amount would turn faces over. |

#### EditMesh

| Deklaracja | Opis |
| --- | --- |
| `std::vector<EditVertex> vertices` |  |
| `std::vector<EditCorner> corners` |  |
| `std::vector<EditFace> faces` |  |
| `std::vector<EditEdge> edges` | Made by Connect. Wires without faces stay. |
| `std::vector<uint32_t> cornerEdge` | Edge from each corner to the next one of its face. |
| `bool twoSided = false` | Open meshes are visible from both sides, for example planes. |
| `static EditMesh FromTriangles(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices)` | Weld equal positions and join coplanar triangles to quads and flat fans to polygons. |
| `bool ToTriangles(std::vector<Vertex>& vertices, std::vector<uint16_t>& indices) const` | Make triangles with normals. False if more than 65535 vertices would be needed; the vectors stay unchanged. |
| `std::vector<EditTriangle> Triangulate() const` |  |
| `void Connect()` | Find edges again after faces changed. Selected edges stay selected. |
| `void AddFace(const std::vector<EditCorner>& corners, bool smooth = false, bool selected = false)` | Add a face. Call Connect after the last one. |
| `void AddWire(uint32_t a, uint32_t b, bool selected = false)` |  |
| `bool Valid() const` | False if an index, a number or the size of a face is not usable. |
| `uint32_t Next(uint32_t face, uint32_t corner) const` |  |
| `uint32_t Previous(uint32_t face, uint32_t corner) const` |  |
| `glm::vec3 AreaVector(uint32_t face) const` | Normal multiplied by the area. |
| `glm::vec3 Normal(uint32_t face) const` |  |
| `glm::vec3 Center(uint32_t face) const` |  |
| `bool Closed() const` | Every edge has two faces that use it in opposite directions. |
| `float Volume() const` | Positive while the faces of a closed mesh look outside. |
| `bool Bounds(glm::vec3& low, glm::vec3& high) const` |  |
| `bool SelectionBounds(glm::vec3& low, glm::vec3& high) const` |  |
| `glm::vec3 SelectionCenter() const` | Average position of the selected vertices. |
| `Counts Selected() const` |  |
| `void Flush(ESelect mode)` | Derive the other kinds of elements from the one that is selected in this mode. |
| `void SelectAll(bool selected)` |  |
| `void Invert(ESelect mode)` |  |
| `void Grow(ESelect mode)` |  |
| `void Shrink(ESelect mode)` |  |
| `void SelectLinked()` | Everything connected to the selection. |
| `void SelectLinked(uint32_t vertex, bool selected)` |  |
| `std::vector<uint32_t> EdgeLoop(uint32_t edge) const` | Edges that continue an edge straight on over vertices with four edges, or along a border. |
| `std::vector<uint32_t> EdgeRing(uint32_t edge, std::vector<uint32_t>* strip = nullptr, bool* closed = nullptr) const` | Edges opposite to each other in a strip of quads, and the faces between them. |
| `bool Extrude(ESelect mode)` | New geometry on top of the selected faces, edges or vertices. It is selected and has not moved yet. |
| `bool ExtrudeFaces(MeshOffset& offset, glm::vec3 scale = glm::vec3(1))` | Every selected face separately, along its own normal. |
| `bool Inset(MeshOffset& offset, bool individual = false, glm::vec3 scale = glm::vec3(1))` | Smaller copies of the selected faces, surrounded by quads. The scale of the object keeps the border even. |
| `bool Bevel(MeshOffset& offset, bool verticesOnly = false, glm::vec3 scale = glm::vec3(1))` | Replace selected edges by faces. Without edges the corners at selected vertices are cut off. |
| `bool AlongNormals(MeshOffset& offset, glm::vec3 scale = glm::vec3(1)) const` | Direction of every selected vertex for a move along its normal. |
| `void Apply(const EditMesh& base, const MeshOffset& offset, float amount)` | Positions and texture coordinates of base moved by the amount. Both meshes have the same topology. |
| `bool LoopCut(uint32_t edge, int cuts = 1, float slide = 0)` | Cut a strip of quads. slide -1 to 1 moves the cuts to the ends of the edge. |
| `bool Subdivide()` |  |
| `bool MergeAt(glm::vec3 position)` |  |
| `size_t MergeByDistance(float distance)` | Join selected vertices that are closer than the distance. Returns the number of removed vertices. |
| `bool Fill(glm::vec3 towards = {0, 1, 0})` | Close selected border loops, join selected faces, or connect vertices to a face or a wire. |
| `bool ConnectVertices()` | Split faces between selected vertices. |
| `bool Delete(ESelect mode)` |  |
| `bool Dissolve(ESelect mode)` | Remove elements and keep the surface closed. |
| `bool Duplicate()` |  |
| `bool Separate(EditMesh& part)` | Move the selected faces to another mesh. |
| `void Append(const EditMesh& other, const glm::mat4& transform = glm::mat4(1))` | Add another mesh. Only the new part is selected. |
| `bool RecalculateNormals()` | Same direction for connected faces and outward for closed parts. Uses all faces without a selection. |
| `bool FlipNormals()` |  |
| `bool SetSmooth(bool smooth)` |  |
| `bool SplitToTriangles()` |  |
| `bool JoinToQuads()` |  |
| `bool ProjectUV(glm::vec3 scale = glm::vec3(1))` | New texture coordinates from the direction of each face. One unit is one texture. |
| `bool Mirror(int axis, float position = 0)` | Mirror selected vertices, or everything, at a plane across an axis. Faces keep looking outside. |
| `void Transform(const glm::mat4& matrix)` | Apply a matrix to all vertices. |

#### EditMesh::Counts

| Deklaracja | Opis |
| --- | --- |
| `size_t vertices = 0, edges = 0, faces = 0` |  |

**`SceneEditor/MeshEditor.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum ETool { None, Move, Rotate, Scale, Extrude, ExtrudeFaces, Inset, InsetFaces, Bevel, BevelVertices, AlongNormals, LoopCut, LoopSlide }` | Tools that follow the mouse until they are confirmed. |

#### MeshEditor

| Deklaracja | Opis |
| --- | --- |
| `bool Enter()` | Edit the active object. False without a visible mesh or while physics runs. |
| `void Leave()` | Confirm a running tool and return to Object Mode. All changes become one undo step of the scene. |
| `bool Active() const` |  |
| `int Object() const` | Index of the edited object or -1. |
| `void Validate()` | Leave when the object does not exist any more. Call once per frame. |
| `const EditMesh& Mesh() const` | Only valid while a session is active. |
| `glm::mat4 Model() const` |  |
| `glm::vec2 view{1}` | Size of the viewport in pixels. Set it before functions that receive a mouse position. |
| `ESelect Mode() const` |  |
| `void SetMode(ESelect next)` |  |
| `bool xray = false` | Elements behind the surface are visible and can be selected. |
| `uint32_t Pick(glm::vec2 mouse, ESelect kind) const` | Nearest visible element below the mouse or NoIndex. |
| `void Click(glm::vec2 mouse, bool extend)` |  |
| `bool ClickLoop(glm::vec2 mouse, bool extend, bool ring = false)` | Select the edge loop below the mouse, or the strip of faces in face mode. ring selects parallel edges. |
| `bool SelectLinkedAt(glm::vec2 mouse, bool selected = true)` |  |
| `void SelectBox(glm::vec2 a, glm::vec2 b, bool extend, bool remove = false)` |  |
| `void Select(const std::function<void(EditMesh&)>& change)` | Change only the selection. |
| `bool Edit(const std::function<bool(EditMesh&)>& operation)` | Run one operation as an undo step. False if it changed nothing or needs too many vertices. |
| `bool Separate()` | Move the selected faces to a new object. |
| `bool Undo()` |  |
| `bool Redo()` |  |
| `bool CanUndo() const` |  |
| `bool CanRedo() const` |  |
| `glm::vec3 Scale() const` | Scale of the object, needed for even distances in its local units. |
| `glm::vec3 LocalPoint(glm::vec2 mouse) const` | Position below the mouse at the depth of the selection, in local units. |
| `glm::vec3 ViewDirection() const` | From the object to the camera in local units. |
| `bool Begin(ETool next, glm::vec2 mouse)` |  |
| `ETool Tool() const` |  |
| `bool Busy() const` |  |
| `bool Drag(glm::vec2 mouse)` |  |
| `void Constrain(int axis)` |  |
| `int Axis() const` |  |
| `bool Type(char key)` | A character of a number. False if the tool does not use it. |
| `bool Wheel(float steps)` | Radius of proportional editing, or number of loop cuts. False if the tool has no use for it. |
| `void Confirm()` |  |
| `void Cancel()` |  |
| `bool proportional = false` |  |
| `float radius = .5f` | Reach of proportional editing in world units. |
| `std::string Status() const` | What the running tool does, with its present value. |
| `glm::vec3 Pivot() const` | World position of the pivot of the running tool. |
| `float dotSize = 6, lineSize = 1.4f` |  |
| `uint64_t Revision() const` | Grows with every change that needs new shapes. |
| `void Shapes(std::vector<OverlayShape>& shapes) const` | Dots, lines and tinted faces in local units. |
| `glm::mat4 OverlayMatrix() const` | Matrix for FSceneOverlay::matrix. |

**`SceneEditor/Modifiers.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EModifierOption { Number, Integer, Toggle, Choice }` |  |
| `const std::vector<FModifierType>& ModifierTypes()` | The table, in the order of the menu. |
| `const FModifierType* FindModifierType(const std::string& name)` |  |
| `void RegisterModifier(FModifierType type)` | Add a modifier of a game or replace one. Remove it before the library with its function is unloaded. |
| `void UnregisterModifier(const std::string& name)` |  |
| `bool ModifierOptionUsed(const FModifierType& type, const FModifier& modifier, const FModifierOption& option)` | Whether the option has an effect with the present values. |
| `std::shared_ptr<const EditMesh> RunModifiers(std::shared_ptr<const EditMesh> base, const std::vector<FModifier>& modifiers, bool editing, FModifierCache& cache)` | Shape after all modifiers. The result always fits into the vertex limit of an object when the input does. |
| `size_t RenderVertices(const EditMesh& mesh)` | Number of vertices that the renderer needs. Texture seams and flat faces need more than the mesh has. |

#### FModifier

One entry in the list of an object.

| Deklaracja | Opis |
| --- | --- |
| `std::string type` | Name in the table, for example "Array". |
| `bool enabled = true` |  |
| `bool inEditMode = true` | Also applied while the vertices of the object are edited. |
| `bool expanded = true` | Its card in the Details panel is open. |
| `std::vector<std::pair<std::string, float>> values` | Options that differ from the table. A choice is stored as its index and a switch as 0 or 1. |
| `bool Same(const FModifier& other) const` | Same result. The state of the card does not count. |

#### FModifierOption

| Deklaracja | Opis |
| --- | --- |
| `std::string name, label, tooltip` |  |
| `EModifierOption type = EModifierOption::Number` |  |
| `float low = 0, high = 1, step = .01f, value = 0` | Limits and default. |
| `std::vector<std::string> choices` |  |
| `int axis = -1` | 0 to 2 for the parts X, Y and Z of a vector. They follow each other and share one row. |
| `std::string dependsOn` | The option matters only while another one has one of these values, or is not 0 when the list is empty. |
| `std::vector<int> dependsValues` |  |

#### FModifierValues

Reads options with the defaults of the table. Unknown names are 0.

| Deklaracja | Opis |
| --- | --- |
| `float Number(const char* name) const` |  |
| `int Integer(const char* name) const` |  |
| `bool Is(const char* name) const` |  |
| `glm::vec3 Vector(const char* name) const` | The options nameX, nameY and nameZ. |

#### FModifierType

| Deklaracja | Opis |
| --- | --- |
| `std::string name, label, icon, category, tooltip` |  |
| `std::vector<FModifierOption> options` |  |
| `std::function<bool(EditMesh& mesh, const FModifierValues& values, std::string& message)> apply` | Change the mesh. Nothing is selected when it starts. The edges are connected and have to be connected again when it returns. A false result keeps the previous shape. The message explains it, or tells about a limit that was reached. |
| `const FModifierOption* Find(const std::string& option) const` |  |

#### FModifierReport

What one modifier did.

| Deklaracja | Opis |
| --- | --- |
| `std::string message` | Empty without a problem. |
| `bool skipped = false` | The shape went through unchanged because of the message. |
| `size_t vertices = 0, faces = 0` | After this modifier. |

#### FModifiedShape

Shape of an object after its modifiers. Copies of the object share it.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 center{0}, half{.5f}` |  |
| `bool round = false` |  |
| `std::vector<FModifierReport> reports` | One for each modifier. |

#### FBaseShape

The own shape of an object that was never edited, kept while modifiers hide it.

| Deklaracja | Opis |
| --- | --- |
| `EditMesh mesh` |  |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint16_t> indices` |  |

#### FModifierCache

Results of the last calculation. Modifiers in front of the first changed one do not run again.

| Deklaracja | Opis |
| --- | --- |
| `std::shared_ptr<const EditMesh> base` |  |
| `std::vector<FStage> stages` |  |
| `uint32_t table = 0` | Grows when a type is added or removed. |

#### FModifierCache::FStage

| Deklaracja | Opis |
| --- | --- |
| `FModifier modifier` |  |
| `bool active = true` |  |
| `std::shared_ptr<const EditMesh> mesh` |  |
| `FModifierReport report` |  |

**`SceneEditor/Drag.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `bool ProjectPoint(const Camera& camera, glm::vec2 size, glm::vec3 point, glm::vec2& pixel)` | Position in pixels. False behind the camera. |
| `float UnitsPerPixel(const Camera& camera, glm::vec2 size, glm::vec3 point)` | Length of one pixel at the depth of a point. |
| `bool DragMove(const DragInput& input, float step, glm::vec3& offset)` | World offset. A step above 0 rounds it. False if the pivot is behind the camera. |
| `glm::quat DragRotate(const DragInput& input, float step, float* degrees = nullptr)` | Turn around the pivot, by default as seen from the camera. The step is in degrees. |
| `glm::vec3 DragScale(const DragInput& input, float step)` |  |

#### TypedNumber

Number typed while something is moved. It replaces the distance of the mouse.

| Deklaracja | Opis |
| --- | --- |
| `std::string text` |  |
| `bool Key(char key)` | Digits, '.', '-' and '\b'. False if the key means something else. |
| `bool Has() const` | True as soon as the text is a number. |
| `float Value() const` |  |

#### DragInput

| Deklaracja | Opis |
| --- | --- |
| `const Camera& camera` |  |
| `glm::vec2 start{0}, mouse{0}, size{1}` | Pixels inside of the viewport. |
| `int axis = -1` | 0 to 2 only along this axis, 3 to 5 everywhere except along it. |
| `glm::vec3 pivot{0}` | World position that follows the mouse. |
| `glm::vec3 direction{0}` | Only along this unit vector while no axis is chosen. 0 moves freely. |
| `const TypedNumber* typed = nullptr` |  |

### Fizyka

**`Physichs/Physichs.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum Motion { Disabled, Static, Dynamic, Kinematic }` |  |
| `enum Shape { Box, Sphere, Capsule }` |  |
| `void Step(Collider* colliders, size_t count, glm::vec3 gravity, float dt, Contact* contacts = nullptr, size_t capacity = 0, size_t* written = nullptr, const Settings* settings = nullptr)` |  |
| `bool Raycast(const Collider* colliders, size_t count, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, bool solidOnly = true)` |  |
| `size_t OverlapSphere(const Collider* colliders, size_t count, glm::vec3 center, float radius, uint32_t* out, size_t capacity)` |  |
| `enum JointType { Ball, Hinge, Fixed, Distance }` |  |

#### Body

| Deklaracja | Opis |
| --- | --- |
| `Motion motion = Motion::Disabled` |  |
| `glm::vec3 velocity{0}` |  |
| `glm::vec3 angularVelocity{0}` |  |
| `float mass = 1.f, bounce = .35f, friction = .5f` |  |
| `float gravityScale = 1.f, linearDamping = .02f, angularDamping = .08f` |  |
| `bool grounded = false` |  |
| `bool sleeping = false` |  |
| `bool lockRotation = false` |  |
| `bool trigger = false` |  |
| `float sleepTimer = 0.f` |  |
| `uint8_t lockMove = 0` |  |
| `uint8_t lockTurn = 0` |  |

#### Collider

| Deklaracja | Opis |
| --- | --- |
| `Body* body = nullptr` |  |
| `glm::vec3* position = nullptr` |  |
| `glm::vec3* rotation = nullptr` |  |
| `glm::vec3 half{.5f}` |  |
| `Shape shape = Shape::Box` |  |
| `float radius = .5f` |  |
| `uint32_t id = UINT32_MAX` |  |

#### Contact

| Deklaracja | Opis |
| --- | --- |
| `uint32_t a = 0, b = 0` |  |
| `glm::vec3 point{0}, normal{0, 1, 0}` |  |
| `float depth = 0.f, impulse = 0.f` |  |
| `bool trigger = false` |  |

#### RayHit

| Deklaracja | Opis |
| --- | --- |
| `int index = -1` |  |
| `glm::vec3 point{0}, normal{0}` |  |
| `float distance = 0.f` |  |

#### Settings

| Deklaracja | Opis |
| --- | --- |
| `int iterations = 12` |  |
| `int maxSubsteps = 8` |  |
| `float slop = .0005f` |  |
| `float correction = .8f` |  |
| `float restitutionThreshold = .5f` |  |
| `float sleepVelocity = .05f, sleepTime = .5f` |  |
| `void (*parallel)(unsigned count, void (*run)(void*, unsigned), void* data) = nullptr` | Splits work over threads, for example NwxParallel. Bodies that do not touch are solved at the same time. The result is the same bit for bit. |
| `bool reuseResting = false` | Keep the contacts of bodies that rest instead of finding them again. The result is the same bit for bit. |
| `float sleepScale = 1` | Above 1 slow bodies fall asleep sooner: the speed limit is multiplied, the delay divided. |
| `glm::vec3 focus{0}` |  |
| `float farDistance = 0` | Groups of touching bodies that are all farther from the focus use fewer passes and fall asleep four times as easily. 0 is off. |
| `int farIterations = 4` |  |
| `float freezeDistance = 0` | Bodies farther away stop in place and go on with their old speed when the focus comes back. 0 is off. |

#### Joint

| Deklaracja | Opis |
| --- | --- |
| `JointType type = JointType::Ball` |  |
| `uint32_t a = UINT32_MAX, b = UINT32_MAX` |  |
| `glm::vec3 anchorA{0}, anchorB{0}` |  |
| `glm::vec3 axisA{0, 1, 0}, axisB{0, 1, 0}` |  |
| `glm::vec4 reference{0, 0, 0, 1}` |  |
| `float minDistance = 0, maxDistance = 1` |  |
| `float stiffness = 0, damping = 0` |  |
| `float motorSpeed = 0, motorTorque = 0` |  |
| `float breakImpulse = 0` |  |
| `bool collide = false` |  |
| `bool limited = false` |  |
| `float minAngle = -1.5707963f, maxAngle = 1.5707963f` |  |
| `uint32_t handle = 0` |  |
| `glm::vec3 linearImpulse{0}, angularImpulse{0}` |  |

#### WorldStats

| Deklaracja | Opis |
| --- | --- |
| `uint32_t bodies = 0, awake = 0, pairs = 0, contacts = 0, warmStarted = 0, treeMoves = 0, joints = 0` |  |
| `uint32_t islands = 0, reused = 0, frozen = 0` |  |
| `int treeHeight = 0, substeps = 0` |  |

#### World

Physics that remembers data between steps. Collisions are found with a bounding volume tree instead of comparing all bodies, contacts start with the impulses of the previous step, and bodies can be connected with joints. Every collider needs a unique id.

| Deklaracja | Opis |
| --- | --- |
| `World& operator=(const World&)` |  |
| `void Step(Collider* colliders, size_t count, glm::vec3 gravity, float dt, Contact* contacts = nullptr, size_t capacity = 0, size_t* written = nullptr, const Settings* settings = nullptr)` |  |
| `void Sync(const Collider* colliders, size_t count)` |  |
| `bool Raycast(const Collider* colliders, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, bool solidOnly = true, int ignore = -1) const` |  |
| `size_t OverlapSphere(const Collider* colliders, glm::vec3 center, float radius, uint32_t* out, size_t capacity) const` |  |
| `size_t OverlapBox(glm::vec3 low, glm::vec3 high, uint32_t* out, size_t capacity) const` |  |
| `uint32_t AddJoint(const Joint& joint)` |  |
| `bool RemoveJoint(uint32_t handle)` |  |
| `Joint* FindJoint(uint32_t handle)` |  |
| `size_t JointCount() const` |  |
| `const Joint* JointAt(size_t index) const` |  |
| `size_t BrokenJoints(uint32_t* handles, size_t capacity) const` |  |
| `const WorldStats& Stats() const` |  |
| `void Clear()` |  |

### Interfejs: klasy z HudEditora

**`Engine/Hud/WidgetLibrary.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `HResult LoadHudDocument(const std::string& filename, FHudDocument& document)` | Files older than v1707 have records but no classes. Only names used by C++ code are loaded. |
| `bool SaveHudDocument(const std::string& filename, const FHudDocument& document)` | Write two files: X.hud with everything the engine needs and X.names with all names for HudEditor. |
| `bool LoadHudNames(const std::string& filename, FHudDocument& document)` | Add the names that only HudEditor needs. False when there is no .names file. |
| `std::string HudNamesPath(const std::string& filename)` | "Engine/assets/hud/hud.hud" becomes "Engine/assets/hud/hud.names". |
| `std::string MakeClassName(const std::string& text)` | Turn any text into a C++ class name: "My window" becomes "MyWindow". |
| `HResult InitHudFolder(const std::string& mainFile)` | Read a .hud file and all other .hud files in its folder into memory. Every file may contain any number of classes. When two files have the same class, the main file wins. Pages in Content of the open project follow. A finished game has no main file: an empty name reads only those. |
| `const char* MainHudFile = "Engine/assets/hud/hud.hud"` | Pages of the editor. |
| `std::unique_ptr<UserWidget> CreateWidget(const std::string& className)` | Create a widget by class name. The class comes from memory. |
| `template<class T> const BppClass* StaticClass()` | Reflected class of a C++ type (Unreal T::StaticClass()). |
| `template<class T> std::unique_ptr<T> CreateWidget(const BppClass* type = StaticClass<T>())` |  |
| `template<class T> std::unique_ptr<T> CreateWidget(const std::string& className)` |  |

#### FWidgetBlueprint

One tab of HudEditor: the widgets below one root and the class they belong to.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t RootId = 0` | ID of the UserWidget record that contains the page. |
| `std::string Name` | Text of the tab. Stored in the .names file. |
| `std::string ClassName` | Valid C++ name, unique in the document. |
| `std::string ParentClass = "UserWidget"` |  |

#### FHudDocument

Complete content of a .hud file.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FWidgetBlueprint> Classes` |  |
| `std::vector<FHudSaveRecord> Records` |  |
| `const FWidgetBlueprint* FindClass(const std::string& className) const` |  |
| `std::vector<FHudSaveRecord> PageRecords(uint32_t rootId) const` | The root and everything below it. Parents always come before their children. |

#### FWidgetLibrary

| Deklaracja | Opis |
| --- | --- |
| `static FWidgetLibrary& Get()` |  |
| `HResult Load(const std::string& filename)` | Read a file into memory. A damaged file leaves the present classes unchanged. |
| `HResult Add(const std::string& filename)` | Read one more file. Classes that already exist stay as they are. |
| `void Load(std::vector<FHudDocument> documents)` | Use documents that are already in memory. |
| `void Clear()` |  |
| `static void SetUpgrade(void (*upgrade)(FHudDocument&))` | Called for each loaded document before its classes are created, for example to convert old files. |
| `bool IsLoaded() const` |  |
| `size_t FileReads() const` | How often a file was read. Creating widgets never changes this number. |
| `const FHudDocument& Document() const` |  |
| `const std::vector<FHudDocument>& Documents() const` | All files in memory. The first one is the main file. |
| `const BppClass* FindClass(const std::string& className) const` | Class with a layout in memory, compiled or created from the file. |
| `std::vector<std::string> ClassNames() const` |  |
| `std::unique_ptr<UserWidget> Create(const BppClass* type) const` | New object of exactly this class with its widgets. Null when the class is unknown or abstract. Classes that exist only in the file. |

**`Engine/Hud/hud.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum HResult { SUCES = 0, WRONG_PATH = 1, WRONG_FILE = 2, FILE_FAILED_TO_LOAD = 3, FILE_IS_EMPTY = 4, FAILED_TO_DESTROY = 5, MAX = UINT16_MAX }` | Error codes returned by HUD initialization and cleanup functions. |
| `bool BindHudEvent(Widget& widget, const FHudEventBinding& binding, UserWidget* owner = nullptr)` | Connect a widget event straight to a reflected function. When the function takes more parameters than the binding supplies, the current value of the widget (text, number, selection) is passed first. *owner*: Page that contains the widget. Its own functions run on this object. Returns: False when the function or the event does not exist. |
| `HResult InitHud(const std::string& filename)` | Read a .hud file (v1500..v1707) into memory. Call it once when the program starts. From then on CreateWidget<T>() in WidgetLibrary.hpp builds pages from memory and no file is opened. |
| `std::unique_ptr<UserWidget> CreateWidget(const std::vector<FHudSaveRecord>& records)` | Build the same widget tree for unsaved editor records. |
| `bool SaveHud(const std::string& filename, const std::vector<FHudSaveRecord>& records)` | Serializes HUD records to a binary .hud file (v1707, 32-bit widget IDs). |
| `bool LoadHudRecords(const std::string& filename, std::vector<FHudSaveRecord>& outRecords)` | Reads a binary .hud file (v1500..v1707) back into flat FHudSaveRecord entries (used by HudEditor to restore the saved project on startup). |
| `HResult DestroyHud()` | Forget the classes loaded by InitHud(). Destroy the widgets created from them first. Returns: Status code indicating cleanup result. |

#### FHudEventBinding

One event of a widget connected to a reflected function. The function is resolved once while the HUD loads; the event then calls it directly.

| Deklaracja | Opis |
| --- | --- |
| `EHudEventSlot EventSlot = EHudEventSlot::None` |  |
| `std::string ClassName` | Reflected BppClass name (e.g. "PlayerController"). |
| `std::string FunctionName` | Reflected BppFunction name (e.g. "OnPlayClicked"). |
| `std::vector<BppValue> Args` | Constant arguments chosen in HudEditor. |
| `uint32_t LegacyId = 0` | Numeric ID from files older than v1706. It is never called; an upgrade step replaces it with a name. |
| `bool IsBound() const` |  |

#### FHudBoxSlot

Slot settings of box, grid, scroll and overlay parents. Canvas slots use anchors and offsets.

| Deklaracja | Opis |
| --- | --- |
| `FMargin Padding{}` |  |
| `bool Fill = false` |  |
| `float Weight = 1.0f` |  |
| `int32_t Row = 0, Column = 0, RowSpan = 1, ColumnSpan = 1, Layer = 0` |  |

#### FHudSaveRecord

Flat serialization record used by SaveHud() and LoadHudRecords() (v1707, 32-bit IDs).

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` | Unique inside its page. HudEditor keeps all names in the .names file next to the .hud file. |
| `bool bIsVariable = false` | C++ code finds the widget by its name (BindWidget, GetWidget). Only such names are stored in the .hud file. |
| `uint32_t WidgetId = 0` |  |
| `uint32_t ParentId = 0` |  |
| `uint8_t TypeMarker = 0` |  |
| `FHudBoxSlot BoxSlot` |  |
| `std::string ToolTip` |  |
| `std::vector<std::pair<std::string, BppValue>> Props` | Named properties from FWidgetClass::Properties. Only values different from the defaults are needed. |
| `int32_t ActiveWidgetIndex=0` |  |
| `uint32_t PhaseCount=3` |  |
| `bool CanCache=true` |  |
| `FMargin Padding{}` |  |
| `FLinearColor ForegroundColor{}` |  |
| `EHorizontalAlignment SlotHorizontal=EHorizontalAlignment::HAlign_Fill` |  |
| `EVerticalAlignment SlotVertical=EVerticalAlignment::VAlign_Fill` |  |
| `EHorizontalAlignment ContentAlignment=EHorizontalAlignment::HAlign_Fill` |  |
| `FSlateBrush Brush{}` |  |
| `FVector2D DesiredSizeScale{1,1}` |  |
| `bool ShowDisabled=true` |  |
| `Visibility VisibilityState = Visibility::Visible` |  |
| `float RenderOpacity = 1.0f` |  |
| `bool bIsEnabled = true` |  |
| `FVector2D Translation{0.0f, 0.0f}` |  |
| `FVector2D Scale{1.0f, 1.0f}` |  |
| `float Angle = 0.0f` |  |
| `float BorderThickness = 0.0f` |  |
| `FLinearColor BorderColor{0.85f, 0.88f, 0.94f, 1.0f}` |  |
| `FMargin Offsets{0.0f, 0.0f, 100.0f, 40.0f}` |  |
| `FVector2D AnchorMin{0.0f, 0.0f}` |  |
| `FVector2D AnchorMax{0.0f, 0.0f}` |  |
| `FVector2D Alignment{0.0f, 0.0f}` |  |
| `bool bAutoSize = false` |  |
| `int32_t ZOrder = 0` |  |
| `FLinearColor Color{1.0f, 1.0f, 1.0f, 1.0f}` |  |
| `FLinearColor BackgroundColor{0.2f, 0.45f, 0.75f, 1.0f}` |  |
| `uint8_t ClickMethod = 0` |  |
| `std::string Text` |  |
| `std::string HintText` |  |
| `std::string FontPath = "segoeui/segoeui.ttf"` |  |
| `float FontSize = 16.0f` |  |
| `int32_t LetterSpacing = 0` |  |
| `std::string ResourceName` |  |
| `FVector2D ImageSize{128.0f, 128.0f}` |  |
| `uint8_t CheckedState = 0` |  |
| `std::vector<std::string> ComboOptions` |  |
| `int32_t SelectedIndex = 0` |  |
| `bool bIsReadOnly = false` |  |
| `bool bIsPassword = false` |  |
| `float SliderMin = 0.0f` |  |
| `float SliderMax = 1.0f` |  |
| `float SliderValue = 0.5f` |  |
| `float SliderStep = 0.01f` |  |
| `uint8_t Orientation = 0` |  |
| `float ScrollOffset = 0.0f` |  |
| `float ProgressPercent = 0.5f` |  |
| `bool bIsMarquee = false` |  |
| `std::vector<FHudEventBinding> Events` |  |

#### FHudReflection

Binds live C++ object instances to reflected BppClass names so InitHud() can invoke BppFunction delegates loaded from .hud files. Widgets keep a pointer to the instance slot, so an object may be bound, replaced or removed at any time without reloading the HUD.

| Deklaracja | Opis |
| --- | --- |
| `static void BindInstance(const std::string& className, void* instance)` |  |
| `static void UnbindInstance(const std::string& className)` |  |
| `static void* FindInstance(const std::string& className)` |  |
| `static void ClearInstances()` |  |
| `static void* const* InstanceSlot(const std::string& className)` | Address that always holds the current instance of a class, or null. Never moves. |
| `static bool InvokeReflected(const std::string& className, const std::string& functionName, const std::vector<BppValue>& args = {})` |  |
| `static void SetReportMissing(bool enabled)` | Warnings about unknown functions. HudEditor disables them because it does not contain the game. |

### Interfejs: widgety

**`PWidget/Pannels.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonClickedEvent)` |  |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonPressedEvent)` |  |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonReleasedEvent)` |  |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonHoverEvent)` |  |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCheckStateChanged)` | Event fired when a CheckBox state changes. |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFloatValueChangedEvent)` | Event fired when a numeric value (such as Slider Value) changes. |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTextChangedEvent)` | Event fired when text inside an EditableTextBox is modified. |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTextCommittedEvent)` | Event fired when text inside an EditableTextBox is committed. |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSelectionChangedEvent)` | Event fired when the selected item in a ComboBoxString changes. |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnOpeningEvent)` | Event fired when a ComboBoxString dropdown list opens. |
| `enum LayoutType { Horizontal, Vertical, PHorizotal, PVertical, PBHorizotal, PBVetical }` | Specifies automatic child arrangement direction for sequential layout panels. |
| `enum LayoutResult { Ok, InvalidLayout, InvalidScale, NotEnoughOutputSlots }` |  |
| `enum Visibility { Visible, Collapsed, Hidden, HitTestInvisible, SelfHitTestInvisible }` | Controls widget rendering and mouse hit-testing behavior (mirrors UMG ESlateVisibility). |
| `enum EHorizontalAlignment { HAlign_Fill, HAlign_Left, HAlign_Center, HAlign_Right }` | Specifies how a child widget is positioned horizontally within its slot. |
| `enum EVerticalAlignment { VAlign_Fill, VAlign_Top, VAlign_Center, VAlign_Bottom }` | Specifies how a child widget is positioned vertically within its slot. |
| `enum ESlateSizeRule { Automatic, Fill }` | Defines the sizing rule used by box slots (e.g., HorizontalBoxSlot). |
| `enum EOrientation { Orient_Horizontal, Orient_Vertical }` | Specifies scroll or layout orientation. |
| `enum ECheckBoxState { Unchecked, Checked, Undetermined }` | Represents the current state of a CheckBox widget. |
| `enum ETextCommit { Default, OnEnter, OnUserMovedFocus, OnCleared }` | Describes how an EditableTextBox text commit was triggered. |
| `enum Type { DownAndUp, MouseDown, MouseUp, PreciseClick }` | Defines how mouse actions trigger a Button's OnClicked event. |
| `FRect CalculateChildGeometry(FVector2D ParentSize, FAnchorData SlotData)` | Computes the final local-space bounding rectangle of a child widget inside a CanvasPanel. Evaluates Unreal Engine's anchor rules: - Fixed Anchor (Min == Max): Offsets.Left/Top act as pixel offsets from the anchor, Offsets.Right/Bottom act as explicit Width/Height, adjusted by Alignment pivot. - Stretched Anchor (Min != Max): Offsets act as pixel margins from the anchored edges of the parent. *ParentSize*: Width (X) and Height (Y) of the parent container in pixels. *SlotData*: Anchor configuration, offsets, and pivot alignment of the child slot. Returns: FRect Calculated position (X, Y) and dimensions (Width, Height) relative to the parent's top-left corner. |
| `FRect CalculateChildGeometry( FVector2D ParentSize, const GridPanel& Grid, const GridSlot& Slot, FVector2D ChildDesiredSize = {100.0f, 32.0f})` | Calculates the parent-local rectangle for a child inside a GridPanel. *ParentSize*: Total width and height of the parent GridPanel. *Grid*: Reference to the parent GridPanel containing row/column fill rules. *Slot*: Reference to the child's GridSlot containing cell coordinates, span and alignment. *ChildDesiredSize*: Unscaled desired dimensions of the child widget (used when alignment is not Fill). Returns: Calculated child position and size in parent-local coordinates. |
| `FRect CalculateChildGeometry( FVector2D ParentSize, const HorizontalBox& Box, const HorizontalBoxSlot& Slot, FVector2D DefaultDesiredSize = {100.0f, 32.0f})` | Calculates the parent-local rectangle for a child inside a HorizontalBox. *ParentSize*: Total width and height of the parent HorizontalBox. *Box*: Reference to the parent HorizontalBox containing sibling slots. *Slot*: Reference to the target HorizontalBoxSlot to evaluate. *DefaultDesiredSize*: Fallback desired size for Automatic slots whose DesiredSize is zero. Returns: Calculated child position and size in parent-local coordinates. |
| `FRect CalculateChildGeometry( FVector2D ParentSize, const PanelSlot* Slot, FVector2D ChildDesiredSize = {100.0f, 32.0f})` | Polymorphic geometry calculator supporting CanvasPanelSlot, GridSlot and HorizontalBoxSlot. *ParentSize*: Total width and height of the parent panel. *Slot*: Pointer to the child's PanelSlot (automatically detects Canvas, Grid or HorizontalBox slot). *ChildDesiredSize*: Fallback desired size used for non-Fill alignments and Automatic box slots. Returns: Calculated child rectangle in parent-local coordinates, or zero rect if Slot is invalid. |

#### FVector2D

Represents a 2D vector or coordinate in floating-point space (X, Y).

| Deklaracja | Opis |
| --- | --- |
| `float X = 0.0f` |  |
| `float Y = 0.0f` |  |
| `FVector2D(float InX, float InY)` | Constructs a 2D vector with explicit X and Y components. *InX*: Horizontal component. *InY*: Vertical component. |
| `float& operator[](int32 Index)` | Index operator (0 returns X, 1 returns Y). |
| `const float& operator[](int32 Index) const` |  |
| `FVector2D operator+(const FVector2D& Other) const` |  |
| `FVector2D operator-(const FVector2D& Other) const` |  |
| `FVector2D operator*(float Scalar) const` |  |

#### FRect

Represents a 2D axis-aligned rectangle defined by top-left position (X, Y) and dimensions (Width, Height).

| Deklaracja | Opis |
| --- | --- |
| `float X = 0.0f` |  |
| `float Y = 0.0f` |  |
| `float Width = 0.0f` |  |
| `float Height = 0.0f` |  |
| `FRect(float InX, float InY, float InWidth, float InHeight)` | Constructs a rectangle from position and dimensions. *InX*: Left coordinate. *InY*: Top coordinate. *InWidth*: Horizontal width of the rectangle. *InHeight*: Vertical height of the rectangle. |
| `bool Contains(FVector2D Point) const` | Tests whether a 2D point lies inside or on the edges of this rectangle. *Point*: The 2D coordinates (e.g., mouse cursor position) to check. Returns: true if the point is within bounds, false otherwise. |

#### FMargin

Describes space around or inside a widget across four edges (Left, Top, Right, Bottom). Note: In CanvasPanelSlot, Right and Bottom may represent Size (Width, Height) when anchors are not stretched.

| Deklaracja | Opis |
| --- | --- |
| `float Left = 0.0f` |  |
| `float Top = 0.0f` |  |
| `float Right = 0.0f` |  |
| `float Bottom = 0.0f` |  |
| `FMargin(float Uniform)` | Applies an identical margin value to all four sides. *Uniform*: Margin size applied to Left, Top, Right, and Bottom. |
| `FMargin(float Horizontal, float Vertical)` | Initializes horizontal and vertical margins symmetrically. *Horizontal*: Value for Left and Right. *Vertical*: Value for Top and Bottom. |
| `FMargin(float InLeft, float InTop, float InRight, float InBottom)` | Initializes all four edges explicitly. *InLeft*: Left edge offset/padding. *InTop*: Top edge offset/padding. *InRight*: Right edge offset/padding (or Width in fixed anchor slots). *InBottom*: Bottom edge offset/padding (or Height in fixed anchor slots). |

#### FAnchors

Normalized coordinates [0.0 .. 1.0] defining how a widget anchors relative to its parent CanvasPanel. (0,0) = Top-Left, (0.5, 0.5) = Center, (1,1) = Bottom-Right. When Minimum == Maximum, the widget is anchored to a single point. When Minimum != Maximum, the widget stretches proportionally with the parent.

| Deklaracja | Opis |
| --- | --- |
| `FVector2D Minimum{ 0.0f, 0.0f }` |  |
| `FVector2D Maximum{ 0.0f, 0.0f }` |  |
| `FAnchors(float UniformX, float UniformY)` | Creates a fixed-point anchor where Minimum and Maximum are identical. *UniformX*: Normalized X anchor [0..1]. *UniformY*: Normalized Y anchor [0..1]. |
| `FAnchors(float MinX, float MinY, float MaxX, float MaxY)` | Creates a stretched or custom anchor range. *MinX*: Left anchor ratio [0..1]. *MinY*: Top anchor ratio [0..1]. *MaxX*: Right anchor ratio [0..1]. *MaxY*: Bottom anchor ratio [0..1]. |

#### FAnchorData

Complete layout constraint package for positioning a widget inside a CanvasPanelSlot.

| Deklaracja | Opis |
| --- | --- |
| `FMargin Offsets` | Pixel offsets (or Position + Size when Minimum == Maximum). |
| `FAnchors Anchors` | Normalized parent-relative anchor bounds. |
| `FVector2D Alignment{ 0.0f, 0.0f }` | Pivot origin of the widget [0..1]. (0,0) = Top-Left, (0.5, 0.5) = Center. |

#### FLinearColor

Floating-point RGBA color structure with components in the linear [0.0 .. 1.0] range.

| Deklaracja | Opis |
| --- | --- |
| `float R = 1.0f` |  |
| `float G = 1.0f` |  |
| `float B = 1.0f` |  |
| `float A = 1.0f` |  |
| `FLinearColor(float InR, float InG, float InB, float InA = 1.0f)` | Constructs a linear color from RGBA components. *InR*: Red channel [0..1]. *InG*: Green channel [0..1]. *InB*: Blue channel [0..1]. *InA*: Alpha opacity channel [0..1] (default = 1.0f). |

#### FSlateBrush

Holds texture/material asset reference and styling rules used to draw a UI surface.

| Deklaracja | Opis |
| --- | --- |
| `std::string ResourceName` | Path or identifier of the texture/material resource. |
| `FVector2D ImageSize{ 32.0f, 32.0f }` | Natural dimensions of the image in pixels. |
| `FMargin Margin` | Border or margin values associated with the brush. |
| `FLinearColor TintColor{ 1.0f, 1.0f, 1.0f, 1.0f }` | Multiplicative color tint applied when rendering the brush. |

#### FSlateSound

Lightweight wrapper referencing an audio cue played during UI interactions.

| Deklaracja | Opis |
| --- | --- |
| `std::string ResourceName` | Path or identifier of the sound effect asset. |

#### FWidgetTransform

2D render-time visual transformation applied after layout geometry calculation.

| Deklaracja | Opis |
| --- | --- |
| `FVector2D Translation{ 0.0f, 0.0f }` | Pixel offset stored for this widget's render transform. |
| `FVector2D Scale{ 1.0f, 1.0f }` | Multiplier scale along X and Y axes (1.0 = 100%). |
| `FVector2D Shear{ 0.0f, 0.0f }` | Stored skew/shear coefficients along X and Y axes (not currently applied by Slate). |
| `float Angle = 0.0f` | Stored rotation angle (not currently applied by Slate). |

#### FButtonStyle

Defines visual brushes, inner padding, and sound effects for all interactive states of a Button.

| Deklaracja | Opis |
| --- | --- |
| `FSlateBrush Normal` |  |
| `FSlateBrush Hovered` |  |
| `FSlateBrush Pressed` |  |
| `FSlateBrush Disabled` |  |
| `FMargin NormalPadding` |  |
| `FMargin PressedPadding` |  |
| `FSlateSound PressedSlateSound` |  |
| `FSlateSound HoveredSlateSound` |  |

#### FSlateChildSize

Stores sizing rule and proportional fill weight for box slots. Input: SizeRule (Automatic or Fill) and Value (fill weight when SizeRule is Fill).

| Deklaracja | Opis |
| --- | --- |
| `float Value = 1.0f` |  |
| `ESlateSizeRule SizeRule = ESlateSizeRule::Fill` |  |

#### FCheckBoxStyle

Visual style configuration for a CheckBox widget. Input: brushes for unchecked, checked, undetermined states, padding and sounds.

| Deklaracja | Opis |
| --- | --- |
| `FSlateBrush UncheckedImage` |  |
| `FSlateBrush UncheckedHoveredImage` |  |
| `FSlateBrush UncheckedPressedImage` |  |
| `FSlateBrush CheckedImage` |  |
| `FSlateBrush CheckedHoveredImage` |  |
| `FSlateBrush CheckedPressedImage` |  |
| `FSlateBrush UndeterminedImage` |  |
| `FSlateBrush UndeterminedHoveredImage` |  |
| `FSlateBrush UndeterminedPressedImage` |  |
| `FMargin Padding{2.0f}` |  |
| `FLinearColor ForegroundColor` |  |
| `FSlateSound CheckedSlateSound` |  |
| `FSlateSound UncheckedSlateSound` |  |
| `FSlateSound HoveredSlateSound` |  |

#### FFontOutlineSettings

Settings for rendering an outline around text glyphs.

| Deklaracja | Opis |
| --- | --- |
| `int32_t OutlineSize = 0` | Size of the outline in pixels (0 = no outline). |
| `FLinearColor OutlineColor{ 0.0f, 0.0f, 0.0f, 1.0f }` | Color and opacity of the text outline. |

#### FSlateFontInfo

Describes the font asset, typeface variant, size, and outline used to render text.

| Deklaracja | Opis |
| --- | --- |
| `std::string FontPath = "assets/fonts/Roboto-Regular.ttf"` | Path to the font asset / .ttf file (equivalent to UFont* FontObject in UE). |
| `std::string TypefaceFontName = "Regular"` | Typeface variant name within the font family (e.g., "Regular", "Bold", "Italic"). |
| `float Size = 12.0f` | Font size passed to the text renderer. |
| `int32_t LetterSpacing = 0` | Uniform spacing adjustment between characters in pixels. |
| `FFontOutlineSettings OutlineSettings` | Outline configuration applied to glyphs. |
| `bool IsBold() const` |  |

#### FTextBlockStyle

Complete visual style definition for text blocks and editable text widgets.

| Deklaracja | Opis |
| --- | --- |
| `FSlateFontInfo Font` | Font configuration (family, variant, size, outline). |
| `FLinearColor ColorAndOpacity{ 1.0f, 1.0f, 1.0f, 1.0f }` | Base text color and opacity. |
| `FVector2D ShadowOffset{ 0.0f, 0.0f }` | Drop shadow offset in pixels (0,0 = no shadow). |
| `FLinearColor ShadowColorAndOpacity{ 0.0f, 0.0f, 0.0f, 0.0f }` | Drop shadow color and opacity. |
| `FSlateBrush HighlightShape` | Background brush used when text is highlighted/selected. |
| `FLinearColor HighlightColor{ 0.0f, 0.45f, 1.0f, 1.0f }` | Text color when highlighted/selected. |

#### FEditableTextBoxStyle

Visual style configuration for an EditableTextBox widget. Input: background brushes for interaction states, text padding and font size.

| Deklaracja | Opis |
| --- | --- |
| `FSlateBrush BackgroundImageNormal` |  |
| `FSlateBrush BackgroundImageHovered` |  |
| `FSlateBrush BackgroundImageFocused` |  |
| `FSlateBrush BackgroundImageReadOnly` |  |
| `FMargin Padding{4.0f, 2.0f, 4.0f, 2.0f}` |  |
| `float FontSize = 12.0f` |  |
| `FTextBlockStyle TextStyle` |  |
| `FLinearColor ForegroundColor{0.0f, 0.0f, 0.0f, 1.0f}` |  |
| `FLinearColor BackgroundColor` |  |
| `FLinearColor ReadOnlyForegroundColor{0.5f, 0.5f, 0.5f, 1.0f}` |  |

#### FSliderStyle

Visual style configuration for a Slider widget. Input: bar brushes, thumb/handle brushes and bar thickness.

| Deklaracja | Opis |
| --- | --- |
| `FSlateBrush NormalBarImage` |  |
| `FSlateBrush HoveredBarImage` |  |
| `FSlateBrush DisabledBarImage` |  |
| `FSlateBrush NormalThumbImage` |  |
| `FSlateBrush HoveredThumbImage` |  |
| `FSlateBrush DisabledThumbImage` |  |
| `float BarThickness = 4.0f` |  |

#### FProgressBarStyle

Visual style configuration for a ProgressBar widget. Input: background brush, fill brush and marquee brush.

| Deklaracja | Opis |
| --- | --- |
| `FSlateBrush BackgroundImage` |  |
| `FSlateBrush FillImage` |  |
| `FSlateBrush MarqueeImage` |  |

#### FScrollBoxStyle

Visual style configuration for a ScrollBox widget. Input: shadow/border brushes and scrollbar thumb brush.

| Deklaracja | Opis |
| --- | --- |
| `FSlateBrush TopShadowBrush` |  |
| `FSlateBrush BottomShadowBrush` |  |
| `FSlateBrush LeftShadowBrush` |  |
| `FSlateBrush RightShadowBrush` |  |
| `FSlateBrush ScrollBarThumbBrush` |  |
| `float ScrollBarThickness = 8.0f` |  |

#### FComboBoxStyle

Visual style configuration for a ComboBoxString widget. Input: button style, down-arrow brush and menu border padding.

| Deklaracja | Opis |
| --- | --- |
| `FButtonStyle ComboButtonStyle` |  |
| `FSlateBrush DownArrowImage` |  |
| `FSlateBrush MenuBorderBrush` |  |
| `FMargin MenuBorderPadding{2.0f}` |  |
| `FSlateSound PressedSlateSound` |  |
| `FSlateSound SelectionChangeSlateSound` |  |

#### PanelSlot

Base connector object linking a Parent Panel to a Child Widget. Subclasses (such as CanvasPanelSlot) add layout-specific positioning properties.

| Deklaracja | Opis |
| --- | --- |
| `Panel* Parent = nullptr` | Owning container panel. |
| `Widget* Content = nullptr` | Child widget managed by this slot. |

#### CanvasPanelSlot

`class CanvasPanelSlot : public PanelSlot`

Specialized layout slot used by CanvasPanel to position children via anchors, offsets, and Z-order.

| Deklaracja | Opis |
| --- | --- |
| `FAnchorData LayoutData` | Anchor, offset, and pivot rules. |
| `bool bAutoSize = false` | If true, slot size adapts automatically to the child's desired content size. |
| `int32 ZOrder = 0` | Rendering priority; higher values are drawn on top of lower values. |
| `void SetPosition(FVector2D InPosition)` | Sets the widget's pixel offset (position) relative to its anchor point. *InPosition*: X and Y offset coordinates. |
| `FVector2D GetPosition() const` | Returns: Current X and Y position offset from LayoutData. |
| `void SetSize(FVector2D InSize)` | Sets the explicit Width and Height of the widget (used when anchors are not stretched). *InSize*: Desired Width (X) and Height (Y) in pixels. |
| `FVector2D GetSize() const` | Returns: Explicit Width (X) and Height (Y) stored in LayoutData. |
| `void SetAnchors(FAnchors InAnchors)` | Sets normalized parent-relative anchor points. *InAnchors*: Minimum and Maximum anchor ratios [0..1]. |
| `void SetAlignment(FVector2D InAlignment)` | Sets the local pivot point around which the widget is positioned. *InAlignment*: Normalized pivot (0,0 = Top-Left, 0.5,0.5 = Center, 1,1 = Bottom-Right). |
| `void SetAutoSize(bool bInAutoSize)` | Enables or disables automatic sizing based on child content. *bInAutoSize*: True to auto-size, false to use explicit size. |
| `void SetZOrder(int32 InZOrder)` | Sets rendering layer priority within the parent CanvasPanel. *InZOrder*: Layer index (higher values render on top). |

#### Widget

Base polymorphic class for all UI visual elements (equivalent to Unreal's UWidget). Stores shared properties including visibility, render transforms, opacity, interaction state, and cursor override.

| Deklaracja | Opis |
| --- | --- |
| `PanelSlot* Slot = nullptr` | Slot connecting this widget to its parent Panel (nullptr if root widget). |
| `Visibility VisibilityState = Visibility::Visible` | Current visibility and hit-testing mode. |
| `FWidgetTransform RenderTransform` | Visual 2D transformation (translation, scale, shear, angle). |
| `FVector2D RenderTransformPivot{ 0.5f, 0.5f }` | Stored normalized transform pivot [0..1] (default: center 0.5, 0.5; not currently used by Slate). |
| `float RenderOpacity = 1.0f` | Overall alpha multiplier [0.0 .. 1.0] applied during rendering. |
| `bool bIsEnabled = true` | Controls whether the user can interact with this widget. |
| `NwxMouseCursor::Type Cursor = NwxMouseCursor::Default` | Mouse cursor shape shown when hovering over this widget. |
| `std::string ToolTipText` | Text shown after the mouse rests on this widget. |
| `float FrameThickness = 0.0f` | Line drawn along the edges of any widget. Zero hides it. |
| `FLinearColor FrameColor{0.85f, 0.88f, 0.94f, 1.0f}` |  |
| `bool bIsHovered = false, bIsPressed = false, bHasKeyboardFocus = false` | Interaction state maintained by FSlateApplication and used while painting. |
| `FMulticastDelegate* FindEvent(EHudEventSlot)` | Delegate for a serialized event slot, or null when the widget has no such event. |
| `BppValue EventValue(EHudEventSlot) const` | Current value passed to a bound function that asks for one more parameter. |
| `bool Broadcast(EHudEventSlot slot)` |  |
| `ArrangedPanel* AsArrangedPanel()` |  |
| `FVector2D ComputeDesiredSize() const` | Size requested from an automatic slot. |
| `bool IsInteractive() const` | Widgets that react to the mouse. Others let clicks pass to whatever lies below them. |
| `FReply OnMouseButtonDown(const FPointerEvent&)` |  |
| `FReply OnMouseButtonUp(const FPointerEvent&)` |  |
| `FReply OnMouseMove(const FPointerEvent&)` |  |
| `FReply OnMouseWheel(const FPointerEvent&)` |  |
| `void OnMouseEnter()` |  |
| `void OnMouseLeave()` |  |
| `FReply OnKeyDown(const FKeyEvent&)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `void OnFocusChanged(bool)` |  |
| `bool GetTextEdit(FTextEditTarget&)` |  |
| `void OnTextEdited()` |  |
| `void OnTextCommit(ETextCommit)` |  |
| `size_t TextPositionAt(const FPointerEvent&) const` | Byte offset below a window position. |
| `int PopupItemCount() const` | Number of rows in the open popup, or 0 when it is closed. |
| `std::string PopupItem(int) const` |  |
| `const std::vector<std::string>* PopupIcons() const` | Icons by row, or null. Rows without an icon keep the text aligned. |
| `bool PopupItemEnabled(int) const` |  |
| `int PopupSelectedItem() const` |  |
| `float PopupItemHeight() const` |  |
| `float PopupMaxHeight() const` |  |
| `void PopupSelect(int)` |  |
| `void PopupClose()` |  |
| `int PopupHighlight = -1` |  |
| `float PopupScroll = 0.0f` |  |
| `bool OnDragDetected(FDragDropOperation&)` |  |
| `bool OnDragOver(const FDragDropOperation&, const FPointerEvent&)` | Return true to accept the item at this place. |
| `void OnDragLeave()` |  |
| `bool OnDrop(const FDragDropOperation&, const FPointerEvent&)` |  |
| `void SetVisibility(Visibility InVisibility)` | Updates the rendering and hit-testing visibility mode of this widget. *InVisibility*: New visibility state. |
| `Visibility GetVisibility() const` | Returns: Current visibility state of the widget. |
| `void SetRenderOpacity(float InOpacity)` | Sets the rendering opacity multiplier. *InOpacity*: Opacity factor (0.0f = fully transparent, 1.0f = fully opaque). |
| `void SetIsEnabled(bool bInIsEnabled)` | Enables or disables user interaction for this widget. *bInIsEnabled*: True to allow interaction, false to disable. |
| `bool IsVisible() const` | Checks if the widget is currently visible on screen. Returns: true if VisibilityState is Visible, HitTestInvisible, or SelfHitTestInvisible. |

#### Panel

`class Panel : public Widget`

Base container widget capable of holding and managing multiple child widgets via PanelSlots. Owns its allocated PanelSlots and destroys attached child widgets when cleared or destroyed.

| Deklaracja | Opis |
| --- | --- |
| `Panel(const Panel& other)` | Copy presentation state only. The viewport reconnects cloned children. |
| `Panel& operator=(const Panel&)=delete` |  |
| `TArray<PanelSlot*> Slots` | Array of active child slots managed by this panel. |
| `bool bOwnsChildren = true` |  |
| `bool CanAddChild(const Widget* Content) const` |  |
| `PanelSlot* AttachChild(Widget* Content, PanelSlot* Slot)` |  |
| `void SetOwnsChildren(bool bOwns)` | Selects whether this panel deletes attached children when cleared. |
| `PanelSlot* AddChild(Widget* Content)` | Attaches a child widget to this panel using a generic PanelSlot. *Content*: Pointer to the heap-allocated child widget to attach. Returns: Pointer to the newly created PanelSlot, or nullptr if Content is null. |
| `bool RemoveChild(Widget* Content)` | Detaches a specific child widget from this panel and deletes its slot. @note Does NOT delete the Content widget itself, allowing it to be reparented elsewhere. *Content*: Pointer to the child widget to detach. Returns: true if the child was found and removed, false otherwise. |
| `void ClearChildren()` | Destroys all child widgets and frees all PanelSlots owned by this panel. |
| `int32 GetChildrenCount() const` | Returns the number of child widgets currently attached to this panel. Returns: Total child count. |
| `Widget* GetChildAt(int32 Index) const` | Retrieves a pointer to the child widget at the specified index. *Index*: Zero-based slot index. Returns: Pointer to the Widget, or nullptr if Index is out of bounds. |

#### CanvasPanel

`class CanvasPanel : public Panel`

Free-form layout container allowing arbitrary anchoring, coordinate placement, and Z-ordering of children.

| Deklaracja | Opis |
| --- | --- |
| `CanvasPanelSlot* AddChildToCanvas(Widget* Content)` | Attaches a child widget wrapped in a CanvasPanelSlot for anchor-based layout. *Content*: Pointer to the child widget to add. Returns: Pointer to the CanvasPanelSlot for configuring anchors, position, and size. |
| `PanelSlot* AddChild(Widget* Content)` | Overrides base AddChild to ensure CanvasPanel always creates a CanvasPanelSlot. *Content*: Pointer to the child widget to add. Returns: Pointer to the created PanelSlot (backed by CanvasPanelSlot). |

#### ContentWidget

`class ContentWidget : public Panel`

Specialized panel restricted to holding at most one single child widget (e.g., a Button holding a TextBlock).

| Deklaracja | Opis |
| --- | --- |
| `Widget* GetContent() const` | Retrieves the single child widget contained inside this widget. Returns: Pointer to the child Widget, or nullptr if empty. |
| `PanelSlot* SetContent(Widget* Content)` | Replaces any existing child content with a new child widget. @note Destroys previous child widget if one was present. *Content*: Pointer to the new child widget. Returns: Pointer to the newly created PanelSlot. |

#### GridSlot

`class GridSlot : public PanelSlot`

Slot for positioning a child widget in a GridPanel cell. Input: zero-based Row/Column indices, RowSpan/ColumnSpan counts, Padding, Horizontal/Vertical alignment, Nudge offset and DesiredSize for non-Fill alignment.

| Deklaracja | Opis |
| --- | --- |
| `FMargin Padding` |  |
| `EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill` |  |
| `EVerticalAlignment VerticalAlignment = EVerticalAlignment::VAlign_Fill` |  |
| `int32 Row = 0` |  |
| `int32 RowSpan = 1` |  |
| `int32 Column = 0` |  |
| `int32 ColumnSpan = 1` |  |
| `int32 Layer = 0` |  |
| `FVector2D Nudge{0.0f, 0.0f}` |  |
| `FVector2D DesiredSize{100.0f, 32.0f}` |  |
| `void SetRow(int32 InRow)` | Sets the zero-based row index of this slot. |
| `void SetRowSpan(int32 InRowSpan)` | Sets how many rows this slot spans (clamped to >= 1). |
| `void SetColumn(int32 InColumn)` | Sets the zero-based column index of this slot. |
| `void SetColumnSpan(int32 InColumnSpan)` | Sets how many columns this slot spans (clamped to >= 1). |
| `void SetPadding(FMargin InPadding)` | Sets the inner margin around the child inside the grid cell. |
| `void SetHorizontalAlignment(EHorizontalAlignment InAlignment)` | Sets horizontal alignment within the allocated grid cell. |
| `void SetVerticalAlignment(EVerticalAlignment InAlignment)` | Sets vertical alignment within the allocated grid cell. |

#### GridPanel

`class GridPanel : public Panel`

Panel that arranges child widgets in a 2D table of rows and columns. Input: child widgets attached via AddChildToGrid(), plus optional proportional ColumnFill and RowFill weights.

| Deklaracja | Opis |
| --- | --- |
| `TArray<float> ColumnFill` |  |
| `TArray<float> RowFill` |  |
| `FLinearColor BackgroundColor{0.12f, 0.16f, 0.21f, 0.72f}` |  |
| `GridSlot* AddChild(Widget* Content)` | Attaches a child widget at row 0, column 0 and returns its GridSlot. |
| `GridSlot* AddChildToGrid(Widget* Content, int32 InRow = 0, int32 InColumn = 0)` | Attaches a child widget to the specified grid cell. *Content*: Non-owning pointer to the child widget. *InRow*: Zero-based row index. *InColumn*: Zero-based column index. Returns: Created GridSlot, or nullptr if attachment fails. |
| `void SetColumnFill(int32 ColumnIndex, float Coefficient)` | Sets the proportional fill coefficient for a column. *ColumnIndex*: Zero-based column index. *Coefficient*: Fill weight (values > 0 share width proportionally). |
| `void SetRowFill(int32 RowIndex, float Coefficient)` | Sets the proportional fill coefficient for a row. *RowIndex*: Zero-based row index. *Coefficient*: Fill weight (values > 0 share height proportionally). |
| `FVector2D ComputeDesiredSize() const` |  |

#### HorizontalBoxSlot

`class HorizontalBoxSlot : public PanelSlot`

Slot controlling how a child is packed horizontally inside a HorizontalBox. Input: Padding, Size rule (Automatic or Fill weight), Horizontal/Vertical alignment, and DesiredSize used when SizeRule is Automatic or alignment is not Fill.

| Deklaracja | Opis |
| --- | --- |
| `FMargin Padding` |  |
| `FSlateChildSize Size{ESlateSizeRule::Automatic, 1.0f}` |  |
| `EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill` |  |
| `EVerticalAlignment VerticalAlignment = EVerticalAlignment::VAlign_Fill` |  |
| `FVector2D DesiredSize{100.0f, 32.0f}` |  |
| `void SetPadding(FMargin InPadding)` | Sets the margin around the child widget inside this box slot. |
| `void SetSize(FSlateChildSize InSize)` | Sets the sizing rule (Automatic or proportional Fill). |
| `void SetHorizontalAlignment(EHorizontalAlignment InAlignment)` | Sets the horizontal alignment of the child within its allocated slot width. |
| `void SetVerticalAlignment(EVerticalAlignment InAlignment)` | Sets the vertical alignment of the child within the box height. |

#### HorizontalBox

`class HorizontalBox : public Panel`

Panel that arranges child widgets sequentially from left to right. Input: child widgets added via AddChildToHorizontalBox() or AddChild(). Automatic slots reserve their DesiredSize + Padding first; Fill slots divide the remaining horizontal space proportionally.

| Deklaracja | Opis |
| --- | --- |
| `HorizontalBoxSlot* AddChild(Widget* Content)` | Attaches a child widget and returns its HorizontalBoxSlot. |
| `HorizontalBoxSlot* AddChildToHorizontalBox(Widget* Content)` | Attaches a child widget to the end of the horizontal box. *Content*: Non-owning pointer to the child widget. Returns: Created HorizontalBoxSlot, or nullptr if attachment fails. |
| `FLinearColor BackgroundColor{0.12f, 0.16f, 0.21f, 0.72f}` |  |
| `const HorizontalBoxSlot* GetHorizontalBoxSlotAt(int32 Index) const` | Returns a typed HorizontalBoxSlot at the given child index. *Index*: Zero-based index of the slot. Returns: Pointer to HorizontalBoxSlot, or nullptr if Index is out of range. |
| `FVector2D ComputeDesiredSize() const` |  |

#### ScrollBoxSlot

`class ScrollBoxSlot : public PanelSlot`

Slot for a child widget placed inside a ScrollBox. Input: Padding and Horizontal/Vertical alignment within the scrollable area.

| Deklaracja | Opis |
| --- | --- |
| `FVector2D DesiredSize{0.0f, 0.0f}` | Positive components replace the measured size of the child. |
| `FMargin Padding` |  |
| `EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill` |  |
| `EVerticalAlignment VerticalAlignment = EVerticalAlignment::VAlign_Fill` |  |
| `void SetPadding(FMargin InPadding)` | Sets the padding around the child inside the scroll list. |
| `void SetHorizontalAlignment(EHorizontalAlignment InAlignment)` | Sets the horizontal alignment of the child inside the scroll box. |
| `void SetVerticalAlignment(EVerticalAlignment InAlignment)` | Sets the vertical alignment of the child inside the scroll box. |

#### ScrollBox

`class ScrollBox : public Panel`

Scrollable container widget supporting vertical or horizontal scrolling. Input: child widgets, Orientation, ScrollOffset and FScrollBoxStyle. Stores scroll state and child slots for the rendering and input backend.

| Deklaracja | Opis |
| --- | --- |
| `FScrollBoxStyle WidgetStyle` |  |
| `EOrientation Orientation = EOrientation::Orient_Vertical` |  |
| `Visibility ScrollBarVisibility = Visibility::Visible` |  |
| `FVector2D ScrollbarThickness{8.0f, 8.0f}` |  |
| `FMargin ScrollbarPadding{2.0f}` |  |
| `bool bAlwaysShowScrollbar = false` |  |
| `bool bAnimateWheelScrolling = false` |  |
| `float WheelScrollMultiplier = 1.0f` |  |
| `FLinearColor BackgroundColor{0.12f, 0.16f, 0.21f, 0.72f}` |  |
| `float ScrollOffset = 0.0f` |  |
| `ScrollBoxSlot* AddChild(Widget* Content)` | Attaches a child widget to the scrollable container. |
| `void SetScrollOffset(float NewScrollOffset)` | Sets the current scroll offset in layout units (clamped to >= 0). *NewScrollOffset*: Target scroll offset from the beginning. |
| `float GetScrollOffset() const` | Returns the current scroll offset. |
| `void ScrollToStart()` | Resets the scroll offset to the start (0.0f). |
| `void ScrollToEnd(float ContentExtent = 0.0f)` | Scrolls to the end of the content. *ContentExtent*: Total scrollable content length minus viewport length. |
| `FMulticastDelegate OnUserScrolled` |  |
| `mutable float ContentExtent = 0.0f, ViewExtent = 0.0f` | Extents written by the layout pass: full content and visible part along the scroll axis. |
| `float MaxScrollOffset() const` |  |
| `void ScrollWidgetIntoView(const Widget* widget)` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` | Stack children along the scroll axis. Fills one rectangle per child. |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `FReply OnMouseWheel(const FPointerEvent& event)` |  |

#### CheckBox

`class CheckBox : public ContentWidget`

Interactive toggle widget with Checked, Unchecked and Undetermined states. Input: FCheckBoxStyle, initial ECheckBoxState, optional single child content (such as a label TextBlock), and OnCheckStateChanged callbacks.

| Deklaracja | Opis |
| --- | --- |
| `FCheckBoxStyle WidgetStyle` |  |
| `ECheckBoxState CheckedState = ECheckBoxState::Unchecked` |  |
| `EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill` |  |
| `FMargin Padding{2.0f}` |  |
| `FLinearColor ForegroundColor` |  |
| `FOnCheckStateChanged OnCheckStateChanged` |  |
| `bool IsChecked() const` | Returns true if CheckedState is ECheckBoxState::Checked. |
| `ECheckBoxState GetCheckedState() const` | Returns the current ECheckBoxState. |
| `void SetCheckedState(ECheckBoxState InCheckedState)` | Sets the current check state without broadcasting the event. *InCheckedState*: New check state. |
| `void ToggleCheckedState()` | Toggles between Checked and Unchecked and broadcasts OnCheckStateChanged. |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot slot) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseButtonUp(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |

#### ComboBoxString

`class ComboBoxString : public Panel`

Dropdown selection list storing string options (equivalent to UComboBoxString). Input: list of string options, currently selected option, style settings, and OnSelectionChanged / OnOpening delegates.

| Deklaracja | Opis |
| --- | --- |
| `FComboBoxStyle WidgetStyle` |  |
| `FMargin ContentPadding{8.0f, 2.0f, 4.0f, 2.0f}` |  |
| `float MaxListHeight = 450.0f` |  |
| `bool bHasDownArrow = true` |  |
| `bool bEnableGamepadNavigationMode = true` |  |
| `bool bIsOpen = false` |  |
| `float FontSize = 12.0f` |  |
| `std::string Placeholder = "Select..."` |  |
| `std::vector<std::string> OptionIcons` | Icon of each option, by file name in Engine/assets/icons. |
| `FLinearColor ForegroundColor{0.0f, 0.0f, 0.0f, 1.0f}` |  |
| `FOnSelectionChangedEvent OnSelectionChanged` |  |
| `FOnOpeningEvent OnOpening` |  |
| `void AddOption(const std::string& Option)` | Appends a string option to the dropdown list. *Option*: Text of the option to add. |
| `bool RemoveOption(const std::string& Option)` | Removes the first matching string option from the list. *Option*: Text of the option to remove. Returns: True if the option was found and removed. |
| `int32 FindOptionIndex(const std::string& Option) const` | Finds the zero-based index of a string option. *Option*: Text to search for. Returns: Index of the option, or -1 if not found. |
| `std::string GetOptionAtIndex(int32 Index) const` | Returns the option string at the given index. *Index*: Zero-based index. Returns: Option string, or empty string if Index is invalid. |
| `void ClearOptions()` | Removes all options and resets the current selection. |
| `void ClearSelection()` | Clears the active selection without removing options. |
| `bool SetSelectedOption(const std::string& Option)` | Selects an option by its string value and broadcasts OnSelectionChanged. *Option*: String value to select; must exist in Options. Returns: True if the option exists and was selected. |
| `void SetSelectedIndex(int32 Index)` | Selects an option by its zero-based index and broadcasts OnSelectionChanged. *Index*: Zero-based option index, or -1 to clear selection. |
| `std::string GetSelectedOption() const` | Returns the currently selected option string, or empty string if none. |
| `int32 GetSelectedIndex() const` | Returns the zero-based index of the selected option, or -1 if none. |
| `int32 GetOptionCount() const` | Returns the total number of options in the list. |
| `void Open()` | Opens the dropdown list without changing the selection. |
| `void Close()` | Closes the dropdown list. |
| `bool Toggle()` | Toggles the dropdown list and returns its new state. |
| `bool IsOpen() const` | Returns whether the dropdown list is currently open. |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot slot) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseWheel(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `int PopupItemCount() const` |  |
| `std::string PopupItem(int index) const` |  |
| `const std::vector<std::string>* PopupIcons() const` |  |
| `int PopupSelectedItem() const` |  |
| `float PopupItemHeight() const` |  |
| `float PopupMaxHeight() const` |  |
| `void PopupSelect(int index)` |  |
| `void PopupClose()` |  |

#### EditableTextBox

`class EditableTextBox : public Widget`

Single-line text input box allowing the user to type and edit text. Input: initial Text, HintText placeholder, FEditableTextBoxStyle, read-only/password flags, and OnTextChanged / OnTextCommitted delegates.

| Deklaracja | Opis |
| --- | --- |
| `std::string Text` |  |
| `std::string HintText` |  |
| `FEditableTextBoxStyle WidgetStyle` |  |
| `bool bIsReadOnly = false` |  |
| `bool bIsPassword = false` |  |
| `float MinimumDesiredWidth = 0.0f` |  |
| `FMargin Padding{8.0f, 2.0f, 8.0f, 2.0f}` |  |
| `FLinearColor ForegroundColor{0.0f, 0.0f, 0.0f, 1.0f}` |  |
| `FLinearColor BackgroundColor` |  |
| `std::string Icon` | Icon before the text, by file name in Engine/assets/icons. |
| `float TextLeft() const` | Distance from the left edge to the text. |
| `static float IconExtent = 16.0f` |  |
| `FOnTextChangedEvent OnTextChanged` |  |
| `FOnTextCommittedEvent OnTextCommitted` |  |
| `const std::string& GetText() const` | Returns the current text stored in the text box. |
| `void SetText(const std::string& InText)` | Updates the text and broadcasts OnTextChanged if the value changed. *InText*: New text string. |
| `void SetHintText(const std::string& InHintText)` | Sets the placeholder text shown when Text is empty. |
| `void SetIsReadOnly(bool bInIsReadOnly)` | Sets whether the user is prevented from editing the text. |
| `void SetIsPassword(bool bInIsPassword)` | Sets whether characters should be masked as a password. |
| `void CommitText()` | Triggers the OnTextCommitted delegate. |
| `FTextCursor TextCursor` |  |
| `float TextScroll = 0.0f` | Horizontal scroll that keeps the caret visible. |
| `int32_t MaxLength = 0` |  |
| `bool bSelectAllOnFocus = false` |  |
| `bool bClearOnEscape = false` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot slot) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `void OnFocusChanged(bool focused)` |  |
| `bool GetTextEdit(FTextEditTarget& target)` |  |
| `void OnTextEdited()` |  |
| `void OnTextCommit(ETextCommit)` |  |
| `size_t TextPositionAt(const FPointerEvent& event) const` |  |
| `std::string DisplayText() const` | Text as painted: bullets for a password. |
| `FSlateFontInfo TextFont() const` |  |

#### Slider

`class Slider : public Widget`

Interactive slider allowing selection of a float value between MinValue and MaxValue. Input: Value, MinValue, MaxValue, StepSize, Orientation, FSliderStyle and OnValueChanged.

| Deklaracja | Opis |
| --- | --- |
| `float Value = 0.0f` |  |
| `float MinValue = 0.0f` |  |
| `float MaxValue = 1.0f` |  |
| `float StepSize = 0.01f` |  |
| `EOrientation Orientation = EOrientation::Orient_Horizontal` |  |
| `FSliderStyle WidgetStyle` |  |
| `FLinearColor SliderBarColor` |  |
| `FLinearColor SliderHandleColor` |  |
| `bool bIndentHandle = true` |  |
| `bool bLocked = false` |  |
| `bool bMouseUsesStep = false` |  |
| `FOnFloatValueChangedEvent OnValueChanged` |  |
| `float GetValue() const` | Returns the current clamped slider value. |
| `void SetValue(float InValue)` | Sets the slider value (clamped to [MinValue, MaxValue]) and broadcasts OnValueChanged. *InValue*: Requested value. |
| `float GetNormalizedValue() const` | Returns the current value normalized to the [0, 1] range. |
| `void SetMinAndMaxValues(float InMinValue, float InMaxValue)` | Sets the minimum and maximum bounds and re-clamps the current Value. *InMinValue*: New minimum bound. *InMaxValue*: New maximum bound. |
| `void SetLocked(bool bInLocked)` | Locks or unlocks user interaction with the slider handle. |
| `void SetStepSize(float InStepSize)` | Sets the step increment used when stepping the slider. |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot slot) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `FReply OnMouseWheel(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `bool IsInteractive() const` |  |

#### ProgressBar

`class ProgressBar : public Widget`

Visual indicator displaying completion progress in the [0, 1] range. Input: Percent (0.0 = 0%, 1.0 = 100%), FProgressBarStyle, FillColorAndOpacity and marquee animation flag.

| Deklaracja | Opis |
| --- | --- |
| `FProgressBarStyle WidgetStyle` |  |
| `float Percent = 0.0f` |  |
| `FLinearColor FillColorAndOpacity{0.0f, 0.5f, 1.0f, 1.0f}` |  |
| `bool bIsMarquee = false` |  |
| `FVector2D BorderPadding{0.0f, 0.0f}` |  |
| `void SetPercent(float InPercent)` | Sets the current progress percentage, clamped to [0, 1]. *InPercent*: Progress ratio where 0.0 is empty and 1.0 is full. |
| `float GetPercent() const` | Returns the current progress percentage in [0, 1]. |
| `void SetIsMarquee(bool bInIsMarquee)` | Enables or disables continuous marquee mode. |
| `void SetFillColorAndOpacity(FLinearColor InColor)` | Sets the fill color and opacity multiplier. |
| `FVector2D ComputeDesiredSize() const` |  |

#### Button

`class Button : public ContentWidget`

Clickable single-content UI control supporting state brushes, color tinting, and multicast interaction delegates.

| Deklaracja | Opis |
| --- | --- |
| `FButtonStyle WidgetStyle` | Visual brushes, padding, and sounds for Normal, Hovered, Pressed, and Disabled states. |
| `FLinearColor ColorAndOpacity{ 1.0f, 1.0f, 1.0f, 1.0f }` | Color tint multiplied into inner child content (e.g., label text or icon). |
| `FLinearColor BackgroundColor{ 1.0f, 1.0f, 1.0f, 1.0f }` | Color tint multiplied into the button's background brush. |
| `EButtonClickMethod::Type ClickMethod = EButtonClickMethod::DownAndUp` | Input behavior rule determining when OnClicked fires. |
| `FOnButtonClickedEvent OnClicked` | Broadcast when a valid click action completes. |
| `FOnButtonPressedEvent OnPressed` | Broadcast immediately when mouse button is pressed over the button. |
| `FOnButtonReleasedEvent OnReleased` | Broadcast when mouse button is released. |
| `FOnButtonHoverEvent OnHovered` | Broadcast when mouse cursor enters the button's bounding area. |
| `FOnButtonHoverEvent OnUnhovered` | Broadcast when mouse cursor leaves the button's bounding area. |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseButtonUp(const FPointerEvent& event)` |  |
| `void OnMouseEnter()` |  |
| `void OnMouseLeave()` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `bool IsInteractive() const` |  |
| `bool bIsFocusable = true` |  |
| `float CornerRadius = 4.0f` |  |
| `bool bFlat = false` | No background until the mouse is over the button. Used by menus and toolbars. |
| `FMargin ContentPadding{8.0f, 4.0f, 8.0f, 4.0f}` |  |
| `EHorizontalAlignment ContentHorizontal = EHorizontalAlignment::HAlign_Center` |  |
| `EVerticalAlignment ContentVertical = EVerticalAlignment::VAlign_Center` |  |
| `std::string Icon` | Icon before the content, by file name in Engine/assets/icons. ColorAndOpacity is its color. |
| `float IconSize = 16.0f` |  |
| `void SetIcon(const std::string& name)` |  |
| `void ContentRects(FVector2D size, FVector2D desired, FRect& icon, FRect& content) const` | Places of the icon and of the child in a button of the given size. |

#### TextBlock

`class TextBlock : public Widget`

Lightweight leaf widget used for rendering formatted UTF-8 text strings on screen.

| Deklaracja | Opis |
| --- | --- |
| `std::string Text` | Displayed text string. |
| `FLinearColor ColorAndOpacity{ 1.0f, 1.0f, 1.0f, 1.0f }` | Text rendering color and alpha. |
| `FSlateFontInfo Font` | Font information (font file, typeface, size, spacing, outline). |
| `FVector2D ShadowOffset{ 0.0f, 0.0f }` | Drop shadow offset in pixels. |
| `FLinearColor ShadowColorAndOpacity{ 0.0f, 0.0f, 0.0f, 0.0f }` | Drop shadow color and opacity. |
| `void SetText(const std::string& InText)` | Updates the displayed text string. *InText*: New UTF-8 string to display. |
| `const std::string& GetText() const` | Returns: Constant reference to the current text string. |
| `void SetFont(const FSlateFontInfo& InFontInfo)` | Updates the font information (size, path, outline, etc.). |
| `bool bAutoWrapText = false` | Wraps at the slot width when enabled. |
| `bool bEllipsis = false` | One line that ends with dots when it is wider than its place. |
| `int32_t Justification = 0` | 0 left, 1 center, 2 right. |
| `float LineHeightPercentage = 1.0f` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### Image

`class Image : public Widget`

Leaf widget used for displaying 2D textures, icons, or tinted solid-color brushes.

| Deklaracja | Opis |
| --- | --- |
| `FSlateBrush Brush` | Appearance definition including texture path and default size. |
| `FLinearColor ColorAndOpacity{ 1.0f, 1.0f, 1.0f, 1.0f }` | Multiplicative color and opacity tint applied over the brush. |
| `void SetBrush(const FSlateBrush& InBrush)` | Assigns a new SlateBrush to this image widget. *InBrush*: Brush configuration containing resource name, size, and tint. |
| `FVector2D ComputeDesiredSize() const` |  |
| `float CornerRadius = 0.0f` | Corner rounding of a solid color image. |
| `std::string Icon` | Name of a picture in Engine/assets/icons, for example "save". It replaces the brush. ColorAndOpacity is its color and the size of the widget its size. |
| `void SetIcon(const std::string& name)` |  |

#### HudDraw

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Slate::SLayer*> slateLayers` |  |
| `std::vector<std::unique_ptr<Widget>> allWidgets` | Complete owner storage for all UI nodes. |
| `std::vector<Widget*> rootWidgets` | Non-owning pointers to top-level root widgets. |
| `std::vector<uint32_t> widgetIds` |  |
| `FRect gameArea` | Place of the pages of the running game. |
| `HudDraw& operator=(HudDraw&& other) noexcept` |  |

#### Border

`class Border : public ContentWidget`

A single-child panel with a tinted background and padded content.

| Deklaracja | Opis |
| --- | --- |
| `FSlateBrush Brush{}` |  |
| `FLinearColor BrushColor{},ContentColorAndOpacity{}` |  |
| `FMargin Padding{}` |  |
| `EHorizontalAlignment HorizontalAlignment=EHorizontalAlignment::HAlign_Fill` |  |
| `FVector2D DesiredSizeScale{1,1}` |  |
| `bool bShowEffectWhenDisable=true` |  |
| `void SetBrushColor(FLinearColor InBrushColor)` | Change the background tint without changing the child color. |
| `void SetPadding(FMargin InPadding)` |  |
| `PanelSlot* AddChild(Widget* child)` |  |
| `FRect ContentRect(FVector2D size,FVector2D desired) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `bool IsInteractive() const` | A visible background keeps the mouse away from everything behind it. Use HitTestInvisible to let clicks through. |
| `float CornerRadius=0.f` |  |
| `float OutlineThickness=0.f` |  |
| `FLinearColor OutlineColor{.33f,.38f,.46f,1.f}` |  |

#### WidgetSwitcher

`class WidgetSwitcher : public CanvasPanel`

A canvas whose active child is the only visible page.

| Deklaracja | Opis |
| --- | --- |
| `int32_t ActiveWidgetIndex=0` |  |
| `Widget* GetActiveWidget() const` |  |
| `bool SetActiveWidgetIndex(int32_t index)` |  |
| `bool SetActiveWidget(Widget* target)` |  |

#### InvalidationBox

`class InvalidationBox : public CanvasPanel`

Cache child layout until geometry or widget properties change.

| Deklaracja | Opis |
| --- | --- |
| `bool CanCache=true` |  |
| `uint64_t Generation=0` |  |
| `std::shared_ptr<void> LayoutCache` |  |
| `void InvalidateCache()` |  |

#### RetainerBox

`class RetainerBox : public CanvasPanel`

Flatten child drawing into a reusable RGBA image at a chosen frame interval.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t PhaseCount=3` |  |
| `uint64_t LastFrame=UINT64_MAX` |  |
| `uint32_t TextureId=UINT32_MAX,Width=0,Height=0` |  |
| `std::vector<uint32_t> Pixels` |  |
| `void RequestRender()` |  |
| `bool NeedsRender(uint64_t frame) const` |  |

#### WidgetTree

Non-owning index of the widgets owned by a UserWidget.

| Deklaracja | Opis |
| --- | --- |
| `Widget* RootWidget=nullptr` |  |
| `TArray<Widget*> AllWidgets` |  |

#### UserWidget

`class UserWidget : public CanvasPanel`

Base class of every interface page, as in Unreal. A tab of HudEditor is a class deriving from this one: written in C++, or created while hud.hud is loaded. BPP::CreateWidget<T>() builds the widgets of the class from memory and calls NativeOnInitialized().

| Deklaracja | Opis |
| --- | --- |
| `BPP::WidgetTree* WidgetTree=&tree` |  |
| `HudDraw Content` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FLinearColor ColorAndOpacity{}` |  |
| `FSlateColor ForegroundColor{}` |  |
| `FMargin Padding{}` |  |
| `int32_t ZOrder=0` |  |
| `bool bToolPage=false` | Page of a tool. It uses the whole window while a game runs in a part of it. |
| `void RebuildTree()` |  |
| `Slate::SLayer* AddToViewport(int32_t z_order=0)` | Compile the Slate hierarchy on first attachment and sort it by layer. |
| `Slate::SLayer* AddToViewport(Viewport& target,int32_t z_order=0)` |  |
| `void RemoveFromParent()` |  |
| `bool IsInViewport() const` |  |
| `const BppClass* GetClass() const` | Class of this object. Set by CreateWidget(), null for a plain container. |
| `std::string GetClassName() const` |  |
| `bool IsA(const std::string& className) const` |  |
| `Widget* GetWidgetFromName(const std::string& name) const` | Widget with the name given in HudEditor, or null. |
| `template<class T> T* GetWidget(const std::string& name) const` |  |
| `const BppClass* Class=nullptr` |  |
| `std::vector<std::string> WidgetNames` | Names of the widgets in Content, in the same order. Empty names are allowed. |
| `std::vector<std::string> MissingWidgets` | Members marked with BindWidget that the layout does not contain. They are null, so do not show such a page. |
| `void NativeOnInitialized()` | Once, after all widgets exist and BindWidget members are set. |
| `void NativeConstruct()` | Every time the widget becomes part of a viewport. |
| `void NativeTick(float)` | Every frame while it is in a viewport. |
| `void NativeDestruct()` |  |
| `Slate::SLayer* GetViewportInstance() const` |  |

#### Viewport

Ordered display list. Source widgets own their live instances.

| Deklaracja | Opis |
| --- | --- |
| `static Viewport& Get()` |  |
| `void Clear()` |  |
| `HudDraw& Draw()` |  |
| `size_t Num() const` |  |
| `void SetGameArea(FRect area)` | Pages added from now on belong to the game and fill this area. An empty area ends it. |
| `void ClearGame()` | Remove every page of the game that is still visible. |
| `void Tick(float seconds)` | Construct new widgets and tick all of them. Widgets may be added or removed meanwhile. |
| `Button* HitTest(FVector2D point,FVector2D size,uint32_t first=0,uint32_t last=UINT32_MAX) const` | Resolve buttons from front to back, including active switcher pages. |
| `void Invalidate()` |  |
| `uint64_t Revision=0` |  |

**`PWidget/Widgets.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `FVector2D MeasureChild(const Widget* child)` | Size of a child including an explicit slot size. Collapsed children need no space. |
| `FRect AlignInCell(FRect cell, const FMargin& padding, EHorizontalAlignment horizontal, EVerticalAlignment vertical, FVector2D desired)` | Place a child of the given size inside a cell. |
| `enum EStretch { None, Fill, ScaleToFit, ScaleToFitX, ScaleToFitY, ScaleToFill, UserSpecified }` |  |
| `FLinearColor HsvToRgb(float hue, float saturation, float value, float alpha = 1.0f)` |  |
| `void RgbToHsv(const FLinearColor& color, float& hue, float& saturation, float& value)` |  |
| `bool ParseColor(const std::string& text, FLinearColor& out)` | Read "#RRGGBB", "#RRGGBBAA" or four numbers separated by spaces. |
| `std::string FormatColor(const FLinearColor& color)` |  |

#### BoxSlot

`class BoxSlot : public PanelSlot`

Slot shared by every arranged container. Unused fields are ignored by the parent.

| Deklaracja | Opis |
| --- | --- |
| `FMargin Padding` |  |
| `FSlateChildSize Size{ESlateSizeRule::Automatic, 1.0f}` |  |
| `EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill` |  |
| `EVerticalAlignment VerticalAlignment = EVerticalAlignment::VAlign_Fill` |  |
| `FVector2D DesiredSize{0.0f, 0.0f}` | Positive components replace the measured size. |
| `int32_t Row = 0, Column = 0, RowSpan = 1, ColumnSpan = 1, Layer = 0` |  |
| `BoxSlot& SetPadding(FMargin value)` |  |
| `BoxSlot& SetHorizontalAlignment(EHorizontalAlignment value)` |  |
| `BoxSlot& SetVerticalAlignment(EVerticalAlignment value)` |  |
| `BoxSlot& SetFill(float weight = 1.0f)` |  |
| `BoxSlot& SetAuto()` |  |
| `BoxSlot& SetCell(int32_t row, int32_t column)` |  |

#### ArrangedPanel

`class ArrangedPanel : public Panel`

Base of containers that compute all child rectangles in one pass.

| Deklaracja | Opis |
| --- | --- |
| `BoxSlot* AddChild(Widget* child)` |  |
| `ArrangedPanel* AsArrangedPanel()` |  |
| `BoxSlot* SlotAt(int32_t index) const` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const = 0` | One local rectangle per child, in child order. |
| `int32_t MaxChildren() const` |  |
| `bool IsChildShown(int32_t) const` | False for children that exist but are not shown, such as inactive tabs. |
| `bool ClipsChildren() const` |  |
| `FVector2D ContentScale(FVector2D) const` | Visual scale applied to children after layout. |
| `FRect ChildRect(FVector2D size, const PanelSlot* slot) const` |  |

#### VerticalBox

`class VerticalBox : public ArrangedPanel`

| Deklaracja | Opis |
| --- | --- |
| `BoxSlot* AddChildToVerticalBox(Widget* child)` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### Overlay

`class Overlay : public ArrangedPanel`

| Deklaracja | Opis |
| --- | --- |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### SizeBox

`class SizeBox : public ArrangedPanel`

| Deklaracja | Opis |
| --- | --- |
| `float WidthOverride = 0, HeightOverride = 0` | Zero disables a limit. |
| `float MinDesiredWidth = 0, MinDesiredHeight = 0, MaxDesiredWidth = 0, MaxDesiredHeight = 0` |  |
| `float AspectRatio = 0` |  |
| `int32_t MaxChildren() const` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### ScaleBox

`class ScaleBox : public ArrangedPanel`

| Deklaracja | Opis |
| --- | --- |
| `EStretch Stretch = EStretch::ScaleToFit` |  |
| `float UserScale = 1.0f` |  |
| `int32_t MaxChildren() const` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ContentScale(FVector2D size) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `bool ClipsChildren() const` |  |

#### WrapBox

`class WrapBox : public ArrangedPanel`

| Deklaracja | Opis |
| --- | --- |
| `FVector2D InnerSlotPadding{4.0f, 4.0f}` |  |
| `float WrapSize = 400.0f` | Wrap width used for the desired size when the box itself is measured. |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### UniformGridPanel

`class UniformGridPanel : public ArrangedPanel`

| Deklaracja | Opis |
| --- | --- |
| `FMargin SlotPadding{2.0f}` |  |
| `float MinDesiredSlotWidth = 0, MinDesiredSlotHeight = 0` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### ExpandableArea

`class ExpandableArea : public ArrangedPanel`

Header that shows or hides its body.

| Deklaracja | Opis |
| --- | --- |
| `std::string Title = "Section"` |  |
| `float HeaderHeight = 26.0f, FontSize = 13.0f` |  |
| `bool bIsExpanded = true` |  |
| `FLinearColor HeaderColor{0.045f, 0.055f, 0.075f, 1.0f}, BodyColor{0.02f, 0.025f, 0.035f, 1.0f}, TitleColor{0.8f, 0.84f, 0.9f, 1.0f}` |  |
| `FMulticastDelegate OnExpansionChanged` |  |
| `void SetIsExpanded(bool expanded)` |  |
| `int32_t MaxChildren() const` |  |
| `bool IsChildShown(int32_t) const` |  |
| `bool ClipsChildren() const` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |

#### Splitter

`class Splitter : public ArrangedPanel`

Resizable panes. Slot weights hold the current split.

| Deklaracja | Opis |
| --- | --- |
| `EOrientation Orientation = EOrientation::Orient_Horizontal` |  |
| `float HandleSize = 6.0f, MinimumPaneSize = 24.0f` |  |
| `FLinearColor HandleColor{0.06f, 0.075f, 0.1f, 1.0f}` |  |
| `FMulticastDelegate OnSplitterMoved` |  |
| `int32_t DraggedHandle = -1, HoveredHandle = -1` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `bool ClipsChildren() const` |  |
| `void HandleRects(FVector2D size, std::vector<FRect>& out) const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseButtonUp(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `void OnMouseLeave()` |  |
| `bool IsInteractive() const` |  |

#### TabControl

`class TabControl : public ArrangedPanel`

Tab strip. Every child is the page of the tab with the same index.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<std::string> Tabs{"First", "Second"}` |  |
| `std::vector<std::string> TabIcons` | Icon of each tab, by file name in Engine/assets/icons. |
| `int32_t ActiveTabIndex = 0` |  |
| `float TabHeight = 28.0f, FontSize = 13.0f` |  |
| `FLinearColor AccentColor{0.09f, 0.53f, 0.45f, 1.0f}, TextColor{0.8f, 0.84f, 0.9f, 1.0f}, StripColor{0.02f, 0.025f, 0.035f, 1.0f}` |  |
| `FMulticastDelegate OnTabChanged` |  |
| `int32_t HoveredTab = -1` |  |
| `void SetActiveTab(int32_t index)` |  |
| `void TabRects(FVector2D size, std::vector<FRect>& out) const` |  |
| `void Arrange(FVector2D size, std::vector<FRect>& out) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `bool IsChildShown(int32_t index) const` |  |
| `bool ClipsChildren() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `void OnMouseLeave()` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |

#### Spacer

`class Spacer : public Widget`

| Deklaracja | Opis |
| --- | --- |
| `FVector2D Size{16.0f, 16.0f}` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### Separator

`class Separator : public Widget`

| Deklaracja | Opis |
| --- | --- |
| `EOrientation Orientation = EOrientation::Orient_Horizontal` |  |
| `float Thickness = 2.0f` |  |
| `FLinearColor Color{0.05f, 0.065f, 0.09f, 1.0f}` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### Throbber

`class Throbber : public Widget`

| Deklaracja | Opis |
| --- | --- |
| `int32_t NumberOfPieces = 3` |  |
| `float Period = 0.9f` |  |
| `FLinearColor Color{0.09f, 0.53f, 0.45f, 1.0f}` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### CircularThrobber

`class CircularThrobber : public Widget`

| Deklaracja | Opis |
| --- | --- |
| `int32_t NumberOfPieces = 8` |  |
| `float Period = 0.9f, Radius = 16.0f` |  |
| `FLinearColor Color{0.09f, 0.53f, 0.45f, 1.0f}` |  |
| `FVector2D ComputeDesiredSize() const` |  |

#### FRichTextRun

Part of rich text that uses one style.

| Deklaracja | Opis |
| --- | --- |
| `std::string Text` |  |
| `FSlateFontInfo Font` |  |
| `FLinearColor Color` |  |
| `bool Underline = false` |  |
| `bool Bold = false` |  |

#### RichTextBlock

`class RichTextBlock : public Widget`

Text with inline markup: <b>, <u>, <color=#RRGGBB>, <size=20> and </> to close the last tag. An unknown tag is printed as written.

| Deklaracja | Opis |
| --- | --- |
| `std::string Text = "Rich <b>text</>"` |  |
| `FSlateFontInfo Font` |  |
| `FLinearColor DefaultColor{0.8f, 0.84f, 0.9f, 1.0f}` |  |
| `bool bAutoWrapText = true` |  |
| `float LineHeightPercentage = 1.0f` |  |
| `std::vector<FRichTextRun> Parse() const` |  |
| `float Layout(float width, std::vector<Piece>& out) const` | Wrapped pieces with positions relative to the widget. Returns the used height. |
| `FVector2D ComputeDesiredSize() const` |  |

#### RichTextBlock::Piece

| Deklaracja | Opis |
| --- | --- |
| `FRichTextRun Run` |  |
| `FVector2D Position` |  |
| `float Width = 0` |  |

#### Hyperlink

`class Hyperlink : public Widget`

| Deklaracja | Opis |
| --- | --- |
| `std::string Text = "Hyperlink", Url` |  |
| `FSlateFontInfo Font` |  |
| `FLinearColor Color{0.13f, 0.42f, 0.85f, 1.0f}` |  |
| `FMulticastDelegate OnNavigate` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseButtonUp(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |

#### SpinBox

`class SpinBox : public Widget`

Number field: drag to change the value, double click to type.

| Deklaracja | Opis |
| --- | --- |
| `float Value = 0, MinValue = 0, MaxValue = 100, Delta = 1` |  |
| `int32_t MaxFractionalDigits = 2` |  |
| `float FontSize = 13.0f` |  |
| `bool bShowFill = true` |  |
| `FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f}, FillColor{0.035f, 0.18f, 0.17f, 1.0f}` |  |
| `FMulticastDelegate OnValueChanged, OnValueCommitted` |  |
| `bool bIsEditing = false` |  |
| `std::string EditText` |  |
| `FTextCursor TextCursor` |  |
| `void SetValue(float value)` |  |
| `std::string ValueText() const` |  |
| `float NormalizedValue() const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseButtonUp(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `FReply OnMouseWheel(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `void OnFocusChanged(bool focused)` |  |
| `bool GetTextEdit(FTextEditTarget& target)` |  |
| `void OnTextCommit(ETextCommit reason)` |  |
| `size_t TextPositionAt(const FPointerEvent& event) const` |  |

#### MultiLineEditableTextBox

`class MultiLineEditableTextBox : public Widget`

| Deklaracja | Opis |
| --- | --- |
| `std::string Text, HintText = "Type here..."` |  |
| `FSlateFontInfo Font` |  |
| `FMargin Padding{8.0f, 6.0f, 8.0f, 6.0f}` |  |
| `FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f}` |  |
| `bool bIsReadOnly = false, bAutoWrapText = true` |  |
| `int32_t MaxLength = 0` |  |
| `float ScrollOffset = 0` |  |
| `FTextCursor TextCursor` |  |
| `FMulticastDelegate OnTextChanged, OnTextCommitted` |  |
| `float LineHeight() const` |  |
| `std::vector<FTextLine> Lines(float width) const` |  |
| `float ContentHeight(float width) const` |  |
| `void ScrollToCaret(FVector2D size)` |  |
| `void SetText(const std::string& text)` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `FReply OnMouseWheel(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `bool GetTextEdit(FTextEditTarget& target)` |  |
| `void OnTextEdited()` |  |
| `void OnTextCommit(ETextCommit)` |  |
| `size_t TextPositionAt(const FPointerEvent& event) const` |  |

#### MenuAnchor

`class MenuAnchor : public Widget`

Button that opens a list of commands.

| Deklaracja | Opis |
| --- | --- |
| `std::string Text = "Menu"` |  |
| `std::vector<std::string> Items{"First", "Second"}` |  |
| `std::vector<std::string> ItemIcons` | Icon of each item, by file name in Engine/assets/icons. |
| `float FontSize = 13.0f` |  |
| `bool bIsOpen = false` |  |
| `int32_t SelectedItem = -1` |  |
| `FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.035f, 0.045f, 0.06f, 1.0f}` |  |
| `FMulticastDelegate OnMenuOpenChanged, OnItemSelected` |  |
| `void SetIsOpen(bool open)` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot slot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `int PopupItemCount() const` |  |
| `std::string PopupItem(int index) const` |  |
| `const std::vector<std::string>* PopupIcons() const` |  |
| `bool PopupItemEnabled(int index) const` | An item written as "-" separates groups. |
| `void PopupSelect(int index)` |  |
| `void PopupClose()` |  |

#### SegmentedControl

`class SegmentedControl : public Widget`

Row of mutually exclusive options.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<std::string> Options{"One", "Two", "Three"}` |  |
| `std::vector<std::string> OptionIcons` | Icon of each option, by file name in Engine/assets/icons. An option may have an empty text. |
| `int32_t SelectedIndex = 0, HoveredIndex = -1` |  |
| `float FontSize = 13.0f` |  |
| `FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f}, SelectedColor{0.035f, 0.18f, 0.17f, 1.0f}` |  |
| `FMulticastDelegate OnSelectionChanged` |  |
| `void SetSelectedIndex(int32_t index)` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `void OnMouseLeave()` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |

#### InputKeySelector

`class InputKeySelector : public Widget`

Shows a shortcut and records the next key press after a click (Unreal UInputKeySelector).

| Deklaracja | Opis |
| --- | --- |
| `std::string SelectedKey` | Text of a FKeyChord, for example "Ctrl+S". Empty without a key. |
| `std::string KeySelectionText = "Press a key...", NoKeySpecifiedText = "None"` |  |
| `bool bAllowModifierKeys = true, bIsSelectingKey = false` |  |
| `bool bGameKeys = false` | Keys for games: mouse buttons and single modifiers can be chosen as well. |
| `float FontSize = 13.0f` |  |
| `FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f}` |  |
| `FMulticastDelegate OnKeySelected, OnIsSelectingKeyChanged` |  |
| `std::string DisplayText() const` |  |
| `void SetSelectedKey(const std::string& chord)` |  |
| `void SetIsSelecting(bool selecting)` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` | Escape cancels, Delete removes the key while nothing is being chosen. |
| `void OnFocusChanged(bool focused)` |  |
| `bool SupportsKeyboardFocus() const` |  |

#### RadialSlider

`class RadialSlider : public Widget`

Arc-shaped slider.

| Deklaracja | Opis |
| --- | --- |
| `float Value = 0.5f, MinValue = 0, MaxValue = 1, StepSize = 0` |  |
| `float StartAngle = 135.0f, SweepAngle = 270.0f, Thickness = 8.0f` |  |
| `bool bShowValue = true, bLocked = false` |  |
| `FLinearColor BarColor{0.035f, 0.045f, 0.06f, 1.0f}, ProgressColor{0.09f, 0.53f, 0.45f, 1.0f}, TextColor{0.8f, 0.84f, 0.9f, 1.0f}` |  |
| `FMulticastDelegate OnValueChanged` |  |
| `void SetValue(float value)` |  |
| `float NormalizedValue() const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `FReply OnMouseWheel(const FPointerEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `bool IsInteractive() const` |  |

#### ColorPicker

`class ColorPicker : public Widget`

Saturation/value square with hue and alpha bars.

| Deklaracja | Opis |
| --- | --- |
| `FLinearColor Color{0.09f, 0.53f, 0.45f, 1.0f}` |  |
| `bool bShowAlpha = true` |  |
| `float Hue = 170.0f, Saturation = 0.83f, Brightness = 0.53f` |  |
| `FMulticastDelegate OnColorChanged` |  |
| `void SetColor(FLinearColor color)` |  |
| `void Areas(FVector2D size, FRect& square, FRect& hue, FRect& alpha, FRect& preview) const` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |

#### ItemsView

`class ItemsView : public Widget`

Virtualised rows shared by ListView and TreeView. Only visible rows are painted.

| Deklaracja | Opis |
| --- | --- |
| `float ItemHeight = 24.0f, FontSize = 13.0f, ScrollOffset = 0` |  |
| `bool bMultiSelect = false, bAlternateRows = true, bAllowReorder = false` |  |
| `FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f}, SelectedColor{0.035f, 0.18f, 0.17f, 1.0f}` |  |
| `std::vector<std::string> ItemIcons` | Icon of each entry of Items, by file name in Engine/assets/icons. |
| `float IconSize = 16.0f` |  |
| `FLinearColor IconColor{0.44f, 0.49f, 0.58f, 1.0f}` |  |
| `FMulticastDelegate OnSelectionChanged, OnItemActivated` |  |
| `std::set<int32_t> Selection` |  |
| `std::set<int32_t> MutedRows` | Rows with a weaker color, for example files that are missing. |
| `int32_t CurrentRow = -1, HoveredRow = -1, DropRow = -1` |  |
| `int32_t RowCount() const = 0` |  |
| `std::string RowText(int32_t row) const = 0` |  |
| `int32_t RowDepth(int32_t) const` |  |
| `std::string RowIcon(int32_t row) const` |  |
| `int32_t RowExpansion(int32_t) const` | -1 without an arrow, 0 collapsed, 1 expanded. |
| `void ToggleRow(int32_t)` |  |
| `std::string RowPayload(int32_t row) const` |  |
| `bool MoveRow(int32_t, int32_t)` |  |
| `void SelectRow(int32_t row, bool add = false, bool range = false)` |  |
| `void ClearSelection()` |  |
| `bool IsRowSelected(int32_t row) const` |  |
| `float MaxScroll() const` |  |
| `void ScrollRowIntoView(int32_t row)` |  |
| `int32_t RowAt(const FPointerEvent& event) const` |  |
| `mutable float ViewHeight = 100` |  |
| `FVector2D ComputeDesiredSize() const` |  |
| `FMulticastDelegate* FindEvent(EHudEventSlot slot)` |  |
| `BppValue EventValue(EHudEventSlot) const` |  |
| `FReply OnMouseButtonDown(const FPointerEvent& event)` |  |
| `FReply OnMouseMove(const FPointerEvent& event)` |  |
| `FReply OnMouseButtonUp(const FPointerEvent& event)` |  |
| `FReply OnMouseWheel(const FPointerEvent& event)` |  |
| `void OnMouseLeave()` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |
| `bool SupportsKeyboardFocus() const` |  |
| `bool OnDragDetected(FDragDropOperation& operation)` |  |
| `bool OnDragOver(const FDragDropOperation& operation, const FPointerEvent& event)` |  |
| `void OnDragLeave()` |  |
| `bool OnDrop(const FDragDropOperation& operation, const FPointerEvent& event)` |  |

#### ListView

`class ListView : public ItemsView`

| Deklaracja | Opis |
| --- | --- |
| `std::vector<std::string> Items{"First item", "Second item", "Third item"}` |  |
| `int32_t RowCount() const` |  |
| `std::vector<int32_t> Depths` | Levels of indentation chosen by the program. Rows without an entry are not indented. |
| `int32_t RowDepth(int32_t row) const` |  |
| `std::string RowText(int32_t row) const` |  |
| `bool MoveRow(int32_t from, int32_t to)` |  |

#### TreeView

`class TreeView : public ItemsView`

Hierarchy written as paths: "World", "World/Lights", "World/Lights/Sun".

| Deklaracja | Opis |
| --- | --- |
| `std::vector<std::string> Items{"World", "World/Lights", "World/Lights/Sun", "World/Camera"}` |  |
| `std::set<std::string> Collapsed` |  |
| `int32_t RowCount() const` |  |
| `std::string RowText(int32_t row) const` |  |
| `int32_t RowDepth(int32_t row) const` |  |
| `std::string RowIcon(int32_t row) const` |  |
| `int32_t RowExpansion(int32_t row) const` |  |
| `void ToggleRow(int32_t row)` |  |
| `std::string RowPayload(int32_t row) const` |  |
| `FReply OnKeyDown(const FKeyEvent& event)` |  |

**`PWidget/KeyChord.hpp`**

#### FKeyChord

Key with modifiers (Unreal FInputChord).

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Key = 0` |  |
| `bool Ctrl = false, Shift = false, Alt = false` |  |
| `bool IsValid() const` |  |
| `bool Matches(const FKeyEvent& e) const` |  |
| `bool operator==(const FKeyChord& o) const` |  |
| `bool operator!=(const FKeyChord& o) const` |  |
| `std::string ToString() const` | For example "Ctrl+Shift+S". |
| `static FKeyChord Parse(const std::string& text)` | Invalid when the text names no known key. |

**`PWidget/WidgetClass.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EWidgetPropertyKind { Bool, Int, Float, String, Text, Color, Vector2, Margin, Enum, List }` |  |
| `const std::vector<FWidgetClass>& WidgetClasses()` |  |
| `const FWidgetClass* FindWidgetClass(uint8_t marker)` |  |
| `const FWidgetClass* FindWidgetClass(const std::string& name)` |  |
| `const FWidgetClass* ClassOfWidget(const Widget& widget)` | Class of an existing widget, or null for types made by the program. |
| `std::string JoinLines(const std::vector<std::string>& items)` | List properties are stored as one string with an item per line. |
| `std::vector<std::string> SplitLines(const std::string& text)` |  |
| `std::string FormatNumbers(std::initializer_list<float> values)` |  |
| `std::vector<float> ParseNumbers(const std::string& text)` |  |

#### FWidgetProperty

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, Category` |  |
| `EWidgetPropertyKind Kind = EWidgetPropertyKind::String` |  |
| `float Min = 0, Max = 0, Step = 1` | Min == Max means unlimited. |
| `std::vector<std::string> Options` | Names of enum values starting at zero. |
| `std::function<BppValue(const Widget&)> Get` |  |
| `std::function<void(Widget&, const BppValue&)> Set` |  |

#### FWidgetClass

| Deklaracja | Opis |
| --- | --- |
| `uint8_t Marker = 0` | TypeMarker stored in .hud files. Never reuse a number. |
| `std::string Name, Category, Description` |  |
| `int32_t MaxChildren = 0` | -1 for unlimited, 0 for widgets without children. |
| `FVector2D DefaultSize{120.0f, 32.0f}` |  |
| `std::function<std::unique_ptr<Widget>()> Create` |  |
| `std::vector<EHudEventSlot> Events` |  |
| `std::vector<FWidgetProperty> Properties` |  |
| `std::vector<FWidgetProperty> FixedProperties` | Values that .hud files keep in fixed fields. Animations and styles use them; the editor has its own rows for them. |
| `bool IsPanel() const` |  |
| `bool IsGeneric() const` | Types whose values are stored as named properties instead of fixed fields. |
| `bool UsesBoxSlots() const` | Children use BoxSlot instead of an anchored canvas slot. |
| `const FWidgetProperty* FindProperty(const std::string& name) const` |  |
| `const FWidgetProperty* FindAnyProperty(const std::string& name) const` | Search the fixed properties as well. |
| `static uint8_t FirstGenericMarker = 18` |  |

**`PWidget/TextEdit.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `size_t Next(const std::string& text, size_t position)` |  |
| `size_t Previous(const std::string& text, size_t position)` |  |
| `size_t NextWord(const std::string& text, size_t position)` |  |
| `size_t PreviousWord(const std::string& text, size_t position)` |  |
| `size_t LineStart(const std::string& text, size_t position)` |  |
| `size_t LineEnd(const std::string& text, size_t position)` |  |
| `size_t Length(const std::string& text)` |  |
| `void AppendUtf8(std::string& text, uint32_t codepoint)` |  |
| `std::string Sanitize(const std::string& text, bool multiline)` | Remove control characters. Line breaks are kept only for multi-line editors. |
| `std::vector<FTextLine> WrapText(const std::string& text, const FSlateFontInfo& font, float width)` | Break text at spaces so every line fits. A width of zero disables wrapping. |
| `size_t PositionAt(const std::string& line, const FSlateFontInfo& font, float x)` | Byte offset nearest to a horizontal position inside a single line. |
| `using FTextMeasure = float(*)(const char* text, size_t length, const FSlateFontInfo& font, void* userData)` | Measures text with the metrics of the active font atlas. |
| `void SetTextMeasure(FTextMeasure function, void* userData)` |  |
| `float MeasureTextWidth(const char* text, size_t length, const FSlateFontInfo& font)` |  |
| `float MeasureTextWidth(const std::string& text, const FSlateFontInfo& font)` |  |
| `FVector2D MeasureText(const std::string& text, const FSlateFontInfo& font, float lineHeight = 1.2f)` | Size of possibly multi-line text without wrapping. |

#### FTextEditor

Owns the undo history of the text box that currently has keyboard focus.

| Deklaracja | Opis |
| --- | --- |
| `void Attach(std::string* text, FTextCursor* cursor, bool multiline, bool readOnly, size_t maxLength = 0)` |  |
| `void Detach()` |  |
| `bool IsAttached() const` |  |
| `bool Insert(const std::string& value)` |  |
| `bool Backspace(bool word)` |  |
| `bool Delete(bool word)` |  |
| `void Move(size_t position, bool select)` |  |
| `void Left(bool select, bool word)` |  |
| `void Right(bool select, bool word)` |  |
| `void Home(bool select, bool document)` |  |
| `void End(bool select, bool document)` |  |
| `void SelectAll()` |  |
| `void SelectWord(size_t position)` |  |
| `std::string Selected() const` |  |
| `bool DeleteSelection()` |  |
| `bool Undo()` |  |
| `bool Redo()` |  |

#### FTextLine

One visual line after wrapping. End excludes the line break itself.

| Deklaracja | Opis |
| --- | --- |
| `size_t Begin = 0, End = 0` |  |
| `float Width = 0` |  |

### Interfejs: Slate

**`Slate/Application.hpp`**

#### FSlateApplication

| Deklaracja | Opis |
| --- | --- |
| `bool OnMouseDown(FVector2D position, int button = 0)` | Mouse input in window pixels. Returns true when the interface used the event. |
| `bool OnMouseUp(FVector2D position, int button = 0)` |  |
| `bool OnMouseMove(FVector2D position)` |  |
| `bool OnMouseWheel(FVector2D position, float notches)` |  |
| `bool OnKeyDown(FKeyEvent event)` | Keyboard input. Tick() calls these from the current key state when PollKeyboard is enabled. |
| `bool OnCharacter(uint32_t codepoint)` |  |
| `void Tick()` |  |
| `bool PollKeyboard = true` |  |
| `std::function<bool(const FKeyEvent&)> OnUnhandledKey` | Keys that no widget used, for example shortcuts of a command list. |
| `void SetInputLayer(int32_t lowest = INT32_MIN)` | Only layers with at least this Z order react. A modal window passes its own order. |
| `void SetFocus(Widget* widget, bool fromKeyboard = false)` |  |
| `void ClearFocus()` |  |
| `bool FocusNext(bool backwards)` |  |
| `Widget* GetFocused() const` |  |
| `Widget* GetHovered() const` |  |
| `Widget* GetCaptured() const` |  |
| `bool IsDragging() const` |  |
| `bool WantsKeyboard() const` | True while keys must not reach game or editor shortcuts. |
| `bool HasOpenPopup() const` |  |
| `void CloseAllPopups()` |  |
| `Widget* WidgetAt(FVector2D position) const` | Widget below the position that reacts to the mouse, or null. |
| `FRect GeometryOf(const Widget* widget) const` | Painted rectangle of a widget in window pixels. Empty when it was not painted last time. |
| `bool ConsumeRepaint()` | True once after a change that is not visible yet. Includes animations. |
| `void Invalidate()` |  |
| `void Reset()` | Forget every widget pointer. Call before widgets are destroyed outside of a viewport. |
| `float ToolTipDelay = 0.55f` |  |

**`Slate/Declarative.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `template<class T> TWidgetDecl<T> SNew()` |  |
| `TWidgetDecl<TextBlock> SText(std::string text, float size = 12.0f, FLinearColor color = {0.8f, 0.84f, 0.9f, 1.0f})` | Text is by far the most frequent leaf. |

#### TWidgetDecl

| Deklaracja | Opis |
| --- | --- |
| `template<class Owner, class Value, class Given> TWidgetDecl Set(Value Owner::* member, Given&& value) &&` | Set a public member. |
| `TWidgetDecl Style(const std::string& name) &&` |  |
| `TWidgetDecl ToolTip(std::string text) &&` |  |
| `TWidgetDecl Visibility(BPP::Visibility value) &&` |  |
| `template<class F> TWidgetDecl On(EHudEventSlot event, F&& run) &&` | Call a function on an event of the widget. |
| `TWidgetDecl Assign(T*& out) &&` | Keep a pointer to the widget (SAssignNew). |
| `template<class F> TWidgetDecl With(F&& change) &&` | Change anything else in place. |
| `template<class C, class F> TWidgetDecl Child(TWidgetDecl<C> child, F&& setup) &&` | Add a child and set up its slot. |
| `template<class C> TWidgetDecl Child(TWidgetDecl<C> child) &&` |  |
| `template<class Range, class F> TWidgetDecl ForEach(Range&& range, F&& make) &&` | One child per element, for example rows of a list. |
| `T* Get() const` |  |
| `T* Take()` | Give up ownership, for AddChild and similar functions. |
| `std::unique_ptr<T> TakeUnique()` |  |

**`Slate/Animation.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EEasing { Linear, SineIn, SineOut, SineInOut, QuadIn, QuadOut, QuadInOut, CubicIn, CubicOut, CubicInOut, ExpoIn, ExpoOut, ExpoInOut, CircIn, CircOut, CircInOut, BackIn, BackOut, BackInOut, ElasticIn, ElasticOut, ...` |  |
| `float Ease(EEasing easing, float t)` | Eased progress for t between 0 and 1. Back and elastic curves leave that range on purpose. |
| `const char* EasingName(EEasing easing)` |  |
| `EEasing FindEasing(const std::string& name, EEasing fallback = EEasing::Linear)` |  |
| `enum ECurveInterpolation { Constant, Linear, Cubic, Eased }` |  |
| `enum EPlayMode { Forward, Reverse, PingPong }` |  |

#### FSpring

Value that follows a target like a damped spring. It does not depend on the frame rate.

| Deklaracja | Opis |
| --- | --- |
| `float Value = 0, Velocity = 0, Target = 0` |  |
| `bool Tick(float seconds, float speed = 12.0f)` | Returns true while the value still moves. Speed is about the inverse of the time to arrive. |

#### FCurveKey

| Deklaracja | Opis |
| --- | --- |
| `float Time = 0, Value = 0` |  |
| `ECurveInterpolation Interpolation = ECurveInterpolation::Cubic` | Used from this key to the next one. |
| `EEasing Easing = EEasing::Linear` |  |

#### FCurve

Curve through sorted keys. Cubic segments use automatic tangents that never overshoot.

| Deklaracja | Opis |
| --- | --- |
| `FCurve(float from, float to, float duration, EEasing easing = EEasing::CubicOut, float delay = 0)` | One eased segment. |
| `FCurve& AddKey(float time, float value, ECurveInterpolation interpolation = ECurveInterpolation::Cubic, EEasing easing = EEasing::Linear)` |  |
| `float Evaluate(float time) const` |  |
| `float Duration() const` |  |
| `const std::vector<FCurveKey>& Keys() const` |  |

#### FAnimationTrack

Curves for one property. A color or vector has one curve per component; missing curves keep the value.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Widget = 0` | Widget ID in the .hud file. 0 is the widget the animation was started on. |
| `std::string Property` | RenderOpacity, Translation, Scale, Angle or the name of a property of the widget class. |
| `std::vector<FCurve> Curves` |  |

#### FWidgetAnimation

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::vector<FAnimationTrack> Tracks` |  |
| `float Duration() const` |  |
| `FWidgetAnimation& Add(const std::string& property, std::vector<float> from, std::vector<float> to, float duration, EEasing easing = EEasing::CubicOut, float delay = 0, uint32_t widget = 0)` | Add an eased change of a property. Returns *this, so calls can be chained. |
| `FJson ToJson() const` |  |
| `static bool FromJson(const FJson& json, FWidgetAnimation& out, std::string* error = nullptr)` |  |
| `static FWidgetAnimation FadeIn(float duration = 0.18f)` |  |
| `static FWidgetAnimation FadeOut(float duration = 0.18f)` |  |
| `static FWidgetAnimation PopIn(float duration = 0.22f)` |  |
| `static FWidgetAnimation SlideIn(FVector2D from, float duration = 0.25f)` |  |
| `static FWidgetAnimation Shake(float distance = 8.0f, float duration = 0.4f)` |  |

#### FPropertyBinding

Reads and writes animated properties. Null when the widget has no such property.

| Deklaracja | Opis |
| --- | --- |
| `static std::unique_ptr<FPropertyBinding> Create(Widget& widget, const std::string& property)` |  |
| `std::vector<float> Get() const = 0` |  |
| `void Set(const std::vector<float>& values) = 0` |  |

#### FPlayOptions

| Deklaracja | Opis |
| --- | --- |
| `int32_t Loops = 1` | 0 repeats until it is stopped. |
| `float Speed = 1, StartAt = 0` |  |
| `EPlayMode Mode = EPlayMode::Forward` |  |
| `bool RestoreState = false` | Give properties their old values back at the end. |
| `std::function<void()> OnFinished` |  |

#### FWidgetAnimator

Runs widget animations. Call Tick once per frame.

| Deklaracja | Opis |
| --- | --- |
| `static FWidgetAnimator& Get()` |  |
| `FHandle Play(const FWidgetAnimation& animation, Widget& widget, FPlayOptions options = {})` | Start an animation. Older animations of the same properties are replaced. Widget IDs are looked up in the user widget. |
| `void Stop(FHandle handle)` | Stop without calling OnFinished. |
| `void StopAll(const Widget* widget)` | Forget a widget. Call it before an animated widget is deleted. |
| `void Pause(FHandle handle, bool paused)` |  |
| `bool IsPlaying(FHandle handle) const` |  |
| `float Position(FHandle handle) const` |  |
| `bool Tick(float seconds)` | Advance all animations. Returns true when a property changed. |
| `size_t Num() const` |  |

**`Slate/Style.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `bool ParseHexColor(const std::string& text, FLinearColor& out)` | Color from #RGB, #RRGGBB or #RRGGBBAA as shown on the screen. |
| `std::string FormatHexColor(const FLinearColor& color)` |  |

#### FSlateStyleSet

| Deklaracja | Opis |
| --- | --- |
| `static FSlateStyleSet& Get()` |  |
| `bool Load(const std::string& path, std::string* error = nullptr)` | Replace the content. The old styles stay when the file has an error. |
| `bool FromJson(const FJson& json, std::string* error = nullptr)` |  |
| `void SetColor(const std::string& name, FLinearColor color)` |  |
| `FLinearColor Color(const std::string& name, FLinearColor fallback = {}) const` |  |
| `void Set(const std::string& style, const std::string& property, BppValue value)` |  |
| `bool Has(const std::string& style) const` |  |
| `FProperties Resolve(const std::string& style) const` | All properties of a style including inherited ones. |
| `int Apply(Widget& widget, const std::string& style) const` | Set the properties of a widget. Returns the number of properties the widget has. |
| `int ApplyDefaults(UserWidget& widget) const` | Give every widget the style named like its class. |
| `uint64_t Revision = 0` |  |

**`Slate/Commands.hpp`**

#### FUICommand

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, Label, ToolTip` | Name is the permanent key, for example "Scene.Save". |
| `std::string Category` | Heading in the list of key bindings. |
| `std::string Context` | Commands of different contexts may share a key, for example X in the viewport and X while moving an object. |
| `FKeyChord Chord, DefaultChord` |  |
| `std::function<void()> Execute` |  |
| `std::function<bool()> CanExecute` | Missing means always. |
| `std::function<bool()> IsChecked` | Present for toggles. |
| `bool Repeatable = false` | Runs again while the key is held. |

#### FUICommandList

| Deklaracja | Opis |
| --- | --- |
| `FUICommand& Map(FUICommand command)` | Add or replace a command. A saved shortcut wins over the given one. |
| `FUICommand* Find(const std::string& name)` |  |
| `bool CanExecute(const std::string& name) const` |  |
| `bool Execute(const std::string& name)` |  |
| `bool ProcessKey(const FKeyEvent& event)` | Run the command of a key press. Returns true when the key was used. |
| `std::vector<const FUICommand*> Search(const std::string& text) const` | Commands whose label or name contains the text, for a command palette. |
| `std::string Rebind(const std::string& name, FKeyChord chord)` | Change a shortcut. A command of the same context that already uses it loses it; its name is returned. |
| `const FUICommand* FindConflict(const std::string& name, FKeyChord chord) const` | Command of the same context that already uses the key, or null. |
| `void ResetChord(const std::string& name)` |  |
| `void ResetAllChords()` |  |
| `std::vector<const FUICommand*> Ordered() const` | All commands in the order they were added, which keeps related ones together. |
| `std::function<void()> OnChordsChanged` | Called after every change of a shortcut. |
| `FJson SaveChords() const` | Only shortcuts that differ from the defaults. |
| `void LoadChords(const FJson& json)` |  |
| `void AddToConsole() const` | Every command also becomes a console command with its own name. |
| `const std::map<std::string, FUICommand>& All() const` |  |

**`Slate/Notifications.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum ENotification { Info, Success, Warning, Error, Progress }` |  |

#### FNotificationInfo

| Deklaracja | Opis |
| --- | --- |
| `std::string Text, SubText` |  |
| `ENotification Kind = ENotification::Info` |  |
| `float Duration = 4` | Seconds; 0 keeps the message until it is closed. |
| `float Progress = -1` | 0 to 1 draws a bar. |
| `std::string ActionText` | Button inside the message. |
| `std::function<void()> Action` |  |

#### FNotificationManager

Messages in the lower right corner (Unreal FSlateNotificationManager).

| Deklaracja | Opis |
| --- | --- |
| `static FNotificationManager& Get()` |  |
| `FHandle Add(FNotificationInfo info)` |  |
| `FHandle Add(const std::string& text, ENotification kind = ENotification::Info)` |  |
| `FNotificationInfo* Find(FHandle handle)` | Null after the message disappeared. |
| `void SetProgress(FHandle handle, float progress, const std::string& subText = {})` | Update a progress message. |
| `void Complete(FHandle handle, bool success, const std::string& text = {})` | End a progress message with a result that disappears by itself. |
| `void Close(FHandle handle)` |  |
| `void Tick(float seconds)` |  |
| `size_t Num() const` |  |
| `FVector2D Offset{12, 36}` | Distance from the window corner, for example to leave room for a status bar. |
| `std::vector<std::pair<FHandle, Item*>> Sorted()` | Oldest first. |
| `static float Width = 320` |  |
| `static float Height(const Item& item)` |  |

#### FNotificationManager::Item

| Deklaracja | Opis |
| --- | --- |
| `FNotificationInfo info` |  |
| `FSpring shown, position` |  |
| `float age = 0` |  |
| `bool closing = false` |  |
| `uint64_t order = 0` |  |

**`Slate/Icons.hpp`**

#### FIconAtlas

| Deklaracja | Opis |
| --- | --- |
| `static FIconAtlas& Get()` |  |
| `void SetFolder(const std::string& folder)` | Use another folder. The default is Engine/assets/icons. |
| `const std::string& Folder() const` |  |
| `bool Has(const std::string& name)` | True when the file exists and can be read. The file is loaded once, on first use. |
| `std::vector<std::string> Names() const` | Names of all PNG files in the folder, sorted. |
| `bool Find(const std::string& name, int pixels, FRect& area)` | Texture area of an icon for the given size in pixels. Returns: False when the file is missing, which is written once to the log. |
| `void Reload()` | Forget all pictures, for example after a file was replaced. |
| `uint64_t Refresh()` | Notice files changed on the disk. Call once per frame; a new number means that the interface must be painted again. |
| `static int Size = 1024` |  |
| `const uint32_t* Pixels() const` | RGBA pixels of the texture, Size x Size, with straight alpha and sRGB colors. |
| `bool ConsumeUpload()` | True once after the pixels changed. |
| `glm::vec4 Sample(float u, float v) const` | Filtered linear color at normalized coordinates, for painting without a GPU. |
| `void BeginPaint()` | Start again with an empty texture when the last picture did not fit. |

**`Slate/Painter.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `glm::vec4 ToColor(const FLinearColor& c, float opacity = 1.0f)` |  |
| `glm::vec4 Shade(glm::vec4 c, float factor)` |  |
| `glm::vec4 Fade(glm::vec4 c, float alpha)` |  |
| `FRect Inset(FRect r, float x, float y)` |  |
| `FRect Intersect(const FRect& a, const FRect& b)` |  |
| `std::vector<glm::vec2> RoundedPath(FRect r, float radius)` |  |
| `using FWidgetPainter = void(*)(FPainter& painter, SWidget& node, FRect rect)` | Draws one widget type. Children are painted by the caller. |
| `void RegisterWidgetPainter(std::type_index type, FWidgetPainter painter)` | Add or replace the look of a widget class. Subclasses may register their own painter. |
| `FWidgetPainter ResolvePainter(SWidget& node)` |  |
| `double AnimationTime()` | Seconds since the program started. Shared by all animated widgets. |
| `void RequestRepaint(double delaySeconds = 0.0)` | Called by painters of animated widgets: paint again after a delay even without input. |
| `void ResetRepaint()` |  |
| `bool IsRepaintDue()` | True when a widget painted last time asked for another frame by now. |
| `void SetFocusOutlineVisible(bool visible)` | Focus outlines appear only after keyboard navigation, as in Unreal. |
| `bool IsFocusOutlineVisible()` |  |
| `using FOverlayPainter = void(*)(FPainter& painter, FVector2D screen, void* userData)` | Extra content above every widget, such as tooltips and dragged items. |
| `void SetOverlayPainter(FOverlayPainter painter, void* userData)` |  |
| `using FTextureResolver = uint32_t(*)(const std::string& path, void* userData)` | Returns the GPU index of a texture file, loading it on first use, or UINT32_MAX. |
| `void SetTextureResolver(FTextureResolver resolver, void* userData)` |  |
| `const std::vector<FPopup>& PaintedPopups()` |  |
| `FRect PlacePopup(const Widget& owner, FRect anchor, FVector2D screen)` |  |
| `void PaintPopup(FPainter& painter, const FPopup& popup)` |  |
| `void PaintTextLine(FPainter& painter, FVector2D position, const std::string& text, size_t offset, const FSlateFontInfo& font, glm::vec4 color, const FTextCursor* cursor, bool caret)` | Draws text with selection and caret. Shared by all text fields. |
| `uint64_t CurrentPaintPass()` |  |

#### FPainter

| Deklaracja | Opis |
| --- | --- |
| `void Rect(FRect r, glm::vec4 color)` |  |
| `void Gradient(FRect r, glm::vec4 a, glm::vec4 b, glm::vec4 c, glm::vec4 d)` | Colors in the order top left, top right, bottom right, bottom left. |
| `void RoundedRect(FRect r, float radius, glm::vec4 color)` |  |
| `void Outline(FRect r, float radius, float thickness, glm::vec4 color)` |  |
| `void Shadow(FRect r, float radius, float spread, glm::vec4 color)` |  |
| `void Line(glm::vec2 from, glm::vec2 to, float thickness, glm::vec4 color)` |  |
| `void Polyline(const std::vector<glm::vec2>& points, float thickness, glm::vec4 color, bool closed = false)` |  |
| `void Spline(glm::vec2 from, glm::vec2 fromTangent, glm::vec2 toTangent, glm::vec2 to, float thickness, glm::vec4 color)` | Cubic Bezier curve, used for node connections and previews. |
| `void Arc(glm::vec2 center, float radius, float startDegrees, float sweepDegrees, float thickness, glm::vec4 color)` |  |
| `void Circle(glm::vec2 center, float radius, glm::vec4 color)` |  |
| `void Polygon(const std::vector<glm::vec2>& points, glm::vec4 color)` | Filled convex polygon with vertices in either order. |
| `void Chevron(glm::vec2 center, float size, int direction, glm::vec4 color)` | Arrow used by combo boxes, trees and menus. Direction 0 right, 1 down, 2 left, 3 up. |
| `void Icon(FRect r, const std::string& name, glm::vec4 color)` | Picture from Engine/assets/icons in the middle of the rectangle, as large as fits and aligned to pixels. |
| `void TexturedBox(FRect r, uint32_t texture, glm::vec4 color)` | Nine patch: corners keep their size while edges stretch. Texture is a bindless index. |
| `void Text(const std::string& value, const FSlateFontInfo& font, glm::vec2 position, glm::vec4 color)` |  |
| `void TextIn(FRect r, const std::string& value, const FSlateFontInfo& font, glm::vec4 color, int justification = 0, bool ellipsis = true)` | Vertically centered text cut to the rectangle. Justification 0 left, 1 center, 2 right. |
| `Mark Position() const` |  |
| `void Clip(Mark from, FRect area)` | Cut everything drawn after the mark to a rectangle. |
| `void Transform(Mark from, glm::vec2 origin, glm::vec2 scale)` |  |
| `void Rotate(Mark from, glm::vec2 center, float degrees)` |  |
| `std::vector<Vertex_hud>& vertices` |  |
| `std::vector<uint16_t>& indices` |  |
| `FTextRenderCallback text` |  |
| `void* userData` |  |
| `float opacity = 1.0f` |  |

#### FPainter::Mark

| Deklaracja | Opis |
| --- | --- |
| `size_t vertices, indices` |  |

#### FPopup

Popup list placed during the last paint.

| Deklaracja | Opis |
| --- | --- |
| `Widget* owner` |  |
| `FRect anchor, area` |  |
| `uint32_t id` |  |

**`Slate/DevTools.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `std::unique_ptr<Widget> CreateProfilerView()` | The content of FProfilerOverlay as a widget for a page. |

#### FConsoleWindow

Console window with history, completion and help. It runs the commands of FConsole.

| Deklaracja | Opis |
| --- | --- |
| `void Toggle()` |  |
| `void SetOpen(bool open)` |  |
| `bool IsOpen() const` |  |
| `bool OnKey(const FKeyEvent& event)` | Open the console with the key left of 1. Call it for keys that no widget used. |
| `void Tick()` | Show new output. Call once per frame after FSlateApplication::Tick. |
| `float Height = 0.42f` | Share of the window height that the console covers. |

#### FConsoleView

Output and command line of FConsole for any page, for example an area of the editor. The page places both widgets. It must remove them from its panels before this object is destroyed.

| Deklaracja | Opis |
| --- | --- |
| `Widget* Output() const` |  |
| `Widget* Input() const` |  |
| `void SetFilter(const std::string& text)` | Show only lines that contain the text. |
| `bool Tick()` | Show new output. Call once per frame. Returns true after a change. |
| `void IgnoreNextKey()` | Call before the focus is given by the key left of 1, because that key also types a character. |
| `bool ConsumeClose()` | True once after Escape or the console key was pressed in the command line. |

#### FProfilerOverlay

Frame graph, scopes of FProfiler and its counters in a corner of the viewport.

| Deklaracja | Opis |
| --- | --- |
| `void SetVisible(bool visible)` |  |
| `bool IsVisible() const` |  |
| `void SetPosition(FVector2D offset)` | Upper right corner of the overlay in window pixels, measured from the right edge. |

### Refleksja

**`Core/Reflection.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `template<typename ClassType, typename MethodPtr> void BppInvokeExecAdapter(void* Instance, void* Params, MethodPtr Method)` | Adapts both void(T::*)() and void(T::*)(void*) methods into an exec thunk. |

#### BppMeta

Key/value pairs written inside a marker, for example Category="Scene".

| Deklaracja | Opis |
| --- | --- |
| `std::vector<std::pair<std::string, std::string>> Entries` |  |
| `const std::string* Find(const std::string& key) const` |  |
| `bool Has(const std::string& key) const` |  |
| `std::string Get(const std::string& key, const std::string& fallback = {}) const` |  |

#### BppParam

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `EBppType Type = EBppType::None` |  |
| `std::string TypeName` | Spelling used in the header, for example "EBodyMode". |

#### BppFunction

Reflected function (Unreal UFunction).

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `ExecFuncPtr Exec = nullptr` |  |
| `CallFuncPtr Thunk = nullptr` |  |
| `std::vector<BppParam> Params` |  |
| `EBppType ReturnType = EBppType::None` |  |
| `BppMeta Meta` |  |
| `const BppClass* Owner = nullptr` |  |
| `void Invoke(void* Instance, void* Params_ = nullptr) const` | Legacy entry point for functions taking nothing or one void*. |
| `bool Call(void* Instance, const BppValue* Args = nullptr, size_t Count = 0, BppValue* Result = nullptr) const` | Call the method directly through its generated thunk. Missing arguments are passed as default values of the parameter type. Returns: False when there is no object or no code to run. |

#### BppProperty

Reflected member variable (Unreal FProperty).

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `EBppType Type = EBppType::None` |  |
| `std::string TypeName` |  |
| `GetFuncPtr Getter = nullptr` |  |
| `SetFuncPtr Setter = nullptr` |  |
| `BppMeta Meta` |  |
| `BppValue Get(const void* Instance) const` |  |
| `bool Set(void* Instance, const BppValue& Value) const` | Applies the Min and Max limits declared in the marker. |

#### BppEnumInfo

Reflected enumeration (Unreal UEnum).

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::vector<std::pair<std::string, int64_t>> Values` |  |
| `const std::string* NameOf(int64_t value) const` |  |
| `bool ValueOf(const std::string& name, int64_t& value) const` |  |

#### BppWidgetBinding

Pointer member filled with the widget of the same name, from BppProperty(BindWidget).

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, TypeName` |  |
| `bool Optional = false` |  |
| `bool (*Assign)(void* Instance, BPP::Widget* Value) = nullptr` | Returns false when the widget has another type. The member is null then. |

#### BppClass

Reflected class metadata (Unreal UClass).

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::string SuperName` |  |
| `Keymapfinder<std::string, BppFunction> Functions` |  |
| `std::vector<BppProperty> Properties` |  |
| `BppMeta Meta` |  |
| `void* (*Create)() = nullptr` | Null for abstract classes or classes without a default constructor. |
| `void (*Destroy)(void*) = nullptr` |  |
| `BppScript* (*CreateScript)() = nullptr` | New object of a class deriving from BppScript with Class and Self set. |
| `const std::type_info* NativeType = nullptr` | Null for classes that exist only in a .hud file. |
| `BPP::UserWidget* (*CreateUserWidget)() = nullptr` |  |
| `void* (*FromUserWidget)(BPP::UserWidget*) = nullptr` |  |
| `std::vector<BppWidgetBinding> WidgetBindings` |  |
| `: Name(std::move(InName))` |  |
| `template <class T> void SetFactory()` | Allow creation by name. Does nothing for classes that need constructor arguments. |
| `BppFunction* FindFunction(const std::string& FuncName)` |  |
| `const BppFunction* FindFunction(const std::string& FuncName) const` |  |
| `const BppProperty* FindProperty(const std::string& PropertyName) const` |  |
| `void RegisterFunction(const std::string& FuncName, BppFunction::ExecFuncPtr ExecFn)` |  |
| `void RegisterFunction(BppFunction Function)` |  |
| `void RegisterProperty(BppProperty Property)` |  |

#### BppClassRegistry

Global class registry shared by Core.dll, Engine.dll and executables. Generated code registers everything before main().

| Deklaracja | Opis |
| --- | --- |
| `static BppClassRegistry& Get()` |  |
| `void RegisterClass(BppClass* Cls)` |  |
| `void UnregisterClass(const BppClass* Cls)` |  |
| `BppClass* FindClass(const std::string& ClassName) const` |  |
| `BppClass* FindClass(const std::type_info& Type) const` |  |
| `bool IsChildOf(const BppClass* Cls, const std::string& BaseName) const` |  |
| `const BppFunction* FindFunction(const std::string& ClassName, const std::string& FunctionName) const` |  |
| `const Keymapfinder<std::string, BppClass*>& GetAllClasses() const` |  |
| `void RegisterEnum(BppEnumInfo* Info)` |  |
| `const BppEnumInfo* FindEnum(const std::string& EnumName) const` |  |

#### BppClassAutoRegistrar

Helper structs used by macros and generated code for registration before main().

**`Core/Value.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EBppType { None = 0, Bool, Int, Float, String, Object }` | Types understood by reflected parameters, properties and HUD payloads. |
| `const char* BppTypeName(EBppType type)` |  |
| `EBppType BppTypeFromName(const std::string& name)` |  |
| `template<class T> struct TBppType<T, std::enable_if_t<(std::is_integral_v<T> && !std::is_same_v<T, bool>) \|\| std::is_enum_v<T>>>` |  |

#### BppValue

Small tagged value used to call a reflected function without knowing its signature. Every accessor converts, so a payload typed as "3" still reaches a float parameter as 3.0.

| Deklaracja | Opis |
| --- | --- |
| `template<class T, std::enable_if_t<(std::is_integral_v<T> && !std::is_same_v<T, bool>) \|\| std::is_enum_v<T>, int> = 0> BppValue(T value)` |  |
| `static BppValue FromObject(void* pointer)` |  |
| `static BppValue Parse(EBppType wanted, const std::string& source)` | Parse text into the requested type. Used by the editor and by .hud payloads. |
| `EBppType Type() const` |  |
| `bool IsSet() const` |  |
| `bool AsBool() const` |  |
| `int64_t AsInt() const` |  |
| `double AsFloat() const` |  |
| `std::string AsString() const` |  |
| `void* AsObject() const` |  |
| `BppValue ConvertTo(EBppType wanted) const` |  |
| `bool operator==(const BppValue& other) const` |  |
| `bool operator!=(const BppValue& other) const` |  |

#### TBppType

| Deklaracja | Opis |
| --- | --- |
| `static EBppType Type = EBppType::Bool` |  |
| `static bool Get(const BppValue& v)` |  |
| `static BppValue Make(bool v)` |  |

#### TBppType

| Deklaracja | Opis |
| --- | --- |
| `static EBppType Type = EBppType::Float` |  |
| `static T Get(const BppValue& v)` |  |
| `static BppValue Make(T v)` |  |

#### TBppType

| Deklaracja | Opis |
| --- | --- |
| `static EBppType Type = EBppType::String` |  |
| `static std::string Get(const BppValue& v)` |  |
| `static BppValue Make(const std::string& v)` |  |

#### TBppType

| Deklaracja | Opis |
| --- | --- |
| `static EBppType Type = EBppType::Object` |  |
| `static T* Get(const BppValue& v)` |  |
| `static BppValue Make(T* v)` |  |

### Systemy Core

**`Core/Systems/Timers.hpp`**

#### FTimerManager

Delayed and repeated calls on the main thread, similar to the timer manager in Unreal Engine.

| Deklaracja | Opis |
| --- | --- |
| `static FTimerManager& Get()` |  |
| `FTimerHandle SetTimer(std::function<void()> callback, double rate, bool loop = false, double firstDelay = -1)` | Call a function after some seconds. *rate*: Seconds between calls. *loop*: Repeat until ClearTimer. *firstDelay*: Seconds to the first call. A negative value uses rate. |
| `template<class T> FTimerHandle SetTimer(T* object, void (T::*method)(), double rate, bool loop = false, double firstDelay = -1)` |  |
| `FTimerHandle SetTimerForNextTick(std::function<void()> callback)` |  |
| `void ClearTimer(FTimerHandle& handle)` | Stop a timer and reset the handle. Safe inside its own callback. |
| `void PauseTimer(FTimerHandle handle)` |  |
| `void UnPauseTimer(FTimerHandle handle)` |  |
| `bool IsTimerActive(FTimerHandle handle) const` |  |
| `double GetTimerRemaining(FTimerHandle handle) const` | Seconds until the next call, or -1. |
| `void Tick(double seconds)` | Advance time and run timers that are due. Late loops catch up, but at most 8 calls per tick. |
| `size_t Num() const` |  |
| `void Clear()` |  |

**`Core/Systems/TaskGraph.hpp`**

#### FTask

Work that may be waited for. Copies refer to the same task.

| Deklaracja | Opis |
| --- | --- |
| `bool IsValid() const` |  |
| `bool IsDone() const` |  |
| `void Wait() const` | Wait for the task and run other tasks meanwhile. Rethrows an exception of the task. |

#### FTaskGraph

Background tasks with dependencies.

| Deklaracja | Opis |
| --- | --- |
| `static FTask Run(const char* name, std::function<void()> work, std::initializer_list<FTask> after = {})` |  |
| `static FTask Run(const char* name, std::function<void()> work, const std::vector<FTask>& after)` |  |
| `static FTask RunOnMainThread(const char* name, std::function<void()> work, const std::vector<FTask>& after = {})` | Queue work for the main thread, such as calls that touch the GPU or widgets. |
| `static void PumpMainThread(double milliseconds = 2.0)` | Run queued main thread work for at most the given time. Call once per frame. |
| `static void WaitAll(const std::vector<FTask>& tasks)` |  |
| `static unsigned Threads()` |  |
| `static void Shutdown()` | Finish running tasks and stop the threads. A later Run starts them again. |

**`Core/Systems/Console.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EConsoleFlags { ConsoleNone = 0, ConsoleSave = 1, ConsoleReadOnly = 2, ConsoleCheat = 4 }` |  |

#### FConsole

Registry of variables and commands, and the place where typed lines are executed.

| Deklaracja | Opis |
| --- | --- |
| `static FConsole& Get()` |  |
| `void Command(const std::string& name, const std::string& help, std::function<void(const FArguments&)> run, uint8_t flags = ConsoleNone)` | Add a command. A second registration with the same name replaces the first. |
| `void RemoveCommand(const std::string& name)` |  |
| `IConsoleVariable* Find(const std::string& name) const` |  |
| `bool Execute(const std::string& line)` | Run one or more commands separated by semicolons. A variable name alone prints its value. A name with a value changes it. |
| `std::vector<std::string> Complete(const std::string& text, size_t limit = 12) const` | Names that start with or contain the text, best matches first. |
| `std::string HelpFor(const std::string& name) const` |  |
| `const std::vector<std::string>& History() const` | Lines entered by the user, oldest first. |
| `void Print(const std::string& text)` | Text shown in the console window. |
| `std::vector<std::string> Output() const` |  |
| `uint64_t OutputRevision() const` |  |
| `void ClearOutput()` |  |
| `bool LoadConfig(const std::string& path)` | Read "name = value" lines. Unknown names are kept and applied when the variable is created. |
| `bool SaveConfig(const std::string& path) const` | Write changed variables marked with ConsoleSave. Other lines of the file stay unchanged. |

#### IConsoleVariable

Setting that can be read by code and changed in the console or in a config file.

| Deklaracja | Opis |
| --- | --- |
| `const std::string& Name() const` |  |
| `const std::string& Help() const` |  |
| `const BppValue& Value() const` |  |
| `const BppValue& Default() const` |  |
| `uint8_t Flags() const` |  |
| `bool Set(const BppValue& next)` | Convert, clamp and store. Returns true when the value changed. |
| `void OnChanged(std::function<void(const BppValue&)> callback)` | Called after every change on the thread that changed the value. |
| `void Store(const BppValue& next) = 0` |  |

#### TConsoleVariable

`class TConsoleVariable : public IConsoleVariable`

Typed console variable. Reading costs the same as reading a plain variable.

| Deklaracja | Opis |
| --- | --- |
| `const T& operator*() const` |  |
| `const T& Get() const` |  |
| `TConsoleVariable& operator=(const T& next)` |  |
| `void Store(const BppValue& next)` |  |

**`Core/Systems/Profiler.hpp`**

#### FProfileStat

Time spent in one named scope during a frame.

| Deklaracja | Opis |
| --- | --- |
| `const char* Name = ""` |  |
| `uint32_t Calls = 0` |  |
| `int Depth = 0` |  |
| `double Milliseconds = 0` | Last complete frame. |
| `double Average = 0` | Smoothed over about 30 frames. |
| `double Peak = 0` | Highest value since the last Reset. |

#### FProfiler

Low-overhead CPU profiler. Scopes cost two timer reads and are skipped completely while the profiler is off. Every thread writes into its own buffer. Names must be string literals, because only the pointer is stored.

| Deklaracja | Opis |
| --- | --- |
| `static FProfiler& Get()` |  |
| `void SetEnabled(bool enabled)` |  |
| `bool IsEnabled() const` |  |
| `void BeginFrame()` | Close the previous frame and collect its scopes. Call once per frame on the main thread. |
| `std::vector<FProfileStat> Stats() const` | Scopes of the main thread in call order. |
| `std::vector<float> FrameTimes() const` | Milliseconds of recent frames, oldest first. |
| `double FrameMilliseconds() const` |  |
| `double Percentile(double share) const` | Frame time that the given share of recent frames did not exceed, for example 0.99. |
| `void Reset()` |  |
| `void SetCounter(const char* name, double value)` | Named number shown next to the timings, such as draw calls. |
| `std::vector<std::pair<std::string, double>> Counters() const` |  |
| `void BeginCapture()` | Record every scope of all threads until EndCapture. |
| `bool EndCapture(const std::string& path)` | Save the capture for chrome://tracing or ui.perfetto.dev. |
| `bool IsCapturing() const` |  |
| `void Push(const char* name)` |  |
| `void Pop()` |  |
| `static uint64_t Now()` |  |
| `static double ToMilliseconds(uint64_t ticks)` |  |

#### FProfileScope

Measures the enclosing block.

#### FStatCounter

Number or time that is added up during a frame and shown in the Statistics editor. Unlike BPP_PROFILE_SCOPE it counts on every thread and needs no lock, so it may stand inside of a parallel loop. A time is the sum of all threads. Nothing is counted while the profiler is off.

| Deklaracja | Opis |
| --- | --- |
| `FStatCounter(const char* name, bool time = false)` | *name*: A string literal. Counters with the same name are shown as one. |
| `void Add(int64_t amount)` |  |

**`Core/Systems/Memory.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `template<class T> using TArenaVector = std::vector<T, TArenaAllocator<T>>` | List that takes its memory from an arena: TArenaVector<AActor*> Near(GetWorld()->GetFrameArena()); |

#### FArena

Memory for data that lives until the end of a frame or a task. Allocation only moves a pointer. Reset keeps the blocks, so a warm arena never calls the heap.

| Deklaracja | Opis |
| --- | --- |
| `void* Allocate(size_t bytes, size_t alignment = alignof(std::max_align_t))` |  |
| `template<class T, class... Args> T* New(Args&&... args)` | Create an object. Its destructor runs in Reset, or never for trivial types. |
| `template<class T> T* NewArray(size_t count)` |  |
| `void Reset()` |  |
| `size_t Capacity() const` |  |

#### FArena::Scope

Releases everything allocated after it was created.

| Deklaracja | Opis |
| --- | --- |
| `Scope(FArena& arena)` |  |

#### TArenaAllocator

Lets containers of the standard library use an arena. Memory of a vector that grew is free again only after Reset.

| Deklaracja | Opis |
| --- | --- |
| `FArena* Arena` |  |
| `template<class U> TArenaAllocator(const TArenaAllocator<U>& other)` |  |
| `T* allocate(size_t count)` |  |
| `void deallocate(T*, size_t)` |  |
| `template<class U> bool operator==(const TArenaAllocator<U>& other) const` |  |
| `template<class U> bool operator!=(const TArenaAllocator<U>& other) const` |  |

#### FHandle

Stable reference to a pool object. It stops resolving when the object is removed.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Index = UINT32_MAX, Generation = 0` |  |
| `operator bool() const` |  |
| `bool operator==(const FHandle& o) const` |  |
| `bool operator!=(const FHandle& o) const` |  |

#### TPool

Objects of one type in blocks of 64. Addresses never change and removed places are reused. Handles detect use after removal.

| Deklaracja | Opis |
| --- | --- |
| `template<class... Args> FHandle Add(Args&&... args)` |  |
| `bool Remove(FHandle handle)` |  |
| `T* Get(FHandle handle)` |  |
| `const T* Get(FHandle handle) const` |  |
| `template<class F> void ForEach(F&& visit)` | Visit objects in memory order. The callback may remove the visited object. |
| `void Clear()` |  |
| `size_t Num() const` |  |

**`Core/Systems/Parallel.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `template<class F> void ParallelFor(int32_t Count, F&& Body, int32_t BatchSize = 64)` | Run Body(i) for every i below Count on several threads and wait for the end. |
| `template<class T, class M, class C> T ParallelReduce(int32_t Count, const T& Start, M&& Map, C&& Combine, int32_t BatchSize = 256)` | Combine Map(i) for every i below Count, for example a sum or the nearest object. |

#### TSoaArray

Many equal things without an object for each: every member has an array of its own. A loop reads only the members it needs, which is several times faster than walking over large objects.

| Deklaracja | Opis |
| --- | --- |
| `size_t Add(T... values)` |  |
| `void RemoveSwap(size_t index)` | The last element takes the place of the removed one, so the order changes. |
| `void Reserve(size_t count)` |  |
| `void Clear()` |  |
| `size_t Num() const` |  |
| `template<size_t I> auto* Column()` | All values of one member. Add may move the array. |
| `template<size_t I> const auto* Column() const` |  |
| `template<size_t I> auto& Get(size_t index)` |  |
| `template<size_t I> const auto& Get(size_t index) const` |  |

#### TSpscQueue

Queue between exactly one thread that adds and one thread that takes, without locks.

| Deklaracja | Opis |
| --- | --- |
| `TSpscQueue(size_t capacity)` | *capacity*: Rounded up to a power of two. |
| `bool Push(T&& value)` | False when the queue is full. The value is then unchanged. |
| `bool Push(const T& value)` |  |
| `bool Pop(T& value)` |  |
| `size_t Num() const` | Exact only while neither side works. |
| `size_t Capacity() const` |  |

**`Core/Systems/SpatialGrid.hpp`**

#### FSpatialGrid

Finds points near a place without looking at all of them. Space is divided into cubes, and each cube has a list of its points. Moving a point inside of its cube costs almost nothing. IDs should be small numbers, because they are used as an index. Choose a cell of about the usual search radius.

| Deklaracja | Opis |
| --- | --- |
| `static uint32_t None = UINT32_MAX` |  |
| `void Set(uint32_t id, glm::vec3 position)` | Add a point or move it. |
| `void Remove(uint32_t id)` |  |
| `void Clear()` |  |
| `bool Has(uint32_t id) const` |  |
| `glm::vec3 Position(uint32_t id) const` |  |
| `size_t Num() const` |  |
| `template<class F> void InRadius(glm::vec3 center, float radius, F&& visit) const` | Call visit(id, squared distance) for every point in a ball. The order is not defined. |
| `template<class F> uint32_t Nearest(glm::vec3 center, float maxDistance, F&& accept) const` | Nearest point that accept(id) allows, or None. The lower ID wins a tie. |
| `uint32_t Nearest(glm::vec3 center, float maxDistance) const` |  |

**`Core/Systems/FileWatcher.hpp`**

#### FFileWatcher

Reports files changed inside a folder. Windows sends the changes, so nothing is scanned. Call Poll on the thread that should receive the callback.

| Deklaracja | Opis |
| --- | --- |
| `FFileWatcher(const std::string& folder, std::function<void(const std::string&)> changed, bool recursive = true)` | *changed*: Receives the path relative to the folder, with forward slashes. |
| `bool IsValid() const` |  |
| `void Poll()` | Deliver changes that are complete. Programs save a file in several steps, so a path is reported once it was quiet for 150 ms. |

**`Core/Json.hpp`**

#### FJson

Small JSON document for tool files such as build/Reflection.json. Members keep their order. Reading a missing member returns a null value, so callers need no existence checks.

| Deklaracja | Opis |
| --- | --- |
| `enum EKind { Null, Bool, Number, String, Array, Object }` |  |
| `static FJson Array()` |  |
| `static FJson Object()` |  |
| `EKind Kind() const` |  |
| `bool IsNull() const` |  |
| `bool IsArray() const` |  |
| `bool IsObject() const` |  |
| `bool AsBool(bool fallback = false) const` |  |
| `double AsNumber(double fallback = 0) const` |  |
| `const std::string& AsString() const` |  |
| `size_t Size() const` |  |
| `const FJson& operator[](size_t index) const` |  |
| `const FJson& operator[](const char* key) const` |  |
| `const std::vector<std::pair<std::string, FJson>>& Items() const` | Name and value of every member. Names are empty in arrays. |
| `void Add(FJson value)` |  |
| `void Set(const std::string& key, FJson value)` |  |
| `std::string ToString(int indent = 2) const` |  |
| `static bool Parse(const std::string& source, FJson& out, std::string* error = nullptr)` |  |
| `static bool Load(const std::string& path, FJson& out, std::string* error = nullptr)` |  |
| `bool Save(const std::string& path) const` |  |

**`Core/Containers/array.hpp`**

#### TArray

Dynamic contiguous array container modeled after Unreal Engine's TArray. Automatically manages raw heap memory via custom allocators, capacity growth, placement-new construction, and manual element destruction. @tparam ElementType Type of elements stored in the container.

| Deklaracja | Opis |
| --- | --- |
| `TArray(const TArray& Other)` | Copy constructor performing a deep copy of all active elements. *Other*: Source array to copy from. |
| `TArray(TArray&& Other) noexcept` | Move constructor transferring buffer ownership without heap allocations. *Other*: Source array to move from (left in a valid empty state). |
| `TArray& operator=(const TArray& Other)` | Copy assignment operator performing a deep copy of all active elements. *Other*: Source array to copy from. Returns: Reference to this array. |
| `TArray& operator=(TArray&& Other) noexcept` | Move assignment operator transferring buffer ownership without heap allocations. *Other*: Source array to move from (left in a valid empty state). Returns: Reference to this array. |
| `bool add(const ElementType& Item)` | Appends a copy of an item, growing capacity only when necessary. *Item*: Constant reference to the element to copy into the array. Returns: true if the element was appended, false on allocation failure. |
| `bool add(ElementType&& Item)` | Appends an item by moving it, growing capacity only when necessary. *Item*: Rvalue reference to the element to move into the array. Returns: true if the element was appended, false on allocation failure. |
| `template<typename... ArgsType> int32 emplace(ArgsType&&... Args)` | Constructs a new element in-place at the end of the array. @tparam ArgsType Types of constructor arguments forwarded to ElementType. *Args*: Arguments forwarded to construct the new element. Returns: Index of the new element, or -1 on allocation failure. |
| `void removeat(int32 Index)` | Removes an element at the given index and shifts subsequent elements left. *Index*: Zero-based index of the element to remove. |
| `void removeatswap(int32 Index)` | Removes an element at the given index in O(1) time by swapping it with the last element. @note Does not preserve the relative order of elements. *Index*: Zero-based index of the element to remove. |
| `void pop()` | Removes and destroys the last element in the array if non-empty. |
| `void empty()` | Destroys all elements and frees allocated heap memory. |
| `void reset()` | Destroys all active elements while retaining the allocated capacity. This is the appropriate operation for a reusable queue: its size becomes zero, but ArrayMax and the heap buffer are preserved for subsequent appends. |
| `void reserve(int32 Number)` | Preallocates heap memory to hold at least the specified number of elements. *Number*: Minimum capacity to reserve. |
| `void setnum(int32 NewNum)` | Resizes the array to contain NewNum elements, constructing or destroying as needed. *NewNum*: Target number of active elements. |
| `bool isvalidindex(int32 Index) const` | Checks if a given index is within the valid bounds of the array. *Index*: Zero-based index to test. Returns: true if 0 <= Index < Num(), false otherwise. |
| `int32 num() const` | Returns: Current number of active elements in the array. |
| `int32 Max() const` | Returns: Total number of elements the currently allocated buffer can hold. |
| `bool isempty() const` | Returns: true if the array contains no active elements, false otherwise. |
| `ElementType* getdata()` | Returns: Raw pointer to the underlying contiguous data buffer. |
| `const ElementType* getdata() const` | Returns: Const raw pointer to the underlying contiguous data buffer. |
| `ElementType& operator[](int32 Index)` | Accesses an element by index without bounds checking. *Index*: Zero-based index of the element. Returns: Reference to the element at Index. |
| `const ElementType& operator[](int32 Index) const` | Accesses a const element by index without bounds checking. *Index*: Zero-based index of the element. Returns: Const reference to the element at Index. |
| `ElementType& last(int32 IndexFromTheEnd = 0)` | Returns a reference to an element relative to the end of the array. *IndexFromTheEnd*: Offset from the last element (0 returns the very last element). Returns: Reference to the requested element. |
| `const ElementType& last(int32 IndexFromTheEnd = 0) const` | Returns a const reference to an element relative to the end of the array. *IndexFromTheEnd*: Offset from the last element (0 returns the very last element). Returns: Const reference to the requested element. |
| `int32 find(const ElementType& Item) const` | Searches for the first occurrence of an item in the array. *Item*: Element value to search for. Returns: Zero-based index of the found element, or -1 if not found. |
| `bool contains(const ElementType& Item) const` | Checks whether the array contains a specific element. *Item*: Element value to search for. Returns: true if the element exists in the array, false otherwise. |
| `ElementType* begin()` | Returns: Pointer to the first element (for range-based for loops). |
| `ElementType* end()` | Returns: Pointer past the last active element (for range-based for loops). |
| `const ElementType* begin() const` | Returns: Const pointer to the first element (for range-based for loops). |
| `const ElementType* end() const` | Returns: Const pointer past the last active element (for range-based for loops). |

#### RingArray

| Deklaracja | Opis |
| --- | --- |
| `bool Push(const ElementType& item)` |  |
| `bool Push(ElementType&& item)` |  |
| `bool Pop(ElementType& outItem)` |  |
| `uint32_t Size() const` |  |
| `uint32_t Capacity() const` |  |

#### Keymapfinder

Custom open-addressing hash map (replacement for std::unordered_map) backed by NwxAlocateHeap / NwxFreeHeap.

| Deklaracja | Opis |
| --- | --- |
| `Keymapfinder& operator=(const Keymapfinder& Other)` |  |
| `Keymapfinder& operator=(Keymapfinder&& Other) noexcept` |  |
| `template<typename ValArg> ValueType* Insert(const KeyType& Key, ValArg&& Value)` |  |
| `ValueType& operator[](const KeyType& Key)` |  |
| `ValueType* Find(const KeyType& Key)` |  |
| `const ValueType* Find(const KeyType& Key) const` |  |
| `bool Contains(const KeyType& Key) const` |  |
| `bool Remove(const KeyType& Key)` |  |
| `void Clear()` |  |
| `void Empty()` |  |
| `int32 Num() const` |  |
| `bool IsEmpty() const` |  |
| `Iterator begin()` |  |
| `Iterator end()` |  |
| `ConstIterator begin() const` |  |
| `ConstIterator end() const` |  |

#### Keymapfinder::Pair

| Deklaracja | Opis |
| --- | --- |
| `KeyType Key` |  |
| `ValueType Value` |  |

#### Keymapfinder::Iterator

| Deklaracja | Opis |
| --- | --- |
| `Iterator(Slot* InSlots, int32 InIdx, int32 InLimit)` |  |
| `Pair& operator*() const` |  |
| `Pair* operator->() const` |  |
| `Iterator& operator++()` |  |
| `bool operator==(const Iterator& Other) const` |  |
| `bool operator!=(const Iterator& Other) const` |  |

#### Keymapfinder::ConstIterator

| Deklaracja | Opis |
| --- | --- |
| `ConstIterator(const Slot* InSlots, int32 InIdx, int32 InLimit)` |  |
| `const Pair& operator*() const` |  |
| `const Pair* operator->() const` |  |
| `ConstIterator& operator++()` |  |
| `bool operator==(const ConstIterator& Other) const` |  |
| `bool operator!=(const ConstIterator& Other) const` |  |

**`Core/Core.h`**

| Deklaracja | Opis |
| --- | --- |
| `enum WinResult { FILE_SUCES = 0, FILE_FAILURE_CREATEFILEA = 1, FILE_WRONG_SIZE = 2, FILE_READ_FAILURE = 3, FILE_MAPPING_FAILURE = 4, FILE_MAPPING_VIEW_FAILURE = 5, FILE_EMPTY = 6, HEAP_SUCES = 12, HEAP_FAILURE_HEAP_HA...` |  |
| `void Nwxinit(WinResult* result = nullptr)` |  |
| `void NwxDestroy()` |  |
| `enum Type { Default, Hand, Crosshair, TextEdit, ResizeAll, ResizeWidth, ResizeHeight }` |  |
| `HINSTANCE hInstance = GetModuleHandle(NULL)` |  |
| `HWND NwxCreateWindow(uint32_t width, uint32_t height, const WCHAR* title)` |  |
| `HWND NwxCreateToolWindow(HWND owner, int width, int height, WNDPROC proc, void* context)` |  |
| `unsigned NwxWorkerLimit()` |  |
| `unsigned NwxWorkers()` |  |
| `void NwxSetWorkers(unsigned n)` |  |
| `void NwxParallel(unsigned count,void (*run)(void*,unsigned),void* data)` |  |
| `template<class F> void NwxFor(unsigned count,F fn)` |  |
| `void GetWindowSize(HWND window, uint32_t* width, uint32_t* height)` |  |
| `void NwxDestroyWindow(HWND hwnd)` |  |
| `std::string NwxReadFile(const std::string& filename, WinResult* result = nullptr)` |  |
| `MappedView NwxReadfileMapped(const std::string& filename, WinResult* result = nullptr)` |  |
| `bool NwxWriteFile(const std::string& filename, const void* data, size_t size)` |  |
| `uint32_t getfilesize(const std::string& filename, WinResult* result = nullptr)` |  |
| `void NwxPollEvents()` |  |
| `HANDLE NwxCreateThread(DWORD& id, void* func, LPVOID data = nullptr, WinResult* result = nullptr)` |  |
| `void NwxWaitforThread(HANDLE Thread, int time = 0xFFFFFFFF)` |  |
| `bool NwxCloseThread(HANDLE Thread)` |  |
| `void NwxThreadEnterCS(LPCRITICAL_SECTION data)` |  |
| `void NwxThreadLeaveCS(LPCRITICAL_SECTION data)` |  |
| `HANDLE NwxGetCurrentThread()` |  |
| `int NwxSetIdealCoreToThread(HANDLE Thread, int coreIndex)` |  |

#### Rect

| Deklaracja | Opis |
| --- | --- |
| `int16_t left[2]` |  |
| `int16_t top[2]` |  |
| `int16_t right[2]` |  |
| `int16_t bottom[2]` |  |

#### MappedView

| Deklaracja | Opis |
| --- | --- |
| `const char* data = nullptr` |  |
| `size_t size = 0` |  |
| `operator std::string_view() const` |  |
| `char operator[](size_t index) const` |  |
| `operator bool() const` |  |

### Renderer i tekstury

**`Engine/Engine.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EPresentMode { Automatic, VSync, Immediate }` | How the picture waits for the monitor. |
| `enum BppEngineout { ENGINE_SUCES_EXIT = 0 }` | Result codes returned by engine initialization. |
| `std::unordered_map<int, void*> functions` |  |

#### UniformBufferObject

| Deklaracja | Opis |
| --- | --- |
| `glm::mat4 view` |  |
| `glm::mat4 proj` |  |
| `glm::vec4 lightPositionRange[8]{}` |  |
| `glm::vec4 lightColorPower[8]{}` |  |
| `glm::ivec4 sceneInfo{0, -1, 0, 0}` |  |
| `glm::vec4 shading{0.18f, 1.0f, 0.24f, 0.0f}` |  |
| `glm::vec4 sunDirection{.5f, 1.f, .3f, 1.f}` |  |
| `glm::vec4 sunColor{1.f}` |  |
| `glm::vec4 skyTop{.12f, .28f, .62f, 0.f}` |  |
| `glm::vec4 skyHorizon{.62f, .74f, .85f, 1.2f}` |  |
| `glm::vec4 skyGround{.16f, .15f, .14f, 0.f}` |  |
| `glm::vec4 fogColor{.6f, .7f, .8f, 0.f}` |  |
| `glm::vec4 fogShape{0.f}` |  |
| `glm::vec4 eye{0.f}` |  |
| `glm::mat4 shadowMatrix[4]{}` |  |
| `glm::vec4 shadowEnd{0.f}` |  |
| `glm::vec4 shadowInfo{0.f}` |  |

#### CullingView

Camera values used to skip hidden objects and to choose their level of detail.

| Deklaracja | Opis |
| --- | --- |
| `std::array<glm::vec4, 6> planes{}` | Normalized frustum planes. |
| `uint32_t objects = 0` |  |
| `float pixelsPerUnit = 0` | Height in pixels of one unit at distance 1. |
| `float lodPixels = 1` | Largest visible error of a simplified mesh. 0 always draws the full mesh. |
| `float minPixels = .5f` | Smaller objects are not drawn. 0 draws everything. |
| `glm::vec4 camera{0}` | Position; w is 1 for a perspective and 0 for a parallel projection. |

#### SceneStats

What culling left of the scene, a few frames ago.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t objects = 0, visible = 0` |  |
| `uint64_t triangles = 0, fullTriangles = 0` |  |
| `std::array<uint32_t, MaxMeshLods> lods{}` |  |
| `uint32_t hidden = 0` | Objects inside the view that were skipped because others cover them. |
| `uint64_t hiddenTriangles = 0` |  |

#### BppEngine

`class BppEngine : public ITextEngine`

Owns the Vulkan device, swapchain, pipelines, and HUD resources.

| Deklaracja | Opis |
| --- | --- |
| `FEventFlags flags` |  |
| `ObjectBuffers objbuffers` |  |
| `void submitGeometry(VkDeviceSize vertices,VkDeviceSize indices,VkDeviceSize vertexTarget=0,VkDeviceSize indexTarget=0)` | Copies vertices and indices from the staging buffer to the given places. |
| `struct { std::unordered_map<const BPP::Mesh::Cooked*, FUploadedMesh> meshes; uint32_t vertices = 0, indices = 0; } geometry` |  |
| `uint32_t objectscount` |  |
| `HWND window` |  |
| `uint64_t frameCounter = 0` |  |
| `uint64_t nextHudRefresh = UINT64_MAX` |  |
| `std::vector<uint32_t> retainedImages` |  |
| `uint32_t uploadHudTexture(const void*,uint32_t,uint32_t,uint32_t,bool rgba)` |  |
| `VkInstance instance` |  |
| `VkSurfaceKHR surface` |  |
| `VkPhysicalDevice phyDevice` |  |
| `VkDevice device` |  |
| `VkSwapchainKHR swapChain` |  |
| `std::vector<VkImageView> swapChainImageViews` |  |
| `std::vector<VkImage> swapChainImages` |  |
| `VkFormat swapChainImageFormat` |  |
| `VkExtent2D swapChainExtent` |  |
| `VkDescriptorSetLayout descriptorSetLayout` |  |
| `VkPipelineLayout graphicspipelineLayout = VK_NULL_HANDLE` |  |
| `VkPipeline graphicsPipeline = VK_NULL_HANDLE` |  |
| `VkPipelineLayout hudPipelineLayout = VK_NULL_HANDLE` |  |
| `VkPipeline hudPipeline = VK_NULL_HANDLE` |  |
| `std::vector<VkCommandBuffer> computeCmdBuffers` |  |
| `VkDescriptorSetLayout computeDescriptorSetLayout = VK_NULL_HANDLE` |  |
| `std::vector<VkDescriptorSet> computeDescriptorSets` |  |
| `VkPipelineLayout computePipelineLayout` |  |
| `VkPipeline computePipeline` |  |
| `VkPipelineCache pipelineCache = VK_NULL_HANDLE` |  |
| `BPP::Mesh::Library meshLibrary` |  |
| `FGpuProfiler gpuProfiler` |  |
| `FLodVertices lodVertices` | Vertices for smooth levels of detail. |
| `FSceneOverlay overlay` | Shapes on top of the scene, used by Edit Mode. |
| `FParticleRenderer particles` | Fire, smoke and sparks. UWorld fills the list during Play. |
| `bool collectSceneStats = true` | Counted by the culling pass itself, so it costs almost nothing. |
| `SceneStats sceneStats` |  |
| `VkCommandPool commandPool` |  |
| `std::vector<VkCommandBuffer> commandBuffers` |  |
| `VkDescriptorPool descriptorPool` |  |
| `std::vector<VkDescriptorSet> descriptorSets` |  |
| `EAntiAliasingMode aaMode = EAntiAliasingMode::Scene` |  |
| `EPresentMode presentMode = EPresentMode::Automatic` | Change it and set Event::WindowResize to build a new swapchain. |
| `glm::vec3 clearColor{0.012f, 0.016f, 0.023f}` |  |
| `FSceneTargets targets` | Images of the scene with anti-aliasing and render scale, see r.MSAA, r.FXAA, r.RenderScale and r.DynamicResolution. |
| `FShadowMaps shadows` |  |
| `MsaaPass msaa` |  |
| `std::vector<VkBuffer> uniformBuffers` |  |
| `std::vector<VkDeviceMemory> uniformBuffersMemory` |  |
| `std::vector<void*> uniformBuffersMapped` |  |
| `std::vector<VkSemaphore> imageAvailableSemaphores` |  |
| `std::vector<VkFence> inFlightFences` |  |
| `std::vector<VkSemaphore> renderFinishedSemaphores` |  |
| `VkSampler textureSampler` |  |
| `std::vector<VkImage> textureImages` |  |
| `ImageHeap imageHeap` |  |
| `FFrameUploader uploader` | Memory for copies that belong to a frame. |
| `FTextureStreamer textures` | Textures from files, with the levels that are visible. |
| `FOcclusionCuller occlusion` |  |
| `std::vector<VkDeviceMemory> textureImagesMemory` |  |
| `std::vector<VkImageView> textureImageViews` |  |
| `VkQueue presentQueue` |  |
| `VkQueue graphicsQueue` |  |
| `VkQueue transferQueue` |  |
| `VkCommandPool transferCommandPool` |  |
| `uint32_t maxTextureCount = 3000` |  |
| `BPP::FontAtlas hudFontAtlas` |  |
| `uint32_t windowIcons = UINT32_MAX` | Texture of BPP::Slate::FIconAtlas. |
| `uint32_t initEngine(std::vector<Object>& objects, const BPP::HudDraw& hud)` | Initializes Vulkan resources and uploads scene and HUD geometry. |
| `void recordCommandBuffer(VkCommandBuffer commandBuffer, uint32_t imageIndex, uint32_t currentFrame)` | Records the scene, the pass that shows it, and the interface for one swapchain image. |
| `void setFrameUniforms(uint32_t frame, UniformBufferObject ubo)` | Writes camera, light and sky of a frame, and decides which shadow maps are drawn. Call it before recordCommandBuffer. |
| `VkCommandBuffer recordCulling(uint32_t frame, const CullingView& view)` | Records the compute pass that fills the indirect draw commands of a frame. Call it after recordCommandBuffer and submit it before the scene. |
| `void recswapchain()` | Recreates swapchain-dependent resources after a resize. |
| `uint32_t loadCachedTextureFromGPU(const std::string& filepath)` | Loads a BC7 texture and returns its ID, or UINT32_MAX on failure. Larger levels follow when they are visible. A file is loaded once. |
| `void unloadTextureFromGPU(uint32_t textureID)` | Releases a texture while preserving the IDs of other textures. |
| `uint32_t uploadFontTexture(const void* pixelData, uint32_t width, uint32_t height, uint32_t existingTextureID)` | Uploads or replaces an R8 font texture and returns its texture ID. |
| `void updateObjects(const std::vector<Object>& objects)` | Uploads object records and their indirect draw commands. |
| `void rebuildScene(std::vector<Object>& objects, const BPP::HudDraw& hud)` |  |
| `bool updateMesh(uint32_t index, const std::vector<Vertex>& vertices)` | Replaces the vertices of one object from the next frame on, without a pause and without a rebuild of the scene. The object must have been uploaded with Object::editing, and the number of vertices must be the same. Position, radius and texture are changed with updateObjects. Returns: False if rebuildScene is needed. |
| `bool updateLodSettings(const std::vector<Object>& objects)` | Takes over changed Object::lod values: distances, bias, forced level and largest distance. Returns: False if other levels are needed, or if objects were added or removed. rebuildScene is needed then. |
| `int currentLod(uint32_t index) const` | Level of an object for the camera of the last frame, or -1 if it is hidden, too small or too far away. It does not look for objects outside of the view or behind others. Close to a limit the GPU may still draw the neighbouring level. |
| `const BPP::Mesh::Cooked* drawnMesh(uint32_t index) const` | The levels that are drawn for an object. Null for an unknown one. Large meshes have only one until the others are ready. |
| `bool meshesReady()` | True after levels of detail were prepared in the background, or when the console or a game changed how they are made. The next rebuildScene uses them. |
| `void markTranslucent(std::vector<ObjectData>& objects)` | Marks objects with translucent textures for the culling pass. |
| `bool hasTranslucent = false` |  |
| `void requestInterfaceTextures()` | Tells the streamer how large textures appear in the interface. |
| `VkRect2D editorViewport{}` |  |
| `void updateHud(const BPP::HudDraw& hud)` | Rebuilds and uploads HUD geometry for the current swapchain extent. |
| `bool reloadShaders()` | Compiles changed shaders and replaces the pipelines. The old ones stay when a shader has an error. |
| `void cleanup()` | Releases the engine's GPU resources in dependency order. |

#### BppEngine::FUploadedMesh

Meshes in the vertex and index buffer. New ones are added at the end, so most changes copy little.

| Deklaracja | Opis |
| --- | --- |
| `BPP::Mesh::Library::FMesh mesh` |  |
| `uint32_t vertex = 0, index = 0` |  |

**`Engine/Objects/Objects.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `extern uint32_t worldVertexCount` | Number of world-geometry vertices uploaded to the GPU. |
| `extern uint32_t worldIndexCount` | Number of world-geometry indices uploaded to the GPU. |
| `extern uint32_t hudIndexCount` | Number of HUD indices uploaded to the GPU. |
| `struct alignas(16) ObjectData` | Per-object data consumed by the GPU. |
| `enum EMaterialFlags { MaterialNoShadow = 1, MaterialReceivesNoShadow = 2 }` |  |
| `struct alignas(16) ObjectMaterial` | Look of a surface. The default shows the texture without a highlight. |
| `enum BufforErorSuces { BUFFOR_SUCES_PASS = 0, BUFFOR_MEMORY_PROPERTIS_ERROR = UINT32_MAX, BUFFOR_MEMORY_ALLOCATE_ERROR = 10, BUFFOR_CREATE_ERROR = 2 }` | Result codes returned by GPU buffer creation helpers. |
| `VkVertexInputBindingDescription getBindingDescription()` | Returns the vertex binding description for world geometry. |
| `std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions()` | Returns the vertex attribute descriptions for world geometry. |
| `void destroyobjectsbuffers(VkDevice device, ObjectBuffers& objbuffers)` | Releases the GPU buffers and memory stored in ObjectBuffers. *device*: Vulkan device that owns the buffers. *objbuffers*: Buffers to destroy. |
| `void createbuffers( VkDevice device, VkPhysicalDevice pshydevice, std::vector<Object>& objects, const BPP::HudDraw& hud, ObjectBuffers& objbuffers, uint32_t objectscount, FVector2D screenSize, VkCommandPool transferCo...` | Builds and uploads world, HUD, and indirect object buffers. *device*: Vulkan device used to create and upload buffers. *pshydevice*: Physical device used to select memory types. *objects*: Scene objects whose geometry will be uploaded. *hud*: HUD widget tree to render. *objbuffers*: Destination GPU buffer collection. *objectscount*: Number of scene objects. *screenSize*: Dimensions of the render area. *transferCommandPool*: Command pool used for transfer commands. *transferQueue*: Queue used to submit transfer commands. *engine*: Engine providing buffer creation operations. |
| `void uploadHudBuffers(BppEngine& engine, const BPP::HudDraw& hud, FVector2D screenSize)` |  |

#### Vertex

One world-space vertex with packed normal and half-float UV coordinates.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 pos` | Local 3D position. |
| `uint32_t Normal` | Packed normal in VK_FORMAT_A2B10G10R10_UNORM_PACK32. |
| `hvec2 uv` |  |

#### ObjectBounds

Box around the mesh of an object in local units, read by the culling passes.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 low{0.f}` |  |
| `uint32_t turnsToCamera = 0` | Icons turn to the camera, so only their radius is used. |
| `glm::vec3 high{0.f}` |  |
| `uint32_t lod = 0` | Forced level, transition and largest distance, see BPP::Mesh::MakeLodTable. |

#### ObjectBuffers

GPU buffers used for vertices, indices, and indirect object data.

| Deklaracja | Opis |
| --- | --- |
| `std::array<VkBuffer, 4> vertexBuffers{}` | Vertex buffers owned by this set. |
| `std::array<VkBuffer, 4> indexBuffers{}` | Index buffers owned by this set. |
| `std::array<VkDeviceMemory, 4> vertexBuffersMemory{}` | Device memory backing the vertex buffers. |
| `std::array<VkDeviceMemory, 4> indexBuffersMemory{}` | Device memory backing the index buffers. |
| `VkBuffer ObjectDataBuffer = VK_NULL_HANDLE` | Buffer containing object data and levels of detail. |
| `VkDeviceMemory ObjectDataBufferMemory = VK_NULL_HANDLE` | Device memory backing ObjectDataBuffer. |
| `static uint32_t FrameSlots = 3` | Frames that may be processed by the GPU while the next one is prepared. |
| `VkDeviceSize objectDataOffset = 0` | Byte offset of object data within the region of one frame. |
| `VkDeviceSize objectStride = 0` | Every frame has its own commands and object data, so no update waits for the GPU. |
| `VkDeviceSize lodOffset = 0` | Byte offset of the levels of detail within the region of one frame. |
| `std::vector<ObjectData> objectData` | Current object data. Copied to the region of a frame when the frame begins. |
| `std::vector<ObjectBounds> bounds` | One box per object, copied together with the object data. |
| `VkDeviceSize boundsOffset = 0` |  |
| `std::vector<ObjectMaterial> materials` | One material per object, copied together with the object data. |
| `VkDeviceSize materialOffset = 0` |  |
| `std::vector<MeshLod> lods` | Eight levels per object with the values that choose them. They rarely change, so they are copied on their own. |
| `std::array<bool, FrameSlots> lodsPending{}` |  |
| `std::vector<FLodSettings> lodSettings` | Settings and mesh of every object, and the console variables that were used for the levels. |
| `std::vector<std::shared_ptr<const BPP::Mesh::Cooked>> meshes` |  |
| `BPP::Mesh::FLodGlobals lodGlobals` |  |
| `std::vector<Vertex_hud> hudVertexData` |  |
| `std::vector<uint16_t> hudIndexData` |  |
| `std::array<uint32_t, FrameSlots> hudIndexCounts{}` |  |
| `std::array<bool, FrameSlots> objectsPending{}, hudPending{}` | Frames that still hold old data. |
| `VkBuffer staging{}` |  |
| `VkDeviceMemory stagingMemory{}` |  |
| `VkDeviceSize stagingCapacity{},vertexCapacity{},indexCapacity{},objectCapacity{}` |  |
| `void *stagingMap{}, *objectMap{}` |  |
| `VkBuffer drawBuffer = VK_NULL_HANDLE` | Written by the GPU: three draw commands per object, then one state value per object. See compute.comp. |
| `VkDeviceMemory drawMemory = VK_NULL_HANDLE` |  |
| `VkDeviceSize drawCapacity = 0, stateOffset = 0` |  |
| `bool stateChanged = false` | The state belongs to other objects and has to be cleared. |
| `VkBuffer statsBuffer = VK_NULL_HANDLE` | Counters of the culling pass, one block of StatsStride bytes per frame. |
| `VkDeviceMemory statsMemory = VK_NULL_HANDLE` |  |
| `VkDeviceSize statsCapacity = 0` |  |
| `void* statsMap = nullptr` |  |
| `static VkDeviceSize StatsStride = 256` |  |
| `std::vector<FPlace> places` |  |
| `std::vector<float> textureDensity` | Texture repeats per local unit of every object. |
| `uint64_t fullTriangles = 0` |  |
| `std::array<void*, FrameSlots> hudVertices{}, hudIndices{}` | Interface buffers use the slots 1 to FrameSlots of vertexBuffers and indexBuffers. |
| `void reserveStaging(VkDevice device,VkPhysicalDevice physical,VkDeviceSize bytes)` | Reserve coherent upload storage on the render thread. |
| `std::array<VkDeviceSize, FrameSlots> hudVertexCapacity{}, hudIndexCapacity{}` |  |
| `void Flush(VkDevice device, VkPhysicalDevice physical, uint32_t frame)` | Copy waiting changes to a frame. The GPU must have finished with it. |

#### ObjectBuffers::FPlace

Where the mesh of every object lies in the vertex and index buffer.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t vertex = 0, index = 0, vertices = 0, indices = 0` |  |
| `bool own = false` |  |

#### DrawIndexedIndirectCommand

Vulkan indirect indexed-draw command.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t indexCount` | Number of indices to draw. |
| `uint32_t instanceCount` | Number of instances to draw. |
| `uint32_t firstIndex` | Index of the first index in the index buffer. |
| `uint32_t vertexOffset` | Base vertex offset. |
| `uint32_t firstInstance` | Index of the first instance. |

#### Object

Scene object containing its CPU-side mesh and draw data.

| Deklaracja | Opis |
| --- | --- |
| `ObjectData data{}` |  |
| `ObjectMaterial material{}` |  |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint16_t> indices` |  |
| `DrawIndexedIndirectCommand infocommand{}` |  |
| `uint32_t offsetofverites = 0` |  |
| `uint32_t offsetofindices = 0` |  |
| `bool editing = false` | The mesh changes every frame at the moment (Edit Mode). It is drawn as it is, without levels of detail. |
| `FLodSettings lod` | How the object is drawn from a distance. BPP::SceneEditor::Scene::SetLodSettings also tells the renderer about a change. |
| `void AddCube(glm::vec3 position, float size = 0.5f)` |  |

**`Engine/Renderer/MeshOptimizer.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `void OptimizeVertexCache(std::vector<uint16_t>& indices, size_t vertexCount)` | Reorder triangles, so the GPU reuses transformed vertices (Forsyth's method). |
| `void OptimizeVertexFetch(std::vector<Vertex>& vertices, std::vector<uint16_t>& indices)` | Store vertices in the order of their first use and drop unused ones. |
| `float AverageCacheMissRatio(const std::vector<uint16_t>& indices, size_t vertexCount, size_t cacheSize = 16)` | Transformed vertices per triangle with a FIFO cache. 3 is the worst value, about 0.6 is very good. |
| `std::vector<uint16_t> Simplify(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, size_t targetIndices, float maxError, float* error = nullptr)` | Collapse edges until at most targetIndices remain or the error would exceed maxError. Only existing vertices are used, so every level shares one vertex buffer. Texture seams and open borders are kept. *error*: Receives the largest deviation in local units. |
| `Cooked Cook(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const FLodSettings& settings = {})` | Best order for the GPU and up to MaxMeshLods levels. The number of levels depends on the mesh and on the settings, where Default means Collapse and Instant. |
| `void FindBounds(Cooked& mesh)` | Fill the box of a mesh from its vertices. |
| `Cooked CookRaw(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices)` | The mesh as it is, for objects that change all the time. |
| `float TextureDensity(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices)` | Texture repeats per local unit in the direction with fewer repeats, averaged over the surface. |

#### Cooked

Mesh prepared for the GPU. Index ranges in lods are relative to indices, and indices of a level to its vertexOffset.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint16_t> indices` |  |
| `std::array<MeshLod, MaxMeshLods> lods{}` |  |
| `uint32_t lodCount = 0` |  |
| `glm::vec3 low{0}, high{0}` | Box around all levels. |
| `bool turnsToCamera = false` | An icon, whose box is not known in advance. |
| `float textureDensity = 0` | Texture repeats per local unit, used to choose the resolution of textures. |
| `bool smooth = false` | Made for a smooth transition: behind the vertices of every level except for the last one follow as many vertices with their places in the next level. |
| `uint32_t NumVertices(uint32_t level = 0) const` | Vertices that a level draws. |
| `uint32_t NumTriangles(uint32_t level = 0) const` |  |

#### Library

Prepared meshes by content. Objects with equal geometry and equal settings for their levels share one entry. Results of large meshes are kept in build/Cache/meshes and read again by the next start. Objects with Object::editing are passed through unchanged.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FMesh> Prepare(const std::vector<Object>& objects, size_t count, bool wait = true)` | Prepare all meshes. Unknown ones are processed on worker threads. Entries that are no longer used are dropped. *wait*: False returns large unknown meshes without levels of detail at once and prepares them in the background. |
| `bool Poll()` | True after meshes were finished in the background, or when the console or the game changed how levels are made. Prepare returns the new ones then. |
| `size_t Num() const` |  |
| `size_t NumPending() const` |  |
| `void Clear()` |  |

**`Engine/Renderer/MeshSimplifier.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FSimpleMesh> SimplifySeries(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const std::vector<size_t>& targets, float maxError, const FSeriesOptions& options = {})` | Build a series of simpler meshes in one run. Edges are collapsed in the order of their quadric error, which covers positions, normals and texture coordinates (Garland and Heckbert, attributes after Hoppe). Every collapse may create a vertex at the best position. Sharp edges, texture seams and open borders stay lines, and corners between them never move. AveragePosition joins neighbours to groups of similar size instead (Ward's criterion). A group is one vertex with the average position, normal and texture coordinate of all its original vertices. Flat places get larger groups than bent ones. Vertices on a seam or border are averaged along this line only, and those inside may join a line without moving it. *targets*: Numbers of triangles in falling order. *maxError*: Stop before the quadric error exceeds this distance in local units. Returns: One mesh per target. Fewer, when the shape does not allow more. |
| `float SurfaceDistance(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const std::vector<Vertex>& other, const std::vector<uint16_t>& otherIndices, size_t samples = 4096)` | Largest distance from points of one surface to another one. At most the given number of points is measured. |
| `float SurfaceError(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const FSimpleMesh& simple, size_t samples = 8192)` | Largest distance between two surfaces in both directions, from points spread over all triangles. 5 percent are added for places between them. |
| `using FLodBuilder = std::function<FSimpleMesh(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, size_t targetCount)>` | Reduction written in the game. It gets the full mesh and the number of vertices that the level should have. An empty result ends the list of levels. The error is measured by the engine, a larger value in the result is kept. |
| `void SetLodBuilder(const std::string& name, FLodBuilder builder)` | Add or replace a method. Objects use it with ELodMethod::Custom and this name in FLodSettings::builder: |
| `std::vector<std::string> LodBuilders()` |  |
| `bool RunLodBuilder(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, size_t targetCount, FSimpleMesh& result)` | Run a method of the game. False if there is none, or if its result is damaged. |
| `uint32_t LodBuilderRevision(const std::string& name = {})` | Changes with every new function. 0 for an unknown name, and without a name the state of all of them. |

#### FSimpleMesh

A simplified mesh with vertices of its own.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint16_t> indices` |  |
| `float error = 0` | Largest distance from the original in local units. Bent normals and moved UVs count as well. |
| `std::vector<uint32_t> parents` | The vertex that every vertex of the original became, or UINT32_MAX if its surroundings disappeared. Smooth transitions need it. Without it a vertex moves to the nearest one of the next level. |

#### FSeriesOptions

How SimplifySeries works.

| Deklaracja | Opis |
| --- | --- |
| `ELodMethod method = ELodMethod::Collapse` | Collapse or AveragePosition. |
| `bool areaWeighted = true` | See FLodSettings. |
| `bool countVertices = false` | Targets are numbers of vertices, and every level is kept that is smaller than the last one. |
| `bool parents = false` | Fill FSimpleMesh::parents. |

**`Engine/Renderer/LodSettings.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `uint32_t MaxMeshLods = 8` |  |
| `enum ELodMethod { Default, Collapse, AveragePosition, Custom }` | Way to make a mesh simpler. New ones are appended, because scenes store the number. |
| `enum ELodTransition { Default, Instant, Smooth }` |  |
| `FLodSettings CheckLodSettings(FLodSettings settings)` | Values inside of their limits, and shares that never rise. |
| `FLodGlobals LodGlobals()` |  |
| `FLodSettings ResolveLodSettings(const FLodSettings& settings)` | The same settings with the values of the console variables instead of Default, and with their bias and distance. Gaps between distances are filled. |
| `uint32_t MakeLodTable(const Cooked& mesh, const FLodSettings& resolved, MeshLod* lods)` | Table of an object for the culling pass: when does which level begin? *lods*: Receives MaxMeshLods entries with the places in the buffers unchanged. Returns: Rule of the object, see ObjectBounds::lod. |
| `int ChooseLod(const CullingView& view, const ObjectData& object, uint32_t rule, const MeshLod* lods)` | Level that compute.comp chooses, without its memory of the last frame. -1 if the object is too small or too far away. |

#### MeshLod

One level of detail as read by compute.comp (std430).

| Deklaracja | Opis |
| --- | --- |
| `uint32_t firstIndex = 0` |  |
| `uint32_t indexCount = 0` |  |
| `float error = 0` | Largest distance from the full mesh in local units. In the table of an object with FLodSettings::distance the start of the level. |
| `uint32_t vertexOffset = 0` | Every level has vertices of its own. |

#### FLodSettings

Levels of detail of one object. The default values change nothing.

| Deklaracja | Opis |
| --- | --- |
| `ELodMethod method = ELodMethod::Default` |  |
| `ELodTransition transition = ELodTransition::Default` |  |
| `std::string builder` | Name of the function for ELodMethod::Custom. |
| `int levels = 0` | Largest number of levels with the full mesh, 1 to 8. 0 leaves it to the engine. |
| `std::array<float, MaxMeshLods - 1> share{}` | Part of the vertices that level 1, 2, ... keeps, in falling order. All 0: every level has about half of the last one. |
| `std::array<float, MaxMeshLods - 1> distance{}` | Distance between camera and object at which level 1, 2, ... begins. All 0: a level is used when its error cannot be seen, see r.LodPixels. Levels without a value of their own begin at twice the distance of the last one. |
| `float bias = 0` | Simpler levels earlier: 1 uses them at half of the distance, -1 at twice the distance. |
| `int forcedLevel = -1` | This level is always drawn. -1 chooses by distance. |
| `float maxDrawDistance = 0` | The object disappears beyond this distance between camera and object. 0 has no limit. |
| `bool areaWeighted = true` | AveragePosition: large triangles count more, so places with many small ones do not pull the vertices. False takes the plain average. |
| `bool operator==(const FLodSettings& o) const` |  |
| `bool operator!=(const FLodSettings& o) const` |  |
| `bool SameMesh(const FLodSettings& o) const` | False when the levels have to be calculated again. All other values only choose between them. |

#### FLodGlobals

Console variables that concern all objects.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t mesh = 0` | Changes when levels have to be calculated again. |
| `float bias = 0, maxDrawDistance = 0` |  |

**`Engine/Renderer/TextureStreaming.hpp`**

#### FTextureSettings

Limits of texture memory. The engine fills them from the console variables.

| Deklaracja | Opis |
| --- | --- |
| `double BudgetBytes = 512. * 1024 * 1024` |  |
| `float Bias = 0` | Added to every wanted level. 1 halves the size of all textures. |
| `uint32_t MaxSize = 0` | Largest side in pixels, 0 for no limit. |
| `bool bStreaming = true` | False loads all levels of every texture. |
| `bool operator==(const FTextureSettings& o) const` |  |

#### FTextureStats

What textures from files need at the moment.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Textures = 0` |  |
| `uint32_t Loading = 0` | Files that are read or prepared in the background. |
| `uint64_t ResidentBytes = 0` | Memory of the images on the GPU. |
| `uint64_t FullBytes = 0` | Memory with all levels. |
| `uint64_t UploadedBytes = 0` | Everything copied to the GPU since the start. |
| `float BudgetBias = 0` | Levels given up because the budget is too small. |

#### FTextureStreamer

Keeps only those levels of a texture on the GPU that its size on the screen needs. Every texture has one image that begins with the largest resident level. A change creates another image, copies the common levels on the GPU and the new ones from a file that was read in the background, and replaces the descriptor of a frame slot when that slot begins. Therefore neither the CPU nor the GPU waits for a texture. Files without smaller levels are shown at once. Their levels are created in the background and kept in build/Cache/textures.

| Deklaracja | Opis |
| --- | --- |
| `void Create(VkDevice device, ImageHeap& heap, FFrameUploader& uploader, uint32_t frames)` |  |
| `void Destroy()` |  |
| `uint32 Load(const std::string& path)` | Load a file, or use it again. Returns the index of the texture, INVALID_IMAGE on failure. |
| `bool Release(uint32 id, uint64_t frameCounter)` | Give up one use of a texture. True if the image belongs to this class. |
| `void BeginRequests()` | Forget the needs of the last frame. |
| `void Request(uint32 id, float pixels)` | A visible surface shows one repeat of the texture on this number of pixels. |
| `void BeginInterface()` | The same for the interface, whose picture is built again only after a change. |
| `void RequestInterface(uint32 id, float pixels)` |  |
| `void Update(VkCommandBuffer commands, uint64_t frameCounter, const FTextureSettings& settings)` | Choose levels, record copies and collect changed descriptors. Call once when a frame begins. |
| `std::vector<uint32> TakeChanged(uint32_t slot)` | Images whose descriptor has to be written for a frame slot. The list is empty afterwards. |
| `bool TakeOpacityChanged()` | True once after a texture turned out to be opaque. |
| `bool IsTranslucent(uint32 id) const` |  |
| `int ResidentLevel(uint32 id) const` | Largest resident level, or -1 for other images. |
| `const FTextureInfo* Info(uint32 id) const` |  |
| `const FTextureStats& Stats() const` |  |
| `bool IsIdle() const` | True if nothing is loading and every texture has the level it needs. |
| `std::vector<std::string> Describe() const` | One line per texture: file, resident size, full size, memory. |

**`Engine/Renderer/OcclusionCuller.hpp`**

#### FOcclusionCuller

Skips objects that are hidden behind others. The scene is drawn in two parts. The first one contains everything that was visible in the last frame. Its depth is reduced to a pyramid, and all other objects are compared with it. Those that have become visible follow in the second part, so the picture is always complete, also after a jump of the camera.

| Deklaracja | Opis |
| --- | --- |
| `enum EDecision { Waiting, Trying, Active }` | What automatic mode found out about the scene. |
| `void Create(VkDevice device, VkPhysicalDevice physical, VkFormat depthFormat, VkPipelineCache cache)` |  |
| `void Resize(VkImage depthImage, VkImageView depthView, VkExtent2D extent, bool multisampled = false)` | Replace everything that depends on the depth image. The GPU must be idle. |
| `void CreatePipelines(VkDescriptorSetLayout cullingLayout)` | Build the pipelines again. The layout is the one of the culling pass. |
| `void Destroy()` |  |
| `bool IsReady() const` |  |
| `bool Decide(int mode, double milliseconds, double hiddenShare)` | Decide for the next frame. Automatic mode compares the measured GPU time with and without the test. *mode*: 0 never, 1 automatic, 2 always. *milliseconds*: Smoothed GPU time of the scene, 0 when unknown. *hiddenShare*: Part of the objects in view that was hidden recently. |
| `bool IsActive() const` | Whether the frame that is being recorded uses both parts. |
| `void Forget()` |  |
| `VkImageView Pyramid() const` |  |
| `VkSampler Sampler() const` |  |
| `void Record(VkCommandBuffer commands, VkDescriptorSet cullingSet, VkRect2D viewport, uint32_t objects)` | Commands between both passes: build the pyramid and test all objects. The viewport is the used part of the depth image. |

**`Engine/Renderer/SceneTargets.hpp`**

#### FSceneQuality

Size and smoothness of the picture of the scene. The interface is always drawn in the resolution of the window.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t samples = 1` | Samples per pixel (MSAA): 1, 2, 4 or 8. More than the card can do is reduced. |
| `float scale = 1` | Pixels of the scene per pixel of the window and side. 2 is supersampling. |
| `bool operator==(const FSceneQuality& o) const` |  |
| `bool operator!=(const FSceneQuality& o) const` |  |

#### FSceneTargets

Images the scene is drawn into, and the pass that brings them to the window. With MSAA the scene has several samples per pixel, which are averaged at the end of the scene pass. The last pass may smooth remaining edges (FXAA), sharpen the picture and change its size. The part of the images that is used can shrink from frame to frame, so dynamic resolution never creates new images.

| Deklaracja | Opis |
| --- | --- |
| `void Create(VkDevice device, VkPhysicalDevice physical, VkFormat colorFormat, VkFormat depthFormat, VkPipelineCache cache)` |  |
| `void Resize(VkExtent2D window, const std::vector<VkImageView>& views, FSceneQuality quality)` | Replace all images. The GPU must be idle. Pipelines of the scene have to be built again when Samples changed. |
| `bool CreatePipeline()` | Build the pipeline of the last pass again, after its shader changed. |
| `void Destroy()` |  |
| `uint32_t Supported(uint32_t samples) const` | Largest number of samples the card supports, at most the wanted one. |
| `VkSampleCountFlagBits Samples() const` |  |
| `const FSceneQuality& Quality() const` |  |
| `float Scale() const` | Scale of this frame, at most the one of Quality. |
| `void SetScale(float value)` |  |
| `VkExtent2D SceneSize(VkExtent2D area) const` | Part of the images that shows an area of the window. It starts at the corner. |
| `VkRenderPass WholePass() const` | Clears and finishes the picture. All three passes work with the same pipelines and with SceneFramebuffer. |
| `VkRenderPass FirstPass() const` | First and second half of a picture that is interrupted by compute work. |
| `VkRenderPass SecondPass() const` |  |
| `VkFramebuffer SceneFramebuffer() const` |  |
| `VkRenderPass OutputPass() const` | Draws to the window. The interface follows in the same pass. |
| `VkFramebuffer OutputFramebuffer(uint32_t image) const` |  |
| `VkImage DepthImage() const` |  |
| `VkImageView DepthView() const` |  |
| `VkFormat DepthFormat() const` |  |
| `void DrawOutput(VkCommandBuffer commands, VkRect2D area, float smooth, float sharpen) const` | Show the scene in an area of the window. Call it inside of OutputPass. *smooth*: Strength of FXAA: 0 off, 1 only edges, 2 also single pixels. *sharpen*: 0 to 1. |

**`Engine/Renderer/ShadowMaps.hpp`**

#### FShadowView

What the shadows of the sun have to cover.

| Deklaracja | Opis |
| --- | --- |
| `glm::mat4 view{1}, proj{1}` |  |
| `glm::vec3 toSun{0, 1, 0}` |  |
| `float distance = 100` | Farther objects have no shadows. |
| `uint32_t cascades = 3` |  |
| `uint32_t size = 2048` | Side of each map in texels. |
| `float top = 0` | Largest extent of the scene towards the sun, so nothing outside of the picture is missing. |

#### FShadowCascades

| Deklaracja | Opis |
| --- | --- |
| `std::array<glm::mat4, 4> matrices{}` |  |
| `glm::vec4 ends{0}` | Distance from the camera where each cascade ends. |

#### FShadowMaps

Shadow maps of the sun in up to four cascades: small and sharp near the camera, larger ones behind. Each cascade has its own culling and level of detail. Maps move in whole texels, so edges do not crawl with the camera.

| Deklaracja | Opis |
| --- | --- |
| `static uint32_t MaxCascades = 4` |  |
| `static FShadowCascades Fit(const FShadowView& view)` |  |
| `void Create(VkDevice device, VkPhysicalDevice physical, VkFormat depthFormat, VkPipelineCache cache, bool depthClamp)` |  |
| `bool CreatePipelines(VkPipelineLayout sceneLayout, VkDescriptorSetLayout cullingLayout)` | *sceneLayout*: Layout of the scene pipeline. Its push constant is the cascade. |
| `void Resize(uint32_t size, uint32_t cascades)` | Use maps of another size. The GPU must be idle. |
| `bool NeedsRoom(uint32_t objects) const` | Make room for the draw commands of all cascades. The GPU must be idle when it returns true. |
| `void Reserve(uint32_t objects)` |  |
| `void Destroy()` |  |
| `uint32_t Size() const` |  |
| `uint32_t Cascades() const` |  |
| `VkImageView View() const` |  |
| `VkSampler Sampler() const` |  |
| `VkBuffer Draws() const` |  |
| `void Record(VkCommandBuffer commands, const FScene& scene, const std::array<glm::mat4, 4>& matrices, uint32_t mask)` | Draw the cascades of the mask. Without objects the maps are only cleared. |
| `bool IsNew() const` | The maps have no content yet. |

#### FShadowMaps::FScene

| Deklaracja | Opis |
| --- | --- |
| `VkDescriptorSet cullingSet` | Like the one of the culling pass, but with Draws as binding 1. |
| `std::array<VkDescriptorSet, 3> sets` | Sets of the scene pipeline. |
| `VkBuffer vertices, indices` |  |
| `uint32_t objects` |  |
| `glm::vec4 eye` | Position of the camera for levels of detail at chosen distances. w is 0 when only full meshes are drawn. |

**`Engine/Renderer/Particles.hpp`**

#### FParticle

One particle: a square that faces the camera.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 position{0}` |  |
| `float size = .1f` |  |
| `glm::vec4 color{1}` | In linear light. Values above 1 glow, w is the opacity. |
| `float turn = 0` | Radians. |
| `float glow = 0` | 1 adds its light to the picture, 0 covers what is behind. |
| `uint32_t texture = UINT32_MAX` | Index of the texture, or a soft round dot. |
| `float hardness = 0` | Of the dot: 0 fades out from the middle, 1 has a sharp edge. |

#### FParticleRenderer

Draws all particles with one call. The game fills the list in every frame.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FParticle> particles` | Drawn in this order, so sort them from far to near when glow is below 1. |
| `void Draw(VkCommandBuffer commands, VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache, VkRenderPass pass, VkSampleCountFlagBits samples, VkPipelineLayout layout, uint32_t frame)` | Draw inside of the scene pass with the sets of the scene pipeline. |
| `void ResetPipeline(VkDevice device)` | Forget the pipeline, for example after a shader changed. The GPU must be idle. |
| `void Destroy(VkDevice device)` |  |

**`Engine/Renderer/Overlay.hpp`**

#### OverlayShape

One element. size > 0 is a line of this width in pixels, or a round dot when a and b are equal. size = 0 is a triangle.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 a` |  |
| `uint32_t colorA` | Colors are RGBA with red in the lowest byte. |
| `glm::vec3 b` |  |
| `uint32_t colorB` |  |
| `glm::vec3 c` |  |
| `float size` |  |

#### FSceneOverlay

Shapes are uploaded only when they change. Moving the camera costs one matrix.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<OverlayShape> shapes` | Later shapes cover earlier ones. |
| `glm::mat4 matrix{1}` | Combined projection, view and model matrix. Moved a little towards the camera, so shapes win against their own surface. |
| `float hidden = 0` | Strength of the parts behind other surfaces. 0 hides them. |
| `void Changed()` | Call after shapes changed. |
| `void Clear()` |  |
| `void Draw(VkCommandBuffer commands, VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache, VkRenderPass pass, VkSampleCountFlagBits samples, VkExtent2D area, uint32_t frame)` | Draw inside of the scene pass. Everything is created on the first use. |
| `void ResetPipelines(VkDevice device)` | Forget the pipelines, for example after a shader changed. The GPU must be idle. |
| `void Destroy(VkDevice device)` |  |

**`Engine/Renderer/GpuProfiler.hpp`**

#### FGpuProfiler

GPU time of the passes of a frame, measured with timestamp queries. Results arrive some frames later.

| Deklaracja | Opis |
| --- | --- |
| `enum Pass { Culling, Shadows, Scene, Hud, Count }` |  |
| `static const char* Name(Pass pass)` |  |
| `void Create(VkDevice device, VkPhysicalDevice physical, uint32_t queueFamily, uint32_t frames)` | Stays inactive on queues without timestamps. |
| `void Destroy()` |  |
| `void Collect(uint32_t frame)` | Read the previous results of this frame slot. Call after its fence was signaled. |
| `void Reset(VkCommandBuffer commands, uint32_t frame, Pass first, uint32_t passes)` | Mark the queries of the pass as unused again. Outside of a render pass only. |
| `void Begin(VkCommandBuffer commands, uint32_t frame, Pass pass)` |  |
| `void End(VkCommandBuffer commands, uint32_t frame, Pass pass)` |  |
| `double Milliseconds(Pass pass) const` | Milliseconds, averaged over recent frames. |
| `double Total() const` |  |
| `bool IsActive() const` |  |

**`Engine/Renderer/CacheFiles.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `uint64_t Hash(const std::string& text, uint64_t seed = 0xCBF29CE484222325ull)` |  |
| `bool Load(const std::string& name, uint64_t key, std::vector<char>& data)` | Read a file written by Save. False if it is missing, damaged or was written for another key. |
| `bool Save(const std::string& name, uint64_t key, const void* data, size_t bytes)` | Write through a temporary file, so a crash never leaves half a file. |
| `void Trim(const std::string& folder, uint64_t bytes)` | Delete the oldest files of a folder in build/Cache when all of them together need more space. |
| `VkPipelineCache LoadPipelines(VkDevice device, VkPhysicalDevice physical)` |  |
| `void SavePipelines(VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache)` |  |

**`TextureEngine/TextureLoader.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `bool DecodeImage(const void* data, size_t bytes, FImage& image, std::string* error = nullptr)` | Unpack a PNG, JPG, BMP, TGA, GIF, PSD or HDR file that is in memory. |
| `bool LoadImageFile(const std::string& path, FImage& image, std::string* error = nullptr)` | The same for a file. The path is UTF-8. |
| `std::vector<uint8_t> EncodePng(const FImage& image)` | Pack an image without losses. |
| `bool AddTexture(BPP::FPackageWriter& package, const std::string& name, const FImage& image, bool parallel = true)` | Compress an image with all smaller sizes and add it to a package. Sides grow to multiples of four. |
| `bool LoadTextureImage(const std::string& path, FImage& image)` | Unpack a texture of a package or of an old .bc7 file. |

#### FImage

Pixels with 8 bits for red, green, blue and opacity, from the top left.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Width = 0, Height = 0` |  |
| `std::vector<uint8_t> Pixels` |  |
| `bool IsValid() const` |  |

**`TextureEngine/TextureChain.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `uint32_t TextureLevelCount(uint32_t width, uint32_t height)` | Number of levels from the given size down to 1x1. |
| `bool ReadTextureInfo(const std::string& path, FTextureInfo& info)` | Read the description of a texture: "Name.bppasset", "Name.bppasset:Part" or a .bc7 file. False if it is missing or damaged. |
| `bool ParseTextureInfo(const void* data, size_t bytes, uint64_t fileBytes, FTextureInfo& info)` | The same for a file in memory. |
| `bool ReadTextureLevels(const std::string& path, const FTextureInfo& info, uint32_t first, uint32_t count, std::vector<uint8_t>& blocks)` | Read the blocks of some neighbouring levels, from the largest to the smallest one. |
| `std::vector<uint8_t> HalveImage(const uint8_t* rgba, uint32_t width, uint32_t height)` | Halve an image. Colors are averaged as light and not as sRGB numbers, weighted by their opacity, so dark or invisible pixels do not leave borders. Odd sizes are covered completely. |
| `std::vector<uint8_t> BuildTextureFile(const uint8_t* rgba, uint32_t width, uint32_t height, const uint8_t* firstLevel = nullptr, bool parallel = true)` | Compress an image and all smaller sizes of it. *firstLevel*: Blocks of level 0, if they exist already. They are used without a change. *parallel*: False in background tasks. Returns: Contents of a version 2 file, empty on failure. |
| `std::vector<uint8_t> CompleteTextureFile(const void* data, size_t bytes, bool parallel = true)` | Create the missing levels of a version 1 file. The result has the format of BuildTextureFile. |
| `bool AddTextureFile(BPP::FPackageWriter& package, const std::string& name, const void* data, size_t bytes)` | Add the levels of a version 2 file, made by BuildTextureFile or CompleteTextureFile, to a package. |
| `bool UnpackTexture(const uint8_t* blocks, uint32_t width, uint32_t height, std::vector<uint8_t>& rgba)` | Unpack BC7 blocks to RGBA pixels. |

#### FTextureLevel

One size of a texture. Level 0 is the full size, every other one has half the size of the one before.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Width = 0, Height = 0` |  |
| `uint64_t Offset = 0` | Position of the BC7 blocks in the file. |
| `uint64_t Bytes = 0` |  |

#### FTextureInfo

Description of a texture in a package or in an old .bc7 file. Packages have version 3. Every level is a chunk of its own, and Offset is the number of the chunk. Version 1 is the width, the height (two 32-bit numbers) and the blocks of level 0. Version 2 starts with "BC7M" and contains all levels down to 1x1, the smallest first.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Width = 0, Height = 0` |  |
| `uint32_t Version = 0` |  |
| `bool bTranslucent = false` | Some pixels are not opaque. Unknown in version 1, where it is true. |
| `std::vector<FTextureLevel> Levels` |  |
| `bool IsComplete() const` |  |

<!-- API: koniec -->
