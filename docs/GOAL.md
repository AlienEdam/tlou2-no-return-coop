# Standing goal: infected parity with Vestige (set 2026-11-30)

Read `AGENTS.md` and `CODEX_HANDOFF.md` first. You (Codex) work through the backlog below without asking the user.
Claude wrote this file and reviews your reports. The user tests now and then and reports what they saw.

## Goal

On both PCs, infected fights in Standalone look and resolve the same on both screens, as in Vestige No Return
Co-op v1.1. That covers dodges, enemy swings, flinches, finishers, grabs, deaths and wave credit. Measure it with
`python -I tools/standalone/session_digest.py <rev>` (and `--melee` against a saved session) after the user plays:
zero refused or never-started infected episodes, equal hit and death totals on both PCs, no crash files. Humans come
later; don't touch human-specific paths.

## Authority rules (Vestige's model; every design must follow them)

| Event | Decided on | Other PC |
|---|---|---|
| Spawn, identity, wave credit | host | creates the matching copy |
| Chase movement | host | feeds host positions into the game's navigation step |
| Enemy attack on a player (windup, strike, contact, dodge window) | that player's PC | starts the same native move with the owner's two input frames |
| A player's own move (swing, dodge, finisher) and its target | that player's PC | plays it against the same enemy; never re-chooses the target |
| A player's hit on an enemy | attacker's PC | host applies health once, ignores its copy's own hit |
| Death | whoever lands the kill; held while a paired move still plays | plays the death |

Never move the local physical player from remote data. Never take an enemy out of the local player's own fight.
Older peers must keep working: put new message content behind a capability, as r159 did with capability 11.

## Backlog (in order; one revision each, cumulative on the previous one)

1. **r160: the guest's dodge target on the host.** Brief: `handoffs/codex/20261130-r160-signed-dodge-target.md`.
2. **r161: finisher intro mismatch.** In the r159 session (episode 9), the observer started its own native finisher
   intro instead of the owner's signed finisher. Find out why from the code and the saved session
   (`features/standalone-no-return-20261130-r159/private-evidence/sessions/20261130T173600582865Z`). Make the observer
   play the owner's finisher when the pair is bound, and never start a second finisher. Follow the authority rules.
3. **r162: late runner hit reactions.** Episodes 1 and 79 ("runner contact could not be confirmed before its deadline")
   and episode 2 ("runner-contact-superseded"). Find the cause; fix it only if it fits the authority rules, otherwise
   note it for Claude.
4. **r163: later dodge steps carry input frames.** The player channel sends both input frames only for a dodge opening
   (`ValidContactFrames` in `src/r97_melee.hpp`; the r142/r155 rule). Extend it to the back-counter step, behind a new
   player-channel capability.

For items 2 and 3, write a short design note at the top of the revision's report before you implement it.

5. **Investigation (no build): where the native dodge picks its target.** Brief:
   `handoffs/codex/20261130-dodge-retarget-investigation.md`. Items 1-4 were delivered 2026-11-30 20:50 (r163 is the
   newest ZIP; the user tests it from `TEST-PLAN.md`). Done 2026-11-30.

6. **r164: P2's dodge keeps its target on the host.** Brief: `handoffs/codex/20261130-r164-dodge-callback-target.md`.
   Items 1-5 are done (r163 installed and tested 2026-11-30; see `STATUS.md`).
7. **r165: finisher refused as `other-fight-preserved`.** In the r163 session
   (`features/standalone-no-return-20261130-r163/private-evidence/sessions/20261130T210622951295Z`), the host refused
   P2's switchblade head-stab finisher, episode 14, all phases. Find which check emits `other-fight-preserved` and what
   the "other fight" was: an action with `mem::Player(0)`, with the partner copy itself, or an ended or stale action.
   If it was the host player's own live fight, the refusal is correct (authority rule): change nothing and note it.
   Otherwise it is a false positive: make the observer play P2's finisher. Write the design note first.
8. **r166: a runner's hit on P1 never played on P2's screen.** Same session, episode 60: PC1 received the contact and
   expired it, `waiting-for=guest has no matching accepted first strike or chain handoff`. Find why PC1 never accepted
   that runner's first strike (refused, never received, or superseded) from PC1's journal rows for the same runner.
   Fix it only within the authority rules (the victim's PC, LAN, decides; PC1 plays the same native move). Otherwise
   note it for Claude. Write the design note first.

9. **r167: the host's camera jumps to P2's finisher.** `20261130-r163-video-report.md`: at ~21:03:34.5 UTC (clip B
   30.6-31.1 s, frames `B/b-0248.jpg` onward) the host's camera cut from P1's own fight to a close-up of P2's truck-side
   finisher (episode 55), still showing P1's HUD, and came back after ~0.5 s. P2's pump-side finisher (51) did not do
   this. Find which move or stage carries the camera, why the host applied it to its own camera, and what the existing
   camera code and counters already suppress (grep `camera`). Rule: the observer's camera follows only `mem::Player(0)`.
   A move performed by the partner copy (`mem::Player(1)`) must never drive the local camera. Everything else about the
   finisher still plays. Write the design note first.

Items 6-9 done 2026-12-01 (r164-r167, tested together as r167). Evidence for 10-14:
`handoffs/codex/20261201-r167-test-report.md`, session `20261201T023601256777Z`. r164 and r167 worked; keep them.

10. **r168: P2's knife chains vanish on the host after the opening.** Report item 1: episodes 41 (phases 1-2) and 69
    (phases 1-11) have no host playback row at all. 41's placement ended `binding-lost` 125 ms after the opening, and a
    closed or out-of-order mirror ignores later phases silently. On screen, the host showed P2 swinging across a gap
    and missed the final upright chest stab (lethal hit 26 has a native debit on PC1 but no owner move name).
    Write the design note first. (a) Journal every received phase with its fate: played, refused (reason), expired,
    or ignored (closed mirror, out of order, unknown episode), on both PCs, including the owner's move at a lethal
    debit. (b) Find why 69's phases were dropped; if it is the same closed mirror, fix both: a later signed phase of a
    closed episode goes through the same checks a fresh opening uses (mapped live target, reach, not in a native
    action with `mem::Player(0)`) and plays if they pass, instead of being ignored. (c) A lethal P2 melee move must
    reach the host as a signed stage like any other, so the death plays with the same move.
11. **r169: a stage waits for a pair the infected hasn't caught up to.** Report item 3: episodes 17 (5, 6, 7), 27 (2)
    and 45 (5) failed `ExactPlayerPair` because the partner copy already showed the next knife impact while the
    infected still showed the signed previous phase's flinch. Accept the pair when all hold: the infected's action is
    the signed predecessor phase of the same episode, with a valid generation and the same handle; it names no other
    attacker; the partner's move is this stage's move; the stage is inside its deadline; `mem::Player(0)` is not in
    either action. Test with those rows: 17, 27 and 45 pass, 57 (runner attacker-only, no defender) stays refused.
    **Amended by Claude 2026-12-01 after `BLOCKED.md`:** two cases, everything else unchanged.
    - **Case A, partner already plays this stage's move** (17.5, 45.5): accept the pair under the checks above.
    - **Case B, partner still plays the signed predecessor's move** (27.2: partner still in the opening dodge, infected
      in the signed phase-1 flinch): don't wait for a pair that can't form. Start the stage at once through the same
      new-native-root path that started 27.3 in the r167 session, with that path's own guards and no new kind of
      native call. Confirm by readback that the partner's native action is the signed move before the deadline;
      otherwise refuse with a reason. Never credit the old move as the stage's move.
    - 17.6 and 17.7 are a cascade of 17.5's yield, with the partner on neither the stage's nor the predecessor's move.
      They keep today's wait-then-yield. 57.1 stays refused.
    The archive check must expect exactly that: A for 17.5 and 45.5, B for 27.2, unchanged for 17.6, 17.7 and 57.1.
    Fixture generations are fine if the report labels them as fixture data.
12. **r170: P2's knife stage refused while the P2 copy defends against another infected.** Report item 4: episodes 10,
    17 (8) and 36 were refused `other-fight-preserved` with P1 idle (0/0/0). The P2 copy was still the defender of
    another infected's swing, or of a finisher that had already ended. r165's recheck covered finishers only. Extend it
    to every signed P2 stage: while P1 is positively idle and in neither action, recheck each frame until the foreign
    pair releases, and start the stage if that happens inside its original deadline. Never cut a live native pair
    (crash risk, see `r51-melee-crash` in memory). If P1 is in either action, the refusal stands.
13. **r171: runner hits on P2 missing on the host (evidence only).** Report item 2: PC1 recorded 6 physical runner hits
    on P2, the host 3 partner hits, and no signed contact rows exist. On each physical runner hit on P2, record on PC1
    the first owner-side check that fails before contact publication (bound strike, both native actions, ages). No
    behaviour change.
14. **r172: the host shows P2's grab escape prompt.** Clip B frame `f-0183` (~02:33:51.5 UTC): during P2's grab, P1's
    screen showed the **F** escape prompt over P2's struggle. Find what raises the prompt for the partner copy and
    what pressing it on the host would do. If the source is clear, suppress the prompt and its input for
    `mem::Player(1)` only. If not, report and stop this item.

**Generic first (user's decision 2026-11-30, restated 2026-12-01).** Replicate whatever native action the owner's
game chose through one generic path with runtime checks (definitions resolve, packages loaded, actors free, authority
rules). Never fix a gap by adding moves or fights to a list one at a time. A per-move rule needs a stated reason (a
proven crash or a timing the generic path can't read) and goes in the report.

**Archive expectations (applies to items 15-19 and later).** The rows an item lists are Claude's predictions. If a
row fails the item's own checks, keep the checks as written, record that row's actual outcome and the failed check in
the report, and continue. Stop only when a fix would break an authority rule or a step fails twice.

Items 10-14 done 2026-12-01 (r168-r172, installed and tested together as r172). Evidence for 15-19:
`handoffs/codex/20261201-r172-test-report.md`, session `20261201T095738769582Z`. Keep r168's phase-fate journal, both
r169 cases, r170's release wait and r172's prompt guard.

15. **r173: resync a stalled chain (Case C).** Report item 1, "All pair failures": 31.2, 36.2-7, 59.5-9 (and Jackson
    11.9-10, 92.9-10), 83.2-3 and 92.2 yielded because neither r169 case fits once the partner copy or the infected
    falls one or more stages behind. Add Case C, checked after A and B: the infected is the signed target (same
    handle, valid generation, mapped, live, in reach) and is either idle or in a defender-only reaction naming no
    attacker other than the partner copy; the partner copy is idle or in a move of this same episode; `mem::Player(0)`
    is in neither action; the stage is inside its original deadline. Then start the signed stage through the same
    guarded new-root path as Case B and confirm it by readback before the deadline, or refuse with a reason. A
    defender-only reaction that differs from the signed flinch (83: back-left hip vs head-front C) is allowed because it
    names no other fighter. For every stage that still yields, journal the first failed check of A, B and C (92.2 has
    none recorded today). Test with the archived rows: those stages take Case C; 57.1-style attacker-only rows don't.
    **Amended by Claude 2026-12-01 after r173's `BLOCKED.md`:** 36.2-7 are expected to wait or yield in r173 (the
    partner still held episode 31's impact on #7791; item 17 handles that). Prove Case C's start with a separate
    fixture: a fresh in-window reading of an idle partner, or verified episode-36 ownership on #9580.
16. **r174: stages blocked by the infected's own windup, and a start that silently failed.** (a) 59.10, 11.11, 92.11:
    the infected was attacker with no defender (its own runner or stalker windup). Treat that like r170's foreign pair:
    recheck each frame and start the stage if the windup releases inside the original deadline; never cut it.
    (b) 52.0: the guarded submission produced no action and no reason. Record the native call's result and both
    actors' readings. Retry once only if the stage is still current, both actors read clear, and the deadline holds.
17. **r175: a new opening waits on P2's own older move (36.0, 36.1).** The blocking pair was the P2 copy still holding
    impact 2 from its previous episode on another infected, and r170's wait expired after 500 ms. When the blocking
    pair is the P2 copy's own older signed episode and PC1 has already sent that episode's END (or a newer episode),
    apply that END's native release now, using exactly the call the END handler already makes, then recheck inside
    the deadline. If no such existing release call exists, report it and stop this item. Never a new kind of abort.
18. **r176: uncatalogued killing moves.** Report item 2: P2 killed stalker #6453 with move `1334356947716427669`
    (Shipyard) and #7791 with `5265244719330642485` (Jackson), both `owner move outside paired melee catalogue`, so the
    host never got a signed killing move. Find each move's definition and native roles. If it is a player-only paired
    move against an infected, add it to the signed catalogue for that verified pair, so the death plays with the same
    move on the host. If not, report what it is and stop this item.
19. **r177: E Grab / F Strike shown on the host over P2's stunned runner.** Clip B f-0679 to f-0687 (~09:54:42 UTC):
    P1 stood far away in the doorway while P2 fought that runner, yet the host showed the contextual prompt over it.
    Find who the prompt is for. If it is driven by the partner copy, suppress it and its input for `mem::Player(1)`
    only, like r172. If it is P1's own prompt with a long range, leave it and report.

Items 15-19 done 2026-12-01 (r173-r177, installed and tested together as r177). Evidence for 20-25:
`handoffs/codex/20261201-r177-test-report.md`, session `20261201T114110377519Z` (TV Station). Keep r173's Case C, r174's
windup wait and single retry, r175's exact END release and r177's prompt guard. Each item below keeps the "never cut a
live native pair" rule: a blocker is waited out inside the stage's original 500 ms, never aborted, unless an item
names an existing release call.

20. **r178: Wave 2 had two bodies per host spawn on P2's PC.** Report item 1: PC1 bound host #6002/#4947/#6453 to
    backfilled bodies #6736/#1369/#8242, while its own wave director counted deaths of local actors carrying the host's
    script IDs. P2 fought extra infected at the desk and in the grass that the host never had, and the two PCs ended
    in different wave states. First find, from the archive and code, where each of the two guest bodies came from
    (stock director spawn, our spawn-claim path, or backfill) and why backfill chose a 1.27 m distance match over the
    actor with the same script ID. Also check the r167 and r172 sessions for `backfill-identity` so we know whether
    this is TV Station only. Fix at the source: one guest body per host spawn occurrence, preferring the live local
    actor with the same script ID, spawner and archetype; distance backfill only when none exists. The guest's wave
    count follows host credit only. If a duplicate body can still exist, report how the current code treats an
    unbound guest-only infected; don't remove one that is in a live native pair. If the source isn't proven, ship the
    journal (both candidate bodies, script IDs, registration step) and stop the item.
21. **r179: sign any paired move P2's game chooses, not a list (amended by Claude at the user's request,
    2026-12-01).** Report item 2: PC1 killed occurrence 3 with `397205379711215632` (`switchblade-quick-neck-stab-sync`)
    as owner episode/wire 0, the third uncatalogued kill after r176's two (`1334356947716427669`,
    `5265244719330642485`). Adding moves one at a time keeps leaving gaps. Instead, on PC1, when P2's own native melee
    action is a paired action against a mapped live infected, sign the exact pair the game chose: both performers'
    move IDs, roles and generations, read from the live native action, whether or not the move is in the catalogue.
    This includes moves with a separately authored infected animation (r176's two), because the pair carries both
    sides. The catalogue keeps only the special handling it already gives listed moves. On the host, start that exact
    pair on `mem::Player(1)` through the existing guarded path and occupancy checks. First check that both move
    definitions resolve on the host and their animation packages are loaded; if not, refuse with a reason and keep
    today's behaviour (the signed lethal debit still kills). Report a census of every P2 melee action in the r167,
    r172 and r177 sessions: how many were outside the catalogue, and how many the new rule signs or refuses.
22. **r180: stages blocked by the P2 copy's own action.** Three rows, one rule: when the only blocker is the P2 copy
    (`mem::Player(1)`) still playing a verified action that P1 is not in, wait for it to release inside the original
    deadline, then start through the guarded path (Case C), with r174's one-retry limit. (a) 75.0: the copy was still
    the attacker in `switchblade-neck-slice-finisher` with no defender, so the guarded start returned no action. Treat
    an attacker-only partner action as that kind of blocker. (b) 37.2: the copy was in the victim follow-through of
    runner strike 117.2 (a contact P2's PC decided). Wait for that reaction to release; never cut it. (c) 12.0: the copy
    still held 8.2's impact on #9580 after 8's END arrived (`newer-action-preserved`), and r175 made no attempt. Journal
    r175's first failed proof once per handoff and, if the archive shows which check failed, fix it within r175's
    rules.
23. **r181: the P2 copy played a different finisher intro (3.2).** PC1 signed `switchblade-chest-finisher` on #7791;
    LAN's copy played `switchblade-back-inf-back-head-stab-finisher` and the infected read idle, so 3.2 yielded and the
    kill looked different on the host. Find who started that intro. If it was a stock selection on the host (not signed
    by PC1), block it for `mem::Player(1)` while a signed intro for the same live pair is pending, the same way
    competing host starts are blocked. If PC1 signed it (3.1), treat it as 3.2's predecessor in Case B. Report which.
24. **r182: runner hits on P2 that the host didn't show.** Report item 4: contact 111.2 was received but superseded with
    `accepted strike runner binding changed`; physical hit 209 had `owner has no bound strike for this pair` on PC1.
    P2's PC decides these. Record both runner bindings (actor and body) at strike acceptance and at contact, and on PC1
    capture the live strike parent at contact before signing. If the archive proves which field changed for 111.2 and
    the continuation is verifiable, accept it; otherwise ship the journal only.
25. **r183: evidence for the smaller gaps (journal only, no behaviour change).** (a) Binding lost soon after a confirmed
    start: 3.3 after 47 ms and 35.0 after 16 ms; record which check dropped it. (b) Refused lethal hits 1 and 21: record
    the first refusal reason. (c) r177's presenter: when it selects both labels, record owner, target and the first guard
    outcome (counters were 0/0/0 although A showed E/F and B didn't). (d) Dodge challenge: record each seat's credited
    dodge and its source, since the two HUDs disagreed (A0181/B0178, A0280/B0277).
26. **r184: the partner's melee locks the other player's camera (user report, 2026-12-01).** While one player
    melees, the other can still move but can't turn the view. Vestige fixed this with the data overlay
    `NoReturn-Partner-Melee-Camera-v0.1.psarc` (`compatibility/vestige-v1.1-20261124/partner-fixes/melee_camera.py`,
    `Melee-Camera.txt`, evidence `private-evidence/melee-camera-20261125/`; `COOP_ONLINE_MEMORY.md` "Partner melee
    camera v0.1"). It skips the camera-only look lock (`camera` command `6fcfdf926f11594e`) in the 78 retail melee move
    callbacks when the move belongs to the partner and the local player isn't in it; the player's own moves keep their
    locks. Port the same rule to Standalone, both PCs and both directions. **User's choice (2026-12-01): do it in code
    inside `NoReturnStandalone.asi`, not as a PSARC.** At the point where the stock melee move callbacks issue that
    camera command, skip it for the local player only when a verified `mem::Player(1)` owns the move and
    `mem::Player(0)` is absent from it. Use the overlay's six callback templates and 78 callbacks as the map of which
    moves and roles (attacker, defender, either) to cover. Keep the local player's own locks, including when both
    players fight at the same time, and cover those cases in the offline tests (the overlay's checker has the case
    list). Pin the hooked bytes like the other hooks and add counters for skipped and kept locks.

Items 20-26 done 2026-12-01 (r178-r184, installed together as r184 at 17:04 UTC). Small test without clips: session
`features/standalone-no-return-20261201-r184/private-evidence/sessions/20261201T171450803003Z` (digest in `STATUS.md`).
Camera: LAN skipped 299 / kept 0, PC1 skipped 0 / kept 988.

27. **r185: one start rule for signed stages (consolidation, user's go-ahead 2026-12-01).** Today the host's
    start / wait / refuse decision for a signed P2 stage is spread over per-case rules: Case A, Case B, Case C (r173),
    the infected-windup wait and single retry (r174), the prior signed END release (r175), the partner-action wait
    (r180) and `other-fight-preserved`. Each covered one archived row, and the r184 test found the next gap: episode 28
    phase 0 was rightly preserved (#8242 attacking P1, P1 the defender), but phases 1-13 were also refused as
    `other native fight` while `fightOccupancy` read P1 move 0, partner move 0, and the infected in
    `3552494578953838332` as attacker with defender 0. P1 was no longer in anything; the infected was finishing its own
    action. Replace the per-case decisions with one rule, evaluated until the stage's original 500 ms deadline:
    - **Preserve (refuse)** only when `mem::Player(0)` is a performer in a live native action of the infected or the
      copy, or an authority check fails (dead, binding, scope, capability). That is the real "other fight".
    - **Wait** when either actor is in a native action P1 is not in (its own windup, recovery, attacker-only tail, a
      reaction P2's PC decided, an older signed action). Never abort it, except through r175's exact signed END release.
      If it becomes an action with P1 as a performer, preserve.
    - **Start** when both actors are free of anything P1 is in: Case A if the move is already playing, Case B if the
      predecessor matches, otherwise Case C. Keep r174's single retry and native readback by the deadline. A later
      phase of an episode whose earlier phases were refused may start this way.
    - Keep r179's resource checks, r181's competing-intro block and r177's prompt guard as they are.
    Remove the per-case wait code the rule replaces. All existing r173-r184 tests must still pass. Where an old
    outcome changes, say which and why in the report. Report a table mapping each old rule to its branch of the new
    one, and replay the archived `fightOccupancy` and refusal rows of the r172, r177 and r184 sessions through the new
    rule: how many refused stages would now start, wait, or still be preserved. Journal one row per stage with the
    branch taken (preserved: P1's action and role; waited: blocking actor, move, roles, release time; started: case;
    expired). Also, from the r184 archive only: PC1 roster dead 0 vs LAN 1 although the host confirmed one guest kill.
    Find why. Fix it if it is a counting gap, otherwise report.

Item 27 done 2026-12-01 (r185, installed 18:14 UTC, played 18:20 UTC: **regression**, player melee 1 matched vs 14 in
r177; 65 of 113 host stage decisions expired). Evidence: `handoffs/codex/20261201-r185-test-report.md`, session
`features/standalone-no-return-20261201-r185/private-evidence/sessions/20261201T182130744122Z`. Claude's error in item
27: it told r185 to wait on actions from P2's own fight. Only P1's fights are worth waiting for.

28. **r186: P2's own fight is never a blocker (fixes the r185 regression).** In r185 the host waited on the infected's
    swing at the P2 copy (1.0, 3.0, 12.0, 77.0, 82.0: P2's dodge expired), the copy's runner hit reaction while P2 had
    moved on (54.0-54.6, 77.1-2, 82.1-5), the infected's impact from P2's earlier hit (5.5, 26.5, 54.15-16, 82.8-15),
    and the copy's own earlier slash (104.10-24). In each, PC1's game had already left that action by a native
    transition. Change r185's rule so that:
    - **Preserve** only when P1 is a performer in the infected's or the copy's action, or the infected's current
      action targets P1 (a windup aimed at P1). Unchanged authority checks still refuse.
    - **Take over** when every performer of both actors' current actions is the P2 copy or an infected and none is P1.
      Do it the way P2's game did, through the stock transition path Case B already uses for continuations (the
      guarded constructor / native continuation), never an abort, and never on an allocation that has not finished
      spawning (same generation on two consecutive samples). Whatever P2's PC decided about that action is already
      decided. If the stock path returns nothing, keep trying once per frame inside the original 500 ms (an attempt
      that returns no allocation creates nothing); if it returns an allocation, r185's readback rules apply.
    - **Wait** only for an allocation still spawning, or an action with a performer that is neither P1, the copy nor
      an infected.
    - Make each decision and its hold history from one native snapshot (Codex: release ticks flicker because the
      decision and the trace read different samples), and evaluate every queued stage on every frame from its own
      arrival, so a late head of queue can't use up the next stage's window.
    Replay the 65 expired r185 stages and the r184/r177 refusal rows through the new rule and report start / wait /
    preserve counts. Name every place the stock path refuses an occupied actor, if the archives show it.
29. **r187: confirm within the window, on one sample, every frame.** One rule for every confirmation that today
    reads once: the returned performer pair (82.13 partner allocation returned while the infected still held the
    previous sync; 104.9 infected had no allocation), runner contact readbacks (7.2, 63.2: runner-idle and participant
    reads disagreed), and reach (18.0, 20.0, 102.0, 104.0-8 refused before occupancy, with unused owner contact frames).
    Re-read on one bound native sample each frame until the original deadline, applying eligible owner contact frames
    before the reach check (keep the reach check before native selection). Credit only an exact match. Never start a
    second allocation for a stage that already has one.
30. **r188: lethal phase before the host's death (unproven, journal first).** PC1 signed lethal syncs at 54.16
    (chest-finisher-sync), 82.16 (ice-pick-neck-sync) and 134.2 (head-stab-stun-finisher-sync). The host applied the
    death first, then preserved those stages as `terminal stage no longer authorized`, so B never showed the kill
    move. Find whether the host can apply a signed lethal debit after the queued signed lethal visual for the same
    still-bound pair starts, or at that stage's original deadline, whichever comes first, with host-only death credit
    unchanged. If native teardown order can't be proven safe from code and archives, ship the journal (debit arrival,
    lethal stage arrival, teardown tick) and stop the item.

Items 28-30 done 2026-12-01 (r186-r188, installed 19:21 UTC, played 19:26 UTC). r186 fixed the r185 regression: the
host started 60 of 64 signed stages (43 B, 17 A), 7/7 player melee and 5/5 flinches matched, 20/20 hits, no crash.
Evidence: `handoffs/codex/20261201-r188-test-report.md`, session
`features/standalone-no-return-20261201-r188/private-evidence/sessions/20261201T192749027943Z`. Keep r186's takeover
rule; the items below don't change it.

31. **r189: the guest's waves follow the host (P2 saw ENCOUNTER COMPLETE while P1 got wave 3).** PC1 counted wave 2 as
    2/2/1/0 over host 6002, guest 4947, 6453, 4213 (4947 is a local alias of host 6002, r178's duplicate), showed the
    next-wave countdown while P2 was still fighting (A102.0 vs B100.4), then opened wave 3 with zero enemies and ended
    the encounter (A125.6) while LAN opened wave 3 with three. The host decides spawn, identity and wave credit, so the
    guest's own wave director must not decide wave end, countdown or the next wave's start or population. Make the
    guest follow the host's wave ordinal and phase (countdown, active, ended) and the host's mapped spawn occurrences;
    if no host message carries that today, add one behind a new capability, with older peers keeping today's
    behaviour. The registration records are extracted in `handoffs/codex/20261201-r189-registration-evidence.md`
    (Claude, after Codex's archive reads were rejected): PC1 backfilled all three wave 2 spawns onto local actors that
    carry the host's wave 3 ids. Verify that reading in code and fix both sources it names.
    **Codex's archive check (r189 report) refined it:** each wave 2 stock constructor on PC1 returned the correct host
    id; `SameWaveBody` then failed (`body unresolved`), and the repair path in `MaintainWave`/`GuestWave` called the
    constructor a second time, which created a second body with the game's next id (two of them = host wave 3 ids).
    That is r178's two-bodies-per-spawn bug. Fix: once the stock constructor has returned a body for a host
    occurrence, never construct another one for it. Keep resolving that returned body (id, generation, slot) across
    frames and adopt it; repair only when no live body carries that host id. Journal which of id, generation or slot
    failed. Then do the director part above. The evidence is sufficient: implement, build and deliver r189.
    **Scope cut by Claude (2026-12-01 ~20:10 UTC):** r189 ships only the no-second-constructor fix plus the
    id/generation/slot journal and a journal of the guest director's phase changes (alive count, ordinal, reason).
    The duplicate bodies are the proven cause of the divergence; if the next test still shows the guest's waves
    drifting, the director-follows-host part becomes its own item. Capstone is not installed on this PC: don't use it,
    and a missing inspection tool is never a stop reason. A guest-only body never counts toward a wave.
32. **r190: an infected's grab or hold on P2 never showed on the host.** A75.5 and A98.1: an infected held P2 against
    the pickup (escape prompt on A); B showed the copy elsewhere and no hold. Both `standingGrabHistory` arrays are
    empty and `pairedMelee` recorded zero captures, so nothing was published. P2's PC decides enemy attacks on P2. Find
    which PC's game started each hold and why neither the enemy-stage path (r159) nor r179's signed native pairs carried
    it. Fix it generically: any native paired action on P2's PC with an infected and P2 as performers and no P1 is
    signed with both performers' moves, roles and generations, and the host starts it on the infected and
    `mem::Player(1)` through the guarded path under r186's rule (preserve only when P1 is a performer or the target).
    No list of grab moves.
33. **r191: a signed stage out of reach on the host, and its kill (episode 6).** PC1 signed light attack 6.0 and
    head-stab-stun finisher 6.1 at one tick, lethal sync 6.2 500 ms later. The host waited for reach on all three
    (the copy stood about 2.7 m from #0250), preserved 6.0 as out of order, let 6.1 expire, then preserved 6.2 as
    terminal after the death arrived. A showed the stab; B showed the copy apart and the infected dying. Journal both
    body distances and whether owner contact frames were applied on every reach wait (r187 should have used them;
    say why it didn't). If the stage carries the owner's contact frames, place only the P2 copy at the owner's frame
    relative to the live infected before the reach check, inside the original window: never move P1, and never move
    the infected (host-owned). Then let a signed terminal stage that has a confirmed start keep its visual. Apply the
    death after the visual's confirmed start or at its original deadline, whichever is first, exactly once and with
    the host's credit unchanged; r188's journal shows the start came 546-578 ms before the health write in both
    played kills. If any part is unproven, ship the journal for it and stop that part.
34. **r192: journal which check failed (no behaviour change).** For `defender handle resolves to another body`
    (1.0, 4.0, 10.0, 10.5, 56.0) and `signed phase order or actor identity changed` (1.1, 6.0), record the exact
    predicate, the expected and resolved body and generation, and the stage order on both sides. For every stage that
    waits, record the first and final same-generation performer reads and both body distances.

Items 31-34 done 2026-12-01 (r189-r192, installed 22:52 UTC, played 22:55 UTC). r189 fixed the waves: all 9 spawns
natural with the host ids on PC1, 0 backfill, both PCs opened wave 3 with three. r190's grab on P2 reached LAN. Host
started 195 signed stages, 26/26 hits. Evidence: `handoffs/codex/20261202-r192-test-report.md`, session
`features/standalone-no-return-20261201-r192/private-evidence/sessions/20261201T230111036954Z`.

35. **r193: the host's last 13 seconds (picture stalls, 35 expired stages).** `ffmpeg freezedetect` on B (LAN) finds
    the picture frozen 192.1-192.6, 192.6-196.3, 196.6-200.6 and 200.9-204.9 s (clip end), starting during the
    infected hold on P2 (#4947, episode 218). A has no freeze until P2's exit menu. In the same window LAN expired 35
    signed stages `expired before script` at ages 501-1153 ms (`src/r97_melee.hpp` ~315): 29 infected-led hold
    continuations of episode 218 (26 phases of one move, 8634829822984110772), episode 269 (knife finisher) and 275.0.
    Whether P1's game froze or only its recording is unproven; Claude is asking the user. Do three things:
    (a) Host per-frame cost journal: frame interval and the time spent in each of our per-frame subsystems (signed
    stage queue service, ResolveObserved and reach reads, the r191/r192 journals, status serialisation, guest victim
    roots and hold replay), plus queue depth and oldest age; keep the 32 worst frames with that breakdown in status.
    (b) Read the code for per-frame work that grows with history or queue length (full-history scans, re-resolving
    every queued stage each frame, status writes on the game thread) and for whether a continuation phase of an action
    that is already playing on the same bound pair does any new native work. Fix what the code proves costly.
    (c) Generic queue rule: queued samples of the same bound action (same episode, move, performers and generations)
    coalesce to the newest one, so a redundant continuation never holds the head. A transition (new move or new stage
    order) keeps its own 500 ms window from arrival. No move lists; r186's takeover rule unchanged.
    Tools, not shipped: make `session_digest.py --melee` read `enemies.signedStageDecisions` and
    `lethalStageTiming` for phases missing from LAN's 256-row `playerMeleeHistory`; "unknown" only when both lack it.
36. **r194: P2's last two kills never counted on the host.** LAN received #4947 (knife, 145110546) and #6002 (bullet,
    145113875) with `advancedRoster:false`; B kept three wave-3 icons while A showed one. The killer decides death and
    the host decides wave credit, so a guest kill of a host-registered, bound body advances the host's roster exactly
    once. Find the branch that returned `advancedRoster:false` for these two (code plus the notice fields). If it is a
    rule bug, fix it; if it is item 35's stall delaying the work, show that; either way journal the reason per notice
    (binding, generation, authority, pending lethal visual). Also keep the last encounter roster in the host's status
    after the peer leaves (the 22:58:48 snapshot zeroed it), marked as retained.
37. **r195: the lost first stab (#0250) and predecessor bookkeeping.** Episodes 4/6/8/10 on #0250 waited on reach
    (copy 3.5-3.6 m from the infected, locators 4.6 m), then were refused `episode precedes mirror`; 12.0 expired at
    its deadline with no owner frame applied. B never showed the stab (same as r188 episode 6). 179.2-10 were refused
    `last stage is not a signed successor predecessor` though 179.2 named prior serial 181 with matching body and
    generation; playback resumed at 179.11. Track the last received and the last played predecessor separately: a
    stage whose signed predecessor was received, is bound to the same live bodies and is still waiting on its approach
    is a valid successor; keep it and recheck those bodies each frame until the original deadline. Reach and placement
    are item 39.

User report after r192 (2026-12-02): "When stalker walks around or hides, its body is deformed (2:03) in P2, JOINER"
and "Grabs and finishers sometimes happen in the wrong position or rotation". Evidence:
`handoffs/codex/20261202-r192-pose-placement-report.md`.

38. **r196: deformed stalker on P2 (follow Twelve Weeks' clip resolver for every matched infected).** On PC1, 140,002
    clip candidates passed name, source skeleton and data checks and were then rejected only because the clip's
    authored hierarchy differs from the drawing job's (`native-enemy-candidate-v15/anim_replay.hpp` ~167); the slot got
    `OpEmpty` (bind pose), which leaves a hide/peek layer missing (stalker #6453 behind the glass, A 70-124 s). Pre-existing
    (r188 too). Twelve Weeks (`Twelve-Weeks-main/winmm/src/net/anim/anim-rx.cpp` ~593 and ~897) checks the sender's body
    skeleton at ingest, looks up the exact source skeleton and clip name, tries the receiving rig's table including its
    retarget sources, and accepts the resolved clip across authored hierarchies; only a true miss gets `OP_EMPTY` in the
    same slot, and the whole-list hold stays separate (`anim-hooks.cpp` ~124). Do exactly that for matched infected:
    drop the hierarchy-equality rejection where Twelve Weeks has none, keep every other check. Journal per clip source
    accepted-across-hierarchy and true-miss counts, with actor and skeleton ids. If any part of Twelve Weeks' rule can't
    be matched on our path, stop that part and say why (ask before differing).
39. **r197: grabs and finishers face and stand where the owner's do.** On B, P1's copy of P2 faced 156-167° off during
    the #4947 grab on P2 (0.4-1.3 m off), #4213's pair bearing differed by 170° (the infected was 2.02 m apart across
    PCs, P2 0.14 m), and #0250's stab never reached (3.5 m). No owner record for episode 218 carries a start or contact
    frame; 12 of LAN's first 21 phases started as a root action from local bodies. r191's contact locators coincide, so
    use bodies instead: at the first verified paired stage of any paired action between P2 and an infected (P2-led or
    infected-led), the owner sends P2's position and rotation relative to the signed infected, measured from both
    physical bodies on the owner's tick, behind a new capability. The host composes it against its live infected and
    aligns only the partner copy `mem::Player(1)`, before the reach check (r187 asked for frames before reach; the code
    still checks reach first, `r97_melee.cpp` ~155), within the original deadline and generation checks, and keeps the
    native attachment through repeats until a verified transition. Never move `mem::Player(0)` or an infected in P1's
    fight; never move the infected here. Journal the correction size (metres, degrees) per stage.

Test plan after r197: add "P1 does one melee while P2 stands still and watches" (reverse camera, still untested), and
"P2 watches a stalker hide and peek".

**r197 play, 2026-12-02 ~04:27-04:30 UTC** (session `features/standalone-no-return-20261202-r197/private-evidence/sessions/20261202T043221185850Z`, review 20261202-r197-test-report.md).
- **Results:** kill credits matched all six P2 kills (r194 works), the #0250 stab reached, and HUDs agreed up to the freeze. Started-stage placements were 0.04-0.80 m and up to 36°. The visible r197 stalker peek looked whole, but whether #6453 is fixed is unverified.
- **The user says P1's game hung at the end** (not a pause). r192 had a similar 13 s stall that recovered.

40. **r198: name what P1's game is stuck on, and save a dump by itself.**
    - **What happened:** the host stopped admitting frames at 165009640, and its picture stayed frozen for at least 25.6 s while the worker kept answering UDP. The frame-cost journal can't see a frame that never completes.
    - **Scope markers:** add an atomic record with frame serial, OS thread id, the current scope with its enter and exit ticks, and the last completed serial. Mark at least the outer script callback, the enemy service, the signed-stage service, the r197 locator setter and its finish, and the reach check. Add an independent frame or presentation heartbeat and the pause and foreground state where cheap. No locks, disk I/O or engine calls in the markers.
    - **Automatic dump:** when the main scope stays stale for 5 s while the worker runs, the worker records the stale marker once and writes one minidump of the process with thread stacks only (`MiniDumpNormal | MiniDumpWithThreadInfo`, no full memory). Do this at most once per process, beside the status file. `session_digest.py` collects it into private evidence. It never goes into a package.
    - **Verify** offline with three controlled stalls: inside placement, inside another scope, and between callbacks. Each must give a distinguishable receipt.
41. **r199: move P2's copy only when the copy is what's wrong, and only for a stage that will start.**
    - **What happened at stage 200.2 (stalker #8242):** the copies of P2 on both machines were 0.098 m apart, yet r197 moved the host copy 6.255 m and turned it 169°. The stage then expired anyway (applied, then reach 5.2-5.3 m). The mismatch was the infected's, not P2's. Moving P2 put the copy far from where P2 is and did not make the pair meet. 156 ms later P1's game hung (inferred link, not proven).
    - **Rule 1, attribution (generic, every stage):** before moving the copy, compare the host copy with P2's owner world pose for the same tick. If the copy already matches within a tolerance you justify from this session's data, the relative error belongs to the infected. Then do not move P2: wait within the original deadline, or proceed without placement, and journal "infected-side mismatch" with both errors.
    - **Rule 2, write only when the stage will be submitted:** evaluate reach and admission against the proposed pose first. Call the setter only when the same service will submit the stage. An expired or refused stage must leave the copy untouched.
    - **Unchanged:** keep Twelve Weeks' unparented locator operation and retained attachments. Never move `mem::Player(0)` or an infected.
    - **Verify** by replaying 200.2 (no move, a specific reason) and the nine applied placements in this session (still applied).
    - **Also fix the r198 watchdog (Claude's review).** Its one dump per process can be spent on a harmless stop: the pause menu, or the result screen with callbacks stopped while the game keeps drawing. An in-process `MiniDumpWriteDump` on a healthy game risks a dbghelp heap or loader-lock deadlock.
      - Don't claim the dump while `PauseState()==1`.
      - For `between-callbacks` while the game-frame heartbeat is still fresh, write only the JSON receipt, at most 3 such receipts per process, and keep the dump.
      - Write the dump only when the stuck scope is inside a callback, or when both heartbeats are stale for 5 s.
      - **Verify** with the three fixture stalls plus a paused case and a frames-continue case: the dump is not spent, and a later real stall still gets it.
42. **r200: re-find an infected the engine moved in memory.**
    - **What happened:** all 72 "defender body changed" refusals were runners #4213 (episode 100, 45 phases) and #6736 (episodes 156 and 188). In each, the body address changed by 0x880-0x2480 with the same generation. On B the cabinet finisher shows the copy passing the runner. The predecessor comparison has covered played bindings since r195, and r192 had 0 of these.
    - **Fix:** re-resolve by encounter, spawner, occurrence, native handle and generation. Refresh the saved body only on a fully matching binding, and keep the serial order, the deadline and the physical-P1 exclusion. Reused generations, foreign occurrences and lost actors are still refused.
    - **Verify** with the three recorded address changes.
43. **r201: make the remaining counters attributable (no behaviour change).**
    - **Animation refusals:** PC1's ordinary animation refusals (bodySkeleton 421, decoder 369, binding 3342) are process-wide totals. Add a bounded first and last sample per reason with tick, sequence, occurrence, generation and the sender and receiver skeletons, and split unwrap failure from body mismatch.
    - **Guest roster:** keep a guest roster snapshot through teardown.
    - **Melee camera:** add a bounded event per melee-camera decision (physical actor, target, role, tick, look direction before and after), so the reverse-camera test can be judged.

Test plan after r201: same Assault run.
- If P1's game hangs, **wait 10 s before closing it** (the mod saves a dump), and still record both screens.
- Keep "P1 does one melee while P2 stands still and looks elsewhere" (untested twice) and "P2 watches a stalker hide and peek".

**r201 play, 2026-12-02 ~17:03-17:06 UTC** (session `features/standalone-no-return-20261202-r201/private-evidence/sessions/20261202T170756538972Z`, review 20261202-r201-test-report.md).
- **Results:**
  - No hang: the watchdog saw no stale period and took no dump.
  - 0 "defender body changed" (r197 had 72), although the engine did move infected in memory on both PCs.
  - The host started 82 stages. Placement: 8 applied (median 0.09 m), 32 infected-side mismatches (copy left alone).
  - Five guest kills credited; the PC1 roster kept dead 6.
  - P1's camera requests were skipped on PC1 without moving P2's look, but P2 was moving, so the stationary test is still open.
  - There was no stalker in this run.
- **The waves split (proven):**
  - Wave 2: P2's native director counted its *own original* wave-2 bodies, which never became the combat pair for the host's wave-2 occurrences. P2 killed them, the host never counted them, and P2 left wave 2 at about 90 s.
  - Wave 3: the guest then repaired or re-spawned stand-ins for the host's runner 3, runner 4 and clicker. Its next native wave counted two of them, and P2 reached ENCOUNTER COMPLETE at about 138 s. The host was still in its wave-2 countdown, with wave 3 still to come.
- **Also proven:**
  - On P1's own screen, the runner grabbing P1 was invisible at P1's arms, and P1's final knife hit no visible body.
  - On P2's screen, P1's copy was briefly 4.36 m / 13.9° from its received position after the native update.

44. **r202: the host decides every wave transition on P2's PC too.**
    - **What happened:** none of r189-r201 gave the host a say in the guest director's active→recovery, next-wave or success decisions. The stock active poll and the `npc-died` handler use the local alive count. Recovery advances the local wave count and countdown.
    - **Rule (generic, follows the authority rules):** the host publishes its Assault state: run, encounter, wave ordinal, phase, the outstanding host occurrences, and a transition serial. P2's native manager may leave active, start the next wave, or declare success only when the host has made that same transition. Gate all of them: both active-exit paths, recovery→next wave, and final success.
    - **While waiting:** P2 keeps normal local combat while it waits. Duplicate or late messages are idempotent.
    - **At the host's wave end:** a guest wave member still alive with no live host pair is settled through the existing kill-order path, journaled.
    - **Verify:** replay this session's guest wave-2 deaths (3→0) while the host still has 3, 2 and 1. PC1 must stay in wave 2 until the host reaches 0, enter wave 3 once with the host's members, and keep the result locked until the host completes. Journal every gated transition with the host serial.
45. **r203: one host occurrence = one guest wave member, from construction to death.**
    - **What happened:** the guest constructed its original wave-2 members, the host spawned at their claimed points, and the claims applied. Yet combat registration on PC1 came only about 22 s and 46 s later, through a repair at 27.7 m and two later-wave constructors. Meanwhile the host stream for those occurrences had nowhere to go.
    - **Find and fix** why a reserved original was not registered as the pair once the host's row arrived. Then record per member: the local actor the VM received, its wave ordinal, handle and generation, combat registration, and terminal event. Settle a dead original's death once against its own host occurrence: send the guest death notice and let the host credit it.
    - **Never let a stand-in fill an older member:** a repair or a later native wave's constructor must not satisfy an older director member with a second body. Keep identity across a temporary lookup failure. Release only on a verified recycle *after* the original's own terminal event.
    - **Save** both peers' constructor, first peer sighting, pairing and death ticks in the status, so the ledger can be audited.
    - **Verify:** replay serials 4-6 with the originals dying and recycling, host births delayed or reordered, and a duplicate death notice. Each host birth must have exactly one guest member and one credited death, and later-wave constructors must stay free for their own wave.
    - **First, close two r202 director stalls (found in Claude's r202 review; they can freeze the guest's waves for the rest of the run):**
      - **Unsealed wave.** `Director::Hud` seals a wave only on the Opening event, and only when `members.Count()==event.total`. If births arrive after Opening, or one host spawn never publishes, the wave is never sealed. `Close` then moves it to Recovery unsealed. The guest's start needs `w.sealed`, so it never requests that wave, never leaves, and never reaches success. Fix: seal on any later host event once the births reach the total. At Recovery or Complete, seal whatever members exist. Let the guest start a wave the host has already closed, so it passes straight to the exit gate. Journal each late seal.
      - **Birth after seal.** `Birth` still adds a slot to an Active, sealed wave. The guest's `Receive` then rejects every later snapshot of that wave (`w.sealed && incoming.members != w.members`), so it never sees Recovery. Fix: give a post-seal birth one rule that both peers apply the same way. Either it pairs through the normal birth path without changing the sealed set, or sealed sets may only grow and the guest accepts that growth. Journal it.
      - **Verify** both in the director replay: a birth after Opening, one host spawn that never publishes, and a wave that closes unsealed. In each case the guest must reach the host's next wave and its success.
46. **r204: what is drawn must match what was paired, through grab, strike and release.**
    - **What happened (B, about 126-134 s):** host runner #4947, relocated in memory at about 210338 k, grabbed P1. P1 got the F escape cue, but no attacker was visible at P1's arms. P1's final knife hit nothing visible, yet killed the right roster target.
    - **What happened (A):** P1's copy was drawn 4.36 m from its received target right after the write, still 1.54 m 0.6 s later, and correct after that.
    - **Also:** stage 147.19/147.42 held 3.1-3.2 m apart on B while PC1 measured 0.72 m.
    - **Measure after native evaluation,** not before: the rendered roots, facing and visibility of the infected and both players for each stage phase. Add them, with the resolved body, to the bounded stage receipt.
    - **Then fix where the data is clear:**
      - Find what hides the host's own infected after a relocation.
      - Find which native pass displaces P1's copy, and re-assert the copy root after that pass, using Twelve Weeks' unparented-locator rule on a verified writable copy only.
    - **Unchanged:** never move `mem::Player(0)` or an infected; keep the original deadlines.
    - **Verify** by replaying the 147 separation, the clicker's 4.37 m owner discrepancy at 200.0, and P1 sequences 11107-11108.
    - **Also (from Claude's r203 review): a host member with no guest body must still be drawn.** While the director manages a wave, r203's `Maintain` repairs only ordinary slots. So if a guest wave call never constructs a body for a sealed director member (the native call refuses, or the wave was already exhausted), that host infected is never shown on P2's screen, although it fights P1. Fix: once the host member is alive, freshly sampled, and has had no guest original past a bounded wait, give it one first-body repair. Record it in the member ledger as the member's only body. Never give a second body to a member that already had an original, and keep r203's rule that no repair satisfies an older member. **Verify** with a replay where one guest wave call returns null.
47. **r205: account for every ordinary animation arrival, and survive an unready receiver like Twelve Weeks.**
    - **First (from Claude's r204 review): make r204's in-pass copy re-assert opt-in.** r204 calls `tw_player_locator::Apply` on P1's copy from inside native jobs 8/16/32, around the attachment evaluation, and from the `0xdb7fa0` locator-changed hook right after job `0x20` writes the copy. That differs from Twelve Weeks: there, the game-frame callback alone owns the copy's locator. It also overrides a native writer whose purpose is unknown, and it runs the script locator setter and completion on a job worker. The user's rule is to follow Twelve Weeks and ask before differing. Fix: put the three in-pass `Apply` calls (passes 1, 2 and 3 in `copy_evaluation.inl`) behind an INI switch, `CopyPassReassert`, **default off**. Keep every observation on: the native-writer journal, the pass divergence rows, the visibility and evaluated-rig receipts, and the first-body repair. With the switch off, `End` records the divergence it would have corrected and changes nothing. Report the switch in the status JSON.
    - **Unbound refusals:** r201 pooled all 9729 binding refusals in one bucket (`Journal::Add` returns early when unbound), and the wire sequence is process-wide. Count first/last sequence and tick per envelope occurrence even while unbound, and record the slot's lifecycle state: pending, playing locally, terminal or removed. Suppress or defer streams that cannot be satisfied in that state.
    - **Unready receiver rig:** every surviving bodyMismatch sample has receiver skeleton 0 (an unready read, not a different rig). Split "receiver rig unreadable" from a true mismatch, and record which read failed. Follow Twelve Weeks: keep the last verified pose across a transient read failure on the same identity, retry fresh input on later frames, and resume after verified binding and rig readiness. Keep refusing two different nonzero rigs. Never apply stale input to a recycled actor.
    - **Verify** pre-pair, temporary slot loss, zero receiver, true mismatch and post-death delivery separately, with every arrival accounted for by occurrence, wave 1 included.

Test plan after r205: one three-wave Assault, played to the end on both PCs.
- Compare the HUD wave and remaining counts on both screens at every wave change, and both final screens.
- Keep "P1 does one melee while P2 stands still, hands off the controls, looking elsewhere" (still not done as specified).
- Keep "P2 watches a stalker hide and peek" if a stalker appears.
- If P1's game hangs, wait 10 s before closing it.

### r205 play (session `20261202T221628673468Z`)

The waves stayed in step and both member ledgers matched, so r202-r205 worked. Codex's review is 20261203-r205-test-report.md, and Claude's own clip review is in STATUS.

48. **r206: catch the next host freeze.** This item is diagnostics only.
    - **What happened:** P1's game stopped on the frame where P2's signed parry (`switchblade-right-parry-stalker-sync`, wire 380, on stalker #8242) arrived, at LAN 228871250. The parry's light-attack opener had started natively 250 ms earlier. r197 also stopped during a P2 signed stage on the host. No dump exists: the watchdog only detected the stall at 11.25 s, and the user closed the game at about 10 s.
    - **Capture early** (report fix 1): take an independent capture at 2-3 s of no game-frame progress. Record OS thread IDs and unwound stacks for the marked thread, game and render jobs, and the network and status workers. Take a second sample 0.5-1 s later, and close a minimal dump before 5 s. It must not depend on the in-process native pause.
    - **Bracket native calls** (report fix 2): give each signed-stage service call an invocation ID, and record entry and return markers around controller readback, reach, native submit and post-submit readback, with thread, occurrence, episode, phase and wire.
    - **Log every exception our handlers absorb:** in every local `__except` site that can catch around an engine call (the 202-site inventory, starting with `tw_player_locator.hpp`, the signed-stage native path and `r15_script_context.hpp`), record each exception it actually catches in a persistent ring that survives the session: site, code, faulting RVA, thread and tick. This tests the Vestige mechanism, where an AV swallowed inside an engine call left an engine lock held. Change no handler's behaviour in this revision.
    - **Launch-crash tooling** (report fix 5, tools only): make the digest tie a startup WER to the `modloader-merge.psarc` open error and to whatever else had that file open at that time.
    - **Verify:** a fixture that stalls inside each bracket, with the game killed at 10 s, leaves readable stacks naming the open bracket. A forced AV in a wrapped call appears in the ring.
49. **r207: paired grabs and melee keep the owner's sides and facing on the other screen.** The. Claude saw it in this run's only grab on P2, occurrence 0, episodes 48-91:
    - **On P2's PC** (clip A 24.7-26.3 s): P2's back is to the container wall, the runner is face to face on the open side, and P2's shove sends it into the open.
    - **On P1's screen** (clip B 27.2-28.8 s): the pair is mirrored. P2's copy ends on the open side facing the camera, and the runner staggers against the wall.
    - **The host had attached its own grab first:** its records show `host-grab-already-attached` for episodes 48, 54, 56, 62 and 91, so it kept its own attachment instead of the owner's.
    - **P2's struggle never played on the host:** episode 82 phases 12, 18, 20 and 21 expired.
    - **It isn't only grabs.** In P2's knife sequence on occurrence 3 (episode 196, B 77.2-80.4 s), 17 of 37 stages did not play on the host. Receipts put the host's runner on the other side of P2's copy, up to 3.4 m from PC1's runner, and P2's copy snapped 1.2-1.7 m three times. See STATUS for Claude's clip review.
    - **Rule, decided by the user on 2026-12-03 ("Blend, follow P2"):** Twelve Weeks' bystander paired playback, with one change on a refused stage. It applies to every paired action an owner other than P1 drives (grab, struggle, release or shove, knife combo, finisher), with no per-move lists. Codex's design stop and the Twelve Weeks reading are in 20261203-r207-paired-relative-pose-report.md.
      - **The owner sends a world reference.** At each stage start, P2's PC sends Twelve Weeks' world-space animation reference (`apReference`: XYZ and quaternion), with the clip IDs, move ID, duration and elapsed move time, solved the way Twelve Weeks solves it (`paired.c` #L919, bodyshield #L304). Enter, hold and escape share one reference. This is the world frame, not only the partner offset: r205 episode 196 had 5 of 16 stages with correct relative spacing whose whole pair faced 125-153 degrees wrong in the world.
      - **The victim's PC still signs it.** Twelve Weeks requires the attacking peer to send the start. We keep the project rule that the victim's PC decides attacks on its own player, so P2's PC sends the reference for a runner that grabs P2. This is the only intended difference in the start path.
      - **P1 plays it as a Twelve Weeks bystander.** P1 takes both bodies (P2's copy and P1's runner), suspends their ordinary writers (P2's player stream for the copy; P1's AI, navigation and ordinary animation for the runner), and plays each authored clip around the reference on the shared move clock. It blends from the two locally observed roots, with weight 0 at the start, exactly as `paired.c` #L2336 does. No first-frame snap.
      - **This supersedes, for these actions only, the "never move the infected" lines in items 39 and 41.** Moving P1's runner into the owner's frame is part of the Twelve Weeks blend. `mem::Player(0)` is never moved. An infected in P1's own fight stays with P1 under the existing conflict rule: if P1 starts its own paired action on that infected, P2's action ends by the existing path.
      - **P1's AI never starts a paired action on P2's copy.** Route the standing-grab selection through the seat check before stock code (r206 `victim_roots_native.hpp` #L284). A signed stage must not adopt an existing native attachment whose world heading differs from the reference by more than the tolerance (#L1103): detach and start it from the reference instead.
      - **A stage that cannot play is released like Twelve Weeks** (participant or clip unavailable, performers differ, expired): return before taking the bodies, clear the pair record, send no abort, and hold no transform. **The one change:** until P2's signed release or the action's terminal state, the runner's ordinary writer on P1 is P2's streamed root and yaw for that runner, not P1's AI. This is the Twelve Weeks analogue of returning a puppet to its owner's network stream. If P2's PC does not already send the runner's root while it owns the action, add it to the owner's existing per-frame stream behind a capability. P1's AI takes the runner back at the release or terminal state.
      - **Ask Claude before any other difference from Twelve Weeks.**
    - **Verify:**
      - Replay episodes 48-91 and 196 from the r205 session. **After each entrance blend completes, and at release**, the runner-to-copy vector in world space and both yaws must match the owner's within 0.3 m and 15 degrees.
      - There must be no `host-grab-already-attached` without an owner stage.
      - On each refused stage, the runner follows P2's stream (journal the source per frame), and P1's AI does not drive it until the release.
      - Tally every grab in the r197, r201 and r205 sessions on both screens, and report which end on the wrong side before and after.

50. **r208: keep evidence for every whole paired action, and explain lost ordinary bindings.**
    - **Evidence** (report fix 3): keep a bounded first, contact and release sample for each encounter, occurrence and signed action on both channels, so the first grab and every finisher still have a three-body verdict after the render ring wraps. Make the digest derive its verdicts from that.
    - **Bindings: no one-frame drop back to P2's own navigation.**
      - **What happened** (diagnosis): on PC1, stalker #6453 was drawn within 3 mm of the host's root at render frame 35660. 31 ms later, at frame 35662, its rig was at the guest's own stock navigation locator, 8.92 m away, while the host's rig moved 0.017 m. The same drop occurred earlier at frames 35648 and 35650.
      - **Why:** the playback map left the actor out for at least one frame (`mappedBody` 0) without any recorded handoff decision. The guest's stock navigation, which had already drifted up to 9 m away, then won. Of the 4,085 no-slot refusals, 3,655 are this "previous binding absent" state on living members.
      - **Fix 1, recheck before dropping:** if a previously mapped actor's family or rig read fails while its live ordinary lease, pair, scope, handle, ID and generation still verify, recheck once in the same pass before publishing the omission (`HostRootFamily`, `enemies::Script` to `SetActors` to `Refresh`).
      - **Fix 2, the Twelve Weeks hold:** if it is still unresolved and no decision was made, keep the last committed root and the last verified pose until fresh, fenced input arrives. Never let the stock locator or stock animation take over for that frame. A positive decision (guest-AI handoff, physical fight, terminal state, unsupported family, changed identity) still takes its existing path at once.
      - **Fix 3, record the transition:** extend `infectedPlaybackTrace` to keep the first good-draw to divergent-frame transition per occurrence, even across map loss. For each frame record: the producer decision and caller, the owner, the binding epoch, the command sequence and limb time, the root branch and source time, stock/wire/chosen XYZ, and the post-pose rig XYZ.
      - **Watch item:** the guest's stock navigation drifting up to 9 m from the host's root is the underlying hazard. Report how far it drifts per actor, so a later revision can decide whether to keep it pinned.
    - **Verify:** run the diagnosis regression (unreadable first family read, valid repeat; then P2's action 276 local ownership; then reacquisition above the fence and an injected generation change). The actor's rig must stay within 0.3 m of the host root on consecutive ordinary frames, and no stale pose or root from the old generation may be used. Also verify evidence per the report's fix 3.

    - **From the r207 review (finding C):** when the bystander presentation ends on a killed or downed runner, do not restore its saved collider and hit-reaction bits. Twelve Weeks restores only a live body that is not downed (`paired.c` #L762-763). See the r207 review.

### Test plan changes after r206

- If a game freezes, wait **at least 30 s** before closing it. Keep both recordings running.
- Say the time out loud at the start of the hands-off camera check.
- Play through wave 3 to both final screens if the run gets there.

### r208 play (session `20261203T084208442869Z`)

The run completed all three waves. The waves stayed in step, P1's screen showed Encounter Complete, and nothing froze or crashed. The 5 s stall at the end was the user closing the game. Codex's review is 20261203-r208-test-report.md.

- **Grab sides:** 0 of 3 grabs ended reversed; r205 had 1 of 1 reversed.
- **Knife fights:** 97 of 167 phase starts passed the world-bearing test (0 of 16 in r205).
- **Ordinary playback:** no infected jumped more than 1 m onto stock navigation.
- **Still open:** the residual errors below. The punchable grabber is untested, because P1 never attacked a grabber.

51. **r209: the pair matches the owner exactly, at full blend and at release.**
    - **Facing error:** all three grab releases miss the limit with the same pattern:
      - the infected-to-P2 vector is off by 1.05-1.20 m;
      - both bodies' yaws are off by the same 22-28 degrees;
      - the bearing is off by 30-32 degrees.
      - The shop grab is still 0.72 m / 28 degrees at full blend (weight 1).
      - A common rotation of both bodies points at the world reference or the clip phase it was solved at, not at the blend.
      - **Inferred, check first:** `Owner` solves the reference from the victim's root *now* and the clip's authored offset at phase 0, but it can first see a move after the clip has started. Twelve Weeks evaluates the offset at the move's current phase (`psync_expected` with `skip_ms`). If that is the cause, solve with the offset at the observed phase.
    - **Refused stages:** 67 of the 76 retained refused stages are "owner clip or reference unavailable".
      - Split that reason into clip missing, reference not solved and timing missing.
      - Fix whichever dominates, so that two-clip stages play as authored pairs instead of falling back to the stream.
    - **Clicker #0250 (P225):** on P1's screen, P2's copy stabbed empty space. The infected was 12.56 m from where P2's game had it, after stages P225.0 and .1 expired on LAN. A refused or expired stage must leave the infected following P2's stream (GOAL 49), so find why it did not.
    - **Returns to P1's AI:** all 17 hand-backs to P1's AI ended "invalid destination" with 0 glide frames.
      - Follow Twelve Weeks' hand-back: glide from the last drawn pose onto the first valid ordinary locator, taken from the actual writer after release.
      - Journal the hand-back on the same uptime clock as everything else. It currently runs 16.4 s ahead.
    - **Journal for this item:** each writer row should also carry the signed wire, the move identity, both clip IDs and the reference used.
    - **Follow Twelve Weeks; ask Claude before differing.**
    - **Verify:**
      - Replay the three r208 grab releases, P69, the shop full-blend frames and P225. Each must be within 0.3 m and 15 degrees on both bodies at the end of each entrance and at release.
      - The 17 returns must show a valid destination and a glide.
    - **r209 result and Claude's decision (2026-12-03):** r209 proved the cause. The phase-zero solve on a victim already in motion reproduces the 28-degree error exactly.
      - **The problem:** r209 shipped the raw channel query at the observed phase, which overshoots 28 degrees the other way. The engine's channel query contains the root motion twice.
      - **Decision:** solve the reference with the inverse of the single-body placement (`psync_place(identity, current victim phase)`). This is the same Twelve Weeks routine the observer already uses forward, so owner and observer share one model. Offline it gave 0.083 m and under 0.001 degrees at full blend in the shop, and 0.074 m at release.
      - Keep the reference per native allocation, generation and lineage.
      - **Reporting:** report measured archive inputs separately from controlled offline replays, and label any missing native output as missing.
      - **This finishes in r210, together with item 52.**
52. **r210: finish item 51's reference solve (above), then counters that survive the run (diagnostics only).**
    - **Phase and release verdicts:** for each phase and each release, keep the writer, reference, blend weight, signed wire and both post-pass rigs at entry, first full weight and release. Keep them after the rings wrap (report fix 3).
    - **Combat bits:** record the saved and applied collider and hit-reaction bits, with each restore and each dead or downed skip.
    - **Leases:** per-occurrence session counters for all eight admission decisions, plus the longest hold streak, the stock-navigation drift maximum and the largest one-frame rig step with its writer (report fix 4). #6453's stock navigation drifted up to 6.05 m. Still only watch it.
    - **Absorbed exceptions:** the rings caught 75 AVs on PC1 (45 animation replay site 9, 22 enemy-animation site 53, 8 player-assets site 26) and 33 on LAN (native-memory site 87).
      - For each site, say whether the faulting read is our own guarded read or inside an engine call. Only the second can leave an engine lock held, as in Vestige.
      - Add a pre-check to any reader that faults routinely.
    - **Verify:** the first grab and all knife actions keep verdicts after the rings wrap, and a forced read-loss sequence reports the exact hold streak.

### Test plan changes after r209

- **P1 must punch or shoot a runner while it grabs P2, at least once.** Say "punch" out loud when you do it.
- Keep both recordings running until both final screens show.

### r213 play (session `20261203T122123159430Z`)

FPS is back to r208's level or better: paired frames are 12.4 ms on PC1 and 14.1 ms on LAN. All three waves stayed in step, and both PCs showed Encounter Complete with scores. Codex's review is 20261203-r213-test-report.md.

- **Grabs:** r208's shared 22-28 degree rotation is gone.
  - Grab 1: P1 shot the grabbing runner dead, P2's grab ended, and the release passed at 0.101 m.
  - Grab 2, P2 escaping a live runner: 0.49 m off, but both yaws were correct.
- **Returns to P1's AI:** all 13 retained returns are valid glides; r208 had 17 of 17 invalid.
- **Absorbed exceptions:** none inside engine calls. The site-53 precheck works.

53. **r214: no one-frame jumps of an infected on P2's screen.**
    - **What happened:** 8 of 9 infected jumped more than 1 m between consecutive evaluated rig frames on PC1. The worst cases:
      - #6453 moved 6.765 m in 16 ms (render frames 25077-25078, A1549). Its admitted host-ordinary lease and chosen root stayed fixed, yet the final rig moved 7.08 m away from that root. The root writer was `draw clock`, while the navigation branch switched from history to stock.
      - #0250 moved 4.69 m (frames 18897-18898, A869-870) onto the wire position.
      - #4947 moved 2.85 m on `stock navigation` while owned locally.
    - **#6453's stock drift** reached 16.5 m (r208: 6.05 m).
    - **Fix** (report fix 2):
      - Find which post-pose operation last moves the rig when the chosen body stays fixed, and keep the evaluated rig on the chosen ordinary root through writer changes.
      - A legitimate change of owner (local combat, guest AI handoff) may move the infected, but through Twelve Weeks' hand-back glide, never a one-frame jump.
      - Keep the fresh-input fence and the identity checks.
    - **Follow Twelve Weeks; ask Claude before differing.**
    - **Verify:**
      - Replay the three frame pairs above: the rig stays within 0.3 m of its target, or glides.
      - Every occurrence keeps its largest step, source and frame pair.
54. **r215: the pair stays matched through release, and a paired move waiting for its second performer is not treated as one-role** (report fixes 1 and 3).
    - **Release:**
      - Carry the owner's final two-body placement through release and the first ordinary draw.
      - #6002's escape left at 0.457-0.49 m, and P477's release was reversed by 145.9 degrees.
      - Record the evaluated clip phase per body at exit.
    - **Waiting for the second performer:**
      - 577 stages were refused or streamed. 36 clip-missing samples had a player move that defines two roles.
      - Use verified ordered roles and native move continuity to promote an available pair.
      - While a stage cannot play, follow P2's fresh stream through the signed release.
      - On P1's screen, P2's copy stabbed empty space next to clicker P429 again.
    - **Verify:**
      - The #6002 escape, P186, P396 and P477 pass 0.3 m and 15 degrees at entrance end, first release draw and next ordinary draw.
      - #7791's 0.101 m terminal result and its dead-runner restore skip are preserved.
55. **r214: "Encounter Failed" after a won encounter.**
    - **What happened:** both PCs showed Encounter Complete and the statistics pages (100 completion), then red "Encounter Failed" as the hideout loaded (A2050-2081, B2048-2079). B ends with P1 standing over a prone, jacketed figure.
    - **Known risk:** the Standalone r5 history: a partner kept or killed in the hideout triggered player-died.
    - **Fix:** trace the outcome and its issuing encounter sequence across the statistics page, partner retirement, hideout entry and the first banner. Capture the returned partner's identity and life state. If the cause is clear in source, fix it. Otherwise ship the trace.
    - **Verify:** a won three-wave run keeps its credit into the hideout without a failure banner, and a genuinely failed run still fails.
56. **r216: attribute the remaining frame spikes (diagnostics only, report fix 5).**
    - **Spikes:**
      - B760 and B1241 had 14.8 ms script service in `otherUs`, against 2.5 ms in r208.
      - Host pose peak 45 ms, against 25 ms.
      - Status serialization 393 ms, against 259 ms.
    - **Fix:**
      - Time pose work, script sub-parts and evidence snapshots separately, by thread.
      - Attach uptime and actor to the pose peak.
      - Add a test that fails if any hot reader (sites 9, 26, 87) calls a page query.

### Test plan changes after r214

- If you can, have P1 **punch** (not shoot) a runner while it grabs P2, and say "punch" out loud. The lethal shot is verified; a nonlethal hit is not.
- Keep both recordings running through the return to the hideout, to catch the banner.

## Each revision

1. Check the game is closed (the build scripts also refuse). If it's open, wait and retry every 10 minutes.
   Don't build while the user plays.
2. `python -I tools/standalone/new_revision.py rOLD rNEW <slug>`, then implement, add a test with one `PASS rNEW` line,
   and run the full checklist in `CODEX_HANDOFF.md` through `deliver.py`. **Never install, launch the game, change
   profiles or arm the recorder.**
3. Write `handoffs/codex/<date>-rNEW-<slug>-report.md` (template in `CODEX_HANDOFF.md`) and add a dated bullet to
   `COOP_ONLINE_MEMORY.md` section 1.
4. If a step fails twice for the same reason, or a fix would break an authority rule, stop the backlog and write
   `handoffs/codex/BLOCKED.md` saying why.

## When the backlog is done

Write `handoffs/codex/TEST-PLAN.md` for the user. It names the newest delivered ZIP, says what to try in one Assault
run as P2 (dodging infected, finishers, letting runners hit), and says to tell Claude "tested rNNN" afterwards. Then stop.
