# Architecture

```
main.cpp ── Cli (no display) ──────────────┐
   │                                       ▼
   └─ QML (src/qml) ── Backend ── GitHub · Cloner · scanner · matcher · gitrepo
                          │        Docker · Systemd · Runner · detect
                          │        Pictures/readme · AiTools · Launcher/Hyprland
                          │        backup · redact · mover · remover
                          └─ Store (settings, notes)   Theme · Translator
```

| Files in `src/` | Job |
|---|---|
| `main.cpp` | Arguments, one window per user (a local socket), integrated graphics, fonts, QML setup |
| `cli.*` | `vibe list`, `clone`, `start`, `doctor`… without a display |
| `backend.h`, `backend.cpp` | The one object QML talks to. Turns what the other classes know into rows and words (`rebuild()`) |
| `backend_actions.cpp` | What happens when a button is pressed, and search |
| `github.*` | Everything asked of `gh`: sign-in, repositories, states of branches and checks |
| `scanner.*`, `gitrepo.*`, `remoteurl.*`, `matcher.*` | Find git folders, read them, and pair them with repositories by **every** remote |
| `cloner.*`, `mover.*`, `backup.*`, `remover.*` | The things that change files: clone, move, commit and push, put in the trash |
| `detect.*`, `runner.*`, `systemd.*`, `docker.*` | How a project runs, running it, and watching it |
| `readme.*`, `pictures.*` | The first real picture of a README, checked, scaled and cached |
| `aitools.*`, `launcher.*` | T3 Code and the terminal tools; terminal, editor, files, browser; Hyprland workspaces |
| `redact.*` | Finds secrets before a push, hides them before a log goes to an AI tool |
| `models.*` | `ListModel` (only changed rows are touched) and `LogModel` (5,000 lines at most) |
| `store.*`, `util.*`, `proc.*` | Settings; paths, sizes, times; running programs |
| `theme.*`, `translator.*` | Omarchy theme and language live, or the desktop's light/dark setting |
| `demo.*`, `demo/` | Invented projects for `--demo`, tests and screenshots |

## From start to a full window

1. `loadCache()` reads the last known repositories and projects, and the window opens with them.
2. After the first frame, `start()` asks `gh`, walks the home folder and inspects each repository on worker threads.
3. Anything that changes calls `scheduleRebuild()`; a short timer joins many changes into one rebuild.

GitHub is asked with **one paginated GraphQL query** for the list, and one batched query for the state of repositories that are on this computer. There is no `git fetch`: a clone whose SSH key is gone still shows its state, because that comes from the API.

## Nothing polls

- Files: inotify through `QFileSystemWatcher`, on each repository's HEAD, index and refs.
- Docker: `docker events`. systemd: D-Bus signals. Hyprland: its event socket.
- Live CPU and memory are read on a timer only while the Running or Containers page can be seen (`Backend::setLive`, `setSeen`).

## Threads

Everything that blocks (`backup`, `mover`, `git::inspect`, `scanner`) runs in `QtConcurrent` on Backend's own pool, and comes back to the window's thread through a future watcher. Other programs run as `proc::Job`, asynchronously. `proc::run` blocks and is for worker threads and the command line only.

## Running a project

A command becomes a systemd **user service** named `vibe-<name>-<hash>`, so it keeps running when Vibe closes, has a log in the journal, and can start with the computer. Without a user systemd it is a detached process with a log file. Compose projects go to `docker compose`; installed system services are asked through D-Bus, where polkit asks for the password.

## Staying light

Measured on a release build, Arch with Qt 6.12, Hyprland, AMD integrated graphics, December 2026:

| What | Target | Measured |
|---|---|---|
| Window visible after `vibe`, from cached data | under 0.5 s | 0.19 s (0.31 s with 100 repositories) |
| CPU when idle | 0%, no polling timers | 0 to 1 clock ticks in 20 s |
| Memory (PSS) with 100 repositories | under 150 MB | 137 MB |
| Binary | under 10 MB | 2.8 MB |
| Discrete GPU | stays asleep | no NVIDIA library or device is opened |

About 75 MB of the memory is shared libraries, mostly the graphics driver (LLVM and Mesa).
`main.cpp` sets glibc's allocator limits and trims once after opening. Without that, freed
picture buffers stay in the process and it uses about 255 MB. Measure again after changing how pictures load:
read `Pss` in `/proc/<pid>/smaps_rollup` some 15 seconds after opening, and `vibe --timing` for the first frame.
