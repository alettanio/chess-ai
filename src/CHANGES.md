# Wprowadzone poprawki

- **Pannels:** usunięte zapisy przez `const BppPanelLayout*`; dodana walidacja wskaźników,
  skali i pojemności bufora wyjściowego. Rozmiary nie przechodzą już przez wartości ujemne
  i nie przepełniają `uint16_t`. `alignment` działa jednolicie: 0/początek, 127/środek,
  255/koniec.
- **Vulkan frame loop:** zwalnia GPU przez właściwy `renderFinishedSemaphores`, a nie
  przez rozszerzenie swapchain-maintenance i fence prezentacji. Naprawiona bariera compute
  (`objectBuffer` od offsetu 0, zakres poleceń indirect), reset compute command-buffera oraz
  przekazywanie engine przez referencję.
- **Draw calls:** usunięty niepoprawny wskaźnik do tablicy push constants. Każdy indirect
  draw dostaje własne `texturePair`.
- **HUD:** dodany osobny `hudPipeline` z alpha blendingiem i wyłączonym depth; szczegóły
  ABI z shaderami są w `HUD_SHADER_CONTRACT.md`.
- **Logger:** `Logger.hpp/.cpp`, plik `bpp-engine.log`, makro `BPP_THROW`. Wszystkie dawne
  `throw std::runtime_error` w `Engine.cpp` logują miejsce i opis przed propagacją błędu.
  WinAPI loguje błędy I/O/okna bez rzucania wyjątków przez warstwę platformy.
- **Platform / ASM:** naprawiona sygnatura `EngineCreateWindow`, nazwa include i kolejność
  parametrów; WM_CLOSE zapisuje bezpośrednio do globalnej flagi, a `boundssize` jest
  odczytywane jako bajt.

`main_legacy.cpp` zachowałem wyłącznie jako kopię starego monolitu. Do kompilacji używaj
nowego `main.cpp`, `Engine.cpp`, `Pannels.cpp`, `Logger.cpp`, `winApi32.cpp` i `event.asm`.
