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
- [Ruch po schodach, w wodzie i samochody](#ruch-po-schodach-w-wodzie-i-samochody)
- [Fizyka i zderzenia](#fizyka-i-zderzenia)
- [Tworzenie i usuwanie obiektów](#tworzenie-i-usuwanie-obiektów)
- [Szukanie obiektów i promienie](#szukanie-obiektów-i-promienie)
- [Czas i liczniki](#czas-i-liczniki)
- [Kamera i mysz](#kamera-i-mysz)
- [Wygląd, światło i siatki](#wygląd-światło-i-siatki)
- [Słońce, niebo, mgła i cząsteczki](#słońce-niebo-mgła-i-cząsteczki)
- [Obraz, światło i materiały](#obraz-światło-i-materiały)
- [Interfejs gry](#interfejs-gry)
- [Dźwięk](#dźwięk)
- [Animacje postaci](#animacje-postaci)
- [Postacie komputera (AI)](#postacie-komputera-ai)
- [Komponenty](#komponenty)
- [Rodzaje właściwości](#rodzaje-właściwości)
- [Zasady gry i gracze](#zasady-gry-i-gracze)
- [Zdarzenia i tagi](#zdarzenia-i-tagi)
- [Prefaby](#prefaby)
- [Teren, rośliny i drogi](#teren-rośliny-i-drogi)
- [Bardzo duże mapy](#bardzo-duże-mapy)
- [Zapis gry i poziomy](#zapis-gry-i-poziomy)
- [Szukanie błędów](#szukanie-błędów)
- [Matematyka](#matematyka)
- [Praca w tle](#praca-w-tle)
- [Awarie i kopie](#awarie-i-kopie)
- [Modele i assety](#modele-i-assety)
- [Mniej wierzchołków z daleka](#mniej-wierzchołków-z-daleka)
- [Optymalizacje włączane z kodu](#optymalizacje-włączane-z-kodu)
- [Pełne przykłady](#pełne-przykłady)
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

## Ruch po schodach, w wodzie i samochody

`UCharacterMovementComponent` liczy ruch dokładnie, zamiast zostawiać go siłom. `ACharacter` używa go po włączeniu **Advanced Movement** w Details. Do własnej klasy dodajesz go tak:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Climber : public APawn {
public:
    Climber() {
        Movement = CreateDefaultSubobject<UCharacterMovementComponent>("Movement");
        Movement->MaxStepHeight = 0.5f;           // Najwyższy stopień.
        Movement->MaxSlope = 50;                  // Najbardziej strome zbocze w stopniach.
        Movement->JumpMaxCount = 2;
    }
    UCharacterMovementComponent* Movement;
protected:
    void SetupInput(FInputComponent& Input) override {
        Input.BindAxis("MoveForward", this, &Climber::Forward);
        Input.BindAction("Jump", IE_Pressed, Movement, &UCharacterMovementComponent::Jump);
        Input.BindAction("Jump", IE_Released, Movement, &UCharacterMovementComponent::StopJumping);
    }
    void Forward(float Value) { AddMovementInput(GetActorForwardVector(), Value); }
};
```

| Potrzeba | Jak |
| --- | --- |
| Kucanie | `Crouch()`, `UnCrouch()`. Postać wstaje dopiero, gdy ma miejsce. |
| Pływanie | Obiekt z fizyką Trigger i tagiem `Water`. |
| Latanie | `SetMovementMode(EMovementMode::Flying)`. |
| Wyrzucenie w górę | `Launch({0, 10, 0})`. |
| Własny ruch | `EMovementMode::Custom` i własna wersja `MoveCustom`. |
| Windy | Działają same. Postać jedzie i obraca się z tym, na czym stoi. |

**Samochód:** dodaj `UVehicleComponent` do obiektu z ciałem Dynamic. Bez podanych kół robi cztery z rozmiaru ciała. Sterują nim `SetThrottle`, `SetSteering` i `SetBrake`, a zawieszenie i opony ustawisz w Details.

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

**Kształtem zamiast promieniem.** `SphereTraceSingle`, `BoxTraceSingle` i `CapsuleTraceSingle` przesuwają bryłę i podają pierwsze trafienie, `LineTraceMulti` podaje wszystkie, a `BoxOverlapActors` i `CapsuleOverlapActors` to, co jest w środku. `Hit.Surface` mówi, po czym się chodzi, np. `Metal`, jeśli obiekt ma materiał fizyczny z taką nazwą.

**Pękanie.** Obiekt z włączonym Breaking pęka od mocnego uderzenia i wywołuje `OnBroken()`. Z kodu: `GetWorld()->BreakActor(aktor, punkt, siła)`.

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

## Obraz, światło i materiały

Wygląd obrazu zmienisz w **Details → Look** albo w kodzie. Każda scena ma własny, a **Choose a look** daje gotowe zestawy.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ACinema : public AActor {
protected:
    void BeginPlay() override {
        GetWorld()->SetLook("Realistic");              // Neutral, Realistic, Cinematic, Night, Dream, OldFilm
        auto& Look = GetWorld()->GetLook();
        Look.Bloom = .4f;                              // poświata jasnych miejsc
        Look.AutoExposure = 1;                         // oko przyzwyczaja się do jasności
        Look.FocusDistance = 6;                        // ostro w odległości 6, dalej i bliżej rozmyte
        Look.FocusRange = 2;
    }
    void OnClicked() override { GetWorld()->SetLook("Night", 3); }     // płynne przejście przez 3 sekundy
};
```

| Pole `FPostProcess` | Działanie |
| --- | --- |
| `SkyLight`, `AmbientOcclusion`, `Reflections`, `ContactShadows`, `SoftShadows` | Światło z otoczenia, ciemniejsze kąty, odbicia ekranu, cienie styku i miękkie cienie słońca. |
| `VolumetricFog`, `FogDistance`, `FogScattering` | Promienie światła we mgle. Potrzebna jest mgła sceny (`SetFog`). |
| `ToneCurve`, `Exposure`, `AutoExposure`, `MiddleGray` | Jasność i krzywa: 1 brak, 2 ACES, 3 film, 4 neutralna. |
| `Bloom`, `LensFlare`, `MotionBlur`, `FocusDistance`, `Vignette`, `Grain`, `ChromaticAberration` | Efekty obiektywu. |
| `Saturation`, `Contrast`, `Temperature`, `Tint`, `Lift`, `Gamma`, `Gain` | Kolory. |

**Wygląd w jednym miejscu:** dodaj **Add → Light → Look volume** albo komponent `UPostProcessComponent`. Działa, gdy kamera jest w środku pudełka.

### Lampy i odbicia

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class AStreetLamp : public AActor {
public:
    AStreetLamp() {
        Lamp = CreateDefaultSubobject<ULightComponent>("Lamp");
        Lamp->LightType = ELampType::Spot;             // Point, Spot albo Area
        Lamp->OuterConeAngle = 45;
        Lamp->Range = 12;
        Lamp->bLightShadows = true;
        Lamp->ShadowSoftness = .2f;                    // im większe źródło, tym bardziej miękki cień
        Lamp->VolumetricIntensity = 2;                 // widoczny stożek we mgle
        Probe = CreateDefaultSubobject<UReflectionProbeComponent>("Probe");
        Probe->BoxExtent = {6, 3, 6};                  // w tym pudełku błyszczące rzeczy odbijają otoczenie
    }
    ULightComponent* Lamp;
    UReflectionProbeComponent* Probe;
};
```

- Reflektor i lampa prostokątna bez obrotu świecą w dół. Scena mieści 256 lamp, także z cieniami.
- Cień lampy jest rysowany ponownie tylko wtedy, gdy w jej świetle coś się poruszy.
- Obiekt `Light` ze sceny zmienisz przez `GetLampSettings()` i `SetLampSettings(...)`.
- **Prawdziwe otoczenie:** zaimportuj plik `.hdr` i wybierz go w **Look → Surroundings → Picture**.

### Mapy materiałów

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ARustyWall : public AActor {
public:
    BppProperty()
    TAssetRef<EAssetType::Texture> Bumps;
protected:
    void BeginPlay() override {
        if (Bumps) SetMaterialMap(EMaterialMap::Normal, Bumps);
        SetMaterialMap(EMaterialMap::Roughness, "Rust#1");     // drugi kanał obrazka (zielony)
        SetMetallic(1);
        SetClearCoat(.8f);                                     // cienka warstwa lakieru
        SetEmissionColor({1, .4f, .1f, 1});
        SetTwoSided(true);
        SetAlphaCut(.5f);                                      // przezroczyste miejsca tekstury stają się dziurami
    }
};
```

- Mapy: `Normal`, `Metallic`, `Roughness`, `Occlusion`, `Height`, `Emissive`, `Opacity`. Import glTF i FBX ustawia je sam. FBX zapisuje wszystkie, a glTF nie zna map `Height` i `Opacity`.
- `Metallic` i `Roughness` mnożą się przez mapę, więc przy mapie ustaw je na 1.
- **Instancja materiału:** prawy przycisk na materiale → **New instance of material**. Zapisuje tylko różnice, a resztę bierze z oryginału, także po jego zmianie.
- Obiekt z materiałem podąża za nim, dopóki nie zmienisz mu własnych wartości.

### Jakość na różnych kartach

Look mówi, jak scena ma wyglądać, a ustawienia, na co pozwala komputer. **Settings → Rendering → Quality** ma poziomy Low, Medium, High i Ultra. W grze:

```cpp
#include "Gameplay/Game.hpp"
#include "Core/Systems/Console.hpp"

inline void ChooseQuality(int Level) {
    FConsole::Get().Execute("r.Quality " + std::to_string(Level));   // 0 niska, 3 ultra
    FConsole::Get().Execute("r.TAA 1; r.RenderScale 0.6");           // 36% pikseli, a obraz nadal ostry
    FConsole::Get().Execute("r.AutoQuality 1; r.TargetFps 60");      // sam wyłącza efekty, gdy karta nie nadąża
}
```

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

## Animacje postaci

Import `.fbx` lub `.gltf` z kośćmi tworzy model, szkielet i klipy. Grafy ze stanami robi się w edytorze animacji, a skrypt ustawia ich zmienne:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class Knight : public ACharacter {
public:
    Knight() {
        Body = CreateDefaultSubobject<UAnimationComponent>("Body");
        Body->Model = "Knight";
        Body->Graph = "Knight movement";
        Body->RelativeLocation = {0, -1, 0};
    }
    UAnimationComponent* Body;
protected:
    void BeginPlay() override {
        ACharacter::BeginPlay();
        Body->OnNotify.Add([this](const std::string& Name, bool) { if (Name == "Step") Print("Krok"); });
    }
    void Tick(float DeltaTime) override {
        ACharacter::Tick(DeltaTime);
        Body->SetNumber("Speed", GetVelocity().Size());
        if (GetWorld()->GetTimeSeconds() > 10 && !Body->IsRagdoll()) Body->StartRagdoll();
    }
};
```

| Funkcja | Działanie |
| --- | --- |
| `PlayAnimation("Bieg")`, `StopAnimation()` | Jeden klip zamiast grafu i powrót do niego. |
| `SetNumber`, `SetToggle`, `SetTrigger`, `GetState` | Zmienne i stan automatu. |
| `PlayMontage("Atak")`, `PlayMontageClip` | Jednorazowy ruch na wierzchu, np. tylko górna część ciała. |
| `AttachActor(Miecz, "Hand")` | Obiekt trzyma się kości. |
| `SetBoneRotation`, `SetPlace` | Obrót kości i cel dla IK oraz Look At. |
| `SetMorphTarget("Smile", 1)` | Kształt twarzy. |
| `StartRagdoll()`, `PushRagdoll(punkt, siła)`, `StopRagdoll()` | Bezwładne ciało i powrót do animacji. |

Klip z ruchem korzenia przesuwa aktora, dopóki `bRootMotion` jest włączone. Dalekie i niewidoczne postacie są liczone rzadziej.

## Postacie komputera (AI)

Moduł AI składa się z czterech komponentów i jednego systemu. Każdy działa osobno, a razem dają strażnika, który chodzi po trasie, widzi gracza, goni go i szuka w ostatnim miejscu.

| Klasa (nagłówek `Gameplay/AI.hpp`) | Do czego służy |
| --- | --- |
| `UNavigationComponent` | Chodzi po siatce nawigacji, omija innych, używa skoków i drabin. |
| `UPerceptionComponent` | Widzi, słyszy i pamięta. |
| `UBehaviorComponent` | Wykonuje drzewo zachowań i trzyma jego wartości (Blackboard). |
| `UAISystem` | Siatka, hałasy, grupy i szukanie miejsc. Istnieje sam: `UAISystem::Get()`. |
| `FBehaviorTask` | Własne zadanie w C++, widoczne w edytorze drzew. |

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class AGateGuard : public ACharacter {
public:
    AGateGuard() {
        bPlayerControlled = false;
        WalkSpeed = 3;
        Navigation = CreateDefaultSubobject<UNavigationComponent>("Navigation");
        Senses = CreateDefaultSubobject<UPerceptionComponent>("Senses");      // widzi obiekty z tagiem Player
        Mind = CreateDefaultSubobject<UBehaviorComponent>("Mind");
        Mind->Tree = "Guard";                                                  // drzewo z edytora
        Mind->Group = "Gate";
    }
    UNavigationComponent* Navigation;
    UPerceptionComponent* Senses;
    UBehaviorComponent* Mind;

    BppFunction()
    bool Shoot() {                                                             // woła ją zadanie Call Function
        if (auto* Target = Mind->GetActor("Target")) return GetDistanceTo(Target) < 10;
        return false;
    }
protected:
    void BeginPlay() override {
        ACharacter::BeginPlay();
        Senses->OnSeen.Add([this](AActor* Who) { Print("Widzę: " + Who->GetName()); });
        Senses->OnHeard.Add([this](const FNoise& Noise) { Mind->SetPlace("Noise", Noise.Location); });
        Navigation->OnMoveFinished.Add([this](EPathResult Result) { if (Result == EPathResult::Blocked) Print("Nie ma przejścia"); });
    }
};
```

**W edytorze:** **Content → Add → Behavior tree** tworzy działające drzewo. Kliknij dwa razy, aby je otworzyć. Spacja dodaje węzeł, połączenie ciągniesz od kropki do kropki, a wyżej położone dzieci są pierwsze. **Assign** daje drzewo zaznaczonemu obiektowi. W trakcie gry edytor podświetla aktywne węzły i pokazuje wartości postaci, a zmiana drzewa działa od razu.

### Nawigacja

Siatka powstaje w tle ze wszystkich nieruchomych colliderów (Static) i sama się poprawia, gdy coś się zmieni. **Alt+N** ją pokazuje.

| W Details → Navigation → Role | Działanie |
| --- | --- |
| Automatic | Liczą się collidery Static. |
| Not at all | Obiekt jest pomijany. |
| Kind of ground | Objętość obiektu zmienia koszt podłoża, np. na błoto. `Blocked` robi dziurę. |
| Limit of the mesh | Siatka powstaje tylko w takich pudełkach. |
| Jump or ladder | Połączenie dwóch miejsc: skok, drabina, teleport. |

Rozmiar postaci i koszty podłoża są w **Details → Scene** i zapisują się w `Config/Navigation.json`.

| Funkcja `UNavigationComponent` | Działanie |
| --- | --- |
| `MoveTo(FVector Cel, float Blisko = .5)` | Idzie do miejsca. Wynik daje `OnMoveFinished`: `Reached`, `Blocked` albo `Aborted`. |
| `MoveToActor(AActor* Kto, float Blisko, bool Zawsze)` | Idzie do aktora, z `true` podąża bez końca. |
| `StopMovement()`, `IsMoving()`, `GetRemainingDistance()` | Zatrzymanie, stan i pozostała droga. |
| `SetAreaCost("Mud", 1)` | Inny koszt tylko dla tej postaci. 0 zabrania. |
| `OnLink` | Własny ruch po skoku lub drabinie. Zwróć `true` i na końcu wywołaj `FinishLink()`. |

Zwykły `AAIController` z `MoveToActor` i `MoveToLocation` też korzysta z siatki. Bez siatki idzie prosto.

### Miejsca, hałas i grupy

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ACoward : public AActor {
protected:
    void OnClicked() override {
        auto* Ai = UAISystem::Get();
        FPlaceQuery Query;                                     // najbliższe miejsce, którego gracz nie widzi
        Query.Around = Query.Me = GetActorLocation();
        Query.That = GetWorld()->GetCameraLocation();
        Query.Sight = FPlaceQuery::ESight::MustHide;
        Query.Radius = 15;
        for (const auto& Place : Ai->FindPlaces(Query)) GetComponentByClass<UNavigationComponent>()->MoveTo(Place.Location);

        Ai->MakeNoise(GetActorLocation(), 20, "Scream", this); // inni to usłyszą
        auto* Group = Ai->Join("Cowards", this);
        Group->Board->Set("Alarm", true);                      // wartość widoczna dla całej grupy
        if (Group->Take("Attack", this, 2)) Print("Atakować mogą najwyżej dwaj naraz");
    }
};
```

### Własne zadanie drzewa

```cpp
#include "Gameplay/Game.hpp"

static FBehaviorTask GReload("Reload", "Ładuje broń", {{"Seconds", FBehaviorField::EKind::Number, FJson(2.0)}}, [](FBehaviorTaskCall& Call) {
    if (Call.bStart) Call.Mind.SetNumber("Ammo", 0);
    if (Call.Context.time < Call.Context.Number("Seconds")) return EBehaviorResult::Running;
    Call.Mind.SetNumber("Ammo", 30);
    return EBehaviorResult::Succeeded;
});
```

**Wydajność:** 100 strażników z pełnym drzewem, zmysłami i ruchem kosztuje około 0,5 ms na klatkę, a 500 osób w tłumie około 4 ms na krok. Postacie patrzą w różnych klatkach. **Ograniczenia:** jedna siatka ma jeden rozmiar postaci, a jej podłoże nie może być pionową ścianą.

## Komponenty

Aktor może składać się z części, które żyją razem z nim: siatek, świateł, kamer, stref i własnych klas.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ATank : public AActor {
public:
    ATank() {
        Tower = CreateDefaultSubobject<UStaticMeshComponent>("Tower");
        Tower->Shape = EComponentShape::Cylinder;
        Tower->RelativeLocation = {0, .8f, 0};
        Barrel = CreateDefaultSubobject<UStaticMeshComponent>("Barrel");
        Barrel->RelativeLocation = {0, 0, -1};
        Barrel->AttachToComponent(Tower);          // jedzie razem z wieżą
        Zone = CreateDefaultSubobject<USphereComponent>("Zone");
        Zone->SphereRadius = 5;
    }
    UStaticMeshComponent *Tower, *Barrel;
    USphereComponent* Zone;
protected:
    void BeginPlay() override { Zone->OnComponentBeginOverlap.AddDynamic(this, &ATank::SomebodyCame); }
    void Tick(float DeltaTime) override { Tower->AddRelativeRotation({0, 45 * DeltaTime, 0}); }
    void SomebodyCame(UPrimitiveComponent*, AActor* Other) { if (Other) Print(Other->GetName() + " jest blisko"); }
};
```

- **Bez kodu:** w **Details → Scripts → Add script or component** dodasz komponent do dowolnego obiektu. `AttachTo` to nazwa innego komponentu tego obiektu.
- **W trakcie gry:** `AddComponent<T>("Nazwa")`, `GetComponentByClass<T>()`, `FindComponent("Nazwa")`, `Component->DestroyComponent()`.
- **Położenie:** `RelativeLocation` liczy się od rodzica, a `GetComponentLocation()` podaje miejsce w świecie. `GetRootComponent()` to sam aktor.
- **Zderzenia:** `Collision` ma wartości `None`, `Overlap` i `Block`. Części jednego aktora nie zderzają się ze sobą.

| Komponent | Do czego |
| --- | --- |
| `UStaticMeshComponent` | Dodatkowa siatka z własnym materiałem. |
| `UBoxComponent`, `USphereComponent`, `UCapsuleComponent` | Niewidoczna strefa lub przeszkoda. |
| `ULightComponent` | Lampa: punkt, stożek lub prostokąt, z cieniami. |
| `UReflectionProbeComponent`, `UPostProcessComponent` | Odbicia otoczenia i własny wygląd obrazu w pudełku. |
| `USpringArmComponent`, `UCameraComponent` | Kamera na wysięgniku, który skraca się przy ścianie. |
| `UParticleComponent` | Ogień, dym, iskry, wybuch lub śnieg. |
| `USplineComponent` | Gładka ścieżka: `GetLocationAtDistance`, `FindDistanceNearestTo`. |
| `UPhysicsComponent` | Fizyka samego aktora. |

**Własny komponent** ma ten sam cykl życia co aktor. Zaczyna przed nim i kończy po nim:

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class UHealthComponent : public UActorComponent {
public:
    BppProperty(Min=1, Max=1000)
    float MaxHealth = 100;
    BppProperty(Min=0, Max=100)
    float Regeneration = 5;
    float Health = 0;
    TMulticastDelegate<AActor*> OnDied;

    void TakeDamage(float Amount) {
        if (Health <= 0) return;
        Health -= Amount;
        if (Health <= 0) OnDied.Broadcast(GetOwner());
    }
protected:
    void BeginPlay() override { Health = MaxHealth; }
    void TickComponent(float DeltaTime) override { if (Health > 0) Health = FMath::Min(MaxHealth, Health + Regeneration * DeltaTime); }
};
```

Kolejność: konstruktor, `OnRegister`, `InitializeComponent`, `BeginPlay`, `TickComponent` i `FixedTick`, `EndPlay`, `OnUnregister`. `Activate()` i `Deactivate()` włączają i wyłączają działanie. Każda widoczna lub zderzająca się część jest osobnym obiektem sceny, a scena mieści ich 2048.

## Rodzaje właściwości

`BppProperty()` działa z liczbami, `bool`, tekstem, enumami, a także z listami, mapami i własnymi strukturami. Wszystkie widać w Details, zapisują się ze sceną i zostają przy podmianie kodu.

```cpp
#include "Gameplay/Game.hpp"

BppEnum()
enum class ERarity { Common, Rare, Epic };

BppStruct()
struct FItem {
    BppProperty()
    std::string Name = "Moneta";
    BppProperty(Min=1, Max=99)
    int Count = 1;
    BppProperty()
    ERarity Rarity = ERarity::Common;
};

BppClass()
class AChest : public AActor {
public:
    BppProperty()
    std::vector<FItem> Items;
    BppProperty()
    std::map<std::string, float> Prices;
    BppProperty()
    FVector Spawn = FVector(0, 1, 0);
    BppProperty()
    TAssetRef<EAssetType::Sound> OpenSound;        // wybierany z listy assetów
    BppProperty()
    TActorRef<AActor> Door;                        // obiekt poziomu, wybierany z listy
protected:
    void OnClicked() override {
        if (OpenSound) UGameplayStatics::PlaySound2D(OpenSound);
        if (Door) Door->Destroy();                 // szukany dopiero w chwili użycia
        for (const auto& Item : Items) Print(Item.Name + " x" + std::to_string(Item.Count));
    }
};
```

- `BppProperty(Transient)` nie trafia do zapisu gry.
- `TActorRef` pamięta nazwę obiektu. Po zmianie nazwy wybierz go ponownie.
- Zwykły wskaźnik do obiektu może przestać być ważny. `TWeakObjectPtr<T>` sam staje się pusty, gdy obiekt zniknie.

## Zasady gry i gracze

Wystarczy jedna klasa z `AGameMode` w skryptach. Uruchamia się sama i tworzy gracza przy obiekcie z tagiem `PlayerStart`.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class AMyController : public APlayerController {
protected:
    void SetupInput(FInputComponent& Input) override { Input.BindKey(EKeys::R, IE_Pressed, [this] { if (auto* Mode = GetWorld()->GetScript<AGameMode>()) Mode->RestartPlayer(); }); }
};

BppClass()
class AMyMode : public AGameMode {
public:
    AMyMode() { DefaultPawnClass = "ACharacter"; PlayerControllerClass = "AMyController"; }
protected:
    void BeginPlay() override { Print("Start"); }
    void Tick(float) override { if (GetPlayerController()->PlayerState->Score >= 10) EndMatch(); }
    void OnMatchEnded() override { Print("Koniec. Czas: " + std::to_string(int(GetGameState()->MatchTime)) + " s"); }
};

/** Pamięta monety między poziomami. */
BppClass()
class UMyGame : public UGameInstance {
public:
    BppProperty()
    int Coins = 0;
};

/** Jeden na każdy poziom, tworzy się sam. */
BppClass()
class UWeather : public UWorldSubsystem {
public:
    float Rain = 0;
protected:
    void Tick(float DeltaTime) override { Rain = FMath::Min(1.f, Rain + DeltaTime * .01f); }
};

inline void AddCoin() {
    if (auto* Game = UWorld::GetGameInstance<UMyGame>()) ++Game->Coins;
    if (auto* Weather = GetWorld()->GetSubsystem<UWeather>()) Weather->Rain = 0;
}
```

| Klasa | Żyje |
| --- | --- |
| `AGameMode`, `AGameState`, `APlayerController`, `APlayerState`, `UWorldSubsystem` | Jeden poziom. |
| `UGameInstance`, `UGameInstanceSubsystem` | Od Play do Stop, także przy zmianie poziomów. |

**Przeciwnik bez gracza:** `AAIController` idzie do celu po prostej i patrzy na niego. Nie zna mapy poziomu, więc ściana go zatrzyma.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class AGuard : public ACharacter {
public:
    AGuard() { bPlayerControlled = false; }
protected:
    void BeginPlay() override {
        ACharacter::BeginPlay();
        Brain = GetWorld()->CreateInfo<AAIController>();
        Brain->Possess(this);
    }
    void Tick(float DeltaTime) override {
        if (auto* Player = GetWorld()->FindActor("PlayerPawn"); Player && !Brain->IsMoving() && Brain->LineOfSightTo(Player, 15)) Brain->MoveToActor(Player);
        ACharacter::Tick(DeltaTime);
    }
    AAIController* Brain = nullptr;
};
```

## Zdarzenia i tagi

Części gry, które się nie znają, rozmawiają przez zdarzenia. Zdarzeniem jest dowolna struktura.

```cpp
#include "Gameplay/Game.hpp"

struct FEnemyKilled { std::string Name; int Points; };

BppClass()
class AScoreBoard : public AActor {
protected:
    void BeginPlay() override { Killed = GetWorld()->GetMessages().Subscribe<FEnemyKilled>([this](const FEnemyKilled& Event) { Total += Event.Points; Print(Event.Name + ": " + std::to_string(Total)); }); }
    FSubscription Killed;      // kończy się razem z aktorem
    int Total = 0;
};

inline void Kill(AActor* Enemy) {
    GetWorld()->GetMessages().Publish(FEnemyKilled{Enemy->GetName(), 10});     // od razu
    FGameplayTagContainer Tags{"Enemy.Boss", "State.Burning"};
    if (Tags.HasTag("Enemy")) Enemy->Destroy();                                // Enemy.Boss należy do Enemy
}
```

`Queue(...)` wysyła zdarzenie na początku następnej klatki i jako jedyne działa z innych wątków. Subskrypcje zrób w `OnReloaded` ponownie, jeśli podmieniasz kod w trakcie gry.

## Prefaby

Prefab to grupa obiektów zapisana jako asset. Każde wstawione miejsce to instancja, która dostaje późniejsze zmiany prefabu.

1. Zaznacz obiekty i wybierz z menu obiektu (Q) **Save as prefab**. Dzieci zaznaczonych obiektów wchodzą same.
2. Dwuklik na prefabie w przeglądarce wstawia kolejną instancję.
3. Zmień coś w jednej instancji. W **Details → Object** zobaczysz, co się różni, oraz przyciski **Apply to prefab**, **Revert changes** i **Unpack**.

- **Zmiany własne** instancji zostają, gdy zmienia się prefab. Scena zapisuje tylko różnice.
- **Prefab w prefabie:** dołącz instancję do innego obiektu i zapisz całość. **Wariant:** zmień instancję i zapisz ją jako nowy prefab.

```cpp
#include "Gameplay/Game.hpp"

inline void SpawnHouse() {
    if (auto* House = GetWorld()->SpawnPrefab("Buildings/House", {10, 0, 0}, {0, 90, 0})) {
        House->AddActorWorldOffset({0, 1, 0});       // przesuwa cały dom
        for (auto* Part : House->GetAttachedActors()) Print(Part->GetName());
        House->SetTimer([House] { House->DestroyWithChildren(); }, 10);
    }
}
```

## Teren, rośliny i drogi

**Add → Landscape** dodaje teren. Karta **Landscape** w Details ma pędzle (podnoszenie, obniżanie, wygładzanie, wyrównanie, szum, erozja, malowanie warstw, sadzenie), generator wzgórz, deszcz, import i eksport wysokości oraz cztery warstwy materiałów. W widoku: lewy przycisk rysuje, Ctrl robi odwrotnie, Shift wygładza, Alt z kółkiem zmienia rozmiar, Escape kończy.

To samo z kodu (`SceneEditor/Landscape.hpp`):

```cpp
#include "Gameplay/Game.hpp"
#include "SceneEditor/Landscape.hpp"

BppClass()
class AIsland : public AActor {
protected:
    void BeginPlay() override {
        auto& Scene = GetWorld()->GetScene();
        const int Ground = Scene.AddLandscape(4, 1);                 // 4 x 4 części po 64 jednostki
        auto& Land = Scene.EditLandscape(Ground);
        FLandscapeNoise Hills;
        Hills.Seed = 7;
        Hills.Height = 30;
        Hills.Island = 1;
        const auto Area = Land.Generate(Hills);
        Land.Erode({40000});                                         // krople wody
        Land.AutoPaint({});                                          // skała na stromych miejscach
        Scene.LandscapeChanged(Ground, Area);                        // kolizje i rośliny

        auto& Plants = Scene.EditFoliage(Ground);
        FFoliageType Tree;
        Tree.Mesh = "*Tree";                                         // albo nazwa modelu z projektu
        Tree.Density = 1;                                            // sztuk na 100 jednostek kwadratowych
        Tree.SlopeMax = 25;
        Plants.Types = {Tree};
        const float Half = Scene.components[Ground].landscape->Size() / 2;
        Plants.Scatter(0, {-Half, -Half}, {Half, Half}, Scene.GroundOf(Ground), 7);

        float Height = 0;
        if (Scene.GroundBelow({10, 0, 10}, Height)) Print("Wysokość: " + std::to_string(Height));
    }
};
```

| Klasa lub funkcja | Działanie |
| --- | --- |
| `FLandscape::Apply(pędzel, miejsce, sekundy)` | Jeden krok pędzla. Zwraca zmieniony obszar. |
| `Height`, `HeightAt`, `Normal`, `LayerAt`, `Ray` | Wysokość, nachylenie, siła warstwy i trafienie promieniem. |
| `Import(plik, nisko, wysoko)`, `Export(plik)` | PNG 8 i 16 bitów oraz `.r16`. Zwracają opis błędu albo pusty tekst. |
| `Level(linia, szerokość, skos, warstwa)` | Wyrównuje pas pod drogą. |
| `FFoliage::Paint`, `Erase`, `Scatter`, `Settle` | Sadzenie, usuwanie, sadzenie według reguł i dopasowanie do nowego terenu. |
| `Scene::EditLandscape(i)` | Daje teren do zmiany. Kopiuje tylko to, czego potrzebuje cofanie. |

Teren zapisuje się razem z poziomem w osobnym pliku. Każda część ma sześć poziomów szczegółów, a rośliny są rysowane grupami po 16 × 16 jednostek. Rośliny z `Place Plants` i pędzla nie mają kolizji. Do drzew, w które można uderzyć, użyj **Place Objects**.

### Drogi, rzeki, tory, mury

**Add → Path or road** i wybór rodzaju. W widoku klikasz punkty, ciągniesz je, a Ctrl usuwa. **Level the ground** wyrównuje teren pod drogą.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ARoadBuilder : public AActor {
protected:
    void BeginPlay() override {
        auto& Scene = GetWorld()->GetScene();
        const int Road = Scene.AddPath({{0, 0, 0}, {30, 0, 10}, {60, 0, 0}}, FPath::EKind::Road);
        auto Path = *Scene.components[Road].path;
        Path.Width = 6;
        Scene.SetPath(Road, Path);
        Scene.LevelGround(Road, 4, 1);                               // skos 4 jednostki, warstwa 2
        glm::vec3 Place, Direction;
        if (Path.At(Path.Length() / 2, Place, Direction)) Print("Środek drogi: " + FVector(Place.x, Place.y, Place.z).ToString());
    }
};
```

### Świat z reguł (graf proceduralny)

**Content → Add → Procedural graph** otwiera graf: punkty powstają po lewej, reguły je przesiewają, a wynik sadzi rośliny, stawia obiekty, maluje lub wyrównuje teren. **Run** wykonuje graf dla zaznaczonego obiektu i zastępuje to, co zrobił wcześniej. Ten sam graf i **Seed** dają zawsze ten sam świat.

```cpp
#include "Gameplay/Game.hpp"
#include "SceneEditor/Procedural.hpp"

BppClass()
class AForestMaker : public AActor {
public:
    BppFunction()
    void Grow(std::string Landscape) {
        FProceduralGraph Graph;
        const auto Points = Graph.Add("Surface Points"), Slope = Graph.Add("Slope"), Away = Graph.Add("Path Distance"), Trees = Graph.Add("Place Plants");
        Graph.Find(Points)->values.Set("Density", 2.0);
        Graph.Find(Away)->values.Set("From", 5.0);                   // nic nie rośnie na drogach
        Graph.Connect(Points, Slope);
        Graph.Connect(Slope, Away);
        Graph.Connect(Away, Trees);
        auto& Scene = GetWorld()->GetScene();
        const auto Problem = Scene.RunProcedural(Scene.Find(Landscape), Graph);
        if (!Problem.empty()) Print(Problem);
    }
};
```

## Bardzo duże mapy

**Details → Scene → Large world → Make cells** dzieli poziom na komórki. Każda komórka to prefab, więc dwuklik otwiera ją do edycji, a **Back into the level** składa całość z powrotem. W grze działa `UWorldPartition`: czyta pliki w tle, ustawia obiekty małymi porcjami i usuwa dalekie. Z daleka komórka pokazuje uproszczony model.

W poziomie zostają tereny, drogi, kamery, obiekty ze złączami oraz wszystko z tagiem `Always`.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class AAirplane : public APawn {
public:
    AAirplane() { Source = CreateDefaultSubobject<UStreamingSourceComponent>("Source"); Source->Scale = 3; }   // wczytuje trzy razy dalej
    UStreamingSourceComponent* Source;
    FVector Home;
    BppFunction()
    void Teleport(FVector Where) {
        UWorldPartition::Get()->LoadNow(Where);                      // cel jest gotowy, zanim gracz tam trafi
        SetActorLocation(Where);
    }
protected:
    void BeginPlay() override {
        APawn::BeginPlay();
        Home = GetActorLocation();
        auto* World = UWorldPartition::Get();
        World->OnCellLoaded.Add([](const FPartitionCell& Cell) { Print("Wczytano " + Cell.asset); });
        World->OnOriginShifted.Add([this](FVector Shift) { Home -= Shift; });      // zapamiętane miejsca trzeba przesunąć
    }
};
```

**Move the middle at** przesuwa świat z powrotem do środka, gdy gracz odejdzie tak daleko, bo daleko od zera liczby są niedokładne. `UStreamingVolumeComponent` wczytuje jeden prefab, gdy ktoś podejdzie, np. wnętrze domu.

**Ograniczenia:** naraz może istnieć 2048 obiektów, a podzielić można poziom, który sam się w tej liczbie mieści. Większy świat powstaje z kilku poziomów lub z komórek dopisanych ręcznie. Jeden teren jest zawsze wczytany w całości.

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

**Cały poziom naraz:** `UGameplayStatics::SaveLevelToSlot("slot1")` zapisuje położenie i właściwości wszystkich obiektów, ich komponenty, graczy oraz to, co zniknęło lub powstało. `LoadLevelFromSlot("slot1")` przywraca ten stan w tym samym poziomie.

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
        if (GetActorLocation().Y < -50) LOG_ERR("Obiekt spadł ze sceny");             // latest.log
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

### Zadania z wynikiem i kolejnością

`FTaskGraph::Async<T>` zwraca `TTask<T>`. Wyjątek z zadania pojawia się w `Get()`.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ACounter : public AActor {
    TTask<int> Work;
protected:
    void BeginPlay() override {
        auto First = FTaskGraph::Run("Przygotuj", [] {}, {}, ETaskPriority::Low);
        Work = FTaskGraph::Async<int>("Licz", [] { int Sum = 0; for (int i = 0; i < 1000000; ++i) Sum += i % 7; return Sum; }, {First}, ETaskPriority::High);
    }
    void Tick(float) override { if (Work.IsValid() && Work.IsReady()) { Print("Wynik: " + std::to_string(Work.Get())); Work = {}; } }
    void EndPlay() override { if (Work.IsValid()) Work.Cancel(); }
};
```

### Zapis, pliki i ustawienia

| Klasa | Nagłówek | Do czego |
| --- | --- | --- |
| `FBinaryWriter`, `FBinaryReader` | `Core/Systems/Serialization.hpp` | Zapis binarny z sekcjami i wersjami. Zły plik daje `IsValid() == false`, a nie awarię. |
| `FMigrations` | `Core/Systems/Serialization.hpp` | Poprawia stare pliki krok po kroku. |
| `FVirtualFiles`, `FPackFile` | `Core/Systems/VirtualFiles.hpp` | Kilka folderów i paczek `.bpppak` jako jeden. Czytanie w tle. |
| `FConfig` | `Core/Systems/Config.hpp` | Ustawienia silnika, projektu i gracza jedno na drugim. |
| `GlobalMessages()` | `Core/MessageBus.hpp` | Wiadomości między modułami: od razu lub na końcu klatki. |
| `FStackAllocator`, `TFrameAllocator`, `TReusePool` | `Core/Systems/Memory.hpp` | Pamięć na jedną klatkę i ponowne używanie obiektów. |

```cpp
#include "Gameplay/Game.hpp"
#include "Core/Systems/Serialization.hpp"
#include "Core/Files.hpp"

struct FScore { std::string Name; int Points = 0; };
inline std::string PackScores(const std::vector<FScore>& Scores) {
    FBinaryWriter Out;
    Out.Begin("Scores", 2);                                          // nazwa i wersja
    Out << uint32_t(Scores.size());
    for (const auto& Score : Scores) Out << Score.Name << Score.Points;
    Out.End();
    return Out.Take();
}
inline std::vector<FScore> UnpackScores(const std::string& Bytes) {
    std::vector<FScore> Scores;
    FBinaryReader In(Bytes);
    uint32_t Count = 0;
    if (!In.Begin("Scores")) return Scores;
    In >> Count;
    for (uint32_t i = 0; i < Count && In.IsValid(); ++i) { FScore Score; In >> Score.Name >> Score.Points; if (In.IsValid()) Scores.push_back(Score); }
    return Scores;
}
inline bool SaveScores(const std::vector<FScore>& Scores) { return BPP::WriteFileSafely("Saved/Scores.bin", PackScores(Scores)); }   // stary plik zostaje, gdy zapis się nie uda
```

## Awarie i kopie

- **Po awarii** w `Saved` powstaje `Crash <data>.txt` z opisem, miejscem w kodzie i ostatnimi wpisami logu oraz plik `.dmp` dla debuggera.
- **Utrata karty graficznej** (np. nowy sterownik) zapisuje pracę i uruchamia program ponownie.
- **Skrypt bez końca:** po czasie z `s.ScriptTimeLimit` w logu pojawia się nazwa skryptu i miejsce, w którym utknął.
- **Kopie projektu:** raz dziennie i na żądanie (**File → Project copies**). **Check assets** szuka uszkodzonych i brakujących plików.
- **Zapis:** poziomy, assety i ustawienia są najpierw pisane obok, a dopiero potem podmieniane.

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
    static BPP::Mesh::FSimpleMesh Cells(const std::vector<Vertex>& Vertices, const std::vector<uint32_t>& Indices, size_t Target) {
        BPP::Mesh::FSimpleMesh Mesh;
        const float Size = 2.5f / std::sqrt(float(Target));
        std::map<std::array<int, 3>, uint32_t> Cells;
        std::vector<float> Count;
        for (const auto& V : Vertices) {
            const auto C = glm::ivec3(glm::floor(V.pos / Size));
            const auto [Cell, bNew] = Cells.try_emplace({C.x, C.y, C.z}, uint32_t(Mesh.vertices.size()));
            if (bNew) { Mesh.vertices.push_back(V); Count.push_back(1); }
            else { Mesh.vertices[Cell->second].pos += V.pos; ++Count[Cell->second]; }
            Mesh.parents.push_back(Cell->second);       // Dokąd trafił stary wierzchołek.
        }
        for (size_t i = 0; i < Count.size(); ++i) Mesh.vertices[i].pos /= Count[i];
        for (size_t t = 0; t < Indices.size(); t += 3) {
            const auto A = Mesh.parents[Indices[t]], B = Mesh.parents[Indices[t + 1]], C = Mesh.parents[Indices[t + 2]];
            if (A != B && B != C && C != A) for (const auto I : {A, B, C}) Mesh.indices.push_back(uint32_t(I));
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

## Pełne przykłady

Każdy blok to cały plik. Skopiuj go do `Engine/Content` (lub `Source` projektu), naciśnij Play i dodaj klasę do obiektu na karcie **Scripts**. Postać gracza, drzewo strażnika, teren i graf świata są w rozdziałach powyżej.

### Kamera za postacią

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class AChaseCamera : public AActor {
public:
    BppProperty()
    TActorRef<AActor> Target;
    BppProperty(Min=1, Max=50)
    float Distance = 6;
    BppProperty(Min=0, Max=20)
    float Smooth = 5;
protected:
    void BeginPlay() override { GetWorld()->SetViewTarget(this); }          // skrypt na obiekcie Camera
    void Tick(float DeltaTime) override {
        if (!Target) return;
        const auto Look = Target->GetActorLocation() + FVector(0, 1.5f, 0);
        auto Wanted = Look - Target->GetActorForwardVector() * Distance + FVector(0, 2, 0);
        FHitResult Wall;                                                          // kamera nie wchodzi w ściany
        if (GetWorld()->LineTraceSingle(Wall, Look, Wanted, Target.Get())) Wanted = Wall.ImpactPoint + Wall.ImpactNormal * 0.2f;
        SetActorLocation(FMath::VInterpTo(GetActorLocation(), Wanted, DeltaTime, Smooth));
        SetActorRotation(FMath::FindLookAtRotation(GetActorLocation(), Look));
    }
};
```

### Samochód

Obiekt: **Cube** ze skalą 2 × 0.6 × 4 i fizyką **Dynamic**.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ACar : public APawn {
public:
    ACar() { Engine = CreateDefaultSubobject<UVehicleComponent>("Engine"); }
    UVehicleComponent* Engine;
protected:
    void SetupInput(FInputComponent& Input) override {
        Input.BindAxis("MoveForward", this, &ACar::Gas);
        Input.BindAxis("MoveRight", this, &ACar::Turn);
        Input.BindAction("Jump", IE_Pressed, this, &ACar::HandbrakeOn);
        Input.BindAction("Jump", IE_Released, this, &ACar::HandbrakeOff);
    }
    void Tick(float) override {
        GetWorld()->SetCameraOrbit(GetActorLocation() + FVector(0, 1, 0), {12, GetActorRotation().Yaw, 0}, 9);
        GetWorld()->PrintString("Prędkość: " + std::to_string(int(FMath::Abs(Engine->GetForwardSpeed()) * 3.6f)) + " km/h", 0.1f, FColor::White, 1);
    }
    void Gas(float Value) { Engine->SetThrottle(Value); }
    void Turn(float Value) { Engine->SetSteering(Value); }
    void HandbrakeOn() { Engine->SetHandbrake(true); }
    void HandbrakeOff() { Engine->SetHandbrake(false); }
};
```

### Animowany NPC

Model z kośćmi `Villager`, graf animacji `Villager movement` ze zmienną `Speed` i montaż `Wave`.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class AVillager : public ACharacter {
public:
    AVillager() {
        bPlayerControlled = false;
        WalkSpeed = 1.5f;
        Body = CreateDefaultSubobject<UAnimationComponent>("Body");
        Body->Model = "Villager";
        Body->Graph = "Villager movement";
        Body->RelativeLocation = {0, -1, 0};
        Navigation = CreateDefaultSubobject<UNavigationComponent>("Navigation");
        Senses = CreateDefaultSubobject<UPerceptionComponent>("Senses");
    }
    UAnimationComponent* Body;
    UNavigationComponent* Navigation;
    UPerceptionComponent* Senses;
protected:
    void BeginPlay() override {
        ACharacter::BeginPlay();
        Senses->OnSeen.Add([this](AActor*) { Navigation->StopMovement(); Body->PlayMontage("Wave"); });
        SetTimer([this] { Walk(); }, 4, true);
        Walk();
    }
    void Walk() {
        FVector Place;
        if (UAISystem::Get()->RandomReachablePoint(GetActorLocation(), 12, Place)) Navigation->MoveTo(Place);
    }
    void Tick(float DeltaTime) override { ACharacter::Tick(DeltaTime); Body->SetNumber("Speed", GetVelocity().Size()); }
};
```

### Materiał

Materiał z węzłów robi się w edytorze, a parametry (`Scalar Parameter`, `Vector Parameter`) zmienia gra.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class AHotMetal : public AActor {
public:
    BppProperty(Min=0, Max=1)
    float Heat = 0;
protected:
    void BeginPlay() override { ApplyMaterial("Hot metal"); }                       // materiał z parametrami Glow i Roughness
    void Tick(float DeltaTime) override {
        Heat = FMath::Max(0.f, Heat - DeltaTime * 0.1f);
        SetVectorParameter("Glow", {4 * Heat, 1.2f * Heat, 0.2f * Heat});
        SetScalarParameter("Roughness", FMath::Lerp(0.3f, 0.7f, Heat));
    }
    void OnClicked() override { Heat = 1; }
};
```

### Prefab

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ASpawner : public AActor {
public:
    BppProperty()
    TAssetRef<EAssetType::Prefab> Enemy;
    BppProperty(Min=1, Max=100)
    int Most = 5;
protected:
    void BeginPlay() override { SetTimer([this] { Spawn(); }, 3, true); }
    void Spawn() {
        if (!Enemy || int(GetWorld()->GetAllActorsWithTag("Enemy").size()) >= Most) return;
        if (auto* Made = GetWorld()->SpawnPrefab(Enemy, GetActorLocation(), {0, FMath::RandRange(0.f, 360.f), 0})) Made->AddTag("Enemy");
    }
};
```

### Efekt cząsteczek

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class ACampfire : public AActor {
public:
    ACampfire() {
        Fire = CreateDefaultSubobject<UParticleComponent>("Fire");
        Fire->Effect = 0;                                                         // 0 ogień, 1 dym, 2 iskry, 3 wybuch, 4 śnieg
        Light = CreateDefaultSubobject<ULightComponent>("Light");
        Light->RelativeLocation = {0, 1, 0};
    }
    UParticleComponent* Fire;
    ULightComponent* Light;
protected:
    void Tick(float) override { Light->Intensity = 6 + std::sin(GetWorld()->GetTimeSeconds() * 9) * std::sin(GetWorld()->GetTimeSeconds() * 5.3f) * 2; }      // ogień migocze
};
```

### Interfejs gry

Stronę `HealthHud` zrób w HudEditorze (`hudeditor.exe`) z tekstem `HealthText` i przyciskiem `RestartButton`.

```cpp
#include "Gameplay/Game.hpp"

BppClass()
class HealthHud : public BPP::UserWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* HealthText = nullptr;
    BppFunction()
    void Restart() { GetWorld()->RestartLevel(); }                                // przypisz ją do OnClicked przycisku
    void Show(int Health) { HealthText->Text = "Życie: " + std::to_string(Health); }
};

BppClass()
class AHudOwner : public AActor {
    std::unique_ptr<HealthHud> Hud;
public:
    int Health = 100;
protected:
    void BeginPlay() override { Hud = BPP::CreateWidget<HealthHud>(); if (Hud) Hud->AddToViewport(); }
    void Tick(float) override { if (Hud) Hud->Show(Health); }
    void EndPlay() override { Hud.reset(); }
};
```

## Unreal Engine a BPP Engine

| Unreal | BPP Engine |
| --- | --- |
| `UCLASS()`, `UPROPERTY()`, `UFUNCTION()` | `BppClass()`, `BppProperty()`, `BppFunction()`. `GENERATED_BODY()` nie jest potrzebne. |
| `AActor`, `APawn`, `ACharacter` | Te same nazwy i główne funkcje. |
| `SetupPlayerInputComponent(UInputComponent*)` | `SetupInput(FInputComponent& Input)`, dalej `Input.BindAction(…)`. |
| `NotifyHit`, `NotifyActorBeginOverlap` | `OnHit`, `OnBeginOverlap`. |
| `AGameModeBase`, `APlayerController`, `UGameInstance` | `AGameMode`, `APlayerController`, `UGameInstance`. |
| `CreateDefaultSubobject`, `UStaticMeshComponent` | Te same nazwy. |
| `USTRUCT()`, `TArray` w `UPROPERTY()` | `BppStruct()`, `std::vector` w `BppProperty()`. |
| `TSoftObjectPtr`, `TWeakObjectPtr` | `TAssetRef<EAssetType::…>`, `TActorRef<T>`, `TWeakObjectPtr<T>`. |
| Blueprint jako prefab | Prefab: `SpawnPrefab("Nazwa")`. |
| `UUserWidget`, `meta=(BindWidget)` | `BPP::UserWidget`, `BppProperty(BindWidget)`. |
| `GEngine->AddOnScreenDebugMessage` | `Print(…)` lub `GetWorld()->PrintString(…)`. |
| `UE_LOG` | `LOG_OUT`, `LOG_WARN`, `LOG_ERR`. |
| `FString`, `TEXT("…")` | `std::string`, zwykły tekst. |
| `TArray`, `TMap` | `std::vector`, `std::map`. |
| `UKismetMathLibrary`, `UGameplayStatics` | `FMath`, `UGameplayStatics`. |
| Oś Z w górę, centymetry | Oś Y w górę, metry, −Z do przodu. |
| `Super::BeginPlay()` | Nazwa klasy bazowej: `ACharacter::BeginPlay()`. |

## Czego jeszcze nie ma

- Padów, kilku widoków naraz i okien poza programem. Pełna lista jest w docs/ROADMAP.md.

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
| `bool IsComponentClass(const BppClass& Class)` | True for components, which can be added to an object in the same way. |
| `std::vector<std::pair<std::string, BppValue>> DefaultValues(const BppClass& Class)` | All properties with the values of a new object, by name. |

#### FHitResult

What a line or a collision touched.

| Deklaracja | Opis |
| --- | --- |
| `bool bBlockingHit = false` |  |
| `FVector ImpactPoint, ImpactNormal` |  |
| `float Distance = 0` |  |
| `std::string Surface` | Name of the surface from the physics material, for example "Metal". |
| `float Impulse = 0` | Strength of a collision. 0 for a line. |
| `AActor* Actor = nullptr` |  |
| `class UPrimitiveComponent* Component = nullptr` | Part of the actor that was touched. Null for the object itself. |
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
| `void OnBroken()` | The object fell into pieces, see "Breaks" in Details and UWorld::BreakActor. It is hidden now. |
| `void OnBeginOverlap(AActor* Other)` |  |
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
| `std::vector<AActor*> GetAttachedActors() const` |  |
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
| `void SetLampSettings(const FLampSettings& Settings)` | Everything else about a lamp: cone, rectangle, shadows. For example auto L = GetLampSettings(); L.type = ELightType::Spot; L.shadows = true; SetLampSettings(L); |
| `FLampSettings GetLampSettings() const` |  |
| `bool SetMaterialMap(EMaterialMap Map, const std::string& Texture)` | Use a picture for a part of the surface: EMaterialMap::Normal, Roughness, Metallic and others. "Rust#1" reads the second channel. |
| `bool SetScalarParameter(const std::string& Name, float Value)` | Change a parameter of a material made of nodes, for this object alone. False if the material has no such parameter. Fast enough for every frame. |
| `bool SetVectorParameter(const std::string& Name, const BPP::FLinearColor& Value)` |  |
| `bool SetTextureParameter(const std::string& Name, const std::string& Texture)` |  |
| `float GetScalarParameter(const std::string& Name) const` |  |
| `BPP::FLinearColor GetVectorParameter(const std::string& Name) const` |  |
| `void SetEmissionColor(const BPP::FLinearColor& Color)` |  |
| `void SetClearCoat(float Strength, float Roughness = .1f)` | A thin layer of varnish, 0 to 1. |
| `void SetTwoSided(bool bTwoSided)` | The back of the surface is visible as well. |
| `void SetAlphaCut(float Opacity)` | Pixels of the texture with less opacity become holes. 0 switches it off. |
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
| `void DestroyWithChildren()` | The same for everything that is attached to it, for example all parts of a prefab. |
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
| `template<class T> T* CreateDefaultSubobject(const std::string& Name)` | Component that every actor of this class has. Call it in the constructor. |
| `template<class T> T* AddComponent(const std::string& Name = {})` | New component while the game runs. It has begun play when this returns. Null outside of the game. |
| `UActorComponent* AddComponent(const std::string& ClassName, const std::string& Name)` | The same with the name of a class. Null when it is no component. |
| `template<class T> T* GetComponentByClass() const` | First component of a class or of one that derives from it. |
| `template<class T> std::vector<T*> GetComponents() const` |  |
| `UActorComponent* FindComponent(const std::string& Name) const` |  |
| `size_t GetNumComponents() const` |  |
| `USceneComponent* GetRootComponent() const` | The object itself as a component. Everything without another parent is attached to it. |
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
| `AActor* SpawnPrefab(const std::string& Asset, const FVector& Location = {}, const FRotator& Rotation = {}, const FVector& Scale = FVector(1))` | Place an instance of a prefab. Returns its root, and all other objects are attached to it. Their scripts have begun. |
| `bool DestroyActor(AActor* Actor)` |  |
| `AActor* FindActor(const std::string& Name)` | Object with this name. Works for objects without scripts as well. |
| `template<class T> T* FindActor(const std::string& Name)` |  |
| `template<class T> std::vector<T*> GetAllActorsOfClass()` |  |
| `template<class T> std::vector<T*> GetAllComponents() const` | Components of a class on all objects, also on those without a class of their own. |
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
| `AInfo* CreateInfo(const std::string& ClassName)` | New controller, state or other class deriving from AInfo. It ends with the level. |
| `template<class T> T* CreateInfo()` |  |
| `std::vector<AInfo*> GetInfos() const` |  |
| `template<class T> T* GetInfo() const` |  |
| `static UGameInstance* GetGameInstance()` | Lives until Stop, also while levels change. |
| `template<class T> static T* GetGameInstance()` |  |
| `template<class T> T* GetSubsystem() const` | The one object of a class deriving from UWorldSubsystem or UGameInstanceSubsystem. |
| `FJson SaveState() const` | Places and properties of all objects, destroyed and spawned ones, components and players. |
| `bool LoadState(const FJson& Data)` | Return to a saved state of the same level. |
| `bool LineTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, const AActor* Ignore = nullptr)` | First object with physics between two points. |
| `std::vector<AActor*> SphereOverlapActors(const FVector& Center, float Radius, const AActor* Ignore = nullptr)` |  |
| `std::vector<FHitResult> LineTraceMulti(const FVector& Start, const FVector& End, const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF)` | Everything along a line, the nearest first. |
| `bool SphereTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, float Radius, const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF)` | Move a shape along a line and find what it touches first. The half height of a capsule contains its round ends. |
| `bool BoxTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, const FVector& HalfSize, const FRotator& Rotation = FRotator(), const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF)` |  |
| `bool CapsuleTraceSingle(FHitResult& Hit, const FVector& Start, const FVector& End, float Radius, float HalfHeight, const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF)` |  |
| `std::vector<AActor*> BoxOverlapActors(const FVector& Center, const FVector& HalfSize, const FRotator& Rotation = FRotator(), const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF)` |  |
| `std::vector<AActor*> CapsuleOverlapActors(const FVector& Center, float Radius, float HalfHeight, const AActor* Ignore = nullptr, uint16_t LayerMask = 0xFFFF)` |  |
| `int BreakActor(AActor* Actor, const FVector& Point, const FVector& Impulse = FVector())` | Break an object into pieces, for example after an explosion. Returns how many. See "Breaks" in Details. |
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
| `FMessageBus& GetMessages()` | Events between parts of the game that do not know each other, see Core/MessageBus.hpp. |
| `static const char* RunningScript()` | Class and function that is running now, or null. Other threads may ask, for example for reports. |
| `static uint64_t ScriptCall()` | Number of the running call, 0 between calls. The same number for a long time means a loop without an end. |
| `FArena& GetFrameArena()` | Memory for this frame only: TArenaVector<int> List(GetWorld()->GetFrameArena()); It is empty again at the next Tick. |
| `static float PhysicsStep()` | Seconds of one step of physics, 1/120 unless p.StepRate was changed. |
| `void SetViewTarget(const AActor* Actor)` | Look through a camera object, or from the place of any other object. |
| `bool HasViewTarget() const` |  |
| `bool SetViewTarget(const std::string& Name)` |  |
| `void SetCameraLocationAndRotation(const FVector& Location, const FRotator& Rotation, float FieldOfView = 0)` | Place the view freely. Field of view 0 keeps the present one. |
| `void SetCameraOrbit(const FVector& Target, const FRotator& Rotation, float Distance, float FieldOfView = 0)` | Look at a point from a distance. Yaw 0 looks along -Z. |
| `FVector GetCameraLocation() const` |  |
| `FRotator GetCameraRotation() const` |  |
| `BPP::SceneEditor::FEnvironment& GetEnvironment()` | Direct access to everything in Details, Scene. Stop gives the old values back. |
| `FPostProcess& GetLook()` | How the picture looks: glow, focus, colors, reflections and more. Changes are visible at once. GetWorld()->GetLook().Bloom = .5f; GetWorld()->GetLook().FocusDistance = 4; |
| `bool SetLook(const std::string& Preset, float Seconds = 0)` | A ready look: Neutral, Realistic, Cinematic, Night, Dream or OldFilm. With seconds it changes slowly. |
| `void SetLook(const FPostProcess& Look, float Seconds = 0)` |  |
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
| `void AfterAnimations()` | Tell components what their animations did. |
| `void EndPlay(bool stop = true)` | *stop*: False while another level follows, so the game instance stays. |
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
| `void UseEditorView()` | Keep scripted cameras separate from the editor's inspection view. |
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
| `static bool SaveLevelToSlot(const std::string& Slot)` | Save or load the whole level: every object with its properties, see UWorld::SaveState. |
| `static bool LoadLevelFromSlot(const std::string& Slot)` |  |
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

**`Engine/Renderer/PostSettings.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `const std::vector<FPostField>& PostFields()` |  |
| `FJson PostToJson(const FPostProcess& settings)` | Only what differs from the default. |
| `void PostFromJson(const FJson& json, FPostProcess& settings)` |  |
| `FPostProcess MixPost(const FPostProcess& a, const FPostProcess& b, float weight)` | Mix two looks. Choices change in the middle. |
| `bool PostPreset(const std::string& name, FPostProcess& settings)` | A complete look by name: "Neutral", "Realistic", "Cinematic", "Night", "Dream", "OldFilm". False for unknown ones. |

#### FPostProcess

How the finished picture looks. Every scene has one, and volumes can change it in a part of the world. All values are numbers, so two of them can be mixed. PostFields describes each one for the editor, files and scripts.

| Deklaracja | Opis |
| --- | --- |
| `float ToneCurve = 0` | 0 as in the settings of the program, 1 none, 2 ACES, 3 film, 4 neutral. |
| `float Exposure = 0` | Brighter or darker in stops. 1 is twice as bright. |
| `float AutoExposure = 0` | 1 measures the picture and follows it like an eye. |
| `float MinExposure = -4, MaxExposure = 4` | Limits of the measured brightness in stops. |
| `float ExposureSpeed = 1.5f` | How fast the eye gets used to another brightness. |
| `float MiddleGray = .18f` | Brightness that the measured picture gets. |
| `float Bloom = 0` | Glow around bright places. |
| `float BloomThreshold = 1` | Only brighter places glow. 0 lets everything glow a little. |
| `float BloomSize = .65f` |  |
| `float LensFlare = 0` | Reflections of bright places inside of the lens. |
| `float Saturation = 1, Contrast = 1` |  |
| `float Temperature = 0, Tint = 0` | -1 is cold or green, 1 is warm or pink. |
| `glm::vec3 Lift{0}, Gamma{1}, Gain{1}` | Color of dark, middle and bright places. |
| `float Vignette = 0` | Darker corners. |
| `float Grain = 0` | Noise of a film. |
| `float ChromaticAberration = 0` | Colored edges near the border. |
| `float FocusDistance = 0` | Distance to the sharp part. 0 keeps everything sharp. |
| `float FocusRange = 1` | Depth of the part that stays sharp. |
| `float FocusBlur = 10` | Largest blur in pixels of a picture with 1080 lines. |
| `float MotionBlur = 0` | Trace of fast movements. .5 is the shutter of a film. |
| `float AmbientOcclusion = 0` | Darker corners and gaps, calculated from the picture (GTAO). |
| `float OcclusionRadius = .6f` | Largest distance of what darkens a place. |
| `float Reflections = 0` | Mirrors what is visible on the screen (SSR). |
| `float ContactShadows = 0` | Length of small shadows that shadow maps miss. |
| `float SoftShadows = 0` | Width of the sun. Edges become softer with the distance to what covers them. |
| `float SkyLight = 0` | Light and mirrors from the sky, a picture or probes (IBL). 0 uses the simple ambient light. |
| `float VolumetricFog = 0` | 1 lets lamps and the sun shine through the fog of the scene. |
| `float FogDistance = 80` | Depth of the volume. |
| `float FogScattering = .5f` | Positive values shine mostly towards the camera. |
| `bool operator==(const FPostProcess& o) const` |  |
| `bool operator!=(const FPostProcess& o) const` |  |

#### FPostField

One value of FPostProcess.

| Deklaracja | Opis |
| --- | --- |
| `const char *Name, *Group, *Label, *Tooltip` |  |
| `size_t Offset = 0` |  |
| `int Parts = 1` |  |
| `float Low = 0, High = 1, Step = .01f` |  |
| `int Digits = 2` |  |
| `std::vector<const char*> Choices` | Texts for a value that is a choice. |
| `float& Of(FPostProcess& p, int part = 0) const` |  |
| `float Of(const FPostProcess& p, int part = 0) const` |  |

**`Engine/Renderer/SceneLights.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum ELightType { Point, Spot, Area, Probe, Look }` | Kinds of FSceneLight and of lamps in a scene. |
| `uint32_t MaxSceneLights = 256, MaxLampViews = 96, LampUpdates = 12, MaxProbes = 8` |  |
| `uint32_t ClusterCount = 16 * 9 * 24, ClusterStride = 64` |  |

#### FSceneLight

A lamp as the renderer needs it.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 position{0}` |  |
| `float range = 6` |  |
| `glm::vec3 color{1}` |  |
| `float power = 1` |  |
| `ELightType type = ELightType::Point` |  |
| `glm::vec3 direction{0, -1, 0}, right{1, 0, 0}` |  |
| `float inner = 25, outer = 35` | Half angles of the cone in degrees. |
| `float width = 1, height = 1` |  |
| `bool shadows = false, contact = false` |  |
| `float softness = 0` | Size of the source. Shadows become softer with the distance. |
| `float fog = 1` | Strength in volumetric fog. |
| `uint32_t picture = UINT32_MAX` | Texture that colors the light. |
| `uint32_t id = 0` | The same number for the same lamp in every frame. |

#### FSceneProbe

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 position{0}, half{5}` |  |
| `float fade = 1` | Distance from the border over which the probe appears. |
| `uint32_t id = 0` |  |
| `bool operator==(const FSceneProbe& o) const` |  |

#### FGpuLight

| Deklaracja | Opis |
| --- | --- |
| `glm::vec4 place, color, direction, side, more, extra` |  |

#### FLampView

| Deklaracja | Opis |
| --- | --- |
| `glm::mat4 matrix{1}` |  |
| `glm::vec4 rect{0}` |  |

#### FLampAtlas

Which part of the shadow map belongs to which lamp, and what has to be drawn again.

| Deklaracja | Opis |
| --- | --- |
| `void Assign(const std::vector<FSceneLight>& lights, glm::vec3 eye, uint32_t size, std::vector<int>& first)` | Give every lamp with shadows its place. Near and large lamps get more texels. *first*: Receives the first view of every lamp, or -1. |
| `void Moved(glm::vec3 center, float radius)` | Something moved here, so lamps that reach it need a new shadow. |
| `void Everything()` |  |
| `std::vector<uint32_t> TakeUpdates(uint32_t most = LampUpdates)` | Views to draw in this frame, the longest waiting first. They count as drawn afterwards. |
| `const std::vector<FLampView>& Views() const` |  |
| `bool IsReady(uint32_t view) const` | The view was drawn at least once. |
| `uint32_t NumWaiting() const` |  |

**`Gameplay/Components.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum ECollisionResponse { None, Overlap, Block }` |  |
| `using FComponentOverlapSignature = TMulticastDelegate<UPrimitiveComponent*, AActor*>` | Something entered or left: this component and the other actor. |
| `enum EComponentShape { Cube, Sphere, Plane, Cylinder, Cone, Torus, Capsule }` |  |
| `enum ELampType { Point, Spot, Area }` |  |

#### UActorComponent

`class UActorComponent : public UObject`

| Deklaracja | Opis |
| --- | --- |
| `std::string ComponentName` | Name inside of the actor. Empty takes the name of the class. |
| `bool bAutoActivate = true` | Active from the start. |
| `AActor* GetOwner() const` |  |
| `UWorld* GetWorld() const` |  |
| `const std::string& GetName() const` |  |
| `void Activate()` | An inactive component does not tick and does nothing by itself. |
| `void Deactivate()` |  |
| `void SetActive(bool bActive)` |  |
| `bool IsActive() const` |  |
| `bool IsRegistered() const` |  |
| `bool HasBegunPlay() const` |  |
| `void DestroyComponent()` | Remove it from the actor at the end of the frame. |
| `bool IsPendingKill() const` |  |
| `std::vector<std::string> ComponentTags` |  |
| `bool ComponentHasTag(const std::string& Tag) const` |  |
| `bool bCanEverTick = true` | False skips TickComponent and FixedTick. |
| `void OnRegister()` | The component belongs to an actor in the world now. Things in the scene are made here. |
| `void OnUnregister()` |  |
| `void InitializeComponent()` | After all components of the actor are registered. |
| `void BeginPlay()` |  |
| `void TickComponent(float DeltaTime)` |  |
| `void FixedTick(float DeltaTime)` | Before every step of physics. |
| `void UpdateScene()` | At the end of the frame, after everything has moved. Parents come before their children. |
| `void AfterAnimation()` | After the bones of all characters have moved. |
| `void PrepareStep(float DeltaTime)` | Colliders take their place before a step of physics, also while the component does not tick. |
| `void EndPlay()` |  |
| `void OnActivated()` |  |
| `void OnDeactivated()` |  |
| `void OnReloaded()` | New code was loaded while the game runs. |

#### USceneComponent

`class USceneComponent : public UActorComponent`

Component with a place. Its transform is relative to the component it is attached to, or to the actor.

| Deklaracja | Opis |
| --- | --- |
| `FVector RelativeLocation` |  |
| `FRotator RelativeRotation` |  |
| `FVector RelativeScale = FVector(1)` |  |
| `std::string AttachTo` | Name of the component that carries this one. Empty is the actor itself. |
| `bool bVisible = true` |  |
| `bool IsRootComponent() const` | The component of the actor itself. Moving it moves the actor. |
| `void AttachToComponent(USceneComponent* Parent, bool bKeepWorldTransform = false)` | *bKeepWorldTransform*: It stays where it is now. Otherwise the relative transform is kept. |
| `void DetachFromComponent(bool bKeepWorldTransform = true)` |  |
| `USceneComponent* GetAttachParent() const` |  |
| `const std::vector<USceneComponent*>& GetAttachChildren() const` |  |
| `FTransform GetComponentTransform() const` |  |
| `FVector GetComponentLocation() const` |  |
| `FRotator GetComponentRotation() const` |  |
| `FVector GetComponentScale() const` |  |
| `FVector GetForwardVector() const` |  |
| `FVector GetRightVector() const` |  |
| `FVector GetUpVector() const` |  |
| `FTransform GetRelativeTransform() const` |  |
| `void SetRelativeTransform(const FTransform& Transform)` |  |
| `void SetRelativeLocation(const FVector& Location)` |  |
| `void SetRelativeRotation(const FRotator& Rotation)` |  |
| `void SetRelativeScale(const FVector& Scale)` |  |
| `void AddRelativeLocation(const FVector& Offset)` |  |
| `void AddRelativeRotation(const FRotator& Rotation)` |  |
| `void SetWorldTransform(const FTransform& Transform)` |  |
| `void SetWorldLocation(const FVector& Location)` |  |
| `void SetWorldRotation(const FRotator& Rotation)` |  |
| `void SetVisibility(bool bShow)` |  |
| `bool IsVisible() const` | False when it, one of its parents or the actor is hidden. |
| `FTransform GetSocketTransform() const` | Where attached components begin. A spring arm returns its end. |

#### UPrimitiveComponent

`class UPrimitiveComponent : public USceneComponent`

Component with a form in the scene. The renderer and physics treat it like any other object.

| Deklaracja | Opis |
| --- | --- |
| `ECollisionResponse Collision = ECollisionResponse::None` | Overlap only reports, Block also stops moving objects. |
| `bool bCastShadow = true` |  |
| `FComponentOverlapSignature OnComponentBeginOverlap, OnComponentEndOverlap` |  |
| `FComponentHitSignature OnComponentHit` |  |
| `std::vector<AActor*> GetOverlappingActors() const` | Actors that touch it now. |
| `int GetSceneIndex() const` | Place of its object in the scene arrays, or -1. |
| `void OnRegister()` |  |
| `void OnUnregister()` |  |
| `void PrepareStep(float DeltaTime)` |  |
| `void UpdateScene()` |  |
| `int CreateSceneObject() = 0` | Make the object of the scene. Returns its index. |
| `FVector GetShapeScale() const` | Size of the object relative to the component. |
| `void ApplyProperties(int Index)` | Give changed properties to the object. Called in every frame. |
| `bool ShowsObject() const` |  |
| `void CreateObject()` |  |

#### UMeshComponent

`class UMeshComponent : public UPrimitiveComponent`

Look of a mesh. An empty texture and material keep the usual surface.

| Deklaracja | Opis |
| --- | --- |
| `TAssetRef<EAssetType::Material> Material` |  |
| `TAssetRef<EAssetType::Texture> Texture` |  |
| `BPP::FLinearColor Color` |  |
| `FMaterial GetSurface() const` | Every value of the surface. Material assets are applied before. |
| `void SetSurface(const FMaterial& Values)` |  |
| `void ApplyProperties(int Index)` |  |

#### UStaticMeshComponent

`class UStaticMeshComponent : public UMeshComponent`

| Deklaracja | Opis |
| --- | --- |
| `TAssetRef<EAssetType::Mesh> Mesh` | Mesh asset. Empty shows the shape. |
| `EComponentShape Shape = EComponentShape::Cube` |  |
| `void SetStaticMesh(const std::string& Asset)` | Show another mesh asset, also while the game runs. |
| `int CreateSceneObject()` |  |
| `void ApplyProperties(int Index)` |  |

#### UShapeComponent

`class UShapeComponent : public UPrimitiveComponent`

Invisible form for collisions and triggers.

| Deklaracja | Opis |
| --- | --- |
| `bool bDrawShape = false` | Draw the outline while the game runs. |
| `bool ShowsObject() const` |  |
| `void TickComponent(float DeltaTime)` |  |

#### UBoxComponent

`class UBoxComponent : public UShapeComponent`

| Deklaracja | Opis |
| --- | --- |
| `FVector BoxExtent = FVector(.5f)` | Half of each side. |
| `int CreateSceneObject()` |  |
| `FVector GetShapeScale() const` |  |

#### USphereComponent

`class USphereComponent : public UShapeComponent`

| Deklaracja | Opis |
| --- | --- |
| `float SphereRadius = .5f` |  |
| `int CreateSceneObject()` |  |
| `FVector GetShapeScale() const` |  |

#### UCapsuleComponent

`class UCapsuleComponent : public UShapeComponent`

| Deklaracja | Opis |
| --- | --- |
| `float CapsuleRadius = .25f` |  |
| `float CapsuleHalfHeight = .5f` | From the middle to the top, with the round end. |
| `int CreateSceneObject()` |  |
| `FVector GetShapeScale() const` |  |

#### ULightComponent

`class ULightComponent : public UPrimitiveComponent`

Lamp. It shines down in local space, so a lamp without a rotation lights the floor. A scene shows up to 256 of them.

| Deklaracja | Opis |
| --- | --- |
| `float Intensity = 6` |  |
| `float Range = 6` |  |
| `BPP::FLinearColor LightColor{1, .82f, .58f, 1}` |  |
| `ELampType LightType = ELampType::Point` | Spot shines in a cone, Area is a bright rectangle. |
| `float InnerConeAngle = 25` | Half angles of the cone in degrees. |
| `float OuterConeAngle = 35` |  |
| `float SourceWidth = 1` |  |
| `float SourceHeight = 1` |  |
| `bool bLightShadows = false` |  |
| `bool bContactShadows = false` | Small shadows where things touch, when the look of the scene allows them. |
| `float ShadowSoftness = 0` | Size of the source. Shadows become softer with the distance. |
| `float VolumetricIntensity = 1` | Strength in volumetric fog. |
| `TAssetRef<EAssetType::Texture> LightPicture` | Picture that colors the light, like a slide in a projector. |
| `int CreateSceneObject()` |  |
| `void ApplyProperties(int Index)` |  |

#### UReflectionProbeComponent

`class UReflectionProbeComponent : public UPrimitiveComponent`

Takes a picture of its surroundings, which shiny surfaces inside of its box mirror. Works with a sky light or without.

| Deklaracja | Opis |
| --- | --- |
| `FVector BoxExtent = FVector(5, 5, 5)` | Half size of the box. |
| `float BlendDistance = 1` |  |
| `int CreateSceneObject()` |  |
| `void ApplyProperties(int Index)` |  |

#### UPostProcessComponent

`class UPostProcessComponent : public UPrimitiveComponent`

Changes the look of the picture while the camera is inside of its box. Set Look in C++, or choose a ready one with Preset.

| Deklaracja | Opis |
| --- | --- |
| `std::string Preset` | Neutral, Realistic, Cinematic, Night, Dream or OldFilm. Empty uses Look. |
| `FVector BoxExtent = FVector(5, 5, 5)` |  |
| `float BlendDistance = 1` |  |
| `FPostProcess Look` |  |
| `int CreateSceneObject()` |  |
| `void ApplyProperties(int Index)` |  |

#### UCameraComponent

`class UCameraComponent : public USceneComponent`

The view of the actor. The last one that was activated is used. SetViewTarget chooses the one of another actor.

| Deklaracja | Opis |
| --- | --- |
| `float FieldOfView = 70` |  |
| `bool bUsePawnControlRotation = false` | Look where the player looks instead of where the component points. Only on pawns. |
| `FRotator GetViewRotation() const` |  |
| `void OnActivated()` |  |
| `void UpdateScene()` |  |

#### USpringArmComponent

`class USpringArmComponent : public USceneComponent`

Holds a camera at a distance and pulls it closer when a wall is between.

| Deklaracja | Opis |
| --- | --- |
| `float TargetArmLength = 4` |  |
| `FVector SocketOffset` | Added to the end of the arm, along its axes. |
| `bool bUsePawnControlRotation = true` |  |
| `bool bDoCollisionTest = true` |  |
| `float CameraLagSpeed = 0` | Speed with which the end follows. 0 follows at once. |
| `void BeginPlay()` |  |
| `void UpdateScene()` |  |
| `FTransform GetSocketTransform() const` |  |

#### UPhysicsComponent

`class UPhysicsComponent : public UActorComponent`

Physics of the actor itself as a component.

| Deklaracja | Opis |
| --- | --- |
| `int Kind = 1` | 1 dynamic, 2 static, 3 kinematic, 4 trigger, 5 character. |
| `float Mass = 1` |  |
| `float Bounce = .35f` |  |
| `float Friction = .5f` |  |
| `float GravityScale = 1` |  |
| `void AddForce(const FVector& Force)` |  |
| `void AddImpulse(const FVector& Impulse)` |  |
| `void OnRegister()` |  |

#### UParticleComponent

`class UParticleComponent : public USceneComponent`

Particle effect that follows the component.

| Deklaracja | Opis |
| --- | --- |
| `int Effect = 0` | 0 fire, 1 smoke, 2 sparks, 3 explosion, 4 snow. |
| `float Size = 1` |  |
| `float Amount = 1` |  |
| `void OnActivated()` |  |
| `void OnDeactivated()` |  |
| `void UpdateScene()` |  |
| `void EndPlay()` |  |

#### USplineComponent

`class USplineComponent : public USceneComponent`

Smooth curve through points, for paths, rails and roads. The points are relative to the component.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FVector> Points = {FVector(0, 0, 0), FVector(0, 0, -5)}` |  |
| `bool bClosedLoop = false` |  |
| `bool bDrawSpline = false` | Draw the curve while the game runs. |
| `float GetSplineLength() const` | Length of the curve. Call UpdateSpline after changing Points. |
| `FVector GetLocationAtDistance(float Distance) const` | Point of the world at a distance along the curve. A closed curve starts again at its end. |
| `FVector GetDirectionAtDistance(float Distance) const` |  |
| `FTransform GetTransformAtDistance(float Distance) const` |  |
| `float FindDistanceNearestTo(const FVector& Location) const` | Distance along the curve that is nearest to a point of the world. |
| `void UpdateSpline()` |  |
| `void TickComponent(float DeltaTime)` | Length up to each step. |

#### UMovementComponent

`class UMovementComponent : public UActorComponent`

Base of components that move their actor.

| Deklaracja | Opis |
| --- | --- |
| `FVector Velocity` |  |
| `float GetMaxSpeed() const` |  |
| `void StopMovement()` | Stop at once. |

**`Gameplay/Framework.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EMatchState { WaitingToStart, InProgress, Ended }` |  |
| `enum EPathResult { Reached, Blocked, Aborted }` |  |

#### AInfo

`class AInfo : public UObject`

Part of a level that is no object in the scene.

| Deklaracja | Opis |
| --- | --- |
| `UWorld* GetWorld() const` |  |
| `bool bCanEverTick = true` |  |
| `void BeginPlay()` |  |
| `void Tick(float DeltaTime)` |  |
| `void EndPlay()` |  |
| `void SetupInput(FInputComponent& Input)` | Connect keys to functions. Called before BeginPlay and again after new code was loaded. |

#### APlayerState

`class APlayerState : public AInfo`

Numbers of one player.

| Deklaracja | Opis |
| --- | --- |
| `std::string PlayerName = "Player"` |  |
| `int Score = 0` |  |
| `void AddScore(int Points)` |  |

#### AGameState

`class AGameState : public AInfo`

Numbers of the whole match.

| Deklaracja | Opis |
| --- | --- |
| `EMatchState MatchState = EMatchState::WaitingToStart` |  |
| `float MatchTime = 0` | Seconds since the match began. |
| `void Tick(float DeltaTime)` |  |

#### AController

`class AController : public AInfo`

Controls a pawn. The pawn may die and be replaced, the controller stays.

| Deklaracja | Opis |
| --- | --- |
| `void Possess(APawn* Pawn)` | Take control. The last controller of the pawn loses it. |
| `void UnPossess()` |  |
| `APawn* GetPawn() const` | Null after the pawn was destroyed. |
| `template<class T> T* GetPawn() const` |  |
| `FRotator GetControlRotation() const` |  |
| `void SetControlRotation(const FRotator& Rotation)` |  |
| `void OnPossess(APawn* Pawn)` |  |
| `void OnUnPossess()` |  |

#### APlayerController

`class APlayerController : public AController`

| Deklaracja | Opis |
| --- | --- |
| `APlayerState* PlayerState = nullptr` |  |
| `void SetShowMouseCursor(bool bShow)` |  |
| `bool GetHitResultUnderCursor(FHitResult& Hit, float MaxDistance = 1000) const` | First thing with physics under the mouse. |

#### AAIController

`class AAIController : public AController`

Moves a pawn without a player. It uses the navigation mesh of the level, or walks straight where there is none. See AI.hpp for senses and behavior trees.

| Deklaracja | Opis |
| --- | --- |
| `void MoveToLocation(const FVector& Goal, float AcceptanceRadius = .5f)` | Walk to a place. OnMoveCompleted tells how it ended. |
| `void MoveToActor(AActor* Goal, float AcceptanceRadius = 1.5f, bool bStop = false)` | Follow an actor until StopMovement, or until it is reached when bStop is true. |
| `void StopMovement()` |  |
| `bool IsMoving() const` |  |
| `class UNavigationComponent* GetNavigation() const` | The component that moves the pawn. It is added when it is needed. |
| `void SetFocus(AActor* Actor)` | Keep looking at something. Null looks along the way. |
| `bool LineOfSightTo(const AActor* Other, float MaxDistance = 1000) const` | Nothing with physics stands between the pawn and the other actor. |
| `TMulticastDelegate<AAIController*, EPathResult> OnMoveCompleted` |  |
| `float BlockedTime = 1.5f` | Seconds without getting closer until the way counts as blocked. |
| `void Tick(float DeltaTime)` | Pawn whose movement is reported. |

#### AGameMode

`class AGameMode : public BppScript`

Rules of the game.

| Deklaracja | Opis |
| --- | --- |
| `std::string DefaultPawnClass` | Classes by name. An empty pawn class spawns nothing. |
| `std::string PlayerControllerClass = "APlayerController"` |  |
| `std::string PlayerStateClass = "APlayerState"` |  |
| `std::string GameStateClass = "AGameState"` |  |
| `bool bStartMatchAtOnce = true` | The match begins together with the level. Otherwise call StartMatch. |
| `UWorld* GetWorld() const` |  |
| `AGameState* GetGameState() const` |  |
| `APlayerController* GetPlayerController() const` |  |
| `void StartMatch()` |  |
| `void EndMatch()` |  |
| `void RestartPlayer()` | Give the player a new pawn at a start. The old one is destroyed. |
| `void BeginPlay()` | Controller, states and the pawn exist already. |
| `void Tick(float DeltaTime)` |  |
| `void EndPlay()` |  |
| `FTransform ChoosePlayerStart()` | A random object with the tag PlayerStart. Without one the pawn appears one unit above the origin. |
| `void OnMatchStarted()` |  |
| `void OnMatchEnded()` |  |

#### UGameInstance

`class UGameInstance : public UObject`

Remembers things while levels change. The first class in the scripts that derives from it is used.

| Deklaracja | Opis |
| --- | --- |
| `UWorld* GetWorld() const` |  |
| `void Init()` | Once when the game starts. |
| `void OnLevelStarted()` | Every time a level has begun. |
| `void Shutdown()` |  |

#### USubsystem

`class USubsystem : public UObject`

| Deklaracja | Opis |
| --- | --- |
| `UWorld* GetWorld() const` |  |
| `void Initialize()` | Before any actor begins. |
| `void Deinitialize()` |  |
| `void Tick(float DeltaTime)` | Every frame, before the actors. |

**`Gameplay/Movement.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EMovementMode { None, Walking, Falling, Swimming, Flying, Custom }` |  |
| `BppStruct() struct FVehicleWheel` | One wheel of UVehicleComponent for Details and code. |

#### UCharacterMovementComponent

`class UCharacterMovementComponent : public UActorComponent`

Moves the capsule of its actor with exact collisions.

| Deklaracja | Opis |
| --- | --- |
| `float MaxWalkSpeed = 5` |  |
| `float MaxSprintSpeed = 9` |  |
| `float MaxCrouchSpeed = 2.4f` |  |
| `float MaxSwimSpeed = 3` |  |
| `float MaxFlySpeed = 8` |  |
| `float Acceleration = 40` | Units per second that the speed grows in a second. |
| `float Braking = 30` | The same without input. |
| `float AirControl = .3f` | Share of the acceleration in the air. |
| `float JumpSpeed = 5.5f` |  |
| `int JumpMaxCount = 1` |  |
| `float CoyoteTime = .1f` | Seconds after leaving an edge in which a jump still works. |
| `float GravityScale = 1` |  |
| `float MaxStepHeight = .4f` | Highest stair. |
| `float MaxSlope = 46` | Steepest slope in degrees that can be walked on. |
| `float CrouchHeight = .6f` | Height while crouching, compared with standing. |
| `bool bFollowPlatforms = true` | Lifts and other moving things carry the character. |
| `float TurnSpeed = 0` | Turn the actor towards its movement, in degrees per second. 0 is off. |
| `float Buoyancy = 1.15f` | Upward force in water. 1 floats, less sinks. |
| `TMulticastDelegate<EMovementMode, EMovementMode> OnModeChanged` | Old and new mode. |
| `TMulticastDelegate<float> OnLanded` | Speed of the fall. |
| `void Jump()` |  |
| `void StopJumping()` | Releasing the key early gives a lower jump. |
| `void Crouch()` |  |
| `void UnCrouch()` | Stand up as soon as there is room. |
| `void SetSprinting(bool bSprint)` |  |
| `void Launch(const FVector& Speed)` | Throw the character. |
| `void SetMovementMode(EMovementMode Mode)` |  |
| `EMovementMode GetMovementMode() const` |  |
| `void AddInput(const FVector& Direction)` | Direction for the next step for actors that are no pawn. The length is at most 1. |
| `bool IsWalking() const` |  |
| `bool IsFalling() const` |  |
| `bool IsSwimming() const` |  |
| `bool IsFlying() const` |  |
| `bool IsCrouching() const` |  |
| `bool IsSprinting() const` |  |
| `FVector GetVelocity() const` |  |
| `void SetVelocity(const FVector& Speed)` |  |
| `AActor* GetFloorActor() const` | What the character stands on, or null. |
| `FVector GetFloorNormal() const` |  |
| `void BeginPlay()` |  |
| `void EndPlay()` |  |
| `void FixedTick(float DeltaTime)` |  |
| `void MoveCustom(const FVector& Input, float DeltaTime)` | Your own movement for the mode Custom, for example climbing. Change velocity and call MoveBy. *Input*: Wanted direction, at most 1 long. |
| `FVector MoveBy(const FVector& Way, bool bStairs = false)` | Move as far as possible and slide along walls. Returns the way that was made. |
| `FVector velocity` |  |

#### UVehicleComponent

`class UVehicleComponent : public UActorComponent`

A car. Add it to a dynamic body and give it wheels. Without any it makes four from the size of the body.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FVehicleWheel> Wheels` |  |
| `float SpringTravel = .25f` | Way of the springs. |
| `float SpringFrequency = 1.8f` | Swings per second. 1.2 is soft, 2.5 is a sports car. |
| `float SpringDamping = .45f` |  |
| `float AntiRoll = .3f` |  |
| `float EngineForce = 6000` |  |
| `float BrakeForce = 14000` |  |
| `float TopSpeed = 45` | Units per second. |
| `float MaxSteerAngle = 34` |  |
| `float SteeringAtTopSpeed = .35f` |  |
| `float Grip = 1.15f` | Friction of the tyres forwards and sideways. Ice has .1. |
| `float SideGrip = 1.1f` |  |
| `float Drag = .45f` |  |
| `float Downforce = 0` |  |
| `float LowWeight = .3f` | Lowers the middle of the mass, so the car does not fall over. |
| `bool bPlayerControlled = false` | Drive with the keys MoveForward, MoveRight and Jump for the handbrake. |
| `void SetThrottle(float Value)` | -1 is backwards, 1 forwards. Against the movement it brakes. |
| `void SetSteering(float Value)` | 1 is right. |
| `void SetBrake(float Value)` |  |
| `void SetHandbrake(bool bPulled)` |  |
| `float GetForwardSpeed() const` | Forwards in units per second. |
| `int GetWheelsOnGround() const` |  |
| `float GetSlip() const` | Largest slip of all tyres. Above 1 they slide. |
| `const BPP::Physics::Vehicle& GetState() const` |  |
| `void BeginPlay()` |  |
| `void TickComponent(float DeltaTime)` |  |
| `void FixedTick(float DeltaTime)` | Objects of the wheels. Their rotation at the start, relative to the car. |

**`Gameplay/AI.hpp`**

#### FNoise

Sound, or anything else that others may notice.

| Deklaracja | Opis |
| --- | --- |
| `FVector Location` |  |
| `float Range = 10` |  |
| `std::string Tag` |  |
| `TWeakObjectPtr<AActor> Source` |  |
| `float Time = 0` |  |

#### FPlaceQuery

Question for UAISystem::FindPlaces.

| Deklaracja | Opis |
| --- | --- |
| `enum EPlaces { Grid, Ring, Tagged }` |  |
| `enum ESight { Any, MustSee, MustHide }` |  |
| `enum EBest { NearestToMe, FarthestFromThat, NearestToThat, Random }` |  |
| `FVector Around` | Middle of the search. |
| `FVector Me` | Where the way begins. |
| `EPlaces Places = EPlaces::Grid` |  |
| `float Radius = 10, Spacing = 2` |  |
| `std::string Tag` | For Tagged. |
| `FVector That` | Point that distances and sight refer to. |
| `const AActor* Ignore[2]{nullptr, nullptr}` |  |
| `float Nearest = 0, Farthest = 0` | Allowed distances to That. A Farthest of 0 does not matter. |
| `ESight Sight = ESight::Any` |  |
| `EBest Best = EBest::NearestToMe` |  |
| `bool bReachable = true` |  |
| `std::function<float(const FVector&)> Judge` | Own judgement: below 0 refuses a place, otherwise it is multiplied with the score. |

#### FFoundPlace

| Deklaracja | Opis |
| --- | --- |
| `FVector Location` |  |
| `float Score = 0` |  |

#### FAIGroup

Actors that act together. The group exists as long as somebody is in it.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::shared_ptr<FBlackboard> Board = std::make_shared<FBlackboard>()` | Values that every member can read, and that the task Tell Group writes. |
| `std::vector<AActor*> GetMembers() const` |  |
| `size_t Num() const` |  |
| `AActor* GetLeader() const` | The member that joined first. |
| `bool Take(const std::string& Token, const AActor* Member, int Most = 1)` | Only so many members may do something at the same time, for example attack. Give it back with Return. |
| `void Return(const std::string& Token, const AActor* Member)` |  |
| `FVector FormationPlace(const AActor* Member, float Spacing = 2) const` | Place of a member behind the leader: a wedge with the given distance. |

#### UAISystem

`class UAISystem : public UWorldSubsystem`

Navigation, noises and groups of a level. It exists by itself: GetWorld()->GetSubsystem<UAISystem>().

| Deklaracja | Opis |
| --- | --- |
| `static UAISystem* Get()` | The system of the running game, or null. |
| `bool IsNavigationReady()` | The mesh is built in the background as soon as somebody asks. False until it is there. |
| `std::shared_ptr<const FNavMesh> GetMesh()` | The present mesh. It never changes, a newer one takes its place. |
| `FNavPath FindPath(const FVector& From, const FVector& To, const FNavFilter* Filter = nullptr)` | Shortest way. Searching takes a moment in large levels, so use FindPathLater for many. |
| `TTask<FNavPath> FindPathLater(const FVector& From, const FVector& To, const FNavFilter* Filter = nullptr)` |  |
| `bool ProjectPoint(const FVector& Point, FVector& Result, const FVector& Reach = FVector(1, 2, 1))` | Nearest place on the mesh. False when there is none within reach. |
| `bool RandomReachablePoint(const FVector& Middle, float Radius, FVector& Result)` |  |
| `bool CanReach(const FVector& From, const FVector& To)` |  |
| `static FNavFilter UsualCosts()` | Costs of the areas from the project settings. |
| `std::vector<FFoundPlace> FindPlaces(const FPlaceQuery& Query, size_t Most = 1)` | Places that fit a question, the best one first. |
| `void MakeNoise(const FVector& Location, float Range, const std::string& Tag = "Noise", AActor* Source = nullptr)` | Everybody with a hearing range that reaches this place notices it. |
| `const std::vector<FNoise>& GetNoises() const` |  |
| `FAIGroup* GetGroup(const std::string& Name)` |  |
| `FAIGroup* Join(const std::string& Name, AActor* Member)` |  |
| `void Leave(const std::string& Name, const AActor* Member)` |  |
| `FCrowd& GetCrowd()` |  |
| `void ShiftOrigin(const FVector& Shift)` | All places were moved by this much, see UWorldPartition. |
| `void DebugShapes(uint32_t Flags, std::vector<OverlayShape>& Shapes) const` |  |
| `void Tick(float DeltaTime)` |  |

#### UNavigationComponent

`class UNavigationComponent : public UActorComponent`

Moves its actor along the navigation mesh and around others. Without a mesh it walks straight.

| Deklaracja | Opis |
| --- | --- |
| `float Speed = 0` | Units per second. 0 takes the speed of the character, or 4 for other actors. |
| `float Radius = .4f` |  |
| `bool bAvoidOthers = true` | Walk around other actors with this component. |
| `float Priority = .5f` | 1 expects that the others step aside, 0 always steps aside itself. |
| `float TurnSpeed = 540` | Turn to the way while walking, in degrees per second. Characters turn by themselves. |
| `float BlockedTime = 1.5f` | Seconds without getting nearer until the way counts as blocked. |
| `bool bAllowPartialPath = false` | Going as near as possible also counts as reached. |
| `bool bDrawPath = false` |  |
| `TMulticastDelegate<EPathResult> OnMoveFinished` |  |
| `std::function<bool(const std::string&, const FVector&, const FVector&)> OnLink` | A link begins: its name, its start and its end. Return true to move the actor yourself and call FinishLink. |
| `void MoveTo(const FVector& Goal, float Acceptance = .5f)` | Walk to a place. Acceptance is how near is near enough. |
| `void MoveToActor(AActor* Goal, float Acceptance = 1.5f, bool bFollow = false)` | Walk to an actor. With bFollow it goes on until StopMovement. |
| `void StopMovement()` |  |
| `bool IsMoving() const` |  |
| `float GetRemainingDistance() const` | Units that are left, 0 when it stands. |
| `void SetAreaCost(std::string Area, float Cost)` | Make a kind of ground more expensive for this actor only. 0 forbids it. |
| `void FinishLink()` |  |
| `bool IsOnLink() const` |  |
| `const FNavPath& GetPath() const` |  |
| `FVector GetVelocity() const` |  |
| `void OnRegister()` |  |
| `void OnUnregister()` |  |
| `void TickComponent(float DeltaTime)` |  |

#### FPerceived

Something that was seen, heard or felt.

| Deklaracja | Opis |
| --- | --- |
| `TWeakObjectPtr<AActor> Actor` | Null for a noise without a source. |
| `FVector LastLocation, LastVelocity` |  |
| `bool bVisible = false` |  |
| `float Age = 0` | Seconds since it was last noticed. |
| `std::string Sense` | "Sight", "Hearing" or "Damage". |

#### UPerceptionComponent

`class UPerceptionComponent : public UActorComponent`

Sees and hears. It remembers where a target was last seen.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<std::string> Targets = {"Player"}` | Actors with one of these tags are noticed. |
| `float SightRange = 20` |  |
| `float LoseRange = 25` | A target that was seen stays visible up to this distance. |
| `float SightAngle = 110` | Whole angle of view in degrees. |
| `float EyeHeight = .6f` |  |
| `float HearingRange = 15` | Noises are heard when their range and this one meet. 0 is deaf. |
| `float MemorySeconds = 8` | Seconds after which something that is gone is forgotten. |
| `float Interval = .15f` | Seconds between two looks. Different characters look in different frames. |
| `bool bDrawSenses = false` |  |
| `TMulticastDelegate<AActor*> OnSeen` |  |
| `TMulticastDelegate<AActor*> OnLost` |  |
| `TMulticastDelegate<const FNoise&> OnHeard` |  |
| `AActor* GetTarget() const` | The nearest visible target, or the one that was noticed last. |
| `const std::vector<FPerceived>& GetPerceived() const` |  |
| `const FPerceived* Find(const AActor* Actor) const` |  |
| `bool CanSee(const AActor* Actor) const` |  |
| `void ReportDamage(AActor* By)` | The actor was hurt by somebody, whom it notices now. |
| `void ForgetAll()` |  |
| `void BeginPlay()` |  |
| `void TickComponent(float DeltaTime)` |  |

#### FBehaviorTaskCall

What a task of a game gets: the actor and everything about the node. bStart is true in the first step.

| Deklaracja | Opis |
| --- | --- |
| `AActor& Actor` |  |
| `UBehaviorComponent& Mind` |  |
| `FBehaviorContext& Context` |  |
| `bool bStart` |  |

#### FBehaviorTask

A task written in C++ that appears in the editor.

| Deklaracja | Opis |
| --- | --- |
| `static const FFunction* Find(const std::string& Name)` |  |

#### FBehaviorAssets

Behavior trees as assets.

| Deklaracja | Opis |
| --- | --- |
| `static std::shared_ptr<const FBehaviorTree> Load(const std::string& Name)` | Null when there is no such tree. Loaded trees are shared until an asset changes. |
| `static bool Save(const std::string& Name, const FBehaviorTree& Tree)` |  |
| `static void Preview(const std::string& Name, std::shared_ptr<const FBehaviorTree> Tree)` | The editor shows a tree that is not saved yet. Null returns to the file. |
| `static uint64_t Revision()` | Grows when any tree has changed. |

#### UBehaviorComponent

`class UBehaviorComponent : public UActorComponent, private IBehaviorHost`

Follows a behavior tree. Tasks use the navigation and perception components of the same actor.

| Deklaracja | Opis |
| --- | --- |
| `TAssetRef<EAssetType::BehaviorTree> Tree` |  |
| `std::string Group` | Members of a group share a blackboard. Empty is no group. |
| `float Interval = .05f` | Seconds between two steps. 0 thinks in every frame. |
| `void RunTree(std::string Name)` | Begin another tree. An empty name only stops. |
| `void StopTree()` |  |
| `void SetNumber(std::string Key, float Value)` |  |
| `void SetToggle(std::string Key, bool Value)` |  |
| `void SetText(std::string Key, std::string Value)` |  |
| `void SetPlace(const std::string& Key, const FVector& Value)` |  |
| `void SetActor(const std::string& Key, AActor* Value)` |  |
| `AActor* GetActor(const std::string& Key) const` |  |
| `bool GetPlace(const std::string& Key, FVector& Result) const` | Place of a value: its own, or that of the actor it names. |
| `FBlackboard& GetBlackboard()` |  |
| `const FBlackboard& GetBlackboard() const` |  |
| `const FBehaviorRunner& GetRunner() const` |  |
| `FAIGroup* GetGroup() const` |  |
| `void BeginPlay()` |  |
| `void EndPlay()` |  |
| `void TickComponent(float DeltaTime)` |  |

**`Gameplay/WorldPartition.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum ECellState { Unloaded, Reading, Placing, Loaded, Removing }` |  |

#### UStreamingSourceComponent

`class UStreamingSourceComponent : public UActorComponent`

Cells near this actor are loaded. Without any source the player or the camera is one.

| Deklaracja | Opis |
| --- | --- |
| `float Scale = 1` | Multiplies the distances of the level. |

#### UStreamingVolumeComponent

`class UStreamingVolumeComponent : public UActorComponent`

A prefab that only exists while a source is near, for example the inside of a house.

| Deklaracja | Opis |
| --- | --- |
| `TAssetRef<EAssetType::Prefab> Prefab` |  |
| `float Distance = 0` | Distance from the box of this actor at which it is loaded. 0 means that a source has to be inside. |
| `float Reserve = 5` | Extra distance before it is removed again. |
| `bool bStayLoaded = false` | Keep it once it was loaded. |
| `bool IsLoaded() const` |  |

#### UWorldPartition

`class UWorldPartition : public UWorldSubsystem`

| Deklaracja | Opis |
| --- | --- |
| `static UWorldPartition* Get()` |  |
| `TMulticastDelegate<const FPartitionCell&> OnCellLoaded` |  |
| `TMulticastDelegate<const FPartitionCell&> OnCellUnloaded` |  |
| `TMulticastDelegate<FVector> OnOriginShifted` | All places of the world were moved by this much, because the camera was far from the middle. Correct stored places by subtracting it. |
| `void LoadNow(const FVector& Location)` | Load everything that is needed at a place now, for example before the player is moved there. |
| `bool IsBusy() const` |  |
| `int NumLoaded() const` |  |
| `void MoveOrigin(const FVector& NewMiddle)` | Move the world, so this place becomes the middle. |
| `FVector GetOrigin() const` | Present place of the original middle of the level. Place + Origin is the place on the map. |
| `ECellState StateOf(size_t Cell) const` |  |
| `void DebugShapes(std::vector<OverlayShape>& Shapes) const` | Boxes of the cells for the editor: green is loaded, yellow is on its way, gray shows its simple model. |
| `void Initialize()` |  |
| `void Tick(float DeltaTime)` | In the partition, or -1 for a volume. |

**`Gameplay/Animation.hpp`**

#### UAnimationComponent

`class UAnimationComponent : public USceneComponent`

Controls the bones of an actor. Without a Model it moves the object of the actor itself.

| Deklaracja | Opis |
| --- | --- |
| `TAssetRef<EAssetType::Model> Model` | A model with bones that appears at the place of the component. Empty uses the object of the actor. |
| `TAssetRef<EAssetType::AnimationGraph> Graph` | Animation graph. Empty plays the clip. |
| `TAssetRef<EAssetType::Animation> Clip` |  |
| `bool bRootMotion = true` | Clips with movement of the root move the actor. |
| `float Speed = 1` |  |
| `TMulticastDelegate<const std::string&, bool> OnNotify` | Name of the event, and whether it begins or ends. Events without a length only begin. |
| `TMulticastDelegate<const std::string&> OnMontageEnded` |  |
| `bool PlayAnimation(std::string Name, bool bLoop = true, float PlaySpeed = 1, float Blend = .2f)` | Play a clip instead of the graph. False if there is none. |
| `void StopAnimation()` | Go back to the graph. |
| `bool HasAnimationEnded() const` |  |
| `void SetNumber(std::string Name, float Value)` |  |
| `void SetToggle(std::string Name, bool Value)` |  |
| `void SetTrigger(std::string Name)` | On until a transition has used it. |
| `void SetPlace(const std::string& Name, const FVector& World)` | A place of the world for Look At and IK nodes. |
| `void ClearPlace(const std::string& Name)` |  |
| `float GetNumber(std::string Name) const` |  |
| `std::string GetState(std::string Machine) const` | Name of the present state of a state machine. |
| `bool PlayMontage(std::string Name, float Rate = 1, std::string Section = "")` |  |
| `bool PlayMontageClip(const std::string& ClipName, const std::string& Slot = "Body", float BlendIn = .15f, float BlendOut = .2f, float Rate = 1)` | Play a clip once over everything else, without a montage in the graph. |
| `void StopMontage(std::string Name = "", float Blend = -1)` |  |
| `bool JumpToSection(std::string Montage, std::string Section)` |  |
| `bool IsMontagePlaying(std::string Name = "") const` |  |
| `void SetBoneRotation(const std::string& Bone, const FRotator& Rotation, float Amount = 1)` | Turn a bone in addition to the animation. |
| `void ClearBone(const std::string& Bone)` |  |
| `FTransform GetBoneTransform(const std::string& Bone) const` | Place of a bone in the world. The place of the actor if there is no such bone. |
| `FVector GetBoneLocation(const std::string& Bone) const` |  |
| `bool AttachActor(AActor* Actor, const std::string& Bone, bool bSnap = true)` | An actor follows a bone from now on, for example a sword. It keeps its present place unless bSnap is true. |
| `void DetachActor(AActor* Actor)` |  |
| `void SetMorphTarget(std::string Name, float Value)` |  |
| `float GetMorphTarget(std::string Name) const` |  |
| `FVector GetRootMotion() const` | Movement of the root in this frame, in the world. |
| `bool StartRagdoll(float Mass = 70)` | The bones fall like connected bodies from now on. The animation stops. |
| `bool StopRagdoll()` | The animation moves the bones again. |
| `bool IsRagdoll() const` |  |
| `void PushRagdoll(const FVector& Point, const FVector& Impulse)` | Push the body part that is nearest to a point. |
| `int GetObject() const` | Index of the object with the bones in the scene, or -1. |
| `FAnimationPlayer* GetPlayer() const` |  |
| `void OnRegister()` |  |
| `void OnUnregister()` |  |
| `void UpdateScene()` |  |
| `void AfterAnimation()` | Objects of the model. Those that played in the last frame. |

**`Gameplay/References.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `AActor* FindActorByName(const std::string& name)` | Object of the running level by its name, or null. |
| `std::vector<AActor*> ScriptsOf(AActor* actor)` | All scripts of an object. |

#### TAssetRef

Name of an asset with a type. Nothing is loaded before the asset is used.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `bool IsSet() const` |  |
| `operator bool() const` |  |
| `operator const std::string&() const` |  |

#### TActorRef

Object of the level by its name.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `T* Get() const` |  |
| `T* operator->() const` |  |
| `operator bool() const` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const TAssetRef<Type>& value)` |  |
| `static bool From(const FJson& json, TAssetRef<Type>& value)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const TActorRef<T>& value)` |  |
| `static bool From(const FJson& json, TActorRef<T>& value)` |  |
| `static const BppTypeNode& Node()` |  |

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
| `AController* GetController() const` | Who controls it, or null. See Framework.hpp. |
| `void PossessedBy(AController* Controller)` |  |
| `void UnPossessed()` |  |

#### ACharacter

`class ACharacter : public APawn`

Character that walks, runs, jumps and has a camera. It works without any code: add it to a capsule and press Play. Keys: MoveForward, MoveRight, Jump and Sprint. Call BindMouseLook in SetupInput to enable Turn and LookUp.

| Deklaracja | Opis |
| --- | --- |
| `float WalkSpeed = 5` | Units per second. |
| `float SprintSpeed = 9` |  |
| `float JumpSpeed = 5.5f` | Upward speed of a jump. |
| `float AirControl = .3f` | How well it can be steered in the air. 0 is not at all. |
| `int JumpMaxCount = 1` | Jumps without touching the ground, 2 is a double jump. |
| `bool bAdvancedMovement = false` | Calculated movement instead of forces: stairs, slopes with a limit, crouching, swimming and lifts. See UCharacterMovementComponent, which gets the speeds of this character. |
| `bool bPlayerControlled = true` | False for characters that are not moved by the player. |
| `float CameraDistance = 5` | Distance of the camera. 0 is the view from the eyes. |
| `float CameraHeight = .8f` | Height of the camera target above the middle of the object. |
| `float MouseSensitivity = .12f` |  |
| `float FieldOfView = 70` |  |
| `void Jump()` |  |
| `void StopJumping()` |  |
| `void Sprint()` |  |
| `void StopSprinting()` |  |
| `void Crouch()` | Only with the advanced movement. The key is C. |
| `void StopCrouching()` |  |
| `UCharacterMovementComponent* GetCharacterMovement() const` | The component of the advanced movement, or null. |
| `bool IsFalling() const` |  |
| `bool IsSprinting() const` |  |
| `void MoveForward(float Value)` |  |
| `void MoveRight(float Value)` |  |
| `void LookUp(float Value)` |  |
| `void Turn(float Value)` |  |
| `void BindMouseLook(FInputComponent& Input)` |  |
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

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const FVector& v)` |  |
| `static bool From(const FJson& json, FVector& v)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const FRotator& r)` |  |
| `static bool From(const FJson& json, FRotator& r)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const FTransform& t)` |  |
| `static bool From(const FJson& json, FTransform& t)` |  |
| `static const BppTypeNode& Node()` |  |

**`Gameplay/Guard.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `std::string RunGuarded(const std::function<void()>& run)` | Run code of the user. An exception or a wrong memory access ends only this call instead of the whole program. Memory that the code held is lost, so the object must not be used again. Returns: Empty when everything went well, otherwise the reason. |

**`Core/Script.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `BppScripts CreateScripts()` | One object of every script class that does not belong to an object in the scene (see AActor). |

#### BppScript

`struct BppScript : UObject`

| Deklaracja | Opis |
| --- | --- |
| `BPP::SceneEditor::Scene* scene = nullptr` |  |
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
| `FUuid Id` | The same after renaming and moving. Not valid for old formats. |
| `std::vector<std::string> Uses` | Names of other assets as they are written in the file. |
| `uint64_t Bytes = 0, Stored = 0` | Size in memory and in the file. |

#### FAssets

Use it on the main thread.

| Deklaracja | Opis |
| --- | --- |
| `static FAssets& Get()` |  |
| `std::string Find(const std::string& name, EAssetType type = EAssetType::None)` | Path of the file and the asset in it, for example "C:/MyGame/Content/Car.bppasset:Wheel". Empty if there is none. |
| `static std::string NameOf(const std::string& path)` | The shortest name for a path. The opposite of Find. |
| `static EAssetType TypeOf(const std::string& file)` | Type of the main asset of a file, also for old formats. |
| `std::string NameOfId(const FUuid& id)` | Name of the asset with this number, or empty. |
| `FUuid IdOf(const std::string& name)` | Number of an asset, not valid for old formats and missing ones. |
| `std::vector<std::string> Dependencies(const std::string& name)` | Assets that this one needs, with complete names. "Car" asks for the whole package. |
| `std::vector<std::string> Referencers(const std::string& name)` | Packages that need this one. |
| `std::vector<std::pair<std::string, std::string>> Missing()` | Every use of something that does not exist: the user and the missing name. |
| `std::vector<std::pair<std::string, std::string>> Damaged()` | Packages of the project that cannot be read completely: name and reason. Unpacks everything, so it takes a moment. |
| `std::vector<std::string> Unused(const std::vector<std::string>& roots)` | Packages of the project that none of these needs, directly or through others. Names that only scripts know cannot be seen. |
| `std::string Move(const std::string& name, const std::string& to)` | Rename a package of the project or move it to another folder. Everything that uses the old name still finds it. Returns the reason when it fails. |
| `std::string Duplicate(const std::string& name, const std::string& to)` | Copy a package. The copy has numbers of its own. Returns the reason when it fails. |
| `std::vector<FAssetItem> List(EAssetType type = EAssetType::None, bool parts = false)` | All assets of one type, or all of them, sorted by name. |
| `uint32_t Texture(const std::string& name)` | Index of a texture on the graphics card, or UINT32_MAX. It is loaded once and then stays. An empty name is no texture. |
| `uint32_t Texture(const std::string& name, bool numbers)` | *numbers*: For normals, roughness and other pictures that contain no colors. |
| `std::string TextureName(uint32_t texture) const` | Name of a texture that was loaded with Texture. Empty for UINT32_MAX and unknown ones. |
| `std::shared_ptr<const FMeshAsset> Mesh(const std::string& name)` |  |
| `bool Material(const std::string& name, FMaterialAsset& material)` | An instance has the values of its parent with its own changes. Its Parent and Own stay visible. |
| `bool SetMap(ObjectMaterial& material, EMaterialMap map, const std::string& name)` | Use a picture as a map of a material, for example "Rust" or "Rust#1" for its second channel. An empty name removes it. False if there is none. |
| `std::string MapName(const ObjectMaterial& material, EMaterialMap map) const` | The opposite: the name with its channel, or empty. |
| `void ApplyGraph(const std::string& name, const FMaterialAsset& material, ObjectMaterial& values, const FJson& own = {}, uint64_t owner = 0)` | Prepare a material made of nodes and write its numbers into values. Does nothing for others. *own*: Parameters that differ from the asset, for one object. *owner*: Number of that object, or 0 when many share the values. |
| `bool Graph(const std::string& name, FMaterialGraph& graph)` | Read the graph of a material or material function. |
| `bool IsMaterialFrom(const std::string& name, const std::string& parent)` | The material uses this one or an instance of it. |
| `bool Model(const std::string& name, FModelAsset& model)` | The parts have complete names afterwards. A single mesh is a model with one part. |
| `bool Scene(const std::string& name, std::string& text)` |  |
| `bool Json(const std::string& name, EAssetType type, std::string& className, FJson& json)` | Prefab or data asset. className is empty for a prefab. |
| `std::shared_ptr<const FSoundAsset> Sound(const std::string& name)` |  |
| `bool Read(const std::string& name, EAssetType type, const std::function<bool(const BPP::FPackageReader&, const BPP::FAssetRecord&)>& read, std::string* package = nullptr)` | Read an asset that another module knows. package gets the name that stands before ":Name". |
| `uint64_t Revision() const` | Changes whenever files may have changed. |
| `std::string Free(const std::string& name)` | The name, or the name with a number when an asset has it already. |
| `bool Save(const std::string& file, const BPP::FPackageWriter& package)` | Write a package and forget what was loaded from the old file. |
| `void Refresh()` | Files were added, removed or changed by somebody else. |
| `void SetTextureLoader(std::function<uint32_t(const std::string& path, bool numbers)> load)` | How textures reach the graphics card. BppEngine sets it. Without it Texture returns UINT32_MAX. |
| `void SetPictureMaker(std::function<uint32_t(const void* rgba, uint32_t width, uint32_t height, uint32_t old)> make)` | How pixels that the program has calculated reach the graphics card. BppEngine sets it. |
| `uint32_t Picture(const std::string& name, const void* rgba, uint32_t width, uint32_t height)` | A texture made of pixels (RGBA, 8 bits each), under a name that begins with "@". Calling it again replaces the pixels. UINT32_MAX without a renderer. |
| `void SetTexture(const std::string& name, uint32_t texture)` | Give a texture that already exists a name, such as "@default". |

**`Engine/Assets/AssetData.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `const char* MaterialMapName(EMaterialMap map)` | Names of the maps for files, the editor and scripts, for example "Normal". |
| `FJson MaterialToJson(const ObjectMaterial& values, bool complete = false)` | Values of a material by name. Usual ones are left out unless complete is true. Maps are not part of it. |
| `void MaterialFromJson(const FJson& json, ObjectMaterial& values)` |  |
| `FJson MaterialDifference(const FMaterialAsset& parent, const FMaterialAsset& child)` | What differs between two materials, for Own of an instance. |
| `void ApplyMaterialJson(const FJson& own, FMaterialAsset& material)` | Take over what Own of an instance contains. |
| `bool AddMesh(FPackageWriter& package, const std::string& name, const FMeshAsset& mesh)` | Vertices and indices are stored as small differences, which compress far better and are exact. |
| `bool ReadMesh(const FPackageReader& package, const FAssetRecord& record, FMeshAsset& mesh)` |  |
| `void AddMaterial(FPackageWriter& package, const std::string& name, const FMaterialAsset& material)` |  |
| `bool ReadMaterial(const FAssetRecord& record, FMaterialAsset& material)` |  |
| `bool AddModel(FPackageWriter& package, const std::string& name, const FModelAsset& model)` |  |
| `bool ReadModel(const FAssetRecord& record, FModelAsset& model)` |  |
| `void AddScene(FPackageWriter& package, const std::string& name, const std::string& text, const std::vector<std::string>& uses = {})` | *uses*: Names of the assets in the scene, so they can be found without reading it. |
| `void AddJson(FPackageWriter& package, EAssetType type, const std::string& name, const std::string& className, const FJson& json, const std::vector<std::string>& uses = {})` | A prefab or data asset: JSON with the class it belongs to. |
| `bool ReadJson(const FPackageReader& package, const FAssetRecord& record, std::string& className, FJson& json)` |  |
| `bool ReadScene(const FPackageReader& package, const FAssetRecord& record, std::string& text)` |  |
| `bool AddSound(FPackageWriter& package, const std::string& name, const FSoundAsset& sound)` |  |
| `bool ReadSound(const FPackageReader& package, const FAssetRecord& record, FSoundAsset& sound)` |  |
| `bool ParseWave(const std::string& data, FSoundAsset& sound)` | PCM with 8 to 32 bits or floating point, mono or stereo. |

#### FMeshAsset

Triangles that are ready for the graphics card.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Vertex> Vertices` |  |
| `std::vector<uint32_t> Indices` |  |
| `glm::vec3 Low{0}, High{0}` | Box around the vertices, set by FindBounds and by reading a file. |
| `std::shared_ptr<const FSkinData> Skin` | Bones and morph targets, or null. |
| `void FindBounds()` |  |
| `bool IsValid() const` |  |

#### FMaterialAsset

Look of a surface together with its textures.

| Deklaracja | Opis |
| --- | --- |
| `ObjectMaterial Values` | Without the maps, which are known by their names here. |
| `std::string Texture` | Name of a texture asset, or empty. |
| `std::array<std::string, MaterialMapCount> Maps` | Names for every EMaterialMap. "Rust#1" reads the second channel (green) of a picture. |
| `std::string Parent` | An instance takes everything from another material and only stores its differences in Own. |
| `FJson Own` |  |
| `FJson Graph` | Nodes of the material, see FMaterialGraph. Null for a material that only has values. |
| `FJson Parameters = FJson::Object()` | Values of its parameters by name that differ from the graph. |

#### FModelAsset

Several meshes at their places, for example a car with its wheels.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FPart> Parts` |  |
| `std::string Skeleton` | Skeleton asset for parts with bones, or empty. |
| `std::vector<std::string> Animations` | Animation assets that came with the model. |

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
| `static std::string CreateMaterialInstance(const std::string& parent, const std::string& name, std::string& message)` | A material that follows another one. Values that are changed and saved later belong to it alone. Returns the name or an empty text. |
| `static bool SaveMaterialGraph(const std::string& name, const FMaterialGraph& graph, std::string& message)` | Write the nodes of a material or a material function. Other values of an existing asset stay. |
| `static bool SaveMaterialParameters(const std::string& name, const FJson& parameters, std::string& message)` | Write the parameters of a material made of nodes. An instance only stores those that differ from its parent. |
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
| `FSkeleton Skeleton` |  |
| `std::vector<FAnimationClip> Animations` |  |
| `std::vector<std::string> Warnings` | Things that could not be taken over, for the person who imports. |
| `void Warn(const std::string& text)` |  |
| `static void Finish(FMesh& mesh)` | Join equal vertices and give a mesh without normals flat ones. |
| `static bool Place(FPart& part, const glm::mat4& matrix)` | Set place, rotation and scale of a part from a matrix. Returns: False if they cannot describe it, for example a mirrored or sheared one. The matrix then belongs into the vertices. |
| `static void Bake(FMesh& mesh, const glm::mat4& matrix)` | Write a matrix into the vertices. Mirrored triangles are turned around. |
| `static std::shared_ptr<FSkinData> MakeSkin(const FMesh& mesh)` | Bones and morph targets for the vertices as they are now, or null. |
| `static FSkinVertex Weights(std::vector<std::pair<int, float>> bones)` | Keep the four strongest bones. |
| `void BindToRest(FMesh& mesh) const` | Move the vertices to the place that the skeleton gives them in its rest pose, so the mesh looks right without bones as well. |

#### FModelData::FVertex

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 Position{0}, Normal{0}` |  |
| `glm::vec2 UV{0}` |  |

#### FModelData::FMorph

Change of a mesh for every point, see FMesh::Source.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::vector<glm::vec3> Position, Normal` |  |

#### FModelData::FMesh

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::vector<FVertex> Vertices` |  |
| `std::vector<uint32_t> Indices` |  |
| `std::vector<uint32_t> Source` | Point of the file for every vertex, for meshes with bones or morph targets. The lists below belong to points. |
| `std::vector<FSkinVertex> Skin` |  |
| `std::vector<FSkinData::FJoint> Joints` |  |
| `std::vector<FMorph> Morphs` |  |

#### FModelData::FPicture

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::vector<uint8_t> File` | Contents of a PNG, JPG or other image file. |

#### FModelData::FMaterial

Picture is the color. Maps are pictures with a channel for every EMaterialMap, or -1.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `ObjectMaterial Values` |  |
| `int Picture = -1` |  |
| `std::array<int, MaterialMapCount> Maps` |  |
| `std::array<int, MaterialMapCount> Channels{}` |  |
| `FMaterial()` |  |
| `FMaterial(std::string name, const ObjectMaterial& values, int picture)` |  |
| `void SetMap(EMaterialMap map, int picture, int channel = 0)` |  |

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
| `enum EAssetType { None, Texture, Mesh, Material, Model, Scene, Sound, Prefab, Data, Skeleton, Animation, AnimationGraph, BehaviorTree, Landscape, Procedural, Count }` | New types are appended, because files store the number. |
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
| `FUuid Id` | Stays the same when the file is renamed, moved or saved again. |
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
| `bool Save(const std::string& path) const` | Write through a temporary file, so a crash never leaves half a package. Assets that the old file had keep their numbers. |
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
| `enum EBodyShape { Automatic, Box, Sphere, Capsule, Cylinder, Cone, Convex, Mesh, Terrain, Pieces, Count }` | Form that collides. Automatic takes a ball or a capsule for these shapes and a box for all others. |
| `enum ESoftKind { None, Cloth, Soft }` |  |
| `enum ESoftPins { None, Top, Corners, Side, Border, Bottom }` |  |
| `FJson SoftToJson(const FSoftSettings& soft)` |  |
| `void SoftFromJson(const FJson& json, FSoftSettings& soft)` |  |
| `FJson BreakToJson(const FBreakSettings& breaking)` |  |
| `void BreakFromJson(const FJson& json, FBreakSettings& breaking)` |  |
| `enum EBodyKind { None, Dynamic, Static, Kinematic, Trigger, Character }` | Starting values for AddBody. None means that an object has no physics. |
| `FJson LampToJson(const FLampSettings& lamp)` |  |
| `void LampFromJson(const FJson& json, FLampSettings& lamp)` |  |
| `FJson AnimationToJson(const FAnimationSettings& animation)` |  |
| `void AnimationFromJson(const FJson& json, FAnimationSettings& animation)` |  |
| `enum ENavRole { Automatic, Ignore, Obstacle, Area, Bounds, Link }` | What an object means for navigation. Automatic: bodies that never move are ground and walls. |
| `enum Transform { None, Move, Rotate, Scale }` |  |
| `enum ESpace { World, Local, Parent, View }` | Directions of the axes while something is moved. |
| `enum EPivot { Middle, Active, Each, Point }` | Point around which objects turn and grow. Each: every object around its own middle. Point: a place in the world. |
| `enum ESnapTo { Steps, Surface, Corner, Edge, Midpoint, FaceCenter, Grid }` | What snapping looks for. Surface puts the selection on what is under the mouse, Corner joins two corners. |

#### FScriptSlot

C++ class that runs on an object during Play. It is chosen by name, so it survives a new build of the scripts.

| Deklaracja | Opis |
| --- | --- |
| `std::string className` |  |
| `bool enabled = true` |  |
| `std::vector<std::pair<std::string, BppValue>> values` | Values of BppProperty members that differ from the class. They are set before BeginPlay. |

#### FSolid

What Scene::SolidOf made for a shape.

| Deklaracja | Opis |
| --- | --- |
| `EBodyShape shape = EBodyShape::Convex` |  |
| `glm::vec3 scale{1}, center{0}, half{0}` |  |
| `size_t vertices = 0, indices = 0` |  |
| `std::shared_ptr<const Physics::ShapeData> data` |  |
| `bool failed = false` |  |
| `bool SameAs(const FSolid& o) const` |  |

#### FSoftSettings

Cloth or a soft body. It moves during a game.

| Deklaracja | Opis |
| --- | --- |
| `ESoftKind kind = ESoftKind::None` |  |
| `ESoftPins pins = ESoftPins::None` | Points that stay where the object is. |
| `float mass = 1, stretch = 0, bend = .002f, damping = .4f, thickness = .02f, friction = .4f, drag = .8f` |  |
| `float pressure = 1, form = .15f` | Of a soft body: air inside, and how strongly it returns to its form. |
| `float tear = 0` | Links that are pulled to so many times their length tear. 0 never. |
| `int iterations = 6` |  |
| `glm::vec3 wind{0}` |  |

#### FBreakSettings

The object falls into pieces after a hard hit.

| Deklaracja | Opis |
| --- | --- |
| `bool enabled = false` |  |
| `int pieces = 12` |  |
| `float strength = 20, life = 8` |  |
| `uint32_t seed = 1` |  |

#### FPrefabLink

Connects an object with a part of a prefab asset.

| Deklaracja | Opis |
| --- | --- |
| `std::string asset` | Empty for objects of their own. |
| `uint32_t instance = 0` | Objects with the same number were placed together. |
| `std::string part` | Name of the part inside of the prefab. |

#### FLampSettings

What a lamp is beside its color, power and range. The direction is down in local space, so a lamp without a rotation shines on the floor.

| Deklaracja | Opis |
| --- | --- |
| `ELightType type = ELightType::Point` |  |
| `float inner = 25, outer = 35` | Half angles of a cone in degrees. |
| `float width = 1, height = 1` | Size of a rectangle. |
| `glm::vec3 box{5}` | Half size of a reflection probe or a volume with its own look. |
| `float fade = 1` | Distance over which a probe or volume begins. |
| `bool shadows = false, contact = false` |  |
| `float softness = 0` | Size of the source. Shadows become softer with the distance. |
| `float fog = 1` | Strength in volumetric fog. |
| `std::string picture` | Texture asset that colors the light. |
| `FPostProcess look` | Of the picture inside of a volume. |
| `bool operator==(const FLampSettings& o) const` |  |
| `bool operator!=(const FLampSettings& o) const` |  |

#### FAnimationSettings

How an object with bones moves. It belongs to the first object of a character, whose other parts follow it.

| Deklaracja | Opis |
| --- | --- |
| `std::string skeleton` | Asset. Empty for an object without bones. |
| `std::string graph` | Animation graph, or empty. |
| `std::string clip` | Played when there is no graph. |
| `float speed = 1` |  |
| `bool loop = true, playing = true` |  |
| `bool rootMotion = true` | Clips with movement of the root move the object during a game. |
| `bool everywhere = false` | Also calculate every frame when it is far away or cannot be seen. |
| `std::vector<std::pair<std::string, float>> morphs` | Fixed morph targets. |
| `bool operator==(const FAnimationSettings& o) const` |  |
| `bool operator!=(const FAnimationSettings& o) const` |  |

#### FNavRole

| Deklaracja | Opis |
| --- | --- |
| `ENavRole role = ENavRole::Automatic` |  |
| `std::string area` | For Area and Link: name from FNavigationConfig, "Blocked" for a hole. |
| `glm::vec3 to{0, 0, -3}` | Other end of a link, relative to the object. |
| `float width = 1` | How far from the ends of a link the mesh may be. |
| `float cost = 1` | A link with the cost 2 is as long as twice its distance. |
| `bool bothWays = true` |  |
| `bool operator==(const FNavRole& o) const` |  |
| `bool operator!=(const FNavRole& o) const` |  |

#### Component

| Deklaracja | Opis |
| --- | --- |
| `Primitive kind = Primitive::Cube` |  |
| `FNavRole navigation` |  |
| `std::shared_ptr<const FLandscape> landscape` | Ground and plants, see Landscape.hpp. Change them with Scene::EditLandscape and EditFoliage. The asset is written together with the level. |
| `std::shared_ptr<const FFoliage> foliage` |  |
| `std::string landscapeAsset` |  |
| `std::shared_ptr<const FPath> path` | Curve with a road, a wall or something else along it, see Paths.hpp. Change it with Scene::SetPath. |
| `std::string procedural` | Graph that plants and places things around this object, see Procedural.hpp. |
| `uint32_t proceduralSeed = 1` |  |
| `uint32_t proceduralMark = 0` | Number in the tag of everything the graph has made. It is saved, so a loaded level knows its things. |
| `uint64_t landscapeSaved = 0` |  |
| `FAnimationSettings animation` |  |
| `std::string bone` | Bone of the parent that carries this object, or empty, and its place there. Set them with Scene::AttachToBone. |
| `FBoneTransform bonePlace` |  |
| `Physics::Body body` |  |
| `glm::vec3 half{.5f}` |  |
| `glm::vec3 color{1.f,.82f,.58f}` |  |
| `float power = 6.f, range = 6.f, fov = 45.f` |  |
| `FLampSettings lamp` |  |
| `std::string material` | Material asset the surface follows. Empty when it has values of its own. Set it with Scene::ApplyMaterial. |
| `FJson parameters` | Parameters of a material made of nodes that only this object has. Set them with Scene::SetMaterialParameter. |
| `bool hidden = false` |  |
| `bool locked = false` |  |
| `std::string folder` |  |
| `uint32_t uid = 0` |  |
| `uint32_t owner = 0` |  |
| `std::vector<FScriptSlot> scripts` |  |
| `std::vector<std::string> tags` |  |
| `std::string asset` | Mesh asset whose triangles the object shows, see Scene::SetMeshAsset. Empty after the shape was edited. |
| `uint32_t parent = 0` | uid of the object that carries this one, or 0. Set it with Scene::SetParent. |
| `FPrefabLink prefab` |  |
| `uint32_t group = 0` | Objects with the same number belong together, for example the parts of a model. 0 is no group. |
| `std::shared_ptr<const EditMesh> mesh` |  |
| `glm::vec3 center{0}` |  |
| `bool round = false` |  |
| `EBodyShape shape = EBodyShape::Automatic` |  |
| `std::shared_ptr<const FSolid> solid` |  |
| `std::string physicsMaterial, profile` | Assets and names that were used for the values of body. Set them with Scene::ApplyPhysicsMaterial and ApplyCollisionProfile. |
| `FSoftSettings soft` |  |
| `FBreakSettings breaking` |  |
| `bool ragdoll = false` |  |
| `Physics::Motion bodyBefore = Physics::Motion::Disabled` |  |
| `std::vector<FModifier> modifiers` | Changes of the shape, see Modifiers.hpp. Call Scene::UpdateModifiers after editing the list directly. |
| `std::shared_ptr<const FModifiedShape> modified` |  |
| `std::shared_ptr<const FBaseShape> base` |  |
| `glm::vec3 shapeScale{1}, shapeShift{0}` |  |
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
| `std::string picture` | Texture asset with the surroundings (a .hdr file) instead of the painted sky. |
| `float pictureTurn = 0` | In degrees. |
| `FPostProcess look` | How the finished picture looks, see PostSettings.hpp. |
| `glm::vec3 ToSun() const` |  |

#### Camera

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 target{0.f}` |  |
| `float yaw = 0.6f, pitch = 0.35f, distance = 4.8f, sensitivity = 1.f` |  |
| `bool ortho = false` |  |
| `float fov = 45.f, nearPlane = .03f, farPlane = 500.f, zoomSpeed = 1.f` |  |
| `bool autoClip = false` | Near and far follow the distance to the target, so the view works from a screw to a whole country. |
| `bool invertX = false, invertY = false` |  |
| `static float MinDistance = .005f, MaxDistance = 100000.f` |  |
| `float NearPlane() const` | Planes that are used now. Nothing in front of the first and behind the second one is drawn. |
| `float FarPlane() const` |  |
| `void CopyPreferences(const Camera& other)` | Take over everything the user has chosen, but not the place of the camera. |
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

#### FQueryShape

Shape for Scene::Sweep and Scene::OverlapShape. half is the whole half size, also of a capsule.

| Deklaracja | Opis |
| --- | --- |
| `EBodyShape shape = EBodyShape::Box` |  |
| `glm::vec3 position{0}, rotation{0}, half{.5f}` |  |
| `float radius = .5f` |  |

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
| `bool snapMoves = true, snapTurns = true, snapSizes = true` |  |
| `bool snapHeld = false` |  |
| `bool Snaps(Transform kind) const` |  |
| `bool SnapsToThings() const` | Snapping looks for corners, edges or surfaces instead of steps. |
| `std::optional<glm::vec3> snapped` |  |
| `float snapMove = .25f, snapRotate = 15.f, snapScale = .1f` |  |
| `Transform gizmo = Transform::Move` |  |
| `ESpace space = ESpace::World` |  |
| `EPivot pivotMode = EPivot::Middle` |  |
| `glm::vec3 pivotPoint{0}` |  |
| `ESnapTo snapTo = ESnapTo::Steps` |  |
| `bool snapAlign = false` |  |
| `size_t undoLimit = 24` |  |
| `float time = 0.f` |  |
| `glm::vec3 gravity{0,-9.81f,0}` |  |
| `FEnvironment environment` |  |
| `FPartition partition` | Cells of a large world, see Partition.hpp. |
| `int Find(const std::string& name) const` |  |
| `bool Impulse(int index, glm::vec3 impulse)` |  |
| `bool SetVelocity(int index, glm::vec3 velocity)` |  |
| `void Step(float dt)` |  |
| `bool Raycast(glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, int ignore = -1, uint16_t mask = 0xFFFF) const` |  |
| `std::vector<RayHit> RaycastAll(glm::vec3 origin, glm::vec3 direction, float maxDistance, int ignore = -1, uint16_t mask = 0xFFFF) const` | Every object along a line, the nearest first. |
| `bool Sweep(const FQueryShape& shape, glm::vec3 direction, float maxDistance, RayHit& hit, int ignore = -1, uint16_t mask = 0xFFFF) const` | Move a box, ball or capsule and find what it touches first. |
| `std::vector<RayHit> OverlapShape(const FQueryShape& shape, int ignore = -1, uint16_t mask = 0xFFFF, bool solidOnly = true) const` | Everything inside of a shape. normal and distance say how to move the shape out. |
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
| `bool ApplyMaterial(int index, const std::string& asset)` | Take the whole look from a material asset and follow it from now on, until the object gets values of its own. |
| `bool SetMaterialParameter(int index, const std::string& name, const FJson& value)` | Change a parameter of a material made of nodes for this object alone: a number, a list of numbers or the name of a texture. Null gives it back to the material. False if there is no such parameter. |
| `FJson GetMaterialParameter(int index, const std::string& name) const` | The present value, also when it comes from the material. Null if there is none. |
| `bool SetMaterialMap(int index, EMaterialMap map, const std::string& asset)` | Use a picture as a map, for example "Rust" or "Rust#1" for its second channel. An empty name removes it. |
| `int UpdateMaterials(const std::string& asset)` | A material asset was changed: every object that follows it or an instance of it is brought up to date. Returns their number. |
| `void CollectLights(glm::vec3 eye, std::vector<FSceneLight>& lights, std::vector<FSceneProbe>& probes, FPostProcess& look) const` | Everything the renderer needs from the lights, probes and volumes of the scene. eye is the position of the camera. |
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
| `bool ApplyDifference(int object, const FJson& before, const FJson& after)` | Change only the properties that differ between two states of ObjectToJson. Name, parent and prefab stay. Of the place only the changed numbers. |
| `bool SelectionLocked() const` | True when a locked object is selected. |
| `void NavigationInput(FNavInput& input) const` | Triangles, volumes and links of the scene as it is now. |
| `void UpdateNavigation(float seconds)` | Look for changes and build what is needed in the background. Call it once per frame while somebody needs the mesh. |
| `void BuildNavigation()` | The same, and wait for the result. |
| `std::shared_ptr<const FNavMesh> Navigation() const` | The last finished mesh. Empty before the first one. It stays valid as long as somebody holds it. |
| `bool NavigationBusy() const` |  |
| `void ClearNavigation()` |  |
| `void NavigationShapes(std::vector<OverlayShape>& shapes) const` | Mesh, borders and links for the overlay. |
| `int AddLandscape(int parts = 4, float spacing = 1, const std::string& name = {})` | Flat ground in the middle of the world. parts times 64 corners on each side. Returns its index or -1. |
| `FLandscape& EditLandscape(int object)` | The ground for a change. It is copied when an undo step or the background still needs the old one. Call LandscapeChanged afterwards. |
| `FFoliage& EditFoliage(int object)` | Plants of an object. Any object can have them. |
| `std::function<bool(float x, float z, float& height, glm::vec3& normal, const FFoliageType& type)> GroundOf(int object) const` | What the plants of an object stand on: its landscape, or everything that collides. |
| `void LandscapeChanged(int object, const FLandscapeArea& area)` | Collision and plants follow the new heights. |
| `bool SaveLandscapes(const std::string& level)` | Write landscapes that have changed. The level has to be saved afterwards, because it contains their names. |
| `int AddPath(const std::vector<glm::vec3>& points, FPath::EKind kind = FPath::EKind::Road, const std::string& name = {})` |  |
| `void SetPath(int object, const FPath& path)` |  |
| `void BuildPath(int object)` | Make the mesh of a path again, for example after the landscape below it was changed. |
| `bool GroundBelow(glm::vec3 place, float& height, glm::vec3* normal = nullptr) const` | The highest landscape at a place of the world. |
| `FLandscapeArea LevelGround(int path, float falloff = 3, int layer = -1)` | Landscapes below a path get a flat strip under it. layer is painted there, -1 for none. |
| `std::string RunProcedural(int object)` | Run the graph of an object again. What it made before is replaced. Returns the first problem. |
| `std::string RunProcedural(int object, const FProceduralGraph& graph)` | Run another graph, for example one made by code. |
| `void ClearProcedural(int object)` | Remove everything a graph has made for an object. |
| `std::string SplitIntoCells(const std::string& level)` | Move the objects into prefabs, one for each cell. level is the name of the level, whose folder gets the cells. Returns the reason when it fails. |
| `std::string JoinCells()` | Take all cells back into the level. Their files stay. |
| `void ShiftOrigin(glm::vec3 shift)` | Subtract this from all places. Nothing moves relative to anything else. |
| `FPlacement BeginPlacement(const std::string& asset, std::shared_ptr<const FJson> parts, glm::vec3 position)` |  |
| `void ContinuePlacement(FPlacement& placement, int count)` | Make up to this number of objects. |
| `void FinishPlacement(FPlacement& placement)` | Parents and joints, after all objects exist. |
| `enum EExtras { Same, Values, Meshes }` |  |
| `EExtras UpdateExtras(std::vector<Object>& extras, bool wait = false)` | Objects for BppEngine::extras. Call it once per frame. Large changes are prepared in the background unless wait is true. |
| `bool LandscapesBusy() const` |  |
| `std::shared_ptr<struct FSceneState> Stash()` | Take everything out of the scene, with its undo steps and the camera. The scene is empty then. |
| `void Unstash(std::shared_ptr<struct FSceneState> state)` | Continue with a state from Stash. Instances of prefabs that were changed in the meantime are brought up to date. |
| `void Clear()` | Remove everything, also the undo steps. Preferences of the camera stay. |
| `uint64_t changes = 0` | Grows with every undo step, undo and redo. The same number means that nothing was changed. |
| `std::vector<std::string> History(int& current)` | What each undo step has changed, the oldest first. The first entry is the scene before all of them. |
| `void GoToStep(int step)` | Undo or redo until this entry of History is the present one. |
| `glm::mat3 TransformAxes() const` | Axes of the chosen space, as columns. |
| `glm::vec3 TransformPoint() const` | The chosen pivot. |
| `bool HasGizmo() const` |  |
| `int GizmoHandle(glm::vec2 mouse, glm::vec2 size) const` | Part of the handles under a pixel: 0 to 2 an axis, 3 to 5 the plane without it, 6 all directions, -1 none. |
| `void GizmoShapes(glm::vec2 size, int hot, std::vector<OverlayShape>& shapes) const` |  |
| `bool BeginGizmo(int handle, glm::vec2 mouse)` | Start to move, turn or scale with a handle. Drag and Finish as usual. |
| `bool SurfaceAt(glm::vec2 pixel, glm::vec2 size, bool others, glm::vec3& point, glm::vec3& normal, int* object = nullptr) const` | The visible surface under a pixel. others leaves the selection out. |
| `bool CornerAt(glm::vec2 pixel, glm::vec2 size, bool selected, glm::vec3& point, float reach = 26) const` | The corner of a mesh that is nearest to a pixel, of the selection or of everything else. |
| `bool SnapTarget(glm::vec2 pixel, glm::vec2 size, glm::vec3& point, const EditMesh* editing = nullptr) const` |  |
| `void SnapShapes(glm::vec2 size, std::vector<OverlayShape>& shapes) const` | Dot and ring at the place that snapping has found. |
| `bool SetParent(int child, int parent)` | Attach an object to another one, or to nothing with -1. It stays where it is. False for circles. Records no undo step. |
| `bool ApplyPhysicsMaterial(int object, const std::string& asset)` | Take friction, bounce and mass from a physics material asset. An empty name only removes the link. |
| `bool ApplyCollisionProfile(int object, const std::string& profile)` | Take layer and mask from a named profile of the project. |
| `Physics::Collider BodyShape(int object) const` | The shape that collides, at its place. It points into the scene, so use it at once. |
| `float VolumeOf(int object) const` | Cubic meters of the collision shape. |
| `bool StartRagdoll(int object, float mass = 70)` | The bones of a character fall. mass is the one of the whole body. False without a skeleton. |
| `bool StopRagdoll(int object)` |  |
| `bool IsRagdoll(int object) const` |  |
| `void PushRagdoll(int object, glm::vec3 point, glm::vec3 impulse)` | Push the bone that is closest to a point. |
| `Physics::SoftBody* SoftOf(int object)` | The running cloth of an object, or null before the first step. |
| `std::vector<int> Break(int object, glm::vec3 point, glm::vec3 impulse = glm::vec3(0))` | Break an object now. Returns the pieces. The object itself is hidden. |
| `void StepVehicle(int object, Physics::Vehicle& vehicle, float seconds)` | Move a car with its springs and tyres. Call it before every Step. |
| `std::vector<uint32_t> TakeBroken()` | uids of objects that broke since the last call. |
| `void ClearBodies()` |  |
| `void PhysicsShapes(uint32_t flags, std::vector<::OverlayShape>& shapes)` | Lines for the physics debugger, see EPhysicsView. |
| `std::vector<int> softMeshes` | Objects whose vertices were changed by cloth. The renderer takes them and clears the list. |
| `void UpdateAnimations(float seconds, const FAnimationView& view)` | Move all characters. Fired events and movement of the roots stay until the next call. Different characters are calculated at the same time. |
| `void SendPoses(class ::BppEngine& engine, bool all)` | Give the poses to the renderer. all is needed after the scene was built again. |
| `FAnimationPlayer* PlayerOf(int object)` | The player of an object, of its parent when it is a part of a character, or null. It exists after the first UpdateAnimations. |
| `int AnimatedBy(int object) const` | The object whose animation moves this one, or -1. |
| `bool BonePlace(int object, const std::string& bone, FBoneTransform& place)` | Place of a bone in the world. False if there is none. |
| `bool AttachToBone(int object, int character, const std::string& bone)` | Hang an object on a bone where it is now. An empty name takes it off again. |
| `void SetMorph(int object, const std::string& name, float value)` | Strength of a morph target of an object or character. It is added to those of the animation. |
| `float GetMorph(int object, const std::string& name) const` |  |
| `std::vector<std::string> MorphsOf(int object) const` | Names of the morph targets of an object and its parts. |
| `std::vector<std::pair<glm::vec3, glm::vec3>> BoneLines(int object)` | Lines between the bones of a character in the world, for the editor. |
| `bool posesMoved = false` | Something moved in the last UpdateAnimations. |
| `bool previewAnimations = true` | Characters move in the editor as well. |
| `int ParentOf(int object) const` |  |
| `std::vector<int> ChildrenOf(int object) const` |  |
| `std::vector<int> TreeOf(int object) const` | The object, its children and theirs. |
| `void UpdateHierarchy()` | Move children whose parent has moved. Call it once per frame and after moving objects directly. |
| `FJson ObjectToJson(int object) const` | Every property of an object by name. Two of them can be compared with DiffJson. |
| `bool ApplyJson(int object, const FJson& json)` | Give an object the properties that the JSON contains. |
| `std::string SavePrefab(const std::string& asset, const std::vector<int>& roots)` | Write objects with their children as a prefab and make them its first instance. The first object is the root. Objects that are instances already keep their connection inside of the new prefab, so it is a variant or contains the other one. Returns the reason when it fails. |
| `std::vector<int> AddPrefab(const std::string& asset, glm::vec3 position, glm::vec3 rotation = {}, glm::vec3 scale = glm::vec3(1))` | Place an instance. The first object is the root. Empty when it does not exist or does not fit. |
| `std::vector<int> PrefabObjects(int object) const` | All objects that were placed together with this one. |
| `FJson PrefabOverrides(int object) const` | What differs from the prefab. Null when nothing does. The place of the root does not count. |
| `std::string ApplyToPrefab(int object)` | Write the changes of an instance into the prefab. All other instances get them, but keep their own changes. |
| `bool RevertToPrefab(int object)` | Give an instance the values of its prefab again. |
| `bool UnpackPrefab(int object)` | Make objects of an instance ordinary ones. |
| `int UpdatePrefabs(const std::string& asset, const FJson& before)` | Bring all instances up to date after a prefab was changed. Without a name all prefabs. Returns the number of changed objects. |
| `void SyncPrefabs(const std::vector<std::pair<size_t, std::string>>& changes)` | Used while a scene is read: links and the changes of each object. |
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
| `int ApplyTransforms(bool position = false, bool rotation = true, bool scale = true)` | Write rotation and scale, or also the position, into the vertices. |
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
| `void GivePlayState(std::shared_ptr<void> state)` | Last material whose parameters were changed. |

#### Scene::FAnimationView

What decides how often distant characters move.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 camera{0}` |  |
| `glm::mat4 projection{1}` |  |
| `bool known = false` |  |

#### Scene::FAnimationStats

| Deklaracja | Opis |
| --- | --- |
| `uint32_t characters = 0, updated = 0, bones = 0` |  |

**`SceneEditor/MeshEdit.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum ESelect { Vertex, Edge, Face }` |  |
| `uint32_t NoIndex = UINT32_MAX` |  |
| `uint32_t PackNormal(glm::vec3 normal)` | Normal as Vertex stores it. |
| `glm::vec3 UnpackNormal(uint32_t normal)` |  |
| `size_t MaxMeshVertices = 500000` | Objects use 16 bit indices. |
| `size_t MaxModifiedVertices = 65535` | The result of modifiers is calculated again while options change, so it stays smaller. |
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
| `static EditMesh FromTriangles(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)` | Weld equal positions and join coplanar triangles to quads and flat fans to polygons. |
| `bool ToTriangles(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) const` | Make triangles with normals. False if more than MaxMeshVertices would be needed; the vectors stay unchanged. |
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
| `std::vector<glm::vec3> LoopCutLines(uint32_t edge, int cuts) const` | Lines that LoopCut would make, as pairs of points. Empty when the edge has no quad beside it. |
| `bool Subdivide()` |  |
| `bool MergeAt(glm::vec3 position)` |  |
| `size_t MergeByDistance(float distance)` | Join selected vertices that are closer than the distance. Returns the number of removed vertices. |
| `bool Fill(glm::vec3 towards = {0, 1, 0})` | Close selected border loops, join selected faces, or connect vertices to a face or a wire. |
| `bool ConnectVertices()` | Split faces between selected vertices. |
| `bool Delete(ESelect mode)` |  |
| `bool Dissolve(ESelect mode)` | Remove elements and keep the surface closed. |
| `bool DissolveFlat(float degrees = 5)` | Join faces that lie in one plane, up to this angle in degrees. Without a selection the whole mesh is simplified. |
| `bool DeleteOnlyFaces()` | Remove only faces. Their edges stay as wires. |
| `bool Collapse()` | Pull the ends of every group of connected selected edges together to one vertex. |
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
| `std::vector<uint32_t> indices` |  |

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
| `bool SnapRotate(const DragInput& input, glm::vec3 from, glm::vec3 to, glm::quat& turn, float* degrees = nullptr)` | Turn that brings a point of the selection as close as possible to another point. False when one of them lies on the axis. |
| `bool SnapScale(const DragInput& input, glm::vec3 from, glm::vec3 to, glm::vec3& factors)` | Factors that bring a point of the selection as close as possible to another point. |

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
| `glm::mat3 axes{1}` | Directions of the three axes, for example those of an object. |
| `bool exact = false` | The mouse holds a handle beside the pivot. The place under it stays under it. |

### AI i nawigacja

**`AI/NavMesh.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `uint8_t NavBlocked = 0, NavGround = 1, NavAreas = 32` | Area 0 cannot be entered, 1 is the usual ground. Others get their costs from FNavFilter. |
| `enum ENavPoint { Corner, LinkStart, LinkEnd, End }` |  |
| `using FNavPlace = uint32_t` | 0 is no place. |

#### FNavSettings

Who walks. Everything is in units of the world.

| Deklaracja | Opis |
| --- | --- |
| `float CellSize = .2f` | Smaller cells follow walls closer and need more time. |
| `float CellHeight = .1f` |  |
| `float Radius = .4f, Height = 1.8f` |  |
| `float MaxStep = .4f` | Highest stair. |
| `float MaxSlope = 46` | In degrees. |
| `float MinArea = .5f` | Islands that are smaller are left out. |
| `int TileCells = 64` | Cells along the side of a tile, 16 to 128. |
| `bool operator==(const FNavSettings& o) const` |  |
| `bool operator!=(const FNavSettings& o) const` |  |
| `float TileSize() const` |  |

#### FNavTriangle

solid: number of a convex object whose triangles follow each other. Everything inside of it is filled. 0 is a surface.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 a, b, c` |  |
| `uint8_t area = NavGround` |  |
| `uint32_t solid = 0` |  |

#### FNavVolume

A box that gives the ground inside of it another area, or blocks it.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 center{0}, half{1}` |  |
| `glm::mat3 axes{1}` |  |
| `uint8_t area = NavBlocked` |  |

#### FNavLink

A way that is no ground, for example a jump, a ladder or a teleport.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t id = 0` |  |
| `glm::vec3 from{0}, to{0}` |  |
| `float radius = 1` |  |
| `bool bothWays = true` |  |
| `float cost = 1` |  |
| `uint8_t area = NavGround` |  |
| `std::string name` |  |

#### FNavInput

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FNavTriangle> triangles` |  |
| `std::vector<FNavVolume> volumes` |  |
| `std::vector<FNavLink> links` |  |
| `std::vector<std::pair<glm::vec3, glm::vec3>> bounds` | Tiles outside of these boxes are not built. Empty means everything. |

#### FNavFilter

What ways cost. A cost of 2 makes the same distance twice as long.

| Deklaracja | Opis |
| --- | --- |
| `std::array<float, NavAreas> cost` |  |
| `uint32_t allowed = 0xFFFFFFFE` | One bit for each area. |
| `bool links = true` |  |

#### FNavPathPoint

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 position{0}` |  |
| `ENavPoint kind = ENavPoint::Corner` |  |
| `uint32_t link = 0` |  |

#### FNavPath

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FNavPathPoint> points` | The first one is the start. |
| `float cost = 0, length = 0` |  |
| `bool complete = false` | False when the path only comes as near as possible. |
| `uint64_t version = 0` | Of the mesh it was made with. |
| `uint32_t visited = 0` | Polygons the search has looked at. |
| `bool IsValid() const` |  |

#### FNavHit

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 position{0}, normal{0}` |  |
| `float distance = 0, cost = 0` |  |
| `bool blocked = false` |  |

#### FNavPolygon

| Deklaracja | Opis |
| --- | --- |
| `uint16_t x0, z0, x1, z1` | In cells of the tile, the second corner is outside. |
| `float y[4]` | Heights at (x0,z0), (x1,z0), (x1,z1), (x0,z1). |
| `uint8_t area` |  |

#### FNavMesh

| Deklaracja | Opis |
| --- | --- |
| `void Build(const FNavSettings& settings, const FNavInput& input, const std::function<void(int, const std::function<void(int)>&)>& parallel = {})` | Build all tiles. parallel(count, work) may call work(i) from several threads. |
| `FNavMesh Update(const FNavInput& input, const std::vector<std::pair<glm::vec3, glm::vec3>>& changed, const std::function<void(int, const std::function<void(int)>&)>& parallel = {}) const` | A new mesh in which the tiles that touch these boxes are built again. Everything else is shared. |
| `bool IsEmpty() const` |  |
| `const FNavSettings& Settings() const` |  |
| `uint64_t Version() const` |  |
| `FNavPlace Nearest(glm::vec3 point, glm::vec3 reach, glm::vec3* on = nullptr, const FNavFilter* filter = nullptr) const` | The place on the mesh that is nearest to a point. 0 when there is none within reach. |
| `FNavPath FindPath(glm::vec3 from, glm::vec3 to, const FNavFilter& filter = {}, glm::vec3 reach = {1, 2, 1}, uint32_t limit = 20000) const` | Shortest way. Both ends move to the mesh when they are within reach of it. |
| `FNavHit Walk(glm::vec3 from, glm::vec3 to, const FNavFilter& filter = {}) const` | Go straight until the mesh ends. |
| `glm::vec3 Slide(glm::vec3 from, glm::vec3 to, const FNavFilter& filter = {}) const` | Move and slide along the borders of the mesh. |
| `bool RandomPoint(glm::vec3 middle, float radius, const std::function<float()>& random, glm::vec3& point, const FNavFilter& filter = {}) const` | A random place within a distance that can be reached from the middle. False if the middle is not on the mesh. |
| `bool SameIsland(glm::vec3 a, glm::vec3 b, glm::vec3 reach = {1, 2, 1}) const` | Whether a way may exist. Much faster than a path. Links are not considered. |
| `FStats Stats() const` |  |
| `void Polygons(const std::function<void(const glm::vec3 (&corners)[4], uint8_t area)>& visit) const` | Corners and area of every polygon, for drawing. |
| `void BordersNear(glm::vec3 point, float radius, const std::function<void(glm::vec3, glm::vec3)>& visit) const` | Edges of the mesh near a point, for example to keep away from walls. |
| `void Borders(const std::function<void(glm::vec3, glm::vec3)>& visit) const` | Edges where the mesh ends. |
| `const std::vector<FNavLink>& Links() const` |  |
| `std::string Save() const` | The same mesh in a file. Load returns false for damaged data. |
| `bool Load(const std::string& data)` |  |

#### FNavMesh::FStats

| Deklaracja | Opis |
| --- | --- |
| `int tiles = 0, polygons = 0, portals = 0, links = 0` |  |
| `float area = 0` |  |
| `double milliseconds = 0` |  |

**`AI/Crowd.hpp`**

#### FCrowdAgent

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 position{0}` |  |
| `float radius = .4f, maxSpeed = 4, acceleration = 16` |  |
| `float horizon = 1.5f` | How far ahead the others are considered, in seconds. |
| `float priority = .5f` | 0 goes around everybody, 1 only expects that others go around it. |
| `uint32_t layers = 1, avoids = 0xFFFFFFFF` | Only agents whose layers fit are avoided. |
| `glm::vec3 velocity{0}` |  |
| `glm::vec3 wanted{0}` | Velocity without the others. Follow sets it, or set it yourself when path is empty. |
| `FNavPath path` |  |
| `size_t next = 1` | Point of the path that is approached. |
| `float stopDistance = .1f, slowDistance = 1` |  |
| `bool moves = true` | False when something else moves it, for example physics. Update only calculates the velocity then. |
| `bool arrived = true` |  |
| `uint32_t link = 0` | Link that the agent is on, or 0. |
| `bool used = false` |  |
| `FNavFilter filter` | For new paths when the agent was pushed away from its own. |
| `float left = 0` | Remaining way of the last step. |
| `float lost = 0` | Seconds since the next point of the path was last in a straight line. |
| `float patience = 0` | Grows while it wants to walk and cannot. Then it tries to get past the others. |
| `uint32_t repaths = 0, looks = 0, number = 0` |  |
| `void Follow(FNavPath way)` |  |
| `void Stop()` |  |
| `float Remaining() const` | Way that is left. |

#### FCrowd

| Deklaracja | Opis |
| --- | --- |
| `int Add(const FCrowdAgent& agent)` |  |
| `void Remove(int index)` |  |
| `FCrowdAgent* Get(int index)` |  |
| `const FCrowdAgent* Get(int index) const` |  |
| `size_t Num() const` |  |
| `void Clear()` |  |
| `void Update(float seconds, const FNavMesh* mesh = nullptr, const std::function<void(int, const std::function<void(int)>&)>& parallel = {})` | Calculate all velocities from the same moment and move the agents. With a mesh nobody leaves it. |

**`AI/Steering.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 Flat(glm::vec3 v)` |  |
| `glm::vec3 Limit(glm::vec3 v, float most)` |  |
| `glm::vec3 Towards(glm::vec3 way, float speed)` |  |
| `glm::vec3 Seek(glm::vec3 at, glm::vec3 goal, float speed)` |  |
| `glm::vec3 Flee(glm::vec3 at, glm::vec3 danger, float speed)` |  |
| `glm::vec3 Arrive(glm::vec3 at, glm::vec3 goal, float speed, float slowDistance)` | Slow down inside of a distance, so the goal is reached without running past it. |
| `glm::vec3 Predict(glm::vec3 at, glm::vec3 other, glm::vec3 otherVelocity, float speed, float most = 2)` | Where something will be when it is met. |
| `glm::vec3 Pursue(glm::vec3 at, glm::vec3 other, glm::vec3 otherVelocity, float speed)` |  |
| `glm::vec3 Evade(glm::vec3 at, glm::vec3 other, glm::vec3 otherVelocity, float speed)` |  |
| `glm::vec3 Separate(glm::vec3 at, const std::vector<glm::vec3>& others, float distance, float speed)` | Keep a distance to others. The nearest ones push most. |
| `glm::vec3 Gather(glm::vec3 at, const std::vector<glm::vec3>& others, float speed)` | Move to the middle of a group. |
| `glm::vec3 Align(const std::vector<glm::vec3>& velocities, float speed)` | Move like the others. |
| `glm::vec3 Wander(float& angle, float speed, float change, float seconds, const std::function<float()>& random)` | Walk around without a goal. Keep the angle for the next call. |

**`AI/BehaviorTree.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EBoardKind { Nothing, Toggle, Number, Text, Place, Object }` |  |
| `enum EBehaviorKind { Composite, Task, Rule, Service }` |  |
| `enum EBehaviorResult { Running, Succeeded, Failed }` |  |

#### FBoardValue

| Deklaracja | Opis |
| --- | --- |
| `EBoardKind kind = EBoardKind::Nothing` |  |
| `double number = 0` | Also 0 and 1 of a toggle. |
| `std::string text` |  |
| `glm::vec3 place{0}` |  |
| `uint32_t object = 0` | Number of an object, 0 for none. |
| `static FBoardValue Object(uint32_t v)` |  |
| `bool IsSet() const` | False for nothing, false, 0, an empty text and no object. |
| `bool operator==(const FBoardValue& o) const` |  |
| `std::string ToString() const` |  |
| `FJson ToJson() const` |  |
| `static FBoardValue FromJson(const FJson& json, EBoardKind kind)` |  |

#### FBlackboard

Shared memory of one character or of a group.

| Deklaracja | Opis |
| --- | --- |
| `void Set(const std::string& key, FBoardValue value)` |  |
| `void Clear(const std::string& key)` |  |
| `const FBoardValue& Get(const std::string& key) const` |  |
| `bool Has(const std::string& key) const` |  |
| `const std::map<std::string, FBoardValue>& All() const` |  |
| `std::shared_ptr<FBlackboard> parent` | Values that are missing here are looked up there, for example on the board of the group. |
| `std::function<void(const std::string& key, const FBoardValue& value)> onChanged` |  |

#### FBehaviorField

One field of a node.

| Deklaracja | Opis |
| --- | --- |
| `enum EKind { Number, Text, Toggle, Choice, Key, Asset }` |  |
| `std::string name` |  |
| `EKind kind = EKind::Text` |  |
| `FJson usual` |  |
| `std::vector<std::string> options` |  |
| `std::string help` |  |

#### FBehaviorType

| Deklaracja | Opis |
| --- | --- |
| `std::string name` |  |
| `EBehaviorKind kind = EBehaviorKind::Task` |  |
| `std::string help` |  |
| `std::vector<FBehaviorField> fields` |  |

#### FBehaviorTypes

All types that exist. Games may add their own before trees are loaded.

| Deklaracja | Opis |
| --- | --- |
| `static const std::vector<FBehaviorType>& All()` |  |
| `static const FBehaviorType* Find(const std::string& name)` |  |
| `static void Add(FBehaviorType type)` |  |
| `static void Remove(const std::string& name)` |  |

#### FBehaviorPart

| Deklaracja | Opis |
| --- | --- |
| `std::string type` |  |
| `FJson values = FJson::Object()` |  |

#### FBehaviorNode

| Deklaracja | Opis |
| --- | --- |
| `uint32_t id = 0` |  |
| `std::string type, name` | The name is free, states are found by it. |
| `FJson values = FJson::Object()` |  |
| `std::vector<uint32_t> children` | In the order in which they are tried. |
| `std::vector<FBehaviorPart> rules, services` |  |
| `glm::vec2 place{0}` | In the editor. |

#### FBehaviorKey

| Deklaracja | Opis |
| --- | --- |
| `std::string name` |  |
| `EBoardKind kind = EBoardKind::Number` |  |
| `FBoardValue usual` |  |

#### FBehaviorProblem

| Deklaracja | Opis |
| --- | --- |
| `uint32_t node = 0` |  |
| `std::string text` |  |

#### FBehaviorTree

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FBehaviorKey> keys` |  |
| `std::vector<FBehaviorNode> nodes` |  |
| `uint32_t root = 0` |  |
| `const FBehaviorNode* Find(uint32_t id) const` |  |
| `FBehaviorNode* Find(uint32_t id)` |  |
| `uint32_t Add(const std::string& type, glm::vec2 place = {})` | New node with the usual values. |
| `void Remove(uint32_t id)` |  |
| `std::string Connect(uint32_t parent, uint32_t child)` | Hang a node below another one. Returns the reason when that is impossible. |
| `void Disconnect(uint32_t child)` |  |
| `uint32_t ParentOf(uint32_t id) const` |  |
| `std::vector<FBehaviorProblem> Check() const` | Everything that would not work. |
| `FJson ToJson() const` |  |
| `static FBehaviorTree FromJson(const FJson& json)` | Damaged parts are left out, so the result can always run. |

#### FBehaviorContext

What a task or service sees.

| Deklaracja | Opis |
| --- | --- |
| `const FBehaviorPart& part` |  |
| `FBlackboard& board` |  |
| `float seconds` | Of this step. |
| `float time` | Since the task has started. |
| `uint32_t node` |  |
| `std::shared_ptr<void>& memory` | Belongs to the task until it ends. |
| `double Number(const char* field) const` | A field, or the value of the blackboard it names with "$". |
| `std::string Text(const char* field) const` |  |
| `bool Toggle(const char* field) const` |  |
| `std::string Key(const char* field) const` | Name of the key that is written in a field. |

#### IBehaviorHost

The world of a runner. The engine has one for actors, tests may have another.

| Deklaracja | Opis |
| --- | --- |
| `EBehaviorResult StartTask(FBehaviorContext& context) = 0` |  |
| `EBehaviorResult TickTask(FBehaviorContext& context) = 0` |  |
| `void StopTask(FBehaviorContext& context)` | Called when a task is interrupted. Tasks that end by themselves are not stopped. |
| `void RunService(FBehaviorContext& context)` |  |
| `bool Check(FBehaviorContext& context)` | Rules that the runner does not know itself. |
| `std::shared_ptr<const FBehaviorTree> LoadTree(const std::string& name)` |  |
| `float Random() = 0` | From 0 to 1. |

#### FBehaviorRunner

| Deklaracja | Opis |
| --- | --- |
| `void SetTree(std::shared_ptr<const FBehaviorTree> tree)` | Use another tree. Call Stop before, while the host still exists. Values that the board already has stay. |
| `const std::shared_ptr<const FBehaviorTree>& Tree() const` |  |
| `EBehaviorResult Tick(float seconds, FBlackboard& board, IBehaviorHost& host)` | One step. The tree begins again when its root has ended. |
| `void Stop(FBlackboard& board, IBehaviorHost& host)` |  |
| `const FState* StateOf(uint32_t node) const` | What a node does now. Null for unknown nodes. |
| `std::vector<std::string> ActivePath() const` | Names of the active nodes from the root to the task. |
| `const FBehaviorRunner* Inner(uint32_t node) const` | Runner of a "Run Tree" node, or null. |

#### FBehaviorRunner::FState

| Deklaracja | Opis |
| --- | --- |
| `bool active = false` |  |
| `EBehaviorResult last = EBehaviorResult::Running` |  |
| `float time = 0, ended = 1e9f` |  |
| `uint32_t runs = 0` |  |
| `float score = 0` |  |

**`SceneEditor/Navigation.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `FJson NavRoleToJson(const FNavRole& role)` |  |
| `void NavRoleFromJson(const FJson& json, FNavRole& role)` |  |

#### FNavAreaType

Kind of ground. Index 0 is blocked, index 1 the usual ground. The project keeps them in Config/Navigation.json.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `float Cost = 1` |  |
| `glm::vec3 Color{.2f, .6f, .9f}` |  |

#### FNavigationConfig

| Deklaracja | Opis |
| --- | --- |
| `static FNavigationConfig& Get()` |  |
| `std::vector<FNavAreaType> Areas` |  |
| `FNavSettings Agent` | Size of everybody who uses the mesh. |
| `uint8_t Find(const std::string& name) const` | Index of an area, or the usual ground when there is no such name. |
| `FNavFilter Filter() const` |  |
| `void Reset()` |  |
| `bool Load(const std::string& file)` |  |
| `bool Save(const std::string& file) const` |  |

### Teren i świat

**`SceneEditor/Landscape.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `std::shared_ptr<const FSharedMesh> MakeLandscapePart(const FLandscape& land, int x, int z, glm::vec3& middle, float& radius)` | Mesh of one part with its levels of detail. Borders hang down a little, so different levels leave no holes. |
| `std::vector<FFoliageMesh> FoliageMeshes(const FFoliageType& type)` |  |

#### FLandscapeLayer

One of four materials of a landscape.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name = "Layer", Texture, Normal` | Assets. Without a picture the color alone is shown. |
| `glm::vec3 Color{1}` |  |
| `float Tiling = .25f` | Repeats of the picture per unit. |
| `float Roughness = .9f` |  |
| `bool operator==(const FLandscapeLayer& o) const` |  |

#### FLandscapeBrush

| Deklaracja | Opis |
| --- | --- |
| `enum ETool { Raise, Lower, Smooth, Flatten, Noise, Erode, Paint }` |  |
| `ETool Tool = ETool::Raise` |  |
| `float Radius = 6, Strength = 1` | Raise moves the middle by this many units per second. |
| `float Falloff = .6f` | Part of the radius in which the strength fades out. |
| `int Layer = 1` | For Paint. |
| `float Target = 0` | Height for Flatten. |
| `uint32_t Seed = 1` |  |

#### FLandscapeNoise

Hills from a formula.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Seed = 1` |  |
| `float Height = 24, Size = 160` | Of the largest hills. |
| `int Octaves = 6` |  |
| `float Roughness = .5f` | How strong each smaller wave is. |
| `float Ridges = 0` | 0 round hills, 1 sharp mountains. |
| `float Terraces = 0` | Height of flat steps, 0 for none. |
| `float Island = 0` | 1 lowers the border. |
| `bool bAdd = false` | Keep what is there. |

#### FLandscapeErosion

| Deklaracja | Opis |
| --- | --- |
| `int Drops = 60000` |  |
| `uint32_t Seed = 1` |  |
| `int Steps = 48` | Longest way of a drop. |
| `float Erode = .3f, Deposit = .3f, Capacity = 4, Inertia = .05f, Evaporate = .02f` |  |

#### FLandscapeAutoPaint

Chooses layers from height and slope.

| Deklaracja | Opis |
| --- | --- |
| `float SteepFrom = 32, SteepTo = 42` |  |
| `int SteepLayer = 2` |  |
| `float HighFrom = 1e9f, HighTo = 1e9f` |  |
| `int HighLayer = 3` |  |
| `float LowFrom = -1e9f, LowTo = -1e9f` |  |
| `int LowLayer = 1` |  |
| `int BaseLayer = 0` |  |

#### FLandscapeArea

Changed corners, both inclusive. Empty when x1 < x0.

| Deklaracja | Opis |
| --- | --- |
| `int x0 = 1 << 30, z0 = 1 << 30, x1 = -1, z1 = -1` |  |
| `bool IsEmpty() const` |  |
| `void Add(int x, int z)` |  |

#### FLandscape

| Deklaracja | Opis |
| --- | --- |
| `static int Part = 64, MaxParts = 64, Layers = 4` |  |
| `std::vector<FLandscapeLayer> Materials` | Always four. The first one covers everything at the beginning. |
| `std::string Material` | Own material asset instead of the layers. Its UV go once over the ground. |
| `int Parts() const` |  |
| `int Corners() const` | Corners along one side. |
| `float Spacing() const` |  |
| `float Size() const` |  |
| `void SetSpacing(float value)` |  |
| `void Resize(int newParts)` | Another number of parts. The middle stays where it is. |
| `float Height(int x, int z) const` |  |
| `void SetHeight(int x, int z, float height)` |  |
| `glm::u8vec4 Weights(int x, int z) const` | Parts of the four layers, together 255. |
| `void SetWeights(int x, int z, glm::u8vec4 weights)` |  |
| `glm::vec3 Normal(int x, int z) const` |  |
| `bool HeightAt(float x, float z, float& height, glm::vec3* normal = nullptr) const` | Ground below a place relative to the middle. False outside. |
| `float LayerAt(float x, float z, int layer) const` | Strength of a layer from 0 to 1. |
| `bool Ray(glm::vec3 origin, glm::vec3 direction, float length, float& distance, glm::vec3& normal) const` | The first place that a line touches. |
| `void Limits(float& low, float& high) const` |  |
| `glm::vec3 Place(int x, int z) const` |  |
| `FLandscapeArea Apply(const FLandscapeBrush& brush, glm::vec2 middle, float seconds)` |  |
| `FLandscapeArea Generate(const FLandscapeNoise& noise)` |  |
| `FLandscapeArea Erode(const FLandscapeErosion& erosion, const std::function<bool(float)>& progress = {})` | Water that carries ground away. progress gets 0 to 1 and returns false to stop. |
| `FLandscapeArea AutoPaint(const FLandscapeAutoPaint& rule)` |  |
| `FLandscapeArea Level(const std::vector<glm::vec3>& line, float width, float falloff, int layer = -1)` | Ground along a line gets its height, for example under a road. Points are relative to the middle. |
| `std::string Import(const std::string& file, float low, float high)` | A grayscale picture (.png with 8 or 16 bits, .r16, .raw) becomes the heights between low and high. Another size is stretched. Returns the reason when it fails. |
| `std::string Export(const std::string& file) const` | .png with 16 bits, or the plain numbers as .r16. |
| `void Write(BPP::FPackageWriter& package, const std::string& name) const` |  |
| `static std::shared_ptr<FLandscape> Read(const BPP::FPackageReader& package, const BPP::FAssetRecord& record)` |  |
| `uint64_t PartRevision(int x, int z) const` | Changes with every change of a part, also of its neighbors. Equal numbers mean equal meshes. |
| `uint64_t HeightRevision() const` | Of the heights, and of the layers. |
| `uint64_t WeightRevision() const` |  |
| `std::vector<float> Heights() const` |  |
| `void LayersChanged()` | Call it after Materials or Material was changed. |
| `bool operator==(const FLandscape& o) const` |  |

#### FFoliageType

Kind of plant, stone or other thing that covers the ground.

| Deklaracja | Opis |
| --- | --- |
| `std::string Mesh = "*Grass"` | Mesh or model asset, or *Grass, *Bush, *Tree and *Stone. |
| `std::string Material` | Empty keeps the one of the model. |
| `float Density = 40` | Per 100 square units. |
| `float ScaleMin = .8f, ScaleMax = 1.25f` |  |
| `bool bRandomTurn = true` |  |
| `float Align = 0` | 1 stands at right angles to the ground. |
| `float Tilt = 4` | Largest random angle in degrees. |
| `float SlopeMin = 0, SlopeMax = 40, HeightMin = -10000, HeightMax = 10000` |  |
| `int Layer = -1` | Only where this layer of the landscape is strong. -1 is everywhere. |
| `float Distance = 0` | Units per pixel is not asked: farther away nothing is drawn. 0 is always. |
| `float Wind = .1f` |  |
| `bool bShadow = true` |  |
| `float Sink = .02f` | So deep in the ground. |
| `std::string Maker` | Node of a procedural graph that made this kind. Running the graph again replaces it. |

#### FFoliage

All plants of one object. Cells of 16 units are culled and drawn together.

| Deklaracja | Opis |
| --- | --- |
| `static float Cell = 16` |  |
| `std::vector<FFoliageType> Types` |  |
| `int Paint(int type, glm::vec2 middle, float radius, float amount, const FGround& ground, uint32_t seed)` | Fill a circle up to the density. amount is the part that is added now. Returns the number of new ones. |
| `int Erase(int type, glm::vec2 middle, float radius, float amount, uint32_t seed)` | Remove a part of the plants in a circle. type -1 removes all kinds. |
| `int Scatter(int type, glm::vec2 low, glm::vec2 high, const FGround& ground, uint32_t seed)` | Remove a kind and plant it again in a rectangle. The same seed gives the same plants. |
| `void Add(int type, const FInstance& plant)` |  |
| `void AddMany(int type, const std::vector<FInstance>& plants)` |  |
| `int Settle(glm::vec2 low, glm::vec2 high, const FGround& ground)` | The ground was changed: everything in this box gets its new height. |
| `void RemoveType(int type)` |  |
| `size_t Num(int type = -1) const` |  |
| `const std::map<FKey, std::shared_ptr<const FInstanceGroup>>& Cells() const` |  |
| `uint64_t Revision() const` |  |
| `void Changed()` |  |
| `void Write(BPP::FPackageWriter& package, const std::string& name) const` |  |
| `static std::shared_ptr<FFoliage> Read(const BPP::FPackageReader& package, const BPP::FAssetRecord& record)` |  |

#### FFoliage::FKey

| Deklaracja | Opis |
| --- | --- |
| `int type, x, z` |  |
| `bool operator<(const FKey& o) const` |  |

#### FFoliageMesh

Meshes of a kind of foliage: several for a tree with leaves.

| Deklaracja | Opis |
| --- | --- |
| `std::shared_ptr<const FSharedMesh> mesh` |  |
| `ObjectMaterial material` |  |
| `uint32_t texture = UINT32_MAX` |  |
| `glm::vec3 low{0}, high{0}` |  |

**`SceneEditor/Paths.hpp`**

#### FPath

| Deklaracja | Opis |
| --- | --- |
| `enum EKind { Line, Road, River, Rails, Wall, Fence, Tube, Model }` |  |
| `EKind Kind = EKind::Road` |  |
| `std::vector<glm::vec3> Points` | Relative to the object. |
| `bool bClosed = false` |  |
| `bool bOnGround = true` | Follows the landscape below it. |
| `float Width = 4, Height = .12f` | Height of a wall, thickness of a road, radius of a tube is half the width. |
| `float Step = 1` | Distance between two cross sections. Posts and sleepers have their own. |
| `float Lift = .03f` | Above the ground. |
| `std::string Model` | For EKind::Model: mesh asset. Its Z axis follows the path, and it is bent. |
| `bool operator==(const FPath& o) const` |  |
| `float Length() const` |  |
| `bool At(float distance, glm::vec3& place, glm::vec3& direction) const` | Place and direction after a distance. A closed path begins again. False with less than two points. |
| `float Nearest(glm::vec3 place, float& away) const` | Distance along the path that is nearest to a place, seen from above. away gets how far it is. |
| `std::vector<glm::vec3> Places(float spacing) const` | Places with equal distances. |
| `FJson ToJson() const` |  |
| `static FPath FromJson(const FJson& json)` |  |
| `void Build(const std::function<bool(float x, float z, float& height)>& ground, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) const` | Triangles along the path. ground gives the height below a place, relative to the object. |

**`SceneEditor/Procedural.hpp`**

#### FProceduralType

| Deklaracja | Opis |
| --- | --- |
| `std::string name, category, help` |  |
| `std::vector<std::string> inputs` | Each one takes points. |
| `bool output = true` |  |
| `std::vector<FBehaviorField> fields` |  |

#### FProceduralNode

| Deklaracja | Opis |
| --- | --- |
| `uint32_t id = 0` |  |
| `std::string type` |  |
| `FJson values = FJson::Object()` |  |
| `glm::vec2 place{0}` |  |

#### FProceduralLink

| Deklaracja | Opis |
| --- | --- |
| `uint32_t from = 0, to = 0` |  |
| `int input = 0` |  |

#### FProceduralPoint

A place with everything that later nodes may use. Relative to the object that runs the graph.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 position{0}, normal{0, 1, 0}` |  |
| `float scale = 1, turn = 0` |  |
| `uint32_t seed = 1` |  |

#### FProceduralWorld

What a graph can ask about the world. Everything is relative to the object that runs it.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec2 low{-50}, high{50}` | Largest area. |
| `std::function<bool(float x, float z, float& height, glm::vec3& normal)> ground` |  |
| `std::function<float(float x, float z, int layer)> layer` |  |
| `std::function<std::vector<glm::vec3>(const std::string& tag)> objects` |  |
| `std::function<std::vector<glm::vec3>(const std::string& name, float spacing, std::vector<glm::vec3>* turns)> path` | Places along all paths whose name begins with this. turns gets their directions. |

#### FProceduralResult

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FGroup> plants, objects, ground` |  |
| `size_t points = 0` |  |

#### FProceduralResult::FGroup

| Deklaracja | Opis |
| --- | --- |
| `const FProceduralNode* node = nullptr` |  |
| `std::vector<FProceduralPoint> points` |  |

#### FProceduralGraph

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FProceduralNode> nodes` |  |
| `std::vector<FProceduralLink> links` |  |
| `static const std::vector<FProceduralType>& Types()` |  |
| `static const FProceduralType* FindType(const std::string& name)` |  |
| `const FProceduralNode* Find(uint32_t id) const` |  |
| `FProceduralNode* Find(uint32_t id)` |  |
| `uint32_t Add(const std::string& type, glm::vec2 place = {})` |  |
| `void Remove(uint32_t id)` |  |
| `std::string Connect(uint32_t from, uint32_t to, int input = 0)` | Returns the reason when it is impossible. An input has one connection, a new one replaces the old one. |
| `std::vector<FBehaviorProblem> Check() const` |  |
| `FProceduralResult Run(const FProceduralWorld& world, uint32_t seed) const` | Calculate all points. It does not change the world, so it may run in any thread. |
| `FJson ToJson() const` |  |
| `static FProceduralGraph FromJson(const FJson& json)` |  |
| `static FProceduralGraph Create()` | A small forest to begin with. |
| `static bool Save(const std::string& asset, const FProceduralGraph& graph)` |  |
| `static bool Load(const std::string& asset, FProceduralGraph& graph)` |  |

**`SceneEditor/Partition.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `std::shared_ptr<const FJson> ReadPrefabFile(const std::string& file)` | Read the parts of a prefab in any thread. Null when it contains other prefabs or is damaged, then Scene::PrefabParts has to do it. |

#### FPartitionCell

| Deklaracja | Opis |
| --- | --- |
| `int x = 0, z = 0` |  |
| `std::string asset, distant` | Prefab with the objects, and model for the distance. Either may be empty. |
| `glm::vec3 low{0}, high{0}` | Box around its objects. |
| `int objects = 0` |  |
| `bool operator==(const FPartitionCell& o) const` |  |

#### FPartition

| Deklaracja | Opis |
| --- | --- |
| `float Cell = 64` | Side of a cell. |
| `float Load = 96, Unload = 128` | Distance from a source to the box of a cell. |
| `float Distant = 600` | Up to here cells that are not loaded show their simple model. 0 has none. |
| `float Detail = .15f` | Part of the triangles that the simple model keeps. |
| `float Budget = 2` | Milliseconds per frame for new objects. |
| `float Rebase = 0` | When the camera is so far from the middle, the world moves back. 0 is never. |
| `std::vector<FPartitionCell> Cells` |  |
| `bool IsActive() const` |  |
| `bool operator==(const FPartition& o) const` |  |
| `FJson ToJson() const` |  |
| `static FPartition FromJson(const FJson& json)` |  |

#### FPlacement

A prefab that is placed in small steps, so no frame takes long.

| Deklaracja | Opis |
| --- | --- |
| `std::string asset` |  |
| `std::shared_ptr<const FJson> parts` |  |
| `glm::vec3 position{0}` |  |
| `size_t next = 0` |  |
| `uint32_t instance = 0` |  |
| `std::vector<std::pair<std::string, uint32_t>> made` | Name of the part and uid of its object. |
| `bool failed = false` |  |
| `bool IsDone() const` |  |

### Fizyka

**`Physichs/Physichs.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum Motion { Disabled, Static, Dynamic, Kinematic }` |  |
| `enum Shape { Box, Sphere, Capsule, Cylinder, Cone, Convex, Mesh, Height, Compound }` |  |
| `bool Meets(const Body& a, const Body& b)` |  |
| `void Step(Collider* colliders, size_t count, glm::vec3 gravity, float dt, Contact* contacts = nullptr, size_t capacity = 0, size_t* written = nullptr, const Settings* settings = nullptr)` |  |
| `bool Raycast(const Collider* colliders, size_t count, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, bool solidOnly = true)` |  |
| `size_t OverlapSphere(const Collider* colliders, size_t count, glm::vec3 center, float radius, uint32_t* out, size_t capacity)` |  |
| `enum JointType { Ball, Hinge, Fixed, Distance, Slider, Cone }` |  |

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
| `uint16_t layer = 1, mask = 0xFFFF` |  |
| `uint32_t owner = 0` |  |
| `float staticFriction = -1` |  |
| `glm::vec3 centerOfMass{0}` |  |
| `glm::vec3 inertia{0}` |  |
| `bool ccd = false` |  |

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
| `std::shared_ptr<const ShapeData> data` |  |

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
| `float twist = .5f` |  |
| `uint32_t handle = 0` |  |
| `glm::vec3 linearImpulse{0}, angularImpulse{0}` |  |
| `float motorImpulse = 0` |  |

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
| `bool Raycast(const Collider* colliders, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, bool solidOnly = true, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0xFFFF) const` |  |
| `size_t RaycastAll(const Collider* colliders, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit* hits, size_t capacity, bool solidOnly = true, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0...` |  |
| `bool Sweep(const Collider* colliders, const Collider& shape, glm::vec3 direction, float maxDistance, RayHit& hit, bool solidOnly = true, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0xFFFF) const` |  |
| `size_t SweepAll(const Collider* colliders, const Collider& shape, glm::vec3 direction, float maxDistance, RayHit* hits, size_t capacity, bool solidOnly = true, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask ...` |  |
| `size_t Overlap(const Collider* colliders, const Collider& shape, uint32_t* out, size_t capacity, Contact* contacts = nullptr, bool solidOnly = false, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0xFFFF) ...` |  |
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

**`Physichs/Shapes.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `ClosestResult Closest(const Convex& a, const Convex& b)` | Distance between two shapes, negative when they overlap. |
| `float TimeOfImpact(Convex a, glm::vec3 motion, const Convex& b, glm::vec3& point, glm::vec3& normal)` | Time from 0 to 1 at which a touches b while it moves, or -1. |

#### Hull

Smallest convex shape around points.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<glm::vec3> points` |  |
| `std::vector<Face> faces` |  |
| `glm::vec3 low{0}, high{0}, center{0}` | center is the middle of the mass. |
| `glm::vec3 inertia{1}` | For a mass of 1 around the axes through center. |
| `float volume = 0` |  |
| `static std::shared_ptr<const Hull> Make(const std::vector<glm::vec3>& points, size_t most = 64)` | *most*: Largest number of corners. Points that change the shape least are left out. Returns: Null for fewer than four points or points in one plane. |
| `static std::shared_ptr<const Hull> Cylinder(float radius, float halfHeight, int sides = 24)` |  |
| `static std::shared_ptr<const Hull> Cone(float radius, float halfHeight, int sides = 24)` |  |
| `static std::shared_ptr<const Hull> Box(glm::vec3 half)` |  |
| `glm::vec3 Support(glm::vec3 direction) const` |  |

#### Hull::Face

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 normal{0, 1, 0}` |  |
| `float offset = 0` |  |
| `std::vector<uint16_t> corners` |  |

#### TriangleMesh

Triangles for objects that do not move by themselves, such as terrain and buildings.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<glm::vec3> points` |  |
| `std::vector<uint32_t> indices` |  |
| `glm::vec3 low{0}, high{0}` |  |
| `static std::shared_ptr<const TriangleMesh> Make(std::vector<glm::vec3> points, std::vector<uint32_t> indices)` |  |
| `size_t Num() const` |  |
| `template<class F> void Query(glm::vec3 lo, glm::vec3 hi, F&& visit) const` | Visit every triangle whose box touches this one. |
| `void Triangle(uint32_t i, glm::vec3 out[3]) const` |  |
| `std::vector<uint8_t> edges` | Bit k: the edge from corner k to the next one is a real edge, and not only a line in a flat or hollow surface. |

#### HeightField

Terrain: heights at the corners of a grid around the middle of the collider.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t columns = 0, rows = 0` | Corners along x and z, at least 2. |
| `float cell = 1` |  |
| `std::vector<float> heights` | Row by row. |
| `float low = 0, high = 0` |  |
| `static std::shared_ptr<const HeightField> Make(uint32_t columns, uint32_t rows, float cell, std::vector<float> heights)` |  |
| `glm::vec3 Corner(uint32_t x, uint32_t z) const` |  |
| `bool Height(float x, float z, float& height, glm::vec3* normal = nullptr) const` | Height at a place, or false outside of the field. |

#### Compound

Several shapes as one body.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Part> parts` |  |

#### Compound::Part

| Deklaracja | Opis |
| --- | --- |
| `Shape shape = Shape::Box` |  |
| `glm::vec3 half{.5f}` |  |
| `float radius = .5f` |  |
| `std::shared_ptr<const ShapeData> data` |  |
| `glm::vec3 position{0}` |  |
| `glm::quat rotation{1, 0, 0, 0}` |  |

#### ShapeData

What Collider::data points to. One of the members is set.

| Deklaracja | Opis |
| --- | --- |
| `std::shared_ptr<const Hull> hull` |  |
| `std::shared_ptr<const TriangleMesh> mesh` |  |
| `std::shared_ptr<const HeightField> field` |  |
| `std::shared_ptr<const Compound> compound` |  |
| `glm::vec3 low{-.5f}, high{.5f}` | Box around the shape. |
| `glm::vec3 center{0}, inertia{1}` | Middle of the mass and inertia for a mass of 1. |
| `static std::shared_ptr<const ShapeData> Make(std::shared_ptr<const Hull> hull)` |  |
| `static std::shared_ptr<const ShapeData> Make(std::shared_ptr<const TriangleMesh> mesh)` |  |
| `static std::shared_ptr<const ShapeData> Make(std::shared_ptr<const HeightField> field)` |  |
| `static std::shared_ptr<const ShapeData> Make(Compound compound)` |  |

#### Convex

Any convex shape at its place. A radius around the core makes spheres and capsules exact.

| Deklaracja | Opis |
| --- | --- |
| `enum Core { Point, Segment, Box, Hull, Triangle }` |  |
| `glm::vec3 p{0}` |  |
| `glm::mat3 R{1}` |  |
| `glm::vec3 half{.5f}` | Box, or half.y for a segment. |
| `float radius = 0` |  |
| `const Hull* hull = nullptr` |  |
| `glm::vec3 triangle[3]` | In world space. |
| `glm::vec3 Support(glm::vec3 direction) const` | Of the core. |
| `glm::vec3 Center() const` |  |

#### ClosestResult

| Deklaracja | Opis |
| --- | --- |
| `float distance = 0` |  |
| `glm::vec3 a{0}, b{0}, normal{0, 1, 0}` |  |
| `bool inside = false` |  |

**`Physichs/Vehicle.hpp`**

#### Wheel

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 place{0}` | Middle of the wheel without load, relative to the body and without its scale. |
| `float radius = .35f` |  |
| `float travel = .25f` | How far the spring can be pressed. |
| `float frequency = 1.8f` | Of the spring in swings per second. A sports car has 2.5, a limousine 1.2. It fits every weight. |
| `float damping = .45f` | 0 swings for ever, 1 does not swing at all. |
| `float grip = 1.15f, sideGrip = 1.1f` | Friction of the tyre forwards and sideways. Ice has .1. |
| `float drive = 0` | Share of the engine. |
| `float brake = 1, handbrake = 0` | Share of the brakes. |
| `float steer = 0` | Share of the steering, negative for rear wheels that turn the other way. |
| `float angle = 0, spin = 0` | Rotation in radians and its speed. |
| `float turned = 0` | Steering angle in radians. |
| `float pressed = 0` | Way of the spring, 0 to travel. |
| `float load = 0` | Newton. |
| `float slip = 0` | Above 1 the tyre slides. Use it for smoke and sound. |
| `bool grounded = false` |  |
| `glm::vec3 contact{0}, normal{0, 1, 0}` |  |
| `int object = -1` | Collider below the wheel. |

#### Vehicle

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Wheel> wheels` |  |
| `float force = 6000` | Of the engine in Newton at low speed. |
| `float brakes = 14000` | Newton of all brakes together. |
| `float topSpeed = 45` | Meters per second. The engine becomes weaker towards it. |
| `float reverseSpeed = 10` |  |
| `float maxSteer = .6f` | Largest angle in radians. |
| `float steerSpeed = 3` | Radians per second. |
| `float fastSteer = .35f` | Share of the angle that is left at top speed. |
| `float drag = .45f` | Air resistance. |
| `float downforce = 0` | Pressed to the ground by the speed. |
| `float antiRoll = .3f` | Holds the body upright in curves, 0 to 1. Wheels 0 and 1, 2 and 3 are pairs. |
| `float throttle = 0, steering = 0, brake = 0, handbrake = 0` |  |
| `void Step(World& world, Collider* colliders, size_t count, size_t body, float dt, uint16_t mask = 0xFFFF)` | Forward is -Z, up is Y and right is X of the body, as in the rest of the engine. |
| `float speed = 0` | Forwards in meters per second. |
| `int onGround = 0` | Wheels that touch the ground. |

**`Physichs/SoftBody.hpp`**

#### SoftBody

| Deklaracja | Opis |
| --- | --- |
| `std::vector<glm::vec3> points, velocities` |  |
| `std::vector<float> lightness` | 1 divided by the mass of a point. 0 is pinned and only moves when you move it. |
| `std::vector<Link> links` |  |
| `std::vector<uint32_t> triangles` |  |
| `float stretch = 0` | 0 does not stretch. .001 is rubber. Way per Newton. |
| `float bend = .002f` | 0 is stiff like cardboard, 1 is silk. |
| `float damping = .4f` | Share of the speed that is lost in a second. |
| `float thickness = .02f` | Distance to everything it lies on. |
| `float friction = .4f` |  |
| `float drag = .8f` | How strongly the wind takes it. |
| `float pressure = 0` | Keeps the volume of a closed body: 1 is the original one, 1.5 is inflated, 0 is off. |
| `float shape = 0` | Pulls it back to its form, 0 is cloth and 1 is hard rubber. |
| `glm::vec3 wind{0}` |  |
| `float tearLength = 0` | Links that become so many times longer tear. 0 never tears. |
| `int iterations = 6` | Small steps per step. More make it stiffer. |
| `bool sleeping = false` |  |
| `static SoftBody Make(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& triangles, float mass, std::vector<uint32_t>& number)` | Points at the same place become one. Returns for every given point its number in points. |
| `void Pin(uint32_t point)` |  |
| `void Step(const World* world, Collider* colliders, size_t count, glm::vec3 gravity, float dt, int ignore = -1, uint16_t mask = 0xFFFF)` | *colliders*: May be null. Dynamic bodies are pushed as well. |
| `float Volume() const` |  |
| `void Bounds(glm::vec3& low, glm::vec3& high) const` |  |
| `size_t NumTorn() const` | Form relative to its middle. |

#### SoftBody::Link

| Deklaracja | Opis |
| --- | --- |
| `uint32_t a = 0, b = 0` |  |
| `float length = 0` |  |
| `bool bend = false` |  |

**`SceneEditor/Bodies.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `bool LoadPhysicsMaterial(const std::string& asset, FPhysicsMaterial& material)` |  |
| `bool SavePhysicsMaterial(const std::string& asset, const FPhysicsMaterial& material)` |  |
| `std::vector<FMeshPiece> FractureMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, int pieces, uint32_t seed, const glm::vec3* impact = nullptr)` |  |
| `std::shared_ptr<const Physics::ShapeData> MakeSolid(EBodyShape shape, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 half, glm::vec3 scale)` | Form of a mesh for collisions. scale is applied to the points, and center becomes the origin. |
| `enum EPhysicsView { ShowColliders = 1, ShowContacts = 2, ShowVelocity = 4, ShowMass = 8, ShowJoints = 16, ShowSleeping = 32, ShowBones = 64, ShowNavigation = 128, ShowPaths = 256, ShowSenses = 512, ShowCells = 1024 }` | What the physics debugger draws. |

#### FPhysicsMaterial

How a surface behaves. Stored as a data asset of the class PhysicsMaterial.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` | Of the asset. |
| `float Friction = .5f` | While it slides. |
| `float StaticFriction = -1` | Before it begins to slide. Below 0 the same. |
| `float Bounce = .35f` |  |
| `float Density = 0` | Kilograms per cubic meter. 0 leaves the mass of the object. |
| `std::string Surface` | Free name for games, for example "Metal" for the sound of a step. |

#### FCollisionProfile

Named rules for what touches what. The project keeps them in Config/Physics.json.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `uint16_t Layer = 1, Mask = 0xFFFF` |  |
| `bool Trigger = false` |  |

#### FCollisionProfiles

| Deklaracja | Opis |
| --- | --- |
| `static FCollisionProfiles& Get()` |  |
| `std::array<std::string, 16> Layers` | Names of the 16 layers. |
| `std::vector<FCollisionProfile> Profiles` |  |
| `const FCollisionProfile* Find(const std::string& name) const` |  |
| `int Layer(const std::string& name) const` |  |
| `void Reset()` |  |
| `bool Load(const std::string& file)` |  |
| `bool Save(const std::string& file) const` |  |

#### FMeshPiece

Cut a closed or open mesh into pieces with straight cuts. Cut surfaces are closed.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint32_t> indices` |  |
| `glm::vec3 center{0}` |  |

### Animacje

**`Animation/Skeleton.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `FBoneTransform Mix(const FBoneTransform& a, const FBoneTransform& b, float amount)` |  |
| `void BlendPose(FPose& pose, const FPose& other, float amount, const std::vector<float>* mask = nullptr)` | *mask*: Share of the second pose for every bone, or null for all. |
| `FPose MakeAdditive(const FPose& pose, const FPose& reference)` | Difference between a pose and a reference, for AddPose. |
| `void AddPose(FPose& pose, const FPose& difference, float amount, const std::vector<float>* mask = nullptr)` |  |
| `bool SolveTwoBones(const FSkeleton& skeleton, FPose& local, int end, glm::vec3 target, glm::vec3 pole, float amount = 1)` | Bend two bones, so the third one reaches a point: hip, knee, foot. *pole*: Direction in which the middle joint bends. A zero vector keeps the present direction. |
| `bool SolveChain(const FSkeleton& skeleton, FPose& local, int end, int bones, glm::vec3 target, float amount = 1, int iterations = 12)` | Move a chain of bones with FABRIK until its last one reaches a point. bones is the number of links above the end. |
| `bool SolveLookAt(const FSkeleton& skeleton, FPose& local, int bone, glm::vec3 target, glm::vec3 forward = {0, 0, 1}, float limit = 80, float amount = 1)` | Turn a bone, so one of its axes points at a target. *forward*: Axis in the rest pose of the object, usually {0, 0, 1}. *limit*: Largest angle in degrees between the animation and the target. |

#### FBoneTransform

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 Position{0}` |  |
| `glm::quat Rotation{1, 0, 0, 0}` |  |
| `glm::vec3 Scale{1}` |  |
| `glm::mat4 Matrix() const` |  |
| `glm::vec3 Apply(glm::vec3 p) const` |  |
| `FBoneTransform operator*(const FBoneTransform& child) const` | First the other one, then this. Uneven scales of a turned child are approximated. |
| `FBoneTransform Inverse() const` |  |
| `static FBoneTransform FromMatrix(const glm::mat4& m)` | Position, rotation and scale of a matrix without shear. |

#### FBone

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `int Parent = -1` |  |
| `FBoneTransform Rest` |  |

#### FSkeleton

Hierarchy of bones. A parent always stands before its children.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` | Of the asset. |
| `std::vector<FBone> Bones` |  |
| `int Find(const std::string& name) const` |  |
| `int Add(const std::string& name, int parent, const FBoneTransform& rest)` | Add a bone. Returns -1 when the parent does not exist or the name is used. |
| `size_t Num() const` |  |
| `FPose RestPose() const` |  |
| `bool IsBelow(int bone, int ancestor) const` |  |
| `int Depth(int bone) const` |  |
| `std::vector<float> Mask(const std::string& bone, int falloff = 0) const` | 1 for a bone and everything below it, 0 for others. With a falloff the first bones of the branch take part only a little. |
| `int Root() const` | The bone that carries all others and moves with the character. |
| `int Hips() const` | Hips: the first bone from the root with several children. |
| `void ToObject(const FPose& local, FPose& object) const` | Transform of every bone relative to the object. |
| `void ToLocal(const FPose& object, FPose& local) const` |  |
| `float Height() const` | Height of the rest pose, for example to compare two characters. |
| `FJson ToJson() const` |  |
| `static bool FromJson(const FJson& json, FSkeleton& skeleton)` |  |

#### FRetarget

Plays poses of one skeleton on another one with other proportions and names.

| Deklaracja | Opis |
| --- | --- |
| `FRetarget(const FSkeleton& from, const FSkeleton& to)` | Bones are matched by name and by their role in the body, for example "mixamorig:LeftArm" and "upperarm_l". |
| `void Map(const std::string& to, const std::string& from)` | Pair of bones that the names do not show. An empty source name removes a pair. |
| `void Apply(const FPose& from, FPose& to) const` |  |
| `int SourceOf(int bone) const` |  |
| `size_t NumMatched() const` |  |
| `static std::string RoleOf(const std::string& name)` | The role of a bone from its name: "leftarm", "spine1", ... or the simplified name. |

**`Animation/Clip.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EKeyMode { Linear, Step, Smooth }` | Smooth passes through every key without corners. |
| `float SampleKeys(const TKeys<float>& keys, float time, EKeyMode mode, float fallback)` |  |
| `void AddAnimation(FPackageWriter& package, const std::string& name, const FAnimationClip& clip)` | Keys are stored with 16 bits per number, rotations with 48 bits. |
| `bool ReadAnimation(const FPackageReader& package, const FAssetRecord& record, FAnimationClip& clip)` |  |

#### TKeys

| Deklaracja | Opis |
| --- | --- |
| `std::vector<float> Times` |  |
| `std::vector<T> Values` |  |
| `bool Empty() const` |  |
| `size_t Set(float time, const T& value)` | Add a key or replace the one at the same time. Returns its number. |
| `bool Remove(float time)` |  |

#### FAnimationTrack

Keys of one bone. A part without keys stays as in the rest pose.

| Deklaracja | Opis |
| --- | --- |
| `std::string Bone` |  |
| `TKeys<glm::vec3> Position, Scale` |  |
| `TKeys<glm::quat> Rotation` |  |
| `EKeyMode Mode = EKeyMode::Linear` |  |

#### FAnimationCurve

A number over time. "Morph.Smile" moves the morph target Smile, all others can be read by a game.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `TKeys<float> Keys` |  |
| `EKeyMode Mode = EKeyMode::Smooth` |  |

#### FAnimationNotify

Something happens at a time, for example a footstep. With a length it also has an end.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `float Time = 0, Length = 0` |  |

#### FFiredNotify

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `enum EKind { Event, Begin, End }` |  |

#### FAnimationClip

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, Skeleton` | Assets. |
| `float Length = 1, Speed = 1` |  |
| `float Rate = 30` | Frames per second for the time line. Keys may lie between them. |
| `bool Loop = true` |  |
| `bool RootMotion = false` | The movement of the root moves the character instead of the mesh. |
| `bool Additive = false` | The clip is a difference to its first frame and is added to others. |
| `std::vector<FAnimationTrack> Tracks` |  |
| `std::vector<FAnimationCurve> Curves` |  |
| `std::vector<FAnimationNotify> Notifies` |  |
| `FAnimationTrack* Track(const std::string& bone, bool add = false)` |  |
| `FAnimationCurve* Curve(const std::string& name, bool add = false)` |  |
| `void Sample(const FSkeleton& skeleton, float time, FPose& pose, int depth = -1) const` | Pose at a time in seconds. Bones without keys take the rest pose. bones limits the work to the first ones for distant characters, or is -1. |
| `FBoneTransform SampleBone(const FAnimationTrack& track, float time, const FBoneTransform& rest) const` |  |
| `float SampleCurve(const std::string& name, float time, float fallback = 0) const` |  |
| `FBoneTransform RootDelta(const FSkeleton& skeleton, float from, float to) const` | Movement of the root between two times. A smaller end means that the clip began again. |
| `void Collect(float from, float to, bool looped, std::vector<FFiredNotify>& fired) const` | Notifies between two times, in their order. |
| `size_t NumKeys() const` |  |
| `void Sort()` |  |
| `size_t Reduce(float distance = .0005f, float degrees = .1f)` | Remove keys that others describe well enough. *distance*: Largest error of a position in meters. *degrees*: Largest error of a rotation. Returns: Number of keys that were removed. |

#### FBlendSpace

Clips at places of a line or an area, for example standing, walking and running by speed and direction.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, X = "Speed", Y` | Variables. Without Y the space is a line. |
| `glm::vec2 Low{0}, High{1}` |  |
| `float Smooth = .15f` | Seconds until the place has followed most of a change. |
| `std::vector<FSample> Samples` |  |
| `std::vector<float> Weights(glm::vec2 place) const` | Share of every sample at a place. The sum is 1. |

#### FBlendSpace::FSample

| Deklaracja | Opis |
| --- | --- |
| `std::string Clip` |  |
| `glm::vec2 Place{0}` |  |

#### FMontage

A clip that a game starts at any time over everything else, for example an attack.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, Clip, Slot = "Body"` |  |
| `float BlendIn = .15f, BlendOut = .2f, Rate = 1` |  |
| `std::vector<FSection> Sections` |  |

#### FMontage::FSection

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `float Start = 0` |  |
| `std::string Next` |  |

**`Animation/AnimationGraph.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `const std::vector<FAnimationNodeType>& AnimationNodeTypes()` |  |
| `const FAnimationNodeType* FindAnimationNode(const std::string& name)` |  |

#### FAnimationVariable

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `enum EKind { Number, Toggle, Trigger, Place }` | A trigger is off again after a transition used it. A place is a point of the world. |
| `float Default = 0` |  |

#### FAnimationNode

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Id = 0` |  |
| `std::string Type` |  |
| `glm::vec2 Place{0}` |  |
| `FJson Values = FJson::Object()` |  |

#### FAnimationLink

| Deklaracja | Opis |
| --- | --- |
| `uint32_t From = 0, To = 0` |  |
| `int Input = 0` |  |

#### FAnimationSetting

Something of a node that is chosen.

| Deklaracja | Opis |
| --- | --- |
| `enum EKind { Number, Toggle, Text, Vector, Variable, Clip, Space, Machine, Bone }` |  |
| `std::string Name, Label, Tooltip` |  |
| `EKind Kind = EKind::Number` |  |
| `glm::vec3 Default{0}` |  |

#### FAnimationNodeType

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, Category, Tooltip` |  |
| `std::vector<std::string> Inputs` |  |
| `std::vector<FAnimationSetting> Settings` |  |

#### FAnimationState

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Id = 0` |  |
| `std::string Name` |  |
| `glm::vec2 Place{0}` |  |
| `enum EContent { Clip, Space, Pose }` | Pose is a node Named Pose of the same graph. |
| `std::string Source` | Name of the clip, blend space or pose. |
| `float Speed = 1` |  |
| `std::string SpeedBy` | Variable that is multiplied with the speed. |
| `bool Loop = true` |  |

#### FAnimationCondition

| Deklaracja | Opis |
| --- | --- |
| `enum ETest { Greater, Less, Equal, NotEqual, On, Off }` |  |
| `std::string Variable` |  |
| `float Value = 0` |  |

#### FAnimationTransition

| Deklaracja | Opis |
| --- | --- |
| `uint32_t From = 0, To = 0` | From 0 is possible in every state. |
| `float Blend = .2f` | Seconds. |
| `std::vector<FAnimationCondition> Conditions` | All of them have to be true. |
| `bool AtEnd = false` | Also wait until the clip of the state is nearly over. |

#### FAnimationMachine

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `uint32_t Entry = 0` |  |
| `std::vector<FAnimationState> States` |  |
| `std::vector<FAnimationTransition> Transitions` | The first one that is possible wins. |
| `const FAnimationState* Find(uint32_t id) const` |  |
| `FAnimationState* Find(uint32_t id)` |  |

#### FAnimationGraph

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, Skeleton` | Assets. |
| `std::vector<FAnimationVariable> Variables` |  |
| `std::vector<FAnimationNode> Nodes` |  |
| `std::vector<FAnimationLink> Links` |  |
| `std::vector<FAnimationMachine> Machines` |  |
| `std::vector<FBlendSpace> Spaces` |  |
| `std::vector<FMontage> Montages` |  |
| `static FAnimationGraph Create(const std::string& skeleton = {})` | A graph with an output and a state machine. |
| `FAnimationNode* Find(uint32_t id)` |  |
| `const FAnimationNode* Find(uint32_t id) const` |  |
| `uint32_t Add(const std::string& type, glm::vec2 place)` |  |
| `bool Remove(uint32_t id)` |  |
| `std::string Connect(uint32_t from, uint32_t to, int input)` | Give the pose of a node to another one. Returns the reason when it is not possible, for example a circle. |
| `bool Disconnect(uint32_t to, int input)` |  |
| `const FAnimationLink* LinkTo(uint32_t id, int input) const` |  |
| `const FAnimationMachine* Machine(const std::string& name) const` |  |
| `const FBlendSpace* Space(const std::string& name) const` |  |
| `const FMontage* Montage(const std::string& name) const` |  |
| `std::vector<std::pair<uint32_t, std::string>> Problems(const FSkeleton* skeleton = nullptr) const` | Names that do not exist and nodes without a pose. The first number is the node, or 0. |
| `std::vector<std::string> Clips() const` | Clips that are used anywhere. |
| `FJson ToJson() const` |  |
| `static bool FromJson(const FJson& json, FAnimationGraph& graph)` |  |

#### FAnimationContext

What a player has to know about the world.

| Deklaracja | Opis |
| --- | --- |
| `FBoneTransform Object` | Place of the character. |
| `std::function<bool(glm::vec3 from, glm::vec3 to, glm::vec3& hit, glm::vec3& normal)> Ground` | Ground between two points of the world. Without it feet are not placed. |
| `int Depth = -1` | Bones further from the root are not animated, for distant characters. -1 has no limit. |

#### FAnimationPlayer

State of one animated character. It is used by one thread at a time, and different ones may run at the same time.

| Deklaracja | Opis |
| --- | --- |
| `void Setup(std::shared_ptr<const FSkeleton> skeleton, std::shared_ptr<const FAnimationGraph> graph, FClipLoader clips, FSkeletonLoader skeletons = {})` | *graph*: May be null. Then the player only shows the clip of Play and montages. |
| `const std::shared_ptr<const FSkeleton>& Skeleton() const` |  |
| `const std::shared_ptr<const FAnimationGraph>& Graph() const` |  |
| `void SetNumber(const std::string& name, float value)` |  |
| `void SetToggle(const std::string& name, bool value)` |  |
| `void SetTrigger(const std::string& name)` |  |
| `void SetPlace(const std::string& name, glm::vec3 world)` |  |
| `void ClearPlace(const std::string& name)` |  |
| `float GetNumber(const std::string& name) const` |  |
| `bool Play(const std::string& clip, bool loop = true, float speed = 1, float blend = .2f)` | One clip instead of the graph. An empty name goes back to the graph. |
| `bool PlayMontage(const std::string& name, float rate = 1, const std::string& section = {})` |  |
| `bool PlayMontage(const FMontage& montage, float rate = 1, const std::string& section = {})` | A montage that is not part of the graph. |
| `void StopMontage(const std::string& name = {}, float blend = -1)` |  |
| `bool JumpToSection(const std::string& montage, const std::string& section)` |  |
| `bool IsMontagePlaying(const std::string& name = {}) const` |  |
| `void SetBone(const std::string& name, const FBoneTransform& change, float amount = 1)` | Turn, move or scale a bone in addition to the animation. |
| `void ClearBone(const std::string& name)` |  |
| `void Seek(float seconds)` |  |
| `float Time() const` |  |
| `bool HasEnded() const` |  |
| `void Update(float seconds, const FAnimationContext& context = {})` |  |
| `const FPose& Local() const` |  |
| `const FPose& Object() const` |  |
| `void SetObject(const FPose& pose)` | Another place for every bone until the next update, for example from a ragdoll. |
| `const std::vector<std::pair<std::string, float>>& Curves() const` |  |
| `float Curve(const std::string& name) const` |  |
| `const std::vector<FFiredNotify>& Notifies() const` | Events since the last update. |
| `std::vector<FFiredNotify> TakeNotifies()` | The same, but every event is given away once. |
| `FBoneTransform TakeRootMotion()` |  |
| `std::vector<std::string> MontageNames() const` |  |
| `const FBoneTransform& RootMotion() const` | Movement of the root since the last update, relative to the object. |
| `std::string StateOf(const std::string& machine) const` | Name of the present state of a machine. |

**`Animation/AnimationAssets.hpp`**

#### FAnimationAssets

Loaded skeletons, clips and graphs. Files are only read on the main thread. Other threads get what is loaded already.

| Deklaracja | Opis |
| --- | --- |
| `static FAnimationAssets& Get()` |  |
| `std::shared_ptr<const FSkeleton> Skeleton(const std::string& name)` |  |
| `std::shared_ptr<const FAnimationClip> Clip(const std::string& name)` |  |
| `std::shared_ptr<const FAnimationGraph> Graph(const std::string& name)` |  |
| `void Preload(const FAnimationGraph& graph)` | Load everything a graph needs, so players on other threads find it. |
| `uint64_t Revision()` | Changes when files were changed. Players have to be set up again then. |
| `void Override(const std::string& name, std::shared_ptr<const FAnimationClip> clip)` | Show this version of a clip or graph instead of the file, for editors. Null shows the file again. |
| `void Override(const std::string& name, std::shared_ptr<const FAnimationGraph> graph)` |  |
| `static bool Save(const std::string& name, const FAnimationClip& clip)` |  |
| `static bool Save(const std::string& name, const FAnimationGraph& graph)` |  |
| `static bool Save(const std::string& name, const FSkeleton& skeleton)` |  |

**`Engine/Renderer/Skinning.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `void SkinVertices(const FSkinData& skin, const FSkinPose& pose, const std::vector<Vertex>& from, std::vector<Vertex>& to)` | The same calculation as the shader, for the processor. |
| `void SkinLevels(MeshLod* levels, uint32_t count, glm::vec3 low, glm::vec3 high)` | Simple levels of a straight arm look wrong as soon as it bends, so the levels of a skinned mesh begin later. |

#### FSkinVertex

Up to four bones that move a vertex. The weights add up to 65535.

| Deklaracja | Opis |
| --- | --- |
| `std::array<uint16_t, 4> Joints{}, Weights{}` |  |

#### FSkinData

What a skinned mesh has in addition to its triangles. Belongs to the vertices of Object::vertices.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FJoint> Joints` |  |
| `std::vector<FSkinVertex> Vertices` | Empty for a mesh that only has morph targets. |
| `std::vector<FMorph> Morphs` |  |
| `std::vector<float> Reach` | Largest distance between a bone and the vertices it moves, for the box around a pose. Set by Prepare. |
| `void Prepare(const std::vector<Vertex>& vertices)` |  |
| `bool IsValid(size_t vertices) const` |  |
| `int FindMorph(const std::string& name) const` |  |

#### FSkinData::FJoint

| Deklaracja | Opis |
| --- | --- |
| `std::string Bone` |  |
| `glm::mat4 ToBone{1}` |  |

#### FSkinData::FMorph

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `std::vector<uint32_t> Vertices` |  |
| `std::vector<glm::vec3> Position, Normal` |  |

#### FSkinMatrix

Three rows of a matrix, as the shader reads them.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec4 Rows[3]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}` |  |

#### FSkinPose

Pose of an object: one matrix per joint, one number per morph target, and the box around the result.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FSkinMatrix> Matrices` |  |
| `std::vector<float> Morphs` |  |
| `glm::vec3 Low{0}, High{0}` |  |

#### FSkinning

Buffers for the bones and the pass that moves the vertices. Owned by BppEngine.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FDraw> draws` |  |
| `void Add(VkDevice device, VkPhysicalDevice physical, FDraw draw, const std::shared_ptr<const BPP::Mesh::Cooked>& mesh, const std::vector<Vertex>& vertices)` | Weights for the vertices of the prepared mesh, which are in another order than those of the object. |
| `void Begin()` | The scene is built again. |
| `bool Upload(VkDevice device, VkPhysicalDevice physical)` |  |
| `void Record(VkCommandBuffer commands, FComputeContext& compute, VkBuffer vertices, uint32_t frame)` |  |
| `void Destroy(VkDevice device)` |  |
| `void Unload(FComputeContext& compute)` |  |
| `uint32_t NumMoved() const` |  |

#### FSkinning::FDraw

One object of the scene that has bones.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t object = 0, source = 0, target = 0, count = 0, weights = 0, morphs = UINT32_MAX` |  |
| `std::shared_ptr<const FSkinData> skin` |  |
| `FSkinPose pose` |  |
| `bool changed = true` |  |

### Materiały z nodów

**`Engine/Materials/MaterialGraph.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `const std::vector<FMaterialNodeType>& MaterialNodeTypes()` |  |
| `const FMaterialNodeType* FindMaterialNode(const std::string& name)` |  |
| `enum EMaterialBlend { Opaque, Holes, Translucent }` | How the result is mixed with what is behind it. |
| `using FMaterialFunctionLoader = std::function<bool(const std::string& name, FMaterialGraph& graph)>` | Reads the graph of a material function by the name of its asset. |
| `FMaterialProgram CompileMaterial(const FMaterialGraph& graph, const FMaterialFunctionLoader& load = {}, bool live = false)` | *live*: Every number becomes a hidden parameter, so an editor can change it without a new shader. |
| `FMaterialNodeType PinsOf(const FMaterialNode& node, const FMaterialFunctionLoader& load = {})` | Inputs and outputs of a node, which depend on the function for the node Function. |

#### FMaterialPin

An input or output of a node.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `int Width = 0` | Numbers it carries, 1 to 4. 0 takes the width of what is connected. |
| `glm::vec4 Default{0}` | Used without a connection. The node can store another value under the name. |

#### FMaterialSetting

Something of a node that is chosen and not connected.

| Deklaracja | Opis |
| --- | --- |
| `enum EKind { Number, Vector, Text, Code, Texture, Function, Choice, Toggle }` |  |
| `std::string Name, Label, Tooltip` |  |
| `EKind Kind = EKind::Number` |  |
| `glm::vec4 Default{0}` |  |
| `std::vector<std::string> Choices` |  |
| `int Parts = 1` |  |

#### FMaterialNodeType

| Deklaracja | Opis |
| --- | --- |
| `std::string Name, Category, Tooltip` |  |
| `std::vector<FMaterialPin> Inputs, Outputs` |  |
| `std::vector<FMaterialSetting> Settings` |  |

#### FMaterialNode

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Id = 0` |  |
| `std::string Type` |  |
| `glm::vec2 Place{0}` |  |
| `FJson Values = FJson::Object()` | Settings and values of inputs without a connection. |

#### FMaterialLink

| Deklaracja | Opis |
| --- | --- |
| `uint32_t From = 0` |  |
| `int Output = 0` |  |
| `uint32_t To = 0` |  |
| `int Input = 0` |  |

#### FMaterialGraph

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FMaterialNode> Nodes` |  |
| `std::vector<FMaterialLink> Links` |  |
| `EMaterialBlend Blend = EMaterialBlend::Opaque` |  |
| `bool TwoSided = false` |  |
| `bool IsFunction = false` | Has FunctionOutput nodes instead of the surface, and is used by other graphs. |
| `static FMaterialGraph Create(bool function = false)` | A graph with the node Surface, or an empty function. |
| `FMaterialNode* Find(uint32_t id)` |  |
| `const FMaterialNode* Find(uint32_t id) const` |  |
| `uint32_t Add(const std::string& type, glm::vec2 place)` | Returns the number of the new node, or 0 for an unknown type and for a second surface. |
| `bool Remove(uint32_t id)` |  |
| `std::string Connect(uint32_t from, int output, uint32_t to, int input)` | Connect two nodes. An input has one connection, so an older one is replaced. Returns the reason when it is not possible, for example a circle. |
| `bool Disconnect(uint32_t to, int input)` |  |
| `const FMaterialLink* LinkTo(uint32_t id, int input) const` |  |
| `bool Reaches(uint32_t from, uint32_t to) const` | The second node receives something from the first one, directly or through others. |
| `FJson ToJson() const` |  |
| `static bool FromJson(const FJson& json, FMaterialGraph& graph)` |  |

#### FMaterialParameter

A value that instances and games can change without a new shader.

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `enum EKind { Scalar, Vector, Texture }` |  |
| `glm::vec4 Default{0}` |  |
| `std::string Texture` | Name of the asset for Kind Texture. |
| `bool Numbers = false` | The texture contains no colors. |
| `bool Shown = true` | False for textures without a name of their own. |

#### FMaterialProblem

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Node = 0` |  |
| `std::string Text` |  |
| `bool Warning = false` |  |

#### FMaterialProgram

Result of a graph.

| Deklaracja | Opis |
| --- | --- |
| `std::string Code` | Statements that fill `o`. NAME stands for the name of the function. |
| `std::string Globals` | Functions of nodes with own code. |
| `std::vector<FMaterialParameter> Parameters` | Every one uses one place in the parameter block, in this order. |
| `std::vector<FMaterialProblem> Problems` |  |
| `std::vector<std::string> Functions` | Assets of the functions that were used. |
| `bool IsValid() const` |  |

**`Engine/Materials/MaterialLibrary.hpp`**

#### FMaterialLibrary

All materials made of nodes that are in use. Their functions become a part of the surface shader, and the values of their parameters lie in one buffer. BppEngine compiles the shader in the background when a function changes. A material whose code has an error is shown in pink, and all others go on.

| Deklaracja | Opis |
| --- | --- |
| `static FMaterialLibrary& Get()` |  |
| `uint32_t Graph(const std::string& name, const FMaterialProgram& program)` | Number for a graph. Graphs with the same result share it. 0 when the graph has a problem. |
| `uint32_t Preview(const FMaterialProgram& program)` | The one graph that an editor shows. Every call replaces it, and other numbers need no new shader. Returns its number, also while the program has a problem. |
| `bool IsAnimated() const` | The shown code contains a clock, so pictures change without input. |
| `uint32_t Parameters(uint32_t graph, const FJson& values, uint64_t owner = 0)` | Place of parameter values. Equal ones share it. *values*: Own values by name: a number, a list of numbers or the name of a texture. Others keep their default. *owner*: With a number only this one uses the place, and later calls change it without a new one. |
| `void Release(uint64_t owner)` | The owner needs its place no longer. |
| `const std::vector<FMaterialParameter>* ParametersOf(uint32_t graph) const` |  |
| `std::string NameOf(uint32_t graph) const` |  |
| `uint64_t CodeRevision() const` | Changes with every new function. |
| `std::string Code(const std::vector<uint32_t>& broken = {}, uint32_t only = 0) const` | Functions for shader.frag. Those in the list are replaced by a pink color. |
| `const std::vector<glm::vec4>& Values() const` |  |
| `uint64_t ValueRevision() const` |  |
| `std::vector<uint32_t> Textures() const` | Textures of all materials, so the streamer can keep them sharp. |
| `uint32_t NumGraphs() const` |  |
| `std::string Error(uint32_t graph) const` | Message of the shader compiler for a graph, or empty. |
| `void SetError(uint32_t graph, const std::string& text)` |  |
| `uint64_t ErrorRevision() const` |  |
| `static uint32_t MaxValues = 16384` |  |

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
| `std::function<bool(FDragDropOperation&)> DragPayload` | Fills in what the button carries when it is dragged, for example the name of a file. Without it a button cannot be dragged. |
| `bool OnDragDetected(FDragDropOperation& operation)` |  |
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
| `UserWidget* Owner=nullptr` | Page whose layout contains this widget as an instance of another class. Null for pages on their own. |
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
| `void NativePreConstruct()` | Instances inside of another page: after the values chosen in HudEditor were applied to them. |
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

#### TBppJson

Colors as properties: red, green, blue and opacity.

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const BPP::FLinearColor& c)` |  |
| `static bool From(const FJson& json, BPP::FLinearColor& c)` |  |
| `static const BppTypeNode& Node()` |  |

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
| `std::vector<std::string> RowButtons` | Small buttons at the end of each row: names of icons with '\|' between them. |
| `std::function<void(int32_t row, int32_t button)> OnRowButton` |  |
| `std::function<void(int32_t row)> OnContext` | Right button on a row, which is selected before. |
| `bool bDropOnRows = false` | Dragged rows are dropped on others instead of between them. |
| `int32_t ButtonAt(const FPointerEvent& event, int32_t row) const` |  |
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
| `bool OnDrop(const FDragDropOperation& operation, const FPointerEvent& event)` | One of several selected rows was pressed. Without a drag only it stays selected. |

#### ListView

`class ListView : public ItemsView`

| Deklaracja | Opis |
| --- | --- |
| `std::vector<std::string> Items{"First item", "Second item", "Third item"}` |  |
| `int32_t RowCount() const` |  |
| `std::vector<int32_t> Depths` | Levels of indentation chosen by the program. Rows without an entry are not indented. |
| `std::vector<int32_t> Expansions` | 1 for open rows, 0 for closed ones, -1 without an arrow. |
| `std::function<void(int32_t row)> OnToggle` |  |
| `std::function<bool(int32_t from, int32_t to)> OnMoved` | Rows were dropped on another one. The number of rows means the free space below. |
| `int32_t RowExpansion(int32_t row) const` |  |
| `void ToggleRow(int32_t row)` |  |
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
| `bool ForTools = false` | The program uses it for its own lists. HudEditor does not offer it, but shows it where it is used already. |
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
| `void SetTextScale(float scale)` | Texts are measured with letters of this size, so a smaller or larger interface fits exactly. |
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
| `std::function<void(const FDragDropOperation&, FVector2D)> OnDropOutside` | Something was dropped where no widget takes it, for example into the 3D view. |
| `void SetInputLayer(int32_t lowest = INT32_MIN)` | Only layers with at least this Z order react. A modal window passes its own order. |
| `void SetFocus(Widget* widget, bool fromKeyboard = false)` |  |
| `void ClearFocus()` |  |
| `bool FocusNext(bool backwards)` |  |
| `Widget* GetFocused() const` |  |
| `Widget* GetHovered() const` |  |
| `Widget* GetCaptured() const` |  |
| `bool IsInside(const Widget* widget, const Widget* page) const` | True for the page itself and everything inside of it, also in pages that it contains. |
| `bool IsDragging() const` |  |
| `bool WantsKeyboard() const` | True while keys must not reach game or editor shortcuts. |
| `bool HasOpenPopup() const` |  |
| `void CloseAllPopups()` |  |
| `Widget* WidgetAt(FVector2D position) const` | Widget below the position that reacts to the mouse, or null. |
| `FRect GeometryOf(const Widget* widget) const` | Painted rectangle of a widget in units of the interface, see SetInterfaceScale. Empty when it was not painted last time. |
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
| `float pixelScale = 1.0f` | Everything drawn now is enlarged by this factor afterwards. Lines, texts and icons are aligned to the pixels of the result. |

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

**`Core/Object.hpp`**

#### FObjectHandle

Place of an object in the global list. The generation changes when the place is used again.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Index = UINT32_MAX, Generation = 0` |  |
| `operator bool() const` |  |

#### UObject

| Deklaracja | Opis |
| --- | --- |
| `UObject(const UObject& other)` | A copy is an object of its own. |
| `UObject& operator=(const UObject& other)` |  |
| `const BppClass* Class = nullptr` | Set by generated code: reflected class and the most derived object pointer. |
| `void* Self = nullptr` |  |
| `bool IsA(const std::string& ClassName) const` | True for the class itself and everything that derives from it. |
| `FObjectHandle GetHandle() const` |  |
| `const FUuid& GetUuid() const` | Unique number, made when it is asked for the first time. |
| `void SetUuid(const FUuid& Id)` |  |
| `static UObject* New(const std::string& ClassName)` | New object of a reflected class that derives from UObject. Null for abstract and unknown classes. The caller owns it. |
| `static UObject* Find(FObjectHandle Handle)` | The object of a handle, or null when it does not exist any more. Safe on every thread. |
| `static size_t Count()` | Number of objects that exist now. A number that grows all the time shows a leak. |

#### TWeakObjectPtr

Pointer that becomes null by itself when the object is destroyed.

| Deklaracja | Opis |
| --- | --- |
| `T* Get() const` |  |
| `bool IsValid() const` |  |
| `void Reset()` |  |
| `operator bool() const` |  |
| `T* operator->() const` |  |

**`Core/Types.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EBppKind { None, Bool, Int, Float, String, Object, Struct, Array, Set, Map, Vector, Rotator, Color, Transform, Asset, Actor }` |  |
| `template<class T> struct TBppJson<T, std::enable_if_t<(std::is_integral_v<T> && !std::is_same_v<T, bool>) \|\| std::is_enum_v<T>>>` |  |
| `void MergeJson(FJson& base, const FJson& changes)` | Take over the members that differ. A null removes a member. Arrays are replaced as a whole. |
| `FJson DiffJson(const FJson& from, const FJson& to)` | What MergeJson needs to turn one value into the other. Null when they are equal. |
| `bool EqualJson(const FJson& a, const FJson& b)` |  |

#### BppTypeNode

Description of a type for editors and tools. Lives as long as the program.

| Deklaracja | Opis |
| --- | --- |
| `EBppKind Kind = EBppKind::None` |  |
| `std::string Name` | Enum, struct, class of an actor or type of an asset. |
| `const BppTypeNode *Key = nullptr, *Value = nullptr` | Parts of collections. |

#### TBppJson

How a type is written and read. Specialise it for a value type of your own with To, From and Node.

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const T& value)` |  |
| `static bool From(const FJson& json, T& value)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(bool value)` |  |
| `static bool From(const FJson& json, bool& value)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(T value)` |  |
| `static bool From(const FJson& json, T& value)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const std::string& value)` |  |
| `static bool From(const FJson& json, std::string& value)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

Objects exist only while the game runs, so they are never written. Use TActorRef or TAssetRef for things that have a name.

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(T*)` |  |
| `static bool From(const FJson&, T*&)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const std::vector<T, A>& list)` |  |
| `static bool From(const FJson& json, std::vector<T, A>& list)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const std::set<T, C, A>& list)` |  |
| `static bool From(const FJson& json, std::set<T, C, A>& list)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

A list of pairs, so that every type may be a key.

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const std::map<K, T, C, A>& map)` |  |
| `static bool From(const FJson& json, std::map<K, T, C, A>& map)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const FUuid& value)` |  |
| `static bool From(const FJson& json, FUuid& value)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppType

Every class type travels through BppValue as JSON text. Names of assets and actors, tags and numbers stay plain text.

| Deklaracja | Opis |
| --- | --- |
| `static EBppType Type = EBppType::String` |  |
| `static bool Plain()` |  |
| `static T Get(const BppValue& v)` |  |
| `static BppValue Make(const T& v)` |  |

**`Core/Uuid.hpp`**

#### FUuid

Number that is unique everywhere. Files and objects keep it when their name or place changes.

| Deklaracja | Opis |
| --- | --- |
| `uint64_t High = 0, Low = 0` |  |
| `static FUuid New()` | A new random number (version 4). |
| `static FUuid FromName(const std::string& Name)` | Always the same number for the same text, for things that had no number yet (version 8). |
| `static FUuid Parse(const std::string& Text)` | Read "6ba7b810-9dad-41d1-80b4-00c04fd430c8". Invalid text gives an invalid number. |
| `std::string ToString() const` |  |
| `bool IsValid() const` |  |

#### std

`struct std : :hash<FUuid>`

| Deklaracja | Opis |
| --- | --- |
| `size_t operator()(const FUuid& id) const noexcept` |  |

**`Core/GameplayTags.hpp`**

#### FGameplayTag

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `bool IsValid() const` |  |
| `bool Matches(const FGameplayTag& Parent) const` | The same tag, or one below it: Enemy.Boss matches Enemy, but Enemy does not match Enemy.Boss. |
| `FGameplayTag GetParent() const` | Enemy for Enemy.Boss. Empty at the top. |

#### FGameplayTagContainer

| Deklaracja | Opis |
| --- | --- |
| `bool Add(const FGameplayTag& Tag)` | False when it is not valid or already there. |
| `bool Remove(const FGameplayTag& Tag)` |  |
| `void Reset()` |  |
| `bool HasTag(const FGameplayTag& Tag) const` |  |
| `bool HasTagExact(const FGameplayTag& Tag) const` |  |
| `bool HasAny(const FGameplayTagContainer& Other) const` |  |
| `bool HasAll(const FGameplayTagContainer& Other) const` | True for an empty list as well. |
| `size_t Num() const` |  |
| `bool IsEmpty() const` |  |
| `const std::vector<FGameplayTag>& GetTags() const` |  |

#### FGameplayTagQuery

| Deklaracja | Opis |
| --- | --- |
| `FGameplayTagContainer All, Any, None` |  |
| `bool Matches(const FGameplayTagContainer& Tags) const` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const FGameplayTag& value)` |  |
| `static bool From(const FJson& json, FGameplayTag& value)` |  |
| `static const BppTypeNode& Node()` |  |

#### TBppJson

| Deklaracja | Opis |
| --- | --- |
| `static FJson To(const FGameplayTagContainer& value)` |  |
| `static bool From(const FJson& json, FGameplayTagContainer& value)` |  |
| `static const BppTypeNode& Node()` |  |

**`Core/MessageBus.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `FMessageBus& GlobalMessages()` | Messages between the engine, the editor and games. They live as long as the program. Queued ones are sent once per frame. |

#### FSubscription

Keeps a function connected. Copies share the connection, and the last one ends it.

| Deklaracja | Opis |
| --- | --- |
| `void Reset()` |  |
| `bool IsActive() const` |  |

#### FMessageBus

| Deklaracja | Opis |
| --- | --- |
| `template<class T, class F> FSubscription Subscribe(F&& function, int order = 0)` | Call a function for every message of a type. Lower orders come first. |
| `template<class T> size_t Publish(const T& message)` | Call all functions now. Returns their number. Functions may subscribe, publish and end subscriptions. |
| `template<class T> void Queue(T message)` | Send it in the next Flush. The only function that other threads may call. |
| `void Flush()` | Send everything that waits. Messages that are queued meanwhile wait for the next time. |
| `void Clear()` |  |

**`Core/Reflection.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `FJson SaveProperties(const BppClass& Class, const void* Instance, const void* Defaults = nullptr)` | All properties of an object as JSON, or only those that differ from another object of the class. |
| `void LoadProperties(const BppClass& Class, void* Instance, const FJson& Data)` | Give the properties that a JSON object names their values. Unknown names are ignored. |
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
| `const BppTypeNode* Node = nullptr` | Full description of the type. Lists, maps and structs have parts. |
| `FJson (*JsonGetter)(const void* Instance) = nullptr` |  |
| `bool (*JsonSetter)(void* Instance, const FJson& Value) = nullptr` |  |
| `bool IsCompound() const` | Lists, maps, structs, vectors and other types that BppValue carries as JSON text. |
| `FJson ToJson(const void* Instance) const` |  |
| `bool FromJson(void* Instance, const FJson& Value) const` | Like Set, with the limits of the marker. |
| `BppValue Get(const void* Instance) const` |  |
| `bool Set(void* Instance, const BppValue& Value) const` | Applies the Min and Max limits declared in the marker. |

#### BppStructInfo

Reflected struct (Unreal UScriptStruct).

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `const std::type_info* NativeType = nullptr` |  |
| `std::vector<BppProperty> Properties` |  |
| `BppMeta Meta` |  |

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
| `UObject* (*CreateObject)() = nullptr` | New object of any class deriving from UObject with Class and Self set. See UObject::New. |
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
| `void RegisterStruct(BppStructInfo* Info)` | A struct with the same name is replaced, for example by a new build of the scripts. |
| `const BppStructInfo* FindStruct(const std::string& StructName) const` |  |
| `const BppStructInfo* FindStruct(const std::type_info& Type) const` |  |
| `std::vector<std::string> ChildrenOf(const std::string& BaseName) const` | Names of all classes that derive from another one and can be created, sorted. |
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

| Deklaracja | Opis |
| --- | --- |
| `enum ETaskPriority { High, Normal, Low }` | High: somebody waits for it in this frame. Low: nobody does, for example for copies and caches. |

#### FTask

Work that may be waited for. Copies refer to the same task.

| Deklaracja | Opis |
| --- | --- |
| `bool IsValid() const` |  |
| `bool IsDone() const` |  |
| `void Wait() const` | Wait for the task and run other tasks meanwhile. Rethrows an exception of the task. |
| `bool Cancel() const` | Give the work up when it has not started yet. Dependants do not run then. False when it is too late. |
| `bool IsCancelled() const` |  |

#### FTaskCancelled

`struct FTaskCancelled : std::runtime_error`

What waiting for a cancelled task throws.

#### TTask

A task with a result.

| Deklaracja | Opis |
| --- | --- |
| `bool IsValid() const` |  |
| `bool IsReady() const` |  |
| `const T& Get() const` | Wait for the result. It stays inside, so every copy can read it. Rethrows an exception of the task. |
| `T Take()` | Wait and move the result out. The others find an empty value. |
| `bool Cancel() const` |  |
| `operator FTask() const` | For the list of prerequisites of another task. |

#### FTaskGraph

Background tasks with dependencies.

| Deklaracja | Opis |
| --- | --- |
| `static FTask Run(const char* name, std::function<void()> work, std::initializer_list<FTask> after = {})` |  |
| `static FTask Run(const char* name, std::function<void()> work, const std::vector<FTask>& after, ETaskPriority priority = ETaskPriority::Normal)` |  |
| `template<class T, class F> static TTask<T> Async(const char* name, F&& work, const std::vector<FTask>& after = {}, ETaskPriority priority = ETaskPriority::Normal)` | Calculate a value in the background. |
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

#### FStackAllocator

Memory in the order of a stack: what was taken last is given back first. It never grows.

| Deklaracja | Opis |
| --- | --- |
| `void* Allocate(size_t bytes, size_t alignment = alignof(std::max_align_t))` | Null when it is full. |
| `template<class T> T* NewArray(size_t count)` |  |
| `size_t Used() const` |  |
| `size_t Capacity() const` |  |
| `size_t Peak() const` | Most bytes that were in use at once. Helps to choose the size. |

#### FStackAllocator::Scope

| Deklaracja | Opis |
| --- | --- |
| `Scope(FStackAllocator& stack)` |  |

#### TFrameAllocator

Memory of the last frames. What was made in a frame stays readable for Frames - 1 more, for example for the graphics card.

| Deklaracja | Opis |
| --- | --- |
| `FArena& Get()` | Arena of the present frame. |
| `FArena& Before(size_t frames)` | Arena of an earlier frame, 1 is the last one. |
| `void Next()` | Start a frame and forget the oldest one. |

#### TReusePool

Keeps objects that are expensive to make and gives them out again.

| Deklaracja | Opis |
| --- | --- |
| `std::shared_ptr<T> Take()` |  |
| `size_t NumFree() const` |  |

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

**`Core/Systems/Serialization.hpp`**

#### FBinaryWriter

| Deklaracja | Opis |
| --- | --- |
| `void Bytes(const void* data, size_t size)` |  |
| `void Count(uint64_t value)` | Small numbers need one byte. |
| `template<class T> std::enable_if_t<std::is_arithmetic_v<T> \|\| std::is_enum_v<T>, FBinaryWriter&> operator<<(T value)` |  |
| `FBinaryWriter& operator<<(const std::string& text)` |  |
| `FBinaryWriter& operator<<(const char* text)` |  |
| `template<class T> FBinaryWriter& operator<<(const std::vector<T>& list)` |  |
| `template<class K, class T> FBinaryWriter& operator<<(const std::map<K, T>& map)` |  |
| `FBinaryWriter& operator<<(const FJson& json)` |  |
| `void Begin(const std::string& name, uint32_t version)` | Start a section. Sections may contain others. |
| `void End()` |  |
| `const std::string& Text() const` |  |
| `std::string Take()` |  |

#### FBinaryReader

| Deklaracja | Opis |
| --- | --- |
| `FBinaryReader(const std::string& text)` | The text has to live as long as the reader. |
| `bool IsValid() const` | False as soon as something was missing or impossible. Everything that is read after that is zero. |
| `bool AtEnd() const` |  |
| `size_t Left() const` |  |
| `void Fail()` |  |
| `bool Bytes(void* data, size_t size)` |  |
| `uint64_t Count()` |  |
| `template<class T> std::enable_if_t<std::is_arithmetic_v<T> \|\| std::is_enum_v<T>, FBinaryReader&> operator>>(T& value)` |  |
| `FBinaryReader& operator>>(std::string& text)` |  |
| `template<class T> FBinaryReader& operator>>(std::vector<T>& list)` |  |
| `template<class K, class T> FBinaryReader& operator>>(std::map<K, T>& map)` |  |
| `FBinaryReader& operator>>(FJson& json)` |  |
| `uint32_t Begin(const std::string& name)` | Enter a section. Returns its version, or 0 when the next one has another name. Nothing is skipped then. |
| `void End()` | Leave the section. What a newer program wrote at its end is skipped. |
| `std::string Next()` | Name of the next section, or empty. |
| `void Skip()` | Jump over the next section. |

#### FMigrations

Steps that bring old data to the present version.

| Deklaracja | Opis |
| --- | --- |
| `FMigrations& Add(int from, std::function<void(FJson&)> step)` | From this version to the next one. |
| `bool Run(FJson& data, int to) const` | False for data of a newer version. Steps that are missing change nothing. |

**`Core/Systems/VirtualFiles.hpp`**

#### FPackFile

Many files in one, with a checksum for each. The extension is .bpppak.

| Deklaracja | Opis |
| --- | --- |
| `static std::string Create(const std::string& File, const std::string& Folder)` | Write all files of a folder. Returns the reason when it fails. |
| `static std::string Create(const std::string& File, const std::map<std::string, std::string>& Files)` |  |
| `bool Open(const std::string& File, std::string* Error = nullptr)` |  |
| `const std::vector<FEntry>& Entries() const` |  |
| `const FEntry* Find(const std::string& Name) const` |  |
| `bool Read(const std::string& Name, std::string& Data) const` | False when the entry is missing or damaged. Several threads may read at the same time. In the order of their names. |

#### FPackFile::FEntry

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` |  |
| `uint64_t Offset = 0, Size = 0, Stored = 0, Hash = 0` |  |

#### FVirtualFiles

| Deklaracja | Opis |
| --- | --- |
| `static FVirtualFiles& Get()` |  |
| `void Mount(const std::string& Point, const std::string& Folder, int Priority = 0)` | A folder appears under a name like "/Mods". Several folders may share a name. |
| `bool MountPack(const std::string& Point, const std::string& File, int Priority = 0, std::string* Error = nullptr)` |  |
| `void MountMemory(const std::string& Point, std::map<std::string, std::string> Files, int Priority = 0)` | Files that only exist in memory, for tests and generated data. |
| `void Unmount(const std::string& Point, const std::string& Source = {})` |  |
| `bool Exists(const std::string& Name) const` |  |
| `bool Read(const std::string& Name, std::string& Data) const` |  |
| `TTask<std::string> ReadAsync(const std::string& Name, ETaskPriority Priority = ETaskPriority::Normal) const` | Read in a background thread. Empty data when the file is missing. |
| `bool Write(const std::string& Name, const std::string& Data)` | Write through a temporary file, so a crash leaves the old content. Only folders can be written. |
| `FTask WriteAsync(const std::string& Name, std::string Data)` |  |
| `std::vector<std::string> List(const std::string& Point) const` | Names of all files below a name, without doubles. |
| `std::string RealPath(const std::string& Name) const` | Path in Windows, or empty for files in packs and in memory. |

**`Core/Systems/Config.hpp`**

#### FConfig

| Deklaracja | Opis |
| --- | --- |
| `enum ELayer { Engine, Project, Player }` |  |
| `static FConfig& File(const std::string& Name)` | The settings with this name. They are read once. |
| `static void Forget()` | Forget all files, for example when another project opens. |
| `const FJson& Find(const std::string& Path) const` | Value of the last layer that has it. The path of a value uses '/'. |
| `template<class T> T Get(const std::string& Path, T Default) const` |  |
| `std::string Get(const std::string& Path, const char* Default) const` |  |
| `template<class T> void Set(const std::string& Path, const T& Value, ELayer Layer = ELayer::Player)` |  |
| `void Set(const std::string& Path, const char* Value, ELayer Layer = ELayer::Player)` |  |
| `void SetJson(const std::string& Path, FJson Value, ELayer Layer = ELayer::Player)` |  |
| `void Reset(const std::string& Path, ELayer Layer = ELayer::Player)` | Return to the value of the layers below. |
| `bool Save()` | Write the changed layers. |
| `void Reload()` | Read the files again. Values that were set and not saved are lost. |
| `std::function<void(const std::string&)> OnChanged` | Called with the path after a value was set or reset. An empty path means everything. |

**`Core/ProjectBackup.hpp`**

#### FProjectCopy

| Deklaracja | Opis |
| --- | --- |
| `std::string Name` | "2027-01-01 12-30-05", also the order of the list. |
| `std::string Reason` |  |
| `size_t Files = 0` |  |
| `uint64_t Bytes = 0` | Of all files, not of the room that is needed. |

#### FProjectBackup

| Deklaracja | Opis |
| --- | --- |
| `FProjectBackup(std::string Folder)` | *Folder*: Of the project, for example FProject::Get().Folder(). |
| `std::string Make(const std::string& Reason, size_t Keep = 20)` | Copy everything that is new. Takes a moment for large projects, so call it in a background task. Returns the reason when it fails. |
| `std::vector<FProjectCopy> List() const` | The newest copy first. |
| `std::vector<std::string> Compare(const std::string& Name) const` | Files that differ from a copy, with '+' for new, '-' for missing and '*' for changed ones in front. |
| `std::string Restore(const std::string& Name)` | Make the project what it was. Files that are replaced or did not exist then go to Intermediate/Trash, nothing is deleted. Every stored file is checked before the first one is written. Returns the reason when it fails. |

**`Runtime/CrashReport.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `void InstallCrashReport(const std::string& program)` | From now on a crash leaves two files in the Saved folder of the project: a text with the reason and the names of the functions that were running, and a .dmp for a debugger. |
| `std::string WriteCrashReport(const std::string& reason, EXCEPTION_POINTERS* exception = nullptr)` | The same text for an error that the program has noticed itself. Returns its path, or nothing. |
| `bool RestartProgram()` | Start this program again with the same arguments. False when it was restarted less than a minute ago, so it never repeats forever. |
| `std::string DescribeAddress(const void* address)` | "Engine.dll+0x1234 BppEngine::beginFrame(...)". The name needs the symbols that the compiler leaves in the file. |
| `std::vector<std::string> DescribeStack(HANDLE thread = nullptr)` | Functions of a thread, the innermost first. Another thread is stopped for a moment. |

#### FScriptWatch

Notices scripts that never come back. C++ cannot be stopped from outside, so the person decides: wait, or end the program. A report with the running function is written in both cases.

| Deklaracja | Opis |
| --- | --- |
| `FScriptWatch()` | *main*: Thread that runs the scripts, usually the calling one. |

**`Engine/Renderer/VulkanErrors.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `std::string DescribeVulkan(VkResult result)` | "VK_ERROR_DEVICE_LOST: the graphics card stopped working ..." |
| `void CheckVulkan(VkResult result, const char* what)` | Throws FDeviceLost or std::runtime_error with a readable text, except for VK_SUCCESS and other good results. |

#### FDeviceLost

`struct FDeviceLost : std::runtime_error`

The driver or the graphics card has stopped. Nothing of the device can be used any more, so the program starts again.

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
| `bool Has(const std::string& key) const` | True when a member with this name exists, also with the value null. |
| `bool Remove(const std::string& key)` |  |
| `void SetAt(size_t index, FJson value)` |  |
| `void RemoveAt(size_t index)` |  |
| `FJson& Edit(const std::string& key)` | The member with this name for changing it. It is added when it is missing. |
| `void Set(const std::string& key, FJson value)` |  |
| `std::string ToString(int indent = 2) const` |  |
| `static bool Parse(const std::string& source, FJson& out, std::string* error = nullptr)` |  |
| `static bool Load(const std::string& path, FJson& out, std::string* error = nullptr)` |  |
| `bool Save(const std::string& path) const` | The old file stays complete until the new one is written, so a crash never leaves half a file. |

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
| `glm::mat4 camera{1.f}, previousCamera{1.f}` |  |
| `glm::vec4 screen{1.f}, history{0.f}, screenEffects{0.f}, clusterInfo{.1f, 100.f, 0.f, 0.f}, skyLight{0.f}, volumetric{0.f}` |  |
| `glm::vec4 probePlace[MaxProbes]{}, probeSize[MaxProbes]{}` |  |
| `glm::vec4 clock{0.f}` |  |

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
| `uint32_t firstExtra = 0` | Objects before the extras. |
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
| `void setPreviewPose(const FSkinPose& pose)` | Move the bones of the small picture. |
| `bool isCompilingMaterials() const` | True while changed materials are compiled. The old ones stay visible until then. |
| `std::vector<FSceneLight> lamps` | Lamps of the scene, at most MaxSceneLights. When it is empty, the eight lamps of UniformBufferObject are used. |
| `std::vector<FSceneProbe> probes` | At most MaxProbes. New and changed ones take a picture of their surroundings, one per frame. |
| `FPostProcess post` | Look of the picture, see PostSettings.hpp. The console decides whether an effect is allowed at all. |
| `uint32_t skyPicture = UINT32_MAX` | Picture of the surroundings instead of the painted sky, or UINT32_MAX. |
| `float skyTurn = 0` | Of the picture in degrees. |
| `float frameSeconds = 1 / 60.f` |  |
| `void CutCamera()` | The camera jumped, so pictures of the last frame are of no use. |
| `void RefreshProbes()` | Take the pictures of all probes again. |
| `size_t NumProbesWaiting() const` |  |
| `FComputeContext compute` |  |
| `FPostProcessor effects` |  |
| `FSurroundings surroundings` |  |
| `FLampAtlas lampAtlas` |  |
| `static void ApplyQuality(int level)` | Set all console variables of the picture for a slow (0) to a very fast card (3). Works at any time, also in games. |
| `static int CurrentQuality()` | The level whose values are set at the moment, or -1. |
| `std::vector<std::string> describeDevice() const` | Card, driver, memory and what the renderer uses of them, one line each. |
| `struct { bool memoryBudget = false, independentBlend = false, storageFormats = false, cubeArrays = false, wireframe = false; } features` | Extensions that were found and switched on. |
| `std::pair<uint64_t, uint64_t> memoryUse() const` | Graphics memory in bytes: used by this program and what the system allows. Both are 0 when the driver does not tell. |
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
| `uint32_t loadCachedTextureFromGPU(const std::string& filepath, bool numbers = false)` | Loads a BC7 texture and returns its ID, or UINT32_MAX on failure. Larger levels follow when they are visible. A file is loaded once. |
| `void unloadTextureFromGPU(uint32_t textureID)` | Releases a texture while preserving the IDs of other textures. |
| `uint32_t uploadFontTexture(const void* pixelData, uint32_t width, uint32_t height, uint32_t existingTextureID)` | Uploads or replaces an R8 font texture and returns its texture ID. |
| `void updateObjects(const std::vector<Object>& objects)` | Uploads object records and their indirect draw commands. |
| `void rebuildScene(std::vector<Object>& objects, const BPP::HudDraw& hud)` |  |
| `std::vector<Object> extras` | Drawn behind the objects of the scene, for example the parts of a landscape and its plants. They use shared meshes, so they are small. Call rebuildScene after the list was changed, or updateExtras when only places and materials are different. |
| `void updateExtras()` |  |
| `bool setPose(uint32_t object, const FSkinPose& pose)` | Move the bones and morph targets of an object with Object::skin. Call it after rebuildScene and when the pose changes. False if it has none. |
| `FSkinning skinning` |  |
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
| `std::shared_ptr<BPP::Mesh::FPackedIndices> packed` |  |
| `uint32_t words = 0` |  |

#### BppEngine::FAssetPreview

One object in a small picture of its own, for editors of materials and other assets. It is not part of the scene.

| Deklaracja | Opis |
| --- | --- |
| `bool active = false, failed = false` |  |
| `const void* owner = nullptr` | Editor that shows it. Only one can. |
| `Object object` | Call rebuildScene after its triangles changed. |
| `float yaw = .6f, pitch = .3f, distance = 2.2f` |  |
| `glm::vec3 target{0}` |  |
| `glm::vec3 background{.035f, .04f, .05f}` |  |
| `uint32_t texture = UINT32_MAX` | Index for widgets. The picture has Size pixels per side. |
| `static uint32_t Size = 320` |  |
| `FSkinPose pose` | For an object with bones, see setPreviewPose. |
| `glm::vec3 Eye() const` |  |
| `glm::mat4 Matrix() const` | From the object to the picture, where -1 to 1 is the visible part and Y goes down. |

**`Engine/Objects/Objects.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `extern uint32_t worldVertexCount` | Number of world-geometry vertices uploaded to the GPU. |
| `extern uint32_t worldIndexCount` | Number of world-geometry indices uploaded to the GPU. |
| `extern uint32_t hudIndexCount` | Number of HUD indices uploaded to the GPU. |
| `struct alignas(16) ObjectData` | Per-object data consumed by the GPU. |
| `enum EMaterialFlags { MaterialNoShadow = 1, MaterialReceivesNoShadow = 2, MaterialTwoSided = 4, MaterialMasked = 8, MaterialFlipGreen = 16, MaterialTranslucent = 32, MaterialInstanced = 64 }` |  |
| `enum EMaterialMap { Normal, Metallic, Roughness, Occlusion, Height, Emissive, Opacity, Count }` | Pictures that describe a surface beside its color. |
| `size_t MaterialMapCount = size_t(EMaterialMap::Count)` |  |
| `uint16_t NoMaterialMap = 0xFFFF` |  |
| `struct alignas(16) ObjectMaterial` | Look of a surface. The default shows the texture without a highlight. |
| `enum BufforErorSuces { BUFFOR_SUCES_PASS = 0, BUFFOR_MEMORY_PROPERTIS_ERROR = UINT32_MAX, BUFFOR_MEMORY_ALLOCATE_ERROR = 10, BUFFOR_CREATE_ERROR = 2 }` | Result codes returned by GPU buffer creation helpers. |
| `std::shared_ptr<const FSharedMesh> MakeSharedMesh(std::vector<Vertex> vertices, std::vector<uint32_t> indices)` |  |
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
| `bool wideIndices = false` | Some mesh needs 32 bit indices. It has draw commands of its own, because one draw reads one kind of indices. |
| `bool special = false, masked = false` | Some material has holes or a visible back, and some has holes. |
| `bool maps = false, graphs = false` | Some material has maps or varnish, and some is made of nodes. |
| `static uint32_t Groups = 10` | Draw commands per object: solid, appeared, translucent, special solid, special appeared, and the same for 32 bit indices. |
| `uint32_t Kinds() const` | What the culling passes have to look at besides the first three groups. |
| `std::vector<ObjectData> previous` | Object data of the last frame, for the movement of every pixel. |
| `VkDeviceSize previousOffset = 0` |  |
| `VkBuffer drawBuffer = VK_NULL_HANDLE` | Written by the GPU: the draw commands of all groups, then one state value per object. See compute.comp. |
| `VkDeviceMemory drawMemory = VK_NULL_HANDLE` |  |
| `VkDeviceSize drawCapacity = 0, stateOffset = 0` |  |
| `bool stateChanged = false` | The state belongs to other objects and has to be cleared. |
| `VkBuffer statsBuffer = VK_NULL_HANDLE` | Counters of the culling pass, one block of StatsStride bytes per frame. |
| `VkDeviceMemory statsMemory = VK_NULL_HANDLE` |  |
| `VkDeviceSize statsCapacity = 0` |  |
| `void* statsMap = nullptr` |  |
| `static VkDeviceSize StatsStride = 256` |  |
| `std::vector<FPlace> places` |  |
| `std::vector<std::pair<uint32_t, uint32_t>> groups` | First record and number of the instances of every object, 0 for ordinary ones. |
| `void MarkInstances(size_t i)` | An object with instances tells the shaders where they are instead of its rotation. |
| `std::vector<float> textureDensity` | Texture repeats per local unit of every object. |
| `uint64_t fullTriangles = 0` |  |
| `std::array<void*, FrameSlots> hudVertices{}, hudIndices{}` | Interface buffers use the slots 1 to FrameSlots of vertexBuffers and indexBuffers. |
| `void reserveStaging(VkDevice device,VkPhysicalDevice physical,VkDeviceSize bytes)` | Reserve coherent upload storage on the render thread. |
| `std::array<VkDeviceSize, FrameSlots> hudVertexCapacity{}, hudIndexCapacity{}` |  |
| `void Flush(VkDevice device, VkPhysicalDevice physical, uint32_t frame, bool movement = false)` | Copy waiting changes to a frame. The GPU must have finished with it. |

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

#### FSharedMesh

Triangles that many objects show. They are stored and prepared once.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint32_t> indices` |  |
| `std::shared_ptr<const BPP::Mesh::Cooked> cooked` | Finished levels of detail. Without them the engine makes its own from the vertices. |
| `uint64_t key = 0` | Hash of the triangles, see MakeSharedMesh. |

#### FInstance

One copy of a mesh in a group. Two entries of the vertex buffer, see instance.glsl.

| Deklaracja | Opis |
| --- | --- |
| `glm::vec3 position{0}` | Relative to the object. |
| `float scale = 1` |  |
| `uint32_t turn[2]{0, 0x7FFF0000}` | Quaternion as four signed 16 bit numbers, see SetTurn. |
| `float farthest = 0` | It becomes small and disappears at this distance. 0 is never. |
| `float wind = 0` | How far a place one unit above the ground moves. |
| `float random = 0` | 0 to 1, for the time of the wind. |
| `float reserved = 0` |  |
| `void SetTurn(const glm::quat& q)` |  |

#### FInstanceGroup

Copies that are culled together and use the same level of detail.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<FInstance> instances` |  |
| `glm::vec3 low{0}, high{0}` |  |

#### Object

Scene object containing its CPU-side mesh and draw data.

| Deklaracja | Opis |
| --- | --- |
| `ObjectData data{}` |  |
| `ObjectMaterial material{}` |  |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint32_t> indices` |  |
| `DrawIndexedIndirectCommand infocommand{}` |  |
| `uint32_t offsetofverites = 0` |  |
| `uint32_t offsetofindices = 0` |  |
| `bool editing = false` | The mesh changes every frame at the moment (Edit Mode). It is drawn as it is, without levels of detail. |
| `FLodSettings lod` | How the object is drawn from a distance. BPP::SceneEditor::Scene::SetLodSettings also tells the renderer about a change. |
| `std::shared_ptr<const FSharedMesh> shared` | Used instead of vertices and indices when it is set. |
| `std::shared_ptr<const FInstanceGroup> instances` | Draws the mesh once for each of these. The object itself must not be turned or scaled then. |
| `std::shared_ptr<const struct FSkinData> skin` | Bones and morph targets, or null. BppEngine::setPose moves them. |
| `void AddCube(glm::vec3 position, float size = 0.5f)` |  |

**`Engine/Renderer/MeshOptimizer.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `void OptimizeVertexCache(std::vector<uint32_t>& indices, size_t vertexCount)` | Reorder triangles, so the GPU reuses transformed vertices (Forsyth's method). |
| `void OptimizeVertexFetch(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices)` | Store vertices in the order of their first use and drop unused ones. |
| `float AverageCacheMissRatio(const std::vector<uint32_t>& indices, size_t vertexCount, size_t cacheSize = 16)` | Transformed vertices per triangle with a FIFO cache. 3 is the worst value, about 0.6 is very good. |
| `std::vector<uint32_t> Simplify(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t targetIndices, float maxError, float* error = nullptr)` | Collapse edges until at most targetIndices remain or the error would exceed maxError. Only existing vertices are used, so every level shares one vertex buffer. Texture seams and open borders are kept. *error*: Receives the largest deviation in local units. |
| `FPackedIndices PackIndices(const Cooked& mesh)` |  |
| `Cooked Cook(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const FLodSettings& settings = {})` | Best order for the GPU and up to MaxMeshLods levels. The number of levels depends on the mesh and on the settings, where Default means Collapse and Instant. |
| `void FindBounds(Cooked& mesh)` | Fill the box of a mesh from its vertices. |
| `Cooked CookRaw(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)` | The mesh as it is, for objects that change all the time. |
| `float TextureDensity(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)` | Texture repeats per local unit in the direction with fewer repeats, averaged over the surface. |

#### Cooked

Mesh prepared for the GPU. Index ranges in lods are relative to indices, and indices of a level to its vertexOffset.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint32_t> indices` |  |
| `std::array<MeshLod, MaxMeshLods> lods{}` |  |
| `uint32_t lodCount = 0` |  |
| `glm::vec3 low{0}, high{0}` | Box around all levels. |
| `bool turnsToCamera = false` | An icon, whose box is not known in advance. |
| `float textureDensity = 0` | Texture repeats per local unit, used to choose the resolution of textures. |
| `bool smooth = false` | Made for a smooth transition: behind the vertices of every level except for the last one follow as many vertices with their places in the next level. |
| `uint32_t NumVertices(uint32_t level = 0) const` | Vertices that a level draws. |
| `uint32_t NumTriangles(uint32_t level = 0) const` |  |

#### FPackedIndices

Indices as the graphics card reads them. A level with at most 65536 vertices needs 16 bits per index, larger ones 32. firstIndex counts in the size of the level's own indices, and WideIndices marks the large ones.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<uint16_t> words` | An even number, so every mesh begins at a multiple of four bytes. |
| `std::array<MeshLod, MaxMeshLods> lods{}` |  |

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
| `std::vector<FSimpleMesh> SimplifySeries(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const std::vector<size_t>& targets, float maxError, const FSeriesOptions& options = {})` | Build a series of simpler meshes in one run. Edges are collapsed in the order of their quadric error, which covers positions, normals and texture coordinates (Garland and Heckbert, attributes after Hoppe). Every collapse may create a vertex at the best position. Sharp edges, texture seams and open borders stay lines, and corners between them never move. AveragePosition joins neighbours to groups of similar size instead (Ward's criterion). A group is one vertex with the average position, normal and texture coordinate of all its original vertices. Flat places get larger groups than bent ones. Vertices on a seam or border are averaged along this line only, and those inside may join a line without moving it. *targets*: Numbers of triangles in falling order. *maxError*: Stop before the quadric error exceeds this distance in local units. Returns: One mesh per target. Fewer, when the shape does not allow more. |
| `float SurfaceDistance(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const std::vector<Vertex>& other, const std::vector<uint32_t>& otherIndices, size_t samples = 4096)` | Largest distance from points of one surface to another one. At most the given number of points is measured. |
| `float SurfaceError(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const FSimpleMesh& simple, size_t samples = 8192)` | Largest distance between two surfaces in both directions, from points spread over all triangles. 5 percent are added for places between them. |
| `using FLodBuilder = std::function<FSimpleMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t targetCount)>` | Reduction written in the game. It gets the full mesh and the number of vertices that the level should have. An empty result ends the list of levels. The error is measured by the engine, a larger value in the result is kept. |
| `void SetLodBuilder(const std::string& name, FLodBuilder builder)` | Add or replace a method. Objects use it with ELodMethod::Custom and this name in FLodSettings::builder: |
| `template<class F, std::enable_if_t<std::conjunction_v<std::negation<std::is_invocable<F&, const std::vector<Vertex>&, const std::vector<uint32_t>&, size_t>>, std::is_invocable_r<FSimpleMesh, F&, const std::vector<Vert...` | The same for functions of older games, which knew only 16 bit indices. Meshes with more vertices are left to the engine. |
| `std::vector<std::string> LodBuilders()` |  |
| `bool RunLodBuilder(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t targetCount, FSimpleMesh& result)` | Run a method of the game. False if there is none, or if its result is damaged. |
| `uint32_t LodBuilderRevision(const std::string& name = {})` | Changes with every new function. 0 for an unknown name, and without a name the state of all of them. |

#### FSimpleMesh

A simplified mesh with vertices of its own.

| Deklaracja | Opis |
| --- | --- |
| `std::vector<Vertex> vertices` |  |
| `std::vector<uint32_t> indices` |  |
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
| `uint32_t WideIndices = 0x80000000u` | Set in MeshLod::indexCount on the graphics card when the level has more than 65536 vertices and therefore 32 bit indices. |
| `enum ELodMethod { Default, Collapse, AveragePosition, Custom }` | Way to make a mesh simpler. New ones are appended, because scenes store the number. |
| `enum ELodTransition { Default, Instant, Smooth }` |  |
| `FLodSettings CheckLodSettings(FLodSettings settings)` | Values inside of their limits, and shares that never rise. |
| `FLodGlobals LodGlobals()` |  |
| `FLodSettings ResolveLodSettings(const FLodSettings& settings)` | The same settings with the values of the console variables instead of Default, and with their bias and distance. Gaps between distances are filled. |
| `uint32_t MakeLodTable(const Cooked& mesh, const FLodSettings& resolved, MeshLod* lods)` | Table of an object for the culling pass: when does which level begin? *lods*: Receives MaxMeshLods entries with the places in the buffers unchanged. Returns: Rule of the object, see ObjectBounds::lod. |
| `int ChooseLod(const CullingView& view, const ObjectData& object, uint32_t rule, const MeshLod* lods)` | Level that compute.comp chooses, without its memory of the last frame. -1 if the object is too small or too far away. |

#### MeshLod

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

**`Engine/Renderer/ViewModes.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `enum EViewMode { Lit, Unlit, Normals, Wireframe, Depth, UV, Levels, Lights, Cost, XRay }` | What the colors of the scene show, see inspect() in shader.frag. |
| `int ViewModeCount = 10` |  |
| `const char* ViewModeNames[ViewModeCount]{"Lit", "Unlit", "Normals", "Wireframe", "Depth", "Texture coordinates", "Levels of detail", "Number of lamps", "Shader cost", "X-ray"}` | Names for menus, in the same order. |
| `const char* ViewModeHelp[ViewModeCount]{ "The finished picture", "Colors and textures without light", "Direction of each surface: red is X, green Y, blue Z", "Only the edges of the triangles", "Near is bright, far is ...` |  |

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
| `uint32 Load(const std::string& path, bool numbers = false)` | Load a file, or use it again. Returns the index of the texture, INVALID_IMAGE on failure. *numbers*: The picture contains numbers and not colors, for example normals or roughness. Colors are stored as the eye sees them and become light when they are read. One file can be loaded in both ways. |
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
| `void Record(VkCommandBuffer commands, VkDescriptorSet cullingSet, VkRect2D viewport, uint32_t objects, uint32_t kinds)` | Commands between both passes: build the pyramid and test all objects. The viewport is the used part of the depth image. |

**`Engine/Renderer/SceneTargets.hpp`**

#### FSceneQuality

Size and smoothness of the picture of the scene. The interface is always drawn in the resolution of the window.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t samples = 1` | Samples per pixel (MSAA): 1, 2, 4 or 8. More than the card can do is reduced. |
| `float scale = 1` | Pixels of the scene per pixel of the window and side. 2 is supersampling. |
| `bool velocity = false` | Every pixel also gets its movement. Only with one sample. |
| `int precision = 2` | Of the colors: 0 as the screen, 1 small numbers with a point, 2 full light without a limit. |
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
| `VkFormat ColorFormat() const` |  |
| `VkImageView ColorView() const` |  |
| `VkImageView VelocityView() const` | Movement of every pixel as a part of the picture, 10 where nothing was drawn. Null without FSceneQuality::velocity. |
| `VkExtent2D Size() const` |  |
| `uint32_t Attachments() const` | Color outputs of the pipelines of the scene. |
| `void DrawOutput(VkCommandBuffer commands, VkRect2D area, const FOutputInput& input, uint32_t frame)` | Show the picture in an area of the window. Call it inside of OutputPass. |

#### FSceneTargets::FOutputInput

Resources and values of the last pass.

| Deklaracja | Opis |
| --- | --- |
| `FPostResult picture` |  |
| `FPassBinding glow` | Any image when there is no glow. |
| `VkBuffer exposure = VK_NULL_HANDLE` |  |
| `FOutputLook look` |  |
| `float smooth = 0` | Strength of FXAA: 0 off, 1 only edges, 2 also single pixels. |
| `float sharpen = 0` | 0 to 1. |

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
| `static uint32_t CommandGroups = (MaxCascades + LampUpdates) * 2` | Draw commands for every cascade and for the views of lamps that are drawn in one frame. |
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
| `void ResizeLamps(uint32_t size)` | Shadow map that all lamps share. The GPU must be idle. |
| `uint32_t LampSize() const` |  |
| `VkImageView LampView() const` |  |
| `VkSampler DepthSampler() const` | Reads depth without a comparison. |
| `void RecordLamps(VkCommandBuffer commands, const FScene& scene, const std::vector<FLampView>& views, const std::vector<uint32_t>& list)` | Draw some views of the shared map. The others stay. |
| `void Record(VkCommandBuffer commands, const FScene& scene, const std::array<glm::mat4, 4>& matrices, uint32_t mask)` | Draw the cascades of the mask. Without objects the maps are only cleared. |
| `bool IsNew() const` | The maps have no content yet. |

#### FShadowMaps::FScene

| Deklaracja | Opis |
| --- | --- |
| `VkDescriptorSet cullingSet` | Like the one of the culling pass, but with Draws as binding 1. |
| `std::array<VkDescriptorSet, 3> sets` | Sets of the scene pipeline. |
| `VkBuffer vertices, indices` |  |
| `uint32_t objects` |  |
| `bool wide` | Some levels have 32 bit indices. |
| `glm::vec4 eye` | Position of the camera for levels of detail at chosen distances. w is 0 when only full meshes are drawn. |
| `bool masked = false` | Some materials have holes. |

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
| `uint32_t attachments = 1` | Color outputs of the pass, see FSceneTargets::Attachments. |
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
| `uint32_t attachments = 1` | Color outputs of the pass, see FSceneTargets::Attachments. |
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
| `enum Pass { Culling, Shadows, Effects, Scene, Hud, Picture, Count }` |  |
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
| `enum ETextureUse { Color, Numbers, Normal }` | What the pixels of a picture mean. |
| `bool LoadLightFile(const std::string& path, FLightImage& image, std::string* error = nullptr)` | Read a .hdr file without cutting off its bright places. |
| `bool AddLightTexture(BPP::FPackageWriter& package, const std::string& name, const FLightImage& image)` | Compress light with all smaller sizes and add it to a package. |
| `bool DecodeImage(const void* data, size_t bytes, FImage& image, std::string* error = nullptr)` | Unpack a PNG, JPG, BMP, TGA, GIF, PSD or HDR file that is in memory. |
| `bool LoadImageFile(const std::string& path, FImage& image, std::string* error = nullptr)` | The same for a file. The path is UTF-8. |
| `bool LoadGrayFile(const std::string& path, FGrayImage& image, std::string* error = nullptr)` |  |
| `std::vector<uint8_t> EncodeGrayPng(const FGrayImage& image)` | PNG with 16 bits. |
| `std::vector<uint8_t> EncodePng(const FImage& image)` | Pack an image without losses. |
| `bool AddTexture(BPP::FPackageWriter& package, const std::string& name, const FImage& image, bool parallel = true, ETextureUse use = ETextureUse::Color)` | Compress an image with all smaller sizes and add it to a package. Sides grow to multiples of four. |
| `bool LoadTextureImage(const std::string& path, FImage& image)` | Unpack a texture of a package or of an old .bc7 file. |

#### FImage

Pixels with 8 bits for red, green, blue and opacity, from the top left.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Width = 0, Height = 0` |  |
| `std::vector<uint8_t> Pixels` |  |
| `bool IsValid() const` |  |

#### FLightImage

Light without an upper limit, three numbers per pixel.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Width = 0, Height = 0` |  |
| `std::vector<float> Pixels` |  |
| `bool IsValid() const` |  |

#### FGrayImage

Numbers of a picture with one channel, for example heights. Pictures with 8 bits are widened.

| Deklaracja | Opis |
| --- | --- |
| `uint32_t Width = 0, Height = 0` |  |
| `std::vector<uint16_t> Values` |  |

**`TextureEngine/TextureChain.hpp`**

| Deklaracja | Opis |
| --- | --- |
| `uint32_t TextureLevelCount(uint32_t width, uint32_t height)` | Number of levels from the given size down to 1x1. |
| `bool ReadTextureInfo(const std::string& path, FTextureInfo& info)` | Read the description of a texture: "Name.bppasset", "Name.bppasset:Part" or a .bc7 file. False if it is missing or damaged. |
| `bool ParseTextureInfo(const void* data, size_t bytes, uint64_t fileBytes, FTextureInfo& info)` | The same for a file in memory. |
| `bool ReadTextureLevels(const std::string& path, const FTextureInfo& info, uint32_t first, uint32_t count, std::vector<uint8_t>& blocks)` | Read the blocks of some neighbouring levels, from the largest to the smallest one. |
| `std::vector<uint8_t> HalveImage(const uint8_t* rgba, uint32_t width, uint32_t height)` | Halve an image. Colors are averaged as light and not as sRGB numbers, weighted by their opacity, so dark or invisible pixels do not leave borders. Odd sizes are covered completely. |
| `std::vector<uint8_t> BuildTextureFile(const uint8_t* rgba, uint32_t width, uint32_t height, const uint8_t* firstLevel = nullptr, bool parallel = true, ETextureUse use = ETextureUse::Color)` | Compress an image and all smaller sizes of it. *firstLevel*: Blocks of level 0, if they exist already. They are used without a change. *parallel*: False in background tasks. Returns: Contents of a version 2 file, empty on failure. |
| `std::vector<uint8_t> BuildLightFile(const float* rgb, uint32_t width, uint32_t height, bool parallel = true)` | The same for light: three floating point numbers per pixel. |
| `std::vector<uint8_t> CompleteTextureFile(const void* data, size_t bytes, bool parallel = true)` | Create the missing levels of a version 1 file. The result has the format of BuildTextureFile. |
| `bool AddTextureFile(BPP::FPackageWriter& package, const std::string& name, const void* data, size_t bytes)` | Add the levels of a version 2 file, made by BuildTextureFile or CompleteTextureFile, to a package. |
| `bool UnpackLight(const uint8_t* blocks, uint32_t width, uint32_t height, std::vector<float>& rgb)` | Unpack BC6H blocks to three numbers per pixel. Only blocks of BuildLightFile. |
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
| `bool bNumbers = false` | Made from numbers such as normals, so smaller levels are averaged as they are. |
| `bool bLight = false` | Light without an upper limit in BC6H blocks, for example the surroundings of a scene. |
| `std::vector<FTextureLevel> Levels` |  |
| `bool IsComplete() const` |  |

<!-- API: koniec -->
