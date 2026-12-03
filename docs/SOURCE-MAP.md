# Source map

Generated from the first comment in each file under `src/`. Empty means the file has no leading comment.

| File | First comment |
|---|---|
| `src/action-follow/appearance_assets.hpp` | Native calls run only in the original co-op look-update callback. This owns |
| `src/action-follow/appearance_assets_catalog.hpp` | Generated from current-build character metadata; see research/2026-11-02-appearance. |
| `src/action-follow/asset_profile.hpp` |  |
| `src/action-follow/look_catalog.hpp` |  |
| `src/action-follow/minhook_trampoline.c` |  |
| `src/actors.hpp` |  |
| `src/animation_native.hpp` |  |
| `src/animation_refusals.hpp` |  |
| `src/animation_wire.hpp` |  |
| `src/assault_clock.hpp` |  |
| `src/assault_clock_native.hpp` |  |
| `src/assault_director.hpp` |  |
| `src/assault_director_script.hpp` | Retail DC action slots point to lambdas. Use a separate, immutable lambda for each gate. |
| `src/assault_members.hpp` | Boot-scoped, signed audit. Only script identities and the sender's own monotonic ticks cross PCs. |
| `src/assault_waves.hpp` | The native event-arg-symbol getter uses the top script event on this game's fiber. |
| `src/body_read.hpp` | Retail +0x133db30 composes the actor's parent locator with its local locator |
| `src/bullet_geometry.hpp` | The stock positional damage call takes a local locator and an impact point. |
| `src/bullet_hit.hpp` | NGH5 used a target-relative point. NGH7 carries the natural hit in world space. |
| `src/bystander_clips.hpp` |  |
| `src/bystander_combat.hpp` | The playable is not an NPC. These are the two retail implementations of |
| `src/bystander_lease.hpp` | The last unplayable stage and END may arrive in the same service pass. |
| `src/bystander_native.hpp` |  |
| `src/bystander_pair.hpp` | The allocation token changes on either native allocation, generation or lineage |
| `src/bystander_performers.hpp` | Read zero as a genuinely empty authored slot only after a successful pointer read. |
| `src/bystander_wire.hpp` |  |
| `src/copy_evaluation.inl` | Included in animation after the private locator and independently evaluated rig readers. |
| `src/dodge_challenge_journal.hpp` |  |
| `src/encounter_departure.hpp` | A retiring process may be invisible to Seat() before the engine frees its generation. |
| `src/encounter_outcome.hpp` |  |
| `src/encounter_outcome_native.hpp` | Retail player predicate 0xb0dde0 tests both health components. A zero |
| `src/encounter_wait.hpp` | The worker publishes one deadline and rate together. The script only calls a native |
| `src/enemies.hpp` |  |
| `src/enemy_animation.hpp` | Keep the handle while the address is known. A relocated old address can become unreadable. |
| `src/enemy_animation_samples.hpp` | Both peers can select the same sparse sample despite packet loss or different frame rates. |
| `src/enemy_awareness.hpp` | Host order stays stable on the wire. A player's physical body is seat zero on its own PC. |
| `src/enemy_awareness_native.hpp` | The script tick just re-resolved this NPC's perception entry for this player's handle. |
| `src/enemy_death_native.hpp` |  |
| `src/enemy_death_presentation.hpp` |  |
| `src/enemy_playback.hpp` | Arrival times are recorded once per distinct owner capture. Rendering can run |
| `src/enemy_player_hits.inl` | Included in standalone::enemies. The signed hit names the attacker on |
| `src/enemy_retarget.hpp` | Do not use yesterday's replicated offset as a new native reference. |
| `src/enemy_root_follow.hpp` | Follow ordinary locomotion directly. Close larger disagreements promptly without crossing |
| `src/enemy_segments.hpp` | The retail infected renderer copies these model rows out of a per-job scratch buffer. |
| `src/enemy_shot_params.hpp` | No stock pointer, object handle or bound locator is serialized. The native handles and the guest's in-hand weapon |
| `src/enemy_shots.hpp` |  |
| `src/enemy_shots_native.hpp` |  |
| `src/enemy_stun.hpp` |  |
| `src/enemy_transport.hpp` | A signed standalone board start has precisely one encounter, including the first VM frame. |
| `src/enemy_weapons.hpp` |  |
| `src/enemy_weapons_native.hpp` | The NPC's equipped-item method covers its melee inventory and its firearms. |
| `src/equipment_native.hpp` | Starts and complete ranges from retail .pdata. The two script functions are |
| `src/equipment_observation.hpp` | Reproduce get-player-weapon-id's typed current handle without its process-mark |
| `src/equipment_state.hpp` |  |
| `src/finisher_camera.asm` | Each exact retail CALL supplies the player (or the EC8CA9 controller) in a nonvolatile register. |
| `src/frame_cost.hpp` | CPU time is summed across game threads. Frame intervals also include waiting and GPU time. |
| `src/freeze_client.hpp` | Keep the view for the lifetime of the game, including during an SEH filter. |
| `src/freeze_telemetry.hpp` | Shared by the game and its read-only child. The same on-disk layout is used by the |
| `src/ground_motion.hpp` | The owner sends animation commands only in the successful physical-root-read |
| `src/guarded_start_retry.inl` | Inside player_dodge, alongside the native controller reader. |
| `src/guest_bullet_observation.hpp` |  |
| `src/guest_combat.hpp` | A replica's native finishing marker can advance animation. Guard its nested health write |
| `src/guest_effective.hpp` |  |
| `src/guest_enemy_chain.hpp` | Only successor entries read these clocks. Index zero is the replay's base stage. |
| `src/guest_hit_owners.hpp` |  |
| `src/guest_intake.hpp` | The engine resolves armor, body region and finishers locally. Only its measured HP |
| `src/guest_runner_navigation.inl` | Included after CommitNavigation. A nearby runner can use ordinary P2 AI to |
| `src/hit_types.hpp` | Both Jackson finishing contacts with missing attack details used this retail |
| `src/hit_wire.hpp` | Each stream authenticates a single direction for one paired spawn. The receiving |
| `src/host_bullet_response.inl` | Included in standalone::guest_combat. The positional-damage wrapper creates a |
| `src/host_frame_cost.hpp` |  |
| `src/host_hang_markers.hpp` | The existing VM admission gate gives these publications one writer at a time, even across OS threads. |
| `src/host_hang_watchdog.hpp` |  |
| `src/host_hit_native.inl` | Included in standalone::guest_combat. All world calls run on the script thread. |
| `src/host_hit_reach.hpp` |  |
| `src/host_hit_writes.hpp` |  |
| `src/host_hits.hpp` |  |
| `src/host_wounds.hpp` | The roster and this stream can arrive in either order. On a surviving enemy |
| `src/host_wounds_native.inl` | Included in standalone::guest_combat, on the native script thread. |
| `src/hub.inl` | Preserve the joining character while selecting the host hideout (r97). |
| `src/infected_core_pose.inl` | A post-animation frame carries the result the host evaluated on this particular body. |
| `src/infected_cover_trace.inl` | Included after the native infected participant checks. Only the encounter |
| `src/infected_finisher_order.hpp` | The Jackson runner entered this paired finish directly, one update before death. |
| `src/infected_melee_draw.hpp` | Retail's wall and low-cover hit definitions have two authored performers. |
| `src/infected_melee_frame.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/infected_navigation.hpp` | Both Shipyard spawn journals bind this spawner to infected-clicker. |
| `src/infected_navigation_step.inl` | Included in standalone::enemies after the track and physical-action readers. |
| `src/infected_playback_trace.hpp` |  |
| `src/infected_position_recovery.hpp` | One sweep for the guest roster. A new session or a resumed game starts its own clock. |
| `src/interaction_prompt.asm` | The retail interaction presenter has the receiver in RAX at this point. |
| `src/lethal_stage_timing.hpp` |  |
| `src/level_listener.hpp` | The level manager has one intrusive-list node shared by these two process |
| `src/local_hud.hpp` |  |
| `src/local_observation_time.hpp` | Both times come from this process's uptime clock. A producer can post an observation |
| `src/melee_camera_events.hpp` | The retail indexed camera getter copies a BoundFrame from the camera component at +0x70. |
| `src/melee_hit.hpp` |  |
| `src/melee_query.hpp` | These native queries run only on the current retail script callback. |
| `src/native-join-run/address_entry.hpp` |  |
| `src/native-join-run/address_keyboard.hpp` | Pinned native Keyboard state, not Windows virtual-key numbers. The editor |
| `src/native-join-run/assets.hpp` | Matches the string-list ABI used by LookDependenciesReady -> CollectLook. |
| `src/native-join-run/board_transfer.hpp` | Lives only on the authenticated join worker. The completed target is immutable. |
| `src/native-join-run/body.hpp` |  |
| `src/native-join-run/control.hpp` |  |
| `src/native-join-run/flow.hpp` | Explicit player intent. This reducer has no game, socket or filesystem access. |
| `src/native-join-run/lobby_difficulty.hpp` | Host order: preset, player, enemies, allies, resources, stealth. |
| `src/native-join-run/menu_document.hpp` | jdom::Static container layout audited against the pinned game's WidgetFile |
| `src/native-join-run/native_address.hpp` | All operations run on the existing game UI callback. The game owns the |
| `src/native-join-run/native_memory.hpp` |  |
| `src/native-join-run/network.hpp` |  |
| `src/native-join-run/partner_animation_assets.hpp` | r97 requests the face matching the peer's actual outfit. Both infected-melee |
| `src/native-join-run/pins.hpp` | Generated fingerprints of pinned disk inputs. No game data is packaged. |
| `src/native-join-run/shared.hpp` |  |
| `src/native-join-run/ui.hpp` | A temporary progress page can become the stack's remembered focus owner. |
| `src/native_melee_action.hpp` |  |
| `src/ordinary_animation.hpp` | Keep all occurrences of the current receiving encounter, including ones with no combat slot. |
| `src/ordinary_binding.hpp` | The script owns enrollment. The receiver alone crosses the fresh-input fence. |
| `src/ordinary_locator.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/ordinary_return.inl` | Script publishes authority. A render job may observe a release locator; |
| `src/ordinary_transition.hpp` |  |
| `src/paired_body_placement.hpp` | Both world bodies are sampled on one owner callback. A controller transition |
| `src/paired_melee.hpp` | A normal guest hit still reports damage and flinch. Only the matched native pair owns the victim's pose. |
| `src/paired_melee_script.hpp` | Called after the guest's existing read-only action observation. Script |
| `src/paired_phase_evidence.hpp` |  |
| `src/partner_action_wait.inl` | Read the live performer roles for the shared signed-stage decision. |
| `src/partner_grab_prompt.hpp` |  |
| `src/partner_melee_camera.hpp` | The existing script adapter is hooked in ordinary and practice profiles. |
| `src/partner_navigation.hpp` | Retail player fields. The constructor zeroes both. Each post-path update |
| `src/partner_wait.hpp` | R6 hideout play: both PCs were paired in the same Theater with matching |
| `src/peer_death_damage.hpp` | The stock npc-alive? lookup accepts the script ID even while AI components are detached. |
| `src/peer_death_native.hpp` | Resolve the seats locally on the receiving script thread. A zero handle is a |
| `src/pending_finisher_intro.inl` | A single-performer intro may omit its target. Require the preceding live action's retained target. |
| `src/placement_owner_clock.hpp` | Source clocks on two PCs have different origins. Estimate their offset from |
| `src/player_authored_dodge_names.hpp` | Retail one-character contextual evasions beyond the original signed action catalogue. |
| `src/player_dodge.hpp` | Local instance and chain identity stay on the machine where stock created the action. |
| `src/player_dodge_callback.asm` | These retail callees are leaf functions. Preserve the caller's volatile |
| `src/player_dodge_callback.cpp` | The pinned instructions after this call unconditionally write the handle. |
| `src/player_dodge_callback.hpp` |  |
| `src/player_dodge_native.hpp` | Vestige times an END from the first missing action sample, including when |
| `src/player_dodge_placements.hpp` | Measured unparented native BoundFrame, after the SET passed readback. The |
| `src/player_fire_flame.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/player_fire_twelve_weeks.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/player_free_swing_names.hpp` | Stock player-standing melee-player-swing-free definitions with only an attacker track. |
| `src/player_hit_feedback.hpp` | Explicit HUD targets take precedence. Nested physical work can select its own screen. |
| `src/player_hit_feedback_native.hpp` | The shake entry takes a camera index, two native arguments, a cue and eight stack slots. |
| `src/player_melee_names.hpp` | Retail actions observed with a physical player first and a hostile actor second. |
| `src/player_melee_participants.hpp` |  |
| `src/player_playback.hpp` |  |
| `src/player_pose_math.hpp` | Transform conventions and affine interpolation from Method6 r97's owner snapshot |
| `src/player_secondary_native.inl` | Included inside standalone::animation, after the verified layout and native |
| `src/player_secondary_pose.hpp` | A receiver-only secondary row is local to its real core ancestor. Keep its |
| `src/player_shot_audio_presentation.inl` | Public player-shot entry points share the stock audio hooks in r15_audio.cpp. |
| `src/player_shot_capture.inl` | Included in r15_audio.cpp alongside its existing process and sound trampolines. |
| `src/player_shot_events.hpp` | Ordinals remain globally unique and ordered. Keep the last accepted serials in |
| `src/player_shot_muzzle.hpp` |  |
| `src/player_shot_muzzle_groups.hpp` | Retail weapon-art.bin includes three lists per firearm and separately keyed |
| `src/player_shot_sound.hpp` |  |
| `src/player_shot_surface.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/player_shot_surface_fields.hpp` |  |
| `src/player_shot_surface_outputs.hpp` | The stock loop still consumes one random draw per authored row. Its return lies in [0,1]. |
| `src/player_shot_visual.hpp` | This descriptor class also creates ProjectileThrowable. The retail process |
| `src/player_shot_wire.hpp` |  |
| `src/player_throw_arrow.hpp` | Adapted from Twelve Weeks tools/ext/expbow2013.c, GPL-3.0-only. |
| `src/player_throw_damage.inl` | Included in guest_combat.hpp after ReplicaMarker and before DispatchClassified. |
| `src/player_throw_disposal.hpp` |  |
| `src/player_throw_flight.inl` | Included inside standalone::player_throw_native. All sampling and presentation |
| `src/player_throw_impact.hpp` |  |
| `src/player_throw_mine.hpp` |  |
| `src/player_throw_mine_pickup.inl` | Included inside player_throw_mine. The physical pickup controller is bound to its projectile. |
| `src/player_throw_mine_support.inl` |  |
| `src/player_throw_native.hpp` |  |
| `src/practice_room.hpp` | r97 creates a fresh board without stock buddies. ImportBoard journals all |
| `src/practice_room.inl` | Included after the stock script adapter. The board hook has already verified |
| `src/prior_signed_release.inl` | An authenticated newer signed opening can supersede the partner's accepted move. |
| `src/r15_audio.cpp` |  |
| `src/r15_audio.hpp` |  |
| `src/r15_audio_gait.hpp` | Authored plant, heel, toe, lift and scuff material cues in the three retail player banks. |
| `src/r15_audio_ground.hpp` | Membership in r97 SoundIds, indexed in its original sorted order. Verified against the retail SID database. |
| `src/r15_audio_hideout.hpp` | Both endpoints already hold the authenticated movement board, place, two |
| `src/r15_audio_identity.hpp` |  |
| `src/r15_audio_wire.hpp` |  |
| `src/r15_awareness.hpp` |  |
| `src/r15_awareness_script.hpp` |  |
| `src/r15_ground_emitter.inl` |  |
| `src/r15_ground_evidence.hpp` |  |
| `src/r15_ground_mix.hpp` | The stock code skips its gain computation for the exact FLT_MAX sentinel. |
| `src/r15_host_audio.hpp` |  |
| `src/r15_script_context.hpp` | These accessors are the same pinned engine fiber-slot readers used by practice. |
| `src/r16_active_difficulty.hpp` | Both retail entry points write the active manager's field BEFORE posting the |
| `src/r16_lobby_report.hpp` |  |
| `src/r17_contact_geometry.hpp` |  |
| `src/r17_contact_script.hpp` |  |
| `src/r17_melee_arguments.hpp` | The retail object-argument accessor reads the argument array, length and cursor. |
| `src/r17_melee_start.hpp` | These standing contacts can be observed on the grabbed player's physical rig. |
| `src/r17_perception_native.hpp` |  |
| `src/r17_perception_script.hpp` |  |
| `src/r17_victim_phase.hpp` |  |
| `src/r17_victim_root.hpp` | Only the renderer's world-space root and derived world cache change. Model-space |
| `src/r18_finishing_moves.hpp` | Registered r97 paired moves whose verified retail name contains a complete |
| `src/r18_stock_audio.hpp` |  |
| `src/r18_stock_feedback.hpp` |  |
| `src/r20_awareness_state.hpp` | Legacy guests issue plain tickets. Echoing the capability in a ticket preserves |
| `src/r20_melee_audio.hpp` | Only these player attacks have an observed signed pairing and an identified unarmed family. |
| `src/r20_off_guard.hpp` | These ordinary contact actions were observed on the guest in the r20-r22 |
| `src/r20_off_guard_core.hpp` | A single script-frame writer publishes atomic scalar fields. Readers never |
| `src/r20_pair_clock.hpp` | Two PCs can unwrap the same 32-bit capture clock into different 64-bit epochs. |
| `src/r21_attack_trace.hpp` | Runs only in practice, on the same admitted host script callback that reads the NPC move. |
| `src/r21_combat_coordinator.asm` | The pinned constructor consumes RAX exactly once at +4566h, then overwrites |
| `src/r21_combat_coordinator.cpp` |  |
| `src/r21_combat_coordinator.hpp` | Width is reserved when this standalone profile is loaded. Only *enumerating* |
| `src/r21_combat_coordinator_fixture.asm` | Test executable only. The genuine settings call is directed at the shipped |
| `src/r21_enemy_evaluation.hpp` |  |
| `src/r21_enemy_evaluation_core.hpp` |  |
| `src/r21_enemy_evaluation_fiber.hpp` | FindMeleeMove may wait on an engine job. The evaluation belongs to its fiber, |
| `src/r21_pair_alignment.hpp` | Only these two P2-authored moves showed a large error in the r20 paired-root capture. |
| `src/r22_enemy_candidates.hpp` |  |
| `src/r22_stun_observation.hpp` | Verified in the r21 Gas Station capture's registration catalog. These are |
| `src/r23_enemy_clip_checks.hpp` |  |
| `src/r23_enemy_search_scope.hpp` | The game's serial and job paths pass the same MeleeMoveSearchParams reference. |
| `src/r23_native_player_secondary.inl` | Included in standalone::animation. A successful native body draw can leave |
| `src/r24_appearance_scope.hpp` | Only the signed session worker opens an admission. The game may learn |
| `src/r24_enemy_events.hpp` |  |
| `src/r24_enemy_leaf_data.hpp` | The four distinct external hash keys all name a six-leaf resource whose |
| `src/r24_enemy_leaves.hpp` | Find's five original CALLs use one fixed RSP. The pinned prologue sets RBP |
| `src/r24_melee_owner.hpp` | Stock participant preparation uses GetCurrentPlayer only after its own row scan |
| `src/r25_defender_snapshot.hpp` | Retail's melee resolver retains a matching object even when its low lifecycle |
| `src/r25_partner_probe.hpp` | Retail's probe scheduler enumerates players, issues two virtual operations per |
| `src/r26_melee_camera.hpp` |  |
| `src/r27_attack_root.hpp` | The physical position and the final animation job have different sample times. An |
| `src/r27_guest_dodge.hpp` | Stock open and contextual dodges are solo P2 actions. Counterattacks also appear |
| `src/r27_runner_animation.inl` | Included inside enemy_animation after the mapped rig and world-cache helpers. |
| `src/r28_grab.hpp` | Read the stock melee action and actual physical participants at the native contact. |
| `src/r28_victim_dodge.hpp` |  |
| `src/r97_command_wire.hpp` |  |
| `src/r97_commands.cpp` | The socket worker owns these fields. Encounters use the signed start number as their |
| `src/r97_commands.hpp` |  |
| `src/r97_look.cpp` | The game's scene selector runs outside both locks. A worker may revoke |
| `src/r97_look.hpp` |  |
| `src/r97_melee.cpp` | Apply the standalone exception contract while compiling the archived adapter. |
| `src/r97_melee.hpp` |  |
| `src/r97_melee_script.hpp` |  |
| `src/r97_players.hpp` | The peer's run attempt is local bookkeeping. Only common scene coordinates enter signed packets. |
| `src/r97_roots.cpp` | The two generations of wire.hpp define different wire contracts. Keep the |
| `src/r97_roots.hpp` |  |
| `src/readable_pages.hpp` | All three high-volume guarded readers keep their SEH fallback. Cache only a |
| `src/rendered_stage.hpp` | Retail is-object-visible? queries all views and also accepts a recent render frame. |
| `src/rendered_stage_native.hpp` | is-object-visible? negates Hidden(component, -1). Reproduce its two integer tests |
| `src/retail_pins.hpp` |  |
| `src/run-join/native-encounter-join/enemy_core.hpp` | Enemy sync, first step. Each PC still runs its own copy of every enemy, with its own AI. |
| `src/run-join/native-encounter-join/friend_core.hpp` | The friend's character on this PC is P2: a real player with its own inventory, health and clip. |
| `src/run-join/native-encounter-join/guest_death_notices.hpp` | A v4/v5 notice identifies an occurrence on both boots. Retransmissions |
| `src/run-join/native-encounter-join/join_core.hpp` | P1 picks a photo on the board; P2's game starts the same encounter. A diagnostic |
| `src/run-join/native-encounter-join/join_net.hpp` | The channel between the two PCs: signed datagrams on the port after the bridge's. |
| `src/run-join/native-encounter-join/native_death_delay.hpp` | A script can still name both characters after one of their controllers has |
| `src/run-join/native-encounter-join/net_sim.hpp` | Diagnostics kit (2026-11-20): fake network conditions for two-PC tests on the home network. The Join module's UDP receive |
| `src/run-join/native-encounter-join/peer_death_melee.hpp` | The waiting reservation covers the gap between signed finisher stages. Once |
| `src/run-join/native-encounter-join/pins.hpp` | Generated by prepare_pins.py from the pinned tlou-ii.exe on disk. |
| `src/run-join/native-encounter-join/status_json.hpp` | Bounded reader for the bridge's status document. Nested diagnostics must |
| `src/run-join/native-encounter-join/weapon_art_catalog.hpp` | Generated by make_weapon_art.py from the installed game's weapon-art.bin, look2/weapons.bin and actor97.txt. |
| `src/run-join/native-encounter-start/pins.hpp` | Generated by prepare_pins.py from the pinned tlou-ii.exe on disk. |
| `src/run-join/native-encounter-start/start_core.hpp` | Starts an encounter the way the board does, from code, on one PC. A photo on the |
| `src/run-join/native-run-settings/buddy_removal.hpp` | No AI buddy in co-op encounters (user decision, 2026-11-04). The generator runs |
| `src/run-join/native-run-settings/pins.hpp` | Generated by prepare_pins.py from the pinned tlou-ii.exe on disk. |
| `src/run-join/native-run-settings/settings_core.hpp` | Run-settings step of the encounter join (user decisions 2026-11-04: P2 never |
| `src/run-join/native-world-import/board_import.hpp` |  |
| `src/run-join/native-world-import/digest.hpp` | SHA256 of canonical text as lowercase hex, the form run_snapshot.py reports |
| `src/run-join/native-world-import/fixture_memory.hpp` | Native-shaped fixture memory for any captured graph (the trial's fixture is |
| `src/run-join/native-world-import/import_plan.hpp` | Generalized existing-slot native world import (successor of the three-buddy |
| `src/run-join/native-world-import/runtime_core.hpp` | Pure gates of the generalized import runtime, separate from the hook so the |
| `src/run-join/native-world-import/world_target.hpp` | Portable host world for native import. Its text form is exactly the canonical |
| `src/run-join/start-boundary-probe/boundary_core.hpp` | All requests, including unknown managers/callers, retain their exact |
| `src/run-join/start-boundary-probe/run_graph.hpp` | Bounded read-only view of the requested fresh structure. No engine calls, |
| `src/run-join/start-boundary-probe/support.hpp` |  |
| `src/run_operations.inl` | Game-only run and board operations from r97. |
| `src/run_view.inl` | Coherent retail run identity, from the r97 join runtime. |
| `src/runner_approach.hpp` | Store only numbers on game threads. The status worker groups scopes and formats its own copy. |
| `src/runner_binding_journal.inl` |  |
| `src/runner_contact.hpp` | A native strike can continue on a second allocation before either sibling |
| `src/runner_contact_evidence.hpp` |  |
| `src/runner_contact_native.inl` | Included inside victim_roots after the guarded stock phase and idle-start adapters. |
| `src/runner_guest_position.hpp` | Local uptime immediately before and after the network read distinguishes a |
| `src/runner_landing_names.hpp` | Each retail standing runner strike references its own follow-through in its event list. |
| `src/runner_swing_names.hpp` | Each running opening and its strike occurred on the same native runner in the paired reference. |
| `src/runner_trace.hpp` | Private practice capture. Game threads touch only fixed storage. The network |
| `src/script_clock.hpp` | These whole-wrapper fingerprints start at the entry registered with the VM. |
| `src/segment_lossless.hpp` | Worker-thread transport only. Every frame is independent: no temporal delta, |
| `src/session.inl` | Two channels share the authenticated, per-attempt key. The control channel |
| `src/signed_native_performers.inl` | The game's two controller allocations and authored role rows are the evidence for a signed pair. |
| `src/signed_stage_history.hpp` |  |
| `src/signed_stage_native.inl` | On the serialized encounter callback, after native playback and resource helpers. |
| `src/signed_stage_playback.inl` | Signed order is observed on the encounter callback. Only native readback publishes a played stage. |
| `src/signed_stage_rule.hpp` | A decision uses one observation of the two actors and the physical player. |
| `src/stalker_swings.hpp` | The stalker's six authored three-metre sweeps and the two stages of each follow-up. |
| `src/stalled_infected_stage.inl` | Included in player_dodge after the native action and flinch readers. |
| `src/standalone.cpp` |  |
| `src/stunned_prompt.asm` | Interior of the stock presenter. Its stack is aligned for a nested Windows x64 call. |
| `src/stunned_runner_prompt.hpp` |  |
| `src/tw_face_stream_cache.hpp` |  |
| `src/tw_face_stream_manifest.hpp` | Generated by tools/generate_face_stream_manifest.py. |
| `src/tw_movement.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_animation.cpp` | Player-only host for Twelve Weeks 461f22b. The original command generator, |
| `src/tw_player_dodge_root.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_dodge_world.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_frame.asm` | Twelve Weeks runs before the stock GameDebugUpdate CALL. The CALL to this |
| `src/tw_player_frame.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_idle_face.hpp` | Jobs may move between workers. Recording never stalls an animation job. |
| `src/tw_player_inputs.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_locator.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_native.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_paired.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_pose_copy.hpp` | A masked blend combines a base (d1) with an overlay (d2) and publishes |
| `src/tw_player_root_commit.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_root_owner.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_state.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_trace.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/tw_player_weapon.hpp` | SPDX-License-Identifier: GPL-3.0-only |
| `src/victim_roots.hpp` |  |
| `src/victim_roots_native.hpp` |  |
| `src/wave_constructor.hpp` | The caller owns the aligned copy until the synchronous game constructor returns. |
| `src/wave_identity.hpp` |  |
| `src/wave_spawn_native.inl` | Used by the VM spawn hook and the existing game-thread repair pass, under spawnCalls. |
| `src/wave_spawns.hpp` |  |
| `src/wave_templates.hpp` | Values of the retail No Return wave-manager schema-to-spawner table. |
| `src/weapon_melee_native.inl` | Included in guest_combat.hpp. Both retail NPC classes share the same response ABI. |
| `src/world-sync/native-combined-candidate-v16/join_handshake.hpp` | Combined dev16 join-code handshake (research/join-flow FINDINGS.md C.4; proven in the solo probe on 2026-11-09): |
| `src/world-sync/native-combined-candidate-v16/join_window.hpp` | Combined dev16: the Host/Join window of the join ASI (research/join-flow FINDINGS.md C.1-C.4, SOLO-CHECK-RESULTS.md). |
| `src/world-sync/native-combined-candidate-v16/pairing_export.hpp` | Combined dev16: what the join ASI (NoReturnEncounterJoin.asi) tells the movement bridge (NoReturnOnline.asi) about |
| `src/world-sync/native-enemy-candidate-v15/bullet_impact.hpp` | Includes a standing shambler and a prone human. A distant tracer endpoint is never a body contact. |
| `src/world-sync/native-enemy-candidate-v15/group.hpp` | dev4: how long each enemy spent in each state, and every change of reason, so a test shows why an enemy was or |
| `src/world-sync/native-enemy-candidate-v15/group_channel.hpp` | Included by wire.hpp after Packet/Signer. Stable per-enemy slots prevent a |
| `src/world-sync/native-enemy-candidate-v15/lease.hpp` | Game-thread only. The lease lives outside the enemy pairing book, so a |
| `src/world-sync/native-enemy-candidate-v15/native.hpp` | 7866c0(control,0) is precisely control->array[0]. No virtual/native |
| `src/world-sync/native-enemy-candidate-v15/pins.hpp` |  |
| `src/world-sync/native-enemy-candidate-v15/pose_wire.hpp` | Enemy pose sync, wire format (enemy dev10, Combined dev21; dev11 = Combined dev22; dev12 = Combined dev23). No game access. |
| `src/world-sync/native-enemy-candidate-v15/types.hpp` | dev6: No Return's own enemies read mode 0 with script byte 5, priority 0 and perception without bit 0 (dev15 test: |
| `src/world-sync/native-enemy-candidate-v15/wire.hpp` | NEC3 (dev4): an offer carries the sender's capabilities, and P1 sends hits. NEC2 peers fail authentication. |
