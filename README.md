# No Return online co-op for TLOU Part II

An unofficial plugin that lets two PCs play one **No Return** run of *The Last of Us Part II Remastered* together, each on their own screen. P1 hosts the run and the enemies; P2 joins with their own character over a direct internet connection, LAN or a private VPN.

**Status:** experimental. Infected encounters are in a great state and human encounters in a good state. Bloaters, the Infected Infestation and the Rattler's Captain are tested; other bosses aren't yet. Details and open problems: [docs/STATUS.md](docs/STATUS.md).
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

## Install

Do this on both PCs, with the same version of the mod.

1. Close the game.
2. Download the latest build from [Releases](https://github.com/AlienEdam/tlou2-no-return-coop/releases) and extract it.
3. Copy `NoReturnCoop.asi` and `winmm.dll` into the game folder, next to `tlou-ii.exe`. `winmm.dll` is the loader that starts the mod.
4. If Windows asks to replace `winmm.dll`, you already have a loader. Choose **Skip** to keep it. Replace it only if the mod does not start.

Turn off other co-op mods. There is no installer and no settings file to edit.

**Uninstall:** delete `NoReturnCoop.asi` and the `NoReturnCoop` folder. If no other mod needs the loader, delete `winmm.dll` too.

## Host and join

1. The host selects **HOST** in the No Return menu and sends the code to their friend privately.
2. The friend selects **JOIN**, pastes the code and picks a character.
3. Both players arrive in the host's hideout. The host picks the encounter from the board.

On the same network, the friend can type the local IP address and port shown on **HOST** instead of the code.

You normally don't need to forward ports. The mod tries to open them on the host's router by itself.

| Problem | What to do |
|---|---|
| **MOD VERSION MISMATCH**, or a correct code is rejected | Install the same version on both PCs, then host again. Older versions use different codes. |
| The code is incorrect or has expired | Ask the host for a fresh code. |
| A friend on your network can't join you | Allow the game through Windows Firewall on your PC. |

**If there's still no connection**, try these in order. Some routers block direct connections, and there is no relay server.

1. Let the other player host.
2. Turn on UPnP in the host's router settings.
3. Forward UDP ports **28772** and **28773** to the host's PC. This won't help if the host's internet provider shares one public address between customers (CGNAT).
4. Use the same LAN or a private VPN.

### Number of enemies

Co-op runs have twice the normal enemies and boss health. To change this, the host creates `NoReturnCoopEncounters.ini` next to `tlou-ii.exe` and restarts the game:

```ini
[Encounters]
CaptureEnemies=1
AssaultEnemiesPerWave=1
HoldoutEnemiesPerWave=1
HuntedSpawnRate=1
HuntedActiveEnemyCap=1
BossHealth=1
```

1 is the normal game, up to 8. A line you leave out stays at 2. The host's values apply to both players.

### Privacy

Anyone with the code can try to join, so share it privately. The two PCs connect directly and learn each other's IP address. To find each other they use public STUN servers and send encrypted setup messages through ntfy.sh and ntfy.adminforge.de. Those services can see your IP address and when you connected.

The mod does not upload crash reports unless you turn that on and give it a destination yourself.

## Report a bug

Recordings are off by default. To record a session, create `NoReturnCoop.ini` next to `tlou-ii.exe` and restart the game:

```ini
[NoReturnCoop]
TraceEnemyMotion=1
TraceCombatHistory=1
TraceCombatDecisions=1
TracePlayerMovement=1
TraceJoinTransport=1
TraceStatus=1
```

Everything is saved in `NoReturnCoop\logs` in the game folder; a long session can take about 250 MB. The mod never deletes these files. Set the values to 0 or delete the file to stop recording, then [open an issue](https://github.com/AlienEdam/tlou2-no-return-coop/issues) with the logs from both PCs. Remove join codes, IP addresses and names first.

## Contribute

Read **[AGENTS.md](AGENTS.md)** first; it is written for people and for AI assistants. Build with:

```powershell
.\fetch-minhook.ps1
.\Build.ps1 -Python python -RetailExecutable "<game folder>\tlou-ii.exe"
```

## Credits

**A huge thank you to Cyan Pinniped**, who spent countless hours testing this mod with me. Co-op can't be tested alone, and they kept coming back for another run, bugs and all. This mod is much better because of their time and patience.

## License

GPL-3.0 ([LICENSE.txt](LICENSE.txt)). Third-party code: [THIRD_PARTY.md](THIRD_PARTY.md). Not affiliated with Naughty Dog or Sony Interactive Entertainment.

Feel free to use this code in your own projects. If you do, a credit and a link back here would be appreciated!
