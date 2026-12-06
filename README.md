# No Return online co-op for TLOU Part II

An unofficial plugin that lets two PCs play one **No Return** run of *The Last of Us Part II Remastered* together, each on their own screen. P1 hosts the run and the enemies; P2 joins with their own character over LAN or a private VPN.

**Status:** experimental. Joining, movement, player animation, infected fights, revives and shared encounter results work; problems are listed in [docs/STATUS.md](docs/STATUS.md). Human enemies are not covered yet.
**Game version:** PC 1.6.10721.105 only. You need your own copy of the game.

## Play

Both PCs need the same build. Close the game, then from a release folder:

```powershell
.\Install-Standalone.ps1 -GameDirectory "<game folder>"
```

The host starts a Standard run. The guest picks **JOIN RUN**, types the host's LAN or VPN IPv4 address and picks a character. UDP ports 28772 and 28773 must be reachable.

## Contribute

Read **[AGENTS.md](AGENTS.md)** first; it is written for people and for AI assistants. Build with:

```powershell
.\fetch-minhook.ps1
.\Build.ps1 -Python python -RetailExecutable "<game folder>\tlou-ii.exe"
```

## License

GPL-3.0 ([LICENSE.txt](LICENSE.txt)). Third-party code: [THIRD_PARTY.md](THIRD_PARTY.md). Not affiliated with Naughty Dog or Sony Interactive Entertainment.
