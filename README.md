<p align="center"><img src="share/vibe.svg" width="112" alt="Vibe"></p>

<h1 align="center">Vibe</h1>

<p align="center">All your GitHub repositories and the projects on your computer, in one light, native Linux app.</p>

![The projects page: the last project worked on, what needs attention, and every project with its picture](docs/images/projects.png)

Vibe signs in through GitHub's own tool, `gh`, lists every repository you have, and clones them into `~/Vibe`. From there it opens, runs and backs up your projects. It is one small C++ and Qt 6 program: no browser inside, no server, no account of its own.

## Install

```sh
curl -fsSL https://raw.githubusercontent.com/ahmad-el-abdallah/vibe/main/install.sh | bash
```

It installs for you alone, in `~/.local`, and asks for `sudo` only when a system package is missing. Running it again updates or repairs. It works on Arch, Debian 12, Ubuntu 24.04, Fedora, openSUSE and Alpine, and on anything newer with Qt 6.4 or later; it also knows Void's package manager.

If you use [CoolPilot](https://github.com/ahmad-el-abdallah/coolpilot), its **Set up Vibe** page does the same.

Then type `vibe`, or open it from your app menu. To look around first with invented projects: `vibe --demo`.

<details>
<summary>Options, another program named <code>vibe</code>, and removing it</summary>

Options go after `bash -s --`:

| Option | |
|---|---|
| `--folder DIR` | where clones go, instead of `~/Vibe` |
| `--no-folder-icon` | leave the folder's icon alone |
| `--source [DIR]` | also clone Vibe's own code, into `~/Documents/vibe` |
| `--name NAME` | call the command something else |
| `--build` | build from source instead of using the ready-made program |

If another program is already called `vibe`, it is never touched: the installer offers `vibe-app` instead.

`bash ~/.local/share/vibe/uninstall.sh` removes exactly what was installed. Your projects and the Vibe folder stay.

</details>

## What it does

**Your repositories.** Every repository you own, plus shared ones behind a filter, with its README picture and where it is on this computer. Clones that already exist somewhere else are found and opened from there. Several clone at once, with real progress.

![The GitHub page: every repository, and where it is on this computer](docs/images/github.png)

**Each project.** Its README pictures, commits, AI threads, containers, checks, notes and saved commands. **Start working** opens the app, your AI tool and a terminal together; on Hyprland it places them on a workspace of their own.

![A project's page](docs/images/project.png)

**What is running.** Ports, CPU, memory and live logs of projects and their containers, from Docker Compose, Podman, systemd or a plain command. A command found in a project is shown first and runs only after you agree.

![Running projects, their containers and their logs](docs/images/running.png)

**Backups.** Everything that exists only on this computer: branches never pushed, uncommitted files, stashes, folders without git. Before anything leaves, Vibe looks for passwords, keys and files too large for GitHub.

![Backups: what is at risk, and the changes of one project](docs/images/backups.png)

And also:

- **Move to Vibe** moves an existing clone after checking what uses it, leaves a link behind, and can be undone.
- **Any run command.** Vibe finds how most projects run; for the others, write the command on the project's page. What has no command shows nothing to start.
- **Delete** a project from its menu: the folder goes to the trash after a look at what is only there, and the repository on GitHub too if you say so.
- **New project** makes a folder with git, a README and a `.gitignore`, and a private GitHub repository if you like.
- **AI tools:** T3 Code, Claude Code, Codex or OpenCode, whichever is installed. Without one, these buttons are not there.
- **Follows your desktop:** light or dark, the Omarchy theme and language live, and reduced motion. English, Danish, German and Arabic.

## What it never does

- It never reads, stores or logs your GitHub token. `gh` keeps the sign-in.
- It never overwrites a folder, forces a push, resets, cleans or stashes, and it never removes a Docker volume.
- It never deletes a folder for good: it goes to the trash, with an Undo. It deletes a repository on GitHub only if it is yours and you type its name.
- It never runs anything from a project by itself.

## Shortcuts

| Keys | |
|---|---|
| `Ctrl` `K` | Search projects, repositories, commands and settings |
| `Ctrl` `N` | New project |
| `Ctrl` `R` | Refresh |
| `/` | Filter this page |
| `Ctrl` `1` to `7` | Projects, GitHub, Running, AI threads, Containers, Logs, Backups |
| `Ctrl` `,` | Settings |
| `Enter`, `Space` | Open what is selected, start working on it |
| `Menu` | More for what is selected |
| `Esc` | Close or go back |
| `?` | Every shortcut |
| `Ctrl` `Q` | Close Vibe |

## Command line

These need no display. `list` and `doctor` also take `--json`.

```
vibe list                repositories and projects, and where they are
vibe clone <repo>        clone a repository into the Vibe folder
vibe open <project>      open the window on a project
vibe start <project>     start a project (--yes accepts a new command)
vibe stop <project>      stop it
vibe folder [DIR]        show or change where new clones go
vibe doctor              check that everything Vibe needs is here
```

## Building it

```sh
bin/build            # needs CMake, a C++20 compiler and Qt 6.4 or newer
./build/vibe --demo
bin/test
```

How it is put together is in [docs/](docs/README.md).

## License

[MIT](LICENSE). The Inter font has its own [license](src/fonts/OFL.txt).
