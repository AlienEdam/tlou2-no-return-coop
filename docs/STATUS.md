# Status

Revision **r266** (6 December 2026). Keep this page to the current state; history lives in git.

## Works in two-PC play

- JOIN RUN with the host's seed, difficulty, Custom options, board and hideout; mixed characters.
- Player movement and animation, flashlight, inventory and backpack handoff, footsteps.
- Infected encounters: chase, attacks, dodges, grabs, finishers, deaths and wave credit are shared; timing and placement still differ at times.
- Firearm, throwable and melee hits with the game's own wounds, blood and sounds.

## Open problems

| Problem | What players saw | How to check a fix |
|---|---|---|
| Guest crash in the script VM | r266: the guest crashed in an encounter at `tlou-ii.exe+0x135668d` (c0000005); the host then ended the run. Cause not found yet. | A full Assault run as guest without a crash |
| Partner backpack stays on | The observer sees the partner crouch over empty space with the pack still on their back. | Watch the partner open and close the inventory, both roles |
| Players walk through each other | The two physical players don't block each other. | Walk into a standing partner and toward each other from both sides |
| Blood and hit reactions differ | The struck body part's blood and reaction can be missing on the observer's screen. | Head and limb shots from both players, compared on both screens |
| Human enemies | Not replicated yet. | — |
