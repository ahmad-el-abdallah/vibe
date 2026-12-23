# Decisions

- **`gh` for everything about GitHub.** It keeps the token, handles two-factor and company accounts, and already has a package almost everywhere. So Vibe requires it, and helps to install it.
- **Clones outside `~/Vibe` stay where they are.** They are "Already cloned" and open from there. Moving is offered, never done by itself.
- **The picture is the README's first real image, or none.** Nothing is generated. Badges and drawn banners don't count, and an SVG Qt can't draw correctly counts as no picture.
- **No `git fetch` in the background.** What GitHub has comes from its API in one request. That is faster, works without the clone's own key, and changes nothing in the repository.
- **A push goes to the user's own remote.** In a fork's clone, `origin` is often someone else's.
- **Projects run as systemd user services**, so they live on without Vibe and need no watcher of its own.
- **The QML is not compiled ahead.** Start-up stays well under the target, and one binary runs on every Qt from 6.4.
- **Drawn on the integrated graphics chip.** On laptops with an NVIDIA card, `main.cpp` picks Mesa for its own window only, so the card can sleep.
- **T3 Code threads open by their web address**, because its Linux app has no way to be opened on a thread.
- **T3 Code can't change a project's path**, so a move leaves a link at the old one by default.
- **Vibe's code lives in `~/Documents/vibe`**, apart from the projects in `~/Vibe`.
- **Deleting on GitHub is allowed since 0.1.2**, because the user asked for it. It uses `gh repo delete`, which refuses when private forks would go too. The extra permission (`delete_repo`) is asked for only when it is needed.
- **A copy that stays loses the deleted remote.** Its old tracking branches would otherwise make Backups call it safely pushed.
