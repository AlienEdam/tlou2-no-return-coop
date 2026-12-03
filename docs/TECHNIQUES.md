# Replication techniques: what worked and what failed

From the online line that Standalone grew out of.


| Technique | Finding / present disposition |
|---|---|
| Raw joypad-buffer replay | Early samples were zero despite actual movement/firing. Zero did not mean idle. Entry joypad index was not player-seat identity. Named semantic action queries were needed. Historical input-driven replay cannot guarantee identical animation or final position. |
| Pose position writes without action replay | Moved the remote actor but omitted walking/aim/fire animations. Not complete replication. |
| Path-follow steering + teleport fallback | Dev11 showed seven stuck corrections, five visible teleports and stationary residual. Two local simulations drift. Superseded as the current movement design. |
| Ground-solver displacement substitution | Proved bounded motion reaches the natural solver, but collision-limited idle trial did not prove animation/free-space/network convergence. Useful boundary research, not current completion status. |
| Direct authoritative root + full skeletal pose | User reported substantially improved movement in Combined dev7. Became the visual-fidelity baseline. Extra model/secondary/prop outputs matter; core locals alone cannot reproduce everything. |
| Full-pose lossless compression | XPRESS_HUFF and later acknowledged enemy XOR deltas are implemented/tested; r13 still used about 16.45 Mbps combined pose payload in a three-enemy interval. Codec success alone did not meet the bandwidth goal. |
| Independent-process native recipe evaluation | Dev20 reconstructed 85/85 full Tommy core poses byte-exact in a fresh process using stable IDs, owned immutable clips, receiver-local rig/retarget data and ordered numeric corrections. No actor output was replaced. Full final-output/attachment adoption remains open. |
| State + receiver motion matching | Explicit user-requested alternative. Player input producer and several semantic fields/history sources now mapped statically (November 15); safe consumption, stand/crouch transitions and receiver fidelity remain unproven. Desired motion, ground normal and actual-motion history are separate. May retain local selection/phase/features; no end-to-end test or cost measurement. |
| State + authoritative selected sample | Intermediate alternative: carry selected motion-set/sample/phase/transitions. Stable selection identity/lifetime and coverage still need work. |
| Hybrid evaluated recipe + residual corrections | Current bandwidth direction. Must reconstruct every required model segment/prop, count correction and fallback traffic, and keep source root/gameplay authority. Continuous full-pose fallback fails the intended reduction. |

The earlier output-only audit did **not** prove the engine lacked networking. Native command serialization was subsequently found. Likewise, the failed narrower AnimationIntent/path-follow trials do not disprove a richer state-driven motion-matching design.

