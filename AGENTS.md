# Guide for contributors and AI assistants

Read this, then [docs/DESIGN.md](docs/DESIGN.md) (how it works) and [docs/STATUS.md](docs/STATUS.md) (what is open).

## Project

`NoReturnCoop.asi` is a plugin, loaded by Ultimate ASI Loader (`winmm.dll`), that lets two PCs play one No Return run of *The Last of Us Part II Remastered*. Use `NoReturnCoop.*` for live files and `NoReturn-Coop-<revision>.zip` for packages. The INI section is `[NoReturnCoop]`. Keep the `standalone-rNNN` build ID and accept legacy evidence names when reading archives.

**Pinned game:** PC 1.6.10721.105, `tlou-ii.exe` SHA-256 `5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31`. Every address in `src/` belongs to that binary. Never guess one: confirm it in the executable and pin it in `src/retail_pins.hpp`.

## Rules

- **Authority:** follow the table in [docs/DESIGN.md](docs/DESIGN.md). One PC decides each event. Never move the local player from remote data.
- **Compatibility:** use matching builds on both PCs. Put new message content behind a capability flag.
- **Animation:** replicate it the way Twelve Weeks does (`src/third_party/twelve_weeks_anim/`). Discuss before deviating.
- **Generic over per-case:** one mechanism for every action, not entries for single moves.
- **No full skeleton poses on the wire.**
- **No hotkeys:** testers don't press keys mid-session, so diagnostics trigger themselves.
- **Hot paths:** code that runs every frame must not query memory pages.
- **Evidence:** say whether a result comes from the offline tests or from two-PC play.
- **Leave the game alone:** tools never launch, attach to or close the game.
- **Keep it compact:** no revision numbers in new file or folder names, no copies of old versions, no history in comments. Git holds the history.

## Layout

| Path | Content |
|---|---|
| `src/` | The plugin. Entry point `standalone.cpp`, which includes the `.inl` parts (`session.inl` joining and channels, `hub.inl` hideout). Files are named by topic: `enemy_*`, `player_*`, `partner_*`, `melee*`, `paired_*`, `bystander_*`, `audio*`, `tw_player_*`, ... |
| `src/lib/` | Shared code carried over from the earlier online builds: `run-join/` (JOIN RUN, board import), `join-run/` (network), `enemy/`, `combined/`, `action-follow/`, and `method6/` (the older online mod's code that `src/` still uses) |
| `src/third_party/` | Twelve Weeks animation code (adapted, GPL-3.0) and MinHook (`hook.c` and `MinHook.h` modified; the rest comes from `fetch-minhook.ps1`) |
| `tests/` | Offline tests. `main.cpp` includes each test file and runs it; each prints one `PASS ...` line |
| `tools/` | Assembly fixtures, loopback and trace tools, freeze capture; `tools/evidence/` for two-PC session reports |
| `Build.ps1`, `Install-Coop.ps1`, `Set-Runner-Practice.ps1`, `README.txt` | Build and test, installer, practice-room switch, player notes |

## Build and test

Windows x64, Visual Studio 2022 C++ tools with MASM, a Windows SDK, Python 3.10+.

```powershell
.\fetch-minhook.ps1
.\Build.ps1 -Python python -RetailExecutable "<game folder>\tlou-ii.exe"
```

The script builds `build\NoReturnCoop.asi` and runs every test, including two-process UDP loopback tests with simulated game objects. Any failure stops it. The retail-image checks need your own copy of the pinned executable.

## Changes

1. Branch from `main`; one topic per pull request.
2. Add or extend a test in `tests/<topic>.hpp`, include it in `tests/main.cpp` and print a unique `PASS` line.
3. `Build.ps1` must pass. In the pull request say what changed, which checks ran and what needs a two-PC session.
4. Update `docs/STATUS.md` or `docs/DESIGN.md` when a fact there changes. Replace outdated text; don't append history.

Maintainers set the release number in `VERSION`. A version bump changes only that file. `Build.ps1` generates the plugin header in `build/`. The release packager stamps `@VERSION@` in the player README and PowerShell scripts, and carries forward the verified parent plugin hashes for upgrades. The embedded Git source archive keeps the templates.
