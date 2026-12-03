# Guide for AI coding assistants and contributors

Read this file before changing anything. Then read [docs/STATUS.md](docs/STATUS.md), which has the latest state, newest first.

## What this is

This is an online co-op plugin, loaded by Ultimate ASI Loader (`winmm.dll`), for *The Last of Us Part II Remastered* on PC. Two PCs play one **No Return** run together, each with its own screen, camera and controls. The current revision is **r215**.

**Naming:** the code, plugin, status files and notes call it **Standalone** (`NoReturnStandalone.asi`, `NoReturnStandalone.status.json`, `standalone-r215`). It began as the version that runs without the local co-op mod, unlike the earlier online builds. Keep these names: installers, peers and saved test data depend on them.

- **Pinned game build:** 1.6.10721.105, `tlou-ii.exe` SHA-256 `5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31`. Every address (RVA) and byte pattern in `src/` belongs to that binary. Never guess one: confirm it in the retail executable. `Build.ps1 -RetailExecutable` checks the hook sites against your copy.
- **Network:** P1 hosts and P2 joins with JOIN RUN over LAN or a private VPN, on UDP 28772 and 28773. The two channels are authenticated with a per-attempt key (`src/session.inl`).
- **Current goal:** infected fights should look and resolve the same on both screens, as in Vestige No Return Co-op v1.1. Humans come later. The backlog is in [docs/GOAL.md](docs/GOAL.md).

## Rules every change must follow

**Authority.** One PC decides each event, and the other plays the result:

| Event | Decided on | Other PC |
|---|---|---|
| Spawn, identity, wave credit | host | creates the matching copy |
| Chase movement | host | feeds host positions into the game's navigation step |
| Enemy attack on a player (windup, strike, contact, dodge window) | that player's PC | starts the same native move with the owner's two input frames |
| A player's own move (swing, dodge, finisher) and its target | that player's PC | plays it against the same enemy; never re-chooses the target |
| A player's hit on an enemy | attacker's PC | host applies health once and ignores its copy's own hit |
| Death | whoever lands the kill; held while a paired move still plays | plays the death |

- Never move the local, physical player from remote data. Never take an enemy out of the local player's own fight.
- **Compatibility:** older peers must keep working. Put new message content behind a capability, as r159 did with capability 11.
- **Animation:** replicate it the way Twelve Weeks does (`src/third_party/twelve_weeks_anim`, ported). Ask the maintainers before you deviate. Earlier deviations caused regressions.
- **Generic over per-case:** prefer one mechanism for every action, as Vestige does, over adding entries for single moves.
- **No full skeleton frames:** don't make replication depend on sending complete skeleton poses.
- **No hotkeys:** testers don't press keys mid-session, so diagnostics must trigger themselves.
- **Hot paths:** readers that run every frame must not query memory pages (`VirtualQuery` and similar). r210 did, and the frame rate collapsed; r213 put the readers back. Use the plugin's protected reader.
- **Report evidence honestly:** say whether a result came from offline fixtures or from play on two PCs, and keep the two apart.
- **Leave the game alone:** tools must never launch, attach to or close the game. The build runs at idle priority and is safe while the game runs. Installing needs the game closed.

## Layout

| Path | What it is |
|---|---|
| `src/` | The plugin. Entry point `src/standalone.cpp`, which includes the `.inl` parts (`session.inl` for joining and run channels, `hub.inl` for the hideout, and so on). [docs/SOURCE-MAP.md](docs/SOURCE-MAP.md) lists each file's first comment. |
| `src/world-sync`, `src/run-join`, `src/native-join-run`, `src/action-follow` | Code carried over from the earlier online builds |
| `method6/src/` | The subset of the older Method6 online source that `src/` still includes |
| `src/third_party/twelve_weeks_anim/` | Twelve Weeks animation code, adapted (GPL-3.0) |
| `src/third_party/minhook/` | MinHook. `hook.c` and `MinHook.h` carry our call-hook extension. Get the rest with `fetch-minhook.ps1`. |
| `tests.cpp`, `tests_*.hpp/.cpp/.inl` | Offline fixtures. `tests.cpp` includes each file and calls it from `main`. |
| `tools/` | Assembly fixtures, the loopback test, trace readers and the freeze-capture helper |
| `tools/evidence/` | `session_digest.py`, which collects and summarises a closed two-PC session. Its PC paths are placeholders. |
| `Install-Standalone.ps1`, `Set-Runner-Practice.ps1`, `README.txt` | Installer, practice switch and the player-facing notes for each revision |

## Build and test

Requirements: Windows x64, Visual Studio 2022 C++ tools with MASM, a Windows SDK and Python 3.10 or later.

```powershell
.\fetch-minhook.ps1
.\Build.ps1 -Python python -RetailExecutable "<game folder>\tlou-ii.exe"
```

This builds `build\NoReturnStandalone.asi` and runs every fixture, including two-process UDP loopback tests with simulated game objects. Any failing check stops the build. Retail-image checks need your own copy of the pinned executable.

A change usually comes with:

1. **A fixture:** add `tests_<topic>.hpp`, include it in `tests.cpp` and call it from `main`. Print one unique `PASS ...` line.
2. **A full build:** run `Build.ps1` until it passes.
3. **A pull request:** say what changed, which checks ran, and what still needs a two-PC play session.

Maintainers number releases (`rNNN`). For a release they update `README.txt` (first line and a short paragraph), `standalone-rNNN` in `src/standalone.cpp` (1x) and `src/session.inl` (2x), and `Install-Standalone.ps1`, adding the previous plugin's SHA-256 to `$previousBuilds`. Don't bump versions in an ordinary pull request.

## Playing a test build

Both PCs need the same build. Close the game and run:

```powershell
.\Install-Standalone.ps1 -GameDirectory "<game folder>"
```

The host starts a Standard run; the guest picks JOIN RUN and types the host's address. After both games close, each game folder holds `NoReturnStandalone.status.json`, `NoReturnStandalone.movement.json` and diagnostic files. Compare them from the same session, or adapt `tools/evidence/session_digest.py`. Check the latest test plan in [docs/TEST-PLAN.md](docs/TEST-PLAN.md).

## Where the knowledge is

| File | Content |
|---|---|
| [docs/STATUS.md](docs/STATUS.md) | Live state: latest builds, play results and reviews, newest first |
| [docs/GOAL.md](docs/GOAL.md) | Backlog and the analysis of each play session |
| [docs/HISTORY.md](docs/HISTORY.md) | One entry per revision, with findings |
| [docs/TECHNIQUES.md](docs/TECHNIQUES.md) | Replication approaches that worked and failed |
| `README.txt` | What each revision changed, for players |

These notes were written during development, mostly by Claude and Codex. They name private evidence and report files that are not in this repository. "PC1" is the usual host and "LAN" the usual guest. Treat a claim as a lead and check the code.
