# Biblioteki C++ w projekcie gry

W pliku `.bppproject` możesz dopisać cztery opcjonalne tablice. Poniższy przykład zakłada, że w katalogu gry masz nagłówek `My SDK/include/custom.hpp`, bibliotekę importową `My SDK/lib/libcustom.dll.a` i powiązaną z nią DLL w `My SDK/bin`.

```json
{
  "Name": "MojaGra",
  "Includes": ["My SDK/include"],
  "LibraryPaths": ["My SDK/lib", "My SDK/bin"],
  "Libraries": ["custom"],
  "Depends": ["TextureEngine"]
}
```

W istniejącej grze zachowaj dotychczasowe ustawienia. Ścieżki względne liczą się od katalogu pliku projektu. Możesz również użyć ścieżki bezwzględnej lub zmiennej środowiskowej, np. `$(MY_SDK)/include`.

- `Includes` dodaje katalogi nagłówków dla kompilatora i podpowiedzi C++ w VS Code. W przykładzie wystarczy `#include <custom.hpp>`.
- `LibraryPaths` wskazuje katalogi z bibliotekami i DLL. Podaj też katalog z DLL, jeśli znajduje się osobno.
- `Libraries` przyjmuje nazwy dla linkera, np. `custom`, albo konkretne pliki, np. `My SDK/lib/libcustom.dll.a`. Pliki `.a`, `.lib` i `.dll` muszą być zgodne z używanym kompilatorem i architekturą gry. Przy bibliotece importowej wystarczy wymienić ją raz.
- `Depends` dodaje istniejące moduły współdzielone silnika. Kompilacja skryptów korzysta z już zbudowanych modułów. Domyślne zależności gry pozostają aktywne.

Po zmianie pliku przebuduj skrypty zadaniem **Build scripts** w VS Code. Możesz też uruchomić poniższe polecenie z katalogu silnika.

```powershell
.\BppBuildTool.exe scripts --project "C:\Gry\MojaGra\MojaGra.bppproject"
```

Narzędzie kopiuje do `Binaries` biblioteki DLL znalezione w tabeli importów gry i jej zależności. Biblioteki ładowane wyłącznie przez `LoadLibrary` trzeba dostarczyć osobno. Zadanie **Refresh completion** odświeża konfigurację VS Code bez kompilowania gry.
