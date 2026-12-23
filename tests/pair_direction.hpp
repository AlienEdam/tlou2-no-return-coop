#pragma once
#include "../src/pair_direction_native.hpp"
#include "../src/host_motion_timing.hpp"

namespace pair_direction_tests {
using namespace standalone::pair_direction;
namespace ph=standalone::guest_combat::paired_hit;
using contextual_dodge_motion_tests::Require;
constexpr Target life{81,4,900,901},other{81,5,902,903};
constexpr Binding g{25,29,11},h{42,45,16};
constexpr Observation released{Read::Released};
inline Observation Proof(bool host,Target t=life){return {Read::Paired,t,host?h:g};}
inline auto Sign(Bytes b){return ej::Hmac(r41_wound_tests::PairKey(),b);}
inline bool Verify(Bytes b,Bytes tag){
    const auto mac=Sign(b);return tag.size()==mac.size()&&std::equal(tag.begin(),tag.end(),mac.begin());
}
struct Session {
    U now=1000;
    Channel host,guest;
    Coordinator a,b;
    nr_enemy::Link H{11,22,1,3,now,true,true,true},G{11,22,1,3,now,true,false,true};
    std::vector<std::uint8_t> last;
    Session(){
        host.Connect(5,now);guest.Connect(9,now);
        for(unsigned i=0;i<3;++i)Step(released,released);
    }
    void Step(Observation physicalH,Observation physicalG,bool lose=false,Read binding=Read::Paired){
        now+=32;H.at=G.at=now;
        const auto onHost=[&](Target t){return Observation{binding,t,h};};
        const auto onGuest=[&](Target t){return Observation{binding,t,g};};
        b.Tick(guest,9,false,now,physicalG,onGuest);
        guest.Send(G,9,now,Sign,[&](Bytes packet){
            last.assign(packet.begin(),packet.end());
            if(!lose)Require(host.Receive(packet,H,5,now,Verify,.25),"signed guest sample");
        });
        a.Tick(host,5,true,now,physicalH,onHost);
        host.Send(H,5,now,Sign,[&](Bytes packet){
            if(!lose)Require(guest.Receive(packet,G,9,now,Verify,.25),"signed host decision");
        });
        b.Tick(guest,9,false,now,physicalG,onGuest);
    }
    void Winner(bool hostWins,Target t=life){
        for(bool server:{true,false}){
            const auto scope=server?5u:9u;
            const auto view=(server?host:guest).Current(scope);
            const auto& actor=server?h:g;
            Require(view.Find(scope,hostWins,t,now,actor.generation,actor.handle,actor.book)&&
                !view.Find(scope,!hostWins,t,now)&&!view.Find(scope,hostWins,t,now,actor.generation+1)&&
                !view.Find(scope,hostWins,t,now,actor.generation,actor.handle+1)&&
                !view.Find(scope,hostWins,t,now,actor.generation,actor.handle,actor.book+1),"one bound winner on each PC");
        }
    }
    void Free(){
        for(bool seat:{true,false})Require(!host.Current(5).Find(5,seat,life,now)&&
            !guest.Current(9).Find(9,seat,life,now),"both copies released");
    }
};
inline void Transport(){
    for(bool owner:{false,true}){
        Session s;
        s.Step(owner?Proof(true):released,owner?released:Proof(false));s.Winner(owner);
        const auto number=s.host.Current(5).seats[owner].claim.number;
        for(unsigned i=0;i<42;++i){
            s.Step(i==4?Observation{}:Proof(true),i==5?Observation{}:Proof(false),i==6,i==7?Read::Unknown:Read::Paired);
            s.Winner(owner);
            Require(s.host.Current(5).seats[owner].claim.number==number,"continuation retained one number");
        }
        const auto old=s.last;
        s.Step(released,released,true);
        s.Step(released,released);s.Free();
        Require(s.host.Receive(old,s.H,5,s.now,Verify,.25),"late authenticated retry ignored");
        s.Step(released,released);s.Free();
        const auto epoch=s.host.Epoch();
        auto damaged=old;damaged[17]^=1;
        Require(!s.host.Receive(damaged,s.H,5,s.now,Verify,.25),"bad signature ignored");
        Require(s.host.Epoch()!=epoch,"refusal disarms returns");
        s.Step(Proof(true),Proof(false));s.Winner(true);
        s.Step(released,Proof(false));s.Free(); // Losing action cannot take over.
        s.Step(released,released);
        s.Step(Proof(true,other),Proof(false));s.Winner(false);s.Winner(true,other);
        s.Step(released,released);s.Free();
        s.Step(released,Proof(false));s.Winner(false);
        s.Step(released,Proof(false),false,Read::Released);s.Free();
        s.Step(released,Proof(false));s.Free();
        s.Step(released,released);
        s.Step(released,Proof(false));s.Winner(false);
        const auto guestNumber=s.b.local.seat.claim.number;
        for(unsigned n=0;n<7;++n)s.Step(released,Proof(false),true);
        s.Free();
        s.Step(released,Proof(false)); // Exchange a fresh echo after the two-way outage.
        s.Step(released,Proof(false));s.Winner(false);
        Require(s.b.local.seat.claim.number==guestNumber,"fresh proof restores the same action");
        s.host.Connect(6,s.now);
        Require(!s.host.Receive(old,s.H,5,s.now,Verify,.25)&&!s.host.Current(5).scope,"retired scope");
    }
}
inline void Timing(){
    Session switcher;switcher.Step(Proof(true),released);
    const U later=switcher.now+256;
    Source challenger;challenger.Sample(Proof(false),later);
    Table change{challenger.seat,{}};
    switcher.host.Commit(5,change,change,0,switcher.host.Pending(5).sequence,later);
    Require(!switcher.host.Current(5).Find(5,false,life,later),"wait for withdrawal even after local expiry");
    auto& priority=standalone::stage_priority::decisions;
    priority.Route(5,true);
    priority.Received(5,life,216,0,1,1000,0,30);
    priority.Decide(5,life,216,216,0,1,99,2,900,1000);
    Source proposal;proposal.Sample(Proof(false),1000);proposal.Sample({},1384);
    proposal.Sample(Proof(false),1576);++proposal.seat.claim.number;
    Arbiter a;a.Update({proposal.seat,{}},1576,5);
    Require(!a.winners[0].Live(1576),"unreadable roles and new number cannot restore a loser");
    auto fresh=proposal;fresh.Sample(released,1580);fresh.Sample(Proof(false),1590);
    a.Update({fresh.seat,{}},1590,5);
    Require(a.winners[0].Live(1590),"real release and later start on the same life");
    priority.AttackEnded(5,other,99);priority.AttackEnded(5,life,98);
    Require(!proposal.seat.Allowed(5,false),"unrelated attack end");
    priority.AttackEnded(5,life,99);
    Require(proposal.seat.Allowed(5,false),"winning attack ended");
    priority.Route(0,false);
    for(U delay:{75u,150u}){
        Session s;
        const U start=s.now;
        s.b.Tick(s.guest,9,false,start,Proof(false),[](Target t){return Proof(false,t);});
        s.guest.Send(s.G,9,start,Sign,[&](Bytes sample){
            s.H.at=start+delay;
            Require(s.host.Receive(sample,s.H,5,s.H.at,Verify,double(delay)),"guest proposal");
            s.a.Tick(s.host,5,true,s.H.at,released,[](Target t){return Proof(true,t);});
            s.host.Send(s.H,5,s.H.at,Sign,[&](Bytes ack){
                s.G.at=start+2*delay;
                Require(s.guest.Receive(ack,s.G,9,s.G.at,Verify,double(delay)),"host grant");
                s.b.Tick(s.guest,9,false,s.G.at,Proof(false),[](Target t){return Proof(false,t);});
                const auto grant=s.guest.Current(9);
                Require(grant.Find(9,false,life,s.G.at)&&!grant.Find(9,false,life,s.H.at+Lease),
                    "guest approval spends one way and expires at the host deadline");
            });
        });
        Require(s.guest.Current(9).Find(9,false,life,start+2*delay),"guest-led fight works under delay");
    }
}
inline void Native(){
    namespace gc=standalone::guest_combat;
    const auto wasHost=gc::activeHost.exchange(true),wasGuest=gc::activeGuest.exchange(false);
    const auto practice=native_join::practiceProfile.exchange(false);
    for(bool hostWins:{false,true}){
        impact_release_tests::Contact c(true,hostWins?0:1);
        c.Play(0,hostWins?0:1);
        const auto body=c.pair.defenderBody;
        const auto actor=gc::Identify(body);
        const Target t{c.row.key.spawner,c.row.key.occurrence,c.row.peerId,actor.id};
        const U now=GetTickCount64();
        const auto own=hostWins?ph::Owner::Host:ph::Owner::Guest;
        const auto outside=hostWins?ph::Owner::Guest:ph::Owner::Host;
        const auto before=ph::PairedFloor(body,outside);
        Table active{};
        active[hostWins]={{t.spawner,t.occurrence,t.guestId,t.hostId,actor.handle.generation,1,now},
            {actor.handle.slot,actor.handle.generation,c.row.key.book},now+Lease,now};
        channel.Connect(c.scope,now);
        channel.Commit(c.scope,active,active,0);
        Require(before.outside&&before.owner==own&&ph::PairedFloor(body,outside).Loss(9,25)==8&&
            ph::PairedFloor(body,own).Loss(9,25)==25,"registered floor still follows participants");
        c.s.NpcAction({});
        const auto rule=ph::PairedFloor(body,outside);
        Require(!rule.outside&&rule.Loss(9,25)==25&&rule.Loss(1,25)==25&&
            !ph::OtherPlayer(body,native_join::native::Seat(hostWins?1:0),"outside"),"display cannot save 9 HP or suppress contact");
        Require(!paired_melee_hit_tests::SelectPair(actor.handle,standalone::r97_melee::DodgeLeft,false),"dodge unchanged");
        Require(!paired_melee_hit_tests::SelectPair(actor.handle,standalone::r97_melee::BackHeadStabFinisher,false),
            "a player-only opening cannot take a victim");
        for(const auto& rescue:standalone::grapple_rescue::Moves)
            Require(!standalone::engaged::DirectionCandidate(rescue.sync)&&!standalone::engaged::DirectionCandidate(rescue.entry),
                "buddy save outside the direction rule");
        auto& priority=standalone::stage_priority::decisions;priority.Route(c.scope,true);
        priority.Received(c.scope,t,216,0,1,now,0,35);
        priority.Decide(c.scope,t,216,216,0,1,99,2,now-610,now);
        Require(!ph::PairedFloor(body,outside).outside&&!Directs(c.scope,hostWins,t,now)&&
            !standalone::engaged::DirectionCandidate(0xc61603847d1ab5aaULL),"earlier attack and rear entry");
        priority.Route(0,false);channel.Connect(0,now);
        Require(!ph::PairedFloor(body,outside).outside,"no floor after exit");
    }
    gc::activeHost=wasHost;gc::activeGuest=wasGuest;native_join::practiceProfile=practice;
}
inline void Return(){
    namespace ht=standalone::host_timing;
    const ht::Pose prior{{18.17762f,2.175754f,-266.328125f},{0,1,0,0}};
    const ht::Pose next{{17.916878f,2.15556f,-266.946442f},{0,.02477555f,0,-.99969304f}};
    ht::Handback control;control.Draw(31016,100000,prior);control.pending=true;
    ht::Pose value{};
    Require(!control.Apply(31017,116667,next,value)&&control.large==1,"ordinary large correction control");
    namespace root=standalone::enemies::host_root;
    namespace motion=standalone::host_motion;
    root::State state;auto& playback=state.timed;
    const ht::PairWriter writer{ht::PairWriter::Controller,51,32,302};
    playback.BeginPair(writer);playback.Draw(31016,100000,prior,"controller");
    auto cancelled=playback;
    channel.Connect(19,500);cancelled.CheckChannel(channel.Epoch());
    cancelled.BeginPair(writer);cancelled.Draw(31016,100000,prior,"controller");cancelled.ReleasePair(116667,writer);
    channel.Connect(0,501);cancelled.CheckChannel(channel.Epoch());cancelled.Resume();
    Require(!cancelled.pair.seed.frame&&!cancelled.handback.pending,"clearing the channel disarms a pending return");
    auto& blend=playback.handback;playback.ReleasePair(116667,writer);
    motion::Choice choice{next,motion::Phase::Fresh};
    Require(root::PrepareReturn(state,choice,116667)&&choice.pose==prior,"one return from the displayed rig");
    root::WrittenReturn(state,116667);value=choice.pose;
    for(U i=1;i<=40;++i){
        const auto at=100000+i*16667;
        Require(i==1||blend.Apply(31016+i,at,next,value),"directed handback has a draw");
        Require((i!=1||prior==value)&&ht::Distance(value,blend.drawn)<.101&&ht::Angle(value,blend.drawn)<.135,
            "no first-frame turn or unbounded catch-up");
        if(i!=2)blend.Draw(31016+i,at,value);
    }
    Require(value==next&&blend.started==1&&blend.finished==1&&!blend.large,"one return to host");
}
inline void Run(){
    Transport();Timing();Native();Return();
    std::puts("PASS r679 guest grants at 75 and 150 ms, display-only health, attack lifetime and cancelled return");
    std::puts("PASS r679 same action resumes, attack priority, rear grab excluded and missed second draw bounded");
    std::puts("PASS r679 one verified melee pair per life, outside floor, ordered release and displayed return");
}
}
