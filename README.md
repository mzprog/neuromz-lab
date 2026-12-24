# NeuroMZ Lab

**The desktop program of [NeuroMZ](https://github.com/mzprog/neuromz)**, in C: what the `neuromz` command-line
program does, in a window. Its interface is built on the Nodis library.

This is 2.0.0 in development (branch `2.0.0-dev`). For now it is the window and its layout only: each page shows its
title, and nothing connects to NeuroMZ yet.

## Build and run

It needs CMake 3.21, a C11 compiler and a checkout of Nodis (branch `main`) at `../../nodis`, or anywhere with
`-DNODIS_LOCAL_PATH=PATH`. Nodis finds SDL3 and SDL3_ttf, or fetches them.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/neuromz-lab
```

## Tests

The smoke test runs the app without a display: it goes through the pages, collapses and expands the menu, opens and
closes the avatar's menu, and quits.

```sh
ctest --test-dir build --output-on-failure
cmake --build build --target sanitize   # the same under AddressSanitizer and UBSan, in build-san/
```

## Files

| Path | What it is |
|---|---|
| `src/main.c` | the program |
| `src/app.c` | the window, and what changes more than one part of it |
| `src/topbar.c` | the name, the loaded model, the avatar and its menu |
| `src/sidemenu.c` | the menu at the left |
| `src/pages.c` | the pages of the main area |
| `src/statusbar.c` | the connection, at the bottom |
| `src/connection.c` | the states of the connection and their colours |
| `src/fonts.c`, `src/ui.c` | loading the fonts; helpers to build nodes |
| `fonts/` | Inter and JetBrains Mono, copied next to the program |
| `tests/smoke_test.c` | the smoke test |
| `NODIS-NOTES.md` | what Lab needs from Nodis |

## Licence

MIT (see [LICENSE](LICENSE)). The fonts keep their own, the SIL Open Font Licence: `fonts/LICENSE.txt` (Inter) and
`fonts/LICENSE-JetBrainsMono.txt`.
