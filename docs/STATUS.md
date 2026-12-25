# Status

Revision **r766** (23 December 2026). This page holds the current state only: replace text when something changes, don't append history. Detailed per-build notes are in [research/status-log.md](research/status-log.md); open problems are tracked in GitHub issues.

## Where things stand

| Area | State |
|---|---|
| Infected encounters | Great |
| Human encounters | Good |
| Dogs | Not replicated yet |
| Bosses: Bloaters, the Infected Infestation, the Rattler's Captain | Tested, in a good state |
| Other bosses | Not tested yet; probably not replicated properly |

## Works in two-PC play

- **Joining:** the host selects HOST and shares one code; the guest enters it in JOIN. On the same network the host's local IP and port also work. Standard and Custom runs; the guest keeps their own character and outfit and gets the host's seed, difficulty, custom options, board and hideout.
- **Partner presentation:** movement, animation, weapon switches, flashlight, inventory and footsteps.
- **Combat:** shared waves with guns, melee and throwables; dodges, grabs, stuns, finishers, kills, blood and wound effects on both screens.
- **Encounter scaling:** the host's `NoReturnCoopEncounters.ini` raises enemy limits for two players (default 2) and applies to both PCs.
- **Down and revive:** 30, 20, then 10 seconds to revive; the windows reset every encounter. A full bleed-out ends the run for both players.
- **Rescues and grabs:** break an infected's grab on your partner with melee; hostage grabs, where the partner can shoot the hostage and a knee shot from one player sets up a grab for the other.
- **Holdout**, **marking** with the character's callout on both PCs, **shared pickups**, the **co-op scoreboard**, and doors and breaking glass.

## Open problems

- Dogs and the untested bosses.
- Grabs and finishers can place the two characters slightly differently on the two PCs.
- Blood and hit reactions are sometimes missing on the observer's screen.
- Some routers block direct connections and there is no relay server. Let the other player host, or use a LAN or private VPN.
- Crashes still happen. Report them with the crash issue form and the `NoReturnCoop\logs` files from both PCs.
