# No Return online co-op for TLOU Part II

An unofficial plugin that lets two PCs play one **No Return** run of *The Last of Us Part II Remastered* together, each on their own screen. P1 hosts the run and the enemies; P2 joins with their own character over a direct internet connection, LAN or a private VPN.

**Status:** experimental. Joining, movement, player animation, infected fights, revives and shared encounter results work; problems are listed in [docs/STATUS.md](docs/STATUS.md). Human enemies are not covered yet.
**Game version:** PC 1.6.10721.105 only. You need your own copy of the game.

## Play

Use the same build on both PCs for short invites. Close the game, then from a release folder:

```powershell
.\Install-Coop.ps1 -GameDirectory "<game folder>"
```

1. The host selects **INVITE**, shares the copied code privately and enters the hideout.
2. The guest selects **JOIN RUN** and types the code with its dash or pastes it. The formatted code starts the connection automatically. For ten characters without the dash, confirm with **JOIN**. Select **CANCEL JOIN** to stop looking. Pick a character as usual.

Starting or resuming a run keeps a pending invite active. The short code lasts up to four hours while hosting. A guest can rejoin with the same code after a temporary outage.

An r525 guest can paste an r521 host's full **DH1** invite. For an r521 guest or a guest who cannot reach the invite services, the r525 host presses **Ctrl+F** in the **INVITE** dialog to show and copy the full **DH1** code. Press **Ctrl+F** again to return to the short code. If short invites are unavailable, share the full **DH1** code shown instead. When a warning opens automatically or a displayed code changes on its own, press **Ctrl+C** to copy it. If the guest then sees a **DR1** reply, the host pastes it with **Ctrl+V** in the hideout. For LAN or VPN, enter the host's IPv4 address in **JOIN RUN**.

### Direct invite privacy

Anyone with the code can try joining. Both PCs use STUN to learn their public UDP address and port. While waiting for a guest or joining, the plugin uses HTTPS to exchange encrypted setup messages through ntfy.sh and ntfy.adminforge.de. Each service sees the source IP, request timing, a derived topic and encrypted message data that it can cache. The code, peer addresses and game ports stay out of the cleartext messages. The peers learn each other's address and port. Gameplay travels directly between PCs. Some routers block direct connections even after both PCs try.

### Updates

Once per launch the plugin asks GitHub whether a newer release exists. GitHub sees the IP address and the time. If there is one, the No Return page offers **UPDATE** or **LATER**; nothing is downloaded before **UPDATE**. Every update is signed, and the plugin refuses a file with a wrong signature or hash. The previous version is kept as `NoReturnCoop\update\NoReturnCoop.previous`. Set `UpdateCheck=0` in `NoReturnCoop.ini` to turn the check off.

## Contribute

Read **[AGENTS.md](AGENTS.md)** first; it is written for people and for AI assistants. Build with:

```powershell
.\fetch-minhook.ps1
.\Build.ps1 -Python python -RetailExecutable "<game folder>\tlou-ii.exe"
```

## License

GPL-3.0 ([LICENSE.txt](LICENSE.txt)). Third-party code: [THIRD_PARTY.md](THIRD_PARTY.md). Not affiliated with Naughty Dog or Sony Interactive Entertainment.
