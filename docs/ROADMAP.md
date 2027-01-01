# Mapa drogowa BPP Engine

Stan po etapach 1–3, rendererze (punkty 4 i 5), punktach 6–10 oraz punktach 15 (AI), 16 (duże światy), 23 (Core), 25 (stabilność) i 29 (dokumentacja). „Gotowe” oznacza działający kod z testem lub sprawdzeniem na ekranie. „Częściowo” oznacza, że działa część wymienionych rzeczy. Wszystko inne nie istnieje i nie ma w edytorze żadnych przycisków, które by to udawały.

**Następny krok:** kilka widoków naraz i okna poza programem. Bez zmian względem poprzedniej wersji, bo ten etap dotyczył innych punktów. Szczegóły są na końcu.

| Etap | Stan |
| --- | --- |
| 1. Audyt, stabilność, Core i architektura | Gotowe w dużej części |
| 2. Refleksja, komponenty C++, UHT i UBT | Gotowe w dużej części |
| 3. UUID, rejestr assetów i prefaby | Gotowe |
| 4. Edytor sceny, Content Browser, narzędzia programowania | Edytor sceny gotowy w dużej części, narzędzia programowania częściowo |
| 5. PBR i Material Editor | Gotowe |
| 6. Animacje szkieletowe | Gotowe w dużej części |
| 7. Fizyka, collidery i Character Movement | Gotowe w dużej części |
| 8. Gameplay, AI i nawigacja | Gotowe w dużej części |
| 9. Landscape, Foliage, World Partition, środowisko | Gotowe w dużej części, bez wody i pogody |
| 10. System cząsteczek | Częściowo (emitery na procesorze) |
| 11. HUD, Slate i Input | Częściowo |
| 12. Visual Scripting | Niewdrożone |
| 13. Sequencer | Niewdrożone |
| 14. Zaawansowane renderowanie | Gotowe w dużej części, tabela poniżej |
| 15. Optymalizacja, profiling, stabilizacja | Częściowo |
| 16. Pakowanie, testy, dokumentacja | Częściowo |

## Etap 1: Core i architektura

- **Gotowe:** `UObject`, uchwyty i `TWeakObjectPtr`, `FUuid`, delegaty, `FMessageBus` i globalne wiadomości, `FGameplayTag`, atomowy zapis, C++20, zadania z priorytetem, zależnościami, wynikiem i anulowaniem, alokatory (arena, stos, klatka, pule), zapis binarny z wersjami i migracjami, wirtualne pliki i paczki `.bpppak`, czytanie plików w tle, trzy warstwy ustawień, zmienne konsoli, obserwowanie plików.
- **Częściowo:** pakowanie gry nie używa jeszcze paczek `.bpppak`. Moduł nazywa się nadal `Physichs`, a `Physics` jest drugą nazwą, żeby nie zepsuć skryptów.
- **Brak:** system pluginów.

## Etap 2: refleksja i komponenty

- **Gotowe:** struktury (`BppStruct`), enumy, `std::vector`, `std::set`, `std::map`, wektory, obroty, kolory, transformacje, odnośniki do assetów (`TAssetRef`) i aktorów (`TActorRef`), zapis i odczyt wszystkich właściwości, zachowanie stanu przy podmianie kodu.
- **Gotowe komponenty:** `UActorComponent`, `USceneComponent`, `UPrimitiveComponent`, `UMeshComponent`, `UStaticMeshComponent`, `UBoxComponent`, `USphereComponent`, `UCapsuleComponent`, `ULightComponent`, `UCameraComponent`, `USpringArmComponent`, `UPhysicsComponent`, `UParticleComponent`, `USplineComponent`, `UMovementComponent` (klasa bazowa).
- **Gotowe klasy gry:** `AController`, `APlayerController`, `AAIController`, `AGameMode`, `AGameState`, `APlayerState`, `UGameInstance`, `UWorldSubsystem`, `UGameInstanceSubsystem`, zapis całego poziomu.
- **Częściowo:** `ParallelTick` mają aktorzy, a komponenty nie. Komponentu dodanego w Details nie widać w scenie przed Play.
- **Brak:** `UInputComponent` jako komponent (klawisze ustawia `SetupInput`), `ACameraActor` i `ALight` jako osobne klasy (kamera i światło to rodzaje obiektów), `UDataAsset`, konfiguracja Development, clangd.

## Etap 3: assety i prefaby

- **Gotowe:** stały numer każdego assetu, przenoszenie i zmiana nazwy bez psucia odwołań (także w Eksploratorze Windows), duplikowanie, zależności w obie strony, brakujące i nieużywane assety, prefaby z hierarchią, instancjami, zmianami własnymi, zagnieżdżeniem i wariantami, Apply, Revert i Unpack, `SpawnPrefab`, hierarchia obiektów w scenie.
- **Częściowo:** listę brakujących i nieużywanych assetów dają na razie funkcje `FAssets::Missing` i `Unused`, bez okna w edytorze.
- **Brak:** miniatury modeli i materiałów, graf zależności, kolekcje i ulubione, wersje assetów, automatyczny ponowny import.

## Renderer: punkty 4 i 5 specyfikacji

| Grupa | Gotowe | Częściowo | Brak |
| --- | --- | --- | --- |
| Materiały | Base Color, Normal, Metallic, Roughness, AO, Height, Emissive, Opacity, Specular, Clear Coat, Parallax, Alpha Clipping, przezroczystość, Double Sided, instancje, przestrzenie kolorów, HDR, tone mapping, IBL, import map z glTF i FBX | – | – |
| Lampy i cienie | Directional, Point, Spot, Area, Sky Light, cienie wszystkich lamp, kaskady, miękkie cienie, Contact Shadows, Shadow Atlas, Light Cookies | Cienie bez ruchu nie są rysowane ponownie, ale nie ma osobnej warstwy dla statycznych | Light Baking, Lightmaps, Global Illumination |
| Odbicia i mgła | Reflection Probes, cubemapy, SSR, GTAO, Volumetric Fog i Lighting | Sondy odświeżają się po zmianie sceny lub na żądanie | Odbicia obiektów przez Ray Tracing |
| Efekty obrazu | Bloom, Lens Flare, Motion Blur, Depth of Field, Chromatic Aberration, Vignette, Film Grain, Color Grading, Auto Exposure, Tone Mapping, Sharpening, Post Process Volumes, wszystko edytowalne | Motion Blur przedmiotów działa z TAA, a bez niego tylko ruch kamery | Tablice kolorów LUT |
| Wygładzanie i skala | MSAA, FXAA, TAA, Temporal Upscaling, Motion Vectors, Render Scale, Dynamic Resolution | FSR 1: tylko pierwsza część (EASU), z własnym wyostrzaniem | FSR 2 i nowsze |
| Rysowanie | Indeksy 16 i 32-bitowe, Indirect i GPU-driven Rendering, Frustum i Occlusion Culling, Hi-Z, automatyczne i płynne LOD, klastry świateł, tekstury bindless, BC7 i BC6H | Równe siatki dzielą pamięć i jedno polecenie pośrednie, ale nie jest to osobny batching | Meshlets, Virtual Geometry, Hierarchical LOD |
| Pamięć i kolejki | Pipeline Cache, warianty i pamięć podręczna shaderów, Texture Streaming, budżet VRAM z systemu, automatyczne obniżanie jakości, deskryptory na klatkę | Obrazy mają wspólny alokator, bufory jeszcze nie. Tekstury i LOD ładują się w tle, wysyłanie idzie kolejką graficzną | Render Graph, Async Compute, Virtual Textures, Mesh Streaming |
| Ray Tracing | – | – | Całość. Karta GTX 1080, na której powstaje silnik, nie ma potrzebnego rozszerzenia (`VK_KHR_ray_query`), więc nie da się go tu sprawdzić |

## Punkty 6–10 specyfikacji

| Punkt | Gotowe | Częściowo | Brak |
| --- | --- | --- | --- |
| 6. Material Editor | Nody, łączenie portów, podgląd na kuli, kostce, płaszczyźnie i własnym modelu, kompilacja do SPIR-V w tle, instancje, funkcje, parametry, wykrywanie błędów i pętli, własny kod GLSL | Nody zmieniają kolor i powierzchnię, ale nie przesuwają wierzchołków | Miniatury materiałów w przeglądarce |
| 7. Animacje | Szkielety, skinning na GPU, import i eksport, klipy, automaty stanów, Blend Space 1D i 2D, warstwy, montaże, zdarzenia, Root Motion, IK, Foot IK, Look At, retargeting, morph targets, LOD animacji, ragdoll, edytor z osią czasu i krzywymi | Kompresja usuwa zbędne klucze, ale liczby zostają pełne. Wektory ruchu znają ruch obiektu, a nie samych kości. Retargeting dobiera kości po nazwach | Kości po zmianie siatki w Edit Mode lub modyfikatorem, przeciąganie kości uchwytami |
| 8. Fizyka | Wszystkie wymienione collidery, warstwy, profile, materiały, tarcie statyczne i dynamiczne, CCD, sweep, wiele trafień, nakładanie, środek masy i bezwładność, złącza z limitami i silnikami, pojazdy, tkaniny, miękkie ciała, pękanie, ragdoll, podgląd, ruch postaci ze wszystkimi trybami | Dokładna siatka działa tylko dla nieruchomych obiektów. Tkanina zderza się z bryłami, a nie sama ze sobą. Pękają bryły wypukłe | Skrzynia biegów i silnik samochodu z obrotami |
| 9. Prefaby | Edytor prefabów w osobnej scenie, instancje, zagnieżdżenie, warianty, zmiany własne, Apply, Revert, Unpack, aktualizacja we wszystkich otwartych poziomach, tworzenie z zaznaczenia i z C++ | Apply zapisuje całą instancję, a nie pojedynczą właściwość | – |
| 10. Widok sceny | Gizma, osie World, Local, Parent i View, cztery rodzaje pivotu, przyciąganie do kroków, powierzchni i rogów, wszystkie wymienione tryby widoku, miarka, siatka, ramki bezpieczne, proporcje i rozdzielczości gry, widok z kamery | Koszt shadera to oszacowanie z liczby map, nodów i lamp, a nie pomiar | Kilka widoków naraz, mały podgląd kamery obok widoku |
| 10. Outliner i Details | Drzewo, foldery, przeciąganie, wielokrotny wybór, szukanie, filtry, sortowanie, grupowanie, blokowanie, widoczność, wspólna zmiana wielu obiektów, reset, kopiowanie i wklejanie właściwości, wyszukiwarka, zwijane karty, przeciąganie assetów | Wspólna zmiana dotyczy wartości, a nie dodawania i usuwania komponentów. Przeciągnięty asset trafia do obiektu, a nie do wybranego pola skryptu | – |
| 10. Zarządzanie | Kilka otwartych poziomów w kartach, historia zmian, kopie zapasowe, odzyskiwanie po awarii, pytanie o niezapisane zmiany, przywracanie sesji, przestrzenie robocze, paleta poleceń | Okna można odczepić, ale tylko w obrębie programu | Okna na drugim monitorze |

## Punkty 15, 16, 23, 25 i 29 specyfikacji

| Punkt | Gotowe | Częściowo | Brak |
| --- | --- | --- | --- |
| 15. Nawigacja | NavMesh z geometrii w kaflach, zmiany w tle, A*, połączenia (skok, drabina), obszary z kosztem, ograniczenia, podążanie, omijanie przeszkód i tłum (ORCA), steering | Jedna siatka dla jednego rozmiaru postaci | Chodzenie po ścianach i latanie |
| 15. Zachowania | `AAIController`, drzewa zachowań z regułami i usługami, Blackboard, automaty stanów, Utility, wzrok, słuch, obrażenia, pamięć ostatniego miejsca, szukanie miejsc (EQS), patrol, grupy z żetonami i szykiem | Szukanie miejsc ma stały zestaw pytań i funkcję `Judge` w C++, bez własnego edytora | – |
| 15. Edytor | Edytor drzew z Blackboard, podgląd siatki, dróg i zmysłów, aktywne zadania i wartości postaci na żywo | – | Zatrzymanie gry na wybranym węźle |
| 16. Landscape | Wysokości, rzeźbienie, wygładzanie, wyrównanie, szum, erozja, cztery warstwy, LOD bez szpar, kolizje, części, praca w tle, import i eksport | Warstwy mają kolor, obraz, normalną i szorstkość, albo jeden własny materiał | Dziury w terenie, więcej niż cztery warstwy |
| 16. Foliage | Malowanie, reguły nachylenia, wysokości i warstwy, losowy rozmiar i obrót, własne modele, wiatr, instancing na GPU, LOD, odległość | Rośliny nie mają kolizji (obiekty z grafu mają) | Uginanie pod postacią |
| 16. World Partition | Komórki, czytanie plików w tle, stawianie małymi porcjami, uproszczone modele z daleka (HLOD), źródła i strefy, przesuwanie środka, podgląd komórek | Poziom do podziału musi mieścić się w 2048 obiektach. Teren i jego rośliny są zawsze w pamięci | Edycja kilku komórek naraz w jednym widoku |
| 16. Generowanie | Teren, rośliny, obiekty, ścieżki, ziarno, graf proceduralny, drogi, tory, rzeki, mury, płoty, modele wzdłuż ścieżki | Graf ma stały zestaw węzłów | Własne węzły z C++ |
| 23. Core | Opisane w etapie 1 | Opisane w etapie 1 | Pluginy |
| 25. Stabilność | Raport awarii ze stosem i `.dmp`, opisy błędów Vulkan, warstwy kontrolne, ponowne uruchomienie po utracie GPU, sprawdzanie assetów, atomowy zapis, kopie poziomów i projektu, wykrywanie długich skryptów | Długi skrypt jest opisany w logu, ale nie da się go bezpiecznie przerwać. Utrata GPU uruchamia program od nowa | Skrypty w osobnym procesie |
| 29. Dokumentacja | Lista wszystkich publicznych funkcji z opisami, rozdziały z przykładami, pełne przykłady postaci, kamery, samochodu, NPC, terenu, materiału, prefabu, efektu i interfejsu. Wszystkie przykłady są kompilowane | – | – |

## Etapy 4–16: co już jest, a czego brakuje

| Etap | Jest | Najważniejsze braki |
| --- | --- | --- |
| 4. Narzędzia programowania | Edytor tekstu z numerami linii, podmiana kodu w trakcie gry, projekt VS Code | Kolorowanie składni, debugger, lista błędów z przejściem do linii |
| 9. Świat | Słońce, niebo, mgła, zmiana poziomów, teren, roślinność, podział świata | Woda, pogoda, pory dnia |
| 10. Cząsteczki | Ogień, dym, iskry, wybuch, śnieg, własne ustawienia | Cząsteczki na GPU, krzywe, siatki, wstęgi, edytor |
| 11. UI i wejście | HudEditor, animacje i easing, akcje i osie, zmiana klawiszy z kodu | Pady, konteksty wejścia, motywy, lokalizacja, UI w świecie 3D |
| 15. Stabilność | Profiler CPU i GPU, izolacja błędów w skryptach, sumy kontrolne assetów, raporty awarii | Profil pamięci, benchmark |
| 16. Pakowanie | Gra bez edytora ze wszystkimi DLL i shaderami | Paczki `.bpppak`, usuwanie nieużywanych assetów, ikona i wersja EXE, instalator |

## Dokładny następny etap

1. **Kilka widoków naraz.** `BppEngine::setFrameUniforms` i `recordCulling` liczą dziś jedną kamerę na klatkę. Najpierw trzeba je podzielić na część wspólną (obiekty, lampy, cienie) i część kamery (`UniformBufferObject`, culling, bufory poleceń, `FSceneTargets`). Potem ten sam mechanizm da mały podgląd kamery.
2. **Okna poza programem.** `BppEngine` ma jeden swapchain, a `AreaManager` jedno okno. Potrzebna jest lista okien z własnym swapchainem i `HudDraw`.
3. **Miniatury assetów** z istniejącego podglądu (`engine.preview`) i okno z listą nieużywanych assetów (`FAssets::Unused`).
4. **Renderer, dalszy ciąg:** Render Graph (dziś kolejność przejść jest zapisana w `recordCommandBuffer`), potem Async Compute dla GTAO i mgły oraz wspólny alokator buforów. Lightmaps i meshlets dopiero po nich.
5. **Duże światy, dalszy ciąg:** zdjąć limit 2048 obiektów (`MaxObjects` w `SceneEditor.hpp`, potem test z 20 000), dzielić teren na komórki razem z obiektami (`FLandscape::Part` już ma stały rozmiar) i dodać kolizje drzewom przez ciała bez obiektów.
6. **Pozostałe punkty specyfikacji:** cząsteczki na GPU z edytorem, woda i pogoda, pady i konteksty wejścia, Sequencer, Visual Scripting.
