# Status

The current release is recorded in [VERSION](../VERSION). The latest paired gameplay evidence is r280. Subsequent changes have offline coverage.
The current build is recorded in [VERSION](../VERSION). The latest paired gameplay evidence is r280.

## Works in two-PC play

- JOIN RUN with the host's seed, difficulty, Custom options, board and hideout; mixed characters.
- Player movement and animation, flashlight, inventory and backpack handoff, footsteps.
- Infected encounters: chase, attacks, dodges, grabs, finishers, deaths and wave credit are shared; timing and placement still differ at times.
- Firearm, throwable and melee damage and sounds. Two guest-fired clicker staggers have recorded host playback.

## Open problems

| Problem | What players saw | How to check a fix |
|---|---|---|
| Directional mark warnings | The original two generic warnings were heard in paired play. Eight playable voices have stock positional warnings. | With either player marking, face the listener away from the marker, mark threats on both sides and on another floor, and compare the spoken line on both PCs. Check a generic-only character and an older peer. |
| Partner grapple rescue | r283 reserves the helper's normal melee command while the grabbed player's PC checks the stock Dina–Ellie open or wall rescue. Paired play is pending. | With each seat controlling Dina, compare one tap, the stock decision, three role clips and facing at release, and each player's first ordinary step. Include cramped hits and misses, victim escape and infected death. |
| AI buddy in No Return encounters | A board assignment can add an NPC alongside the two players. The encounter now takes the stock no-buddy state in solo and co-op. Holdout checks its preparation and wave scripts first. | Play each mode on both seats with an assigned buddy. In Holdout, verify the countdown, first spawn, replenishment, last kill and reward. Repeat with solo Yara. |
| PC2 JOIN RUN with the young Ellie stow fix | PC2 refused the stow binding in r269. Startup accepts a verified call-only entry hook and records its owner. A one-time audit reports later changes. | On both PCs, check JOIN RUN and young Ellie's stow and backpack with both plugins loaded. Compare the two startup status arrays after 15 seconds. |
| Internet join | The host reported a working router mapping and address discovery. A screenshot showed the copied code over the confirmation, with a caret and a dim OK button. On r278, successful copying showed the code below the confirmation and left OK focused. | Verify that Ctrl+C copies the full selection after an automatic-copy failure. Paste on the guest, check a typo stays in the editor, then complete a run from separate connections and confirm the lease is released. |
| Encounter multipliers | The r276 snapshots in the hideout recorded expired settings. Hunted scales verified retail actions and records the rate and cap each encounter consumed. An unknown script stays untouched and its refusal appears in status. | Compare reinforcement intervals, active cap and survival time with each profile hosting. Check the retained history after disconnect. |
| Guest infected births | Five of nine signed Motel births lacked a combat binding in r276. The guest can recover its original ID under the same handle and generation, or try one replacement after verified retirement while the host occurrence is alive. | Compare per-occurrence constructor, binding, first visible draw and final native deaths on both seats. |
| Finisher placement | The r272 stalker finish was 176.3 degrees off on the observer. Each native role now uses its own measured initiator pose and evaluated phase. | Compare entry, last evaluated draw, release and first ordinary draw with either player initiating. |
| Infected swings | In r280, two runner openings failed native selection. Four missed runner contacts recorded the same entity and generation at different body addresses. The observer can rebind a contact after verifying its native predecessor and both performers. | With either seat defending, compare the signed inputs, prepared search rows, native result and first rendered infected pose at entry, contact and release. Check the runner contact binding and the clicker's local fight. |
| Ordinary stalker movement | r272 recorded unsigned steps of 19.511 m on navigation release and 9.108 m on stock death. The candidate carries the prior evaluated rig into the next verified navigation writer. | Play with two stalkers and two runners. Check unsigned steps against 1 m and the per-recovery writer evidence. |
| Credited finisher deaths | Two r272 guest-credited clickers remained alive for 9.609 s and 18.250 s. Host settlement follows the bound victim independently across the full roster. | Measure each seat from receipt through role end to native death. |
| Guest infected visibility | Two Capitol Hill guest models and a bound Subway stalker had zero view masks. A witnessed local hide and show can restore the saved active bits on the same live model. | Observe a visible draw after a legitimate show, including a normal hide and a recycled body control. |
| Relocated finisher partner | Two r272 clicker starts refused a relocated partner. A pending terminal successor can rebind under the original handles, roles and deadline. | Verify the partner clip before ordinary rendering with each player initiating. |
| Player pose at finisher release | The earlier recorder could miss a one-render reference pose. The copy can bridge a verified empty ordinary command list with its last compatible player clip. | Inspect each final player draw at release and the first ordinary draw, including an unavailable clip. |
| Guest crash in the script VM | r266: the guest crashed in an encounter at `tlou-ii.exe+0x135668d` (c0000005); the host then ended the run. Cause not found yet. | A full Assault run as guest without a crash |
| Partner backpack stays on | The observer sees the partner crouch over empty space with the pack still on their back. | Watch the partner open and close the inventory, both roles |
| Players walk through each other | The two physical players don't block each other. | Walk into a standing partner and toward each other from both sides |
| Gunshot wounds, blood and flinches | P2 accepted P1’s r280 clicker stagger and closed it without a recorded frame. The observer now tracks the signed clip through its completed animation program and first visible enemy draw. A confirmed competing command can yield once inside the 125 ms receipt window. | With each shooter, compare the first contributing draw, competing writer and owner exit against both views. Include a surviving limb shot and a lethal headshot on infected and paired humans. Match blood and injuries to their own captured effect serials. |
| Human enemies | Not replicated yet. | — |
