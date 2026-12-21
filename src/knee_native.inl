// Included in bystander::native on the encounter script thread.
namespace knee {
namespace cr=clicker_reaction;
namespace stun=cr::native_stun;
namespace kr=knee_reaction;
using Actor=guest_combat::Actor;

// The same registered, one-actor query observed in practice::Dispatch.
// Use the script context and the caller's bound actor, never a finder result.
inline int ReadKnee(const clips::Script& game,Id id){
    Id result[2]{UINT64_MAX,0};
    return id&&game.context&&game.base==mem::game&&r15_context::OwnsIdleFrame()&&
        nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(game.base+retail::KneeQuery),
                                result,1,&id,game.context)&&result[0]<=1?int(result[0]):-1;
}
inline bool OwnerStillKneeling(const clips::Script& game,const cr::Row& r,const Actor& actor,unsigned flags){
    const auto& s=r.sample;
    int knee=-1;
    const auto finish=[&](unsigned check){
        obs::Note(obs::Control,"owner check","serial host actor generation bodyTag controllerTag descriptorTag flags knee firstFailed",
            {r.key.serial,r.host,actor.id,r.local.generation,obs::Tag(r.body),obs::Tag(s.controller),obs::Tag(s.descriptor),flags,knee,check});
        return check==0;
    };
    if(!ShooterBound(r,actor))return finish(1);
    if(!stun::ActiveWound(r.body,s.controller,s.descriptor,flags))return finish(2);
    knee=ReadKnee(game,actor.id);
    if(knee!=1)return finish(3);
    if(!WoundPerformerFree(actor,r.body))return finish(4);
    const auto held=shield_trace::Holder(mem::Player(0));
    const bool infected=guest_combat::InfectedHealthTarget(mem::game,r.body);
    if(!kr::HoldAllows(held.state!=shield_trace::Unknown||shield_trace::Gone(held.outer),held.state==shield_trace::Yes,infected))return finish(5);
    if(!ShooterBound(r,actor))return finish(6);
    return finish(stun::ActiveWound(r.body,s.controller,s.descriptor,flags)?0:7);
}
inline bool Pending(Id scope,Id tick,unsigned slot,const hits::Target& t,bool host,bool& busy){
    if(slot>=vr::Slots||melee::Owns(scope,host?t.hostId:t.guestId,tick))return true;
    const auto same=[&](const melee::Move& m){return melee::Messages::TargetsLife(m,t);};
    if(melee::pendingRoom==scope)for(const auto& p:melee::pendingReports)
        if(!p.closed&&p.move.episode&&same(p.move))return true;
    if(pd::receiverScope==scope)for(const auto& p:pd::waiting)if(same(p.move))return true;
    if(pd::mirror.scope==scope&&!pd::mirror.closed&&same(pd::mirror.last))return true;
    if(pd::pendingDeathVictim.scope==scope&&pd::pendingDeathVictim.key.target==t)return true;
    const auto& human=vr::waitingHumanOpening[slot];
    const auto& solo=vr::waitingSolo[slot];
    const auto& stalker=vr::waitingStalkerPhases[slot];
    const auto& strike=vr::pendingHostStrikes[slot];
    const auto& mirror=vr::mirrors[slot];
    const auto& priority=vr::priorityStages[slot];
    if((human.room==scope&&same(human.move))||(solo.room==scope&&same(solo.move))||
       (stalker.room==scope&&same(stalker.move))||(priority.scope==scope&&same(priority.move))||
       (strike.scope==scope&&!strike.expired&&same(strike.strike))||
       (mirror.scope==scope&&!mirror.closed&&same(mirror.signedStage)))return true;
    if(vr::contactQueue.scope==scope)for(const auto& q:vr::contactQueue.lanes[slot].items)if(same(q.move))return true;
    if(active.scope==scope&&active.playing&&active.stage.target==Target{t.spawner,t.hostId,t.guestId,t.occurrence})return true;
    std::array<Id,2> wires{};
    if(melee::playerDodges.WoundConflict(scope,tick,t,&busy,&wires))return true;
    const auto& grab=pd::grabPlayback.pending;
    if(grab.scope!=scope||grab.closed||grab.move.ended||grab.move.serial!=wires[0])wires[0]=0;
    return FromOwner(!host).WoundConflict(scope,t,wires[0],&busy,&current)||FromOwner(host).WoundConflict(scope,t,wires[1],&busy)||
           paired_melee::channel.WoundConflict(scope,tick,t,&busy)||melee::messages.WoundConflict(scope,tick,t,&busy)||
           melee::victimRoots.WoundConflict(scope,tick,t,&busy);
}
struct Adapter {
    const clips::Script& game;
    const nr_enemy::Link& link;
    const cr::Row& r;
    Actor actor;
    Id body,scope,serviceTick;
    Id Now()const{return GetTickCount64();}
    Id Frame()const{return ordinary_transition::Frame();}
    Id Controller()const{return stun::Controller(body);}
    bool Bound()const{
        const auto& t=r.key.target;
        const auto v=enemies::book.TrialView(t.spawner,t.occurrence);
        Id component{};float hp{};
        return scope&&scope==enemies::scopeVersion.load()&&r.host==link.host&&guest_combat::Scope(link)==r.key.scope&&
            melee::SameRoute(link,scope,Now())&&r.appliedTo&&v.key.book==r.appliedTo.book&&v.key.run==link.run&&
            v.key.encounter==link.encounter&&v.key.id==actor.id&&v.peerId==(link.host?t.guestId:t.hostId)&&
            v.paired&&v.alive&&v.peerAlive&&!v.killed&&!v.guestDeathReported&&!v.peerKilled&&!v.friendly&&
            (!v.observedHostGeneration||v.observedHostGeneration==(link.host?r.local.generation:r.peer.generation))&&
            body&&body==r.body&&body==CurrentWoundBody(actor)&&r.appliedTo.entry==actor.handle.slot&&
            r.appliedTo.generation==actor.handle.generation&&
            guest_combat::ReadHealth(mem::game,actor,body,r.appliedTo.component,component,hp)&&hp>0;
    }
    mutable bool unreadable{};
    bool Free()const{
        unreadable=false;
        const auto before=kr::changes.load();
        const auto& t=r.key.target;
        if(!shield_trace::verified||!Bound())return false;
        const auto control=WoundControl(actor,body,false).kind;
        if(control!=cr::Control::Free){unreadable=control==cr::Control::Unreadable;return false;}
        const auto hostageFree=[&]{return hostage::channel.WoundFree(scope,Now(),{t.spawner,t.occurrence,t.hostId,t.guestId},&unreadable);};
        if(!hostageFree())return false;
        const auto slot=enemies::book.TrialView(t.spawner,t.occurrence).slot;
        const auto owner=enemies::readRootController.load();
        using Root=enemy_motion::RootAuthority;
        const auto root=owner?owner(body,actor.id,actor.handle.generation).reason:Root::Unobserved;
        unreadable=root==Root::Unreadable||root==Root::Unobserved;
        if(root!=Root::AI||enemy_death::retail::ReadBound(mem::game,body,actor.id,actor.handle.generation)!=enemy_death::Life::Alive)return false;
        const bool infected=guest_combat::InfectedHealthTarget(mem::game,body);
        for(unsigned seat=0;seat<2;++seat){
            const auto h=shield_trace::Holder(mem::Player(seat));
            if(!kr::HoldAllows(h.state!=shield_trace::Unknown||shield_trace::Gone(h.outer),h.state==shield_trace::Yes&&h.id==actor.id,infected))return false;
        }
        if(shield_trace::Human(body)){
            if(shield_trace::Npc<true>(body,mem::Player(0)).state!=shield_trace::No||slot>=enemy_motion::emissions.size())return false;
            const auto fire=enemy_motion::emissions[slot].load();
            if(fire.scope==scope&&fire.id==actor.id&&fire.generation==actor.handle.generation&&fire.frame==enemies::WaveFrame())return false;
        }else if(!infected)return false;
        const auto clear=[&]{return !Pending(scope,serviceTick,slot,t,link.host,unreadable)&&Bound();};
        if(!clear())return false;
        const auto after=kr::changes.load();
        if(before==after)return true;
        // A late release also advances the counter. Recheck ownership once.
        if(!hostageFree()||!clear())return false;
        unreadable=after!=kr::changes.load();
        return !unreadable;
    }
    bool Current(kr::Step step)const{return cr::ledger.KneeCurrent(r,step,&unreadable);}
    kr::Proof Read()const{
        if(!Bound())return {};
        enemies::Game query{game.context};
        const auto general=enemy_stun::ReadHost(query,actor.id);
        if(!Bound())return {};
        const int knee=ReadKnee(game,actor.id);
        const auto ctl=Controller();
        const auto activeNow=stun::Active(ctl);
        obs::Note(obs::Control,"receiver queries","serial host actor generation bodyTag controllerTag general knee active",
            {r.key.serial,r.host,actor.id,actor.handle.generation,obs::Tag(body),obs::Tag(ctl),general,knee,activeNow?int(*activeNow):-1});
        if(!Bound()||!activeNow||general==enemy_stun::Stun::Unknown||
           *activeNow!=(general==enemy_stun::Stun::Active))return {};
        return {int(*activeNow),knee};
    }
    auto Phase()const{return game.CurrentPhase(actor.id,r.peer.symbol);}
    float Seconds()const{return game.Seconds(actor.id,r.peer.symbol);}
    template<class Guard> bool Play(float at,Guard guard)const{
        return game.PlayLayer(actor.id,r.peer.symbol,nullptr,at,.10f,guard);
    }
    template<class Refresh> std::int64_t Start(Id ctl,const char*& result,Refresh refresh)const{
        return stun::StartChecked(body,ctl,r.peer.window,result,[&]{
            const auto phase=Phase();
            return phase&&*phase>0&&*phase<1&&stun::Clear(ctl)?refresh():cr::NativeWindow{};
        });
    }
    void End(const cr::Playback& p)const{
        if(Bound()&&p.nativeDeadline>0&&p.nativeDeadline!=0x7000000000000000LL)
            stun::End(body,p.nativeController,p.nativeDeadline,p.nativeFlags,stun::EndSource::Knee);
    }
    void Fade()const{
        const auto phase=Phase();
        if(phase&&*phase>0&&*phase<1&&*phase>=r.playback.phase&&Free())game.Fade(actor.id,r.peer.symbol,.1f);
    }
};
}
