# NEON ARENA

[![game](https://github.com/bumblei3/neon-arena/actions/workflows/game.yml/badge.svg)](https://github.com/bumblei3/neon-arena/actions/workflows/game.yml)

**Wave-Survival-Shooter im Neon-Look:** Railgun und Lightning Gun gegen
endlose Bot-Wellen, Bosse, Upgrade-Shop und Overclocks. Gespielt wird in
einer flachen Neon-Arena oder auf einer der 85 OpenArena-Maps (zehn davon
empfohlen, nach Schwierigkeit sortiert). Dazu gibt es jeden Tag eine
Tages-Challenge mit eigener Regel.
Eigenständiges Spiel auf SDL3 + OpenGL, mit KI-Hilfe entwickelt.

## Aufbau des Repos

| Ordner | Inhalt | Status |
|--------|--------|--------|
| [`game/`](game/) | Das Spiel (SDL3/OpenGL, C++) | **aktiv**, hier wird entwickelt |
| [`mod/`](mod/) | Die frühere OpenArena-Mod (Quake3-Gamecode, Testsuite, Installer) | ruht seit v0.91 (2026-10-13) |

## Spielen

Fertige Builds liegen bei den
[Releases](https://github.com/bumblei3/neon-arena/releases) mit Tags
`proto-v*`:

- **Linux, Archiv** (`.tar.gz`): entpacken, `./run.sh` starten. Die
  SDL3-Bibliotheken liegen bei, GLEW muss installiert sein.
- **Linux, AppImage**: ausführbar machen und starten.
- **Windows**: `…-windows-setup.exe` (Installer, nicht signiert).

Optionen für das Linux-Archiv:

```bash
./run.sh                          # Menü: Arena / Ghost, Tages-Challenge, Karte, Optionen
./run.sh --ghost                  # direkt mit dem Ghost-Loadout
./run.sh --arena-map oa_dm1       # Wellen auf einer OpenArena-Map
./run.sh --daily 0                # direkt in die Tages-Challenge von heute
```

Für die OpenArena-Maps braucht man die OpenArena-Daten
(`/usr/share/games/openarena/baseoa` oder `NEON_OA_BASE=<Ordner>`).
Die flache Arena läuft ohne.

## Bauen

```bash
cd game
scripts/setup-sdl3-local.sh       # einmalig: SDL3 + SDL3_mixer nach ~/.local/opt/neon-sdl3
cmake -S . -B build-sdl3 -DCMAKE_BUILD_TYPE=Release
cmake --build build-sdl3 -j$(nproc)
build-sdl3/neon-arena
bash tests/run_tests.sh           # Unit-Tests
```

Alles Weitere (Steuerung, Balance-Simulation, Werkzeuge, Windows-Build)
steht in [game/README-quickstart.md](game/README-quickstart.md).
Stand und offene Punkte: [game/ROADMAP.md](game/ROADMAP.md), Abschnitt
„At a glance“.

## Versionen

- `proto-v0.1`, … : das Spiel in `game/` (Versionsnummer in `game/VERSION`).
- `v0.53` … `v0.91`: die OpenArena-Mod in `mod/`, siehe
  [mod/README.md](mod/README.md) und [mod/CHANGELOG.md](mod/CHANGELOG.md).

## Lizenz und Dank

NEON ARENA ist freie Software unter der GNU General Public License,
Version 2 oder (nach deiner Wahl) jeder späteren Version, siehe
[LICENSE](LICENSE). Ausgenommen sind Teile mit eigener Lizenz:

- Schrift Orbitron: SIL Open Font License 1.1, siehe
  [game/assets/fonts/](game/assets/fonts/NOTICE.txt)
- `stb_image.h`: Public Domain oder MIT, siehe Dateiende

Die Mod in `mod/` baut auf dem Gamecode von
[OpenArena](https://github.com/OpenArena/gamecode) und Quake III Arena
(id Software) auf, beide GPL. Einige Spielregeln in `game/` stammen aus
dieser Mod. Maps und Modelle von OpenArena liegen nicht bei, das Spiel
liest sie aus einer vorhandenen Installation.

NEON ARENA ist ein eigenes Projekt und gehört nicht zu OpenArena.
