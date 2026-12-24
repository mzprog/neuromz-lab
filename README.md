# NeuroMZ Lab

**The desktop program of [NeuroMZ](https://github.com/mzprog/neuromz)**, in C: what the `neuromz` command-line
program does, in a window. Its interface is built on the Nodis library.

This is 2.0.0 in development (branch `2.0.0-dev`). For now it connects, and has its Home page; each other
page only shows its title.

## The connection

Lab reads the same file as `neuromz`, `~/.config/neuromz/client.conf` or the one that `NEUROMZ_CLIENT_CONFIG` names,
with the same meaning and the same messages, and never writes it. It opens the default profile: a server, or this
computer (`mode = local`, or no default profile). It checks the connection every 30 s, and tries again as often when
it is lost. After a login that the server refused it waits 5 minutes, or as long as the server says, because a server
locks out who fails too often.

"Switch profile" in the avatar's menu lists the profiles of the file, in its order. Choosing one leaves the current
profile, whatever it is doing, and connects as at the start. It holds until Lab closes: the file's default stays.
Clicking the line under a profile's name does nothing, only the name chooses it.

Lab cannot ask for a password: a profile with `user =` needs `password_command`, `password_env` or the variable
`NEUROMZ_PASSWORD`.

## Home

What `neuromz show server`, `show storage`, `project list` and `show device` say, asked again with every check and by
"Refresh": the server, the user, the limits in force, the devices, and the projects with what is stored. "New project"
creates one. While a job of the user runs in the current project, its progress is at the top, with the figures of
`neuromz jobs wait MODEL`, asked every 5 s. With several, it is the one that started first.

Without a connection it shows why, and "Retry now" starts over, from the configuration file. For a profile of this
computer it shows only the devices. The server's port is shown nowhere.

## Build and run

It needs CMake 3.24, a C11 compiler and these checkouts. Nodis finds SDL3, SDL3_ttf and SDL3_image, or fetches them.

| Checkout | Where | Elsewhere with |
|---|---|---|
| Nodis, branch `main` | `../../nodis` | `-DNODIS_LOCAL_PATH=PATH` |
| neuromz | `../neuromz` | `-DNMZ_LOCAL_PATH=PATH` |
| neuromz-protocol | `../neuromz-protocol` | `-DNMZP_LOCAL_PATH=PATH` |

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/neuromz-lab
```

## Tests

They run the app without a display. The smoke test goes through the pages and the menus. The config test reads sample
files, and checks that `neuromz` reads the same from them. The connect tests start a `neuromz-server` of their own on
a free port, stop it and start it again; they never read your configuration. The home tests compare the Home page with
what `neuromz` says, also while a small model trains (this needs the program `script`, of util-linux). The switch tests go
from one profile to another, between two servers and this computer, and to servers that are down or never answer. Both
programs are built from `../neuromz-cli` and `../neuromz-server`, or named with `-DLAB_CLI_PROGRAM=FILE` and
`-DLAB_SERVER_PROGRAM=FILE`.

```sh
ctest --test-dir build --output-on-failure -j4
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
| `src/home.c`, `src/newproject.c` | the Home page; its "New project" dialog |
| `src/statusbar.c` | the connection, at the bottom |
| `src/connection.c` | the colour and the texts of each state of the connection |
| `src/assets.c`, `src/ui.c`, `src/format.c` | loading the fonts and icons; helpers to build nodes; times and sizes as text |
| `src/backend/backend.c` | what talks to NeuroMZ: a thread for the profile in use, which connects and checks; the UI sees `backend.h` and `status.h` only |
| `src/backend/config.c` | the client configuration |
| `src/backend/server.c`, `src/backend/jobs.c` | what a server says; the job that runs there |
| `src/backend/devices.c` | the devices of this computer |
| `src/backend/platform.c` | what differs between systems |
| `fonts/` | Inter and JetBrains Mono, copied next to the program |
| `icons/` | the icons that Lab uses, from Lucide, copied next to the program too |
| `tests/*_test.c` | the tests; `tests/testing.c` is what they share, `tests/scenario.c` runs the app with servers, `tests/shown.c` compares Home with `neuromz` |
| `NODIS-NOTES.md` | what Lab needs from Nodis |

## Licence

MIT (see [LICENSE](LICENSE)). The fonts keep their own, the SIL Open Font Licence: `fonts/LICENSE.txt` (Inter) and
`fonts/LICENSE-JetBrainsMono.txt`. So do the icons, of [Lucide](https://lucide.dev), the ISC licence: `icons/LICENSE`.
