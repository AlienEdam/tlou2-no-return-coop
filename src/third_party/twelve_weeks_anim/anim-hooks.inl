// From anim-hooks.cpp (461f22b), with t2r-ext.c puppet_anim_patch defaults.
volatile long g_nowMs = 0;

// The game thread's id, stamped by NetAnimTickEarly -- backs the thread assert
// on AnimReplay::Detach (drive-pointer clears must be synchronous game-thread
// writes that precede the puppet kill).
DWORD g_gameThreadId = 0;

// How long a puppet may hold its last pose before we stop pretending the stream is alive.
// Holding covers ordinary loss (several dropped packets) and is invisible. Past kStaleMs the
// stream is gone: we RELEASE the puppet to the engine's own CreateAnimCmds so it plays its
// native idle. A breathing idle at a replicated position is not "masking a failure" -- it is the
// only non-broken thing to show, and the RELEASED log line makes it far louder than a silent
// statue would be. Hold-vs-stale is this single threshold; there is no intermediate tier.

// See NetSetSlotStreamAlive in anim.hpp. Plain volatile long: one game-thread writer, one
// anim-thread reader, single machine word -- no barrier or interlock is required for a
// value that is only ever a hint about whether to release.
static volatile long g_slotStreamAlive[kMaxNetPlayers] = {};

void NetSetSlotStreamAlive(int slot, bool alive)
{
    if (slot < 0 || slot >= kMaxNetPlayers) return;
    g_slotStreamAlive[slot] = alive ? 1 : 0;
}

static bool SlotStreamAlive(int slot)
{
    return slot >= 0 && slot < kMaxNetPlayers && g_slotStreamAlive[slot] != 0;
}
// Consecutive accepted frames required before a released puppet is re-latched, so a stream
// hovering at the boundary cannot flip between replay and native every frame.
static constexpr long kAnimReacquireFrames = 1;

// The ONLY thing the puppet ever gets besides a replayed list: a minimal, valid
// bind-pose list ({header count=1} + {empty-pose -> slot 0} + {terminator}).
// This is deliberately NOT a second anim-sync method -- it is the "nothing" case.
// Letting the original run instead would hand the puppet its own native NPC anims,
// which is a silent fallback that both masks failures and (because the NPC then
// animates itself) drags it around on root motion.
static uintptr_t EmitBindPoseList(uintptr_t a3) {
    uintptr_t buf = Rd<uintptr_t>(a3);
    uint32_t  cursorIn = Rd<uint32_t>(a3 + 12);
    if (!San(buf)) return 0;

    uint32_t out[6];
    out[0] = MakeCmd(OP_HEADER, 2); out[1] = 1;   // exactly one pose slot
    out[2] = MakeCmd(OP_EMPTY,  2); out[3] = 0;   // real producer -> slot 0, always finite
    out[4] = MakeCmd(OP_TERM,   2); out[5] = 0;   // terminator last; publishes slot 0
    if (!SafeRW(buf + 4ull * cursorIn, out, sizeof(out), true)) return 0;

    Wr<uint32_t>(a3 + 12, cursorIn + 6);
    Wr<uintptr_t>(a3 + 16, 0);
    Wr<uint32_t>(a3 + 24, 0);
    return buf + 4ull * (cursorIn + 1);
}

static uintptr_t TwCreateAnimCmds(standalone::r97_players::NativeCreate original, uintptr_t a1, uintptr_t a2, uintptr_t a3,
                                  const standalone::clicker_pose::Demand* sharedGrab,uintptr_t handle=0,unsigned generation=0,uint64_t epoch=0,bool missingRole=false,standalone::partner_clips::Draw* misses=nullptr,uint64_t render=0) {
    if (!g_animSyncEnabled)                                      // kill switch: pure pass-through
        return original(a1, a2, a3);

    // RECEIVER: replay the remote list onto the NPC puppet. THIS OR NOTHING --
    // there is no fallback to any other anim-sync method. Find WHICH remote slot's puppet this
    // AnimControl is (a 4-element search on the anim thread is negligible); each has its own list.
    int rxSlot = -1;
    if (a1) for (int s = 0; s < kMaxNetPlayers; ++s) if (a1 == s_replay[s].npcAC) { rxSlot = s; break; }
    if (rxSlot >= 0) {
        if(misses)misses->receiverDraw=true;
        AnimReplay& rep = s_replay[rxSlot];
        namespace fp=standalone::finisher_presentation;
        struct Saved {
            uintptr_t handle{},body{},control{},rig{},skeleton{};unsigned generation{};uint64_t epoch{};
            long length{};uint32_t words[kMaxAnimCmdDwords]{};
        };
        static Saved saved;
        static uint32_t drawnWords[kMaxAnimCmdDwords]{};
        static long drawnLength{},lastPublication{},rejectedPublication{};
        static uint64_t lastRender{},drawnRender{};
        static std::mutex sampleLock;
        std::unique_lock sampleGuard(sampleLock,std::defer_lock);
        const bool guarded=handle&&generation&&epoch;
        if(guarded)sampleGuard.lock();
        if(guarded&&!fp::SameSample(saved.handle,saved.generation,saved.epoch,handle,generation,epoch)){
            drawnLength=lastPublication=rejectedPublication=0;lastRender=0;
            saved.length=0;saved.body=0;saved.handle=handle;saved.generation=generation;saved.epoch=epoch;
        }
        const auto rig=guarded?Rd<uintptr_t>(rep.npcObj+0x1c0):0;
        const auto skeleton=guarded?Rd<uintptr_t>(a2):0;
        const bool relocated=guarded&&saved.body&&(saved.body!=rep.npcObj||saved.control!=a1||
                                                    saved.rig!=rig||saved.skeleton!=skeleton);
        // Promote the list only after its completed visible draw confirmed it.
        // A retransmitted bad publication uses TW's same ReplayOntoNpc hold.
        namespace pb=standalone::partner_blend;
        if(guarded&&render){
            const auto shown=pb::completedDraw.load();
            if(relocated||!lastRender||render<lastRender||render-lastRender>1){
                drawnLength=0;rejectedPublication=0;
            }else if(lastRender==shown.frame&&shown.actor==rep.npcObj&&shown.rig==rig&&
                     shown.generation==generation&&lastPublication&&saved.length){
                if(shown.bad)rejectedPublication=lastPublication;
                else{
                    memcpy(drawnWords,saved.words,size_t(saved.length)*4);
                    drawnLength=saved.length;drawnRender=lastRender;rejectedPublication=0;
                }
            }
        }
        const auto rememberBinding=[&]{
            saved.body=rep.npcObj;saved.control=a1;saved.rig=rig;saved.skeleton=skeleton;
        };
        const auto nativeFallback=[&]{
            if(sampleGuard.owns_lock())sampleGuard.unlock();
            return original(a1,a2,a3);
        };
        const auto gap=[&](bool missing){
            const auto now=GetTickCount64();const auto refused=fp::lastRefused.load();
            const auto watch=standalone::player_draw::watches[1].load();
            const bool rejected=refused.tick&&watch.scope==refused.scope&&watch.episode==refused.episode&&
                (watch.wire==refused.wire||watch.ended)&&now>=refused.tick&&now<=watch.through;
            const auto why=relocated?fp::Gap::Relocation:
                rejected?fp::Gap::Refused:missing?fp::Gap::Missing:fp::Gap::Startup;
            fp::AvoidedGap(why,handle,generation,now);
        };
        // Apply any clears the game thread deferred to us -- HERE, before any read of the
        // anim-owned fields (last-good, interp stores, reacquire), so a cleared slot can never
        // replay stale state and the game thread never writes these fields at all.
        rep.ConsumePendingClear();
        if(guarded&&!rep.rxLastLen){drawnLength=lastPublication=rejectedPublication=0;}
        if(relocated){
            // The encoded list follows the verified handle. Native pose stores belong to the old rig.
            rep.snapshotGeneration=0;rep.storeMs[0]=rep.storeMs[1]=0;
        }
        // Open the off-hand grip gate. HERE, not in a post-anim hook: the opcode-26 command that
        // consumes it is emitted immediately after this returns, so there is no frame lag, and this
        // lands LATER in the frame than the modifier Update that zeroes the weight.
        OpenPuppetGripGate(a2, rxSlot);
        // Copy the latched bank into a reader-private buffer, then confirm no writer lapped us
        // mid-copy (seqlock: rxGen unchanged across the copy). Only a whole, untorn snapshot reaches
        // ReplayOntoNpc -- a spliced list would int3 the executor. This closes the 2-bank double-flip
        // race (the receive pump can drain 2+ anim packets for one sender in a single frame).
        bool poseUnavailable = false,emptySample=false;
        const long gen0 = rep.rxGen;
        const long bank = rep.rxBank;
        long len = (bank == 0 || bank == 1) ? rep.rxLenB[bank] : 0;
        const auto publication=guarded?partnerSample.load():PartnerSampleIdentity{};
        const bool matching=!guarded||(publication.publication==gen0&&
            fp::SameSample(publication.handle,publication.generation,publication.epoch,handle,generation,epoch));
        if(guarded&&render&&matching&&!sharedGrab&&!missingRole&&drawnLength&&gen0==rejectedPublication&&
           (SlotStreamAlive(rxSlot)||(rep.rxStampMs&&g_nowMs-rep.rxStampMs<kAnimStaleMs))){
            if(auto held=ReplayOntoNpc(a1,a2,a3,drawnWords,static_cast<int>(drawnLength),rxSlot,nullptr,
                                       poseUnavailable,nullptr,true,nullptr,misses)){
                if(misses)misses->held=true;
                lastPublication=0;lastRender=render;++pb::commandHolds;
                pb::NoteHold(render,drawnRender,generation,true);return held;
            }
        }
        if(guarded){lastRender=render;lastPublication=0;}
        if (!missingRole && matching && !(gen0 & 1) && len > 0 && len <= (long)kMaxAnimCmdDwords &&
            (!sharedGrab || standalone::clicker_pose::Fresh(*sharedGrab, GetTickCount64(), rep.rxAcceptedAt[bank]))) {
            const ReplaySample sample{gen0, rep.rxSampleMs[bank]};
            memcpy(rep.rxScratch, rep.rxCmd[bank], (size_t)len * 4);
            _ReadWriteBarrier();                                   // finish the copy before re-reading gen
            if (rep.rxGen == gen0) {                               // no writer lapped us -> copy is untorn
                uintptr_t hdr = ReplayOntoNpc(a1, a2, a3, rep.rxScratch, (int)len, rxSlot, &sample, poseUnavailable,nullptr,guarded,guarded?&emptySample:nullptr,misses);
                if (hdr) {
                    if(misses)misses->freshResult=standalone::partner_clips::Fresh::Accepted;
                    memcpy(rep.rxLast, rep.rxScratch, (size_t)len * 4);   // promote: last-good
                    rep.rxLastLen = len;
                    if(guarded){
                        memcpy(saved.words,rep.rxScratch,(size_t)len*4);saved.length=len;lastPublication=gen0;
                        if(relocated)gap(false);
                        rememberBinding();
                    }
                    // Re-acquire hysteresis: a released puppet needs several consecutive good
                    // frames before we take it back, so a stream sitting on the staleness
                    // boundary cannot pop between replay and native every frame. While we are
                    // still counting, fall through to the ENGINE's own CreateAnimCmds (see the
                    // bottom of this function) -- we must never return 0 here, the caller
                    // dereferences the returned header-count pointer.
                    if (rep.rxReleased) {
                        if (++rep.rxReacquire < kAnimReacquireFrames)
                            return nativeFallback();
                        _InterlockedExchange(&rep.rxReleased, 0);
                        rep.rxReacquire = 0;
                    }
                    if(misses){misses->published=true;misses->publication=static_cast<unsigned>(gen0);}
                    return hdr;                                    // replayed; skip original
                }
            }
            // else: writer lapped mid-copy -> the copy may be torn -> fall through to HOLD LAST-GOOD.
        }
        if (sharedGrab) {
            // The local game has already evaluated Ellie's signed standing-grab layer.
            // It can draw through a missing owner sample, including the very first one.
            ++standalone::r97_players::grabSharedNativeOnGap;
            rep.ResetEffectHistory();
            return nativeFallback();
        }
        // HOLD LAST-GOOD (ND's underrun rule): re-emit the last cleanly-replayed list rather than a
        // bind pose. Holding the previous pose for one frame is invisible; the bind-pose snap was the
        // flicker. Only BEFORE the very first packet (no last-good yet) do we fall to the bind pose.
        //
        // BUT BOUNDED. Holding is correct for lost packets and catastrophic for a dead stream: with
        // no age check this branch rendered the same pose for the rest of the match. The ladder:
        //   age <  kAnimStaleMs -> hold (invisible for ordinary loss, degraded past ~250 ms but
        //                          still better than a snap)
        //   age >= kAnimStaleMs -> RELEASE: fall through to the engine's own CreateAnimCmds so the
        //                          NPC plays its native idle. Position is still replicated by
        //                          ApplyRemote, so it stays put rather than wandering off.
        //   ...AND the slot itself is gone. While the owner is still sending STATE packets the
        //   anim stream is merely stuttering, and releasing would hand the puppet to its native
        //   anim-state machine (which npc-set-script-mode does NOT stop) -- it would start
        //   idling and looking around mid-match. Hold last-good however long that takes; only a
        //   really dead slot gets released.
        const long ageMs = g_nowMs - rep.rxStampMs;
        if (rep.rxStampMs != 0 && ageMs >= kAnimStaleMs && !SlotStreamAlive(rxSlot)) {
            if (!rep.rxReleased) {
                _InterlockedExchange(&rep.rxReleased, 1);
                rep.rxReacquire = 0;
                rep.ResetEffectHistory();
                TO1_LOG("[anim] slot%d RELEASED to native anims (no accepted list for %ldms)\n",
                        rxSlot, ageMs);
            }
            // Run the ENGINE's own CreateAnimCmds. NOT `return 0` -- the caller dereferences the
            // returned header-count pointer. A puppet is never the local player, so the sender
            // capture at the tail of this function would be a no-op for it anyway.
            return nativeFallback();
        }
        if(guarded){
            const bool ordinaryHold=!missingRole&&!emptySample&&!relocated&&saved.body==rep.npcObj&&
                rep.rxLastLen==saved.length&&saved.length>0&&!memcmp(rep.rxLast,saved.words,size_t(saved.length)*4);
            if(saved.length){
                if(auto held=ReplayOntoNpc(a1,a2,a3,saved.words,static_cast<int>(saved.length),rxSlot,nullptr,poseUnavailable,nullptr,true,nullptr,misses)){
                    if(misses)misses->held=true;
                    if(!ordinaryHold)gap(missingRole||poseUnavailable||len>0);
                    rememberBinding();return held;
                }
            }
            gap(missingRole||poseUnavailable||len>0);
            rep.ResetEffectHistory();return nativeFallback();
        }
        if (rep.rxLastLen > 0) {
            uintptr_t hdr = ReplayOntoNpc(a1, a2, a3, rep.rxLast, (int)rep.rxLastLen, rxSlot, nullptr, poseUnavailable,nullptr,false,nullptr,misses);
            if (hdr) {if(misses)misses->held=true;return hdr;}
        }
        rep.ResetEffectHistory(); // the next replay starts after a native or bind-pose interval
        // A real packet whose required pose is unavailable can still draw the puppet's
        // native animation while the rig streams in. Reserve the startup bind for an empty stream.
        if (poseUnavailable) return nativeFallback();
        // No usable list AND no last-good yet (pre-first-packet): bind pose. Visibly nothing rather
        // than quietly doing something else.
        if (uintptr_t hdr = EmitBindPoseList(a3)){if(misses)misses->bindList=true;return hdr;}
        // Only if we cannot even write the command buffer do we defer to the engine.
    }

    // SENDER: run the original, then snapshot the local player's inner list.
    bool isLocal = (a1 && a1 == g_localAC);
    if (isLocal) {
        // the player's own ArtItemSkeleton, for skeleton-matched feather masks on replay
        TwBeginCapture();
        g_localSkel = Rd<uintptr_t>(a2);
    }
    uint32_t cursorIn = isLocal ? Rd<uint32_t>(a3 + 12) : 0;
    uintptr_t r = original(a1, a2, a3);
    if (isLocal)
        CaptureLocalList(a3, cursorIn, Rd<uint32_t>(a3 + 12));
    return r;
}

static void TwPostAnim(uintptr_t obj,unsigned spineCount) { // called immediately after retail PostAnim returns
    if (obj && g_animSyncEnabled) {
        uintptr_t ac = Rd<uintptr_t>(obj + GO_ANIMCONTROL);
        int slot = -1;                                        // which remote puppet is this?
        if (ac) for (int s = 0; s < kMaxNetPlayers; ++s)      // npcAC = the ONE match key
            if (s_replay[s].rxSpineValid && ac == s_replay[s].npcAC) { slot = s; break; }
        if (slot >= 0) {
            AnimReplay& rep = s_replay[slot];
            // Take an untorn copy of the spine under its seqlock. On a torn read (the game
            // thread is mid-update), retry once, then SKIP this frame's spine write -- the
            // engine's own pose stands for one frame, which is invisible. An unguarded read
            // would hand the puppet a half-updated quat set.
            float q20[20];
            bool  got = false;
            for (int t = 0; t < 2 && !got; ++t) {
                const uint32_t g0 = rep.spineGen.load(std::memory_order_acquire);
                if (g0 & 1u) continue;                        // write in flight
                memcpy(q20, (const void*)rep.rxSpine, sizeof(q20));
                std::atomic_thread_fence(std::memory_order_acquire);
                got = (rep.spineGen.load(std::memory_order_relaxed) == g0);
            }
            if (got) {
                uintptr_t ad  = Rd<uintptr_t>(obj + 0x1C0);
                uintptr_t arr = San(ad) ? Rd<uintptr_t>(ad + 0xE0) : 0;
                if (San(arr))
                    for (unsigned idx = 1; idx <= spineCount; ++idx) {
                        float q[4]; for (int k = 0; k < 4; ++k) q[k] = q20[(idx - 1) * 4 + k];
                        standalone::partner_input::JointWrite(obj, arr + 48ull * idx + 16, q, 16, SafeRW);
                    }
            }
        }
    }

}

