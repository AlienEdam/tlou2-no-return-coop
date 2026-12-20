#pragma once
#include "rescue_reference.hpp"
#include "grapple_rescue_wire.hpp"
#include "bystander_lease.hpp"
#include "melee_getter.hpp"
#include "tw_player_paired.hpp"

namespace standalone::rescue_reference {
namespace gr=grapple_rescue;
namespace paired=tw_player_paired;
// Do not acquire drawing's shared_ptr or wait for the network thread on
// a rating worker. A missed publication invalidates the previous snapshot.
struct LeaseView {
    std::mutex lock;
    std::atomic<W> published{};
    W copied{};
    bystander::Lease last{};
    void Publish(const bystander::Lease* lease){
        const auto seq=++published;
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard)return;
        last=lease?*lease:bystander::Lease{};copied=seq;
    }
    void Read(Row& r,const std::optional<gr::Message>& offer){
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard||copied!=published.load())return;
        const auto& l=last;
        r.lease=l.action;r.wire=l.wire;r.roles=l.action?l.roles:0;
        if(!l.action)return;
        r.victim=l.victim;r.returning=l.grabReturnStarted;
        const auto& k=r.seed;
        if(offer)r.leaseMatches=r.bound==1&&r.offerMatches==1&&l.scope==k.scope&&l.roles==3&&!l.victim&&
            !l.grabReturnStarted&&l.wire&&l.action==l.stage.action&&l.copy==r.bodies[1]&&l.infected==r.bodies[2]&&
            l.playerHandle==k.handles[1]&&l.infectedHandle==k.handles[2]&&l.copyId==k.ids[1]&&l.enemyId==k.ids[2]&&
            bystander::leasedEnemy.load()==l.infected&&bystander::localConflict.load()!=l.action&&
            gr::GuestHoldMatches(*offer,l.stage,r.tick);
    }
};
inline LeaseView leaseView;
inline Action ReadAction(const Row& r,unsigned i,bool actionOnly=false){
    const auto body=r.bodies[i];
    W table{},agent{},data{},method{},owner{};
    Action a{};mem::Handle h{};
    if(!body||!mem::Read(body,table)||!table)return a;
    if(i==2){
        if(!mem::Read(table+melee_getter::Slot,method)||method!=mem::game+melee_getter::NpcGetter||
           !mem::Read(body+0x1bc8,agent)||!agent||!mem::Read(agent+8,data)||!data||
           !mem::Read(data+0x28,a.controller))return a;
        if(a.controller&&(!mem::Read(a.controller,table)||!mem::Read(table+0xe8,method)||
           method!=mem::game+melee_getter::NpcControllerAction||!mem::Read(a.controller+0x18,h)))return a;
    }else{
        if(table!=mem::game+tw_player_locator::PlayerVtable||!mem::Read(body+0x3108,a.controller))return a;
        if(a.controller&&(!mem::Read(a.controller,table)||table!=mem::game+paired::ControllerTable||
           !mem::Read(a.controller+0x118,owner)||owner!=body||!mem::Read(a.controller+0x130,h)))return a;
    }
    a.slot=h.slot;a.generation=h.generation;
    if(!h.slot&&!h.generation){a.state=a.controller?"empty":"no controller";a.registered=0;return a;}
    a.instance=mem::Resolve(h);
    if(!a.instance){a.state="unresolved handle";return a;}
    const auto at=a.instance+0xe90;
    W resource{},key{};unsigned revision{},current{};
    if(mem::Read(at,a.definition)){
        if(!a.definition)a.resident=0;
        else if(mem::Read(at+8,resource)&&resource&&mem::Read(at+16,key)&&key&&
                mem::Read(at+0x20,revision)&&mem::Read(resource+0x58,current)){
            a.resident=revision==current;
            if(*a.resident&&(!mem::Read(a.definition,a.move)||!mem::Read(a.definition+0x10,a.type)))a.resident.reset();
        }
    }
    if(actionOnly)return a;
    std::array<mem::Handle,4> roles{};
    if(mem::Read(a.instance+0x1108,roles))
        a.roles=mem::Resolve(roles[0])==r.bodies[2]&&mem::Resolve(roles[1])==r.bodies[1]&&
                !roles[2].slot&&!roles[2].generation&&!roles[3].slot&&!roles[3].generation;
    paired::detail::Observation sample{};sample.action.live=a.instance;
    const auto rows=paired::detail::ObserveRows(mem::game,body,sample,true);
    if(rows.state!=paired::State::Unverified){
        unsigned mask{};
        for(const auto& row:rows.rows){
            if(row.process.live==r.bodies[1])mask|=1;
            if(row.process.live==r.bodies[2])mask|=2;
        }
        a.registered=mask==3;
    }
    a.state="live";return a;
}
inline bool BoundCast(const Row& r){
    for(unsigned i=0;i<3;++i){
        W id{};const auto b=r.bodies[i];
        if(!b||mem::Resolve(r.seed.handles[i])!=b||!mem::Read(b+0xc0,id)||!id||id!=r.seed.ids[i])return false;
    }
    const unsigned physical=r.seed.Physical();
    return r.bodies[physical]==mem::Player(0)&&r.bodies[1-physical]==mem::Player(1)&&
        r.bodies[0]!=r.bodies[1]&&r.bodies[2]!=r.bodies[0]&&r.bodies[2]!=r.bodies[1];
}
inline void Native(Row& r){
    for(unsigned i=0;i<3;++i)r.bodies[i]=mem::Resolve(r.seed.handles[i]);
    r.bound=BoundCast(r);
    if(!*r.bound)return;
    for(unsigned i=0;i<3;++i)r.actions[i]=ReadAction(r,i);
    r.ownerFrame=FrameAt(r.bodies[1]+0x100);
    for(unsigned i=0;i<3;++i)if(r.actions[i]!=ReadAction(r,i))r.actions[i]=Action{.state="changed"};
    if(!BoundCast(r)){r.bound=0;r.ownerFrame.reset();return;}
    const auto& v=r.actions[1];const auto& e=r.actions[2];
    if(v.instance&&e.instance)r.shared=v.instance==e.instance&&v.generation==e.generation;
    if(v.registered==0||e.registered==0||v.roles==0||e.roles==0)r.nativeGrab=0;
    else if(v.registered&&e.registered&&v.roles&&e.roles&&v.resident==1&&e.resident==1)
        r.nativeGrab=v.move&&e.move==v.move&&v.type==gr::Symbol("melee-npc-grab-struggle-one-shot")&&e.type==v.type;
}
inline void Sample(Row& r){
    Native(r);
    const auto& k=r.seed;
    if(k.victimHost)return; // The signed guest struggle and its bystander lease do not apply.
    const auto offer=gr::channel.TraceOffer(k.scope,k.host);
    if(offer){
        const auto& g=offer->id.grab;
        r.offer=offer->sequence;r.fresh=offer->Fresh(r.tick,gr::OfferLife);r.ownerEvent=offer->ownerEvent;
        r.offerMatches=offer->sequence&&offer->step==gr::Step::Offer&&!g.victimHost&&g.token==k.token&&
            g.target.spawner==k.spawner&&g.target.occurrence==k.occurrence&&g.target.host==k.hostId&&
            g.target.guest==k.guestId&&(g.variant==gr::Variant::Wall)==k.wall;
        if(offer->decision)r.families=offer->decision->families;
    }
    leaseView.Read(r,offer);
}
template<class Hold> Seed Make(const Hold& h,const nr_enemy::Link& link,W scope,W press){
    const auto& t=h.grab.target;
    Seed s{scope,link.run,link.encounter,press,h.grab.token,h.episode,t.spawner,t.occurrence,t.host,t.guest,
           link.host,h.grab.variant==gr::Variant::Wall,h.guestWitness,h.cast.Ids()};
    for(unsigned i=0;i<3;++i)s.handles[i]=h.cast.actor[i].handle;
    s.victimHost=h.grab.victimHost;
    s.sample=&Sample;
    return s;
}
}
