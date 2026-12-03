# No Return online co-op for TLOU Part II

An unofficial plugin that lets two PCs play one **No Return** run of *The Last of Us Part II Remastered* together, each on their own screen. P1 hosts the run and the enemies; P2 joins with their own character over LAN or a private VPN.

Inside the code, the plugin and its files are called "Standalone" (`NoReturnStandalone.asi`), because it began as the version that runs without the local co-op mod. The name is kept so existing installs and saved test data still work.

**Status:** experimental. Current revision **r215**. Joining, movement, player animation and infected fights work, and the open problems are being worked on. See [docs/STATUS.md](docs/STATUS.md). Humans are not yet in scope.

**Game version:** 1.6.10721.105 only. You need your own copy of the game.

## Contributing

Contributions are welcome, including work done with an AI assistant. Start with **[AGENTS.md](AGENTS.md)**. It has the rules, layout and build steps, and links the design notes. Claude Code reads it through `CLAUDE.md`; Codex and other tools read `AGENTS.md` directly.

```powershell
.\fetch-minhook.ps1
.\Build.ps1 -Python python -RetailExecutable "<game folder>\tlou-ii.exe"
```

## Playing

Build it, or use a released package, then follow the install and test steps in `README.txt`. Both PCs need the same build.

## License

GPL-3.0 ([LICENSE.txt](LICENSE.txt)). Third-party code is listed in [THIRD_PARTY.md](THIRD_PARTY.md).

Not affiliated with Naughty Dog or Sony Interactive Entertainment.
