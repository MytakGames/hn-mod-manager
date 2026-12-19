# HN Mod Manager

Gestore di mod per **Hello Neighbor** (Steam ed Epic Games) · Mod manager for **Hello Neighbor** (Steam and Epic Games)

![Le mie mod](docs/screenshot-mods.png)

**[⬇ Scarica l'ultima versione / Download the latest release](../../releases/latest)** — Windows 10/11 64 bit, nessuna installazione / nothing to install.

## Italiano

- Trova da solo il gioco su Steam e su Epic Games; puoi anche aggiungere una cartella a mano.
- **Steam:** le mod arrivano dal Workshop. Premi "Iscriviti" e lo stato si aggiorna da solo a download finito.
- **Epic Games / cartella manuale:** "Installa" copia la mod intera in `HelloNeighbor\Mods`. Se hai anche la versione Steam con la mod scaricata basta un clic, altrimenti puoi installare da una cartella, da un `.zip` o da file `.pak`.
- Titolo, immagine, descrizione, autore, iscritti e date di ogni mod arrivano dal Workshop di Steam (dati pubblici, nessun account). Senza internet usa i dati salvati.
- Avvisa quando la copia del Workshop è più nuova di quella installata.
- Le mod rimosse vanno nel Cestino, quindi si possono recuperare.
- **Si aggiorna da solo:** quando esce una nuova versione su GitHub compare "Aggiorna e riavvia".
- Lingue: italiano, English, Español, Français, Deutsch, Português, Русский.
- Impostazioni, elenco delle mod e dati salvati: `%AppData%\HNModManager`.

Chiudi il gioco prima di installare o rimuovere mod. Al primo avvio Windows può mostrare "PC protetto da Windows" perché l'exe non è firmato: scegli "Ulteriori informazioni" → "Esegui comunque".

## English

- Finds the game on Steam and Epic Games by itself; you can also add a folder by hand.
- **Steam:** mods come from the Workshop. Press "Subscribe" and the status updates when the download ends.
- **Epic Games / manual folder:** "Install" copies the whole mod into `HelloNeighbor\Mods`. If you also own the Steam version with the mod downloaded it takes one click; otherwise install from a folder, a `.zip` or `.pak` files.
- Title, picture, description, author, subscribers and dates of each mod come from the Steam Workshop (public data, no account). Offline it uses the saved data.
- Tells you when the Workshop copy is newer than the installed one.
- Removed mods go to the Recycle Bin and can be restored.
- **Updates itself:** when a new version is out on GitHub, "Update and restart" appears.
- Languages: Italiano, English, Español, Français, Deutsch, Português, Русский.

Close the game before installing or removing mods. Windows may show "Windows protected your PC" on first launch because the exe is not signed: choose "More info" → "Run anyway".

![Dettagli](docs/screenshot-details.png)

## Build

C++20, Dear ImGui + DirectX 11, CMake + Ninja, MinGW-w64 (g++).

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\hn_tests.exe
```

`packaging\make_release.ps1` builds, runs the tests and writes the zip, `HNModManager.exe` and its `.sha256` into `dist\`. Upload all of them to the GitHub release: the self-update downloads the exe and checks it against the `.sha256`.

## Credits

Made by MytakGames (dotBL0t). Uses [Dear ImGui](https://github.com/ocornut/imgui) (MIT), [nlohmann/json](https://github.com/nlohmann/json) (MIT) and [stb_image](https://github.com/nothings/stb) (public domain) — see `packaging/THIRD_PARTY_NOTICES.txt`.

Not affiliated with tinyBuild or Dynamic Pixels. Hello Neighbor is a trademark of its owners.

Licenza / License: [MIT](LICENSE)
