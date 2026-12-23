# Installer

`install.sh` is one file that works through `curl … | bash`. It runs as the user; `sudo` is only for packages. `tests/installer_test.sh` runs it on made-up homes and a made-up release, `ci/distro-test.sh IMAGE` in real containers.

Order: check the distribution's Qt (older than 6.4 stops here, before anything changes) → folder → folder icon → GitHub CLI and git → the app → check.

- **The binary** is built on Debian 12 and checked against `SHA256SUMS`. It is started once offscreen (`vibe --selftest`); only if that fails are Qt packages installed. If it still can't run (musl, another processor) it is built from the release's source.
- **Another `vibe`** anywhere on `PATH`, or a file of that name that is not ours, is left alone, and ours becomes `vibe-app`.
- **Uninstalling** removes the files listed in `~/.local/share/vibe/installed`. The Vibe folder is never touched, so a `.directory` file in it stays, and with it the small folder icon it names.

## Folder icons

| File manager | How |
|---|---|
| Folio (Omarchy) | A plugin in `~/.local/share/folio/plugins/vibe`. One that is there already is never changed |
| GNOME Files, Nemo | `metadata::custom-icon-name` |
| Caja | `metadata::custom-icon`, an address: it does not know icon names |
| Dolphin, PCManFM-Qt | `Icon=` in the folder's `.directory` file, keeping the rest of it |
| Thunar 4.22 and newer | `metadata::thunar-custom-icon-name` |
| Older Thunar, PCManFM | They can't show one, so the folder becomes a sidebar bookmark, and the installer says so |

An icon the user already chose is kept.

## CoolPilot

CoolPilot's backend runs as root, so its **Set up Vibe** page opens the installer in a terminal in the user's own session. It passes `--folder`, `--no-folder-icon` and `--source`, and follows `setup.status` (`running`, `ok`, `failed`) and `install.log`. It uses `~/Documents/vibe/install.sh` when that exists, otherwise the one on GitHub. If you change these files or options, change `backend/coolpilot/vibe_app.py` in CoolPilot too.
