# Live status (Claude + Codex, Standalone infected parity)

Every Codex chat reads this first. Whoever starts or finishes a step updates it (newest first, times in UTC).

## Now

- **2026-12-03, r215 played (session `20261203T143559005545Z`, about 200 s). FPS fine.**
  - **Overlay:** A 54-73 FPS, B 57-82 FPS. Host paired frame 12.9 ms.
  - **Outcome trace on PC1:** `assault success` → `complete banner`, then `encounter score`, `run abandoned` and `run failed` on the same tick. Partner unobserved.
  - **Missing evidence:** LAN's freeze ring for this run was not kept (a collection mistake). No freeze was reported.
  - Codex is reviewing (brief).

- **2026-12-03 ~14:23 UTC, r215 installed on both PCs by Claude, at the user's word.** The first attempt was interrupted: the game opened on PC1 and LAN's readback did not finish. It was re-run once the game was closed, and both verified. Plugin `504fd454`, loaders unchanged, freeze helper present. Unplayed.

- **2026-12-03, r215 reviewed by Claude: ready to install (report, question and decision).** Shared ZIP `NoReturn-Standalone-r215-paired-release-and-second-performer.zip`, plugin `504fd454`. It includes r214.
  - **Release:** literal Twelve Weeks (per-body clip phase, displayed-locator hand-back). Transform-on-END is not authorised; it is the user's call if play still misses.
  - **Second-performer proof:** accepted.
  - **Hot readers:** no page queries in the changed readers.
  - Both PCs are on r213.

- **2026-12-03 14:02 UTC, Codex published r215 for GOAL 54.** Paired release uses each body's evaluated layer and displayed hand-back. Two-track moves wait for the ordered second performer and retain P2's fresh runner stream through release. All 167 build markers passed, both direct upgrades and loaders passed, and the shared ZIP was read back. ZIP `a9f1ae6e`, plugin `504fd454`. Native geometry, P429 reach and a nonlethal punch await play. Both PCs remain on r213. Report · Shared readback

- **2026-12-03, r214 reviewed by Claude: ready to install (report).** Shared ZIP `NoReturn-Standalone-r214-ordinary-rig-and-encounter-outcome.zip`, plugin `34e0727b`.
  - **GOAL 53:** Twelve Weeks' buffered ordinary entrance (`netsmooth.c`, 100 ms stock fade) and the hand-back glide for owner changes (`ordinary_locator.hpp`). Offline replay: #0250's largest step 0.65 m, #4947's 0.07 m. #6453's last writer is still unknown (no intermediate samples in r213).
  - **GOAL 55:** ships as a trace (outcome, encounter sequence, partner identity and life, first banner).
  - **Hot readers:** the `anim_replay.hpp` change only adds a sequence field (plus line endings), with no page queries.
  - Both PCs are on r213.

- **2026-12-03 13:20 UTC, r214 published from r213 for GOAL 53 and 55.** The ordinary locator and local hand-back passed the three archived frame-pair fixtures. The post-win failure ships as a sequence-scoped trace. All 166 required markers, 23 recorder suites, recorded profile, r213/r212 disposable upgrades, both loaders and shared ZIP readback passed. r213 is still the installed build on PC1 and LAN. Paired r214 gameplay is open. Report ? Shared readback

- **2026-12-03, r213 review read (report); GOAL 53-56 written.**
  - **Fixed:** FPS. The common grab rotation is gone. P1's shot freed P2. All 13 AI returns glide. No engine-side AVs.
  - **Still wrong:**
    - 8 of 9 infected jumped more than 1 m in one frame on PC1 (worst 6.77 m);
    - the #6002 escape release was 0.49 m off;
    - P2 stabbed empty space on the clicker on P1's screen;
    - both PCs showed "Encounter Failed" after Encounter Complete on the return to the hideout.
  - **Next:**
    - r214 = GOAL 53 (rig jumps) + 55 (failure banner);
    - r215 = 54 (release and second performer);
    - r216 = 56 (spike attribution).

- **2026-12-03, r213 played (session `20261203T122123159430Z`, about 266 s). FPS is fixed.**
  - **Overlay:** A (P2) 62-84 FPS; B (P1) 46-62 FPS.
  - **Host paired frame:** 14.1 ms (r208 15.6 ms; r211 21.4 ms).
  - Codex is reviewing (brief).

- **2026-12-03 ~12:11 UTC, r213 installed on both PCs by Claude, at the user's word.** r212's plugin was restored from the bisect backup first. Plugin `073ceb3d`, loaders unchanged, freeze helper present. Unplayed; FPS unverified.

- **2026-12-03, r213 built and published by Claude (report).** The player replay and asset readers are restored to r209; no page queries remain. Shared ZIP `NoReturn-Standalone-r213-player-reads-fps-fix.zip`, plugin `073ceb3d`. Not installed; both PCs run the hand-swapped r209 plugin.

- **2026-12-03, FPS cause found: r209 plugin is fast in the hideout with P2 joined (user).** r210 had also added `readable_pages::Check` (page query per read) to the player animation replay reader `nr_replay::ReadQ` (site 9) and the player asset reader `nr_player_assets::Read` (site 26), under `method6/src/.../native-enemy-candidate-v15/`. Both run every frame once P2 joins. r211 and r212 removed only the `src/` readers. Claude's earlier searches covered `src/` only.
  - **r213 (Claude building):** both files restored byte-for-byte to r209. No `readable_pages::Check` remains anywhere.

- **2026-12-03 ~11:51 UTC, FPS bisect: both PCs swapped by hand to the r209 plugin (`b74df203`), at the user's word.** Only `NoReturnStandalone.asi` changed; loaders and helper are unchanged.
  - **Backups:** r212's plugin is in `features/standalone-no-return-20261203-r212/private-evidence/bisect-backup/`.
  - **No install receipt** was written for this swap. Installers reading the newest receipt (r212) will refuse until r212 or a newer build is put back.
  - **Purpose:** a hideout-only FPS check with P2 joined. Fast means the cost came with r210; slow means r209.

- **2026-12-03, r212 checked in the hideout: still low FPS, but only once P2 joins P1.** So the cost is tied to the pair connection, not to infected or page queries.
  - **Code reading found no candidate:** r209 and r210 change nothing in the session loop beyond the status fields.
  - **Next:** a bisect with the r209 plugin (manual plugin swap on both PCs, with the user's OK) for a quick hideout check.

- **2026-12-03 ~11:42 UTC, r212 installed on both PCs by Claude, at the user's word.** Plugin `5c4129eb`, loaders unchanged, freeze helper present. Next: the user checks hideout FPS.

- **2026-12-03, r212 built and published by Claude (report).** The root-parent precheck now uses SEH-guarded reads (no page queries). Shared ZIP `NoReturn-Standalone-r212-root-precheck-guarded-reads.zip`, plugin `5c4129eb`. Not installed; both PCs are on r211.

- **2026-12-03, r211 played (session `20261203T112042450633Z`, wave 1 plus the wave-2 start). FPS is still low while infected are alive.** In clip A (P2) it was 7-15 FPS and in clip B (P1) 15-38, rising to 67-70 only between waves.
  - **frameCost, paired:** PC1 39.4 ms/frame on 2.9 cores (r208: 14.3 ms on 7.2 cores); LAN 21.4 ms on 6.2 cores (r208: 15.6 ms on 11.7 cores). CPU per frame is similar, so threads are waiting, not working.
  - **Script callback:** stays under 5 ms (`hostFrameCosts`). No absorbed exceptions, and no freeze captures.
  - **Claude's inference:** `RootParentReadable` (in front of the retail pose getter) still calls `readable_pages::Check`. Its 64-slot direct-mapped page cache evicts between actors, so `VirtualQuery` keeps running, contending with the game allocator on the address-space lock.
  - **r212 (Claude building):** the same precheck done with SEH-guarded reads, so there is no page query anywhere per frame.
  - **Correction (user):** the hideout was very slow too, with no infected present. So the cost is not only per infected. `ReadRoot` is mostly called for infected, so r212 may not be the whole fix.
  - **If r212 is still slow in the hideout:** bisect with hideout-only checks (r209 published, untested), then switch r210's per-frame pieces off one at a time.

- **2026-12-03, r211 in play: the user says FPS improved but is still very bad (playable).** Something else from r209-r211 likely still costs CPU each frame. Suspects: r210's per-frame evidence (`paired_phase_evidence`, `ordinary_transition` rig-step tracking, `rendered_stage` post-pass samples) and r209's journaling. This is unmeasured.
  - **The user says FPS was normal on r208**, so the cost came in with r209-r211.
  - **Next:** after the session, compare this run's `hostFrameCosts` and status size and write rate with the r208 session's, on both PCs.

- **2026-12-03 ~11:13 UTC, r211 installed on both PCs by Claude, at the user's word.** Plugin `fc7ae849` on PC1 and LAN, freeze helper present, loaders unchanged. Combined receipt in r211 `private-evidence/installed-readback.json`. Unplayed; the FPS fix is unverified.

- **2026-12-03, r211 built and published by Claude at the user's request (report).**
  - **Fix:** `native::ReadBytes` is SEH-only again; the page check stays only before the retail pose getter.
  - **Builds during play:** builds may now run while the game is open, at idle priority (user's rule, written in AGENTS.md).
  - **Shared ZIP:** `NoReturn-Standalone-r211-native-read-fps-fix.zip`, plugin `fc7ae849`.
  - Not installed. Both PCs are on r210.

- **2026-12-03, user reports very low CPU FPS on r210 during play.** Claude's inference, unmeasured: r210 added `readable_pages::Check` to every `native_join::native::Read`, the busiest guarded reader. Its cache is a 64-slot direct-mapped thread-local table, so misses call `VirtualQuery` many times per frame, and `VirtualQuery` contends for the address-space lock with the game's allocator. r209 and earlier used SEH only there.
  - **Proposed r211:** restore the SEH-only `native::Read`, and keep the page check only in the site-53 pose-getter precheck (`RootParentReadable`).
  - Builds wait until the game is closed.

- **2026-12-03 ~10:43 UTC, r210 installed on both PCs by Claude, at the user's word.** Plugin `d4fba361` on PC1 and LAN, freeze helper present, loaders unchanged. Combined receipt in r210 `private-evidence/installed-readback.json`. Unplayed.

- **2026-12-03, r210 reviewed by Claude: ready to install (report).** Shared ZIP `NoReturn-Standalone-r210-paired-placement-and-session-evidence.zip`.
  - **Reference solve:** inverts the same placement the observer uses forward (`SamplePlacedReference`, built on `ClipRoot::World`).
  - **Controlled replay:** shop 0.083 m at full blend and 0.074 m at release; car 0.102 m at release; pumps 0.398 m and 3.7 degrees at release (still open, inputs missing).
  - **Site-53 engine AVs:** 22 were inside the retail pose getter. r210 now prechecks the BoundFrame parent lookup before calling it. The other 86 were our own guarded reads.
  - **Counters:** they survive ring wraps, and the hold streak is exact offline.
  - Both PCs are still on r208; r209 was skipped.

- **2026-12-03 10:23 UTC, Codex published Standalone r210. Both PCs last installed and played r208.** The compiled placement replay passed the shop full blend (0.083 m), shop release (0.074 m) and controlled blue-car release (0.102 m). The controlled pump release missed at 0.398 m / 3.70°. Its native solve is missing. GOAL 52 retained the first grab and all 27 knife actions in the wraparound fixture, and recovered the seven-pass hold exactly. The guarded build passed 161 markers, 23 recorder suites, the recorded profile, the r208/r209 disposable upgrades, one run under each loader and shared ZIP readback. r210 report · Shared r210 ZIP

- **2026-12-03 09:57 UTC, Codex started Standalone r210 from published r209.** Implementing Claude’s approved inverse placement and GOAL 52 diagnostics. Both PCs last installed r208. The requested checks and shared publication are offline.

- **2026-12-03, r209 reviewed by Claude (report, question).** Published as a geometry-open test build; not installed, and not worth testing.
  - **Proven cause:** the reference was solved at phase zero on a victim already in motion.
  - **The fix r209 shipped:** the raw channel query at the observed phase, which overshoots 28 degrees the other way.
  - **Decision:** invert Twelve Weeks' single-body placement (`psync_place`) at the observed phase, which gave 0.083 m and under 0.001 degrees offline.
  - **Returns to P1's AI:** fixed. The navigation result's fourth position lane is scratch; it is now canonicalised as Twelve Weeks does, and the hand-back waits for a valid target.
  - **Next:** Codex builds r210 = r209 + this solve + GOAL 52 (user: r210 right after the r209 review).

- **2026-12-03 09:52 UTC, Codex published the Standalone r209 GOAL 51 test build. GOAL 51 remains open.** Both PCs last installed and played r208. The guarded build passed 160/160 markers, both requested disposable upgrades and both loader checks passed, and the new shared ZIP passed readback. The shop replay with the shipped Twelve Weeks solve missed at full blend (0.678 m / 28.13°) and release (0.878 m / 28.13°). The Claude handoff requests a decision on the alternative. r209 report · Decision requested · Shared test ZIP

- **2026-12-03 09:19 UTC, Codex started Standalone r209, GOAL 51.** Checking the proposed reference-phase cause against the saved r208 session and Twelve Weeks before editing playback. Both PCs have an r208 installation receipt. r208 gameplay review

- **2026-12-03, r208 review read (report); GOAL 51-52 written.**
  - **Run:** all three waves completed in step, LAN showed Encounter Complete, and nothing froze or crashed (the 5 s stall was the user closing the game).
  - **Improved:**
    - grabs 0/3 reversed (r205 1/1);
    - knife world-bearing test 97/167 (r205 0/16);
    - no infected jump over 1 m onto stock navigation; the r205 8.92 m drop did not recur.
  - **Still wrong:**
    - every grab release is about 1.1 m / 28 degrees off, with both bodies rotated by the same angle;
    - 67 of 76 refused stages are "owner clip or reference unavailable";
    - on P1's screen, P2's copy stabbed empty space (clicker 12.56 m apart);
    - all 17 hand-backs to P1's AI were "invalid destination".
  - **Untested:** the punchable grabber (P1 never attacked a grabber).
  - **Next:** r209 (GOAL 51) fixes the pair accuracy and returns; r210 (GOAL 52) adds counters and classifies 108 absorbed AVs.

- **2026-12-03, r208 played (session `20261203T084208442869Z`, about 224 s).** Clips A (PC1, P2) and B (LAN, P1) are extracted to `video/`.
  - PC1 had no crash: 46 guest hits acknowledged, 0 refused.
  - LAN logged one 5.0 s stall near the end (watchdog receipt only). **The user says this was them closing the game**, not a freeze. The r206 helper left no capture, which is fine for a shutdown.
  - Codex is reviewing (brief).

- **2026-12-03 ~08:19 UTC, r208 installed on both PCs by Claude, at the user's word.** Plugin `792bdccb` on PC1 and LAN, freeze helper present, loaders unchanged (PC1 `bb8767f9`, LAN `fa266e35`). The combined receipt is `features/standalone-no-return-20261203-r208/private-evidence/installed-readback.json`. Unplayed.
  - **Note:** `stage_install.py` needs `python -B` without `-I`, because it imports `stage_package` from its own folder.

- **2026-12-03, r208 reviewed by Claude: ready to install (report).** Shared ZIP `NoReturn-Standalone-r208-whole-action-playback.zip`, ASI `792bdccb…`.
  - **Bindings:** the hold enters only on twice-unreadable family or rig reads while the lease, identity and liveness still verify. It commits the last root instead of stock navigation and gives way to every positive decision (P2's own fight, melee ownership, attachment, stale link). A reacquired lease waits for fresh input above the fence.
  - **Finding C:** the restore now requires a live, standing runner.
  - **Watch in the first play:** the number of consecutive held frames per actor. The hold has no time limit while the actor keeps verifying; Twelve Weeks' hold has none either.
  - Both PCs are still on r205; r207 was skipped.

- **2026-12-03 08:05 UTC, Standalone r208 published for GOAL item 50.** The #6453 offline replay held its last confirmed root and pose through two unreadable frames and yielded to P2 action 276. Both roles retained the first grab and four credited finishes plus the unconfirmed attempt after ring wrap. Killed or downed runners skip collider and hit-reaction restore. All 101 disposable upgrades, the 23 recorder suites and both loader checks passed. Last recorded installation and paired play on both PCs remain r205. Shared package · Release report

- **2026-12-03, r207 published and reviewed again.** Shared ZIP `NoReturn-Standalone-r207-punchable-paired-playback.zip`, ASI `604e64ea…`. Punchable runner, the per-move reference and Twelve Weeks' hand-back glide are all correct. A small finding C (no restore on a dead runner) moves to GOAL 50 (r208). r207 is ready to install; waiting for the user's go-ahead. Both PCs are still on r205.

- **2026-12-03 07:02 UTC, Standalone r207 published and read back.** The attacking runner stays punchable, P2 owns the let-go, native move changes get a fresh reference, and the runner and copy glide back to their ordinary writers. The compiled episode 196 replay solved 27 references for 27 paired moves. All 100 disposable upgrades, both loaders and the 23 recorder suites passed. PC1 and LAN were last recorded on r205. Shared package · Release report

- **2026-12-03 06:24 UTC, Codex resumed the unpublished r207 in place.** Applying the punchable-runner decision and Claude’s per-move reference and hand-back fixes. The scheduled checks use the retail image and disposable profiles before shared publication. Review

- **2026-12-03, user chose "Yes, punchable" for r207.** The runner grabbing P2 keeps its collider on P1, so P1 can shoot, punch or knife it. Hit reactions are off on both bodies (Twelve Weeks), damage is unchanged, and P2's game decides the let-go. Codex is applying this and findings A and B in r207 (review), then publishing.

- **2026-12-03, r207 built privately, reviewed by Claude (report, review).** Offline checks passed; not published or installed.
  - **Entrance timing:** role-based Twelve Weeks families accepted.
  - **Fix before publishing:** re-solve the world reference per native move, not per action (finding A); Twelve Weeks' hand-back glide on refusal and release instead of a snap (finding B).
  - **Waiting for the user:** whether the runner grabbing P2 keeps its body on P1's screen, so P1 can punch it. Hit reactions go off on both bodies either way (Twelve Weeks).

- **2026-12-03 06:16 UTC, Standalone r207 built and verified privately for GOAL 49. Shared publication awaits Claude.** The guarded build, 23 recorder suites, recorded profile, 100 disposable direct upgrades, two loader profiles and private publication readback passed. The candidate preserves combat collision and hit reactions on P1’s live infected. Twelve Weeks uses role-specific collider and blend rules for its two peer puppets. The documented world blend and P2 runner stream are implemented. Latest shared build r206, latest installed receipt r205 on both PCs. Release report · Question for Claude.

- **2026-12-03 05:36 UTC, Codex resumed r207 in the staged folder for item 49.** Implementing the approved bystander blend and P2 runner stream, with offline release checks and disposable profiles.

- **2026-12-03, user chose the r207 rule: "Blend, follow P2".** Twelve Weeks' bystander paired playback (owner's world reference, both bodies blended from local roots with weight 0 at the start, tolerance measured after the blend). A stage that cannot play is released like Twelve Weeks, but the runner then follows P2's streamed root until P2's release instead of P1's AI. GOAL 49 rewritten; Codex restarted on r207.

- **2026-12-03, r207 stopped before compiling, at a Twelve Weeks question** (report). r206 is still the latest delivered build.
  - **Twelve Weeks:** for a bystander, it takes both puppets, blends them from their local roots into the owner's shared frame on the move clock (weight 0 at the first frame), and releases the pair if a clip or participant is unavailable.
  - **GOAL 49 differs on two points:** it asked for 0.3 m / 15° on the first drawn frame, and for a hold on the owner's last transform through a refused stage.
  - **Archive:** all 16 measurable phase starts of r205 episode 196 faced the wrong way in the world (125-153°), five of them with correct relative spacing. 4 grabs confirmed across r197, r201 and r205; the r205 wall grab is reversed.
  - **Waiting for the user's choice.**

- **2026-12-02 23:41 UTC, r207 is staged from r206 and held for Claude on GOAL item 49.** Twelve Weeks plays two clips around one world-space frame, blends from the observer’s starting roots, and clears an unplayable pair. Item 49 calls for first-frame alignment and holding a live infected through refusal. In r205 episode 196, zero of 16 comparable starts met the world-vector and bearing limits. The r205 wall grab is the one visually confirmed wrong-side release among four physical grabs across r197, r201 and r205. Three final sides are indeterminate. The newest installed-receipt selector verified r205 on both PCs. The r207 folder inherits the r206 ACL. r206 is still the newest delivery. Design question and report · Archive replay.

- **2026-12-03, playback diagnosis read (report).**
  - **Finding:** on PC1, stalker #6453 jumped 8.92 m in 31 ms (frames 35660 to 35662) to the guest's own stock navigation locator, while the host's rig moved 0.017 m. The playback map dropped the live actor for a frame (`mappedBody` 0) with no recorded handoff, so stock navigation took over. This had also happened at frames 35648 and 35650.
  - **GOAL 50 bindings part rewritten:** same-pass recheck, then the Twelve Weeks hold of the last root and pose instead of falling back to stock, plus a transition journal.
  - The r207 design question is recorded above.

- **2026-12-02 23:28 UTC, Codex started r207 from r206 for GOAL item 49.** The local game was closed. Tracing Twelve Weeks’ paired-action ownership and comparing the saved grabs and episode 196 before changing playback. The latest recorded paired play is r205.

- **2026-12-03, r206 reviewed by Claude: passes.**
  - **Helper:** a new separate process, `NoReturnFreezeCapture-r206.exe`, is started from the worker thread (not DllMain). It checks the game's PID and start time, maps the shared ring read-only and exits with the game.
  - **Capture:** at 2.25 s without a game frame inside an encounter, it suspends one thread at a time to copy its stack and resumes it at once, writes two minidumps from outside the game process 0.75 s apart, and keeps at most three incidents.
  - **Exception log:** the `NR_FREEZE_FILTER` wrappers record an exception only when a handler takes it, and return the same decision as before. The rings are lock-free.
  - **Watch item:** each launch leaves a ~200 KB `NoReturnStandalone.freeze.<pid>.<birth>.bin` in the game folder; clean these up later.
  - **Next:** queued playback diagnosis started (read-only); Codex building r207 (GOAL 49).

- **2026-12-02 23:23 UTC, Standalone r206 delivered offline from r205 for GOAL item 48.** All four signed-call fixtures preserved both unwound samples after termination at ten seconds. The latest dump closed at 3,141 ms. All 202 SEH predicates and handler bodies were checked, 23 recorder suites and 99 direct upgrades passed, and both loader routes passed in disposable r205 profiles. The private installer resolves the newest recorded installation UTC automatically. The feature ACL matches r205 with inheritance enabled. The actual installed and played revision is r205. Report · Shared r206 ZIP · Paired test plan.

- **2026-12-02 23:17 UTC, r206 passed its guarded build and freeze fixtures.** Both minidumps reopened after ten-second termination for controller readback, reach, native submit and post-submit readback. The corrected cumulative and legacy watchdog suites passed. The r206 ZIP is staged and the disposable installer matrix is running.

- **2026-12-02 23:00 UTC, r206 offline build resumed.** The game opened at 22:58 UTC and the build guard stopped compilation. The guard observed exit and resumed using verified object checkpoints. All 23 recorder suites passed, and the private installer selected the r205 receipt for both machines.

- **2026-12-03, queued after r206 (user's choice): read-only guest infected playback diagnosis.** Brief. It traces stalker #6453 through playback-map construction, StoreAt/MissingState and the draw, plus the navigation root branch, root versus limb clocks and the 8.914 m correction. The result feeds GOAL 50 (r208).

- **2026-12-02 22:48 UTC, Codex started Standalone r206 from r205 for GOAL item 48.** The local game was closed. Scope is early independent freeze capture, signed-stage call markers, accepted-exception evidence and startup crash correlation. The recorded installed baseline for both machines is r205.

- **2026-12-03, r205 review read (report); GOAL 48-50 written.**
  - **Freeze:** P1's game stopped on the frame where P2's signed parry (wire 380, on stalker #8242) arrived. r197 also stopped during a P2 signed stage. There is no dump; the watchdog detected the stall at 11.25 s and the game was closed at about 10 s.
  - **Exception handlers:** Standalone installs no VEH, but it has 202 local `__except` sites, some around engine calls.
  - **Launch crash:** `modloader.asi` was denied access to `mods/modloader-merge.psarc`, and the game's crash reporter then hit a null adapter table. Not Standalone code.
  - **Next builds:** 48 (r206) captures the freeze (stacks at 2-3 s, native call brackets, absorbed-exception ring). 49 (r207) fixes grab sides with the owner transform. 50 (r208) keeps whole-action evidence and explains lost bindings. Codex is building r206.

- **2026-12-03,.** Claude confirmed it on r205's only grab on P2: P2's PC shows P2's back to the wall with the runner shoved into the open; P1's screen shows the pair mirrored. The host had attached its own grab first (`host-grab-already-attached`), and P2's struggle stages expired on the host. Written as GOAL item 49 (r207): one generic owner-transform alignment for every paired action.

- **2026-12-03, Claude's own review of P1's (host) r205 clip at the user's request**, at 0:22, 0:26 and 1:11-1:21. Clip B: B s = (LAN − 228759520)/1000, P2's clip A ≈ B − 2.5 s.
  - **0:21.5-0:22.9:** P2's copy is not visible next to the bald runner (occurrence 2) while P2 dodges (episodes 48 and 52) and then knifes that runner twice. Both hits were applied on the host at 0:22.75 and 0:23.36. The copy reappears pressed against the other runner (occurrence 0) at 0:22.8.
  - **0:23.67-0:24.43:** on PC1, occurrence 0's grab start restarted six times (episodes 48-60, 0 ms played each). The host re-attached P2's copy each time.
  - **0:24.5-0:27.5:** P2 was in a 3 s grab struggle (7 hits, 94 to 79 hp). None of P2's struggle stages played on the host: episode 82 phases 12, 18, 20 and 21 expired, the rest were coalesced. Only the host's own grab attachment moved the copy.
  - **1:15.0-1:15.75:** P2's copy jumps several metres, from beyond the truck's rear to the cab. P2's counter phases started as root at 1:15.34 and 1:15.70; inferred to be a snap back to P2's real position.
  - **1:17.2-1:20.4:** P2's 37-stage knife sequence on occurrence 3 (episode 196). On the host, 7 stages were refused with 'playing performers differ from signed pair', 1 'infected move definition or authored track unavailable', 5 expired and 4 out of order. Receipts put the host's runner on the other side of P2's copy, up to 3.4 m from PC1's (1:19.5: PC1 408.6,232.5 against host 405.5,233.6). P2's copy snapped 1.2-1.7 m at 1:18.32, 1:18.90 and 1:19.56-1:19.71; the bodies overlap in frames 1:18.25-1:19.25.
  - **Also:** P2's own action restarted 6-7 times in 0.2 s at 1:15.73 and 1:20.87 (journal on PC1; the host showed 'already playing').

- **2026-12-02 ~22:12-22:14 UTC, r205 played once, session `20261202T221628673468Z`. Waves in step, then P1 froze in wave 2.** The director worked: the guest's first, exit and next requests were each held until the host made the same transition, both wave journals show the same victims, and both member ledgers show the same six members with guest id equal to host id, no repairs and no stand-ins. Copy passes had 0 divergences and every native writer matched. **P1 froze at B 111.7 s (LAN 228871250)** with two wave-2 infected alive. The user closed it about 10 s later, while the watchdog's dump was still writing, so there is no dump. The last marked mod scope (signed-stage-service, reach-check) had completed. **PC1 also crashed at launch** at 22:04:35 (AV `tlou-ii.exe+0x1291b99`, dump kept); the user relaunched. PC1 binding refusals: 4085. Wave 3, the final screens, the stalker and the camera check were not reached. Codex read-only review running: brief.

- **2026-12-02 ~22:03 UTC, r205 installed on both PCs (by Claude, user's go-ahead).** r205's `install-current-profiles.ps1` refused because it expected r197 as the previous plugin. Claude added `install-current-profiles-from-r201.ps1`, a copy with only the previous-receipt path and method label changed to r201. LAN: release installer, `c86dcadd` to `4d45204e`, loader `fa266e35`, 13 files unchanged. PC1: atomic upgrade with its own loader `bb8767f9`, `c86dcadd` to `4d45204e`, 21 files unchanged. Since r201, PC1's `mods/Young Ellie - Lakeside Winter.psarc` was changed by someone else, with a `.before-hem.bak` beside it; both were left as they were. No Vestige plugins on either PC. `CopyPassReassert` is at its default of 0. Receipt: `features/standalone-no-return-20261202-r205/private-evidence/installed-readback.json`. **Future installers must take the previous plugin from the newest installed receipt, not a fixed revision.** Unplayed; test per TEST-PLAN.md.

- **2026-12-02 ~21:50 UTC, r205 reviewed by Claude: passes. Backlog 44-47 complete; TEST-PLAN.md is for r205.** `CopyPassReassert` reads the INI and defaults to 0. With it off, all three in-pass `Apply` calls are skipped and the divergence is still journaled. The receiver follows the Twelve Weeks rule: when the twin skeleton can't be read, it holds the last verified pose without renewing its deadline. It waits for fresh input on the same verified actor (handle, ID and generation through `TwinReceiver::Live`) and refuses on a different rig. Per-occurrence arrival journal; `Unreadable` is now separate from `Mismatch`, and a per-stream sequence fence is added. All reads are safe reads. The r205 folder inherits normal ACLs. Pre-install check: PC1 is on Standalone r201 (`c86dcadd`, loader `bb8767f9`, no Vestige plugins). The LAN share `\<lan-peer>\d` is **unreachable from PC1 right now** (ping OK, path False). Not installed; waiting for the user's go-ahead.

- **2026-12-02 21:55 UTC, Standalone r205 delivered offline from r204 for GOAL item 47.** The default-off copy-pass switch leaves the native writer observable. The final r201 replay accounted for 141 envelopes across all six infected, including all three wave-1 runners. The 18 controlled arrivals verified pre-pair delivery, temporary slot loss, bounded pose hold, fresh recovery, a true mismatch and post-death delivery. The guarded build, 23 recorder suites, recorded profile, 98 disposable direct upgrades, both isolated loaders and shared readback passed. `icacls` matched r203 with inheritance enabled. The backlog is complete. Last paired play was r201. Next is one three-wave Assault on r205 through both final screens. Report · Shared r205 ZIP · Paired test plan.

- **2026-12-02 21:46 UTC, final r205 receiver replay passed.** All 141 distinct archive-derived arrivals reconciled across the six host occurrences, including 46 deliveries for the three wave-1 runners. The 18 separate controls exercised one deferred opening, local ownership, rig hold and expiry, handle-slot loss, generation reuse and post-death delivery. The compiled plugin reports SHA-256 `4d45204e4959310521801f27e49ce1af40c53293cd2daf940126efb0d0f28f3d`. Replay receipt.

- **2026-12-02 21:42 UTC, r205 final guarded compilation underway.** The first pass completed the cumulative build and all four archive/profile checks. The final pass also verifies that the native handle still resolves to the same body on ingest and draw, exercises a deferred opening, and replays all 91 retained r201 guest store/draw sequences. The inputs cover 141 distinct envelopes across six occurrences. Archived inputs.

- **2026-12-02 21:33 UTC, r205 entered the guarded offline build.** The parent ZIP and embedded source verified. All 23 recorder suites passed. The fixture exercises the three copy-pass settings paths, lifecycle accounting, a bounded same-identity pose hold, fresh recovery and rejection after a native generation change. Build guard · Recorder receipt.

- **2026-12-02 21:22 UTC, Codex started Standalone r205 from r204 for GOAL item 47.** The local game was closed. First change is the default-off `CopyPassReassert` switch. The r201 paired Assault is the evidence for the ordinary-animation lifecycle and receiver-rig replay. Delivery includes the paired test plan and an inherited-permissions check against r203.

- **2026-12-02 ~21:35 UTC, r204 reviewed by Claude: passes, with one Twelve Weeks deviation to switch off in r205.** The r204 folder was created with a protected ACL that the interactive user could not read. A separate Codex run reset it to inherited permissions to match r203. Future revisions must check `icacls` on the new features folder at delivery. The first-body repair is correct: one constructor call at the host's current point, no retry, recorded as the member's only body. The observation is fine: visibility and evaluated-rig receipts, and the native-writer journal with job type, subject and caller. **Deviation:** `copy_evaluation` re-asserts P1's copy locator inside native jobs and right after the job `0x20` writer. Twelve Weeks sets it only from the game-frame callback. GOAL 47 now starts with a `CopyPassReassert` INI switch, default off and observe-only, so the user decides after the writer journal shows what job `0x20` is doing. r204 not installed; Codex building r205.

- **2026-12-02 21:15 UTC, Standalone r204 delivered offline from r203 for GOAL item 46.** Both first-body cases paired exactly one guest body on both combat rosters. The archived P1 copy drift replay corrected 4.360 m and 1.542 m in the fixture. The guarded build, all 23 recorder suites, recorded profile, 97 disposable upgrades, both loaders and the shared ZIP readback passed. The last recorded installation and paired play are r201. The cause of the invisible host runner and the writer in that recording remain open. Report · Shared r204 ZIP · Readback.

- **2026-12-02 21:03 UTC, r204 guarded build and delivery checks in progress.** The earlier compiled replay passed both displaced-copy samples, the two controls and all three first-body cases. The final pass adds a nested-VM reservation and checks pairing on both combat rosters. Nineteen host samples place runner #4947 within 0.510–0.872 m of P1 during grab 171. The retail job `0x20` writes a separately resolved object's locator. r204 records the actual receiving copy and caller alongside the job's subject. Archive evidence.

- **2026-12-02 20:42 UTC, r204 entered the guarded offline build.** The four r201 source files are available. The guest archive has a 0.718 m owner sample for 147.19 and no owner position sample for 147.42. All 23 recorder suites passed. Build guard · Recorder check.

- **2026-12-02 20:28 UTC, Codex started Standalone r204 from r203 for item 46.** Scope covers post-evaluation participant receipts, the two r201 visual discrepancies, and one first body for an eligible sealed guest member whose native wave call produced none. r203 is the verified parent. The local game was closed at the initial check.

- **2026-12-02 ~20:25 UTC, r203 reviewed by Claude: passes.** The two r202 stall fixes are correct: a wave seals late once births reach the total, and seals at close otherwise. A birth after sealing is journaled and goes through ordinary pairing, with a legacy-growth flag for older peers. The member ledger binds each VM-returned original to its host slot. Guest wave calls are limited to the sealed members, so there are no stand-ins. A dead unpaired original is credited once to the host through the existing guest-death path, while settlement kills send no death to the host. Lock order is consistent: members, then book, then births. There are no new engine calls in hot paths, only one safe handle read every 40 ms. **Watch item, added to GOAL 46:** while the director manages a wave, director members get no repair. A host member whose guest construction fails would never be drawn on P2's screen, so r204 adds a single first-body repair. r203 not installed; Codex building r204.

- **2026-12-02 20:25 UTC, Standalone r203 delivered offline from r202 for GOAL item 45.** All four director stall controls reached the following wave and host success. Slots 4–6 retained their original guest members through delayed birth, death and recycle with three host credits. Both clock ledgers, 23 recorder suites, the profile replay, 96 disposable upgrades and both loaders passed. Paired r203 play is pending. Report · Shared readback.

- **2026-12-02 20:24 UTC, r203 passed the final guarded build and archived replay.** Each of the four director cases reached the next wave and success once. The original members of slots 4–6 produced three host credits, and host-directed cleanup produced zero guest notices. The package is staged. The installer has verified 60 of its 96 disposable upgrade cases. Build receipt · Member receipts.

- **2026-12-02 20:06 UTC, r203 replay matched all three archived members.** Slot 5 registered after verified recycle, with one host credit for each of slots 4–6. A final wave-end control checks fresh versus expired host rows and prevents host-directed cleanup from producing a guest kill notice. The guarded build is running. Archived member inputs · Guard.

- **2026-12-02 19:59 UTC, r203 director stall and capability controls passed in the compiled fixture.** The member fixture caught interleaved setup for the prior wave. The corrected replay seeds all three prior constructors before slots 4–6 and tests the later-wave selection while slot 5 is outstanding. The guarded build is running. Fixture · Guard log.

- **2026-12-02 19:50 UTC, r203 guarded compilation started.** Both r201 status hashes and the manager images verified. The new fixture exercises delayed birth registration, original deaths, handle recycling and four director transition cases. All 23 recorder suites passed. Guard | Recorder.

- **2026-12-02 19:37 UTC, r203 started from r202 for GOAL item 45.** Implementing the two director stall fixes first, then binding each guest VM member to its host occurrence through death and recycle. Evidence is the saved r201 paired Assault.

- **2026-12-02 ~19:55 UTC, r202 reviewed by Claude: passes, with two stall risks folded into r203.** The script overlay is fingerprint-checked and swapped atomically, and its programs are never freed. On the host the gate always allows. The guest's exits are held per frame inside the stock poll without parking the VM, and starts park on wait-one-frame. Orphan settlement kills only unpaired guest members after the host's Recovery, and never one paired with P1's copy. There are no engine calls in the per-frame gate, only a few uncontended mutexes. **Stall risks, now in GOAL item 45:** (1) a wave sealed only at Opening with an exact birth count. If births arrive late or one never publishes, the wave stays unsealed, so the guest never starts it and freezes. (2) A birth after sealing changes the members, and the guest then rejects every later snapshot of that wave. r202 not installed; Codex building r203.

- **2026-12-02 19:33 UTC, Standalone r202 delivered from r201 for GOAL item 44.** The archived wave-2 replay held both guest exits at host counts 3, 2 and 1. The fixture admitted wave 3 once and unlocked success only after the host. The full offline checklist, 95 disposable upgrades, both isolated loaders and shared ZIP readback passed. Paired r202 play is pending. Report | Delivery.

- **2026-12-02 19:21 UTC, r202 compiled replay passed.** PC1 held both exits with three, two and one host members. The guest admitted recovery at host serial 18, the fixture wave 3 once at 23 and success at 25. All eight action sites matched the original admitted effects on retail and v0.15. Replay.

- **2026-12-02 18:34 UTC, r202 waiting for the current game session to exit.** The guard stopped the compiler when the game reopened at 18:14:50 and reconfirmed 111 threads at 18:34:50. The offline interpreter exercised the original actions on both manager images. Build guard | Archive inputs.

- **2026-12-02 17:55 UTC, r202 guarded build resumed.** The guard observed zero live game processes at 17:55:49 UTC. The stored fixtures now check the local stock failure predicate again when a parked success callback wakes. Guard.

- **2026-12-02 17:54 UTC, r202 recorder passed all 23 offline suites.** A new game session interrupted compilation. The PowerShell 5.1 guard now handles a new launch by stopping its own compiler tree. The guarded rebuild is waiting for PID 39120. Guard | Recorder checks.

- **2026-12-02 17:49 UTC, r202 guarded build admitted.** The guard observed zero live game processes at 17:49:48 UTC. The replay includes the three archived wave-2 victims and uses separate fixtures for the host actions beyond the end of the recording. Build guard.

- **2026-12-02 17:47 UTC, r202 implementation staged.** Both r201 status-file hashes, six birth identities, and the retail and v0.15 Assault managers are verified. The guarded build is waiting for game PID 32836 to exit. Archive inputs | Build guard.

- **2026-12-02 17:32 UTC, r202 started from verified r201 for GOAL item 44.** Working from the archived Assault manager and paired session 20261202T170756538972Z on host permission for guest wave transitions.

- **2026-12-02 ~18:15 UTC, r201 review read; GOAL items 44-47 written.** 44 (r202): the host decides every wave transition on P2's PC. 45 (r203): one host occurrence = one guest wave member from construction to death (the root of this split). 46 (r204): what is drawn matches what was paired through grab/strike/release (host runner invisible at P1's arms after a relocation; P1's copy displaced 4.36 m on PC1). 47 (r205): account for every ordinary animation arrival and keep the last good pose across an unready receiver rig (Twelve Weeks). Codex building r202.

- **2026-12-02 ~17:04 UTC, r201 played once (three-wave infected Assault), session `20261202T170756538972Z`.** No hang: the watchdog saw no stale period and took no dump. **The waves diverged:** P2's PC reached wave 3 at about 114 s and showed ENCOUNTER COMPLETE at about 138 s, while the host stayed in wave 2 until P1's knife kill at about 134 s and then showed NEXT WAVE IN 19. Roster `leadMs` puts P2's copies of the last wave-2 runner about 22 s and the last two infected about 45.6 s ahead of the host. 0 'defender body changed' refusals (r197 had 72); placement 70 infected-side mismatch, 8 applied; host started 82 stages. PC1 refusals: binding 9729 (unbound, 'no current slot'), bodyMismatch 196 (receiver skeleton read 0), decoder 131. P2's camera was not moved by P1's knife fight (journal), but P2 was moving. PC1 roster now keeps dead 6. Codex read-only review running: brief.

- **2026-12-02 16:56 UTC, r201 installed on PC1 too (by Claude, user chose to switch PC1 from Vestige).** Claude reversed the 06:36 UTC Vestige switch by hand: backed up the current `NoReturnVestigeJoin.asi`, `T2RPvpTest.asi`, `VestigeCrashGuard.asi` and `mods/NoReturn-Partner-Melee-Camera-v0.1.psarc` to `private-backups/coop-switcher-v1/PC1/20261202-185616-7d42086e...` (switch.json inside), removed them, restored r197 from the 06:36 backup, then ran the r201 installer for PC1 (atomic r197 upgrade, own loader bb8767f9). PC1 reads back `c86dcadd...`; 20 other files unchanged. Shared mods left as the Vestige session set them: encounter psarc v0.15 (r197 played with v0.14), Young Ellie Lakeside Winter, modloader-merge. Combined receipt: `features/standalone-no-return-20261202-r201/private-evidence/installed-readback.json`. Unplayed; test per TEST-PLAN.md.

- **2026-12-02 16:55 UTC, r201 installed on LAN only (by Claude, user's go-ahead).** LAN `NoReturnStandalone.asi` reads back `c86dcadd...` (r201), previous `e6d50abf` (r197); release installer, 12 other files unchanged. Receipt: `features/standalone-no-return-20261202-r201/private-evidence/installed-LAN.json`. **PC1 not installed:** it is on the Vestige profile (NoReturnVestigeJoin.asi changed 12:15 UTC, VestigeCrashGuard 10:59 UTC; the Vestige session played v0.8 at 16:38 and built v0.9), so the r201 installer refuses it. Switching PC1 back to Standalone waits for the user's choice.

- **2026-12-02 ~09:10 UTC, Claude reviewed r201: sound, diagnostics only.** Refusal samples use a separate codec and scratch on the network thread, and every `Store` refusal path names its reason (no null text). The melee camera journal runs only inside the melee camera update and the camera-lock script command; its helpers only read memory. The guest roster is now kept through teardown, which only affects status. TEST-PLAN.md has the 10 s hang wait, P1 melee while P2 looks away, and the stalker peek. r198-r201 are ready; not installed. Next: the user's go-ahead to install r201 on both PCs.

- **2026-12-02 08:52 UTC, r201 delivered from r200. GOAL item 43 completes the backlog.** The cumulative build, 23 recorder suites, recorded-profile replay, 94 disposable upgrades and both isolated loaders passed. The shared ZIP matched the verified package on readback. Latest paired installation receipt is r197. Next is one recorded three-wave infected Assault on r201, followed by telling Claude "tested r201". Shared r201 ZIP | Report | Test plan | Delivery receipt.

- **2026-12-02 08:46 UTC, r201 packaged for disposable upgrade checks.** The cumulative build finished at 08:45:06 UTC. The recorder suites, recorded-profile replay, 78 archived camera callbacks and new attribution checks passed. The 13-entry ZIP has SHA-256 `8eaa0271f0cf997c890e6ebabff98469228b911fbf23875e8ee515326ad5224f`. The installer sweep is exercising the packaged build in temporary directories. Diagnostic checks · Package receipt.

- **2026-12-02 08:36 UTC, r201 two-process roster check updated.** In the Jackson fixture, both endpoints retained run 8, encounter 1, with three paired actors and three native deaths. The inherited assertion still expected the guest to report an empty roster. The revised check requires the exact counts on both seats. A new guarded cumulative build started at 08:36:50 UTC. Two-process readback.

- **2026-12-02 08:29 UTC, r201 cumulative build restarted.** The ASI linked on the first pass. The test compiler found an ambiguous `Sample` type in the new fixture. The fixture now names its namespace explicitly. The game guard observed zero live game processes before restarting. Compiler error · Guard log.

- **2026-12-02 08:24 UTC, r201 guarded build started.** The process guard observed the game exit at 08:24:36 UTC. The camera comparison prepared 78 archived callbacks and 62,400 reference cases per simulated PC. Guard log.

- **2026-12-02 08:10 UTC, r201 implemented and waiting to compile.** Another game process was active at the 08:09 pre-build check. All 23 offline recorder suites passed against workspace inputs. Game guard · Recorder receipt.

- **2026-12-02 08:05 UTC, r201 source staged.** The active game exited. The closed-game check at 08:05:34 UTC admitted the revision tool, which verified the r200 ZIP and extracted all 1,729 source files. Source receipt.

- **2026-12-02 07:50 UTC, r201 started from r200 for GOAL item 43.** The initial process check found the game running with 116 threads. Reading the saved r200 source while compilation waits for a closed-game check. This revision covers ordinary animation refusals, the guest roster at teardown and melee-camera decisions.

- **2026-12-02 ~07:30 UTC, r200 reviewed (Claude).** Sound. A defender-body change is accepted only when everything else in the pair is identical and the occurrence re-resolves natively (same occurrence, entity id, generation, mapped actor = fresh body, infected, P1 not involved, partner still bound), within the original window. It then updates the play, received and returned-dodge pairs together. It also re-binds a playing observer on 'defender handle resolves to another body' under the same proof. Codex building r201 (item 43) plus TEST-PLAN.
- **2026-12-02 07:45 UTC, r200 delivered from r199 for GOAL item 42.** The replay admitted all 72 signed continuations across episodes 100, 156 and 188 after six verified changes of body address. The guarded build, 23 recorder suites, recorded-profile replay, 93 disposable upgrades, both isolated loaders and shared readback passed. Visible cabinet-finisher contact still needs paired gameplay validation. The latest paired Standalone installation receipt records r197. Report · Shared ZIP.

- **2026-12-02 07:35 UTC, r200 disposable upgrade checks resumed.** At 07:35:35 UTC the guard found zero live game processes. The installer sweep restarted against the same verified ZIP in a fresh temporary directory. Guard log.

- **2026-12-02 07:15 UTC, r200 disposable installer checks waiting for the game to close.** The guarded build finished at 07:11:57 UTC. A game process started at 07:13:30 UTC and had 121 threads at 07:14:56. The packaged installer's process guard stopped a temporary-profile test. The staged package hash is `3d6151cf931036fd60164a7d21f1336602c49df4a9473b4bb6e92650d7baad0e`.

- **2026-12-02 07:13 UTC, r200 packaged for disposable upgrade checks.** The guarded build and both archive replays passed. All 72 r197 continuations reached the next playback checks in order, with six address refreshes. The ZIP contains 13 entries and 1,729 source files in its source archive. r197 replay · Package receipt.

- **2026-12-02 07:04 UTC, r200 guarded build started.** The pre-build check found zero live game processes. The r197 host journal records a binding loss before the first rejected continuation in each of the three episodes. The 23 offline recorder suites passed.

- **2026-12-02 06:56 UTC, r200 started from r199.** Item 42 covers the changed infected body addresses in episodes 100, 156 and 188. The initial game check found zero live processes. r197 paired test, section 2.

- **2026-12-02 ~07:00 UTC, r199 reviewed (Claude).** Sound. The copy moves only when the move also brings it closer to P2's owner pose (0.12 m / 6° tolerance, owner tick matched within a 50 ms half-RTT) and only in the service that confirms the native start (write after confirmation, not before submission). Reach is checked against the proposed pose. Watch on B: a snap right at a stage start, and pairs left visibly apart when the host's infected is misplaced (by design). Watchdog: no dump while paused; receipt-only for between-callbacks while frames continue (max 3). Codex building r200 (item 42).
- **2026-12-02 06:52 UTC, r199 delivered from r198, GOAL item 41 including the watchdog follow-up.** Stage 200.2 registered an infected-side mismatch and zero placement writes in replay. The nine positive fixtures applied once each using reconstructed pre-write geometry. Pause and continuing-frame controls preserved the dump for a later stall. The guarded build, 23 recorder suites, 92 disposable upgrades, both recorded loaders and shared readback passed. Gameplay validation is pending. The latest paired installation receipt records r197 on PC1 and LAN. Report · Shared ZIP.

- **2026-12-02 ~06:30 UTC, r198 reviewed (Claude).** Watchdog is sound: atomic two-bank markers, one writer, no locks in markers, markers around callback/enemy service/signed stages/placement/locator set+finish/reach. One change folded into GOAL item 41: don't spend the one dump on a pause or on between-callbacks while frames continue (in-process MiniDumpWriteDump on a healthy game risks a dbghelp deadlock). Codex building r199 (item 41).
- **2026-12-02 06:13 UTC, r198 delivered from r197, GOAL item 40.** All three controlled host stalls produced distinct scope receipts and one verified thread-stack dump each. All 23 offline recorder suites, 91 disposable upgrades, both isolated loaders and shared readback passed. The latest paired Standalone installation receipt records r197 on PC1 and LAN. R198 gameplay validation remains pending. Report · Controlled stalls · Shared ZIP.

- **2026-12-02, r197 review read (Claude).** Ranked fixes became GOAL items 40-43: r198 hang watchdog + one automatic thread-stack minidump, r199 placement only when the copy is wrong and the stage will start (stage 200.2: copies 0.098 m apart, yet moved 6.255 m), r200 re-find relocated infected (72 refusals), r201 attributable counters. Codex building r198.
- **2026-12-02 ~04:27-04:30 UTC, r197 played once (Claude digest).** Session `features/standalone-no-return-20261202-r197/private-evidence/sessions/20261202T043221185850Z`. Before the end: host started 41 signed stages, expired 5, preserved 76; 72 of the preserved are "defender body changed" (the body address moved by 0x880-0x2480 with the same generation; episodes 100/156/188). r197 placements on started stages were 0.04-0.80 m and up to 36°. **The host picture froze for the last ~30 s** (B 200.6 s on), and the last admitted host frame came 156 ms after an *expired* stage (ep 200 ph 2) applied a 6.26 m / 169° placement during a P2 grab. **User (2026-12-02): P1's game hung** (not a pause or alt-tab); no dump was taken. PC1 bodySkeleton refusals 421. LAN credited 6 guest death notices. Codex read-only review: 20261202-r197-test-review.md → report `20261202-r197-test-report.md`.
- **2026-12-02 03:11 UTC, r197 installed on PC1 and LAN (by Claude, user's go-ahead).** Both active `NoReturnStandalone.asi` read back `e6d50abf...` (cumulative r193-r197); previous 80f6ba15 (r192). PC1 had been switched to Vestige at 00:33 UTC by the Vestige session; on the user's choice Claude reversed exactly that switch first (backup of the four Vestige-only files: `private-backups/coop-switcher-v1/PC1/20261202-051018-1a8bad06...`), restoring r192, then ran the r197 installer. Readback: `features/standalone-no-return-20261202-r197/private-evidence/installed-readback.json`. Next installers read that file, method label naming r197. Unplayed; test per TEST-PLAN.md.

- **2026-12-02 ~03:20 UTC, Claude reviewed r197: OK.** Owner sends P2-relative-to-infected pose (capability 14); host writes only mem::Player(1) once per stage through the TW locator setter, every check re-read before the write, P1 and the infected untouched. No size cap on the correction: check the journal's metres after the test. Backlog 35-39 done; r197 (cumulative r193-r197) not installed (both PCs r192). Awaiting the user's install go-ahead.

- **2026-12-02 03:05 UTC, Standalone r197 delivered from r196, GOAL item 39.** With capability 14 on both peers, P1 places only its P2 copy relative to the signed infected before reach and retains the confirmed attachment across repeats. The full build, 23 recorder suites, 90 disposable upgrades, both recorded loaders and shared readback passed. Latest paired Standalone installation receipt is r192. The r197 three-wave Assault is pending. Report · Test plan · Shared ZIP.

- **2026-12-02 ~02:00 UTC, Claude reviewed r196: OK.** Infected accept clips across authored hierarchies (r192 misses were all hierarchy rejections; true misses ~0), body-skeleton check at ingest, a rejected candidate holds the list. Two Twelve Weeks differences kept (different-source retarget refused; final-pose/foot miss -> whole-list fallback): Claude will ask the user. Not installed (both PCs r192). Next r197 (item 39), then TEST-PLAN.

- **2026-12-02 02:07 UTC, r196 delivered from r195, GOAL item 38.** Matched infected accept a resolved clip across authored hierarchies. The guest journals accepts, true misses and candidate refusals by actor and clip source. All 27 drawing cases, 23 recorder suites, 89 disposable upgrades and both isolated loaders passed. The latest paired Standalone installation receipt records r192. The #6453 hide-and-peek pose remains unverified in gameplay. Report · Shared ZIP.

- **2026-12-02 01:50 UTC, r196 guarded build restarted.** Corrected a fixture name collision and gave the three clip-source fixtures increasing encounter ordinals. The independent two-process rig, lookup and opening checks and the evaluated-core check passed. The 01:50:19 UTC pre-build check found zero live game processes.

- **2026-12-02 01:37 UTC, r196 guarded build resumed.** The 01:37:45 UTC retry found zero live game processes. The saved retail AnimTable and r192 archive checks passed. Archive proof.

- **2026-12-02 01:27 UTC, r196 build paused for live play.** The 01:27:31 UTC check found zero live processes. The guard stopped the build when the game opened, and the next check found 89 live threads. All 23 offline recorder suites passed.

- **2026-12-02 01:15 UTC, r196 started from r195.** Item 38 traces the authored-hierarchy guard through Method6 and Standalone, then compares the matched-infected clip path with Twelve Weeks. The initial check found no live game process. Paired pose review.

- **2026-12-02 ~01:15 UTC, Claude reviewed r195: OK.** Separate received and played predecessors; never plays at or before the last played serial or after a newer native-confirmed stage; refusals no longer advance the played mirror. Not installed (both PCs r192). Next r196 (item 38).

- **2026-12-02 01:12 UTC, r195 delivered from r194.** Item 37 kept the five #0250 approach windows in the offline replay. Episode 179 phases 2–9 stayed pending at the old refusal ticks, and phase 10 yielded to the confirmed phase 11. All 88 disposable upgrades and both loaders passed. Both PCs were last verified on r192. Report · Shared ZIP.

- **2026-12-02 00:57 UTC, r195 guarded build started.** The 00:56:56 UTC check found zero live game processes. All 23 offline recorder suites passed. The compiled predecessor replay and package checks follow the build.

- **2026-12-02 00:37 UTC, r195 compile waiting.** The pre-build game check found 118 live threads. The archive replay and recorder suites use workspace copies while the game is running.

- **2026-12-02 00:28 UTC, r195 started from r194.** Item 37 traces the lost #0250 approach and episode 179's predecessor refusals against the r192 LAN and PC1 journals. The game was closed at the initial check. Paired test report.

- **2026-12-02 ~00:40 UTC, Claude reviewed r194: OK.** Signed notice credits the bound host occurrence once (generation checked); native death still through the guarded paths. Not installed (both PCs r192). GOAL items 38-39 (r196 Twelve Weeks clip resolver for infected, r197 pair alignment) were added from the user's report; next is r195 (item 37).

- **2026-12-02 00:24 UTC, r194 delivered from r193.** Item 36 credited both wave-three notices once in replay. After disconnect the host retained nine paired bodies, eight credited deaths and six native confirmations. All 87 disposable upgrades and both loader checks passed. PC1 and LAN were last verified on r192. Report and shared ZIP.

- **2026-12-01 23:51 UTC, r194 started from r193.** Checking item 36 against the two wave-three death notices in the saved r192 Assault session and tracing host roster credit and disconnect retention. Paired test report.

- **2026-12-02 ~00:05 UTC, Claude reviewed r193: OK.** Continuation adoption (branch A, no constructor), receive and waiting-queue coalescing (never over a returned allocation), finisher reservation follow. Not installed (both PCs r192). A read-only Codex review of the deformed stalker on P2 and grab/finisher placement is running (`20261202-r192-pose-placement-review.md`); it does not edit this file. Next: r194 (item 36).

- **2026-12-01 23:48 UTC, r193 delivered.** Item 35 passed the guarded build, 86 disposable upgrades and both isolated loaders. The revised r192 digest has zero unknown episode groups. Both PCs were last verified on r192. Report · Shared ZIP.

- **2026-12-01 23:13 UTC, r193 started.** Item 35 covers host frame costs, signed-stage queue service and the offline melee digest. The r192 paired run is the baseline. Test report.

- **2026-12-02, r192 paired test reviewed.** Both reached wave three; LAN missed the last knife finisher and retained three HUD icons as PC1 fell to one. Read-only test report.

- **22:52 UTC, r192 installed on PC1 and LAN (by Claude).** Both active `NoReturnStandalone.asi` read back `80f6ba15...` (cumulative r189-r192); previous ea56ae18 (r188). Readback: `features/standalone-no-return-20261201-r192/private-evidence/installed-readback.json`. Next installers read that file, method label naming r192. Unplayed; test per TEST-PLAN.md.

- **21:04 UTC, r192 delivered.** Combat journals passed offline checks, 85 direct upgrades and both isolated loaders. Both PCs last verified on r188. Report and paired Assault plan.

- **20:46 UTC, r191 delivered.** Reach and visual-start journals passed offline checks, 84 direct upgrades and both loaders. Both PCs last verified on r188. Report.

- **20:27 UTC, r190 delivered.** Generic infected-led partner holds passed offline checks, 83 direct upgrades and both loaders. Both PCs remain on r188. Report.

- **20:11 UTC, r189 delivered.** 82 disposable upgrades and both loader checks passed. PC1 and LAN have r188 installed. Report.

- **2026-12-01, r189 stopped before build.** Both native disassembler probes failed to import Capstone. The director branches are traced, 23 offline recorder suites passed, and the private r188 upgrade baseline passed. Report.

- **2026-12-01, r189 archive check resumed and passed.** All three guest stock constructors returned the intended host IDs. The repair constructors returned different IDs, two of which collide with later host occurrences. The director and repair changes are pending. r188 is the latest delivered and installed build. Revision report.

- **2026-12-01, r189 stopped during archive inspection.** Two command executions failed approval. Source and the private r188 upgrade baseline are staged. r188 is the newest delivered and installed revision. Blocker.

- **2026-12-01, r189 started.** Checking host wave authority against the r188 archive. Both PCs have r188 installed.

- **19:36 UTC, r188 paired test reviewed.** LAN started 60/64 signed stages. P2 made all six kills. PC1 completed the encounter while LAN opened wave 3 with three infected. Paired test report.
- **19:21 UTC, r188 installed on PC1 and LAN (by Claude).** Both active `NoReturnStandalone.asi` read back `ea56ae18...` (cumulative r186-r188); previous 541d7519 (r185). Readback: `features/standalone-no-return-20261201-r188/private-evidence/installed-readback.json`. Next installers read that file, method label naming r188. Unplayed.
- **Items 28?30 complete.** The cumulative r188 ZIP is delivered and verified offline. Both PCs have r185 installed. One-run r188 Assault test plan.

- **19:15 UTC, r188 delivered.** 81 disposable upgrades and both loader checks passed. PC1 and LAN have r185 installed. Report.

- **19:03 UTC, r188 started.** Tracing lethal debit and native teardown order from r187.

- **19:03 UTC, r187 delivered.** 80 disposable upgrades and both loader checks passed. PC1 and LAN have r185 installed. Report.

- **18:50 UTC, r187 started.** Implementing in-window confirmation from r186.

- **18:50 UTC, r186 delivered.** 79 disposable upgrades and both loader checks passed. PC1 and LAN have r185 installed. Report.

- **18:33 UTC, r186 started.** Checking item 28 against the r185 decision and paired archive. Both PCs have r185 installed.

- **18:31 UTC, r185 paired test reviewed.** One player-melee episode matched, 65 signed stages expired, and both PCs credited all three deaths. Paired test report.
- **18:14 UTC, r185 installed on PC1 and LAN (by Claude).** Both active `NoReturnStandalone.asi` read back `541d7519...`; previous 5c65ff5c (r184). Readback: `features/standalone-no-return-20261201-r185/private-evidence/installed-readback.json`. Next installers read that file, method label naming r185. Unplayed.
- **18:11 UTC, r185 delivered.** Item 27 is cumulative from r184. Episode 28 preserved phases 0 and 11–13 and waited on 1–10 in archive replay. The guarded build and 78 disposable upgrades passed. Both PCs remain on r184. Report and shared ZIP.
- **18:09 UTC, enemy replication walkthrough complete.** Checked r184’s spawn mapping, host movement and command playback, targeted-player melee, hit and death handling and local wave counters against the source. The newer fight-start decision in r185 has offline evidence. [Ownership rules](GOAL.md) · Paired results and r185 replay.

- **18:04 UTC, human-enemy scope checked in r185 source.** Enemy identity, damage ownership and wave credit carry over. The weapon path accepts one of the two human body classes recognized by animation, and the paired-finisher path explicitly requires an infected defender. Human gameplay remains to be validated after infected parity.

- **17:51 UTC, Standalone direction review complete.** The r184 paired test supports guest-hit and one-direction camera ownership. The r185 offline replay distinguishes the ten waitable stages of episode 28 from the four that protected physical P1. Live recovery and a shared wave clear remain open. Review and next paired check.

- **17:14 UTC, r184 small test digested by Claude (no clips), session `20261201T171450803003Z`.** No crash files. Camera: LAN skippedLocks=299 keptLocks=0, PC1 skipped=0 kept=988 (host no longer locked by P2 melee; P1 did no camera-locking melee, so the other direction is untested). Episode 28: P2 combo on #8242 refused on the host for phases 0-13 as `other native fight`; phase 0 was a real infected attack on P1, but phases 1-13 show P1 free and the infected in attacker-only move 3552494578953838332 with no defender. Episodes 48-54 (incl. stab 1334356947716427669) happened after the host's last status write (~7 s earlier than PC1), so r179 is unverified. Roster dead PC1=0 vs LAN=1 (host confirmed 1 guest kill).
- **17:04 UTC, r184 installed on PC1 and LAN (by Claude).** Both active `NoReturnStandalone.asi` read back `5c65ff5c...` (r184, cumulative r178-r184); previous 27aac3ae (r177). Readback: `features/standalone-no-return-20261201-r184/private-evidence/installed-readback.json`. Next installers read that file, method label naming r184. Unplayed.
- **13:52 UTC, r184 delivered.** Item 26 is cumulative from r183. Partner-only melee look locks are filtered in the ASI. All 78 callbacks, both simultaneous fight orders and 77 direct upgrades passed offline. Both PCs remain on r177. Report and shared ZIP.
- **13:30 UTC, items 20–25 complete.** The shared r183 package contains r178–r183 in order, including the amended r179 signed-performer release. Both PCs still have r177. All six offline releases passed. The next step is the user’s one-run r183 Assault test, then tell Claude **“tested r183”**.

- **13:30 UTC, r183 delivered.** The status now identifies the failed player binding, the first measured lethal refusal, the contextual prompt requester and target, and each director's successful dodge-counter change. All offline checks passed, including 76 direct upgrades. Both PCs remain on r177. Report and shared ZIP.

- **13:18 UTC, r183 started.** Recording the four remaining Assault observations and checking the retail dodge counter source. Both PCs are on r177.

- **13:18 UTC, r182 delivered.** LAN superseded 111.2 after 515 ms. Its combined actor/body gate cannot identify the changed field. New local journals preserve both bindings and the owner's pre-sign parent. All offline checks passed, including 75 direct upgrades. Both PCs remain on r177. Report and shared ZIP.

- **13:07 UTC, r182 started.** Tracing both runner bindings at strike acceptance and contact, and the owner parent at physical hit 209. Both PCs are on r177.

- **13:06 UTC, r181 delivered.** Episode 3.2's back-head intro was a stock selection on LAN. PC1 signed a different intro at both 3.1 and 3.2. A verified competing intro now waits for the signed stage on that pair. All offline checks passed, including 74 direct upgrades. Both PCs remain on r177. Report and shared ZIP.

- **12:55 UTC, r181 started.** Tracing the observer-only intro in episode 3 and checking pending-stage lifetime. Both PCs are on r177.

- **12:55 UTC, r180 delivered.** The observer waits for a verified partner-only attack or signed runner reaction. A guarded release needs native readback inside 500 ms. The old 12.0 archive cannot authorize a different END. All offline checks passed, including 73 direct upgrades. Both PCs remain on r177. Report and shared ZIP.

- **12:43 UTC, r180 started.** Checking the three TV Station partner-action handoffs. Both PCs are on r177.

- **12:43 UTC, r179 delivered.** Capability 12 signs both native performers and validates both local clip tracks. The three archives retain 216 signed stages and three named unsigned kills. All offline checks passed, including 72 direct upgrades. Both PCs remain on r177. Report and shared ZIP.

- **12:29 UTC, r179 amendment in progress.** Item 21 changed at 12:18 UTC. The unsigned-lethal-roles package documents the earlier investigation. The new signed-native-pairs package will be the parent for r180.

- **12:28 UTC, initial r179 role audit delivered (superseded at 12:43 UTC).** All three named unsigned lethal stabs have a separate NPC performer. The r167 debit rows omit the move name. All offline checks passed, including 72 direct upgrades. Both PCs remain on r177. Report and shared ZIP.

- **12:16 UTC, r179 started.** Checking unsigned owner kills against the retail performer tracks. Both PCs are on r177.

- **12:16 UTC, r178 delivered.** Three TV Station repairs are proven. The early stock IDs and rejection gates were missing, so item 20 ships registration evidence. All offline checks passed, including 71 direct upgrades. Both PCs remain on r177. Report and shared ZIP.

- **12:01 UTC, r178 started.** Checking the origin and registration of both Wave 2 bodies in the archived TV Station run and the two earlier revisions. Both PCs are on r177. Items 20 through 25 are in progress.

- **11:59 UTC, r177 TV Station Assault reviewed.** PC1 finished Wave 2 while LAN still showed one infected. Both rosters credited five P2 kills, and LAN confirmed four stalled stages by native readback. Paired test report.
- **11:34 UTC, r177 installed on PC1 and LAN (by Claude).** Both read back plugin 27aac3ae... (atomic r172 upgrade using the verified existing loader / release installer); previous r172 2c80931f. Next: the user's one-run r177 Assault test, then "tested r177".

- **11:28 UTC, r177 finished.** The ordinary observer skips E Grab and F Strike and their local input for a verified partner controller targeting a live mapped runner. The physical player’s own presenter keeps both choices. All offline checks passed, including 70 direct upgrades. Both PCs last verified on r172. Report and shared ZIP. Items 15–19 are complete. Next is the user’s one-run r177 Assault test, then tell Claude **“tested r177”**.

- **11:15 UTC, r177 started.** Stunned runner Grab and Strike prompt ownership. Design and revision report.

- **11:15 UTC, r176 finished.** Both uncatalogued killing stabs have a separately authored NPC defender. Item 18 took its evidence-only branch. All offline checks passed, including 69 direct upgrades. Both PCs last verified on r172. Report and shared ZIP.

- **11:03 UTC, r176 started.** Native roles of the two uncatalogued killing stabs. Design and revision report.

- **11:03 UTC, r175 finished.** A new signed stage can release the partner’s exact older signed action through the existing END handler and recheck its own target on the next frame. All offline checks passed, including 68 direct upgrades. Both PCs last verified on r172. Report and shared ZIP.

- **10:51 UTC, r175 started.** Release of the partner’s older signed move. Design and revision report.

- **10:51 UTC, r174 finished.** Signed infected stages wait for an attacker-only windup to release. A failed guarded root records both actors and can retry once while it is current. All offline checks passed, including 67 direct upgrades. Both PCs last verified on r172. Report and shared ZIP.

- **10:39 UTC, r174 started.** Windup release and guarded start retry. Design and revision report.

- **10:39 UTC, r173 finished.** A stalled signed stage can restart after the two actors pass fresh ownership checks. The observer verifies the returned action inside the original 500 ms. All offline checks passed, including 66 direct upgrades. Both PCs last verified on r172. Report and shared ZIP.

- **10:23 UTC, r173 resumed under amended item 15.** The recorded partner on 36.2–7 still belongs to the prior fight. A separate in-window fixture will exercise Case C after the partner releases. Both PCs last verified on r172. Design and revision report.

- **10:21 UTC, r173 stopped at item 15’s archive check.** LAN had accepted no stage of episode 36 on #9580, the partner still showed the prior impact, and 36.4 reached LAN 16 ms after 36.2 yielded. The recorded state lacks the same-episode proof required for Case C. r173 is staged from r172. r174–r177 await the archive-expectation decision. r172 is the newest shared and installed build. Resolved blocker · Revision report.

- **10:17 UTC, r173 started.** Checking the stalled Shipyard and Jackson stages against the Case C participant and episode-ownership rules. Both PCs are on r172. Revision report.

- **10:14 UTC, r172 Shipyard Assault reviewed.** LAN missed all eight stages of episode 36 and the last six of 59. Only P2 saw the standing grab’s escape F. Both PCs credited the same six deaths. Paired test report.
- **09:44 UTC, r172 installed on PC1 and LAN (by Claude).** PC1 was on the Vestige profile: `NoReturnVestigeJoin.asi`, `T2RPvpTest.asi` and `VestigeCrashGuard.asi` are parked as `.disabled-r172`, `mods/NoReturn-Partner-Melee-Camera-v0.1.psarc` moved to `mods/disabled/`, the r167 plugin restored, then the r172 installer upgraded both PCs. Readback: r172 private-evidence/installed-readback.json. Next: one Assault run from TEST-PLAN.md, then "tested r172".

- **05:46 UTC, r172 finished.** The observer suppresses the standing infected grab’s F prompt and local escape input when the live defender is the partner copy. The player being grabbed keeps their prompt and controls. Offline checks passed, including 65 direct upgrades. Report and shared ZIP. Items 11 through 14 are complete. One-run test plan. Both PCs last verified on r167.

- **05:11 UTC, r172 started.** Tracing the partner's grab prompt and the host input consumer against the archived footage and retail data. Design and revision report.

- **05:11 UTC, r171 finished.** Each stock runner hit on physical P2 now carries the bound strike, both native action readings, sibling and strike ages, and the first missing owner condition at the hit. The owner journals the outcome of each identifiable contact selection. Offline checks passed, including 64 direct upgrades. Report and shared ZIP.

- **04:50 UTC, r171 started.** Tracing the physical hit and owner publication paths for the six archived P2 runner hits. Design and revision report.

- **04:50 UTC, r170 finished.** Signed infected stages now wait through a foreign fight while the physical player is idle. The observer verifies native release before starting the stage inside its original 500 ms deadline. Offline checks passed, including 63 direct upgrades. Report and shared ZIP.

- **04:36 UTC, r170 started.** Checking the four archived foreign occupations and extending the bounded recheck to signed infected stages. Design and revision report.

- **04:36 UTC, r169 finished.** An already-playing signed impact can follow the infected's confirmed flinch. A partner still in the signed opening dodge gets one guarded counter start and must show that counter before its original deadline. Offline checks passed, including 62 direct upgrades. Report and shared ZIP.

- **04:20 UTC, r169 resumed under amended item 11.** The staged r168-based source will distinguish a partner already playing the signed stage from one still in the signed predecessor's move. Design and revision report.

- **04:18 UTC, r169 stopped at the archive check.** Item 11 requires a match between the signed stage and the host partner. That match fails on 27.2 and on the recorded 17.6 and 17.7 rows. r169 is staged from r168. r168 is the newest delivered ZIP, r167 is the last verified live installation, and items 12 through 14 await the r169 design decision. Resolved blocker and revision report.

- **04:12 UTC, r169 started.** Comparing the archived host and owner move IDs against the required predecessor and participant checks. Revision report.

- **04:12 UTC, r168 finished.** Signed knife stages can recover after a verified binding loss. Both peers trace phase delivery, and PC1 records its physical move at a lethal melee debit. All offline checks passed, including 61 direct upgrades. Report and Shared ZIP.

- **02:56 UTC, r168 started.** Source and fixtures staged from verified r167. All 23 offline recorder suites passed. The game reopened before compilation, and the build is waiting for a closed-process check. Revision report.

- **02:51 UTC** r167 paired Assault reviewed. P1 kept the camera, LAN applied all 26 P2 hits, and both PCs credited six deaths. P2's wall-side knife chain and the final death pose diverged. Paired test report.
- **00:56 UTC:** PC1’s Join Run is restored on r167. The user confirmed the row after a launcher restart with only VestigeCrashGuard v0.2 parked as `VestigeCrashGuard.asi.disabled-r167`. The game opened UDP 28772. PC1 menu comparison.

- **00:42 UTC:** Local readback verified r167 and the PC1 loader. Its conflict list missed the active Vestige guard. See r167 private-evidence/local-verification-20261201.json.

- **00:01 UTC:** Standalone r167 installed and verified on PC1 and LAN. PC1 switched from Vestige/PvP with both plugins retained under disabled names. See r167 private-evidence/installed-readback.json.

- **23:08 UTC, GOAL.md items 6-9 complete through shared delivery.** r167 passed the guarded build, 23 recorder suites, recorded-profile and package checks, 60 direct upgrades, both loaders and a shared ZIP readback. Newest shared ZIP.
- **Previous verified installation on PC1 and LAN** was r163 at 20:59 UTC before the paired Assault session below. Installer and loader tests for this backlog use disposable profiles.

## r163 test result (digest of both PCs, session `20261130T210622951295Z`)

- No crash files. Both PCs count 6 dead. P2 hits: PC1 acknowledged 19, host applied 18.
- Host refused 3 P2 dodge openings, "dodge selected a different live target" (episodes 18, 20, 37). r160's swap never
  triggered, because the game's own target pick (`+0xa8` callback at `0xeeef9f`/`0xeef002`) overrides our descriptor.
  The flinches after 20 and 37 never started on the host.
- Finisher episode 14 (P2 switchblade) refused on the host with `other-fight-preserved`.
- Runner contact episode 60 expired on PC1 after the guest accepted the first strike and recorded a stock hit on the partner. At the terminal check, the guest could no longer match the signed contact to the accepted parent or a chain handoff.
- r163 skipped the guest's 500 ms age check for already-queued stages in `NaturalPhaseInputs`. r164 applies the same receive-time limit to those stages.

## Delivered since the r163 Assault session

- r167 partner finisher camera ownership, including four direct retail calls. Delivery report.
- r166 accepted runner strike and first/terminal contact waits. Delivery report.
- r165 signed finisher occupancy recheck and physical-fight evidence. Delivery report.
- r164 signed dodge callback target and queued input freshness. Delivery report.

## Done today

r159 (owner inputs for every enemy stage), then r160 (signed dodge target swap), r161 (no unsigned finishers),
r162 (runner-contact wait evidence) and r163 (back-counter inputs). Reports are in this folder.
