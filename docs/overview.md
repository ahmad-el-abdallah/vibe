# Overview

Vibe answers three questions about someone's code:

1. **What do I have?** Every GitHub repository, and whether it is on this computer.
2. **What do I want to work on?** Open it, run it, ask an AI tool about it.
3. **What would I lose?** Work that exists only on this computer.

It is one native program for Linux: C++20 and Qt 6 Quick, no browser engine, no web server, no account of its own. It must look calm and stay light.

## Rules that never bend

- **Never delete or overwrite a user's project.** Clones are made under a hidden name and renamed into place without replacing anything (`cloner.cpp`). A move refuses when the target exists, and a copy to another disk is compared byte by byte before the original goes (`mover.cpp`).
- **Never force.** No force push, `reset --hard`, `clean`, or stash anywhere in the code. Pull is fast-forward only.
- **Never remove a volume.** `docker compose down` does not exist in Vibe; `composeArguments()` has a test for it.
- **Never touch the token.** Only `gh` signs in. Vibe never runs `gh auth token`, and keeps none of the output of the sign-in except the one-time code.
- **Delete only what the user asked for, by name.** A folder goes to the trash, never away for good (`remover.cpp`). A repository on GitHub goes only when it is the user's own and its name was typed out; GitHub goes first, so a refusal leaves the folder alone.
- **No command, no button.** A project without a known way to run shows a place to write one, and nothing to start or open.
- **Never run a project's command unasked.** A cloned repository is not trusted code. The command found is shown, and the answer is remembered per project.
- **Everything from outside is plain text.** README text, repository names and git output are shown with `Text.PlainText`, never as HTML.
- **Never build a shell line** from a name, path or input. Programs get argument lists (`proc.h`).
- **Say "no passwords or keys found" only if a check really ran** (`backup::Check::ran`).
