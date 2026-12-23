# Limitations

What Vibe can't do, and what was not seen with our own eyes. Update this file when one of them changes.

## Can't do

- **Folder icons in every file manager.** Thunar before 4.22 and PCManFM (GTK) can't show one. The installer adds a sidebar bookmark there and says so.
- **Open a thread inside T3 Code's window.** Its Linux app can't be opened on a thread, so Vibe opens the thread's web address.
- **Change a project's path in T3 Code.** After a move, the link at the old path keeps its threads working. Without the link they lose the project.
- **Bring back a repository deleted on GitHub.** GitHub itself often can, for 90 days, in the account's settings. The folder's Undo works until Vibe closes; after that, use the file manager's trash.
- **Place windows outside Hyprland.** "Start working" opens the app, the AI tool and the terminal on every desktop, but only Hyprland gets them arranged on a workspace.
- **Know how far behind a branch is without asking GitHub.** Vibe never runs `git fetch`, so "behind" is as fresh as the last refresh, and is unknown for remotes that are not on GitHub.
- **Run projects as services without systemd.** They still start, but "Start with the computer" is hidden.
- **Sign in to GitHub Enterprise.** Only github.com is supported.

## Tested only by command

- **Nautilus, Nemo, Caja, Dolphin, PCManFM-Qt and Thunar.** The installer test checks the exact command or file each gets, from their source and documentation. Only Folio was seen showing the icon.
- **GNOME, KDE and Xfce.** Vibe was seen on Hyprland. In the containers of the other distributions it draws its window offscreen (`vibe --selftest`).
- **Void Linux (xbps).** Its package names come from its package list; no container test runs there.
- **aarch64.** The release is built and tested on GitHub's ARM machines, never on a real ARM desktop.
