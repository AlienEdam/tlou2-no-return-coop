#pragma once
#include "captive_entry.hpp"
#include "shield_state.hpp"

namespace standalone::carry::native {
using Actor=gc::Actor;
using Action=vr::Action;
using Pair=vr::Pair;
using Link=nr_enemy::Link;

struct Cast {
    U scope{};
    nr_enemy::Key key{};
    Actor holder{},captive{};
    U peer{};
    Pair Resolve()const{
        return {key,peer,holder,captive,mem::Resolve(holder.handle),mem::Resolve(captive.handle)};
    }
    bool Same(const Pair& p)const{
        return key==p.enemy&&peer==p.peer&&holder==p.attacker&&captive==p.defender;
    }
    bool Live(const Pair& p,const Link& link,unsigned seat,U now)const{
        if(!scope||!Same(p)||!pd::PlayerBound(p,seat,link,scope,now)||
           !gc::InfectedHealthTarget(mem::game,p.defenderBody))return false;
        const auto local=mem::Player(0),partner=mem::Player(1);
        U component{};float hp{};
        if(!local||!partner||local==partner||p.defenderBody==local||p.defenderBody==partner||
           !gc::ReadHealth(mem::game,captive,p.defenderBody,0,component,hp)||!(hp>0))return false;
        const auto row=enemies::book.SelectionView(captive.id);
        return row.key==key&&row.peerId==peer&&row.paired&&row.alive&&row.peerAlive&&!row.friendly&&
            !row.peerKilled&&!row.killed&&(!link.host||!row.observedHostGeneration||row.observedHostGeneration==captive.handle.generation)&&
            p.attackerBody==mem::Player(seat)&&captive.Matches(p.defenderBody)&&holder.Matches(p.attackerBody)&&
            scope==enemies::scopeVersion.load();
    }
    Guard Protect(const Start& s,U deadline)const{
        return {s.life,scope,key.book,captive.handle.slot,captive.handle.generation,deadline,s.wire};
    }
};
struct Entry {
    Cast cast{};
    Action player{},enemy{};
    Hold hold{};
    Winner winner{};
    bool opening{},exited{};
    r97_melee::NativePair tracks{};

    // The sender keeps the wire when a shared action moves. Only the two
    // local addresses may change while the original opening awaits a ruling.
    void RefreshOpening(const pd::Owner& source,const Action& defenderAction,const r97_melee::NativePair& live){
        const auto& s=hold.start;
        const auto& m=source.move;
        const auto& a=source.last;
        if(!opening||exited||hold.end||hold.sample||!s.Valid()||cast.scope!=source.scope||!cast.Same(source.pair)||
           s.episode!=m.episode||s.wire!=m.serial||s.move!=m.name||s.life!=Life{m.spawner,m.ordinal,m.hostId,m.guestId}||
           tracks!=live||m.performers!=live||live.player.role!=0||live.infected.role!=1||
           !a.lineage.Valid()||a.name!=s.move||a.generation!=s.actionGen)return;
        const auto same=[&](const Action& action){
            return action.instance&&action.name==a.name&&action.generation==a.generation&&action.lineage==a.lineage;
        };
        if(!a.instance||!same(player)||!same(enemy)||!same(defenderAction))return;
        player.instance=a.instance;
        enemy.instance=defenderAction.instance;
    }
};
struct Copy {
    Cast cast{};
    Start start{};
    U last{},retired{},released{},releasing{};
    std::optional<Pose> placed{};
};
struct State {
    U scope{};
    Entry entry{};
    Copy copy{};
    Ruling ruling{};
};
inline State state{}; // Only the serialized VM service changes the two casts.
inline std::optional<Pose> Read(U body){
    pair_alignment::Pose p{};
    if(!pd::ReadPlacementBody(body,p))return {};
    const auto out=Compact(p);
    return nr_enemy::Valid(out)?std::optional{out}:std::nullopt;
}
inline void Anchor(const Cast& c,const Link& link,U wire,const Pose& pose){
    if(link.host||!wire||!nr_enemy::Valid(pose))return;
    const auto v=enemies::book.SelectionView(c.captive.id);
    if(v.key!=c.key||v.peerId!=c.peer||v.slot>=enemies::host_root::slots.size())return;
    auto& s=enemies::host_root::slots[v.slot];
    std::lock_guard lock(s.mutex);
    if(s.body.scope==c.scope&&s.body.key==c.key&&s.body.peer==c.peer&&s.body.handle==c.captive.handle.slot&&
       s.body.generation==c.captive.handle.generation&&!s.body.human)s.released.Set(wire,pose);
}
template<class Current,class Abort>
bool Exit(Entry& e,Current current,Abort abort){
    if(e.exited||!e.opening||e.winner!=Winner::Enemy||!e.hold.start.Valid()||
       e.player.generation!=e.hold.start.actionGen||!current())return false;
    e.exited=abort();
    return e.exited;
}
inline void Lose(Entry& e,const Link& link,U now){
    auto p=e.cast.Resolve();
    const auto exact=[&]{
        if(!e.cast.Live(p,link,0,now))return false;
        const auto a=pd::StageController(p.attacker,p.attackerBody),b=pd::StageController(p.defender,p.defenderBody);
        return a&&b&&*a==e.player&&*b==e.enemy&&pd::PairRoles(*a,p)&&pd::PairRoles(*b,p)&&
            pd::StageController(p.defender,p.defenderBody)==b&&pd::StageController(p.attacker,p.attackerBody)==a&&
            e.cast.Live(p,link,0,now);
    };
    if(Exit(e,exact,[&]{
        // The stock exit is pinned and checks the exact allocation again at dispatch.
        if(vr::AbortExact(p.attacker,p.attackerBody,e.player))return true;
        ++failedExit;return false;
    }))++aborted;
}
inline void Attacks(Frame& frame,U scope,const Link& link,decltype(&pd::StageController) current=pd::StageController){
    // On contention recheck the previous candidates against the live controllers.
    static std::array<vr::Owner,8> snapshot{};
    static unsigned n{};
    if(std::unique_lock lock(vr::sourcesLock,std::try_to_lock);lock){
        n=0;
        for(const auto& a:vr::sources){
            if(a.scope!=scope||a.link.host!=link.host||!a.move.episode||a.move.ended||!a.move.npcAttacks||
               a.move.partnerTarget||(a.move.solo&&!a.move.solo->hasDefender)||!a.action.instance||!a.action.generation||a.move.humanAttackerClip)continue;
            snapshot[n++]=a;
            if(n==snapshot.size())break;
        }
    }
    for(unsigned i=0;i<n;++i){
        const auto& a=snapshot[i];auto p=a.pair;
        p.attackerBody=mem::Resolve(p.attacker.handle);p.defenderBody=mem::Resolve(p.defender.handle);
        if(a.scope!=scope||a.link.host!=link.host||!gc::InfectedHealthTarget(mem::game,p.attackerBody)||!vr::Bound(p,0,link,scope,frame.tick)||
           !pd::PairRoles(a.action,p)||current(p.attacker,p.attackerBody)!=a.action)continue;
        const auto born=stage_priority::births.At(scope,a.action.instance,a.action.generation);
        const auto start=born?born:(a.actionStart?a.actionStart:a.started);
        if(!start||start>frame.tick)continue;
        frame.attacks[i]={{a.move.spawner,a.move.ordinal,a.move.hostId,a.move.guestId},a.move.episode,a.move.name,
            start,p.attacker.handle.generation};
    }
}
inline void ObserveOwner(Entry& e,U scope,const Link& link,U now){
    auto& q=e.hold;
    const bool pending=q.start.wire&&!q.end&&!q.sample;
    if(!pd::observing.load()){if(pending)q.end=now;return;}
    pd::Owner source;
    {std::unique_lock lock(pd::ownerLock,std::try_to_lock);if(!lock)return;source=pd::owner;}
    const auto& m=source.move;
    if(pending&&(source.scope!=scope||m.ended||m.episode!=q.start.episode||!source.last.instance))q.end=now;
    if(source.scope!=scope||!m.serial||m.serial<q.start.wire||!m.witnessedPair||m.ended||m.npcAttacks||
       pd::InfectedFirst(m)||!source.last.generation||!source.last.instance||source.last.name!=m.name)return;
    const bool refresh=m.serial==q.start.wire;
    if(refresh&&(link.host||!pending||q.end||!e.opening||e.exited||source.last.instance==e.player.instance||
                 now<q.start.born||now-q.start.born>2500))return;
    const auto& pair=source.pair;
    const Cast cast{scope,pair.enemy,pair.attacker,pair.defender,pair.peer};
    const auto p=cast.Resolve();
    if(!cast.Live(p,link,0,now)||!pd::PairRoles(source.last,p))return;
    const auto b=pd::StageController(p.defender,p.defenderBody);
    if(!b)return;
    const auto tracks=pd::ObservePerformers(p,source.last,0,&*b,scope);
    if(!tracks)return;
    if(refresh){
        e.RefreshOpening(source,*b,*tracks);
        return;
    }
    const auto birth=stage_priority::births.At(scope,source.last.instance,source.last.generation);
    const auto start=birth?birth:(source.observedStageAt?source.observedStageAt:source.started);
    Start s{{m.spawner,m.ordinal,m.hostId,m.guestId},m.episode,m.serial,m.name,start,
        p.attacker.handle.generation,p.defender.handle.generation,source.last.generation};
    if(!s.Valid()||start>now||now-start>2500||Local(s.life,link.host)!=p.defender.id||
       Local(s.life,!link.host)!=p.peer)return;
    // Do not let an arbitrary later action inherit a previous hold.
    const bool opening=Opening(tw_player_dodge_root::CurrentDefinition(source.last));
    if(e.hold.sample&&!e.hold.end&&(!opening||e.hold.start.episode==s.episode))return;
    e={cast,source.last,*b,{s},Winner::Unknown,opening,false,*tracks};
}
inline Winner GuestWinner(U scope,const Start& s,U now,const Received& peer){
    const auto v=stage_priority::decisions.Find(scope,false,s.life.guest,now).verdict;
    if(s.Matches(v)&&v.winner()==Winner::Enemy)return Winner::Enemy;
    if(now<peer.Until(s))return Winner::Partner;
    return peer.Fresh(now)&&peer.frame.ruling.For(s)==Winner::Enemy?Winner::Enemy:Winner::Unknown;
}
inline const Receipt* HoldReceipt(const State& st,const Received& peer,U now){
    const auto& h=peer.frame.hold;
    const auto& s=h.start;
    if(accepted.npc.scope==st.scope&&accepted.Matches(s))return &accepted;
    // An ordered continuation alone cannot win an opening, revive a retired
    // copy, or supersede a newer confirmed action. END may close the animation
    // on the very update that first reports the holder link.
    if(!h.sample||s.wire<=st.copy.retired||s.wire<st.copy.start.wire||
       (accepted.npc.scope==st.scope&&accepted.npc.wire>=s.wire)||
       (st.copy.start!=s&&!peer.Holding(now)))return nullptr;
    return pd::captiveStages.Find(st.scope,s);
}
inline void Judge(Frame& out,const Received& peer,State& st){
    const auto& s=peer.frame.hold.start;
    const bool active=peer.Fresh(out.tick)&&peer.frame.hold.Active(peer.frame.tick,peer.until-out.tick)&&
        (peer.frame.hold.sample||s.episode>r97_melee::playerDodges.EndedThrough(st.scope,Target(s.life)));
    if(active&&s.wire>=st.ruling.start.wire){
        const auto attack=out.Against(s.life);
        const auto v=stage_priority::decisions.Find(st.scope,true,s.life.host,out.tick).verdict;
        const auto born=MapStart(s.born,peer.frame.tick,peer.origin);
        auto w=Decide(s,attack,born,attack.born,v);
        if(st.ruling.start==s&&st.ruling.winner==U(Winner::Enemy))w=Winner::Enemy;
        if(w==Winner::Partner&&!HoldReceipt(st,peer,out.tick))w=Winner::Unknown;
        st.ruling={s,{},U(w)};
    }
    out.ruling=active?st.ruling:Ruling{};
    auto& e=st.entry;
    if(!e.hold.Active(out.tick))return;
    if(e.winner!=Winner::Enemy&&peer.Fresh(out.tick)){
        const auto slot=enemies::book.SelectionView(e.hold.start.life.host).slot;
        const auto attack=Report(peer,out.tick,st.scope,e.hold.start.life,AttackState(st.scope,e.hold.start.life,slot));
        const auto born=MapStart(attack.born,peer.frame.tick,peer.origin);
        e.winner=Decide(e.hold.start,attack,e.hold.start.born,born,{});
    }
    // Crossed physical grabs of the same life are different from an NPC
    // attack. Compare in the host clock once, with the host retaining a tie.
    if(active&&s.life==e.hold.start.life&&(e.opening||e.hold.sample)&&
       e.winner==Winner::Partner&&st.ruling.For(s)==Winner::Partner){
        const auto guest=MapStart(s.born,peer.frame.tick,peer.origin);
        if(!guest){e.winner=Winner::Unknown;st.ruling.winner=0;}
        else if(guest<e.hold.start.born)e.winner=Winner::Enemy;
        else st.ruling.winner=U(Winner::Enemy);
        out.ruling=st.ruling;
    }
    out.localWinner=U(e.winner);
}
inline void Sample(Entry& e,U now,const Link& link,const shield_trace::Held& h){
    auto& q=e.hold;
    const auto p=e.cast.Resolve();
    if(!e.cast.Live(p,link,0,now)){
        U pool{};float hp{};
        const bool dead=p.defenderBody&&e.cast.captive.Matches(p.defenderBody)&&
            gc::ReadHealth(mem::game,e.cast.captive,p.defenderBody,0,pool,hp)&&hp<=0;
        const auto row=enemies::book.SelectionView(e.cast.captive.id);
        if(dead||(row.key&&(row.key!=e.cast.key||row.killed||row.peerKilled))||
           (mem::Seat(0).slot&&mem::Seat(0)!=e.cast.holder.handle)){
            q.end=now;own.store({});
        }
        return;
    }
    const bool held=h.state==shield_trace::Yes&&h.family==1&&h.id==e.cast.captive.id&&
        h.victim.slot==e.cast.captive.handle.slot&&h.victim.generation==q.start.npcGen&&h.victim.live==p.defenderBody;
    if(!held){
        if(q.sample&&h.state!=shield_trace::Unknown){
            // After a long outage the last held pose is no longer an endpoint.
            if(now-q.sample>=Lease){q.sample=0;q.end=now;own.store({});return;}
            if(const auto pos=Read(p.defenderBody))q.world=*pos;
            q.end=now;++releases;
            if(e.winner==Winner::Partner)Anchor(e.cast,link,q.start.wire,q.world);
            own.store({});
        }else if(!q.sample){
            const auto current=pd::Current(p);
            if(now-q.start.born>2500||(current&&!pd::InChain(e.player,*current)))q.end=now;
        }
        return;
    }
    if(!q.sample&&now-q.start.born>2500)return;
    const auto leader=Read(p.attackerBody),npc=Read(p.defenderBody);
    pair_alignment::Pose relative{};
    if(!leader||!npc||!pair_alignment::Relative(Full(*leader),Full(*npc),relative)||
       !Formation(Compact(relative))||!e.cast.Live(p,link,0,now)||shield_trace::Holder(p.attackerBody)!=h)return;
    q.sample=now;q.world=*npc;q.relative=Compact(relative);
}
inline bool Bind(Copy& copy,const Start& s,U scope,const Link& link,U now,const Receipt& r=accepted){
    if(!s.Valid()||s.wire<=copy.retired||s.wire<copy.start.wire)return false;
    if(r.npc.scope!=scope||!r.Matches(s))return false;
    if(copy.start==s)return true;
    const auto view=enemies::book.SelectionView(Local(s.life,link.host));
    const auto holder=gc::Identify(mem::Player(1));
    const Actor npc{{r.npc.slot,static_cast<unsigned>(r.npc.generation),0},view.key.id};
    const Cast cast{scope,view.key,holder,npc,view.peerId};
    if(view.key.book!=r.npc.book||gc::captive::Key(view,link.host)!=s.life||
       holder.handle.slot!=r.holderSlot||holder.handle.generation!=r.holderGeneration||
       !cast.Live(cast.Resolve(),link,1,now))return false;
    other.store({});returning.store({});
    copy={cast,s,0,copy.retired};return true;
}
inline void Follow(void* context,Frame& out,const Received& peer,State& st,const Link& link){
    const auto& h=peer.frame.hold;auto& c=st.copy;
    const auto now=out.tick;
    const auto winner=link.host?out.ruling.For(h.start):static_cast<Winner>(peer.frame.localWinner);
    if(link.host&&winner==Winner::Partner)out.ruling={}; // Publish a candidate only after validating the copy.
    if(link.host&&!h.end&&!peer.Holding(now)&&c.start.wire>c.retired&&now<peer.Until(c.start)&&
       c.cast.Live(c.cast.Resolve(),link,1,now))other.store(c.cast.Protect(c.start,peer.Until(c.start)));
    if(!peer.Fresh(now)||!h.sample)return;
    const auto* receipt=HoldReceipt(st,peer,now);
    if(!receipt||!Bind(c,h.start,st.scope,link,now,*receipt))return;
    if(!h.end&&winner!=Winner::Partner){
        if(winner==Winner::Enemy){c.retired=h.start.wire;other.store({});}
        return;
    }
    const auto p=c.cast.Resolve();
    if(!c.cast.Live(p,link,1,now)){
        const auto v=enemies::book.SelectionView(c.cast.captive.id);
        U pool{};float hp{};
        if((v.key&&(v.key!=c.cast.key||v.killed||v.peerKilled))||
           (p.defenderBody&&c.cast.captive.Matches(p.defenderBody)&&gc::ReadHealth(mem::game,c.cast.captive,p.defenderBody,0,pool,hp)&&hp<=0)){
            other.store({});c.retired=h.start.wire;
        }
        return;
    }
    const bool ending=h.end!=0;
    if(ending){
        other.store(link.host&&now<peer.Until(h.start)?c.cast.Protect(h.start,peer.Until(h.start)):Guard{});
        if(!c.last||(!c.releasing&&now-c.last>Lease*2)||peer.frame.tick-h.end>=500){
            returning.store({});c.retired=h.start.wire;return;
        }
        if(!c.releasing)c.releasing=now;
        if(!link.host)returning.store(c.cast.Protect(h.start,peer.until));
    }else if(!peer.Holding(now))return;
    if(gc::paired_hit::Registered(p.defenderBody,link.host)==
       (link.host?gc::paired_hit::Owner::Host:gc::paired_hit::Owner::Guest))return;
    const auto current=Read(p.defenderBody),leader=Read(p.attackerBody);
    if(!current||!leader)return;
    const auto physics=enemies::ReadPuppetPhysics(p.defenderBody);
    if(!physics||physics->motion==retail::motion_writer::PhysicsDriven||
       (ending&&(!c.placed||current->position!=c.placed->position))){
        if(ending){c.retired=c.released=h.start.wire;returning.store({});}
        return;
    }
    auto goal=h.world;
    if(!ending){
        pair_alignment::Pose desired{};
        if(!pair_alignment::Compose(Full(*leader),Full(h.relative),desired))return;
        goal=Compact(desired);
        if(receipt!=&accepted){
            // An unconfirmed copy must be free or still attached to this holder
            // before advertising a win or protecting it from ordinary movement.
            const auto currentAction=pd::StageController(p.defender,p.defenderBody);
            if(!currentAction||(currentAction->instance&&!pd::PairRoles(*currentAction,p))||
               !nr_enemy::Valid(goal)||Gap(*current,goal)>3.f)return;
        }
        auto until=peer.until-(peer.frame.tick-h.sample);
        if(link.host){
            out.ruling=st.ruling;
            until=peer.Until(h.start);
            if(now>=until){other.store({});return;}
        }
        other.store(c.cast.Protect(h.start,until));
        c.last=now;
    }
    if(!nr_enemy::Valid(goal)||Gap(*current,goal)>3.f)return;
    // A new local pair, including the NPC taking either player, supersedes
    // the mirrored entry. A missing controller observation authorizes no write.
    const auto action=pd::StageController(p.defender,p.defenderBody);
    if(!action||(action->instance&&!pd::PairRoles(*action,p)))return;
    const auto target=Step(*current,goal);
    if(!c.cast.Live(p,link,1,now)||pd::StageController(p.defender,p.defenderBody)!=action||
       enemies::ReadPuppetPhysics(p.defenderBody)!=physics)return;
    const bystander::clips::Script game{mem::game,context};
    if(!pair_alignment::SamePlayerPose(Full(*current),Full(target))&&
       !game.Place(c.cast.captive.id,Full(target)))return;
    const auto shown=Read(p.defenderBody);
    if(!shown||!c.cast.Live(p,link,1,now)||Gap(*shown,target)>.03f)return;
    c.placed=shown;++placements;
    Anchor(c.cast,link,h.start.wire,*shown);
    if(ending&&Gap(*shown,goal)<.03f){
        c.retired=c.released=h.start.wire;c.last=now;returning.store({});++releases;
    }
}
inline void Tick(void* context,U now){
    const auto scope=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    if(!scope||!shield_trace::verified||!enemies::worldActive||!native_join::shared.actorAllowed||
       native_join::practiceProfile||!link.Fresh(now)||!r97_melee::playerDodges.SupportsCarry(scope)){
        own.store({});other.store({});returning.store({});state={};return;
    }
    if(state.scope!=scope){state={scope};own.store({});other.store({});returning.store({});}
    auto& e=state.entry;
    Frame out{now};
    const auto peer=channel.Read(scope);
    Attacks(out,scope,link);
    ObserveOwner(e,scope,link,now);
    auto& q=e.hold;
    if(q.start.wire&&!q.end&&e.winner!=Winner::Enemy)Sample(e,now,link,shield_trace::Holder(mem::Player(0)));
    if(link.host)Judge(out,peer,state);
    else if(q.start.wire&&!q.end&&e.winner!=Winner::Enemy)e.winner=GuestWinner(scope,q.start,now,peer);
    if(q.start.wire&&!q.end){
        if(e.winner==Winner::Enemy){
            Lose(e,link,now);
            if(e.exited||now-q.start.born>2500)q.end=now;
        }
        if(e.winner!=Winner::Partner)own.store({});
        else if(q.sample==now){
            own.store(e.cast.Protect(q.start,link.host?now+Lease:peer.Until(q.start)));
            Anchor(e.cast,link,q.start.wire,q.world);
        }
    }
    if(!link.host&&q.end&&q.sample&&e.winner!=Winner::Enemy&&now<peer.Until(q.start)&&
       e.cast.Live(e.cast.Resolve(),link,0,now))own.store(e.cast.Protect(q.start,peer.Until(q.start)));
    if((e.opening||q.sample)&&(!q.end||now-q.end<=500))out.hold=q;
    else out.localWinner=0;
    Follow(context,out,peer,state,link);
    if(link.host&&state.copy.last&&now-state.copy.last<500)out.settled=state.copy.released;
    channel.Publish(scope,out);
}
}
