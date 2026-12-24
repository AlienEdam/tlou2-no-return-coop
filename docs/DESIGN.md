# How it works

## Human target selection

The host records ordinary human polls in `humanTargetDecisions` beside the original
`humanTargetChoices`. A selected target is the actor read before the poll. A verified
preference only confirms what the preference component held. The next valid target
and elapsed time come from a later poll on that same life. A shot's aimed-at seat is
independent. Join host shots by both boots, run, encounter, book, spawner,
occurrence, both enemy IDs and generation. Use the host emission time and order
even when the shot serial is zero.

For target, move, sight, reach and availability, −2 means skipped and −1 means
the read failed. Zero means no target, move or positive result. Target seats are
1 and 2, with 3 for another actor. Shot seats are 0 and 1. Poll totals include
unchanged readings. The last 384 changes include the first 800 ms of verified
P2 preference while P1 stays selected, with gaps up to 500 ms. An eligible retry
is recorded only for an idle human seeing P2 alone beyond close range. The extra
preference request runs only in offline tests.

The host also records `humanFireDecisions` regardless of the optional human
state trace. Compare only the same life and frame, including both player
generations. Each of six stages retains its last 96 observations. Seat totals
retain search outcomes, gate codes by selection and actual aimed calls after
eviction. Compare the original context player with the input or shield player
used. Missing or expired evidence cannot establish a refusal.
The poll gives the pre-request selection and the preference at completion.
Search records the coordinator's own contact checks and ratings. Motion and
fire checks report their native results. Code 4 allows normal dispatch. An
attempt counts synchronous weapon calls separately from its return byte.
Weapon rows identify the actual aimed actor by ID, generation and seat, even
without a relay. All seats here use 1 and 2. The last stimulus compares the
stock seen and heard clocks. A tie gives no ordering.

Only the direction-input and captive-controller reads can use the selected
partner in place of a local player. Both require a fresh host roster entry,
the same living human, both seats, a matching contact and the original
operation's P2 operand. Scripted, ambiguous or stale choices retain stock.
The coordinator, threat scores, line of fire and preference policy stay stock.

## Movement during a shield hold

The opening melee action can end while the player still holds a living captive. The guest remembers which body to check from the current stock shield reading, before the human hold code can reuse an earlier sample. Before submitting an ordinary host position for that body, the guest checks the physical player, both shield handles, the target identity, family and health again. A live match leaves placement to stock. Release or an uncertain reading lets ordinary movement resume from the same living body's current pose. The first write keeps that pose. Later writes share a 10 cm limit per frame until the body catches up, even without a signed win. Fresh proof restarts the return. Death or replacement clears it. The final position for a dying human still follows the host. Combat priority, carry acknowledgements, playback and movement clocks keep their existing rules.

## Human death after a surviving hit

When a confirmed host death leaves a human alive on the guest, the original hit stays issued. A positive return schedules a check on the next roster pass. The guest accepts a moved body only when the same handle and generation resolve the same enemy and both the body and health component moved. It checks both players for combat and verifies the living actor and positive HP again before calling for death. A failed call leaves the rest of the roster running. The roster can retry once after a fresh living reading at least one second later, even without Assault cleanup. Only a subsequent dead reading confirms the death. The guest never awards credit.

The roster and Assault cleanup share a request count and time for the guest enemy ID, handle and generation in this encounter. Either can go first. A retry needs a new living reading at least one second after the last request. Faults count toward the three-request limit.

In the dispatch journal, `guestHumanHit` identifies the first blocked health check and reports stock protection separately. A positive return without a recorded block leaves the cause open.

## Missed shield entries

r692 identifies the stock shield bit and both ordered role clips at selection. The observer waits for a missed check and at least 64 ms from submission. For up to 500 ms it may start one victim layer against the signed owner's measured reference. The move and frame must agree on target, serial and clips. A guest owner also signs both allocations in the move. A host owner supplies them with the paired frame. An observer missing that measurement may request it for the current serial over the existing authenticated player channel.

Only requested extra frames carry the signed measurement flag. They bypass combat ownership and ordinary playback, including on release. An existing infected stream keeps its normal route. A matching new frame renews before the previous deadline is tested. One-way transit is capped at 150 ms. Queue and service time share the remaining 150 ms budget with a minimum of 34 ms. Phase projection includes all three delays. A last check at playback requires both actors alive and unchanged, a free victim, no existing victim clip and no fight involving the physical player. The final dispatch checks both signed serials again. An unconfirmed layer is cancelled before leaving the script callback. On release, END or native attachment, cleanup checks the exact victim, sampler, instance, asset and data before stopping the layer. A busy read can retry for up to 450 ms. No attacker, combat, native acceptance, hold or position writer is added. The separate grab journal retains 16 grabs with 160 events each, preserving the first and last 80 events on overflow. Controller observations, signed stages and contributing victim draws share the grab number.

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
| Encounter scoreboard | the host confirms hostile deaths and completed grapple saves. Each physical player supplies its native encounter accuracy, local stock shots, head hits and verified restores received | both display the host's signed final totals for the selected encounter |
| Breakable glass and other stock physics destructibles | the physical player whose shot or melee impact fractures the rigid body | finds the same authored object and rigid body and submits the stock destruction impulse once |

New melee attacks miss a life once the host records death or accepts its kill. The guest uses the matching host roster entry. The original local handle follows relocation and excludes recycled actors. A signed start, an interrupted move, a local guest zero or a paired hit held at 1 HP cannot mark a life finished. A swing started before confirmation can lose its target on the next query. The host also rejects a late physical contact when the existing paired rule already limits its damage to zero. An existing paired move can still complete its own synchronized second part.

The host can settle an unnumbered guest death notice after a verified guest-origin hit reduced the same enemy's host health. The host must independently sample the living enemy at 1 HP for two seconds, with at most one second between samples. The hit and notice each expire for this purpose after 30 seconds. Healing during the low-health interval or a new actor generation cancels recovery. The existing native death service respects paired actions and owns the single settlement.

The host records the stock item, quantity, loaded ammunition, upgrade bundle and placement of each authored world pickup. A guest that supports shared loot uses those values in its own stock constructor. An openable restores the host's saved contents through its normal open action, which also creates and attaches the child. Both peers advertise support in a signed loot message. The host replays its choices and completed claims to a late guest.

When both peers advertise support, the stock Assault supply-drop script opens each player's box and rolls its ammunition and crafting materials locally. Only pickups from the two verified spawn calls in that script bypass shared claims. The encounter manager still controls the box's appearance and scoring.

Each PC rolls runtime drops for its own character and equipment. A mapped enemy's spawner, occurrence, host generation and successive drop slot identify corresponding pickups across different local item types and landing positions. A slot that exists on one PC can be collected there. Player-owned drops use the producing seat. A runtime drop from an authored prop uses the prop's placement and drop ordinal. A loose item with no identified producer uses its initial placement and occurrence. The host keeps one reservation until the collector reports stock retirement or refusal. The observer retires its own body through stock. The host also recognizes the original item-and-position keys from older peers.

When a signed guest player stage competes with an enemy attacking the host player, peers that support stage priority compare the two starts on the host clock. The host publishes its verdict for the bound target. An earlier guest stage can enter guarded stock playback. An earlier enemy attack retains its reaction protection. Lethal damage settles normally.

With two compatible peers the physical holder sends a signed human shield link on each change, repeats it on the next distinct network tick and renews it every 30 ms. One unreadable link can keep the number without refreshing the sample. The swinging player's PC alone filters targets, new moves and melee contact. A registered local pair continues. A witnessed release, signed end or 125 ms without fresh proof clears the filter. A swing admitted before the first message follows ordinary damage rules on both PCs. These human messages stay unchanged. With the separate infected capability, a living infected hold also needs the signed entry and matching actors. The host compares live holds and active openings by start time. An opening ends with its player action unless the shield was already seen. Both signed queues retire earlier openings or attacks for that infected as soon as they accept END. A verified shield survives the opening END. A solo move without a defender cannot block a grab. Both playback routes record the accepted entry. If the copy confirmed only the player’s opening, a fresh infected shield can identify its signed follow-up on the same actors. The copy remembers up to 32 ordered stages. A guest must also supply the matching role tracks and body generations. The shield does not mark an unplayed animation as played. For a guest hold, each win protects the copy for 100 ms from a successful host send and the holder for 100 ms from receipt. The first win travels twice with the same serial. Empty packets cannot extend protection after release. A tie keeps the attack. The holder supplies fresh relative positions after entry and the last verified world position on release. Only the captive copy follows. Guest movement resumes from the current body with a bounded correction, including after a knockdown. Bullets follow normal damage rules.

A matching signed lethal shot can reach a verified physical shield through the paired death service. On the holder's PC, the game must report the same captive killed and at zero health before the script requests player-end-meatshield once. This uses the physical shield link independently of the partner's melee lease. A changed holder, link or victim cancels the request.

For identified melee hits, the host checks the enemy’s registered participants. Melee from the other player skips the reaction and can spend only health above 1 HP. An enemy already at 0.5 stays there. A verified enemy grab puts the player in the victim role. It grants no melee floor and cancels any earlier guest finisher hold. A detached finishing debit with no enclosing event can identify the victim through either player’s current action or a previously polled body. If neither player action nor a previously polled body identifies the victim, stock can spend the last point. Prediction alone records no damage.

The host discards damage below the floor. Ordinary setters, caps, guns and explosives keep their stock behavior. Signed stock contacts use the same running fraction inside and outside a pair. The host records an observed guest wound in the usual death history.

Guest melee writes and reports keep their raw HP, including zero or a fraction. Two local stock death checks can defer death while the local participants match a signed host sample at most 1,500 ms old. During that hold the living roster reports at least 1 HP. Local release or lost evidence starts a 1,500 ms wait. Only the guest seeing the original local pair end permits a health increase. Later hits in the same fight keep the original deadline. A deferred copy can take signed living HP once per fight. Even before the first correction, another fight requires a different local action handle, generation or partner and a fresh signed match. The latest accepted page must have been read from the socket on time. An unfinished read can delay expiry by up to 250 ms. An unreadable health record allows up to 400 ms from the first failure for the script to retry, including a missed read immediately after the setter. A queued packet cannot authorize a write or move the deadline. Ordinary roster decisions still use the network pass time. Release requires two distinct live players in their own seats and either an empty action or a verified change of partner. Incomplete or duplicate rows supply no answer. A failed correction can retry within the original window. The script rechecks HP and the count of observed changes immediately before the setter. An intervening change requires a newer host observation. Host death or timeout returns control to stock. Turning off engagement and both finisher presentation switches disables the protection.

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

A personal melee effect requires a recognized script and matching live participants. Changed programs keep stock feedback. Shake contributions name the enclosing mixer request. An unverified slot has no originating script request. The trace counts failed writes and successful reuse of bank entries over the process lifetime. Reader skips apply only to the current snapshot. Overlapping windows share surviving samples by serial.

## Diagnostics

- `NoReturnCoop.status.json` and `.movement.json` in the game folder: state, counters and refusals for the session.
- `NoReturnCoop.freeze.*` / `.hang.*` and `NoReturnFreezeCapture-r206.exe` (built from `tools/freeze_capture.cpp`): thread stacks when the game stops producing frames.
- Switches live in the `[NoReturnCoop]` section of `NoReturnCoop.ini` in the game folder. `MeleeTrace` (melee trace rings) is on by default.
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

## Victim camera evidence

The default victimCamera trace follows the local physical seat. A protected
injury, verified victim finisher, local zero attempt or melee-killed event can
open it, even in solo play. Match an injury by actor, generation, binding,
episode and time. Compare at the same contributing phases and relative pose.
The last 96 request observations can contribute up to 350 ms of lead-in.
Keep up to 34 seconds from onset and 1.5 seconds after handback within that
limit. A verified playback start reopens the tail after an ordinary setup frame.
Keep the first 128 rows and rotate the rest of 8,192. Check contentionDrops,
overwritten and snapshotGaps. Sequence numbers also advance on filtered events.

Set, direct, reset, look-lock and animated rows come from existing call sites.
A rescue-look-lock records our existing camera control command and its dispatch
result. An animated clip identifies a start only. The two typed move words are
in definition order. cameraInfoSlot requires an exact start pointer match.
Unknown selectors, missing reads and null matches cannot establish a choice.
Pair rows distinguish native registration and contributing role samplers from
presentation layers. During layer playback the phases can be issued values.
A missing native read leaves the pair unknown. pairSide is the signed horizontal
cross product from the displayed victim toward the attacker and the camera.

managerRequest is the last stable setter source we could read. It can show
a death selector even without a hook there. Calls replaced between observations
can be missed. Head and next are ordered controller samples. samePose compares
position and orientation with the final projection. Neither a request nor
stack order alone proves sole ownership in a blend. The two controller samples
are raw scalars, without a claim of blend duration or clip phase. The primary
view supplies final position, quaternion, forward and FOV. Sample every 16 ms
with early changes and handback frames, at most four samples per 16 ms bucket.
The observer never starts or restores a camera, calls a game function on a
live object or decides a rescue. If layout verification fails, omit the extra
controller, move and request payload reads. The main projection remains separate.

## Protected injuries and playback

The original rescue channel owns the injury and health. Presentation reads the
existing binding and verifies both seats, link, card, scope and physical identity
before selecting or playing a move. No extra write guard or patient cache exists.
The ordinary late-death gap after a disconnect remains possible. Compare the
paired-kill journal's quiet command, primary-zero-request and primary-readback
with the presentation end, patient episode, binding and health counters. Missing
identity or a missing readback leaves the outcome unknown.

With DeadlyBitePlayback on both PCs, a lethal hit by the verified holder in
an open, wall or low-cover struggle commits one animation decision on the
victim's PC. Each PC tries stock first. A pending stock choice or retry
keeps its place. After stock refuses the move or fails to start both roles,
a separate authenticated message can supply the injury, actors, generations,
hold, clips, placement and time. The observer must also have the matching down.
Check both paths and the floor. Keep a safely submitted command while its
sampler is pending and issue each missing role once at injury-relative phase.
Confirm through 450 ms. A later stock selection still runs its own checks and
can take over matching layers. Keep help available during independent playback
and stop it on acceptance, conflict or timeout. Only fade proven owned layers.
Neither signing nor independent playback grants time.
Outside melee cannot interrupt the pair or take the grabber below one HP.
A completed rescue exit before the hit wins.

For the original stock path, a verified two-role start adds the longer clip duration once to the original
bleed deadline, up to 30 seconds. Both roles use time since injury for alignment.
Setup stays local. The ordinary rescue prompt and hold remain available until
both roles start. An accepted rescue cancels any pending setup retry. Verified
playback closes the offer until playback ends, with the full tier at the clip
boundary. Losing a partner or attacker stops playback without changing the
deadline. Setup and partial starts add no time. A repeated signed cue cannot
restart the episode. Ordinary rescue credit and team verdict rules still apply.

Borrow an existing layer without stopping it. Track an owned layer by actor
generation, sampler, instance, asset, data and phase. Retry only that layer.
Cancel an unconfirmed submission synchronously and retry a failed dispatch only
before yielding the VM, with a complete empty scan. Watch for 450 ms without
holding rescue. A late same-name track has unknown ownership and cannot be
stopped by name. Unconfirmed cleanup remains unresolved at the bound.

The optional finisherPresentation history records action, roles and stop
decisions. Cleanup codes in order are unverified, retry, requested, replaced,
expired, gone, borrowed, cancellation dispatched, cancellation failed, unresolved
and absent at this sample. The adjacent rescueEvidence fields use the existing
hit and player draw callbacks. Each program attempt invalidates earlier evidence
even within one frame. Hit ID refers to the original hit record. The pose row
names the seat, episode and render frame. Require visible
output, program completion, positive weight and advancing phase to claim a
contributing player clip. A zero clip is unknown. These fields do not recover
a stock death selection, attribute a deferred callback to a particular command
or certify an attacking NPC's evaluated layer. There are no selector probes.

## Personal melee feedback

Only a verified personal melee request from the partner can suppress an indexed
shake or the script's pad call. The fast VM saves attacker and defender in
registers 1 and 2. Check the predicate, command, helper chain, current event or
hit callback and both live seats again at dispatch. Any local participant,
ambiguous role or stale identity leaves the cue with stock. The separate
controller notification runs once with its original arguments.

The default impactFeedback status table records the 500 ms lead-in and a
1,500 ms tail from the last partner event. TraceImpactFeedback=0 disables
collection. Rows use the fields string for column order. Time is uptime ms,
monotonic microseconds and UTC ms. Direction 1 is player attacking, 2 player
defending. Seat 1 is physical, 2 partner. Tested role 1 is attacker, 2 defender,
3 either. Zero denotes missing identity. A destination of 4294967295 is unknown.
Float bits are unsigned IEEE binary32. Pose arrays contain XYZ, XYZW and lens
or null. Input rows carry the two raw axis pairs received by camera assist.
Match by scope, action generation, frame, request and render sequence. A
contribution is the input and output of one active shake slot. It can be blended
away before primary render. A stack head is a candidate until its pose matches.
The pre-mix lens is available only for an exact matching controller pose.
A stock return alone cannot prove visible movement or hardware vibration.

## Rescue camera handback

With TraceImpactFeedback enabled, rescueCamera keeps the last 12,288 observations in status independently of the partner impact window. Match scope, grab, press and physical victim flag. An accepted start opens at most 33 seconds. Release keeps three seconds of follow-up. A new rescue supersedes the old window. A change of scope excludes the new room. Gaps, drops, rotation and absent callbacks leave unknowns.

The tick is local milliseconds. Frame and us use the impact trace clocks. The seat slot and life identify the physical player. Owner 1 denotes physical, 2 partner, 0 unclassified. For set, direct and reset, known means the setter returned and result means non-null. An update-return follows the whole physical melee camera update. Neither proves the final view. A lock is a script decision. Input values are assist arguments, never a device poll.

Render rows record the physical melee controller and observed state (0 ordinary, 1 paired, 2 unknown), action address, generation and verified move when available. Pending, source and line describe the last manager request. A stack head with table 0x2c12978 identifies the melee camera even if selector is unknown. Matches means the head pose equals the primary projection pose. Check camera generation, blending and the next selector. The four values are float bits for the rendered quaternion or input axes. Known on these rows means the read succeeded. Zero identifiers are unavailable. No trace row commands a release.

## Guest rescue camera

The host's signed rescue phase identifies the helper and infected tracks and
the target. The physical guest helper renews force-melee-camera-target while
both tracks play locally and the same sample owns the displayed copies.
One idle script frame can make one request. The stock setting expires without
renewal. The guest creates no melee action and sends no camera message.
Camera checks skip the frame when the standing, roster, link or signed phase
read is busy. Each placement publisher also records the two actors and the
signed sample in a small snapshot. The camera reads it once and skips a busy
or replaced sample. Playback never waits for the camera. The bounded
helperCamera history records the frame and reason for each request or refusal.
It cannot identify the final rendered view.

On the reverse save the physical victim can follow an infected that moves
in memory. The original handle, generation, entity, players and scene lookup
must still agree. Refreshing that address preserves the original reservation
deadline and the one-time saved-player start. If release or timeout coincides
with movement, cleanup checks the same witness and reservation before fading
the owned layer on an idle infected. It does not renew the press.

## Rescue and stunned-target evidence

Both seats record local observations by default. For an offline control set
`TraceCombatDecisions=0` in the existing Standalone section. The option does
not change input, health, clip or message decisions. The background status
writer adds three groups to `meleeTrace.combatDecisions`.

* `rescueDamage` starts at acceptance and follows each victim for up to six seconds.
  It cannot attribute a change inside the stock start call. A signed debit
  uses the verified settlement readback and never takes another HP sample.
  It retains 64 first changes, 128 changes and 128 signed hit, roster and
  entry observations. Compare the local generation and component before
  attributing a loss. A polling gap has no proven caller.
* `stunInputs` keeps 256 physical edges. It shows the preceding search
  (at most one frame and 100 ms old), a later same-frame search if seen,
  and the recorded reason. Match within the same room using the local
  generation and the local stun or arrival clock over the preceding 15 s.
  Other recent stuns are context only. Eviction from the existing wound
  ledger can remove a match on later status refreshes.
* `wallFit` keeps 96 local predicate samples and 96 decision outcomes.
  The checks are raw stock operands published after the final decision.
  Guest reference cast and action samples describe that later instant.
  The recorded script step identifies where the VM operands came from. Null means unavailable or unreached.
  Join the two seats by grab, press and enemy IDs. A peer reply cannot
  supply a missing local predicate. No extra stock calls or wire fields.

Each history writes newest first and reports losses, overwrites and omissions.
Row text is capped at 1 MiB each for input and predicate histories and 512 KiB
each for the other four. Only the writer formats these rows. Match the status,
writer heartbeat, fallback recovery file and binary trace by PID and process
birth. The writer checks the mapping every four seconds and on shutdown.
