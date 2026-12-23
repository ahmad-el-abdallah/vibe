# Interface

`Main.qml` holds the shortcuts, the page switch and the questions; every page is a file in `src/qml`. Pages are loaded the first time they are shown and then kept, so they remember their place.

- **Pages:** `ProjectsPage`, `GitHubPage`, `ProjectPage`, `RunningPage`, `ThreadsPage`, `ContainersPage`, `LogsPage`, `BackupsPage`, `SettingsPage`, and `SetupPage` for the first run.
- **Questions** are `…Sheet.qml` files, opened with `window.ask("NameSheet", {…})`.
- **Own components**, on top of the Basic style: `AppButton`, `AppField`, `AppMenu`, `Dropdown`, `Tabs`, `Toggle`, `Words` (all text; plain, elided), `Heading`, `Glyph` (icons), `Picture`, `RowList`, `Sheet`.

## Design rules

- Quiet and flat: one accent colour, thin dividers, no gradients, glows, emoji or decorative badges. Real project pictures are the only decoration.
- One main (accent) button per area.
- Yellow means "you should look at this", red means "broken". Colour never stands alone; there is always a word.
- Labels are short and plain. An error says what happened and what to do next.
- Every state is designed: empty, loading, offline, error, very long names.
- Works from 900 × 600 to 4K; under 1060 px the sidebar shows only icons.

Colours come from `Theme` by what they are for (`theme.side`, `panel`, `field`, `button`, `line`, `dim`, `good`, `warning`, `bad`). A test checks that text reaches a contrast of 4.5 on Vibe's own light and dark palettes. `theme.plate(tint)` is the flat plate behind a project's picture. Corners are multiplied by `theme.round`, which is 0 to 1.6 when the user picks "Match my windows".

## Traps already met

- A file that imports `QtQuick.Controls` gets *Controls'* `Page` and `Label` instead of a local file with that name. That is why ours are `ScrollPage` and `Words`.
- Qt 6.4: `Overlay` must come from `QtQuick.Templates` (`T.Overlay`), and there is no `palette.accent`. `ci/test.sh` on Debian 12 catches such things.
- A popup's `y` moves when it is pushed into the window, so its `height` must not depend on `y`.
- Popups don't inherit `LayoutMirroring`; it is set on their content.
- Compiled QML caches only match one Qt version, so the QML ships as source inside the binary.
