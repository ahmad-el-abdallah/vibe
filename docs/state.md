# State

Vibe never writes into a project, except what the user asks for: a commit, a new project's first files, an HTTPS address for a remote, or taking out a remote whose repository was just deleted on GitHub.

| Path | Contents |
|---|---|
| `~/.config/vibe/config.json` | Settings: `folder`, `aiTool`, `editor`, `corners`, `collections`, extra folders to search, hidden backups |
| `~/.config/vibe/projects.json` | Per project, by path: notes, saved commands, the run command that was agreed to (kind `none`: the user said it does not run; `typed`: it wins over an installed app), desk, collection |
| `~/.cache/vibe/repositories.json` | The last list from GitHub |
| `~/.cache/vibe/projects.json` | What was last seen on this computer |
| `~/.cache/vibe/` (pictures) | README pictures by git blob id, scaled down |
| `~/.local/state/vibe/moves.json` | Moves that can be undone |
| `~/.config/systemd/user/vibe-*.service` | Projects started by Vibe |
| `~/.local/share/vibe/setup.status`, `install.log` | The installer's report; CoolPilot reads both |
| `~/.local/share/vibe/installed` | Every file the installer made; the uninstaller removes only these |
| `$XDG_RUNTIME_DIR/vibe-<uid>.sock` | Lets a second `vibe` show the window that is open |

The cache can be deleted at any time. `VIBE_HOME` replaces the home folder for all of these; the tests use it.

Read, never written: `~/.local/state/omarchy/current/theme/colors.toml` and `~/.config/omarchy/language`.
