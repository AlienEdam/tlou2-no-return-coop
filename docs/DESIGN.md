# How it works

## Roles and authority

P1 (host) runs the No Return encounter: spawns, enemy AI, waves, credit and the run's outcome. Each player owns their own character. Every event has exactly one deciding PC; the other PC plays the result.

| Event | Decided on | Other PC |
|---|---|---|
| Spawn, identity, wave credit | host | creates the matching copy |
| World resource | host orders claims for each encounter occurrence | the winner runs the stock pickup once. The other seat retires its matching world object. A late peer replays completed takes and opened containers. |
| Chase movement | host | feeds host positions into the game's navigation step |
| Enemy attack on a player (windup, strike, contact, dodge window) | that player's PC | starts the same native move with the owner's input frames |
| A player's own move (swing, dodge, finisher) and its target | that player's PC | plays it against the same enemy and never re-chooses the target |
| Enemy mark and spoken warning | the marking player chooses a recording using the partner's last signed position and facing | resolves the same enemy occurrence and plays the signed recording on the marking character |
| A player's hit on an enemy | attacker's PC | host applies health once and ignores its copy's own hit |
| Death | whoever lands the kill, held while a paired move still plays | plays the death |
| Encounter scoreboard | the host confirms hostile deaths and completed grapple saves. Each physical player counts local stock shots, head hits and verified restores received | both display the host's signed final totals for the selected encounter |
| Breakable glass and other stock physics destructibles | the physical player whose shot or melee impact fractures the rigid body | finds the same authored object and rigid body and submits the stock destruction impulse once |

The host can settle an unnumbered guest death notice after a verified guest-origin hit reduced the same enemy's host health. The host must independently sample the living enemy at 1 HP for two seconds, with at most one second between samples. The hit and notice each expire for this purpose after 30 seconds. Healing during the low-health interval or a new actor generation cancels recovery. The existing native death service respects paired actions and owns the single settlement.

The host records the stock item, quantity, loaded ammunition, upgrade bundle and placement of each authored world pickup. A guest that supports shared loot uses those values in its own stock constructor. An openable restores the host's saved contents through its normal open action, which also creates and attaches the child. Both peers advertise support in a signed loot message. The host replays its choices and completed claims to a late guest.

When both peers advertise support, the stock Assault supply-drop script opens each player's box and rolls its ammunition and crafting materials locally. Only pickups from the two verified spawn calls in that script bypass shared claims. The encounter manager still controls the box's appearance and scoring.

Each PC rolls runtime drops for its own character and equipment. A mapped enemy's spawner, occurrence, host generation and successive drop slot identify corresponding pickups across different local item types and landing positions. A slot that exists on one PC can be collected there. Player-owned drops use the producing seat. A runtime drop from an authored prop uses the prop's placement and drop ordinal. A loose item with no identified producer uses its initial placement and occurrence. The host keeps one reservation until the collector reports stock retirement or refusal. The observer retires its own body through stock. The host also recognizes the original item-and-position keys from older peers.

When a signed guest player stage competes with an enemy attacking the host player, peers that support stage priority compare the two starts on the host clock. The host publishes its verdict for the bound target. An earlier guest stage can enter guarded stock playback. An earlier enemy attack retains its reaction protection. Lethal damage settles normally.

With EngagedNoInterrupt enabled on both seats, the host publishes which player owns a signed infected fight. The other player can deal melee damage while the sequence continues. A stock lethal finisher and rescue during a hold pass through. End, dodge, escape, confirmed death and expiry release the target.

Never move the local, physical player from remote data, and never take an enemy out of the local player's own fight.

## Joining and network

- JOIN RUN replaces the guest's run with the host's: seed, difficulty, Custom options, board and hideout. The guest keeps its own character (`src/lib/run-join/`).
- Two UDP channels share the ports 28772 and 28773: a control channel for character selection and board pages, and a run channel for rules, starts and gameplay. Each attempt has its own key and packets are authenticated (`src/session.inl`, `src/lib/join-run/`).
- New message content goes behind a capability flag, so older peers keep working.

## Replication

- **Players:** each PC captures its own player's animation command list every frame and the partner replays it on the local copy. This follows Twelve Weeks (`src/third_party/twelve_weeks_anim/`, `src/tw_player_*`). Movement uses the owner's root with buffered playback.
- **Enemies:** the host streams each enemy's root, motion and animation state; the guest's copy runs the native move with those inputs (`src/enemy_*`, `src/lib/enemy/`, `src/lib/method6/enemy/`).
- **Melee:** paired moves (grabs, finishers, stuns) play as signed stages decided on the performer's PC. The observer blends both bodies into the clip and hands them back from the displayed pose on release (`src/paired_*`, `src/bystander_*`, `src/melee*`).
- **Combat feedback:** shots, wounds, blood, sounds and deaths are sent as events and played with the game's own effects (`src/player_shot_*`, `src/enemy_wound_*`, `src/audio*`).

## Engine facts worth knowing

- Every hook site is pinned and verified against the retail executable before anything is patched (`src/retail_pins.hpp`, `tools/retail.py`). A call-only code range can accept a supported entry jump when the retail file proves the fingerprint and all differences are within the first 14 bytes. An overlap with any Standalone write refuses startup. Status records accepted jumps in `foreignEntryHooks` and the one-time 15-second comparison in `latePatches`.
- The engine can move an actor in memory. Identify actors by id and generation (`+0x94`), not by pointer.
- Readers that run every frame must not query memory pages; it costs the frame rate. Use the plugin's protected reader.
- Avoid depending on full skeleton poses on the wire. Native moves driven by the owner's inputs look better and cost far less bandwidth.

## Diagnostics

- `NoReturnStandalone.status.json` and `.movement.json` in the game folder: state, counters and refusals for the session.
- `NoReturnStandalone.freeze.*` / `.hang.*` and `NoReturnFreezeCapture-r206.exe` (built from `tools/freeze_capture.cpp`): thread stacks when the game stops producing frames.
- Switches live in the `[NoReturnStandalone]` section of `NoReturnStandalone.ini` in the game folder. `MeleeTrace` (melee trace rings) is on by default.
- `tools/evidence/session_digest.py` compares both PCs' files from one session (edit its PC paths first).

## Paired kill evidence (r533)

The default enemy-motion writer drains a 2,048-row ring into `pairedKills` on its background thread.
The two player seats are observed independently. Signed receipts, verified performers, post-pose
root reads, stock requests, health readbacks, controller changes and stored mode changes are separate events.
Use `python -B tools/paired_kills.py host.jsonl guest.jsonl --output paired.json` on archived files from one play.
The optional `--symbols sidbase.bin` resolves move and clip names locally. Preserve the integer IDs.
A phase sample has its own frame and age. Remaining clip time assumes normal speed. Only an observed
poll at phase one supplies an end timestamp. Both roles need a playing poll strictly between request
and end. Version 3 assigns each attempted observation a per-pair sequence before checking capacity.
Require consecutive pair numbers from the request through both ends. Earlier files without this
sequence retain raw evidence only. A fresh snapshot on any row can contradict phase progress.
Repeated snapshots and request phases cannot supply either required poll.
An unavailable clock preserves verified cast facts. A restart keeps actor IDs without the old move.
A peer match requires a shared clock bracket and mapped life.
A draw reports the post-pose root and latest script sample. It cannot prove camera visibility.
A dropped row, unverified controller or missing readback leaves the corresponding question open.

The observer reads controller handles, resident definitions and bound animation samplers directly.
A missing or ambiguous cache leaves the clock unknown. The local interval includes both performers,
their controller owners and action generations, both primary health pools and the selected tracks.
Either performer can leave first. Follow the same attacker's stored mode through an empty action
or missing victim without extending pair timing. Copy handback closes timing and preserves the
bounded watch for the original exit and the next victim action. Causality and effective protection
remain unknown. The reader closes an interval on loss, replacement or
restart and compares the last publication per performer in each render. An explicit handback identifies
the end of copy playback. Unknown successors keep their IDs and separate stock request evidence.
Unsupported live observer entries are skipped before admission. The shared startup audit remains fatal
on a pin or patch conflict after admission.

## Player death choice

The health status under downAndRevive includes deathChoice by default. TraceDeathChoice=0 disables
this observer. FinisherPresentation controls the visual hold independently. Stock alone calls the
selectors. A saved choice never requests a native death, a different reaction or a physics handoff.
The presentation description holds the episode, optional move, zero to two clip IDs and a kind
(unknown, clip, pair or physics). Only a verified pair currently acquires the rescue hold.

Use unsigned 64-bit integers, including when reading JSON. Merge injuries, path and draws by seq.
The changes ring preserves copies of draw transitions with the same seq. Follow parent for nested
work and root for an incident. An injury links the triggering incident to a signed episode. Before
that point episode may be zero. A callback can belong to the injury without proving which earlier
action caused it. The command and delivery serial points into pairedKills, where the two roles,
registrations, sampler phases, references, exits and successors are tracked. Zero means no receipt.
Do not associate independent events by time, pooled address or repeated clip ID.

Across PCs match hostBoot, guestBoot, run, encounter, owner (host XOR seat), and episode.
Seat zero is physical. Binding, scope, actor, slot, generation and graph serial are local.
A reconnect can replace the transport key. Require the retained patient and a new signed binding.
Frame is the simulation frame except on draw rows, which use the render frame. us is local
monotonic time. Match echoUs to the same movement ping on the two PCs or the motion journal.
If the guest sent at G, the host received at H and the guest received at R, host minus guest
offset lies in [H-R,H-G] for that exchange. Keep the whole interval. Zero, stale, dropped or
unmatched exchanges cannot establish simultaneity. lost counts producer contention, overwritten
counts eviction. Inspect both and the hook mask before interpreting an absent event.

The low eleven hook bits in order describe attack choice, lookup, row action, state action,
ground fall, air fall, Death entry, physicalization request, fallback, matcher and fall reference.
A bit means registration succeeded. Runtime entry still requires a row. Integer data arrays use
the field order below, padded to twelve with zeros. F denotes the exact binary32 bits. An all-ones
64-bit sentinel means unknown. A zero pointer can indicate a missing read.

- strike gives hit ID, attack pointer, source, extra. hit gives ID, attack and enclosing hit ID.
  actor gives symbol, deferred flag and packet. command gives paired serial, quiet bit, first value,
  count and caller RVA. delivery gives serial, symbol and deferred flag.
- attack gives hit ID, attack, source ID, spawner, occurrence, kind, weapon, amount F, joint,
  head bit, part count and flags. contact gives point count, XYZ point F and XYZ ray F for bullets.
  posture gives input frame, sample us, input mask (aim, crouch, prone, sprint, jump in bits 0–4),
  observed displacement speed F (-1 unknown), XYZ position F and XYZW orientation F. Rotate the ray
  by the inverse orientation for local direction. Jump input alone cannot establish airborne state.
- set and debit give component, request (integer or F), return address and packed flags.
  before, after, attack-before, down-committed, choice-health and exposure-after give primary
  address, HP, fraction F and armor, the same four secondary values, primary multiplier and difficulty F,
  then the two zero tests. Ignore dependent fields when HP is unknown. dead-test and dead-return
  distinguish the actual positive native predicate from a covered return. exposure gives kind,
  deferred and secondary. exposure-result gives floor disposition and last predicate.
- prediction gives component, amount F, loss F, protection read, lethal decision, mode, floor,
  mode applies, grace, last chance, force and mode-two flag. predict-return gives component,
  amount F, three flags and the pre/post result. floor, debit-floor and held events record
  interventions. injury gives move, two clips and kind. A zero move leaves the ordinary down path.
- Controller entries give caller RVA, four argument words and the first referenced word where
  available for action builders. lookup gives attack, resource and caller RVA. lookup-input
  preserves twelve context words. match-return gives list, row, first word and checked index.
  lookup-return gives the filtered row, first word and optional output flag. A null row is a miss.
  Raw input words are evidence for comparison. They do not establish an impulse, chosen clip or
  counterfactual selection when the floor prevents the stock branch.
- draw gives visible in current views, program completed, resolved dominant body clip, phase F,
  weight F, uncertainty, serial, physics permission, controller delay F, visibility (unknown/no/yes),
  composite motion type (3 physics driven) and rig. Require matching completion, visible output,
  positive contribution, no uncertainty and advancing phases. A handoff requires motion change.
  Missing or ambiguous graph ancestry cannot prove a pose. Compare these rows with the episode's
  finisher start, interruption and per-role cleanup. Cleanup codes in order mean unverified, retry,
  requested, replaced, expired and confirmed absent. A request alone cannot prove disappearance.
