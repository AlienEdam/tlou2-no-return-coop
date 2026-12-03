#pragma once
#include "tests_r145_cover_partner_motion.hpp"

namespace impact_release_tests {
using namespace contextual_dodge_motion_tests;
using cover_partner_motion_tests::Pose;
using cover_partner_motion_tests::Gap;
using Scene=physical_infected_melee_tests::Scene;
namespace pd=standalone::player_dodge;
namespace draw=standalone::infected_melee_draw;
constexpr Id root=0x4ba5d76b82936261ULL,flinch=0x65e6dd6bc76ccaf4ULL,knife=0x5d3db3a5a0b3f4efULL;
constexpr std::array<Id,3> names{root,flinch,knife};
constexpr std::array<unsigned,3> offsets{0,282,282};
constexpr Id enemy=8419393087952807791ULL,spawner=8410816843716098218ULL;
using Stages=std::array<pd::Move,4>;

struct Contact {
    Scene s;
    pd::Pair pair{};
    nr_enemy::View row{};
    inline static Id nextScope=954000;
    Id scope=++nextScope;
    Contact(bool host,unsigned seat){
        auto& f=s.f;
        s.Performer(seat);
        const auto slot=f.image.base+standalone::r20_off_guard::InfectedTable+standalone::r20_off_guard::OffGuardSlot;
        Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"infected class page");
        Put(slot,f.image.base+standalone::r20_off_guard::OffGuardRva);
        Put(s.body+0xc0,enemy);Put(Address(f.enemyRow)+0x40,enemy);
        s.track.key.id=enemy;s.track.key.spawner=spawner;
        const auto actor=seat?f.actor:s.physical;
        pair={s.track.key,enemy,standalone::guest_combat::Identify(actor),{f.enemyHandle,enemy},actor,s.body};
        row.key=pair.enemy;row.peerId=enemy;row.paired=row.alive=row.peerAlive=true;
        s.session.link.host=host;s.session.link.run=row.key.run;s.session.link.encounter=row.key.encounter;
        standalone::enemies::scopeVersion=scope;
    }
    pd::Action Play(unsigned phase,unsigned seat){
        auto& f=s.f;
        f.SetAction(names[phase],{27,phase,117});
        f.definition[0x10/8]=nr_runner::Sid("melee-player-synced-hit");
        f.definition[0x68/8]=117;f.definition[0x70/8]=119;
        const auto a=f.proof.action;
        Put(a.instance+0x80,s.PlayerAction().slot);
        Put(a.instance+0x1108,seat?f.replica.handle:f.physical.handle);
        Put(a.instance+0x1118,f.enemyHandle);s.NpcAction(s.PlayerAction());
        return a;
    }
    void Death(bool local){
        if(local){row.killed=true;row.alive=false;}
        else{row.peerKilled=true;row.peerAlive=false;}
    }
};
inline Stages Physical(bool host,bool survives){
    Contact c(host,0);
    auto& from=c.s.session.link;auto to=from;to.host=!host;
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto h=sign(bytes);return std::equal(tag.begin(),tag.end(),h.begin());};
    const auto started=c.s.now;
    auto now=started;
    const auto ack=[&](auto packet){return tx.Receive(packet,from,c.scope,now,verify);};
    rx.Send<melee::PlayerCatalogue::IncludeContactFrames>(to,c.scope,now,sign,ack,true);
    const auto forward=[&](auto packet){
        rx.Receive(packet,to,c.scope,now,verify);
        return rx.Receive(packet,to,c.scope,now,verify);
    };
    const auto exchange=[&](pd::Move& m){
        from.at=to.at=now;
        tx.Send(from,c.scope,now,sign,forward);
        rx.Send(to,c.scope,now,sign,ack);
        pd::Move extra{};
        return rx.Take(c.scope,now,m)&&!rx.Take(c.scope,now,extra);
    };
    Stages received{};
    pd::ClearOwner();
    const nr_enemy::Pose frame{{399.438202f,1.745915f,242.228073f},{0,.058644f,0,.998279f}};
    for(unsigned i=0;i<names.size();++i){
        now=started+offsets[i];
        const auto a=c.Play(i,0);
        pd::vr::SwingPositions inputs{};
        if(i==2)inputs.contactFrames=standalone::infected_melee_frame::ContactFrames{frame,frame};
        pd::ObserveCommittedOwner(from,c.scope,now,c.pair,c.row,a,a.lineage,tx,inputs);
        Require(exchange(received[i])&&received[i].name==names[i]&&received[i].phase.index==i&&received[i].contactFrames==inputs.contactFrames,
                "each recorded native phase reaches the other seat once with its original contact frames");
    }
    c.Death(host);
    auto poll=[&]{
        const auto seen=pd::owner;
        const auto attachment=pd::PhysicalImpactAfterDeath(seen,c.row,from,c.scope);
        pd::FinishOwnerPoll(seen,from,c.scope,now,false,{},attachment,tx,c.row.killed);
    };
    now=started+1313;
    if(survives){
        poll();pd::Move early{};
        Require(pd::owner.impactDeathAt==now&&pd::observing&&!exchange(early),"a death cannot release an attached physical knife impact");
        ++c.row.peerId;
        Require(pd::PhysicalImpactAfterDeath(pd::owner,c.row,from,c.scope)==pd::OwnerAttachment::Released,"a different enemy cannot retain the action");
        --c.row.peerId;
        now+=125;poll();
        Require(pd::observing&&!exchange(early),"the exact original pair is still holding the signed end");
        now=started+1470;
    }
    c.s.NpcAction({});poll();
    Require(exchange(received.back())&&received.back().ended&&received.back().playedMs==now-started&&!pd::observing,
            "native release sends one end with the physical duration");
    pd::Move duplicate{};Require(!exchange(duplicate),"no second terminal packet");
    return received;
}

enum class LastAction {Attached,Over,Replaced};
inline void Receiver(bool host,const Stages& wire,LastAction state){
    Contact c(host,1);
    auto& f=c.s.f;auto& link=c.s.session.link;
    auto& copy=pd::mirror;copy={};
    const auto now=GetTickCount64(),start=now-1281;
    pd::Action live{};
    for(unsigned i=0;i<3;++i){
        // LAN was already playing this native impact when the signed phase arrived.
        if(i==2)live=c.Play(i,1);
        const auto accepted=copy.PlayerMelee(c.scope,start+offsets[i],wire[i],c.pair,[&]{return std::optional(live);},
            []{return pd::Occupancy::Ready;},[&](const auto& a){return a==live;},[&](const auto&){
                live=c.Play(i,1);return pd::vr::Submission{live,false};
            },[&]{return start+offsets[i];});
        const auto expected=i==2?pd::Result::AlreadyPlaying:(i?pd::Result::Advanced:pd::Result::Started);
        Require(accepted==expected,"observer starts the same root and recognizes its already playing knife impact");
        pd::NoteNativeVictim(link,c.scope,1,c.pair,wire[i],live);
    }
    const auto savedReader=owner::readPartnerImpact.exchange(pd::PartnerImpactRoot);
    c.s.session.Start(copy,live,now);c.Death(!host);
    const auto refresh=[&](std::optional<draw::Proof>* p){return pd::RefreshDeadMelee(copy,c.scope,link,[&](const pd::Pair&){return c.row;},p);};
    const auto accept=[&](const pd::Move& end,bool fresh=true){
        return pd::AcceptDeadMeleeEnd(copy,c.scope,end,c.row,host,fresh,[&]{return refresh(nullptr);});
    };
    pd::Occupancy fight=pd::Occupancy::Unknown;
    unsigned aborts{};
    const auto abort=[&](const pd::Pair& pair,const pd::Action& a){
        Require(pair==c.pair&&a==live,"stop only this local copy");
        ++aborts;live={};c.s.NpcAction({});f.Rows(false);return true;
    };
    const auto read=[&](const pd::Pair&){return std::optional(live);};
    const auto occupied=[&](const pd::Pair&){return fight;};
    const auto service=[&](Id at){
        pd::MaintainObserver(link,at,[](const pd::Pair&){return false;},read,occupied,
            [](const auto&,const auto&){return false;},abort,[&]{return pd::ServiceDeadMelee(link,at,refresh,read,occupied,abort);});
    };
    const auto& end=wire.back();
    auto wrong=end;++wrong.phase.index;Require(!accept(wrong),"different signed phase");
    wrong=end;++wrong.guestId;Require(!accept(wrong),"different signed enemy");
    wrong=end;++wrong.episode;Require(!accept(wrong)&&!accept(end,false)&&!accept(wire[2]),"foreign episode, stale end and new start");
    const auto signedFrames=copy.last.contactFrames;
    copy.last.contactFrames.reset();Require(!accept(end),"peer without this exact signed impact");
    copy.last.contactFrames=signedFrames;
    const auto acceptedAction=copy.accepted;
    ++copy.accepted.generation;Require(!accept(end),"a recycled allocation cannot establish the recorded impact");copy.accepted=acceptedAction;
    if(state!=LastAction::Attached){
        if(state==LastAction::Over)live={};else ++live.generation;
        c.s.NpcAction({});f.Rows(false);
    }
    service(now);
    Require(!copy.closed&&!pd::targetBody.load()&&!pd::lease.scope&&!standalone::r97_players::Held(f.actor,now),
            "the death retires contact authority independently of rendering");
    const auto access=[&]{return owner::Access(f.actor,GetTickCount64());};
    if(state==LastAction::Attached){
        const auto expected=access();
        Require(expected.mode==owner::RootMode::KnifeImpact&&expected.afterImpactDeath,"only the surviving original pair can place the displayed partner");
        c.s.DifferentInstance();Require(access().mode!=owner::RootMode::KnifeImpact,"a replacement allocation cannot inherit the closing visual");
        c.s.NpcAction(c.s.PlayerAction());
    }else Require(access().mode!=owner::RootMode::KnifeImpact,"detached native actors keep their own action");
    if(state==LastAction::Attached&&end.playedMs==1470){
        // All seven owner updates after 5797, and the three same-sequence skeleton
        // measurements taken 31, 78 and 125 ms after the LAN roster death.
        struct Tail {unsigned sequence,tick;std::array<float,3> xyz,oldRig;};
        constexpr Tail samples[]{
            {5798,15,{399.324432f,1.74370384f,241.716614f},{}},
            {5799,31,{399.320801f,1.74375713f,241.686020f},{399.334167f,1.74794602f,242.551712f}},
            {5800,62,{399.316559f,1.74363017f,241.656937f},{}},
            {5801,78,{399.312012f,1.74359417f,241.626724f},{}},
            {5802,93,{399.307495f,1.74356365f,241.599869f},{399.321869f,1.74809253f,242.522232f}},
            {5803,109,{399.302887f,1.74353433f,241.573547f},{}},
            {5804,125,{399.297913f,1.74355257f,241.547806f},{399.308136f,1.74793518f,242.490646f}}};
        constexpr std::array<float,4> q{0,.997580588f,0,-.0695197731f};
        auto first=Pose(cover_partner_motion_tests::shipyardKnife[std::size(cover_partner_motion_tests::shipyardKnife)-1].owner,q);
        const auto before=owner::afterDeathImpactPlacements.load();
        const auto npc=c.s.npc.Position().position;
        f.DrawSigned(host,1,first,GetTickCount64());f.DrawSigned(host,5797,first,GetTickCount64(),32);
        float maximum{},baseline{};
        for(const auto& sample:samples){
            const auto wall=GetTickCount64();service(now+sample.tick);
            const auto sent=Pose(sample.xyz,q);
            const auto visual=f.DrawSigned(host,sample.sequence,sent,wall,32+sample.tick);
            if(!sample.oldRig[0])continue;
            f.NativeWrite(Pose(sample.oldRig,q));
            const auto placed=f.Place(visual.locator,access(),wall);
            const auto visible=f.Read(f.image.base+commit::Cache+sizeof(commit::Frame));
            Require(placed.v==visible.v,"post-death skeleton uses the buffered signed partner locator");
            maximum=std::max(maximum,Gap(visible,sent));baseline=std::max(baseline,Gap(Pose(sample.oldRig,q),sent));
        }
        Require(owner::afterDeathImpactPlacements.load()==before+3&&f.poseCalls==0&&c.s.npc.Position().position==npc&&
                baseline>.94f&&maximum<.12f,"three emitted placements preserve native poses, the defender and the local player's body");
        std::printf("Shipyard closing knife %s: 3/3, r144 %.5f m, attached replay %.5f m\n",host?"host":"guest",baseline,maximum);
    }
    Require(accept(end)&&!accept(end),"settle the signed end only once for this enemy");
    if(state==LastAction::Attached&&end.playedMs==1470){
        service(start+1410);Require(!copy.closed&&copy.notedHold&&!aborts,"a young observer copy finishes its signed duration");
    }
    auto due=start+end.playedMs-16;
    if(state==LastAction::Attached&&end.playedMs==1470){
        fight=pd::Occupancy::OtherFight;
        service(due);Require(!copy.closed&&!aborts,"preserve a competing local move");
        fight=pd::Occupancy::Unknown;++due;
    }
    service(due);Require(copy.closed&&aborts==(state==LastAction::Attached?1u:0u),"end exact copy once, leave completed or replacement actions alone");
    Require(!pd::impactEpoch.load()&&access().mode==owner::RootMode::Ordinary,"normal partner movement resumes once the copy clears");
    service(due+40);Require(!accept(end)&&aborts==(state==LastAction::Attached?1u:0u),"late repeat cannot cancel another action");
    owner::readPartnerImpact=savedReader;
}
inline void Run(){
    for(const bool host:{false,true})for(const bool survives:{false,true}){
        const auto stream=Physical(host,survives);
        for(const auto state:{LastAction::Attached,LastAction::Over,LastAction::Replaced})Receiver(!host,stream,state);
    }
    std::puts("PASS r154 Shipyard signed impact end after roster death, both observers and physical release orders");
}
}
