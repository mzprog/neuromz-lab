# NeuroMZ Lab

**The desktop program of [NeuroMZ](https://github.com/mzprog/neuromz)**, in C: what the `neuromz` command-line
program does, in a window. Its interface is built on the Nodis library.

This is 2.0.0 in development (branch `2.0.0-dev`). For now it connects, and has its Home,
Projects and Settings pages; each other page only shows its title.

## The connection

Lab reads the same file as `neuromz`, `~/.config/neuromz/client.conf` or the one that `NEUROMZ_CLIENT_CONFIG` names,
with the same meaning, but for a saved password (below). What is wrong with the file it says in plain words, without the
path and the number of the line that `neuromz` gives. What a server answers shows in its words, without the error's name
(`invalid_name`) and without references to the protocol. Lab opens the default profile: a server, or this computer
(`mode = local`, or no default profile). It checks the connection every 30 s, and tries again as often when it is lost.
A server locks out who fails too often. So a token or a password that it refused Lab does not try again by itself, until
Lab closes, also not after another profile was used meanwhile: only when another one is saved in Settings or typed, or
with "Retry now". Nor does it go on by itself when the server has locked the login out for a while, or takes none that
the profile has. The status bar's tooltip says how long ago it was checked, and under that what went wrong.

"Switch profile" in the avatar's menu lists the profiles of the file, in its order. Choosing one leaves the current
profile, whatever it is doing, and connects as at the start. It holds until Lab closes: the file's default stays.

A profile with `user =` gets its password from its key `password`, or else as with `neuromz`: from `password_command`,
`password_env` or the variable `NEUROMZ_PASSWORD`. When there is none, Lab asks for it, and asks again when the server
refuses it. The password is kept until Lab closes. With "Save password" it goes into the file, as readable text, once
the server has taken it. **`neuromz` refuses a profile that has the key `password`** ("a password is never kept in
client.conf"); the file's other profiles still work with it.

## Settings

"Settings" in the avatar's menu lists the profiles, with a form for the one chosen: its name, this computer or a server,
the host and the port, and the token, or the user and the password. It takes what `neuromz` takes: any name that the
file can hold, and `HOST` or `HOST:PORT`. "Test connection" tries what is in the form, without saving it. "Add profile",
there or in the avatar's menu, begins a new one, ready to type its name. When something in the form is not saved, Lab
asks before another profile takes its place.

"Save" reads the file again and changes in it only the values that were changed in the form. Comments, the order, all
other keys and what others changed meanwhile stay, and so do the file's permissions. When the current profile was
edited, Lab connects again. A value that the file cannot hold is refused: one with ` #` in it, or with a space at an
end. Another name goes also into `default =`, and into `client.state`, where `neuromz project use` remembers a project
for the profile.

When a line of the file has a mistake that keeps the chosen profile from being used, that line shows in place of the
form. It is hidden, since it may have a token in it. "Save" puts the corrected line in its place, if nothing is wrong
with it any more; "Take it out" removes it. Then the next such line shows, or the form.

"Delete" asks, then takes the profile out of both files, and `default =` too if it names that profile. Comments above a
profile stay. The profile `local` cannot be deleted: `neuromz` always has it. After that, Lab does what `neuromz` does
without the profile. When it was the default one, that is this computer. When it was the current one, but only chosen in
"Switch profile", as with `--profile NAME`, there is no such profile, and Lab says so until another is chosen.

## Home

What `neuromz show server`, `show storage`, `project list` and `show device` say, asked again with every check and by
"Refresh": the server, the user, the limits in force, the devices, and the projects with what is stored. While a job
of the user runs in the current project, its progress is at the top, with the figures of `neuromz jobs wait MODEL`,
asked every 5 s. With several, it is the one that started first.

"New project" creates one. While the name is typed, the dialog says what is wrong with it, by the protocol's rule: 1
to 64 of `A-Z a-z 0-9 . _ -`, a letter or a digit first, no dot at the end, and no name that Windows keeps for a
device. The dialog closes when the project is in the list. The current project stays, as with
`neuromz project create`. A server with `[auth] mode = both` lets a token of its tokens file create a project, but
then does not show it to that login, neither here nor in `neuromz project list`: the dialog says so, and stays open.

A click on a project opens it on the Projects page.

Without a connection it shows why: the server cannot be reached, it refused the login, the saved password is wrong, or
the settings have a problem. "Retry now" starts over, from the configuration file. When the profile may be what is
wrong, "Open Settings" goes to it, and to the password or the line to correct. For a profile of this
computer it shows only the devices. The server's port shows only in the form of the Settings page.

## Projects

The projects of `neuromz project list`, with what is stored in each, and the current one marked. Tab goes from one to
the next, and Enter or Space opens it: `project show`, `models list`, `datasets list`, the newest ten of `jobs list` and
`settings show`, all of that project. It is read when it is opened, and again with every check. Times are in UTC, as
`neuromz` writes them.

What `neuromz` changes about projects, the page changes with the same requests:

| On the page | `neuromz` |
|---|---|
| "+ New project" | `project create NAME` |
| "Use this project", "Use my default project" | `project use NAME`, `project use -` |
| "Delete" | `project delete NAME`, with `--force` when something is in it |
| "Give role", "Remove" | `grant USER ROLE`, `revoke USER` |

"Delete" and "Remove" ask first. The question names the project, and says what is deleted with it; what was added since
then, the server does not delete, and the page says so. The buttons are there whatever your role in the project is: the
server decides, and the page shows its answer.

The project in use is remembered in `client.state`, for `neuromz` too. Until Lab closes or changes the profile, it also
comes before `NEUROMZ_PROJECT` and the `project` of the profile. When it is deleted, it stays the current one, as with
`neuromz`, and the page says that it is not there. This computer has no projects: they are a server's.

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
files, and checks that `neuromz` reads the same from them. The profile test changes such files, and compares them to the
last character. The connect tests start a `neuromz-server` of their own on a free port, stop it and start it again; they
never read your configuration. The home tests compare the Home page with what `neuromz` says, also while a small model
trains (this needs the program `script`, of util-linux), and create projects, also over a slow connection. The projects
tests do the same for the Projects page: they open, use, delete and share projects there, and compare the lists and
`client.state` with those of `neuromz`; one goes through 80 projects with the keyboard. The switch
tests go from one profile to another, between two servers and this computer, and to servers that are down or never
answer. The settings tests edit, add, test and delete profiles in the Settings page, and give passwords in the dialog,
and correct what keeps Lab from connecting. They count in the server's audit log how often a refused login is tried.
The size tests look at every page in the window's least size, which Lab works out from its own parts
(`lab_app_min_size`). Both programs are built from `../neuromz-cli` and `../neuromz-server`, or named with
`-DLAB_CLI_PROGRAM=FILE` and `-DLAB_SERVER_PROGRAM=FILE`.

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
| `src/home.c`, `src/newproject.c` | the Home page; the "New project" dialog |
| `src/projects.c`, `src/project.c` | the Projects page; all about one project |
| `src/projectlist.c`, `src/card.c` | what both pages have: the list of projects, and the cards |
| `src/settings.c` | the Settings page |
| `src/password.c` | the dialog that asks for a password |
| `src/statusbar.c` | the connection, at the bottom |
| `src/connection.c` | the colour and the texts of each state of the connection |
| `src/assets.c`, `src/ui.c`, `src/format.c` | loading the fonts and icons; helpers to build nodes; times and sizes as text |
| `src/backend/backend.c` | what talks to NeuroMZ: a thread for the profile in use, which connects and checks; the UI sees `backend.h` and `status.h` only |
| `src/backend/config.c`, `src/backend/conffile.c` | the client configuration, and the format of its file |
| `src/backend/profile.c` | changes or deletes a profile in that file |
| `src/backend/refusals.c` | the logins that a server refused, in memory |
| `src/backend/state.c` | the projects that `neuromz project use` remembers, in `client.state` |
| `src/backend/server.c`, `src/backend/jobs.c` | what a server says; the job that runs there |
| `src/backend/projects.c` | the projects of a server, all about one, and the changes to them |
| `src/backend/name.c` | what is wrong with a name, in words |
| `src/backend/devices.c` | the devices of this computer |
| `src/backend/platform.c` | what differs between systems |
| `fonts/` | Inter and JetBrains Mono, copied next to the program |
| `icons/` | the icons that Lab uses, from Lucide, copied next to the program too |
| `tests/*_test.c` | the tests; `tests/testing.c` is what they share, `tests/scenario.c` runs the app with servers, `tests/shown.c` compares Home with `neuromz` |
| `NODIS-NOTES.md` | what Lab needs from Nodis |

## Licence

MIT (see [LICENSE](LICENSE)). The fonts keep their own, the SIL Open Font Licence: `fonts/LICENSE.txt` (Inter) and
`fonts/LICENSE-JetBrainsMono.txt`. So do the icons, of [Lucide](https://lucide.dev), the ISC licence: `icons/LICENSE`.
