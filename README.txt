No Return Standalone r215

During P2's paired moves, the observer reads each performer's clip phase and hands a living body back from its displayed position. An infected whose second performer is still being verified follows P2's runner stream through release.

On P2, ordinary infected use one displayed locator for the body and navigation. On a verified return to local AI, the rig can glide to its first ordinary destination. The status records the evaluated rig before and after pose work and follows encounter credit, the score, the partner and the first banner on the way back to the hideout.

r213 fixes the low frame rate with two players. r210 had added a memory check in front of the readers that copy each player's animation, and those run on every frame once P2 joins. r213 puts both readers back exactly as they were in r209, which ran at full speed in the hideout. Everything else is the same as r212.

r212 removes the last per-frame memory query left from r210. The check in front of the game's pose function now reads the same memory through the mod's protected reader, so it still refuses bad data but never asks Windows about memory pages. With infected alive, r211 still ran at well under half of r208's frame rate.

r211 restores the game's frame rate. r210 asked Windows about memory before almost every read the mod makes, which cost a lot of CPU time each frame. r211 reads memory the way r209 did and keeps the new check only in front of the one game function that faulted. Everything else is the same as r210.

When P2 first sees a paired move in progress, it anchors the move to the victim's displayed position and facing at that point in the clip. P1 uses the same placement calculation to draw the pair. This test build keeps phase and release measurements, combat state changes and per-infected lease counts through the encounter for offline comparison.

P2's paired fights use the victim's observed clip time when a move is already in progress. An infected can follow P2's signed target stream while its second clip is becoming available. On release, a living, standing infected glides onto its first valid ordinary navigation locator. The writer journal records the signed frame, native move, role clips and world reference on the game uptime clock.

Guest infected retain their last verified position and pose through a temporary family or rig read failure. Each signed paired action keeps its first, contact and release evidence. A killed or downed runner keeps the collider and hit-reaction state set by the game.

When P2 is in a paired fight with an infected, the host plays the two signed clips around P2's world reference. Both performers blend from their current positions. If a stage cannot play, the infected follows P2's streamed position and facing until P2 releases it. Physical P1 keeps control of a fight it takes over. Both peers need r207 for this presentation.

Each native move gets its own world reference. Segments in the same move share it. On P1, both bodies suppress hit reactions during paired playback and the victim's character collider turns off. A runner grabbing P2 keeps its collider, so P1 can punch, shoot or knife it. P2's game decides the release. When a stage is refused or ends, each returning body glides onto its ordinary moving locator.

On a host freeze, the included NoReturnFreezeCapture-r206.exe takes two private thread-stack snapshots beginning after 2.25 seconds without a game frame. Signed-stage markers and a per-process file record the last native call and any exceptions handled by Standalone. Keep the helper beside the plugin. Leave a frozen game open for at least 30 seconds if possible.

In a paired infected encounter, the status file now accounts for every authenticated ordinary animation arrival by enemy, including the time before pairing and deliveries after death. A temporarily unreadable receiver can hold its last verified pose for up to 1.5 seconds. Playback resumes with fresh matching input.

During infected melee, both PCs record the positions, facing and visibility of the three participants after the game evaluates them. By default the game-frame callback owns the partner copy's locator, and animation passes only record any displacement. To opt in to r204's in-pass correction, set CopyPassReassert=1 under [NoReturnStandalone] in NoReturnStandalone.ini beside the plugin before starting the game. The status file reports the effective setting. A sealed Assault wave can create one missing guest body after a fresh host sighting and a short wait.

In a paired infected Assault, each guest wave member keeps the body its wave originally spawned. Its death is credited to the matching host enemy, even when the host birth arrives late. The host can close a wave with missing births and both players can continue. Each PC's status file records the member identities and timing from both players when both use r203.

In a paired Assault, the host decides when a wave ends, when the next wave can start, and when the encounter succeeds. You can keep fighting while your PC waits for the host. Both players need r202 or later for shared wave transitions.

After an infected Assault, the status file shows the first and latest ordinary animation refusals for each reason, the joiner's last enemy roster after disconnect, and who requested each recent melee camera change. Camera entries include the local look direction on both sides of the decision when the game exposes it.

During a signed melee move, the game can move an infected to a new memory address. The observer now follows the same living infected through that change after checking its encounter, spawn occurrence and native handle. The next stage still needs its own on-time playback and local fight checks.

The host checks P2's position against a time-matched movement sample and tests reach before moving the partner copy. Only a confirmed signed stage can move it. Pausing preserves the hang dump. If callbacks stop while the game keeps drawing, the watchdog saves a small diagnostic receipt and keeps watching.

During a paired host encounter, an unpaused script operation stalled for five seconds can trigger one Windows thread-stack minidump. Between callbacks, both the callback and game-frame heartbeats must be stale for five seconds. Continuing game frames can produce up to three receipt-only files per process. After exit, session_digest.py collects the available files into private evidence.

For a grab or paired attack, P2 signs the distance and facing relative to the infected. The host checks its proposed position against P2's measured world pose. Repeated stages keep a verified native attachment. The stage journal records the owner and relative errors alongside the actual correction in metres and degrees.

On the joining PC, a matched infected can play the host's hide, peek and movement clips
when a clip was authored on a different joint hierarchy. The guest checks the sending
body's skeleton and looks up the host's clip on the receiving rig. Its status records
the actor, body skeleton and clip source for cross-hierarchy matches and missing clips.

A signed infected melee stage can now follow one the observer received while the partner
was still approaching. The observer rechecks the original partner and infected on each
encounter frame for up to 500 ms. The combat journal shows the signed predecessor and
the last stage the game confirmed separately.

The host counts a partner's confirmed kill once for its matching spawn, including when the
partner's ordinary roster already shows the death. A queued finisher keeps its original
playback window, and a numbered bullet keeps its damage check. After a disconnect, host
status keeps the last encounter roster and shows guest kill credit and native deaths.

The host records its 32 slowest encounter script frames, including signed-stage queue depth,
oldest age, subsystem time and overlap with status formatting. Repeated signed samples of
the same bound action share a queue entry. A change of move, performer, generation or stage
order gets its own window. A verified hold already playing on both bodies can continue
without another native start.

Signed-stage journals record binding and sequence refusals, performer samples and contact distances during waits.

The host records live reach measurements and contact-frame eligibility for signed stages. Confirmed visual starts appear beside the host health and credit events.

P2 signs native paired actions with an infected in either performer role. The host uses the signed role order when starting the action on its partner copy.

The guest reserves the stock infected returned for a matching host spawn while its identity resolves. The wave journal records identity checks and guest phase transitions with the observed population and wave number.

The host journals melee debit arrival, signed stage arrival, health write, death credit and the first observed retirement of the bound infected. These observations use the existing death order.

Returned melee allocations stay pending until both native performers match. Runner contact and reach are checked again inside the original stage window.

The observer can take over a stable partner-only fight through the stock transition. A runner targeting the physical player keeps its action.

When a signed melee stage arrives, the observer protects the physical player's fight and waits up to the original half-second for any other occupied actor. Once the signed pair is available, the observer checks the move on the native performers. Each stage records its decision and any observed release.

During a partner's melee move, you can keep turning with the mouse or right
stick. Moves involving your own character keep their usual camera lock.

Local journals identify the lost player binding, first measured lethal refusal, contextual-prompt requester and target, and the seat and script source of each dodge-challenge counter change.

The runner journal records the accepted and observed entity, handle and body at strike and contact. Physical hit and contact-selection rows retain the live parent allocation before stock and signing.

When the partner copy has a signed finisher intro pending for a live infected, the observer refuses a different stock intro for that same verified pair before it starts.

A signed infected stage waits for a verified partner-only attack or the partner's signed runner contact to finish. The observer verifies the new root within the original deadline and records the first failed proof when an older signed action blocks the handoff.

P2 can sign the move, authored clip, role and native action generation for each performer in a verified infected pair. The host checks the selected definitions and both resident clips before a guarded start.

Guest wave records now identify the body returned by the early stock spawn, its last binding check, and the body registered for combat. These records can explain the extra Wave 2 enemies seen at TV Station.

When a stunned runner offers the partner both Grab and Strike, the observer hides those choices and skips their local input. The physical player keeps the same choices and input on their own target.

The two additional killing stabs seen in r172 each animate Ellie and an NPC defender. Their retail definitions and offline checks are recorded in the r176 report. This build carries forward the signed release from r175.

When the partner still holds its own older signed move on another infected, the observer can apply that move's normal release and recheck the new target inside the original deadline.

A signed infected stage now waits for a runner or stalker windup to release. A failed opening records both fighters and can retry once while it is still current and both are idle.

When a signed infected melee chain stalls, the observer can restart the next stage after checking both fighters and the target. The stage counts only after the game shows the signed move inside its original deadline.

During a standing infected grab, the escape prompt and the melee input that can advance it belong to the player being held. The observing player keeps their own prompts and input. This also covers the wall and low-cover versions of the same struggle.

P2's physical runner-hit history now records the bound strike, both native actions and the first missing contact condition. The owner also records what each observed contact selection did.

A signed stage can wait for the partner's fight with another infected to finish. The observer checks each frame and starts the stage only if the native pair releases within its original half-second window.

The observer can recognize a signed knife impact while the infected is still flinching. If the partner is still in the preceding dodge, the counter starts through the usual game action and counts once the partner plays it.

A signed knife chain can resume after the observer briefly loses the infected. The game checks the target, distance and both fights again. The two journals track phase delivery and the physical player's move at a lethal melee hit. Two updated peers can play a registered finishing move first identified at the hit. The host gives a lethal melee hit up to half a second to meet its signed move.

During a partner finisher the observer keeps its own camera. Both player seats identify the requester during animation changes. Four additional melee-camera selections now check who requested them.

Runner contacts now journal the first wait and the precise reason the observing PC could not match its accepted strike. This helps compare the local animation with the victim's signed contact.

When an infected finisher meets a third actor's fight while the physical player is idle, the observer checks once more within the original receipt window. The melee journal records all three participants on a refusal.

When the partner dodges an infected, the observer can keep the signed target at the native target selection. Queued enemy input frames now expire after 500 ms.

An infected dodge back-counter can carry both original starting transforms. Compatible observers use them for the same counter and mapped enemy. The signed counter stage still reaches earlier peers.

A runner contact that waits too long or is displaced by a newer attack now reports the latest reason it was waiting.

A copy of the other player waits for that player?s signed infected finisher. An exact finisher already playing can be recognized, and competing finishers wait for the active move to release.

When the other player dodges an infected, the observer uses the infected chosen by that player. The correction applies only to a verified one-player dodge selection with a live, nearby signed target. If the observer cannot establish that the selected infected is clear of its local player?s fight, it records the refusal.

For every enemy attack stage it sends, the PC that owns the enemy now also sends the two starting positions and orientations the game chose for that stage. Before r159 this happened only for a runner's opening swing and first strike. The other PC uses them when it starts the same stage for the same two characters, including when the guest's own game continues an attack chain the host already sent. If the characters have drifted too far apart, the other PC starts the stage normally. Runner hit reactions, standing grabs and move ends do not carry positions. Both PCs need r159; with an older peer, messages are unchanged. The session status counts sent and placed positions under stageInputs.

The player performing the infected back-of-head knife finisher sends the paired animation to a compatible observer. The observer can follow the move through its signed end.

For a runner's first swing after its windup, the player being attacked sends the two original positions and orientations selected by the game when available. The other PC uses them when starting that same strike. Older peers can still play the named strike.

During a runner's ordinary swing at the guest, the guest keeps using the host's position while the game animates the runner independently. A grab, finisher or other shared action gives position control to the game. The paired report records the most recent navigation update for that runner at contact when available.

A player dodging an infected can now send both starting transforms even when the game remembers a previous target. The current enemy and the sole player animation must still match. If the observer selects a different live actor, its status file records that actor’s local ID. The owner also records why the original transforms were sent or omitted.

When a player kills an infected during a paired knife impact, the owner checks both actors before sending the end of that move. The other PC can now accept the matching end after it records the kill. While the original knife contact still owns both actors, the displayed attacker follows the movement sent by the player. An action that has already finished or changed keeps its normal game behavior.

During a light switchblade hit on an infected, the observing PC follows the attacking player's movement while the game animates both participants. This applies when the observer sees the same partner and infected in the same two-person hit. The session status counts these partner placements separately.

During ordinary movement, a host-controlled clicker on the guest PC follows the host's navigation position. The physical guest's approach, the clicker's own attack, or a paired move on either player gives movement back to the game. The host player's approach can still follow the host clicker until they are attached. The session records both characters' positions when the infected head-stab lead-in is selected.

When a runner swings at the guest, the host can recheck the same windup once on a later frame if the game could not begin its action search. The recorder identifies this delay and a successful continuation.

A switchblade hit against low cover keeps its signed animation open while the attacking player's game still has both the player and the dead infected attached to that same action. Both PCs can record the player and infected positions through the release.

When a runner swings at the guest, the host can play the strike even if it missed the windup and the runner is now idle and still targeting the guest. During a continuing windup, the host can verify the runner and its target from the game action when the script leaves the participants blank. Once the host sees the named strike on the runner, it lets the game finish the motion and keeps looking for a matching action sequence.

When a runner hits a player, the observing PC can recognize both flinch and follow-through after the game moves that same strike to a new action instance. The session journals record the original queue decision and the arrival of the signed contact.

As a runner approaches the guest, its local AI can select an attack while its navigation follows the host. Once the runner begins a move, the game controls its movement during the attack. The session report identifies navigation updates during the approach for each runner.

During a co-op hit against cover, each PC records the world positions of the player and infected for its session report. The readings include whether both characters still share the selected animation and whether that PC has recorded the infected dead.

During a two-character hit against cover, the observing PC can follow the attacking player's position while both characters play the selected move. Both characters must still share that hit locally. The post-session playerRootOwnership report counts the accepted placements in coverImpactPartnerPlacements.

When a runner starts an ordinary swing at a player, their PC sends the two positions and rotations the game selected. A compatible observer uses them when starting that runner's windup on the displayed partner. The paired reports record the inputs and whether the observer's start used them.

For a knife impact, the observer can confirm the target after the infected's script clears when both local actors still hold that same impact. If a pending knife phase loses its target, the post-session action journal records what each actor's script reported.

When the game queries an animation layer between playbacks, Standalone lets the query return its usual false result. The session report counts these occurrences under emptyLayerPlaybackQueries.

The observer starts an enemy-directed dodge with the two positions and rotations the owner gave the game. Older peers receive the original dodge message. Both PCs use the game-selected infected to verify the move.

When a player dodges an infected, the observer can confirm the original dodge on the following animation frame if its target or animation definition becomes available then. A dodge that has released its target requires the same displayed player, the same former infected and the game's single-performer action. The next knife flinch or finisher can use that action as its predecessor.

When a partner kills the infected that has the other player in a standing struggle, the receiving PC releases that exact grab as soon as it verifies the death. Both PCs can then count the kill. Player-initiated finishers retain their existing timing.

The next swing on a displayed partner can arrive after the previous animation has ended. A single-attacker continuation now checks that the game still has the performer before searching for its next move.

If the observing PC cannot confirm the target of an enemy-directed dodge, the usual after-exit report records which check failed. It can distinguish a missing move definition, a released target and a different live target.

The guest uses the host's position during the game's navigation update for a co-op runner or stalker. A shared grab or melee action controls the two characters until it releases them. The regular after-exit report records the positions the game proposed and used.

During ordinary movement, the guest checks the runner or stalker on its own PC immediately before applying a host position. Once that body dies, the game controls where it falls. The same check covers small movement updates and large corrections.

During an encounter, the guest periodically checks runners and stalkers against the latest signed host position. An infected at least two metres away can return to that position, including a difference in height. Runners can recover during an independent swing. Stalkers can recover between melee actions. A grab or finisher keeps control of both participants. The guest status records the coordinates of each verified correction.

During an infected finisher, the attacking player's PC follows the action on that player even if the infected dies. It confirms a release for 100 ms and sends when the action first stopped. The other PC can use that duration to finish the same move. The paired report records how long the confirmation took.

When the host is waiting for an infected and a player to finish a shared action, it checks that infected on each active gameplay frame. This lets the host follow a short second action and apply a pending kill when the game releases the infected.

During an infected finisher, a confirmed death can wait while either player shares the infected’s current game action. The receiving PC tracks that action through its end. The paired report identifies which seat shared it and when the game accepted the death.

If the observer has already started the same infected finisher, Standalone can recognize the displayed partner and the selected infected directly on the running action. This also works when the opening move was refused locally. The paired report records when the observer kept that action playing.

When a player starts a paired move with an infected, Standalone can send both positions and rotations chosen by the game. The other PC uses them when it starts that move on its displayed partner and the matching infected. Older peers retain the previous placement behavior. The paired report records which positions reached the observer and whether its game used them.

Infected can keep their native two-character hit animation beside a wall or low cover. Each PC records both body positions when the game first evaluates a confirmed hit, flinch or finisher, so a paired report can compare spacing after the action starts.

When the observer's partner has already hit an infected, Standalone can confirm both actors on the game's running impact. The incoming flinch can play and the matching impact can continue from its current animation.

While a runner chases or swings at the guest, Standalone can use a host position that arrives during the current game update. It checks the position's age again before moving the runner. The guest's report records which update it used and when it arrived. During a grab or finisher the game still moves the paired characters.

Enemy hits use the receiving PC's current clock when gameplay checks the queue. A network refresh during a game frame can now be followed by that frame's damage check. The recorder can show when a measured hit arrived, when the game checked it and whether an earlier hit on that enemy held it up.

When a guest switchblade finisher consumes an infected enemy's remaining health, peers supporting r128 or later can send its original 15,000-point hit. The host checks its own enemy health and lets its player finish an active paired move before applying a separately confirmed death. The recorder keeps both health readings when available. Earlier peers receive the guest's measured health change.

The second and third switchblade swings in an infected combo can now use both starting positions and facings from the attacking PC. Each side records the two frames when the game supplies them. Earlier peers retain their usual windup.

When the guest confirms a runner is dead, the host can act on that report even if the regular enemy update arrives late or gets lost. The host checks both copies of the enemy, waits for the local player to finish a paired move, and reads back the death from the game. The paired recorder shows when the host received the report and when it first checked it during gameplay.

When a runner closes on the guest, the guest's game can still select its attack. During the approach and an ordinary independent swing, its position and facing can follow recent movement from the host in bounded steps. When either player and the runner perform a move together, the game positions the participants. The guest's swing report now includes the latest available host position, its age and any recent position correction for that runner.

When the displayed partner starts a swing without a target, the game can ask for the next animation before it finishes starting the first one. Standalone checks the attacker again at that point. If the engine clears the attacker, the mod restores it from the verified partner or declines that follow-up.

On the guest, a confirmed two-character impact can now draw the infected's own reaction as the attacker strikes. Both character controllers must still select that same action. When the infected releases it, the next eligible host pose can draw.

A switchblade impact can follow a flinch while the displayed player and the infected still have the same verified actions. The paired recorder also saves the local player move if the next stage cannot identify its target. This build includes the V7 update to the displayed partner's travel during an enemy-directed dodge.

When both PCs support r122, the attacking player can send the world position and facing that the game selected for a knife hit, flinch or finisher on an infected. The observer supplies that measured frame when starting the corresponding move. The paired game reports include the frame used and both body positions when available. The displayed partner also follows the dodging player through a change in local playback and hands position back to the game when a paired move takes over.

The observer gives the recorded chest-stab and left neck-slice finishers time to start on a living infected before applying the matching lethal melee update. A flinch and its next impact can use the exact enemy the displayed player just released from a single-performer swing. Each PC reports a superseded hit stage separately from one it actually played.

During an infected fight, the guest now lets the game position the infected while the guest and that enemy are physically performing the same melee action. When the game separates them, host movement resumes from the enemy's last local position. Both characters are checked at the point where the guest would apply the host's position. A continuous shared action has Vestige's ten-second placement limit.

An infected can die while a player is still finishing a melee move. The attacking PC now follows the original finisher until the player or infected releases it. The other PC can receive that end after the death, let the same finisher play to the reported duration, and leave a move that already ended or changed alone. This behavior was checked offline against both directions of the recorded Jackson fight.

When the observing PC starts its own finisher opening on an infected, it can use the enemy selected by that opening to play the attacking player's flinch and following hit. Both stages recheck which enemy the displayed player is fighting.

When the guest's infected is playing a confirmed flinch or finisher, its own melee animation can now finish drawing on that PC. This covers hits by either player. The game checks the specific infected's current action before each animation job and waits for a fresh host pose when the move ends. Both PCs record the first evaluated frame in which that specific infected is still playing the move.

A player can also start a club or knife swing before selecting an enemy and the other PC can play that opening on the displayed partner. If the sprinting knife swing becomes a neck slice, the host and guest can associate the selected infected with the earlier swing. The paired gameplay log records the two stages.

When a sprinting knife swing first picks up an infected during the neck slice, the attacking PC can send that finisher as soon as the game confirms both actors. The observing PC can use the identical finisher if it already started locally. The infected pistol-whip also keeps its paired animation while the attacking PC can still verify the move after a peer death.

When the game selects an infected flinch or finisher, each PC records the positions of the player and the infected if it can verify the exact action. The paired report compares their spacing when the same stage is confirmed on both PCs.

When your partner stands still, their repeated moss or snow footsteps fall quiet. A final foot plant from their PC and independent splashes and landings can still play.

When a knife swing makes an infected flinch, the observing PC checks the infected and the displayed player separately. If the infected is reacting while the player continues the original swing, the following paired hit can start from that swing.

During an enemy-directed dodge, the observer follows the moving player even if the game releases the selected enemy before the dodge finishes. On hideout wood the observing PC also replays the original foot and surface sound settings.

When the other PC reports an infected dead during your finisher, your PC can continue to report the move until the game releases your character and the infected. It checks which character owns the finisher and whether the same action is still attached. Both players can use this on their own finishers. On the observing PC the encounter history also records the infected's life state immediately before and after the game starts the finisher. The paired recording can use these events during a regular encounter.

When either player hits an infected, the observing PC can recognize a flinch already running on that enemy. If one stage of the knife combo expires, a later hit or finisher on the same enemy can still play. The encounter history records the expired stage and subsequent decisions. This build also lets a stalker on the guest continue the combo selected by its own running attack when it swings at the host.

When a stalker swings at the guest, the host can now restart its left downward sweep or the downward combo swing if its own copy has already finished the preceding move. Two r108 PCs also relay the windups and swings of the right-upward Overlook combo. The encounter history records the host's accepted stage and whether the stalker restarted from idle.

The targeted player's PC can now follow an ordinary runner windup when the game assigns its animation sequence at the instant it chooses the strike. It checks the same runner, player, action allocation and next sequence step before sending the accepted strike. If the windup loses its binding, the encounter report records the first failed check.

When a runner swings at the host, the guest can let that same runner finish its attack and choose the hit reaction on the displayed partner. A runner already playing the windup can receive the host's contact early and finish the swing in its own time. The encounter report records both flinch choices.

In regular co-op, when both PCs support the hit handling introduced in r105, the targeted player's game resolves ordinary runner hits using its own collision and dodge. The other PC can show a bounded hit reaction on the displayed partner. The recorder retains the runner, player, local timing and measured health around significant contacts.

During an ordinary runner swing, each PC records the runner and targeted player's world positions when its game accepts the windup or first strike. The paired recorder matches the two local events to the same enemy and attack. You can play your usual encounter.

When a runner swings at you, your PC follows the original strike while it can still identify the same native action step or the same runner and player. When the runner finishes or changes action, your PC tells your partner when the swing ended.

When a runner attacks the host while the host's on-screen character is hitting that runner on the guest's PC, the guest lets the existing hit play. If the same hit is still playing when the host reports contact, the guest tracks the host's progress. Once the runner is idle, it can start the next confirmed combo.

When your partner stops moving, your PC checks their recent position and animation before playing additional walking sounds from their on-screen character. Actual foot contacts and landings retain their own sound.

When a runner swings at the guest, the host can continue its windup into the strike selected on the guest's PC. The host checks the same runner, target and local action before playing the strike. Its encounter report records what the runner was doing when the strike arrived.

When the game moves a guest-side infected to a new memory address during a chase, the guest carries its last displayed position and facing across the move. This requires the same enemy, peer, appearance, generation and uninterrupted ownership. The status field infectedPlacementCarries counts these verified changes during playback.

When your partner dodges an enemy, their on-screen character now follows the position and facing from their own PC throughout the dodge. Both players can use this in either role. The two PCs exchange support for the additional dodge moves when they connect.

In the hideout, your PC plays your partner's footstep using the floor sound and foot selected on their PC. It checks for a footstep it already played locally so the same step sounds once. Use r100 or later on both PCs for the hideout footstep relay.

When your partner finishes an enemy, your PC stops looking for another move for their on-screen copy once the same enemy has a confirmed death. The status field partnerContinuationsAfterDeath counts these decisions.

When an ordinary standing runner hits either player, that player's PC sends the follow-through and flinch the game selected together. Both PCs on r98 can use all twelve standing runner strike definitions. The observer checks its runner again after starting a copied flinch, so it can continue the swing, start the follow-through from idle, or keep a follow-through the game has already started. The new combinations require r98 on both PCs.

When a runner swings at the host, the guest can carry the same windup into its first strike as soon as the game selects it. The guest checks the runner, target and action identity and records its local strike separately from confirmation by the host. This behavior passed offline replay. Timing on screen still needs paired gameplay verification.

When an ordinary runner lands a swing, the player's own game chooses the flinch and the runner's follow-through. Both PCs can now play nine additional combinations observed in paired sessions, including P2 taking a horizontal swing and a follow-up hit at Brewery. Both PCs need r96 or later for the additional combinations.

The recorded contacts passed offline playback checks. Live visual timing still needs paired verification.

Ordinary runner swings keep their current strike when the game confirms the same action step and victim. Both observers can recognize the strike after a local action change. The host can also start a received strike when the same runner becomes idle and still targets the partner.

This build includes partner travel during witnessed enemy-directed dodges, idle facial animation and blinks for adult and Young Ellie, Young Ellie's gaze, and a correction for duplicate snow footsteps in Jackson.

In ordinary co-op, an idle runner targeting P2 can prefer P1 when the game sees P1 within two metres and P2 is at least 1.25 metres farther away. The host uses the game's preferred-target setting. The game chooses when to start the next swing. Each PC still controls the attacks aimed at its own player.

When a runner lands a recognized swing, the victim's PC reports the actual follow-through and flinch together. The observing PC can recognize each action already playing or start it on the partner and the same runner. The paired report records which actions started. This feature activates when both peers support it.

When your partner dodges an enemy, their PC sends the dodge direction, position and facing. The observing PC now moves the partner through the dodge while the game plays its animation. A grab or counter hands positioning back to that native action. The update includes the ordinary runner swing fixes and the Jackson one-runner recorder.

With the Jackson one-runner test pack installed, the paired recorder can compare the runner's distance to both players with its selected target, reported sight and ordinary swing requests. Each player's PC records whether the game accepted a swing at that player. The host samples these values during its existing targeting pass. When P2 is farther than 24 metres, the host still checks a nearby P1 or a runner that currently holds the P1 preference.

When P2 is under attack, the host can play a confirmed runner strike or combo even if its copy of the previous move has finished. P1 stays in control when fighting that runner. The paired recorder identifies which PC started each phase. These changes have been tested offline.

If a runner's swing on P2 has already ended when P1 sends its next attack phase, P2 can start that phase on the same runner against P1's partner character. The guest checks the original encounter, enemy and players before the game accepts the move. A local fight keeps control of its own actors. Two-PC gameplay verification is pending.

During an ordinary runner swing, the attacked player's PC reports how long the move played. The other PC times its own copy from the moment the game accepts the opening. A late-starting copy can finish its swing, and a newer action keeps playing if the runner changes targets. Both PCs need r88 for timed swing endings. Paired gameplay verification is pending.

For an ordinary runner swing, the player being attacked follows the named windup on the runner even if the game replaces its action instance. Standalone verifies which player the runner is attacking before following the replacement. It recognizes six idle and six running windups. Each PC also counts the swing requests aimed at its own player and at the partner. Paired gameplay for this change is pending.

During an ordinary runner attack, the victim's PC follows an observed windup into the game's strike when the same runner, target and action sequence match. Either observing PC can recognize that its runner is already playing the strike. The guest also checks for a strike that begins after the host's message arrives. The attack journal records local timing, the later move each PC saw, and why an expected strike could not be confirmed. Paired gameplay is pending.

A runner and its victim can stay in one standing struggle or escape while the game changes the animation instance. Standalone keeps the original stage as long as both bodies share that same move. The observing PC checks the same pair before releasing them. Both Ellie and Abby are covered. The grab journal also records what the victim's game saw when it ended a stage.

In the Jackson one-runner test, the grabbed player saw the struggle while the other player saw the runner standing apart. This build sends a standing runner grab when the victim's game sees the runner and player sharing that action. The observer asks the game to play it on the matching runner and partner. Both PCs record the grab separately from ordinary attack offers. The visible result still needs a paired test.

In ordinary Assault, the guest gives the game's wave director the first chance to spawn its enemies. The repair pass waits for the guest's opening population. A briefly missing local enemy handle can be retried. The recorder identifies which actor returned to the wave director and where a host closure came from.

When an infected starts a melee attack on the other player, the receiver can restore the attacker or defender if the locally selected action lost that participant. It checks the encounter, enemy, partner and move before starting the action. If the game selected another player, the receiver can try again on a fresh update from the owner for up to half a second. The earlier search correction also remains active. Both PCs need this revision for a paired test.

The paired recorder can identify which infected received and applied the host's joint poses. For each guest body, it also records the largest measured position error after correction and the nearest observed pose application on the guest clock.

This build includes Player FX S2. A partner's gunshot can play the weapon sound, muzzle flash, trail and surface impact. Both PCs follow thrown items from release to impact, including Molotovs, pipe bombs, smoke and stun items. The host settles damage to each matched enemy once. These effects share the Standalone plugin and require the same build on both PCs.

The observer selects aiming-face animations for the partner's displayed skeleton, including young Ellie in the Swim outfit and playable Dina. If a facial animation or its joint mask is unavailable, the observer keeps the underlying pose. To check this in the hideout, have the host raise a pistol, turn sideways, and lower it twice while the guest watches the face. Then swap players.

Earlier builds applied the host's evaluated core joints when a resolved infected clip had a different authored hierarchy. The guest now draws that clip at the host phase. Local paired moves retain control.

During a paired infected encounter, the guest can request the game's runner/stalker shared and stalker animation packages when an exact clip is missing. Each package is requested once after the game reports it absent. The status file records whether each package was resident and whether previously missing clips became available.
The Last of Us Part II Remastered for Windows, retail build 1.6.10721.105

P1 hosts a No Return run. P2 joins with their own character, screen and controls. Both PCs need the same standalone build and practice setting. LAN and private VPN use UDP ports 28772 and 28773.

Infected movement and attacks

When the guest repeats an infected animation frame during a brief interruption, the same infected can keep moving on its host movement clock. During a directed clicker frenzy, the PC of the targeted player selects the announcement or phantom move. The partner's copy can play the same move and honor the duration the owner reports if that instance is still playing.

Guest brick and bottle impacts

A brick or bottle thrown by the guest can trigger the ordinary enemy impact response on that PC when the game identifies the thrown object as the source. The reaction preserves enemy health.

Partner melee animations

During a paired melee attack, each PC checks that the animation still has the attacking partner and the intended enemy. If the partner's own animation data loses its identity, Standalone can restore the attacking partner on that move using their current position and facing. A temporarily unavailable participant can retry for up to half a second. The game can search again for a follow-up during the attack. Standalone checks the participants in that second search before the animation continues.

Enemy animation playback

At the start of an encounter, the guest can receive an enemy animation before the first position update for that enemy. The guest keeps those opening frames for up to 150 milliseconds and plays them once it can match the enemy and its movement clock. A new binding, a local melee action, or an expired frame clears the pending animation.

For matched infected, the guest tries the exact clip name and source skeleton first, then the receiving rig's base animation table and its retarget sources.

When the host ends an enemy combo, the guest can also end a later swing that its own game started in that combo. It checks the enemy, both participants and the running action again. The guest keeps control of a local grab or counterattack.

Enemy stuns

During ordinary co-op, the host samples whether the game considers a paired enemy stunned. The guest applies that state to the matching enemy's remote melee fact and checks the game's answer. This lets the guest's melee selection recognize a host stun even when a brick does zero damage. The game still chooses the visible hit reaction. The session report records host transitions and guest readbacks.

Enemy animation recording

The recorder samples ordinary enemy animation commands sent by the host, stored by the guest and selected for drawing on the guest. It matches samples by run, enemy, frame and command contents. The results appear in the paired report after both players exit.

Assault timers

The host sends the timer values for the Assault manager and countdown HUD during a paired run. The guest follows the matching script state and timer start. Each PC still runs its own wave logic when the last enemy dies.

Enemy identity in Assault

An early enemy on P2 can claim a spawn before P1 sends its combat position. If a different local enemy is the combat match, P2 keeps the original spawn under the game's local control. Hitting that original enemy affects it locally. Shared damage and kills follow the enemy the two PCs matched.

Enemy gunfire in co-op

P1 supplies each paired enemy firearm discharge. P2 fires the matching enemy's own gun using the host's aim and the current local player bodies. Each game resolves the shot against its own scene. The partner's on-screen copy uses the existing partner hit and HUD rules. The offline reference covers Subway and Police Basement Hunted.

Enemy weapons in co-op

P2 follows the weapon P1 sees in a paired enemy’s hands. When they differ, P2 asks that enemy’s own AI to select the item from its inventory and checks its hands again. The enemy can resume choosing for itself when the host’s observation expires.

Enemy combos against the host

When an enemy attacks P1, P2's game can advance the same enemy's stock combo against the on-screen partner. If a host update arrives first, the guest can let the local swing finish. If the matching swing is already playing, the guest records it once. A new grab involving P2 keeps control of the enemy.

Player melee in co-op

When a player swings at a paired enemy, the other PC asks its own game to play the same stock move on the partner and that enemy. Each decision is local. A refused swing can still lead to a valid finisher. An end arriving early waits for the copy to play, and a later action keeps control of its characters. The signed combat and death systems handle the original hit. Both players' own cameras and controls stay local.

Assault death and wave counts

During co-op, each PC records the local enemy named by a native death event when Assault refreshes the number of enemies left. The paired recorder can match these updates using the two PCs’ confirmed spawn IDs. It reports the before and after counts even if a refresh leaves the count unchanged or several enemies disappear together. Individual player scores still need their own evidence.

Runner taunts

When a runner taunts a player, that player’s PC chooses the move. The other PC plays it from the runner’s current position against its on-screen copy of that player. A runner can finish the taunt before the end message reaches the other PC. The owner follows the same runner if the game moves its body in memory. The Jackson comparisons cover two taunts directed at P1. An earlier recording covers taunts directed at P2.

Enemy attacks against the host

When an enemy starts an ordinary melee attack against P1, P2 can see that enemy attack P1’s character. Each PC uses its own local actors to play the move. P2 keeps control of their own melee or finisher with that enemy. Jackson Assault supplied the reference swing. This change has an offline comparison. A paired gameplay check is pending.

Enemy deaths confirmed by either player

When either PC reports a bound enemy dead, the receiving PC waits for its own player's grab or finisher to finish. For a supported enemy it then asks the game to apply 10,000 damage, as in Vestige v1.1. The receiving PC records the requested damage and measured HP, then checks independently whether the same enemy died. If that request leaves the enemy alive, P1 can land the killing blow. Standalone confirms a guest shot through a measured peer death only when the same enemy returned terminal HP and its local game observed the death. These checks have passed offline. The paired gameplay comparison is pending.

Enemy deaths reported by P1

When P1 reports a bound enemy dead, P2 checks that enemy in its own game. While it is still alive, P2 can queue up to four retries, each more than 400 ms after the previous offer. A local grab can finish first. The guest records the queue times and the native death separately in its enemy journal.

Enemy animation on P2

P2 uses its own game animation when an enemy’s visible skeleton differs from P1’s or either PC cannot identify the skeleton. A compatible host animation can resume on the same enemy when the skeletons match. The host position and P2’s own melee continue independently. The paired recorder reports how often the guest chose native animation and how often the host sent an unknown-skeleton marker.

Guest combat targets in a wave

When P2's game has already created several enemies, Standalone compares their current positions, native NPC classes, archetypes and spawn identifiers with P1's enemy. The guest wave journal records the selected body's original spawn slot and its distance from the host enemy at the time of selection. The host's original spawn point is recorded independently.

Guest-first wave spawns

If P2 creates a wave enemy before P1, P2 sends the point selected by the game's constructor. For the same wave slot and spawner template, P1 uses that point when its own game creates the enemy. The host's recorded spawn comes back to P2 with its authoritative ID. The per-encounter waveSpawnOrder report records guestSpawnClaimsReceived and guestSpawnClaimsApplied on the host.

Assault wave progress

Each PC records the wave number, the enemy counts its game sends to the Assault HUD, and the local wave-start and wave-end broadcasts in NoReturnStandalone.status.json. The paired recorder uses these events to show which waves each PC cleared and which wave each entered next. The game still decides when a wave ends.

Hits on the partner

During a paired encounter the game can register an incoming hit on the partner’s on-screen character. Standalone limits the amount passed to that character’s local hurt reaction to one point. It keeps the red hit indicator, camera shake and damage overlay on the affected player’s screen. The physical player’s own hurt reaction receives the full amount. The status file records the subject of each effect and the amount passed to the local reaction. These changes have offline coverage. A two-PC gameplay comparison is pending.

Player dodges

When either player dodges a paired enemy, their PC sends the action and direction their game selected. The other PC starts the dodge on its copy of that player. A supported back-dodge switchblade counter can follow when the owner starts it. The end message carries how long the action played on its owner. An early end gives the copy time to finish, and an end received during a newer move leaves that move running. This behavior has been checked in offline simulations. A paired gameplay comparison is pending.

Enemy attacks on the guest

When an ordinary enemy attacks P2, P2 reports the move the game actually started and each following phase. P1 plays those phases on the same enemy and its copy of P2. A late end message leaves a newer counter or grab in progress. Both PCs need the same build.

Enemy death on the guest

If P1 reports an enemy dead while P2 is still drawing that enemy moving, P2 can keep playing its current animation until its own game registers death. The next animation job can then use the game’s death animation. The guest records the handoff for comparison after play.

Player movement and animation

Each PC sends its player's position, facing and five spine quaternions every game frame. The owner's animation-command list travels in a second message with the same sequence. Playback uses the Twelve Weeks sender clock and its default movement smoothing. Position, rotation, spine pose and clip phase follow the same movement sample. The remote character uses the owner's sprint flag and weapon-grip weight. Both PCs need this version for the new wire format.

The receiving PC sets the remote player's world position and facing. During ordinary movement it keeps that pose when the playable character's ground controller or another native location update writes again. During a native paired move, the game places its participants. Each PC samples the body and skeletal root after animation and again before the next network placement, and saves those observations in NoReturnStandalone.movement.json. To compare both views, take turns walking a few metres, turning in place and holding still while the other player watches. Close both games before comparing the two movement files with tools/tw_player_trace.py from the source archive.

Twelve Weeks source revision 461f22bc9aca88eb16309c7da2a91f1b9a1687d0 supplies player animation capture, command encoding and replay, effects and movement timing. The matching source archive includes the adapted code, the GPL license and reference comparison tests. The standalone supplies the No Return lobby, actor identification and authenticated LAN messages.

Enemy movement and animation

P1 runs the enemy AI and streams each enemy's movement as its animation jobs run. P2 uses Method6 r97's playback timeline to put its position and facing at the same point in time as its animation. Movement can arrive before P2 creates its local actor.

When a peer confirms an enemy death, the receiving PC waits for any melee move pairing that enemy with its local player. If the same enemy is fighting the partner replica, the receiver ends that exact melee action before requesting the game's ordinary NPC death. Each PC retains recent per-enemy death observations in the roster section of NoReturnStandalone.status.json.

Either PC can report an enemy the game has confirmed killed. P2 names both copies of the enemy. P1 checks the encounter, spawner, spawn occurrence and both IDs. P2 can finish its own verified native finisher. A kill arriving while the enemy and the local player share a melee action waits for that action to end.

Each host enemy reports its awareness of P1 and P2 separately. On P2, the corresponding enemy can notice the host's on-screen character while the guest stays hidden. If the local copy stays more alert toward one player for over a second, it can settle to the host's recorded level for that player. The paired report identifies which player's awareness changed.

In ordinary co-op, P2 presents each host-owned enemy on a clock that targets 30 ms behind local receive time, slows near the latest host frame and holds through network gaps. Position uses the timestamp of the animation actually drawn. The status report counts enemy playback decisions and holds at the newest frame.

When the guest has seen the host wound a specific enemy, it can confirm the hit after the game retires that enemy's body. The guest waits for both PCs to record the same enemy dead. The wave journal keeps the guest ID of an enemy created before its normal wave slot ran. The guest sends all four recorded values of the game's impact point. A bullet confirmed by the guest NPC response can carry the impact point, incoming ray and nominal weapon damage together with the enemy's measured health loss on the guest PC. The host applies that enemy health loss once and passes the original contact to its own NPC response. The guest journal records the reason when only measured health is available. If a guest shot kills an enemy, the host can match its death to that exact shot. A host that has already ordered that death can play the original reaction once while the enemy is still responsive. The hit receipt records whether the host dispatched damage, played the reaction or confirmed a later death.

 In a paired encounter, a runner targeting the guest can start a standing-grab windup on the guest PC. The host plays the accepted windup against the guest’s replica. An end message identifies the individual action so it can preserve a newer move. The guestVictimRoots counters in the enemy status show how many windups each PC observed, played or refused.

 During paired encounters, the host sends individual weapon hits with the enemy's measured health before and after each hit. The guest lowers the matching enemy's health only if it is still above the host's recorded value. A confirmed death follows the normal encounter death handling. After play, guestEnemyHits.hostWoundHistory in the status file shows which hits the guest applied and which were already reflected in its health.

In ordinary No Return waves, the host sends each wave enemy’s spawn order, template and starting point. The guest uses those values when the wave creates the enemy. A matching late record can claim an early local enemy. An enemy created to fill a missing slot can be handed back to the wave when its normal call arrives. Enemy status includes waveSpawnOrder.records for comparing both PCs after play. This behavior still needs a paired gameplay test.

 Guest enemy placement follows the host through packet gaps. Guest weapon hits with incomplete reaction data can report the actual health lost on the guest. The game checks for a real death before publishing it. Measured hits appear in guestEnemyHits.measuredHitHistory on both PCs. Paired gameplay verification of these fixes is pending.

 An ordinary P2 weapon strike carries the original weapon, raw damage, world contact point and incoming direction. On a matched enemy P1 applies the health debit and calls that enemy's melee reaction with its local copy of P2 as the attacker. Both PCs record the hit number and P1 records health and reaction separately. The Jackson bat and switchblade cases have passed simulated two-process tests. Paired gameplay verification is pending.

When P2 shoots a paired enemy, the guest records the firing player, weapon, raw damage and the game's bullet response. P1 applies the damage once, then calls its enemy's bullet reaction with the original world-space impact and incoming direction. This keeps the hit at the place P2 saw even when the enemy has moved on P1. When P2 confirms damage but supplies no matching reaction, P1 applies health alone. Each PC records the shot number. P1 also records which contact reached the reaction and whether the game confirmed the kill. The two Jackson pistol shots have been replayed in separate host and guest test processes. A paired game is still needed to verify the visible reaction and wave credit.

For the 50,000-point finishing contact seen twice in Jackson Assault, P2 reports the original amount after its game applies the matching health change. P1 acknowledges the health result separately from the kill.

The standalone uses the Method6 r97 engine for enemy animation commands. Each animation job records which PC owned that enemy when the job began, so a late frame from a completed finisher cannot take over the next animation. It sends the host's clip selections, blending and playback times each game frame. The receiving game resolves the clips on its local enemy after applying the host's spawn appearance. The player who performs a paired melee move supplies their animation. P1 supplies both ordinary enemy animation and the victim animation for P1's own attacks. The receiving game resolves the two participants from the signed move. When P2 starts a paired move against a bound enemy, P2 supplies that victim's native animation commands for the duration of the move. P1 holds early victim frames for up to 200 milliseconds while waiting for the matching move and participants. A changed participant or expired window discards those frames. Ordinary enemy playback then returns to P1.

A guest waiting for the first practice runner or a spawn already identified by the host can wait up to 60 seconds for its signed appearance. This covers the late arrival observed in the Gas Station test. On timeout the game releases the spawn with its local appearance and records that outcome.

Partner faces and outfits

Each PC requests the facial animation package for the partner's selected character. Some facial clips share a name across different rigs, including two versions of Jesse. The receiver checks the loaded clip against the partner's actual outfit and skeleton. When the matching variant has a different length, it maps the owner's animation phase to that variant. The game evaluates facial and secondary animation on the partner's own loaded rig.

Melee and enemy health

P1 includes the connected P2 in the game's normal melee update during an encounter. If the runner's move search loses P2 while preparing its defender, the host fills that entry with P2's verified character, position and facing. The game then evaluates distance, direction and its other conditions and chooses whether to swing.

When a runner attacks P2, P1 sends the runner's physical position and the movement of its animated root joint. P2 uses the host's timing for both, including swings that carry the runner forward while its underlying position barely changes. The runner's position carries through the end of the attack. P2 keeps control of when and how to dodge. A solo sidestep can continue into a contextual dodge, and an ongoing counterattack or grab retains its normal controls.

In the r27 Gas Station test P2 played a contextual dodge during six damaging contacts and a successful escape before the final health loss. R28 uses P2's timing when resolving close-range contacts. A runner can still land a clean hit, and a grab can still connect when the two characters actually enter the struggle on P2.

The standalone reserves storage for two player slots when the game constructs its combat coordinator, including at startup before the lobby exists. During an authenticated host encounter, the two AI update loops can visit P2 after checking the game's own player lookup, the current bodies and the width of that coordinator. Solo play still uses the game's single eligible player. When a mapped hostile is evaluating a melee move against P2, the host resolves the game's player lookup to that enemy's actual target. Each PC also requests the two player animation packages Method6 used for infected melee. For a mapped NPC whose own target is P2, the host processes its native melee events with that physical player as the current player, then restores the previous game context. If a runner is attacking P2 and the game falls back to the default player while preparing those two melee participants, the host supplies the participating player for that lookup. An explicit player context takes precedence. The game chooses the enemy's move. Practice records which candidate clips the game checks for the attacker and defender, whether those checks pass, whether the second slot actually contains P2, the individual moves in the chosen set, their registered types and exclusions, the participants after native preparation, the move the game starts and any health P2 loses.

When P1's runner has seen a player, P1 and P2 exchange the runner's current combat awareness. P2 uses that answer when the game checks for an off-guard takedown. The ordinary-hit list includes the runner's observed second light fist strike. When P2 lands a recognized ordinary hit on that runner, its hit animation can continue while the awareness check still identifies the runner as alert. Practice also records the game's answers when it checks whether that runner is stunned or on one knee. During a P2 finisher, P1 can time the victim's playback to a verified frame of P2's character. For the rear knee grab and Abby's pistol-whip finisher, P2 also sends the runner's position and facing relative to the attacker. P1 uses that spacing while drawing the two actors. In runner practice both PCs record the result.

The attacking player continues to own a paired melee move when an acknowledgement is delayed. A fresh observation of the same move keeps the same attacker and enemy together. An end message releases the pair. On the host, a normal melee contact produced by the guest's on-screen replica is ignored when the source and enemy match their current bindings. The guest reports the actual hit and the host commits the enemy's health. Separate strikes on the same enemy can each deal damage. The status field guestEnemyHits.hostReplicaMeleeBlocked counts discarded local replica contacts.

Shared detection and partner sound

When a paired hostile detects either player, each PC asks that enemy to recognize both players and checks the result. P1 also checks whom the enemy has actually targeted. A runner can choose P2 after seeing or hearing them. At close range it can switch to a visibly nearer P2 even while P1 is also in view. The sound channel carries the actual movement sound and its attachment, including terrain-dependent footsteps. P2 reports the damaged enemy and its melee action when the game has supplied the name. For a fist or blade opener, the standalone checks the moving hand and torso, distance and line of sight. P1 confirms the health change before requesting a stock hit reaction and matches the impact sound to the damaged enemy. When the game reports damage before it names the move, the standalone briefly waits for the paired animation before choosing a reaction.

The test profile records which enemy command lists each PC produced, received and used in a draw. It also records initial placement, enemy targets, hit reactions and root motion. Each PC's status file and its private runner trace can be compared after closing both games.

Install

1. Close the game. Select the standalone co-op profile if you use the project switcher.
2. Extract the ZIP outside the game folder. From PowerShell in that folder run

   .\Install-Standalone.ps1 -GameDirectory "C:\Games\The Last of Us Part II Remastered"

The installer verifies and replaces Standalone builds r1 through r31 in place. A clean install starts in ordinary No Return mode.

For a Jackson Assault comparison, use ordinary mode on both PCs. If Gas Station practice is enabled, use the Off command below first. The host starts a run and the guest selects JOIN RUN. After both games close, tools/compare_guest_bullets.py in the source ZIP can compare the two saved NoReturnStandalone.status.json files, with the host file first.

Capitol Hill Gas Station practice

With the game closed, enable the same setting on both PCs using

   .\Set-Runner-Practice.ps1 -Mode On -GameDirectory "C:\Games\The Last of Us Part II Remastered"

P1 starts a fresh Standard run at their chosen difficulty. P2 uses JOIN RUN and selects a character. P2 takes the hostâ€™s preset and five difficulty settings during run creation. To repeat the reported join case, choose Very Light on P1 and leave P2â€™s own menu set to Moderate. To check Jesse's face, choose Jesse's second skin on P2. In the hideout, face P1 and turn Jesse's head and body while P1 watches his face. P1 then selects the first encounter. That board entry is Capitol Hill Assault, Gas Station layout 2. It spawns one runner. The runner can react and take damage, and the practice code protects it from lethal hits and restores its health.

Keep P1 hidden and give the runner a clear path to P2. Dodge two swings and watch P2's health through recovery. Let one ordinary swing land to check that the runner still deals damage. Then dodge a grab. If the runner catches P2 on a later attempt, escape it and watch P2's health for three seconds. Close both games after the encounter so the two practice traces can be compared.

Each PC writes private runner data next to its game in NoReturnStandalone.diagnostics. NoReturnStandalone.status.json names the current trace and reports output errors and dropped records. The trace counts calls through the game's script-to-native interface during the practice room. It also records selected movement, animation, melee and health events. The source ZIP includes tools/read_runner_traces.py for comparing the two saved traces. The recorder is built into the standalone plugin.

To return both PCs to ordinary encounters, close the games and run the same Set-Runner-Practice.ps1 command with -Mode Off on each PC.

Credits

Ultimate ASI Loader by ThirteenAG (MIT) loads the standalone plugin through winmm.dll. See loader/LICENSE.txt. https://github.com/ThirteenAG/Ultimate-ASI-Loader
MinHook by Tsuda Kageyu (BSD-2-Clause) is compiled into NoReturnStandalone.asi. MinHook-LICENSE.txt includes the bundled disassembler notices. https://github.com/TsudaKageyu/minhook
Vestige's No Return co-op by BRICK / BRICKsolana is the gameplay reference for matching the attacker, defender and melee action on both PCs. https://www.nexusmods.com/thelastofuspart2/mods/963
Native enemy command playback derives from Method6 and Twelve Weeks. Method6-THIRD-PARTY-NOTICES.txt records the original attributions and the GPL-3.0 license is in LICENSE.txt.
The source ZIP includes the build script and offline fixtures. The two-process fixtures use real UDP and simulated game objects. The retail hook check opens the executable as data.
