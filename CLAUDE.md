# Vibe

Native Linux app (C++20, Qt 6 Quick) for GitHub repositories and local projects. Read `docs/README.md` first: it says which file covers what.

- Build `bin/build`, test `bin/test`, try `./build/vibe --demo`. Never start the window without `--demo` in a test, and never test on real projects: use temp folders.
- After changing any visible text run `bin/i18n`. After adding a Qt feature, check Qt 6.4 with `ci/test.sh`.
- The rules in `docs/overview.md` never bend: no overwriting, no force, no volumes removed, no token, no shell lines.
- The repository is public: no private repository names, paths or pictures anywhere.
- Keep `docs/` in step with what changes, and CoolPilot's `vibe_app.py` in step with the installer's options and status files.
- Commit messages are short and imperative.
