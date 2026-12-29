# Other launchers (RecompLauncher, Quiver)

`recomplauncher.json` at the repository root tells [RecompLauncher](https://github.com/elripalda/RecompLauncher) and
[Quiver](https://github.com/QuiverLauncher/quiver-launcher) how to set up and start the engine. It ships at the top of
every release archive (`cmake/Distribution.cmake`); neither launcher gets it from the repository alone in all cases.
The format is RecompLauncher's `docs/DEVELOPERS.md`; its schema is
`https://recomplauncher.com/schema/recomplauncher.json`.

## What the engine does for them

- **One game from its install folder.** `--variant <choc1|choc2|choc3|choc3-reforged|greatcc> --install-dir <folder>`
  resolves the folder as the game finder does (a Windows install, a Mac `.app`, or one level above either), checks that
  it holds that game and boots it. A folder that does not, or `--variant` with no folder at all, exits 20, which `exit_codes` turns into the launcher's
  message; the engine shows none of its own, and never the finder.
- **No switcher.** Such a run has no badge and no Ctrl+Shift+G: choosing a game is the launcher's job.
- **The finder, not the last game.** With the data folder set, a run that names no game (Quiver's "use the app's own
  launcher", RecompLauncher's Easy Setup skipped, a release added without the pack) shows the finder instead of booting
  the last game played.
- **One folder for everything.** When `RECOMPLAUNCHER_DATA` is set (both launchers set it), `games.cfg` lives there and
  each game saves in `<RECOMPLAUNCHER_DATA>/<leaf>` (`Chocolatier1`, `Chocolatier2`, `Chocolatier3`,
  `GreatChocolateChase`, and `Chocolatier3-Reforged` for Reforged; the leaf keeps its case on Linux). Chocolatier 3's
  two names differ from the user profile's (`Chocolatier3-Vanilla`, and `Chocolatier3` for Reforged). A player's earlier saves in the usual user folder are not
  seen there. `--userdir` still wins, and the `--import-prefs` command ignores the variable.

## The manifest

The four games are a pack (`games`), each with its own folder input and save folder. The `games` ids, the input ids and
the order and number of `saves` entries must not change once players have them: installs and save backups follow them.
Reforged is not listed. The settings are command-line options (`--fullscreen`, `--scale`, `--config enhancements=0|1`; "On" passes it too, over the finder's checkbox).
The engine does not update itself, so there is nothing to switch off.
