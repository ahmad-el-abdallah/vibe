# Development

```sh
bin/build                  # into build/
./build/vibe --demo        # invented projects; nothing real is read or changed
bin/test                   # all tests, offscreen; arguments go to ctest, e.g. bin/test -V
bin/i18n                   # after changing any text
bin/screenshots            # the README's pictures again
ci/test.sh                 # inside a container, see its first lines
ci/distro-test.sh fedora:latest
```

Needs CMake, a C++20 compiler, and Qt 6.4 or newer: Core, Gui, Qml, Quick, QuickControls2, Svg, Network, DBus, Concurrent. Don't use private Qt APIs, and check anything newer than Qt 6.4 on Debian 12 with `ci/test.sh`.

## Demo mode

`--demo` fills the backend from `demo.cpp`; every action only says that this is the demo. `--demo=300` makes a long list, `--demo=0` an empty one. `--page` starts on a page, a question or a state, for pictures and tests:

```sh
./build/vibe --demo --page containers
./build/vibe --demo --page "MoveSheet:~/projects/dotfiles"
./build/vibe --demo --page setup:code            # first run; or setup:install
./build/vibe --demo --page "review:~/Vibe/harbor"
```

**This repository is public.** Never use a real private repository's name, picture or path in the demo, tests, docs or screenshots.

## Tests

| File | What |
|---|---|
| `finding_tests` | Remote addresses, matching clones, README pictures, run commands, secrets, reading `gh` and Docker |
| `working_tests` | Cloning, name conflicts, moving with undo, committing, pushing, pulling, all with temp folders and bare repositories |
| `window_tests` | The real window in demo mode at several sizes and list lengths, keyboard and mouse, theme, translations. Any QML warning fails |
| `cli_tests` | The program without a display, with a fake `gh` |
| `installer_test.sh` | `install.sh` and `uninstall.sh` |

Tests never use the real home (`VIBE_HOME`), GitHub or Docker.

## Text and translations

Wrap every visible text in `qsTr()` or `tr()`, and counted ones as `qsTr("%Ln files", "", n)`. Then run `bin/i18n`: it rewrites `src/i18n/en.json` from the sources and says which counted text needs its singular. The other catalogs may lack a text; it shows in English. `bin/i18n --missing` prints what each lacks.

## Releasing

1. Change the version in `CMakeLists.txt`, commit, push, and wait for CI.
2. `git tag v1.2.3 && git push origin v1.2.3`

`release.yml` runs the tests, builds x86_64 and aarch64 on Debian 12, and publishes them with the source and `SHA256SUMS`. The installer finds the newest release by itself.

## Trying the real thing

The demo changes nothing, so it can't show whether an action works. Before a release, use Vibe on a throwaway repository with a
home of its own: set `HOME`, `XDG_CONFIG_HOME`, `XDG_CACHE_HOME`, `XDG_STATE_HOME` and `XDG_DATA_HOME` to a temp folder and
`GH_CONFIG_DIR=~/.config/gh`, then clone, commit, push, move, undo, make a new project and start it. For starting projects, link
`.config/systemd/user` in the temp home to the real one. This found what the tests had missed in 0.1.0: the buttons on messages did
nothing, and New project made `name/name`.
