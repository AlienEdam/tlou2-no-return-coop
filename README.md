# No Return online co-op for TLOU Part II

An unofficial plugin that lets two PCs play one **No Return** run of *The Last of Us Part II Remastered* together, each on their own screen. P1 hosts the run and the enemies; P2 joins with their own character over a direct internet connection, LAN or a private VPN.

**Status:** experimental. Infected encounters are in a great state and human encounters in a good state; dogs aren't replicated yet. Bloaters, the Infected Infestation and the Rattler's Captain are tested; other bosses aren't yet. Details and open problems: [docs/STATUS.md](docs/STATUS.md).
**Game version:** PC 1.6.10721.105 only. You need your own copy of the game.

## Features

- **One run, two characters.** Standard or Custom runs; the guest picks their own character and outfit and shares the host's seed, difficulty, custom options, encounter board and hideout.
- **See your partner.** Movement, animations, weapon switches, flashlight, inventory and footsteps, with the game's own animations and sounds.
- **Fight together.** Infected and human encounters with guns, melee and throwables. Dodges, grabs, stuns, finishers and kills show on both screens with the game's blood and wound effects.
- **Encounter scaling.** Encounters raise their enemy limits for two players, using the host's settings.
- **Down and revive.** 30 seconds to revive your partner, then 20, then 10; the windows reset every encounter.
- **Partner grab rescue.** Break an infected's grab on your partner with melee, like your AI companion does.
- **Hostage grabs.** Your partner sees your hostage and can shoot it; a knee shot from one player can set up a grab for the other.
- **Holdout, marking and shared pickups.** Holdout waves work in co-op, both players hear the marking callout, and a picked-up item disappears for both and goes to the player who took it.
- **Co-op scoreboard and shared world.** The encounter results show both players' stats; doors and breaking glass match on both PCs.

## Play

Use the same build on both PCs for short invites. Close the game, then from a release folder:

```powershell
.\Install-Standalone.ps1 -GameDirectory "<game folder>"
```

1. The host selects **INVITE**, shares the copied code privately and enters the hideout.
2. The guest selects **JOIN RUN** and types the code with its dash or pastes it. The formatted code starts the connection automatically. For ten characters without the dash, confirm with **JOIN**. Select **CANCEL JOIN** to stop looking. Pick a character as usual.

Starting or resuming a run keeps a pending invite active. The short code lasts up to four hours while hosting. A guest can rejoin with the same code after a temporary outage.

An r525 guest can paste an r521 host's full **DH1** invite. For an r521 guest or a guest who cannot reach the invite services, the r525 host presses **Ctrl+F** in the **INVITE** dialog to show and copy the full **DH1** code. Press **Ctrl+F** again to return to the short code. If short invites are unavailable, share the full **DH1** code shown instead. When a warning opens automatically or a displayed code changes on its own, press **Ctrl+C** to copy it. If the guest then sees a **DR1** reply, the host pastes it with **Ctrl+V** in the hideout. For LAN or VPN, enter the host's IPv4 address in **JOIN RUN**. The existing **COPY JOIN CODE** option also works.

### Direct invite privacy

Anyone with the code can try joining. Both PCs use STUN to learn their public UDP address and port. While waiting for a guest or joining, the plugin uses HTTPS to exchange encrypted setup messages through ntfy.sh and ntfy.adminforge.de. Each service sees the source IP, request timing, a derived topic and encrypted message data that it can cache. The code, peer addresses and game ports stay out of the cleartext messages. The peers learn each other's address and port. Gameplay travels directly between PCs. Some routers block direct connections even after both PCs try.

## Contribute

Read **[AGENTS.md](AGENTS.md)** first; it is written for people and for AI assistants. Build with:

```powershell
.\fetch-minhook.ps1
.\Build.ps1 -Python python -RetailExecutable "<game folder>\tlou-ii.exe"
```

## License

GPL-3.0 ([LICENSE.txt](LICENSE.txt)). Third-party code: [THIRD_PARTY.md](THIRD_PARTY.md). Not affiliated with Naughty Dog or Sony Interactive Entertainment.
