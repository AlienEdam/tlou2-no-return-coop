#pragma once
#include "finisher_victim_ticket.hpp"
#include "hit_visual_channel.hpp"
#include "engaged_interrupt.hpp"
#include "fight_owner.hpp"
#include "pair_direction.hpp"
#include "stage_priority.hpp"
#include "terminal_tracks.hpp"
#include "grab.hpp"
#include "terminal_finisher.hpp"
#include "signed_stage_history.hpp"
#include "host_motion.hpp"
#include "paired_down.hpp"
#include "grab_replay.hpp"
#include "playback_options.hpp"
#include "bystander_attack_option.hpp"
#include "rendered_stage.hpp"
#include "player_draw_evidence.hpp"
#include "lib/enemy/pose_wire.hpp"
#include "lib/enemy/types.hpp"
#include "melee_start.hpp"
#include "knee_reaction.hpp"
#include "runner_swing_names.hpp"
#include "stalker_swings.hpp"
#include "local_observation_time.hpp"
#include "player_melee_names.hpp"
#include "finishing_moves.hpp"
#include "player_free_swing_names.hpp"
#include "infected_melee_frame.hpp"
#include <algorithm>
#include <deque>
#include <iterator>
#include <mutex>
#include <utility>

#include "solo_continuation.hpp"

namespace standalone::r97_melee {
using Id=std::uint64_t;
struct AttackPhase {
    Id root{},previous{};std::uint32_t index{};
    bool operator==(const AttackPhase&)const=default;
};
struct Performer {
    Id move{},clip{};
    std::uint32_t generation{};
    std::uint8_t role{};
    bool operator==(const Performer&)const=default;
};
struct NativePair {
    Performer player{},infected{};
    bool operator==(const NativePair&)const=default;
};
inline bool ValidPerformers(const NativePair& p,Id chosen){
    return chosen&&p.player.move==chosen&&p.infected.move&&p.player.generation&&p.infected.generation&&
           p.player.clip&&p.infected.clip&&p.player.role<2&&p.infected.role==1-p.player.role;
}
// World locator of the infected at a physical defender's signed stage edge.
struct SwingOrigin {
    nr_enemy::Pose world{};
    std::uint32_t infectedGeneration{},defenderGeneration{};
    bool operator==(const SwingOrigin&)const=default;
    bool Valid()const{return infectedGeneration&&defenderGeneration&&nr_enemy::Valid(world);}
    static constexpr unsigned Bytes=36;
};
// The nonterminal player's signed edge uses a common reference and an ordered offset.
struct KnifeEdge {
    paired_body::Pose infected{},playerRelative{};
    std::array<std::uint32_t,2> generations{};
    unsigned components{15}; // Position and facing, first for the player, then the infected.
    bool Valid()const{return components&&components<=15&&generations[0]&&generations[1]&&r97_commands::ValidRoot(infected)&&pair_alignment::Valid(playerRelative);}
    bool operator==(const KnifeEdge&)const=default;
    static constexpr unsigned Bytes=65;
};
inline bool NegotiatedRunnerStage(Id scope);
struct Move {
    Id serial{},spawner{},hostId{},guestId{},name{},alignment{};
    std::uint16_t ordinal{};
    bool npcAttacks{},partnerTarget{},ended{};
    Id episode{};
    bool witnessedPair{};
    AttackPhase phase{};
    std::uint32_t playedMs{};
    Id runnerReaction{};
    Id precedingSwing{}; // Signed opening episode when a free player swing first selects an infected.
    std::optional<infected_melee_frame::Frame> startFrame{};
    std::optional<infected_melee_frame::WindupFrames> windupFrames{};
    std::optional<infected_melee_frame::ContactFrames> contactFrames{};
    std::optional<NativePair> performers{};
    std::optional<paired_body::Anchor> partnerRelative{};
    std::optional<paired_body::Pose> inputBasis{}; // Signed owner infected world pose for any optional stock inputs.
    std::optional<SoloStrike> solo{};
    std::optional<SwingOrigin> swingOrigin{};
    std::optional<KnifeEdge> knifeEdge{};
    Id humanAttackerClip{};
    // Host-owned victim stages include the authored partner role (zero when absent).
    std::optional<Id> humanVictimClip{};
    Id nativeStart{}; // Owner-local constructor stamp. Only its age crosses the wire.
    bool operator==(const Move&)const=default;
};
// P1 owns the enemies. Only P1 can identify an enemy attack directed at P2 on P1's screen.
inline bool Authorized(bool senderHost,const Move& m){
    return (!m.partnerTarget||m.npcAttacks)&&(!m.npcAttacks||(senderHost&&!m.witnessedPair));
}
inline unsigned ReceiverSeat(const Move& m){return m.npcAttacks&&m.partnerTarget?0u:1u;}
inline bool SameAction(const Move& a,const Move& b){
    return a.name==b.name&&a.spawner==b.spawner&&a.ordinal==b.ordinal&&a.hostId==b.hostId&&a.guestId==b.guestId
        &&a.humanAttackerClip==b.humanAttackerClip&&a.humanVictimClip==b.humanVictimClip&&a.npcAttacks==b.npcAttacks&&a.partnerTarget==b.partnerTarget&&a.witnessedPair==b.witnessedPair;
}
inline bool SamePerformerTracks(const NativePair& a,const NativePair& b){
    const auto same=[](const Performer& x,const Performer& y){
        return x.move==y.move&&x.clip==y.clip&&x.role==y.role;
    };
    return same(a.player,b.player)&&same(a.infected,b.infected);
}
inline Id RootName(const Move& m){return m.phase.index?m.phase.root:m.name;}
inline bool StalkerIcePick(const Move& m){
    using nr_runner::Sid;
    constexpr Id finish=Sid("switchblade-quick-left-ice-pick-sync");
    if(m.name!=finish||!m.witnessedPair||m.npcAttacks||m.partnerTarget||!m.hostId||!m.guestId||
       !m.performers||!ValidPerformers(*m.performers,finish)||!infected_archetype::Stalker(m.spawner))return false;
    const auto& rows=*m.performers;
    return rows.player.role==0&&rows.infected.move==finish&&
           rows.player.clip==Sid("ellie-knife-quick-kill-left-ice-pick--ellie")&&
           rows.infected.clip==Sid("ellie-knife-quick-kill-left-ice-pick--npc-f");
}
inline bool StalkerStage(const Move& m){
    return infected_archetype::Stalker(m.spawner)&&m.npcAttacks&&!m.partnerTarget&&!m.witnessedPair&&
           !m.playedMs&&!m.alignment&&!m.runnerReaction&&(!m.phase.root||m.phase.index)&&
           stalker_swings::Matches(RootName(m),m.phase.index,m.phase.previous,m.name);
}
inline bool StalkerTellInPhase(const Move& m){
    return stalker_swings::ComboTell(m.name)||stalker_swings::ComboTell(m.phase.previous)||stalker_swings::ComboTell(m.phase.root);
}
bool OrdinaryNpcAttack(Id name);
inline bool TimedRunnerSwing(const Move& m){
    return infected_archetype::Runner(m.spawner)&&m.npcAttacks&&!m.partnerTarget&&!m.witnessedPair&&
           runner_swing::RunnerStrikeFor(RootName(m))&&(!m.phase.index||OrdinaryNpcAttack(m.name)||
               runner_swing::SupportedContact(m.phase.previous,m.name,m.runnerReaction));
}
inline bool InfectedSwingStage(const Move& m){
    return m.episode&&m.serial&&m.npcAttacks&&!m.partnerTarget&&!m.witnessedPair&&
           (TimedRunnerSwing(m)||StalkerStage(m)||(infected_archetype::Clicker(m.spawner)&&ClickerFrenzy(m.name)));
}
inline bool SameVictimEpisode(const Move& a,const Move& b){
    return bool(a.humanAttackerClip)==bool(b.humanAttackerClip)&&a.episode==b.episode&&a.hostId==b.hostId&&a.guestId==b.guestId&&a.spawner==b.spawner&&a.ordinal==b.ordinal&&
        a.npcAttacks==b.npcAttacks&&a.partnerTarget==b.partnerTarget&&RootName(a)==RootName(b);
}
inline bool ValidVictimPhase(const Move& m){
    if(m.humanAttackerClip){
        return m.npcAttacks&&!m.partnerTarget&&!m.witnessedPair&&m.name&&m.spawner&&m.hostId&&m.guestId&&
            !m.solo&&!m.swingOrigin&&!m.knifeEdge&&!m.alignment&&!m.runnerReaction&&!m.playedMs&&!m.precedingSwing&&
            !m.startFrame&&!m.windupFrames&&!m.performers&&!m.partnerRelative&&!m.inputBasis&&
            (m.ended?!m.contactFrames:m.contactFrames&&nr_enemy::Valid(m.contactFrames->primary)&&nr_enemy::Valid(m.contactFrames->secondary))&&
            (!m.phase.index?(!m.phase.root&&!m.phase.previous):(m.phase.root&&m.phase.previous&&(m.phase.index!=1||m.phase.root==m.phase.previous)));
    }
    if(m.solo){
        const auto& s=*m.solo;
        return m.npcAttacks&&!m.partnerTarget&&!m.witnessedPair&&m.spawner&&m.hostId&&m.guestId&&m.name&&
               m.phase.index&&m.phase.root&&m.phase.previous&&(m.phase.index!=1||m.phase.previous==m.phase.root)&&
               !m.alignment&&!m.runnerReaction&&!m.playedMs&&!m.contactFrames&&s.clip&&s.observedAt&&
               s.sequence!=UINT64_MAX&&s.step&&s.previousGeneration&&s.actionGeneration&&s.bodyGeneration;
    }
    if(StalkerTellInPhase(m))return StalkerStage(m);
    using runner_swing::ContactPart;
    const auto child=runner_swing::Part(m.name), prior=runner_swing::Part(m.phase.previous);
    if(m.runnerReaction||child!=ContactPart::Other){
        return m.phase.index>=2&&(m.phase.index!=2||runner_swing::RunnerStrikeFor(m.phase.root)==m.phase.previous)&&
               TimedRunnerSwing(m)&&(!m.playedMs||m.ended)&&!m.alignment&&
               runner_swing::SupportedContact(m.phase.previous,m.name,m.runnerReaction);
    }
    if(prior!=ContactPart::Other){
        return prior==ContactPart::FollowThrough&&m.phase.index>=3&&TimedRunnerSwing(m)&&
               OrdinaryNpcAttack(m.name)&&(!m.playedMs||m.ended)&&!m.alignment;
    }
    if(!VictimRootMove(m.name))return false;
    if(m.playedMs&&(!m.ended||(!ClickerFrenzy(m.name)&&!TimedRunnerSwing(m))))return false;
    if(StandingGrab(m.name)||StandingGrab(m.phase.root)||StandingGrab(m.phase.previous))
        return StandingGrab(m.name)&&m.npcAttacks&&!m.partnerTarget&&!m.witnessedPair&&!m.alignment&&!m.playedMs&&m.phase==AttackPhase{};
    if(!m.phase.index)return !m.phase.root&&!m.phase.previous;
    if(ClickerFrenzy(m.name)||ClickerFrenzy(m.phase.root)||ClickerFrenzy(m.phase.previous))return false;
    return !m.partnerTarget&&VictimRootMove(m.phase.root)&&VictimRootMove(m.phase.previous)&&
        (m.phase.index!=1||m.phase.previous==m.phase.root);
}
inline bool SameSignedMove(const Move& a,const Move& b){
    return a.episode==b.episode&&SameAction(a,b)&&a.alignment==b.alignment&&a.phase==b.phase&&a.runnerReaction==b.runnerReaction&&a.precedingSwing==b.precedingSwing&&a.performers==b.performers&&a.solo==b.solo;
}
struct VisualPhase {
    Id scope{},episode{},name{},spawner{},hostId{},guestId{},playerId{};
    std::uintptr_t enemyActor{},playerActor{};
    std::uint32_t enemyGeneration{},playerGeneration{};
    std::uint16_t ordinal{};
    bool host{};
    bool operator==(const VisualPhase&)const=default;
};
class PhaseWindow {
    mutable std::mutex mutex_;
    VisualPhase phase_{};
    mutable Id seen_{};
    mutable std::atomic<std::uintptr_t> candidate_{};
    void CloseLocked()const{
        if(seen_&&released)released(phase_);
        seen_=0;candidate_.store(0,std::memory_order_release);
    }
    bool ReadLocked(bool host,Id scope,Id now,VisualPhase& out)const{
        if(!scope||phase_.scope!=scope||phase_.host!=host||!seen_||!now)return false;
        if(LocalObservationAge(now,seen_)>=Life){CloseLocked();return false;}
        out=phase_;return true;
    }
public:
    // Serialized publishers report accepted edges after dropping the window
    // lock. Repeated observations and stale ends have no effect.
    void (*edge)(const VisualPhase&,bool opening){};
    void (*released)(const VisualPhase&){};
    bool Any()const{return candidate_.load(std::memory_order_acquire)!=0;}
    bool MayOwn(std::uintptr_t actor)const{return actor&&candidate_.load(std::memory_order_acquire)==actor;}
    static constexpr Id Life=350;
    bool Observe(const VisualPhase& phase,Id now){
        if(!phase.scope||!phase.episode||!now||!phase.name||!phase.hostId||!phase.guestId||!phase.spawner||
           !phase.enemyActor||!phase.playerActor||phase.playerActor==phase.enemyActor||!phase.playerId||
           !phase.enemyGeneration||!phase.playerGeneration)return false;
        std::unique_lock guard(mutex_);
        if(phase_.scope==phase.scope&&phase_.host==phase.host){
            if(phase.episode<phase_.episode)return false;
            if(phase.episode==phase_.episode){
                if(!seen_)return false;
                if(phase!=phase_||(now>=seen_&&now-seen_>=Life)){CloseLocked();return false;}
                if(now<seen_)return false;
            }
        }
        const bool opening=edge&&(!seen_||phase_.scope!=phase.scope||phase_.host!=phase.host||phase_.episode!=phase.episode);
        const auto prior=opening&&seen_?phase_:VisualPhase{};
        if(prior.scope&&released)released(prior);
        phase_=phase;seen_=now;candidate_.store(phase.enemyActor,std::memory_order_release);
        if(opening){
            guard.unlock();
            if(prior.scope&&!prior.host)edge(prior,false);
            if(!phase.host)edge(phase,true);
        }
        return true;
    }
    void End(Id scope,Id episode){
        if(episode)Close(scope,episode);
    }
    void Close(Id scope,Id expected=0){
        std::unique_lock guard(mutex_);
        if(!seen_||phase_.scope!=scope||(expected&&phase_.episode!=expected))return;
        const auto prior=phase_;CloseLocked();guard.unlock();
        if(edge&&!prior.host)edge(prior,false);
    }
    void Reset(){std::lock_guard guard(mutex_);CloseLocked();phase_={};}
    bool Read(bool host,Id scope,Id now,VisualPhase& out)const{
        std::lock_guard guard(mutex_);
        return ReadLocked(host,scope,now,out);
    }
    bool TryRead(bool host,Id scope,Id now,VisualPhase& out,Id* observed=nullptr)const{
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(!guard.owns_lock()||!ReadLocked(host,scope,now,out))return false;
        if(observed)*observed=seen_;
        return true;
    }
};
inline PhaseWindow visual,defense;
inline bool ActiveVisualPhase(bool host,Id scope,Id now,VisualPhase& out){return visual.Read(host,scope,now,out);}
struct StageOrder {Id serial{};AttackPhase phase{};};
struct Queued {Move move{};Id at{},sent{};StageOrder first{};bool bystanderPlayerAttacks{true};};
inline Move FirstSample(const Move& latest,StageOrder first){
    auto m=latest;
    if(first.serial){m.serial=first.serial;m.phase=first.phase;}
    return m;
}
inline bool SameBoundAction(const Move& a,const Move& b){
    return !a.ended&&!b.ended&&a.witnessedPair&&a.episode&&a.episode==b.episode&&
        SameAction(a,b)&&a.performers&&a.performers==b.performers&&ValidPerformers(*a.performers,a.name)&&
        a.spawner&&a.hostId&&a.guestId&&a.alignment==b.alignment&&a.runnerReaction==b.runnerReaction&&
        RootName(a)==RootName(b);
}
inline bool RedundantSample(const Move& old,const Move& next){
    if(!SameBoundAction(old,next)||next.serial<=old.serial||old.precedingSwing!=next.precedingSwing)return false;
    if((old.humanAttackerClip||next.humanAttackerClip)&&old.contactFrames!=next.contactFrames)return false;
    if(infected_archetype::Clicker(old.spawner)){
        if(old.inputBasis!=next.inputBasis||old.startFrame!=next.startFrame||old.windupFrames!=next.windupFrames||
           old.contactFrames!=next.contactFrames||old.solo!=next.solo||old.partnerRelative!=next.partnerRelative)return false;
        // A phase with a signed formation is a timed placement. Bare self-edge samples still share their original deadline.
        if(old.partnerRelative&&old.phase!=next.phase)return false;
    }
    if(old.phase==next.phase)return true;
    // A new root, entrance from a different move, gap or reordered phase is a
    // distinct transition. Only consecutive samples on the same self-edge fold.
    return old.phase.index&&old.phase.index!=UINT32_MAX&&next.phase.index==old.phase.index+1&&
        old.phase.previous==old.name&&next.phase.previous==old.name;
}
inline bool MergeSamples(Move& tail,StageOrder& first,Id arrival,const Move& next,StageOrder nextFirst,Id now){
    if(!signed_stage::InWindow(arrival,now)||tail.partnerRelative!=next.partnerRelative||
       (tail.partnerRelative&&tail.phase.index==tail.partnerRelative->firstPhase)||
       !RedundantSample(tail,FirstSample(next,nextFirst)))return false;
    if(!first.serial)first={tail.serial,tail.phase};
    tail=next;
    return true;
}
inline void NoteCoalesced(const nr_enemy::Link& link,const Move& old,Id arrival,Id now,const signed_stage::Trace& trace={}){
    signed_stage::history.Put(link,old,arrival,now,trace,"coalesced","newer sample of the same bound action");
}
// Root and branch names are stable retail gameplay identifiers. A peer cannot select an arbitrary move.
inline constexpr Id PlayerDodgeRoot=0x3db24c6e5bb9a42eULL;
inline constexpr Id DodgeLeft=0xbcb5796b877673dbULL,DodgeBack=0x6b23a02247dd903dULL;
inline constexpr Id DodgeForwardLeft=0xd6eb390536dce14dULL,DodgeForwardRight=0xa2e697f788882bd7ULL;
inline constexpr Id DodgeBackRight=0xafb6d57cfa7b9f27ULL,DodgeRight=0xb6502d1abd926c38ULL;
inline constexpr Id DodgeBackCounter=0x67e573190530f30eULL;
inline bool DodgeDirection(Id n){
    return n==DodgeLeft||n==DodgeBack||n==DodgeForwardLeft||n==DodgeForwardRight||n==DodgeBackRight||n==DodgeRight;
}
inline bool ValidPlayerDodge(const Move& m){
    if(m.npcAttacks||m.partnerTarget||m.witnessedPair||m.alignment||m.precedingSwing||(!m.ended&&m.playedMs))return false;
    if(!m.phase.index)return m.name==PlayerDodgeRoot&&!m.phase.root&&!m.phase.previous;
    if(m.phase.root!=PlayerDodgeRoot)return false;
    if(m.phase.index==1)return m.phase.previous==PlayerDodgeRoot&&DodgeDirection(m.name);
    return m.phase.index==2&&m.phase.previous==DodgeBack&&m.name==DodgeBackCounter;
}
inline constexpr Id FreeSwingNeckSlice=0x7531eb65375bdd2dULL; // switchblade-neck-slice-finisher-sync
inline constexpr Id BackHeadStabFinisher=0xb603a9c66a09c8d6ULL;
inline bool DebitFinisher(const Move& m){
    return m.witnessedPair&&!m.phase.index&&!PlayerMeleeName(m.name)&&guest_combat::TerminalMove(m.name);
}
inline bool ValidPlayerMelee(const Move& m){
    if(m.performers){
        if(!ValidPerformers(*m.performers,m.name)||!m.witnessedPair||m.npcAttacks||m.partnerTarget||m.alignment||
           m.runnerReaction||!m.spawner||!m.hostId||!m.guestId||(!m.ended&&m.playedMs))return false;
        if(!m.phase.index)return !m.phase.root&&!m.phase.previous&&(!m.precedingSwing||m.name==FreeSwingNeckSlice);
        return m.phase.root&&m.phase.previous&&!m.precedingSwing&&(m.phase.index!=1||m.phase.previous==m.phase.root);
    }
    if(!m.witnessedPair||m.npcAttacks||m.partnerTarget||m.alignment||(!m.ended&&m.playedMs)||(!PlayerMeleeName(m.name)&&!DebitFinisher(m)))return false;
    if(m.precedingSwing&&(m.phase.index||!m.spawner||!m.hostId||!m.guestId||m.precedingSwing>=m.episode||
       m.name!=FreeSwingNeckSlice))return false;
    if(!m.phase.index)return !m.phase.root&&!m.phase.previous&&m.name!=PlayerDodgeRoot;
    return PlayerMeleeName(m.phase.root)&&m.phase.root!=PlayerDodgeRoot&&PlayerMeleeName(m.phase.previous)&&
        (m.phase.index!=1||m.phase.previous==m.phase.root);
}
// A stock single-performer dodge records the selected infected although it has no victim clip.
inline bool ContextualRunnerOpening(const Move& m){
    return !m.ended&&!m.phase.index&&!m.performers&&infected_archetype::Runner(m.spawner)&&
           EnemyDirectedDodge(m.name)&&ValidPlayerMelee(m);
}
inline bool ValidKnifePayload(const Move& m){
    return m.knifeEdge&&m.knifeEdge->Valid()&&infected_archetype::Runner(m.spawner)&&ValidPlayerMelee(m)&&
        (!EnemyDirectedDodge(m.name)||(ContextualRunnerOpening(m)&&!(m.knifeEdge->components&3u)));
}
inline bool FreeSwing(const Move& m){
    return !m.spawner&&!m.ordinal&&!m.hostId&&!m.guestId&&!m.npcAttacks&&!m.partnerTarget&&!m.witnessedPair&&
           !m.alignment&&!m.precedingSwing&&!m.runnerReaction&&m.phase==AttackPhase{}&&(m.ended||!m.playedMs)&&FreeSwingName(m.name);
}
// NextPlayerMelee publishes this edge only when the new allocation follows
// the signed physical attacker's root in the same native lineage.
inline bool SignedMeleeFlinch(const Move& m){
    return !m.ended&&m.phase.index&&m.phase.root&&m.phase.previous&&ValidPlayerMelee(m)&&
        !RecordedInfectedReaction(m.phase.root)&&!EnemyDirectedDodge(m.phase.root)&&
        !r28_grab::VictimOwned(r28_grab::Classify(m.phase.root))&&RecordedInfectedReaction(m.name);
}
inline bool ValidPlayerAction(const Move& m){return FreeSwing(m)||ValidPlayerDodge(m)||ValidPlayerMelee(m);}
enum class Stream {PlayerDodges};
enum class PlayerCatalogue {Paired,IncludeFreeSwings,IncludeInfectedFrames,IncludeWindupFrames,IncludeKnifeFinishHealth,IncludeContactFrames,IncludeDodgeFrames,IncludeBackHeadStab,IncludeDodgeCounterFrames,IncludeDebitFinishers,IncludeNativePairs,IncludeInfectedLead,IncludeBodyPlacement,IncludeAssaultDirector,IncludeAssaultMembers,IncludeBystanderPair,IncludeBystanderTicket,IncludeWaveTest,IncludeHostReaction,IncludeGrabRoots,IncludePlayerLayer,IncludeTerminalRoles,IncludeRescueFamilies,IncludeRescueReadiness,IncludeEscapeRoots};
inline bool DodgeCounterStage(const Move& m){return m.name==DodgeBackCounter&&m.phase.index!=0;}
inline bool PlayerLedContactPair(const Move& m){
    return m.witnessedPair&&m.performers&&m.performers->player.role==0&&
           m.performers->infected.move==m.name&&ValidPerformers(*m.performers,m.name);
}
inline bool ValidContactFrames(const Move& m){
    const bool pairedCounter=DodgeCounterStage(m)&&ValidPlayerDodge(m)&&!m.startFrame;
    return m.contactFrames&&m.spawner&&m.hostId&&m.guestId&&(m.witnessedPair||pairedCounter)&&!m.ended&&!m.npcAttacks&&!m.partnerTarget&&
           !m.windupFrames&&(PlayerMeleeName(m.name)||PlayerLedContactPair(m))&&!infected_melee_frame::KnifeWindup(m.name)&&
           (!EnemyDirectedDodge(m.name)||(!m.phase.index&&!m.phase.root&&!m.phase.previous&&!m.precedingSwing&&!m.startFrame))&&
           nr_enemy::Valid(m.contactFrames->primary)&&nr_enemy::Valid(m.contactFrames->secondary);
}
inline bool RunnerOpening(const Move& m){
    return infected_archetype::Runner(m.spawner)&&m.hostId&&m.guestId&&runner_swing::RunnerStrikeFor(m.name)&&
           m.npcAttacks&&!m.partnerTarget&&!m.witnessedPair&&!m.ended&&m.phase==AttackPhase{}&&
           !m.alignment&&!m.playedMs&&!m.precedingSwing&&!m.runnerReaction&&!m.startFrame&&!m.windupFrames;
}
inline bool RunnerFirstStrike(const Move& m){
    return m.episode&&m.hostId&&m.guestId&&infected_archetype::Runner(m.spawner)&&m.npcAttacks&&!m.partnerTarget&&
           !m.witnessedPair&&!m.ended&&!m.playedMs&&!m.alignment&&!m.runnerReaction&&!m.startFrame&&!m.windupFrames&&
           !m.precedingSwing&&m.name&&m.phase.index==1&&m.phase.root==m.phase.previous&&
           runner_swing::RunnerStrikeFor(m.phase.root)==m.name;
}
inline bool ValidRunnerInputFrames(const Move& m){
    return m.contactFrames&&(RunnerOpening(m)||RunnerFirstStrike(m))&&
           nr_enemy::Valid(m.contactFrames->primary)&&nr_enemy::Valid(m.contactFrames->secondary);
}
// A published enemy stage can carry both original selection inputs at action start.
// The observer verifies both poses against its own bodies before using the local selection.
inline bool UsableNpcInputFrames(const Move& m){
    return m.contactFrames&&m.name&&m.spawner&&m.hostId&&m.guestId&&m.npcAttacks&&!m.witnessedPair&&!m.ended&&
           !m.playedMs&&!m.alignment&&!m.precedingSwing&&!m.startFrame&&!m.windupFrames&&
           nr_enemy::Valid(m.contactFrames->primary)&&nr_enemy::Valid(m.contactFrames->secondary);
}
inline bool ValidWindup(const Move& m){
    return m.windupFrames&&m.witnessedPair&&m.phase.index&&!m.ended&&!m.npcAttacks&&!m.partnerTarget&&
           !m.startFrame&&!m.precedingSwing&&infected_melee_frame::KnifeWindup(m.name)&&
           infected_melee_frame::Valid(m.windupFrames->first)&&infected_melee_frame::Valid(m.windupFrames->second);
}
inline void RecordSignedTrace(const Move& m,Id now,bool owner,Id scope_,bool playerDodges_,bool victimRoots_){
        if(playerDodges_&&!m.npcAttacks)history_log::Keep(history_log::Action,"swing",
            "scope owner now episode serial move root previous stage end spawner ordinal host guest precedingSwing attackerClip defenderClip generation",
            {scope_,owner,now,m.episode,m.serial,m.name,m.phase.root,m.phase.previous,m.phase.index,m.ended,m.spawner,m.ordinal,
             m.hostId,m.guestId,m.precedingSwing,m.performers?m.performers->player.clip:m.solo?m.solo->clip:m.humanAttackerClip,
             m.performers?m.performers->infected.clip:m.humanVictimClip.value_or(0),m.performers?m.performers->player.generation:0});
        if((playerDodges_||victimRoots_)&&melee_trace::memory.load()){
            const auto flags=static_cast<melee_trace::H>((playerDodges_?1:0)|(owner?2:0)|(m.ended?4:0)|(m.npcAttacks?8:0)|(m.partnerTarget?16:0));
            melee_trace::OpenWindow(scope_,now,owner,playerDodges_,m.hostId,m.guestId);
            const Id record=++melee_trace::nextCall;
            auto* ctx=melee_trace::Context();const Id parent=ctx?ctx->call:0;
            melee_trace::Edge(melee_trace::Stage,flags,record,parent,{m.serial,m.episode,m.spawner,m.hostId,m.guestId},scope_);
            unsigned family=playerDodges_?1u:4u;
            if(m.name==BackHeadStabFinisher||m.phase.root==BackHeadStabFinisher||DebitFinisher(m)||guest_combat::TerminalMove(m.name))family=3;
            else if((m.performers&&m.performers->player.role==1)||StandingGrab(m.name))family=5;
            melee_trace::Edge(melee_trace::Order,flags,record,parent,{m.name,m.phase.previous,m.phase.root,melee_trace::Pack(m.phase.index,m.ordinal),family},scope_);
            if(m.windupFrames){
                for(const auto* f:{&m.windupFrames->first,&m.windupFrames->second})
                    melee_trace::Edge(melee_trace::Inputs,static_cast<melee_trace::H>(10+(f==&m.windupFrames->second)),record,parent,
                        {melee_trace::Bits(f->position[0],f->position[1]),melee_trace::Bits(f->position[2],f->yaw)},scope_);
            }
            if(m.contactFrames){
                for(const auto* f:{&m.contactFrames->primary,&m.contactFrames->secondary})
                    melee_trace::Edge(melee_trace::Inputs,static_cast<melee_trace::H>(12+(f==&m.contactFrames->secondary)),record,parent,
                        {melee_trace::Bits(f->position[0],f->position[1]),melee_trace::Bits(f->position[2],f->rotation[0]),
                         melee_trace::Bits(f->rotation[1],f->rotation[2]),melee_trace::Bits(f->rotation[3])},scope_);
            }
            if(m.performers)melee_trace::Edge(melee_trace::Roles,static_cast<melee_trace::H>(m.performers->player.role),record,parent,
                {m.performers->player.clip,m.performers->infected.clip,m.performers->infected.move,
                 melee_trace::Pack(m.performers->player.generation,m.performers->infected.generation),m.runnerReaction},scope_);
        }
}
// The script may consume a stage before the physical selector runs. Keep
// only the signed pair identity and wire time, independent of playback.
struct OffensivePair {
    hits::Target target{};
    Id episode{},at{};
    void Observe(const Move& m,Id stamp){
        const hits::Target t{m.spawner,m.ordinal,m.guestId,m.hostId};
        if(m.ended){
            if(episode==m.episode&&target==t)*this={};
            return;
        }
        if(!t||!m.episode||!Leads(m))return;
        *this={t,m.episode,stamp};
    }
    static bool Leads(const Move& m){
        if(m.npcAttacks||m.partnerTarget||!m.witnessedPair||
           EnemyDirectedDodge(m.name)||ValidPlayerDodge(m)||RecordedInfectedReaction(m.name)||
           r28_grab::VictimOwned(r28_grab::Classify(m.name)))return false;
        // The original signed catalogue can carry the pair without optional
        // role rows or contact frames. Explicit infected leadership wins.
        return ValidPlayerMelee(m)&&(!m.performers||m.performers->player.role==0);
    }
    bool Holds(hits::Target t,Id now)const{
        return episode&&target==t&&now>=at&&now-at<500;
    }
};
class Messages {
    bool victimRoots_{},playerDodges_{};
    bool Phased()const{return victimRoots_||playerDodges_;}
    std::mutex lock_;
    std::deque<Queued> outgoing_,incoming_;
    std::array<std::pair<hits::Target,Id>,32> ends_{};
    unsigned nextEnd_{};
    std::size_t peakIncoming_{};
    Id preScriptExpiries_{},maxPreScriptAge_{};
    Id scope_{},next_{},received_{},ack_{};
    Queued pendingPlayer_{};
    OffensivePair offensive_{};
    Id capabilityAdvertisedAt_{};
    struct StageReceipt {
        Id scope, tick, serial, episode, name, host, guest;
        std::uint32_t phase;
        bool ended;
        const char* event;
    };
    std::deque<StageReceipt> stageReceipts_;
    nr_enemy::Link incomingLink_{};
    Move expiredPlayerStage_{};
    void StageAbandoned(const Move& m,const nr_enemy::Link& link,Id arrival,Id now,signed_stage::Branch branch,const char* reason){
        if(!playerDodges_||!m.spawner||m.ended||!link.run)return;
        if(finisher_presentation::stageFirst||finisher_presentation::ownsDeath)
            finisher_presentation::ledger.Decide({link.hostBoot,link.joinBoot,link.run,link.encounter},m.serial,now,false,reason);
        signed_stage::Trace trace{};trace.Observe({branch,reason},now);
        signed_stage::history.Put(link,m,arrival,now,trace,signed_stage::Name(branch),reason);
    }
    std::array<Id,256> tracedReceived_{};
    void WatchRender(const Move& m,Id now,bool owner){
        if(playerDodges_&&(m.witnessedPair||m.performers||m.ended))
            player_draw::Offer(owner?0:1,{scope_,m.episode,m.serial,m.name,0,m.ended},now);
        if(playerDodges_&&owner&&(m.witnessedPair||m.performers||m.ended))
            player_draw::ownerPartnerWatch.store({scope_,m.episode,m.serial,m.name,now+(m.ended?2000:17000),m.ended});
        if(playerDodges_||victimRoots_)rendered_stage::journal.Watch({scope_,m.serial,m.episode,m.name,m.spawner,m.hostId,
            m.guestId,m.phase.index,m.ordinal,playerDodges_,owner,m.ended,m.witnessedPair||bool(m.performers)||bool(m.runnerReaction),
            victimRoots_&&InfectedSwingStage(m)},now);
    }
    // Runs on both PCs for local and received stages.
    void FightStage(Id scope,const Move& m,bool senderHost,Id at,Id now){
        if(!playerDodges_||!scope||(!m.ended&&!OffensivePair::Leads(m)))return;
        const bool finisher=guest_combat::TerminalMove(m.name)||(m.performers&&terminal_tracks::Matches(
            {m.performers->player.clip,m.performers->infected.clip}));
        fight_owner::book.Stage(scope,{m.spawner,m.ordinal,m.guestId,m.hostId},senderHost,m.episode,finisher,m.ended,at,now,m.name);
    }
    void Engagement(Id scope,const Move& m,bool senderHost,Id at,Id now){
        if(!scope||engaged::state.hostScope!=scope||!m.spawner||!m.episode||
           !infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(m.spawner)))return;
        if(!playerDodges_&&!victimRoots_&&!m.npcAttacks&&!m.witnessedPair)return;
        const bool owner=m.npcAttacks&&m.partnerTarget?!senderHost:senderHost;
        const auto grab=r28_grab::Classify(m.name);
        using S=engaged::Stage;
        S stage=S::Attack;
        if(grab==r28_grab::Phase::Escape)stage=S::Escape;
        else if(m.ended)stage=S::End;
        else if(ValidPlayerDodge(m)||EnemyDirectedDodge(m.name))stage=S::Dodge;
        else if(r28_grab::Holds(grab))stage=S::Hold;
        else if(m.performers&&m.performers->player.role==0&&terminal_tracks::Matches(
            {m.performers->player.clip,m.performers->infected.clip}))stage=S::LethalFinisher;
        else if(RecordedInfectedReaction(m.name))return;
        else if(guest_combat::TerminalMove(m.name))stage=S::Finisher;
        else if(m.performers)stage=S::Pair;
        else if(m.witnessedPair)stage=S::Melee;
        engaged::state.Edge(scope,{m.spawner,m.ordinal,m.guestId,m.hostId},owner,
            (playerDodges_?0u:victimRoots_?2u:4u)+unsigned(!senderHost),m.episode,stage,at,now);
    }
    void TraceStage(const Move& m,Id now,const char* event){
        if(!playerDodges_)return;
        shield_trace::Message(scope_,now,m,event);
        if(stageReceipts_.size()==512)stageReceipts_.pop_front();
        stageReceipts_.push_back({scope_,now,m.serial,m.episode,m.name,m.hostId,m.guestId,m.phase.index,m.ended,event});
    }
    static constexpr unsigned TimingCapability=2,ContactCapability=3,ExtendedContactCapability=4,AuthoredContactCapability=5;
    static constexpr unsigned LocalRunnerHitsCapability=6;
    static constexpr unsigned StalkerCombosCapability=7,StalkerBranchesCapability=8;
    static constexpr unsigned RunnerOpeningFramesCapability=9,RunnerStrikeFramesCapability=10;
    static constexpr unsigned GenericInputFramesCapability=11,SoloStrikeCapability=12,SwingOriginCapability=13,HumanMeleeCapability=14,HumanPairCapability=15,HostHumanAttackCapability=16,SignedStunCapability=17,ThrownStunCapability=18,StockProjectileCapability=19,HostThrownProjectileCapability=20;
    // The signed player channel already binds the two boots, seat, run and encounter.
    // Only Defense advertises this independent capability. Older peers ignore it.
    static constexpr unsigned HoldoutCapability=0xfe;
    struct Holdout {
        enum Phase : unsigned { None, Preparing, Ready, Starting, Finished };
        // The VM keeps its original token across consecutive Hello outages.
        // Only the worker can extend this interval, one verified link at a time.
        Id token{},version{};
        bool paused{};
        bool Includes(Id scope)const{return token&&token<=scope&&scope<=version;}
        unsigned local{},peer{};
        Id goal{},peerGoal{},first{},sent{},released{},emptySince{},frontier{};
        bool reliable{},pendingReply{};
        unsigned acknowledged{};
        // A later phase includes all earlier phases. The low 40 bits keep
        // the old phase and immutable setup goal. Only a negotiated pair
        // also echoes the highest phase it actually received in this room.
        Id Due(Id now,bool periodic=false){
            if(!local||paused)return None;
            if(reliable){
                if(!periodic&&sent&&LocalObservationAge(now,sent)<(acknowledged<local?125u:2000u))return None;
            }else{
                const bool opening=local==Ready||(released&&LocalObservationAge(now,released)<3000);
                if(local>=Starting&&peer==local&&!opening)return None;
                if(sent&&LocalObservationAge(now,sent)<(opening?125u:2000u))return None;
            }
            sent=now;
            return (goal<<8)|local|(reliable?Id{peer}<<40:0);
        }
        void Receive(Id value){
            const auto phase=static_cast<unsigned>(value&255);
            const auto target=(value>>8)&0xffffffff;
            const auto seen=value>>40;
            if(!target||target>INT32_MAX||(peerGoal&&target!=peerGoal)||phase<Preparing||phase>Finished||
               seen>local||(seen&&!reliable))return;
            if(phase>peer){peerGoal=target;peer=phase;sent=0;}
            if(seen>acknowledged)acknowledged=static_cast<unsigned>(seen);
        }
        bool Shared()const{return local>=Starting&&(peer!=None||reliable);}
    } holdout_;
    static constexpr unsigned KneeCapability=0xfc,LegCapability=0xfa,CopyCapability=0xf9;
    unsigned peerKnee_{},peerLeg_{},peerCopies_{}; // NRV2 serial carries sender scope and the last peer scope seen with signed stuns.
    bool kneeAck_{},kneeEcho_{};
    bool offeredHumanMelee_{},peerHumanMelee_{},peerHumanPairs_{},peerHostHumanAttacks_{},peerSignedStun_{},peerThrownStun_{},peerStockProjectile_{},peerHostThrownProjectile_{};
    bool offeredSwingOrigin_{},peerSwingOrigin_{};
    static constexpr unsigned DodgeCatalogueCapability=2; // NRD1 has its own receipt space.
    static constexpr unsigned FreeSwingCapability=3,InfectedFrameCapability=4,WindupFrameCapability=5,KnifeFinishHealthCapability=6;
    static constexpr unsigned ContactFramesCapability=7,DodgeFramesCapability=8,BackHeadStabCapability=9,DodgeCounterFramesCapability=10,DebitFinisherCapability=11,NativePairCapability=12,InfectedLeadCapability=13;
    unsigned peerCapability_{};
    static constexpr unsigned BodyPlacementCapability=14,AssaultDirectorCapability=15,AssaultMemberCapability=16,BystanderCapability=17;
    static constexpr unsigned BystanderTicketCapability=18,WaveTestCapability=19,EncounterRosterCapability=20,BirthTransformCapability=21;
    static constexpr unsigned HostReactionCapability=22,GrabRootsCapability=23,PlayerLayerCapability=24,TerminalRolesCapability=25;
    bool advertisedPlayerLayer_{},advertisedTerminalRoles_{},advertisedRescue_{},peerRescue_{};
    // Independent of the cumulative catalogue. Concurrent features may negotiate separately.
    static constexpr unsigned RescueCapability=0x73,RescueFamiliesCapability=0x74,RescueReadinessCapability=0x75,ChainPlacementCapability=0xa9,LethalContactCapability=0xb6,EscapeRootsCapability=0xb7,ReferenceRequest=0xb8,TerminalFinisherCapability=0xb9,NpcLaunchCapability=0xba,HitVisualCapability=0xbb,HostRescueCapability=0xbc,HitCandidateCapability=0xbd,DeathPoseCapability=0xbe;
    static constexpr unsigned CarryCapability=0xfb, SaveVoiceCapability=0xf0,HoldCheckCapability=0xef, HostageCapability=0xed,ExactSpeechCapability=0xec, SpeechCapability=0xeb, SprintRefitCapability=0xe7, GuestEventCapability=0xe6, GuestHoldCapability=0xd9, RescueApproachCapability=0xd8, EngagementCapability=0xc2;
    static constexpr unsigned GrabMeasurementRequest=0xd6;
    Id askGrab_{},measureGrab_{};
    static constexpr unsigned StagePriorityCapability=0xda,PairedContactCapability=0xe5;
    bool peerEngagement_{},peerStagePriority_{},peerPairedContact_{};
    bool peerLethalContact_{},peerTerminalFinisher_{},peerNpcLaunch_{},peerHitVisuals_{},peerHitCandidates_{},peerDeathPose_{};
    bool peerWantsReference_{};
    bool advertisedChainPlacement_{},peerChainPlacement_{},advertisedEscapeRoots_{},peerEscapeRoots_{};
    bool advertisedRescueFamilies_{},peerRescueFamilies_{};
    bool peerCarry_{},peerSaveVoice_{},peerHoldCheck_{},peerHostage_{},peerExactSpeech_{},peerSpeech_{},peerSprintRefit_{},peerGuestEvent_{},peerGuestHold_{},peerApproachAssist_{},peerHostRescue_{};
    bool advertisedRescueReadiness_{},peerRescueReadiness_{};
    bool advertisedWaveTest_{},advertisedHostReaction_{},advertisedGrabRoots_{};
    bool advertisedPlacement_{},advertisedDirector_{},advertisedMembers_{},advertisedBystander_{},advertisedTicket_{};
    bool NegotiatedPlacement()const{return playerDodges_&&advertisedPlacement_&&peerCapability_>=BodyPlacementCapability;}
    bool hostPlaysStalkerCombos_{};
    bool peerTracksStalkerBranches_{},peerSolo_{},offerSolo_{};
    bool peerRunnerOpeningFrames_{},peerRunnerStrikeFrames_{},peerGenericFrames_{};
    bool PeerCanPlayStalkerStage(const Move& m)const{
        return StalkerStage(m)&&(peerTracksStalkerBranches_||(hostPlaysStalkerCombos_&&
               stalker_swings::LegacyStage(RootName(m),m.phase.index,m.phase.previous,m.name)));
    }
    bool PeerCanPlayContact(const Move& m)const{
        if(peerCapability_<ContactCapability)return false;
        if(peerCapability_>=AuthoredContactCapability)return ValidVictimPhase(m);
        const std::span<const runner_swing::ContactBranches> choices=peerCapability_>=ExtendedContactCapability?
            std::span<const runner_swing::ContactBranches>{runner_swing::RecordedContacts}:runner_swing::OriginalContacts;
        if(m.runnerReaction)return runner_swing::Recorded(m.phase.previous,m.name,m.runnerReaction,choices);
        return runner_swing::Part(m.phase.previous,choices)==runner_swing::ContactPart::FollowThrough;
    }
    std::atomic<bool> defenseArrival_{};
    bool Select(Id scope){
        if(!scope||scope<scope_)return false;
        if(scope!=scope_){
            for(const auto& q:incoming_){
                TraceStage(q.move,q.at,"ignored-scope-changed");
                StageAbandoned(q.move,incomingLink_,q.at,GetTickCount64(),signed_stage::Branch::Preserve,"scope changed before script");
            }
            for(const auto& q:outgoing_)TraceStage(q.move,q.at,"sender-scope-changed");
            offensive_={};ends_={};nextEnd_=0;
            askGrab_=measureGrab_=0;
            scope_=scope;tracedReceived_={};peerSolo_=offerSolo_=false;outgoing_.clear();incoming_.clear();pendingPlayer_={};expiredPlayerStage_={};ack_=received_=capabilityAdvertisedAt_=0;
            peakIncoming_=0;preScriptExpiries_=maxPreScriptAge_=0;advertisedPlacement_=advertisedDirector_=advertisedMembers_=advertisedBystander_=advertisedTicket_=advertisedWaveTest_=false;
            advertisedHostReaction_=advertisedGrabRoots_=advertisedPlayerLayer_=advertisedTerminalRoles_=false;
            advertisedRescue_=peerRescue_=false;
            advertisedRescueFamilies_=peerRescueFamilies_=false;
            peerPairedContact_=peerStagePriority_=peerCarry_=peerSaveVoice_=peerHoldCheck_=peerHostage_=peerExactSpeech_=peerSpeech_=peerSprintRefit_=peerGuestEvent_=peerGuestHold_=peerApproachAssist_=peerEngagement_=peerHostRescue_=false;
            advertisedRescueReadiness_=peerRescueReadiness_=false;
            if(playerDodges_&&grab_replay::enabled)grab_replay::peerScope=0;
            if(playerDodges_&&grab_replay::standingPlayback)grab_replay::standingPeer=0;
            if(playerDodges_&&paired_down::enabled)paired_down::peerScope=0;
            peerWantsReference_=advertisedChainPlacement_=peerChainPlacement_=peerLethalContact_=peerTerminalFinisher_=peerNpcLaunch_=peerHitCandidates_=peerDeathPose_=peerHitVisuals_=advertisedEscapeRoots_=peerEscapeRoots_=false;
            offeredHumanMelee_=peerHumanMelee_=peerHumanPairs_=peerHostHumanAttacks_=peerSignedStun_=peerThrownStun_=peerStockProjectile_=peerHostThrownProjectile_=false;
            offeredSwingOrigin_=peerSwingOrigin_=false;
            if(holdout_.version<scope)holdout_={scope,scope};
            peerKnee_=peerLeg_=peerCopies_=0;kneeAck_=kneeEcho_=false;
            peerCapability_=0;hostPlaysStalkerCombos_=peerTracksStalkerBranches_=peerRunnerOpeningFrames_=peerRunnerStrikeFrames_=peerGenericFrames_=false;defenseArrival_.store(false,std::memory_order_release);
        }
        return true;
    }
    void Expire(std::deque<Queued>& q,Id now){
        while(!q.empty()&&LocalObservationAge(now,q.front().at)>500){
            TraceStage(q.front().move,now,&q==&incoming_?"expired-before-script":"sender-expired-before-ack");
            if(&q==&incoming_&&playerDodges_){
                expiredPlayerStage_=q.front().move;
                if(incomingLink_.host&&q.front().move.spawner&&!q.front().move.ended){
                    ++preScriptExpiries_;
                    maxPreScriptAge_=(std::max)(maxPreScriptAge_,LocalObservationAge(now,q.front().at));
                }
                StageAbandoned(q.front().move,incomingLink_,q.front().at,now,signed_stage::Branch::Expired,"expired before script");
            }
            q.pop_front();
        }
    }
    bool Valid(const Move& m)const{
        return m.serial&&m.episode&&m.episode<=m.serial&&m.name&&
            ((m.spawner&&m.ordinal<128&&m.hostId&&m.guestId)||(playerDodges_&&FreeSwing(m)))&&
            (playerDodges_||!m.precedingSwing);
    }
public:
    explicit Messages(bool victimRoots=false):victimRoots_(victimRoots){}
    explicit Messages(Stream channel):playerDodges_(channel==Stream::PlayerDodges){}
    Move ExpiredPlayerPredecessor(Id scope,const Move& next){
        std::lock_guard guard(lock_);
        const auto& old=expiredPlayerStage_;
        if(!scope||scope!=scope_||!old.serial||old.ended||old.serial>=next.serial||old.phase.index==UINT32_MAX||
           old.phase.index+1!=next.phase.index||old.name!=next.phase.previous||!SameVictimEpisode(old,next))return {};
        return old;
    }
    bool OtherPlayerPaired(Id scope,hits::Target t,Id now){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&offensive_.Holds(t,now);
    }
    std::optional<Move> PendingPlayerStage(Id scope,Id now){
        std::lock_guard guard(lock_);
        if(!playerDodges_||!scope||scope!=scope_||!pendingPlayer_.move.serial||pendingPlayer_.move.serial!=received_||
           now<pendingPlayer_.at||now-pendingPlayer_.at>500)return {};
        return pendingPlayer_.move;
    }
    void FinishPlayerStage(Id scope,Id serial){
        std::lock_guard guard(lock_);
        if(scope==scope_&&serial&&pendingPlayer_.move.serial==serial)pendingPlayer_={};
    }
    // A missed attachment may ask for the existing measured frame. Never ACK,
    // dequeue a move or enable a feature in response to this request.
    void RequestGrabFrame(Id scope,Id serial){
        std::lock_guard guard(lock_);
        if(playerDodges_&&scope&&scope==scope_&&serial==received_&&advertisedChainPlacement_&&peerChainPlacement_)
            askGrab_=serial;
    }
    bool GrabFrameRequested(Id scope,Id serial){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&serial&&measureGrab_==serial&&serial==next_&&
            advertisedChainPlacement_&&peerChainPlacement_&&peerCapability_>=TerminalRolesCapability;
    }
    bool CurrentPlayerStage(Id scope,Id serial){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&serial&&received_==serial;
    }
    bool SupportsNativePairs(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=NativePairCapability;
    }
    void PrepareHoldout(Id scope,Id goal){
        std::lock_guard guard(lock_);
        if(playerDodges_&&goal&&goal<=INT32_MAX&&Select(scope)&&holdout_.Includes(scope)&&!holdout_.local){
            holdout_.local=Holdout::Preparing;holdout_.goal=goal;
        }
    }
    // Called by the worker before publishing a changed version. Keep a
    // verified room even before setup. The first world sample changes the
    // standalone epoch from zero to one without selecting another card.
    void HoldoutLink(Id scope,const nr_enemy::Link& before,const nr_enemy::Link& after,bool following,bool reliable=false,bool pendingReply=false){
        const bool same=before.Same(after)&&before.host==after.host&&before.enabled==after.enabled;
        const bool changed=!same||before.connected!=after.connected;
        const Id next=scope+changed;
        std::lock_guard guard(lock_);
        auto& h=holdout_;
        if(!playerDodges_||h.version>next)return;
        if(!following||!after.enabled||!after.hostBoot||!after.joinBoot||!after.run){h={};return;}
        auto first=before;first.encounter=1;
        const bool entered=!before.encounter&&first.Same(after)&&before.host==after.host&&before.enabled;
        if((!same&&!entered)||!h.Includes(scope))h={next,next};
        else if(changed){h.version=next;h.sent=0;}
        h.paused=!after.connected;
        h.pendingReply=pendingReply;
        if(reliable&&!h.reliable){h.reliable=true;h.sent=0;}
    }
    bool HoldoutSession(Id scope){
        std::lock_guard guard(lock_);
        const auto& h=holdout_;
        return h.Includes(scope)&&(h.reliable||h.pendingReply||h.paused||h.version!=h.token);
    }
    bool HoldoutPaused(Id scope){
        std::lock_guard guard(lock_);
        return holdout_.Includes(scope)&&holdout_.paused&&(holdout_.peer||(holdout_.reliable&&holdout_.local));
    }
    Id HoldoutScope(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&holdout_.Includes(scope)&&holdout_.local?holdout_.token:0;
    }
    bool WaitHoldout(Id scope,bool host,Id now,Id limit,bool fresh=true){
        std::lock_guard guard(lock_);
        auto& h=holdout_;
        if(!playerDodges_||!h.Includes(scope)||!h.local||h.local>=Holdout::Starting)return false;
        if(h.local==Holdout::Preparing){h.first=now;h.sent=0;h.local=Holdout::Ready;}
        // A stale worker sample must not bypass this decision on either the
        // first or a resumed poll. Never leave a departed track sending Ready.
        const bool ready=!h.paused&&fresh&&h.peer>=(host?Holdout::Starting:Holdout::Ready);
        if((h.pendingReply||h.reliable||h.peer||h.paused)&&!ready&&LocalObservationAge(now,h.first)<limit)return true;
        h.local=Holdout::Starting;h.released=now;h.sent=0;
        return false;
    }
    bool PairedHoldout(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&holdout_.Includes(scope)&&holdout_.Shared();
    }
    Id HoldoutGuestGoal(Id scope){
        std::lock_guard guard(lock_);
        const auto& h=holdout_;
        return h.Includes(scope)&&h.Shared()&&h.peer>=Holdout::Ready&&h.peerGoal!=h.goal?h.peerGoal:0;
    }
    void FinishHoldout(Id scope,Id now){
        std::lock_guard guard(lock_);
        auto& h=holdout_;
        if(h.Includes(scope)&&h.local==Holdout::Starting){
            h.local=Holdout::Finished;h.released=now;h.sent=0;
        }
    }
    enum class DefenseResult { Stock, Wait, Complete, Stalled };
    DefenseResult HoldoutProgress(Id scope,Id now,Id births,bool alive,Id limit,bool active=true){
        std::lock_guard guard(lock_);
        auto& h=holdout_;
        if(!h.Includes(scope)||!h.Shared()||h.local!=Holdout::Starting)return DefenseResult::Stock;
        // A signed finish can overtake a local death. Stop requesting groups
        // and poll the live count again after the local move has released it.
        if(h.paused||!active)return DefenseResult::Wait;
        if(h.peer==Holdout::Finished)return alive?DefenseResult::Wait:DefenseResult::Complete;
        // Empty requests and retransmissions are not progress. A live fight
        // or a new contiguous host slot gives the encounter its full budget.
        if(alive||births!=h.frontier||!h.emptySince){
            h.frontier=births;h.emptySince=alive?0:now;
        }
        return h.emptySince&&LocalObservationAge(now,h.emptySince)>=limit?DefenseResult::Stalled:DefenseResult::Stock;
    }

    bool SupportsAssaultDirector(Id scope){
        std::lock_guard guard(lock_);
        return scope && scope==scope_ && playerDodges_ && advertisedDirector_ && peerCapability_>=AssaultDirectorCapability;
    }
    bool SupportsAssaultMembers(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedMembers_&&peerCapability_>=AssaultMemberCapability;
    }
    bool SupportsBystander(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedBystander_&&peerCapability_>=BystanderCapability;
    }
    bool SupportsSolo(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&victimRoots_&&peerSolo_&&offerSolo_;
    }
    bool SupportsWaveTest(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedWaveTest_&&peerCapability_>=WaveTestCapability;
    }
    bool SupportsGrabRoots(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedGrabRoots_&&peerCapability_>=GrabRootsCapability;
    }
    bool SupportsTerminalRoles(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedTerminalRoles_&&peerCapability_>=TerminalRolesCapability;
    }
    bool SupportsStockProjectile(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerStockProjectile_;
    }
    bool SupportsHostThrownProjectile(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerHostThrownProjectile_;
    }
    bool SupportsThrownStun(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerSignedStun_&&peerThrownStun_;
    }
    bool SupportsKnee(Id scope,bool sending=true){
        if(!knee_reaction::enabled)return false;
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerSignedStun_&&kneeAck_&&(!sending||kneeEcho_);
    }
    bool SupportsLeg(Id scope){
        if(!knee_reaction::enabled)return false;
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerSignedStun_&&
               kneeAck_&&kneeEcho_&&peerKnee_&&peerLeg_==peerKnee_;
    }
    // Continue advertising support so an earlier sender can send its
    // ordered format. Incoming offers grant no playback permissions.
    bool SupportsWoundCopies(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerSignedStun_&&
               peerCopies_&&peerCopies_>=peerKnee_;
    }
    bool SupportsSignedStun(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerSignedStun_;
    }
    bool SupportsHumanMelee(Id scope,bool hostVictim=false){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerHumanMelee_&&peerGenericFrames_&&(!hostVictim||peerHostHumanAttacks_);
    }
    bool SupportsHumanPairs(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredHumanMelee_&&peerHumanMelee_&&peerHumanPairs_&&peerGenericFrames_;
    }
    bool SupportsRunnerStagePlacement(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&offeredSwingOrigin_&&peerSwingOrigin_;
    }
    bool SupportsLethalContact(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedChainPlacement_&&peerLethalContact_;
    }
    bool SupportsHitVisuals(Id scope){
        std::lock_guard guard(lock_);return hit_visuals::available&&scope&&scope==scope_&&advertisedChainPlacement_&&peerHitVisuals_;
    }
    bool SupportsPairedContact(Id scope){
        std::lock_guard guard(lock_);return playerDodges_&&scope&&scope==scope_&&peerPairedContact_;
    }
    bool SupportsStagePriority(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&peerStagePriority_;
    }
    bool SupportsEngagement(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&peerEngagement_;
    }
    bool SupportsDeathPose(Id scope){
        std::lock_guard guard(lock_);return playerDodges_&&scope&&scope==scope_&&peerDeathPose_;
    }
    bool SupportsHitCandidates(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&peerHitVisuals_&&peerHitCandidates_;
    }
    bool SupportsNpcLaunch(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedChainPlacement_&&peerNpcLaunch_;
    }
    bool SupportsTerminalFinisher(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedChainPlacement_&&peerLethalContact_&&peerTerminalFinisher_;
    }
    bool PeerWantsReference(Id scope){
        std::lock_guard guard(lock_);
        return scope && scope == scope_ && peerWantsReference_ && advertisedEscapeRoots_ && peerEscapeRoots_ && peerCapability_>=TerminalRolesCapability;
    }
    bool SupportsEscapeRoots(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&advertisedEscapeRoots_&&peerEscapeRoots_&&peerCapability_>=TerminalRolesCapability;
    }
    bool SupportsChainPlacement(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&advertisedChainPlacement_&&peerChainPlacement_&&peerCapability_>=TerminalRolesCapability;
    }
    bool SupportsRescue(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedRescue_&&peerRescue_;
    }
    Id EndedThrough(Id scope,hits::Target target){
        std::lock_guard guard(lock_);
        Id episode{};
        if(scope==scope_)for(const auto& [key,end]:ends_)if(key==target)episode=(std::max)(episode,end);
        return episode;
    }
    bool SupportsCarry(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&peerCarry_&&peerHostage_&&peerStagePriority_;
    }
    bool SupportsHostage(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&peerHostage_;
    }
    bool SupportsHoldCheck(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&peerHoldCheck_&&peerExactSpeech_&&peerSpeech_;
    }
    bool SupportsExactSpeech(Id scope,bool save=false){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&peerSpeech_&&peerExactSpeech_&&(!save||peerSaveVoice_);
    }
    bool SupportsSpeech(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&peerSpeech_;
    }
    bool SupportsGuestEvent(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&peerGuestEvent_&&peerGuestHold_&&peerRescueReadiness_&&advertisedRescueReadiness_;
    }
    bool SupportsGuestHold(Id scope){
        std::lock_guard guard(lock_);
        return scope && scope==scope_ && advertisedRescueReadiness_ && peerRescueReadiness_ && peerGuestHold_;
    }
    bool SupportsSprintRefit(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&peerSprintRefit_;
    }
    bool SupportsRescueApproach(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&peerApproachAssist_&&advertisedRescueReadiness_&&
            peerRescueReadiness_&&playback_options::rescueApproachAssist.load();
    }
    bool SupportsHostRescue(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&advertisedRescueReadiness_&&peerRescueReadiness_&&
            ((peerHostRescue_&&playback_options::rescueHostDecides.load())||
             (peerApproachAssist_&&playback_options::rescueApproachAssist.load()));
    }
    bool SupportsRescueReadiness(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&advertisedRescueReadiness_&&peerRescueReadiness_&&advertisedRescueFamilies_&&peerRescueFamilies_&&advertisedRescue_&&peerRescue_;
    }
    bool SupportsRescueFamilies(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&advertisedRescue_&&peerRescue_&&advertisedRescueFamilies_&&peerRescueFamilies_;
    }
    bool SupportsPlayerLayer(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedPlayerLayer_&&peerCapability_>=PlayerLayerCapability;
    }
    bool SupportsHostClickerReactions(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedHostReaction_&&peerCapability_>=HostReactionCapability;
    }
    bool SupportsBirthTransform(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedWaveTest_&&peerCapability_>=BirthTransformCapability;
    }
    bool SupportsEncounterRoster(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedWaveTest_&&peerCapability_>=EncounterRosterCapability;
    }
    bool SupportsBystanderTicket(Id scope){
        std::lock_guard guard(lock_);return scope&&scope==scope_&&advertisedTicket_&&peerCapability_>=BystanderTicketCapability;
    }
    bool SupportsBodyPlacement(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&NegotiatedPlacement();
    }
    bool SupportsFreeSwing(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=FreeSwingCapability;
    }
    bool SupportsRunnerContacts(Id scope,const Move* contact=nullptr){
        std::lock_guard guard(lock_);
        return scope&&scope_==scope&&peerCapability_>=ContactCapability&&(!contact||PeerCanPlayContact(*contact));
    }
    bool SupportsInfectedFrames(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=InfectedFrameCapability;
    }
    bool SupportsKnifeFinishHealth(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=KnifeFinishHealthCapability;
    }
    bool SupportsWindupFrames(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=WindupFrameCapability;
    }
    bool SupportsContactFrames(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=ContactFramesCapability;
    }
    bool SupportsDodgeFrames(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=DodgeFramesCapability;
    }
    bool SupportsDebitFinishers(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=DebitFinisherCapability;
    }
    bool SupportsDodgeCounterFrames(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=DodgeCounterFramesCapability;
    }
    bool SupportsBackHeadStab(Id scope){
        std::lock_guard guard(lock_);
        return playerDodges_&&scope&&scope==scope_&&peerCapability_>=BackHeadStabCapability;
    }
    bool SupportsRunnerOpeningFrames(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&peerRunnerOpeningFrames_;
    }
    bool SupportsRunnerStrikeFrames(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&peerRunnerStrikeFrames_;
    }
    bool SupportsGenericInputFrames(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&peerGenericFrames_;
    }
    bool SupportsLocalRunnerHits(Id scope){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&peerCapability_>=LocalRunnerHitsCapability;
    }
    bool HostPlaysStalkerCombos(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&hostPlaysStalkerCombos_;
    }
    bool TracksStalkerBranches(Id scope){
        std::lock_guard guard(lock_);
        return scope&&scope==scope_&&peerTracksStalkerBranches_;
    }
    bool CanPublishStalkerStage(Id scope,const Move& move){
        std::lock_guard guard(lock_);
        return victimRoots_&&scope&&scope==scope_&&PeerCanPlayStalkerStage(move);
    }
    std::atomic<Id> wireSent{},wireAccepted{},wireAcknowledged{};
    std::string StageReceiptsJson(){
        decltype(stageReceipts_) receipts;
        {std::lock_guard guard(lock_);receipts=stageReceipts_;}
        std::string json="[";
        for(const auto& r:receipts){
            if(json.size()>1)json+=',';
            json+="{\"scope\":"+std::to_string(r.scope)+",\"tick\":"+std::to_string(r.tick)+
                ",\"wireSerial\":"+std::to_string(r.serial)+",\"episode\":"+std::to_string(r.episode)+
                ",\"phase\":"+std::to_string(r.phase)+",\"move\":\""+std::to_string(r.name)+
                "\",\"hostId\":"+std::to_string(r.host)+",\"guestId\":"+std::to_string(r.guest)+
                ",\"ended\":"+(r.ended?"true":"false")+",\"event\":\""+r.event+"\"}";
        }
        return json+"]";
    }
    bool TakeDefenseArrival(){
        return defenseArrival_.load(std::memory_order_acquire)&&defenseArrival_.exchange(false,std::memory_order_acq_rel);
    }
    Id Publish(Id scope,Id now,Move m,Id* wireSerial=nullptr){
        if(wireSerial)*wireSerial=0;
        history_log::Batch publication;
        std::lock_guard guard(lock_);if(!Select(scope))return false;Expire(outgoing_,now);
        if(m.knifeEdge){
            if(!playerDodges_||!NegotiatedRunnerStage(scope)||(!m.ended&&m.phase.index))m.knifeEdge.reset();
            else if(!ValidKnifePayload(m))return 0;
        }
        if(m.humanVictimClip&&(!m.humanAttackerClip||!peerHostHumanAttacks_))return 0;
        if(m.humanAttackerClip&&(!victimRoots_||!offeredHumanMelee_||!peerHumanMelee_||!peerGenericFrames_||!ValidVictimPhase(m)))return 0;
        if(m.swingOrigin){
            if(!victimRoots_||!offeredSwingOrigin_||!peerSwingOrigin_)m.swingOrigin.reset();
            else if(m.solo||!TimedRunnerSwing(m)||!m.swingOrigin->Valid())return 0;
        }
        if(m.solo&&(!victimRoots_||!peerSolo_||!offerSolo_||!ValidVictimPhase(m)))return 0;
        if(m.performers&&(!playerDodges_||peerCapability_<(m.performers->player.role?InfectedLeadCapability:NativePairCapability)||!ValidPerformers(*m.performers,m.name)))return 0;
        if(m.partnerRelative){
            if(!NegotiatedPlacement()){m.partnerRelative.reset();m.inputBasis.reset();}
            else if(!m.performers||!m.witnessedPair||m.ended||!m.partnerRelative->ValidFor(m.phase.index))return 0;
        }
        if(m.partnerRelative&&(m.startFrame||m.windupFrames||m.contactFrames)){
            if(!m.inputBasis||!r97_commands::ValidRoot(*m.inputBasis))return 0;
        }else m.inputBasis.reset();
        if(m.contactFrames){
            if(victimRoots_){
                if(peerGenericFrames_){
                    if(!UsableNpcInputFrames(m))return 0;
                }else{
                    if(!ValidRunnerInputFrames(m))return 0;
                    if(!(m.phase.index?peerRunnerStrikeFrames_:peerRunnerOpeningFrames_))m.contactFrames.reset();
                }
            }else{
                if(!playerDodges_||!ValidContactFrames(m)||(!PlayerMeleeName(m.name)&&!peerPairedContact_))return 0;
                const auto needed=DodgeCounterStage(m)?DodgeCounterFramesCapability:
                                  EnemyDirectedDodge(m.name)?DodgeFramesCapability:ContactFramesCapability;
                if(peerCapability_<needed)m.contactFrames.reset();
            }
        }
        if(m.windupFrames){
            if(!playerDodges_||!ValidWindup(m))return 0;
            if(peerCapability_<WindupFrameCapability)m.windupFrames.reset();
        }
        if(m.startFrame){
            if(!playerDodges_||!m.witnessedPair||m.ended||m.npcAttacks||m.partnerTarget||EnemyDirectedDodge(m.name)||!infected_melee_frame::Valid(*m.startFrame))return 0;
            if(peerCapability_<InfectedFrameCapability)m.startFrame.reset();
        }
        if(playerDodges_&&(!m.spawner||m.precedingSwing)&&peerCapability_<FreeSwingCapability)return 0;
        if(playerDodges_&&DebitFinisher(m)&&peerCapability_<DebitFinisherCapability)return 0;
        if(playerDodges_&&peerCapability_<BackHeadStabCapability&&
           (m.name==BackHeadStabFinisher||m.phase.root==BackHeadStabFinisher||m.phase.previous==BackHeadStabFinisher))return 0;
        if(victimRoots_&&!m.solo&&StalkerTellInPhase(m)&&!PeerCanPlayStalkerStage(m))return 0;
        // An older peer cannot ACK these authored evasions. Keep its reliable
        // queue available for ordinary melee and the original dodge catalogue.
        if(playerDodges_&&peerCapability_<DodgeCatalogueCapability&&
           (AdditionalContextualDodge(m.name)||AdditionalContextualDodge(m.phase.root)||AdditionalContextualDodge(m.phase.previous)))return 0;
        if(m.runnerReaction||(victimRoots_&&(runner_swing::Part(m.name)!=runner_swing::ContactPart::Other||
                                             runner_swing::Part(m.phase.previous)!=runner_swing::ContactPart::Other))){
            if(!victimRoots_||!PeerCanPlayContact(m)||!ValidVictimPhase(m))return 0;
        }
        if(victimRoots_&&m.playedMs&&!ValidVictimPhase(m))return 0;
        if(victimRoots_&&(StandingGrab(m.name)||StandingGrab(m.phase.root)||StandingGrab(m.phase.previous))&&!ValidVictimPhase(m))return 0;
        if(victimRoots_&&ClickerFrenzy(m.name)&&(!m.npcAttacks||m.witnessedPair||m.alignment||m.phase!=AttackPhase{}||
           (!m.ended&&m.playedMs)||(m.ended&&m.partnerTarget)))return 0;
        if(m.episode){
            const auto pending=std::find_if(outgoing_.rbegin(),outgoing_.rend(),[&](const Queued& item){
                return item.move.episode==m.episode;
            });
            if(pending!=outgoing_.rend()){
                const auto& last=pending->move;
                const bool next=Phased()&&last.witnessedPair==m.witnessedPair&&SameVictimEpisode(last,m)&&last.phase.index!=UINT32_MAX&&
                    m.phase.index==last.phase.index+1&&m.phase.previous==last.name&&!last.ended;
                const bool timed=playerDodges_||(victimRoots_&&(ClickerFrenzy(m.name)||TimedRunnerSwing(m)));
                if((timed&&last.ended&&m.ended&&last.playedMs!=m.playedMs)||(!next&&!SameSignedMove(last,m))||now<pending->at||(last.ended&&!m.ended))return 0;
                if(!next){
                    if(last.ended||(!m.ended&&(!pending->sent||now==pending->at))){
                        if(wireSerial)*wireSerial=last.serial;
                        return m.episode;
                    }
                    // Keep each distinct victim phase until the receiver acknowledges it.
                    if(pending->sent&&!(Phased()&&m.ended))outgoing_.erase(std::prev(pending.base()));
                }
            }
        }
        m.serial=++next_;if(!m.episode)m.episode=m.serial;
        if(!Valid(m)||(playerDodges_&&!ValidPlayerAction(m))||(!Phased()&&m.phase!=AttackPhase{})||outgoing_.size()>=32)return 0;
        Engagement(scope,m,true,now,now);
        FightStage(scope,m,fight_owner::localHost.load(),now,now);
        outgoing_.push_back({m,now,0});
        knee_reaction::OwnershipScan::Arrival({scope,m.spawner,m.ordinal,m.hostId,m.guestId});
        if(wireSerial)*wireSerial=m.serial;
        if(playerDodges_||victimRoots_)if(const auto note=host_motion::offered.load())
            note(scope_,m.spawner,m.ordinal,m.hostId,m.guestId,m.serial,true,m.ended);
        if(playerDodges_&&prototype_decisions::bundle.load()>=8&&!m.ended&&RecordedInfectedReaction(m.name))
            signed_stage::history.FlinchStage(scope_,m,0);
        RecordSignedTrace(m,now,true,scope_,playerDodges_,victimRoots_);WatchRender(m,now,true);TraceStage(m,now,"published");return m.episode;
    }
    struct Load {std::size_t depth{},peakIncoming{};Id oldest{},expiries{},maxExpiredAge{};};
    Load IncomingLoad(Id scope){
        std::lock_guard guard(lock_);
        Load load{};
        if(scope!=scope_)return load;
        load.peakIncoming=std::exchange(peakIncoming_,incoming_.size());
        load.expiries=std::exchange(preScriptExpiries_,0);
        load.maxExpiredAge=std::exchange(maxPreScriptAge_,0);
        for(const auto& q:incoming_){
            ++load.depth;
            if(!load.oldest||q.at<load.oldest)load.oldest=q.at;
        }
        return load;
    }
    static bool TargetsLife(const Move& m,const hits::Target& t){
        return !m.ended&&m.spawner==t.spawner&&m.ordinal==t.occurrence&&m.hostId==t.hostId&&m.guestId==t.guestId;
    }
    bool WoundConflict(Id scope,Id serviceTick,const hits::Target& t,bool* busy=nullptr,std::array<Id,2>* wires=nullptr){
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard){if(busy)*busy=true;return true;}
        if(!scope||scope!=scope_)return false;
        if(wires)*wires={received_,next_};
        // Only the consumer retires queued work, even across the 500 ms edge.
        const auto match=[&](const Queued& q){return q.move.serial&&TargetsLife(q.move,t);};
        return offensive_.Holds(t,serviceTick)||match(pendingPlayer_)||
               std::any_of(incoming_.begin(),incoming_.end(),match)||std::any_of(outgoing_.begin(),outgoing_.end(),match);
    }
    template<class Finisher>
    std::optional<bool> QueuedHostFinisher(Id scope,Id now,const nr_enemy::Key& key,Id peer,Finisher finisher){
        // Called from the book while native and network work can overlap. A busy queue
        // yields an unknown observation. Reading it never drains or renews a stage.
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard)return {};
        if(!playerDodges_||scope!=scope_||!incomingLink_.host||incomingLink_.run!=key.run||
           incomingLink_.encounter!=key.encounter)return false;
        return std::any_of(incoming_.begin(),incoming_.end(),[&](const Queued& queued){
            const auto& move=queued.move;
            return !move.ended&&move.spawner==key.spawner&&move.ordinal==key.occurrence&&move.hostId==key.id&&
                   move.guestId==peer&&LocalObservationAge(now,queued.at)<=500&&finisher(move);
        });
    }
    bool Take(Id scope,Id now,Move& m,Id* observedAt=nullptr,StageOrder* first=nullptr,bool* playerAttacks=nullptr){
        std::lock_guard guard(lock_);if(!Select(scope))return false;Expire(incoming_,now);
        if(incoming_.empty())return false;
        if(first)*first=incoming_.front().first;
        if(playerAttacks)*playerAttacks=incoming_.front().bystanderPlayerAttacks;
        m=incoming_.front().move;if(observedAt)*observedAt=incoming_.front().at;incoming_.pop_front();return true;
    }
    template<PlayerCatalogue catalogue=PlayerCatalogue::Paired,class Sign,class Tx>
    void Send(const nr_enemy::Link& link,Id scope,Id now,Sign& sign,Tx& tx,
                                           bool advertiseCapabilities=false,bool advertiseRunnerContacts=false,
                                           bool advertiseExtendedContacts=false,bool advertiseAuthoredContacts=false,
                                           bool advertiseLocalRunnerHits=false,bool advertiseStalkerCombos=false,
                                           bool advertiseStalkerBranches=false,bool advertiseRunnerOpeningFrames=false,
                                           bool advertiseRunnerStrikeFrames=false,bool advertiseGenericFrames=false,bool advertiseSolo=false,
                                           bool advertiseSwingOrigin=false){
        if(!link.Fresh(now))return;
        if(Phased())rendered_stage::journal.Route(scope,link.hostBoot,link.joinBoot,link.run,link.encounter);
        Id holdout{};
        Id ack{},age{},grab{},kneeOffer{};Move move{};bool sendCapability=false,peerRunnerTiming=false,localRunnerHits=false,peerPriority=false;
        {std::lock_guard guard(lock_);if(!Select(scope))return;Expire(outgoing_,now);ack=std::exchange(ack_,0);
         if constexpr(catalogue>=PlayerCatalogue::IncludeEscapeRoots)
             if(playerDodges_&&advertiseCapabilities)
                 holdout=holdout_.Due(now,!capabilityAdvertisedAt_||LocalObservationAge(now,capabilityAdvertisedAt_)>=2000);
         if(askGrab_&&askGrab_==received_)grab=std::exchange(askGrab_,0);
         peerPriority=peerStagePriority_;
         peerRunnerTiming=peerCapability_>=TimingCapability;
         // P1 offers first. P2 confirms only after it has selected local damage.
         localRunnerHits=advertiseLocalRunnerHits&&(link.host||peerCapability_>=LocalRunnerHitsCapability);
         if((victimRoots_||playerDodges_)&&advertiseCapabilities&&(!capabilityAdvertisedAt_||LocalObservationAge(now,capabilityAdvertisedAt_)>=2000)){
             sendCapability=true;capabilityAdvertisedAt_=now;
             if constexpr(catalogue>=PlayerCatalogue::IncludeBodyPlacement)advertisedPlacement_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeAssaultDirector)advertisedDirector_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeAssaultMembers)advertisedMembers_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeBystanderPair)advertisedBystander_=playerDodges_;
             if(advertiseGenericFrames&&victimRoots_){
                 offeredHumanMelee_=true;
                 if(knee_reaction::enabled&&scope<=UINT32_MAX){
                     kneeEcho_=peerKnee_&&peerSignedStun_;
                     kneeOffer=(scope<<32)|(kneeEcho_?peerKnee_:0);
                 }
             }
             if(advertiseSolo&&victimRoots_)offerSolo_=true;
             if(advertiseSwingOrigin&&victimRoots_)offeredSwingOrigin_=true;
             if constexpr(catalogue>=PlayerCatalogue::IncludeWaveTest)advertisedWaveTest_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeHostReaction)advertisedHostReaction_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeGrabRoots)advertisedGrabRoots_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludePlayerLayer)advertisedPlayerLayer_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeTerminalRoles)advertisedTerminalRoles_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeEscapeRoots)advertisedEscapeRoots_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeTerminalRoles)advertisedRescue_=advertisedChainPlacement_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeRescueFamilies)advertisedRescueFamilies_=playerDodges_;
             if constexpr(catalogue>=PlayerCatalogue::IncludeRescueReadiness)advertisedRescueReadiness_=playerDodges_;
        if constexpr(catalogue>=PlayerCatalogue::IncludeBystanderTicket)advertisedTicket_=playerDodges_;
         }
         if(!outgoing_.empty()){
             auto& head=outgoing_.front();
             if(!head.sent||LocalObservationAge(now,head.sent)>=35){head.sent=now;move=head.move;age=LocalObservationAge(now,head.at);}
         }}
        auto emit=[&](unsigned receipt,const Move& m){
            nr_enemy::pose::Out w;w.bytes.reserve(128);w.Put(playerDodges_?0x3144524e:victimRoots_?0x3256524e:0x344d524e,4);w.Put(playerDodges_?((m.partnerRelative?7:m.performers?6:5)+(m.knifeEdge?3:0)):victimRoots_?(m.humanVictimClip?8:m.humanAttackerClip?7:m.swingOrigin?6:m.solo?5:4):3,1);w.Put(link.host,1);w.Put(receipt,1);w.Put(receipt?0:age/4,1);
            w.Put(link.hostBoot,8);w.Put(link.joinBoot,8);w.Put(link.run,4);w.Put(link.encounter,4);w.Put(m.serial,8);
            if(!receipt){w.Put(m.spawner,8);w.Put(m.ordinal,2);w.Put(m.npcAttacks,1);w.Put(unsigned(m.partnerTarget)|(unsigned(m.ended)<<1)|(unsigned(m.witnessedPair)<<2)|(unsigned(m.phase.index!=0)<<3)|(unsigned(m.precedingSwing!=0)<<4)|(unsigned(m.startFrame.has_value())<<5)|(unsigned(m.windupFrames.has_value())<<6)|(unsigned(m.contactFrames.has_value())<<7),1);
                const bool timed=playerDodges_||(victimRoots_&&(ClickerFrenzy(m.name)||(peerRunnerTiming&&TimedRunnerSwing(m))));
                w.Put(m.hostId,8);w.Put(m.guestId,8);w.Put(m.name,8);
                const Id nativeAge=peerPriority&&playerDodges_&&!link.host&&!receipt&&m.witnessedPair&&!m.ended&&
                    m.nativeStart&&m.nativeStart<=now&&now-m.nativeStart<15000?(now-m.nativeStart+1)<<32:0;
                w.Put(nativeAge|(timed?m.playedMs:m.alignment),8);w.Put(m.episode,8);
                if(m.humanAttackerClip)w.Put(m.humanAttackerClip,8);
                if(m.humanVictimClip)w.Put(*m.humanVictimClip,8);
                if(m.knifeEdge){
                    w.Put(m.knifeEdge->components,1);
                    for(auto gen:m.knifeEdge->generations)w.Put(gen,4);
                    for(const auto* pose:{&m.knifeEdge->infected,&m.knifeEdge->playerRelative}){
                        for(unsigned i=0;i<3;++i)w.F32(pose->position[i]);
                        for(float q:pose->rotation)w.F32(q);
                    }
                }
                if(m.swingOrigin){
                    const auto& origin=*m.swingOrigin;
                    w.Put(origin.infectedGeneration,4);w.Put(origin.defenderGeneration,4);
                    for(float x:origin.world.position)w.F32(x);
                    for(float x:origin.world.rotation)w.F32(x);
                }
                if(m.solo){const auto& s=*m.solo;
                    w.Put(s.clip,8);w.Put(s.observedAt,8);w.Put(s.sequence,8);w.Put(s.step,4);w.Put(s.context,4);
                    w.Put(s.previousGeneration,4);w.Put(s.actionGeneration,4);w.Put(s.bodyGeneration,4);w.Put(s.hasDefender,1);
                }
                if(m.performers){
                    for(const auto& p:{m.performers->player,m.performers->infected}){
                        w.Put(p.move,8);w.Put(p.clip,8);w.Put(p.generation,4);w.Put(p.role,1);
                    }
                }
                if(m.partnerRelative){
                    const auto& anchor=*m.partnerRelative;
                    w.Put(anchor.firstPhase,4);w.Put(anchor.playerBodyGeneration,4);w.Put(anchor.infectedBodyGeneration,4);
                    for(unsigned i=0;i<3;++i)w.F32(anchor.relative.position[i]);
                    for(float x:anchor.relative.rotation)w.F32(x);
                    w.Put(anchor.proofOf,8);
                    if(m.inputBasis){
                        for(unsigned i=0;i<3;++i)w.F32(m.inputBasis->position[i]);
                        for(float x:m.inputBasis->rotation)w.F32(x);
                    }
                }
                if(Phased()&&m.phase.index){w.Put(m.phase.root,8);w.Put(m.phase.previous,8);w.Put(m.phase.index,4);}
                if(playerDodges_&&m.precedingSwing)w.Put(m.precedingSwing,8);
                if(victimRoots_&&m.runnerReaction)w.Put(m.runnerReaction,8);
                const auto frame=[&](const infected_melee_frame::Frame& f){for(float x:f.position)w.F32(x);w.F32(f.yaw);};
                if(m.startFrame)frame(*m.startFrame);
                if(m.windupFrames){frame(m.windupFrames->first);frame(m.windupFrames->second);}
                if(m.contactFrames)for(const auto* pose:{&m.contactFrames->primary,&m.contactFrames->secondary}){
                    for(float x:pose->position)w.F32(x);
                    for(float x:pose->rotation)w.F32(x);
                }}
            const auto mac=sign(std::span<const std::uint8_t>(w.bytes));w.bytes.insert(w.bytes.end(),mac.begin(),mac.end());
            const bool sent=tx(std::span<const std::uint8_t>(w.bytes));
            if(sent&&!receipt)++wireSent;
            if(sent&&!receipt&&(playerDodges_||victimRoots_))
                melee_trace::Control(melee_trace::BracketSend,playerDodges_?1:0,m.serial,scope,link.host);
        };
        // Keep each older advertisement visible to mixed-version peers.
        if(sendCapability){
            Move capability{};capability.serial=1;
            if constexpr(catalogue>=PlayerCatalogue::IncludeWaveTest)if(playerDodges_)emit(WaveTestCapability,capability);
            if constexpr(catalogue>=PlayerCatalogue::IncludeWaveTest)if(playerDodges_)emit(EncounterRosterCapability,capability);
            if constexpr(catalogue>=PlayerCatalogue::IncludeWaveTest)if(playerDodges_)emit(BirthTransformCapability,capability);
            if constexpr(catalogue>=PlayerCatalogue::IncludeHostReaction)if(playerDodges_)emit(HostReactionCapability,capability);
            if constexpr(catalogue>=PlayerCatalogue::IncludeGrabRoots)if(playerDodges_)emit(GrabRootsCapability,capability);
            if constexpr(catalogue>=PlayerCatalogue::IncludePlayerLayer)if(playerDodges_)emit(PlayerLayerCapability,capability);
            if constexpr(catalogue>=PlayerCatalogue::IncludeTerminalRoles)if(playerDodges_)emit(TerminalRolesCapability,capability);
            if constexpr(catalogue>=PlayerCatalogue::IncludeTerminalRoles)if(playerDodges_){
                emit(RescueCapability,capability);
                if constexpr(catalogue>=PlayerCatalogue::IncludeRescueFamilies)emit(RescueFamiliesCapability,capability);
                if constexpr(catalogue>=PlayerCatalogue::IncludeRescueReadiness)emit(RescueReadinessCapability,capability);
                emit(ChainPlacementCapability,capability);
                if(grab_replay::enabled)emit(grab_replay::Capability,capability);
                if(grab_replay::standingPlayback)emit(grab_replay::StandingCapability,capability);
                if(paired_down::enabled)emit(paired_down::Capability,capability);
                emit(LethalContactCapability,capability);
                emit(DeathPoseCapability,capability);
                emit(TerminalFinisherCapability,capability);
                emit(NpcLaunchCapability,capability);
                if(hit_visuals::available){emit(HitVisualCapability,capability);emit(HitCandidateCapability,capability);}
                if constexpr(catalogue>=PlayerCatalogue::IncludeEscapeRoots){
                    emit(StagePriorityCapability,capability);
                    emit(PairedContactCapability,capability);
                    if(engaged::enabled)emit(EngagementCapability,capability);
                    emit(EscapeRootsCapability,capability);
                    emit(GuestHoldCapability,capability);
                    emit(GuestEventCapability,capability);
                    emit(SpeechCapability,capability);
                    emit(ExactSpeechCapability,capability);
                    emit(HostageCapability,capability);
                    emit(CarryCapability,capability);
                    emit(HoldCheckCapability,capability);
                    emit(SaveVoiceCapability,capability);
                    if(engaged::enabled)emit(pair_direction::Capability,capability);
                    if(playback_options::rescueApproachAssist.load()){
                        emit(RescueApproachCapability,capability);
                        emit(SprintRefitCapability,capability);
                    }
                    if(playback_options::rescueHostDecides.load())emit(HostRescueCapability,capability);
                    if(standalone::playback_options::reference.load())emit(ReferenceRequest,capability);
                }
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeBystanderTicket){
                if(playerDodges_)emit(BystanderTicketCapability,capability);
            }
             if constexpr(catalogue>=PlayerCatalogue::IncludeBystanderPair){
                if(playerDodges_)emit(BystanderCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeAssaultMembers){
                 if(playerDodges_)emit(AssaultMemberCapability,capability);
             }
             if constexpr(catalogue>=PlayerCatalogue::IncludeAssaultDirector){
                if(playerDodges_)emit(AssaultDirectorCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeBodyPlacement){
                if(playerDodges_)emit(BodyPlacementCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeInfectedLead){
                if(playerDodges_)emit(InfectedLeadCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeNativePairs){
                if(playerDodges_)emit(NativePairCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeDebitFinishers){
                if(playerDodges_)emit(DebitFinisherCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeDodgeCounterFrames){
                if(playerDodges_)emit(DodgeCounterFramesCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeBackHeadStab){
                if(playerDodges_)emit(BackHeadStabCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeDodgeFrames){
                if(playerDodges_)emit(DodgeFramesCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeContactFrames){
                if(playerDodges_)emit(ContactFramesCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeKnifeFinishHealth){
                if(playerDodges_)emit(KnifeFinishHealthCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeWindupFrames){
                if(playerDodges_)emit(WindupFrameCapability,capability);
            }
            if constexpr(catalogue>=PlayerCatalogue::IncludeInfectedFrames){
                if(playerDodges_)emit(InfectedFrameCapability,capability);
            }
            if constexpr(catalogue!=PlayerCatalogue::Paired){
                if(playerDodges_)emit(FreeSwingCapability,capability);
            }
            emit(playerDodges_?DodgeCatalogueCapability:TimingCapability,capability);
            if(victimRoots_&&link.host&&advertiseStalkerCombos)emit(StalkerCombosCapability,capability);
            if(victimRoots_&&advertiseStalkerBranches)emit(StalkerBranchesCapability,capability);
            if(victimRoots_&&advertiseRunnerOpeningFrames)emit(RunnerOpeningFramesCapability,capability);
            if(victimRoots_&&advertiseRunnerStrikeFrames)emit(RunnerStrikeFramesCapability,capability);
            if(victimRoots_&&advertiseSolo)emit(SoloStrikeCapability,capability);
            if(victimRoots_&&advertiseSwingOrigin)emit(SwingOriginCapability,capability);
            if(victimRoots_&&advertiseGenericFrames){emit(GenericInputFramesCapability,capability);emit(HumanMeleeCapability,capability);emit(HumanPairCapability,capability);emit(HostHumanAttackCapability,capability);emit(SignedStunCapability,capability);emit(ThrownStunCapability,capability);emit(StockProjectileCapability,capability);emit(HostThrownProjectileCapability,capability);
                if(kneeOffer){Move offer{};offer.serial=kneeOffer;emit(KneeCapability,offer);emit(LegCapability,offer);emit(CopyCapability,offer);}}
            if(victimRoots_&&advertiseRunnerContacts){
                emit(ContactCapability,capability);
                if(advertiseExtendedContacts){
                    emit(ExtendedContactCapability,capability);
                    if(advertiseAuthoredContacts)emit(AuthoredContactCapability,capability);
                    if(advertiseAuthoredContacts&&localRunnerHits)emit(LocalRunnerHitsCapability,capability);
                }
            }
        }
        if(holdout){Move offer{};offer.serial=holdout;emit(HoldoutCapability,offer);}
        if(grab){Move request{};request.serial=grab;emit(GrabMeasurementRequest,request);}
        if(ack){Move receipt{};receipt.serial=ack;emit(1,receipt);}if(move.serial)emit(0,move);
    }
    template<class Verify> bool Receive(std::span<const std::uint8_t> b,const nr_enemy::Link& link,Id scope,Id now,Verify& verify){
        if(!(playerDodges_?DodgeMarker(b):victimRoots_?RootMarker(b):Marker(b)))return false;
        // A contact adds two 28-byte poses. A phase and a free-opening ID cannot coexist.
        // R159: a signed runner reaction phase can also carry its own two inputs (208 bytes).
        const bool knifeEdge=playerDodges_&&b.size()>4&&b[4]>=8&&b[4]<=10;
        if(knifeEdge&&(b.size()<124+KnifeEdge::Bytes||!NegotiatedRunnerStage(scope)))return true;
        const unsigned format=b.size()>4?b[4]-(knifeEdge?3u:0u):0;
        const bool placement=playerDodges_&&format==7;
        if(placement&&b.size()<124+42+paired_body::WireBytes)return true;
        const bool extended=playerDodges_&&b.size()>42&&(format==6||placement);
        const bool inputBasis=placement&&(b[51]&0xe0u);
        const bool solo=victimRoots_&&b.size()>4&&b[4]==5;
        if(solo&&b.size()!=144+SoloStrike::Bytes)return true;
        const bool swingOrigin=victimRoots_&&b.size()>4&&b[4]==6;
        if(swingOrigin&&b.size()<124+SwingOrigin::Bytes)return true;
        const bool hostHuman=victimRoots_&&format==8;
        const bool human=victimRoots_&&(format==7||hostHuman);
        if(human&&(b.size()<(hostHuman?140u:132u)||hostHuman==link.host))return true;
        const auto bodySize=b.size()-(hostHuman?16u:human?8u:0u)-(knifeEdge?KnifeEdge::Bytes:0u)-(swingOrigin?SwingOrigin::Bytes:0u)-(solo?SoloStrike::Bytes:0u)-(extended?42u:0u)-(placement?paired_body::WireBytes:0u)-(inputBasis?28u:0u);
        const bool contactSize=(victimRoots_&&(bodySize==180||bodySize==200||bodySize==208))||(playerDodges_&&(bodySize==180||bodySize==188||bodySize==196||
                                               bodySize==200||bodySize==204||bodySize==216));
        if(!link.Fresh(now)||(!contactSize&&bodySize!=72&&bodySize!=124&&(!Phased()||bodySize!=144)&&
           (!playerDodges_||(bodySize!=132&&bodySize!=140&&bodySize!=148&&bodySize!=160&&bodySize!=176))&&(!victimRoots_||bodySize!=152)))return true;
        const auto payload=b.first(b.size()-32);if(!verify(payload,b.last(32)))return true;
        nr_enemy::pose::In r{payload};r.Get(4);
        if(r.Get(1)!=(playerDodges_?((placement?7u:extended?6u:5u)+(knifeEdge?3u:0u)):victimRoots_?(hostHuman?8u:human?7u:swingOrigin?6u:solo?5u:4u):3u)||r.Get(1)!=static_cast<unsigned>(!link.host))return true;
        const auto receipt=r.Get(1),age=r.Get(1)*4;
        const bool kneeOffer=victimRoots_&&knee_reaction::enabled&&(receipt==KneeCapability||receipt==LegCapability||receipt==CopyCapability);
        const auto lastSupported=victimRoots_?HostThrownProjectileCapability:(playerDodges_?TerminalRolesCapability:1u);
        if(((knifeEdge||swingOrigin||human)&&receipt)||(extended&&(!link.host||receipt)))return true;
        const bool grabRequest=playerDodges_&&receipt==GrabMeasurementRequest;
        const bool rescueCapability=playerDodges_&&receipt==RescueCapability;
        const bool rescueFamilies=playerDodges_&&receipt==RescueFamiliesCapability;
        const bool holdout=playerDodges_&&receipt==HoldoutCapability;
        const bool carryCapability=playerDodges_&&receipt==CarryCapability;
        const bool direction=playerDodges_&&receipt==pair_direction::Capability;
        const bool hostageCapability=playerDodges_&&receipt==HostageCapability;
        const bool exactSpeech=playerDodges_&&(receipt==SaveVoiceCapability||receipt==ExactSpeechCapability||receipt==HoldCheckCapability);
        const bool speechCapability=playerDodges_&&receipt==SpeechCapability;
        const bool guestEvent=playerDodges_&&receipt==GuestEventCapability;
        const bool guestHold=playerDodges_&&receipt==GuestHoldCapability;
        const bool sprintRefit=playerDodges_&&receipt==SprintRefitCapability;
        const bool approachAssist=playerDodges_&&receipt==RescueApproachCapability;
        const bool hostRescue=playerDodges_&&receipt==HostRescueCapability;
        const bool rescueReadiness=playerDodges_&&receipt==RescueReadinessCapability;
        const bool referenceRequest=playerDodges_&&receipt==ReferenceRequest;
        const bool escapeCapability=playerDodges_&&receipt==EscapeRootsCapability;
        const bool standingBite=playerDodges_&&grab_replay::standingPlayback&&receipt==grab_replay::StandingCapability;
        const bool grabPresentation=playerDodges_&&grab_replay::enabled&&receipt==grab_replay::Capability;
        const bool pairedDeath=playerDodges_&&paired_down::enabled&&receipt==paired_down::Capability;
            const bool chainCapability=playerDodges_&&receipt==ChainPlacementCapability;
        const bool pairedContactCapability=playerDodges_&&receipt==PairedContactCapability;
        const bool priorityCapability=playerDodges_&&receipt==StagePriorityCapability;
        const bool engagementCapability=playerDodges_&&receipt==EngagementCapability;
        const bool deathPoseCapability=playerDodges_&&receipt==DeathPoseCapability;
        const bool candidateCapability=playerDodges_&&receipt==HitCandidateCapability;
        const bool visualCapability=playerDodges_&&receipt==HitVisualCapability;
        const bool launchCapability=playerDodges_&&receipt==NpcLaunchCapability;
        const bool terminalCapability=playerDodges_&&receipt==TerminalFinisherCapability;
        const bool lethalCapability=playerDodges_&&receipt==LethalContactCapability;
        if((receipt>lastSupported&&!holdout&&!grabRequest&&!direction&&!kneeOffer&&!standingBite&&!grabPresentation&&!pairedDeath&&!pairedContactCapability&&!priorityCapability&&!engagementCapability&&!rescueCapability&&!rescueFamilies&&!approachAssist&&!carryCapability&&!hostageCapability&&!exactSpeech&&!speechCapability&&!sprintRefit&&!guestEvent&&!guestHold&&!hostRescue&&!rescueReadiness&&!chainCapability&&!lethalCapability&&!terminalCapability&&!visualCapability&&!deathPoseCapability&&!candidateCapability&&!launchCapability&&!escapeCapability&&!referenceRequest)||(!playerDodges_&&age>500)||age>now||(receipt&&age)||r.Get(8)!=link.hostBoot||r.Get(8)!=link.joinBoot||r.Get(4)!=link.run||r.Get(4)!=link.encounter)return true;
        std::optional<Id> nativeAge;
        Move m;m.serial=r.Get(8);if(!m.serial)return true;
        if(!receipt){m.spawner=r.Get(8);m.ordinal=static_cast<std::uint16_t>(r.Get(2));const auto npc=r.Get(1);
            const auto flags=r.Get(1);
            const Id allowed=playerDodges_?0xffu:victimRoots_?0x8fu:0x07u;
            if(npc>1||(flags&~allowed))return true;
            m.npcAttacks=npc!=0;m.partnerTarget=(flags&1)!=0;m.ended=(flags&2)!=0;m.witnessedPair=(flags&4)!=0;m.hostId=r.Get(8);m.guestId=r.Get(8);m.name=r.Get(8);m.alignment=r.Get(8);m.episode=r.Get(8);
            if(playerDodges_&&m.alignment>UINT32_MAX){
                if(!link.host||m.ended||!m.witnessedPair||!SupportsStagePriority(scope))return true;
                nativeAge=(m.alignment>>32)-1;
                if(*nativeAge>=15000||*nativeAge>now)return true;
                m.alignment&=UINT32_MAX;
            }
            if(human){m.humanAttackerClip=r.Get(8);if(!m.humanAttackerClip)return true;}
            if(hostHuman)m.humanVictimClip=r.Get(8);
            if(knifeEdge){
                KnifeEdge edge{};edge.components=static_cast<unsigned>(r.Get(1));
                for(auto& gen:edge.generations)gen=static_cast<std::uint32_t>(r.Get(4));
                for(auto* pose:{&edge.infected,&edge.playerRelative}){
                    pose->position[3]=1.f;
                    for(unsigned i=0;i<3;++i)pose->position[i]=r.F32();
                    for(auto& q:pose->rotation)q=r.F32();
                }
                if(!edge.Valid())return true;
                m.knifeEdge=edge;
            }
            if(swingOrigin){
                SwingOrigin origin;
                origin.infectedGeneration=static_cast<std::uint32_t>(r.Get(4));
                origin.defenderGeneration=static_cast<std::uint32_t>(r.Get(4));
                for(auto& x:origin.world.position)x=r.F32();
                for(auto& x:origin.world.rotation)x=r.F32();
                if(!origin.Valid())return true;
                m.swingOrigin=origin;
            }
            if(solo){SoloStrike info{};
                info.clip=r.Get(8);info.observedAt=r.Get(8);info.sequence=r.Get(8);
                info.step=static_cast<std::uint32_t>(r.Get(4));info.context=static_cast<std::uint32_t>(r.Get(4));
                info.previousGeneration=static_cast<std::uint32_t>(r.Get(4));info.actionGeneration=static_cast<std::uint32_t>(r.Get(4));
                info.bodyGeneration=static_cast<std::uint32_t>(r.Get(4));const auto bound=r.Get(1);if(bound>1)return true;
                info.hasDefender=bound!=0;m.solo=info;
            }
            if(extended){
                NativePair pair;
                for(auto* p:{&pair.player,&pair.infected}){
                    p->move=r.Get(8);p->clip=r.Get(8);p->generation=static_cast<std::uint32_t>(r.Get(4));p->role=static_cast<std::uint8_t>(r.Get(1));
                }
                if(!ValidPerformers(pair,m.name))return true;
                m.performers=pair;
            }
            if(placement){
                paired_body::Anchor anchor{};
                anchor.firstPhase=static_cast<std::uint32_t>(r.Get(4));
                anchor.playerBodyGeneration=static_cast<std::uint32_t>(r.Get(4));
                anchor.infectedBodyGeneration=static_cast<std::uint32_t>(r.Get(4));
                for(unsigned i=0;i<3;++i)anchor.relative.position[i]=r.F32();
                for(auto& x:anchor.relative.rotation)x=r.F32();
                anchor.proofOf=r.Get(8);
                m.partnerRelative=anchor;
                if(inputBasis){
                    paired_body::Pose basis{};
                    for(unsigned i=0;i<3;++i)basis.position[i]=r.F32();
                    for(auto& x:basis.rotation)x=r.F32();
                    if(!r97_commands::ValidRoot(basis))return true;
                    m.inputBasis=basis;
                }
            }
            if(flags&8){
                m.phase.root=r.Get(8);m.phase.previous=r.Get(8);m.phase.index=static_cast<std::uint32_t>(r.Get(4));
                if(!m.phase.index)return true;
            }
            if(victimRoots_&&(bodySize==152||bodySize==208)){m.runnerReaction=r.Get(8);if(!m.runnerReaction)return true;}
            if(flags&16){m.precedingSwing=r.Get(8);if(!m.precedingSwing)return true;}
            if(flags&32){
                infected_melee_frame::Frame f{};
                for(auto& x:f.position)x=r.F32();
                f.yaw=r.F32();
                if(!playerDodges_||!m.witnessedPair||m.ended||EnemyDirectedDodge(m.name)||!infected_melee_frame::Valid(f))return true;
                m.startFrame=f;
            }
            if(flags&64){
                infected_melee_frame::WindupFrames frames{};
                for(auto* f:{&frames.first,&frames.second}){
                    for(auto& coordinate:f->position)coordinate=r.F32();
                    f->yaw=r.F32();
                }
                m.windupFrames=frames;
                if(!playerDodges_||!ValidWindup(m))return true;
            }
            if(flags&128){
                infected_melee_frame::ContactFrames pair{};
                for(auto* pose:{&pair.primary,&pair.secondary}){
                    for(auto& x:pose->position)x=r.F32();
                    for(auto& x:pose->rotation)x=r.F32();
                }
                m.contactFrames=pair;
                if(!contactSize||!(victimRoots_?(ValidRunnerInputFrames(m)||UsableNpcInputFrames(m)):ValidContactFrames(m)))return true;
            }
            if(playerDodges_){
                if(placement&&(m.ended||!m.witnessedPair||!m.partnerRelative->ValidFor(m.phase.index)))return true;
                if(placement&&m.partnerRelative->proofOf&&(m.partnerRelative->proofOf<m.episode||m.partnerRelative->proofOf>=m.serial))return true;
                m.playedMs=static_cast<std::uint32_t>(m.alignment);m.alignment=0;
                if(!ValidPlayerAction(m))return true;
                if(knifeEdge&&((!m.ended&&m.phase.index)||!ValidKnifePayload(m)))return true;
            }else if(victimRoots_){
                if(swingOrigin&&!TimedRunnerSwing(m))return true;
                if(ClickerFrenzy(m.name)||TimedRunnerSwing(m)){
                    if(m.alignment>UINT32_MAX||(!m.ended&&m.alignment))return true;
                    m.playedMs=static_cast<std::uint32_t>(m.alignment);m.alignment=0;
                }
                // A false target flag reports a start or end against the sender's own player. Only P1 may offer a possible opening against P2.
                if(!ValidVictimPhase(m)||!m.npcAttacks||m.witnessedPair||m.alignment||
                   (m.partnerTarget&&(link.host||m.ended||m.phase.index)))return true;
            }else if(!Authorized(!link.host,m))return true;
            if(!Valid(m))return true;}
        if(!r.ok||r.at!=payload.size())return true;
        const bool bystanderPlayerAttacks=!(link.host&&playerDodges_&&!receipt&&m.spawner&&age<=500)||
            bystander::ReadAttackMode(scope,m.episode,false);
        terminal_finisher::Stage terminalStage{};
        if(link.host&&playerDodges_&&!receipt&&!m.ended&&m.performers&&ValidPlayerMelee(m)&&SupportsTerminalFinisher(scope)){
            // Read the book before taking the stage lock. Its notice observers can read this queue.
            const hits::Target target{m.spawner,m.ordinal,m.guestId,m.hostId};
            terminalStage={terminal_finisher::Snapshot({link.hostBoot,link.joinBoot,link.run,link.encounter},target),
                m.episode,m.serial,m.name,m.phase.index,m.performers->player.role,
                m.partnerRelative?m.partnerRelative->infectedBodyGeneration:0u};
        }
        history_log::Batch publication;
        std::lock_guard guard(lock_);if(!Select(scope))return true;
        if(receipt>=TimingCapability){
            if(holdout){
                holdout_.Receive(m.serial);
                return true;
            }
            if(grabRequest){
                if(m.serial==next_&&advertisedChainPlacement_&&peerChainPlacement_&&peerCapability_>=TerminalRolesCapability)
                    measureGrab_=m.serial;
                return true;
            }
            if(direction){
                if(m.serial==1)pair_direction::peerScope=scope;
                else {pair_direction::peerScope=0;pair_direction::channel.Connect(0,now);}
                return true;
            }
            if(standingBite){if(m.serial==1)grab_replay::standingPeer=scope;return true;}
            if(grabPresentation){if(m.serial==1)grab_replay::peerScope=scope;return true;}
            if(kneeOffer){
                const auto epoch=unsigned(m.serial>>32);
                if(!epoch||epoch<peerKnee_)return true;
                if(receipt==CopyCapability){
                    if(epoch>=peerCopies_)peerCopies_=epoch;
                    return true;
                }
                if(receipt==LegCapability){
                    if(epoch>=peerLeg_)peerLeg_=epoch;
                    return true;
                }
                if(epoch>peerKnee_){peerKnee_=epoch;kneeAck_=kneeEcho_=false;}
                if(offeredHumanMelee_&&unsigned(m.serial)==scope)kneeAck_=true;
                return true;
            }
            if(pairedDeath&&m.serial!=1)return true;
            if(m.serial==1){
                if(rescueCapability){peerRescue_=true;return true;}
                if(rescueFamilies){peerRescueFamilies_=true;return true;}
                if(carryCapability){peerCarry_=true;return true;}
                if(hostageCapability){peerHostage_=true;return true;}
                if(receipt==SaveVoiceCapability&&playerDodges_){peerSaveVoice_=true;return true;}
                if(receipt==HoldCheckCapability&&playerDodges_){peerHoldCheck_=true;return true;}
                if(exactSpeech){peerExactSpeech_=true;return true;}
                if(speechCapability){peerSpeech_=true;return true;}
                if(guestEvent){peerGuestEvent_=true;return true;}
                if(guestHold){peerGuestHold_=true;return true;}
                if(sprintRefit){peerSprintRefit_=true;return true;}
                if(approachAssist){peerApproachAssist_=true;return true;}
                if(hostRescue){peerHostRescue_=true;return true;}
                if(rescueReadiness){peerRescueReadiness_=true;return true;}
                if(referenceRequest){peerWantsReference_=true;return true;}
                if(escapeCapability){peerEscapeRoots_=true;return true;}
                if(pairedDeath){paired_down::peerScope=scope;return true;}
                if(chainCapability){peerChainPlacement_=true;return true;}
                if(pairedContactCapability){peerPairedContact_=true;return true;}
                if(priorityCapability){peerStagePriority_=true;return true;}
                if(engagementCapability){peerEngagement_=true;return true;}
                if(deathPoseCapability){peerDeathPose_=true;return true;}
                if(candidateCapability){peerHitCandidates_=true;return true;}
                if(visualCapability){peerHitVisuals_=true;return true;}
                if(launchCapability){peerNpcLaunch_=true;return true;}
                if(terminalCapability){peerTerminalFinisher_=true;return true;}
                if(lethalCapability){peerLethalContact_=true;return true;}
                if(victimRoots_&&receipt==HostThrownProjectileCapability){peerHostThrownProjectile_=true;return true;}
                if(victimRoots_&&receipt==StockProjectileCapability){peerStockProjectile_=true;return true;}
                if(victimRoots_&&receipt==ThrownStunCapability){peerThrownStun_=true;return true;}
                if(victimRoots_&&receipt==SignedStunCapability){peerSignedStun_=true;return true;}
                if(victimRoots_&&receipt==HostHumanAttackCapability){peerHostHumanAttacks_=true;return true;}
                if(victimRoots_&&receipt==HumanPairCapability){peerHumanPairs_=true;return true;}
                if(victimRoots_&&receipt==HumanMeleeCapability){peerHumanMelee_=true;return true;}
                if(victimRoots_&&receipt==SwingOriginCapability){peerSwingOrigin_=true;return true;}
                if(victimRoots_&&receipt==SoloStrikeCapability){peerSolo_=true;return true;}
                if(victimRoots_&&receipt==GenericInputFramesCapability){
                    peerGenericFrames_=true;
                    return true;
                }
                if(victimRoots_&&receipt==RunnerStrikeFramesCapability){
                    peerRunnerStrikeFrames_=true;
                    return true;
                }
                if(victimRoots_&&receipt==RunnerOpeningFramesCapability){
                    peerRunnerOpeningFrames_=true;
                    return true;
                }
                if(victimRoots_&&receipt==StalkerBranchesCapability){
                    peerTracksStalkerBranches_=true;
                    return true;
                }
                if(victimRoots_&&receipt==StalkerCombosCapability){
                    if(!link.host)hostPlaysStalkerCombos_=true;
                    return true;
                }
                if(victimRoots_&&!link.host&&receipt==LocalRunnerHitsCapability&&peerCapability_<LocalRunnerHitsCapability)
                    capabilityAdvertisedAt_=0;
                peerCapability_=std::max(peerCapability_,static_cast<unsigned>(receipt));
            }
            return true;
        }
        if(receipt){if(!outgoing_.empty()&&outgoing_.front().move.serial==m.serial){if(playerDodges_||victimRoots_)melee_trace::Control(melee_trace::BracketAck,playerDodges_?1:0,m.serial,scope,link.host);TraceStage(outgoing_.front().move,now,"acknowledged");outgoing_.pop_front();++wireAcknowledged;}return true;}
        if(playerDodges_&&m.contactFrames&&!PlayerMeleeName(m.name)&&(!link.host||!peerPairedContact_))return true;
        if((playerDodges_||victimRoots_)&&m.serial&&tracedReceived_[m.serial%tracedReceived_.size()]!=m.serial){
            tracedReceived_[m.serial%tracedReceived_.size()]=m.serial;
            if(const auto note=host_motion::offered.load())note(scope_,m.spawner,m.ordinal,m.hostId,m.guestId,m.serial,false,m.ended);
            if(playerDodges_&&prototype_decisions::bundle.load()>=8&&!m.ended&&RecordedInfectedReaction(m.name))
                signed_stage::history.FlinchStage(scope_,m,1);
            RecordSignedTrace(m,now,false,scope_,playerDodges_,victimRoots_);
        }
        // R108 can send its original guest-owned phases without the new bidirectional advertisement.
        if(hostHuman&&!peerHostHumanAttacks_)return true;
        if(human&&(!peerHumanMelee_||!offeredHumanMelee_||!peerGenericFrames_))return true;
        if(solo&&(!peerSolo_||!offerSolo_))return true;
        if(swingOrigin&&(!peerSwingOrigin_||!offeredSwingOrigin_))return true;
        if(victimRoots_&&!solo&&StalkerTellInPhase(m)&&!peerTracksStalkerBranches_&&
           (!link.host||!stalker_swings::LegacyStage(RootName(m),m.phase.index,m.phase.previous,m.name)))return true;
        if(placement&&!NegotiatedPlacement())return true;
        if(m.performers&&peerCapability_<(m.performers->player.role?InfectedLeadCapability:NativePairCapability)){
            if(m.serial>received_)StageAbandoned(m,link,now>=age?now-age:0,now,signed_stage::Branch::Preserve,"native-pair capability unavailable");
            TraceStage(m,now,"refused-unnegotiated-pair");return true;
        }
        if(playerDodges_&&DebitFinisher(m)&&peerCapability_<DebitFinisherCapability){
            if(m.serial>received_)StageAbandoned(m,link,now>=age?now-age:0,now,signed_stage::Branch::Preserve,"finisher capability unavailable");
            TraceStage(m,now,"refused-unnegotiated-finisher");return true;
        }
        if(age>500){
            if(m.serial>received_)StageAbandoned(m,link,now>=age?now-age:0,now,signed_stage::Branch::Expired,"expired on receipt");
            TraceStage(m,now,"expired-on-receipt");return true;
        }
        if(m.serial<=received_&&terminalStage.wire)terminal_finisher::journal.StageReceived(terminalStage,true);
        if(m.serial==received_){TraceStage(m,now,"ignored-duplicate");ack_=m.serial;return true;}
        if(m.serial<received_){TraceStage(m,now,"ignored-out-of-order");return true;}
        Expire(incoming_,now);
        const bool hostStage=link.host&&playerDodges_&&m.spawner&&!m.ended;
        bool merged=false;
        if(hostStage&&m.performers&&!incoming_.empty()){
            auto& tail=incoming_.back();
            const auto old=tail.move;
            merged=MergeSamples(tail.move,tail.first,tail.at,m,{},now);
            if(merged){TraceStage(old,now,"coalesced-before-script");NoteCoalesced(link,old,tail.at,now);}
        }
        if(!merged){
            if(incoming_.size()>=32){TraceStage(m,now,"refused-queue-full");return true;}
            // Wire expiry was checked above. A distinct accepted host transition
            // gets its own local service window; a redundant sample cannot renew it.
            incoming_.push_back({m,hostStage?now:now-age,0,{},bystanderPlayerAttacks});
            if(playerDodges_&&!m.npcAttacks)history_log::Keep(history_log::Action,"swing admitted",
                "scope now episode serial move stage end age",{scope,now,m.episode,m.serial,m.name,m.phase.index,m.ended,age});
            // Publish END with queue admission. Selection can run before either script consumer.
            if(Phased()&&m.ended&&m.spawner)
                ends_[nextEnd_++%ends_.size()]={{m.spawner,m.ordinal,m.guestId,m.hostId},m.episode};
            if(link.host&&playerDodges_)peakIncoming_=(std::max)(peakIncoming_,incoming_.size());
        }
        if(Phased())rendered_stage::journal.Route(scope,link.hostBoot,link.joinBoot,link.run,link.encounter);
        if(playerDodges_||victimRoots_)melee_trace::Control(melee_trace::BracketReceive,playerDodges_?1:0,m.serial,scope,!link.host);
        if(link.host&&playerDodges_&&peerStagePriority_&&nativeAge&&!m.ended&&m.witnessedPair)
            stage_priority::decisions.Received(scope,{m.spawner,m.ordinal,m.guestId,m.hostId},m.episode,m.phase.index,m.name,now,*nativeAge,
                stage_priority::measuredTransitMs.load(std::memory_order_relaxed));
        if(link.host)Engagement(scope,m,false,now-age,now);
        if(age<=now){
            const auto travel=static_cast<Id>((std::max)(0.,stage_priority::measuredTransitMs.load(std::memory_order_relaxed)));
            FightStage(scope,m,!link.host,now-age-(std::min)(travel,now-age),now);
        }
        incomingLink_=link;received_=ack_=m.serial;++wireAccepted;
        knee_reaction::OwnershipScan::Arrival({scope,m.spawner,m.ordinal,m.hostId,m.guestId});
        if(terminalStage.wire){
            terminal_finisher::journal.StageReceived(terminalStage,false);
            const auto& l=terminalStage.life;
            if(finisher_presentation::stageFirst||finisher_presentation::ownsDeath)finisher_presentation::ledger.Receipt({l.scope,l.target,l.book,l.generation},
                m.episode,m.serial,m.name,incoming_.back().at);
        }
        if(playerDodges_&&(finisher_victim::enabled.load(std::memory_order_relaxed)||finisher_release::enabled.load(std::memory_order_relaxed)))
            finisher_victim::received.store({scope_,m.episode,m.serial,m.name,m.spawner,m.ordinal,m.hostId,m.guestId,m.ended});
        if(playerDodges_&&age<=now)offensive_.Observe(m,now-age);
        if(playerDodges_)pendingPlayer_=m.ended?Queued{}:incoming_.back();
        WatchRender(m,now,false);TraceStage(m,now,"received");
        // Service a fresh authenticated opening/end on the next admitted guest script callback.
        if(!link.host&&m.npcAttacks&&m.partnerTarget&&(m.ended||m.episode==m.serial))
            defenseArrival_.store(true,std::memory_order_release);
        return true;
    }
    static bool DodgeMarker(std::span<const std::uint8_t> b){return b.size()>=4&&std::memcmp(b.data(),"NRD1",4)==0;}
    static bool RootMarker(std::span<const std::uint8_t> b){return b.size()>=4&&std::memcmp(b.data(),"NRV2",4)==0;}
    static bool Marker(std::span<const std::uint8_t> b){return b.size()>=4&&std::memcmp(b.data(),"NRM4",4)==0;}
};
inline Messages messages,victimRoots{true},playerDodges{Stream::PlayerDodges};
// The victim stream negotiates this feature for both signed melee channels in the same scope.
inline bool NegotiatedRunnerStage(Id scope){return victimRoots.SupportsRunnerStagePlacement(scope);}
inline std::atomic<Id> observations{},starts{},confirmed{},conflicts{},unbound{},relativeStarts{};
struct OwnedMove {
    std::atomic<Id> scope{},enemy{},until{};
    std::atomic<Id> grabClaim{};
    std::atomic<std::uintptr_t> grabBody{};
    std::atomic<std::uint32_t> grabGeneration{};
};
inline std::array<OwnedMove,2> owned{};
inline void Hold(unsigned slot,Id scope,Id id,Id until,std::uintptr_t grabBody=0,std::uint32_t grabGeneration=0,Id now=0){
    if(slot>=owned.size())return;
    auto& row=owned[slot];
    const auto prior=row.until.exchange(0);
    if(grabBody&&(!prior||prior<now||row.scope!=scope||row.enemy!=id||
                  row.grabBody!=grabBody||row.grabGeneration!=grabGeneration))++row.grabClaim;
    row.scope.store(scope);row.enemy.store(id);
    row.grabBody.store(grabBody);row.grabGeneration.store(grabGeneration);row.until.store(until);
}
inline bool OwnsGrabRoot(Id scope,Id id,std::uintptr_t body,std::uint32_t generation,Id now,Id* claim=nullptr){
    if(!scope||!id||!body||!generation||!now)return false;
    const auto& row=owned[0];
    if(row.grabBody.load(std::memory_order_relaxed)!=body||row.grabGeneration.load()!=generation||
       row.scope.load()!=scope||row.enemy.load()!=id||row.until.load()<now)return false;
    if(claim)*claim=row.grabClaim.load();
    return true;
}
inline std::atomic<Id> dodgeEnemyScope{},dodgeEnemy{},dodgeEnemyUntil{};
inline bool Owns(Id scope,Id id,Id now){
    if(!scope||!id)return false;
    if(dodgeEnemy.load()==id&&dodgeEnemyScope.load()==scope&&dodgeEnemyUntil.load()>=now)return true;
    for(const auto& row:owned)if(row.enemy.load(std::memory_order_relaxed)==id&&row.scope.load()==scope&&row.until.load()>=now)return true;
    return false;
}
inline std::atomic<Id> hostAttackStages{},targetsP2{},argumentRefusals{},processWaits{},stageRefusals{},outOfReach{},visualBegins{},verifiedStarts{},guestKillWindows{},hostPlayerWindows{},guestPlayerWindows{},signedConflicts{};
bool NpcStage(Id name);
bool PairedAction(Id name);
bool NativeWindupFor(Id windup,Id strike);

bool CanEnter(bool npc,Id name,Id currentNpc,bool occupiedPlayer,bool incompatiblePair,bool controlled);
bool NpcInReach(Id name,const std::array<float,3>& attacker,const std::array<float,3>& target);
bool Spore(Id name);
Id Alignment(std::uintptr_t attacker,std::uintptr_t defender);

}
