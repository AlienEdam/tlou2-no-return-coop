#pragma once
#include "../src/enemy_transport.hpp"
#include "../src/awareness.hpp"
#include "../src/guest_hit_owners.hpp"

namespace r15_awareness_fixture {
namespace aw=standalone::r15_awareness;
using aw::Id;
struct Native {
    Id enemy{965};
    std::array<Id,2> players{54,76};
    unsigned aware{},calls{},failOn{},writes{};
    bool combat{};
    bool Faulted()const{return failOn&&calls>=failOn;}
    Id Call(const encounter_start_pin::Target& pin,Id count,const Id* args){
        ++calls;
        Check(args&&args[0]==enemy,"awareness native runs on the resolved hostile");
        if(Faulted())return 0;
        if(pin.rva==aw::Pins[1].rva){Check(count==1,"combat query has one subject");return combat;}
        Check((count==2||count==3)&&(args[1]==players[0]||args[1]==players[1]),"native binds one of the two current seated players");
        const unsigned bit=args[1]==players[0]?1u:2u;
        if(pin.rva==aw::Pins[0].rva){Check(count==2,"awareness query reads one player");return (aware&bit)!=0;}
        Check(pin.rva==aw::Pins[2].rva&&count==3&&args[2]==3,"awareness uses r97's stock native and alert argument");
        // The stock procedure need not return a true value. Only the next read confirms exposure.
        ++writes;return 0;
    }
};
inline void Decisions(){
    Native game;
    auto observation=aw::ReadAwareness(game,game.enemy,game.players);
    Check(observation.valid&&!observation.mask&&!observation.combat&&game.calls==3,"hidden players leave the room in native stealth");
    game.combat=true;
    observation=aw::ReadAwareness(game,game.enemy,game.players);aw::Episode unrelated;
    auto d=unrelated.Observe(100,observation.mask,observation.combat,false);
    Check(!d.publish&&!d.alert&&!d.confirmed,"NPC fighting another actor cannot expose the team");
    game.aware=2;game.calls=0;
    observation=aw::ReadAwareness(game,game.enemy,game.players);
    Check(observation.valid&&observation.mask==2&&game.calls==2,"partner awareness independently establishes exposure");
    for(unsigned origin=0;origin<2;++origin){
        aw::Episode e;const unsigned seen=1u<<origin,missing=3u^seen;
        d=e.Observe(1000,seen,false,false);
        Check(d.publish&&d.alert==missing&&!d.confirmed,"either owner propagates to their missing partner");
        e.Published();e.Attempt(1-origin,1000);
        d=e.Observe(1100,seen,true,false);
        Check(!d.publish&&!d.alert&&!d.confirmed,"rate-limited retries wait for a game readback");
        d=e.Observe(1260,seen,true,false);
        Check(!d.publish&&d.alert==missing,"a silently refused native request gets a bounded retry");
        e.Attempt(1-origin,1260);
        d=e.Observe(1350,3,false,false);
        Check(d.confirmed&&!d.alert&&!d.publish,"only both native awareness flags confirm the shared exposure");
        Check(!e.Observe(1400,3,false,false).confirmed,"one shared episode records one confirmation");
        Check(!e.Observe(1480,0,false,false).alert,"both players hiding never causes a forced re-alert");
        d=e.Observe(1560,seen,false,false);
        Check(d.alert==missing&&!d.publish,"one lost owner can be restored once after confirmation");
        e.Attempt(1-origin,1560);
        Check(!e.Observe(1870,seen,false,false).alert,"ongoing resistance cannot generate unlimited native calls");
        e.Observe(2000,0,false,false);e.Observe(2850,0,false,false);
        Check(e.Observe(3000,seen,false,false).publish,"a new real detection after shared stealth is propagated again");
    }
    aw::Episode remote;
    d=remote.Observe(1000,0,false,true);
    Check(d.alert==3&&!d.publish,"a verified remote sighting wakes both local seats without echoing");
    remote.Attempt(0,1000);remote.Attempt(1,1000);
    Check(!remote.Observe(1100,0,false,true).alert,"duplicate incoming data cannot reset native retry throttles");
    d=remote.Observe(1350,1,false,false);
    Check(d.alert==2&&!d.publish,"native awareness caused by remote application does not echo");
    Check(aw::MakeAware(game,game.enemy,game.players[1])&&game.writes==1,"a void native dispatch does not claim readback");
    game.calls=0;game.failOn=2;
    Check(!aw::ReadAwareness(game,game.enemy,game.players).valid,"a fault reading the second owner discards partial evidence");
}
inline void AliasedSeat(){
    namespace mem=native_join::native;
    alignas(16) std::array<std::uint8_t,256> object{};
    std::array<std::uintptr_t,2> canonical{},alias{};
    const auto body=reinterpret_cast<std::uintptr_t>(object.data());canonical[1]=alias[1]=body;
    const mem::Handle seat{reinterpret_cast<std::uintptr_t>(alias.data()),7};
    const mem::Handle original{reinterpret_cast<std::uintptr_t>(canonical.data()),7};
    const Id actorId=633;
    std::memcpy(object.data()+0x80,&original.slot,sizeof(original.slot));
    std::memcpy(object.data()+0x94,&original.generation,sizeof(original.generation));
    std::memcpy(object.data()+0xc0,&actorId,sizeof(actorId));
    const auto owner=standalone::guest_combat::Identify(body);
    Check(seat!=owner.handle&&aw::SeatOwns(body,mem::Resolve(seat),owner),"awareness accepts a seat alias resolving to the same canonical actor");
    auto recycled=seat;++recycled.generation;
    Check(!aw::SeatOwns(body,mem::Resolve(recycled),owner),"a recycled alias generation cannot expose the replacement actor");
    canonical[1]=0;
    Check(!aw::SeatOwns(body,mem::Resolve(seat),owner),"a valid seat alias alone cannot replace the canonical backlink");
}
inline void Pairing(){
    nr_enemy::View v;v.key={3,4,5,901,55,2};v.alive=v.paired=v.peerAlive=true;v.peerId=77;
    nr_enemy::Link h{11,22,3,4,1000,true,true,true},j=h;j.host=false;
    const aw::Target subject{901,55,77,2};
    Check(aw::Paired(v,h)==subject,"host identifies its local and peer hostile IDs");
    std::swap(v.key.id,v.peerId);Check(aw::Paired(v,j)==subject,"join produces the identical canonical pair");
    auto wrong=j;++wrong.encounter;Check(!aw::Paired(v,wrong),"identical actor in another encounter is refused");
    v.friendly=true;Check(!aw::Paired(v,j),"friendly encounters cannot wake their actors");
    v.friendly=false;v.killed=true;Check(!aw::Paired(v,j),"a terminal enemy cannot be revived by an alert");
    v.killed=false;v.peerAlive=false;Check(!aw::Paired(v,j),"a missing live peer body is excluded");
}
inline void Wire(bool senderIsHost){
    nr_enemy::Link from{11,22,3,4,1000,true,senderIsHost,true},to=from;to.host=!from.host;
    aw::Channel sender,receiver;
    encounter_join::Digest secret{};secret[5]=32;nr_enemy::Signer signer(secret);
    auto sign=[&](auto data){return signer.Mac(data);};
    auto verify=[&](auto data,auto mac){const auto expected=signer.Mac(data);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    using Packet=std::vector<std::uint8_t>;std::vector<Packet> traffic;
    auto tx=[&](std::span<const std::uint8_t> bytes){traffic.emplace_back(bytes.begin(),bytes.end());};
    const aw::Target a{301,110,220,0},b{301,111,221,1},wrongNpc{301,110,221,0};
    Check(sender.Publish(7,1000,a)&&sender.Publish(7,1001,b),"two witnessed enemies enter the same signed stream");
    sender.Send(from,7,1010,sign,tx);
    Check(traffic.size()==1&&aw::Channel::Marker(traffic[0])&&traffic[0].size()==128,"two scoped exposure records share one signed datagram");
    const Packet first=traffic[0];auto altered=first;altered.back()^=1;
    receiver.Receive(altered,to,19,1011,verify);
    receiver.Receive(first,from,19,1011,verify);
    auto old=to;++old.hostBoot;receiver.Receive(first,old,19,1011,verify);old=to;++old.joinBoot;receiver.Receive(first,old,19,1011,verify);
    old=to;++old.run;receiver.Receive(first,old,19,1011,verify);old=to;++old.encounter;receiver.Receive(first,old,19,1011,verify);
    Check(!receiver.Take(19,1012,a),"MAC, reflected role, boot and encounter changes cannot leak exposure");
    sender.Send(from,7,1050,sign,tx);Check(traffic.size()==1,"packet loss does not cause resends on every frame");
    sender.Send(from,7,1090,sign,tx);Check(traffic.size()==2,"an unacknowledged sighting is retransmitted");
    receiver.Receive(traffic.back(),to,19,1091,verify);
    Check(!receiver.Take(19,1092,wrongNpc)&&receiver.Take(19,1092,a),"matching spawn alone cannot apply an alert to a different body");
    receiver.Receive(first,to,19,1093,verify);
    Check(!receiver.Take(19,1094,a)&&receiver.Take(19,1094,b),"duplicates are idempotent without losing the second hostile");
    traffic.clear();receiver.Send(to,19,1095,sign,tx);
    Check(traffic.size()==1&&traffic.front().size()==72,"the receiving PC acknowledges the accepted burst");
    sender.Receive(traffic[0],from,7,1096,verify);traffic.clear();sender.Send(from,7,1190,sign,tx);
    Check(traffic.empty(),"delivery acknowledgement ends all retransmissions");
    Check(sender.Publish(7,1200,b),"a different native detection episode can be sent again");
    sender.Send(from,7,1250,sign,tx);receiver.Receive(traffic.back(),to,19,1251,verify);
    Check(!receiver.Take(20,1252,b)&&!receiver.Take(19,1253,b),"advancing scope flushes pending data and stale callbacks cannot resurrect it");
    aw::Channel delayed;traffic.clear();from.at=to.at=3500;
    Check(delayed.Publish(3,1750,a),"a delayed native exposure queues until its deadline");
    delayed.Send(from,3,3550,sign,tx);
    aw::Channel late;late.Receive(traffic.at(0),to,3,3551,verify);
    Check(!late.Take(3,3752,a),"a delayed resend retains its first observation age across the network");
    traffic.clear();Check(delayed.Publish(4,3700,a),"new scope clears expired in-flight events");
    from.at=5800;delayed.Send(from,4,5800,sign,tx);Check(traffic.empty(),"outgoing expired exposure cannot wake a new fight");
}

namespace state=standalone::r20_awareness;
inline void EngagementOrigin(){
    const std::array<Id,2> players{54,76};
    Check(state::Engaged(1,0,0,0,54,players)&&state::Engaged(2,0,0,0,76,players),
        "independent stock detection of either bound player establishes host engagement");
    Check(!state::Engaged(3,3,0,0,54,players)&&!state::Engaged(2,2,2,0,76,players),
        "reciprocal MakeAware readbacks cannot echo as a host heartbeat even if both players remain flagged");
    Check(state::Engaged(3,3,0,1,54,players)&&state::Engaged(3,3,0,2,76,players),
        "fresh stock sight of the actual P1 or P2 target can independently confirm engagement after both awareness bits were relayed");
    Check(!state::Engaged(3,3,0,1,76,players)&&!state::Engaged(3,3,0,2,54,players)&&
          !state::Engaged(3,3,0,3,99,players)&&!state::Engaged(1,1,0,2,76,players),
        "sight of a different player, a third-party target, and a selected player without an awareness bit keep stock eligibility");
    Check(!state::Engaged(2,0,2,0,76,players)&&state::Engaged(2,0,2,2,76,players),
        "a perception-assist grant needs new direct stock sight before it can sustain engagement");
    Check(!state::Engaged(3,0,0,0,0,players)&&!state::Engaged(3,0,0,0,99,players)&&!state::Engaged(0,0,0,0,54,players),
        "target reset, a third-party target and restored native stealth all produce a clear");
}
struct EngagementPair {
    using Packet=std::vector<std::uint8_t>;
    static constexpr Id HostScope=7,GuestScope=19,H=51000,G=2100;
    static constexpr unsigned HostSlot=2,GuestSlot=5;
    aw::Channel p1,p2;
    nr_enemy::Signer signer{encounter_join::Digest{}};
    state::Binding host{{301,110,220,0},13,{110,810,4},{34,820,7},{48,830,8}};
    state::Binding guest{{301,110,220,0},25,{220,910,2},{67,920,14},{90,930,19}};
    static nr_enemy::Link Link(bool isHost,Id now){return {11,22,3,4,now,true,isHost,true};}
    EngagementPair(){
        p1.authority.Begin(Link(true,H),HostScope,H,true);
        p2.authority.Begin(Link(false,G),GuestScope,G,true);
    }
    void Observe(Id now,bool exposed){p1.authority.ObserveHost(Link(true,now),HostScope,HostSlot,host,now,exposed);}
    std::optional<state::State> Read(Id now){return p2.authority.Guest(Link(false,now),GuestScope,GuestSlot,guest,now);}
    Packet Send(bool isHost,Id now){
        Packet result;
        auto sign=[&](auto data){return signer.Mac(data);};
        auto send=[&](auto data){Check(result.empty(),"one engagement batch fits one datagram");result.assign(data.begin(),data.end());};
        (isHost?p1:p2).Send(Link(isHost,now),isHost?HostScope:GuestScope,now,sign,send);
        return result;
    }
    void Receive(const Packet& packet,const nr_enemy::Link& dst,Id scope,Id now){
        auto verify=[&](auto data,auto mac){const auto expected=signer.Mac(data);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
        (dst.host?p1:p2).Receive(packet,dst,scope,now,verify);
    }
    void Deliver(const Packet& packet,bool toHost,Id now){Receive(packet,Link(toHost,now),toHost?HostScope:GuestScope,now);}
    Packet Round(Id hostNow,Id guestNow){
        auto q=Send(false,guestNow);Check(q.size()==106&&aw::Channel::Marker(q),"P2 signs a current native binding challenge");
        Deliver(q,true,hostNow);auto a=Send(true,hostNow);
        Check(a.size()==136&&aw::Channel::Marker(a),"P1 signs its scoped actor generation and response");
        Deliver(a,false,guestNow);return a;
    }
    Packet Prime(){
        Observe(H+1,true);Check(!Read(G+1),"each guest binding begins with stock eligibility");
        // The workers sampled their local clocks before the script posted each binding.
        Round(H,G);Check(!Read(G),"the first answer binds the host generation without temporarily inventing a stealth or combat result");
        auto p=Round(H,G);const auto s=Read(G);
        Check(s&&s->engaged&&s->expiresAt==G+state::LifetimeMs&&s->revision==p2.authority.Revision(GuestSlot),
            "the challenge proves both distinct native bindings with different system uptimes and a one-ms thread inversion");
        return p;
    }
};
inline void EngagementWire(){
    using F=EngagementPair;F f;const auto positive=f.Prime();
    const auto original=f.Read(F::G);const auto firstRevision=original->revision;
    Check(f.Send(false,F::G+179).empty()&&f.Send(true,F::H+179).empty(),"steady awareness has a bounded heartbeat");
    f.Observe(F::H+180,true);f.Round(F::H+180,F::G+180);
    const auto renewed=f.Read(F::G+181);
    Check(renewed&&renewed->engaged&&renewed->expiresAt==F::G+930&&renewed->revision==firstRevision,
        "an unchanged current heartbeat renews the original source deadline without interrupting the selector");
    f.Observe(F::H+191,false);const auto clear=f.Send(true,F::H+191);
    auto damaged=clear;damaged.back()^=1;f.Deliver(damaged,false,F::G+191);
    f.Deliver(clear,true,F::H+191);
    auto wrong=F::Link(false,F::G+191);++wrong.hostBoot;f.Receive(clear,wrong,F::GuestScope,F::G+191);
    wrong=F::Link(false,F::G+191);++wrong.joinBoot;f.Receive(clear,wrong,F::GuestScope,F::G+191);
    wrong=F::Link(false,F::G+191);++wrong.encounter;f.Receive(clear,wrong,F::GuestScope,F::G+191);
    wrong=F::Link(false,F::G+191);++wrong.run;f.Receive(clear,wrong,F::GuestScope,F::G+191);
    Check(f.Read(F::G+191)->engaged,"wrong signature, direction, boots, run or encounter cannot clear an active enemy");
    f.Deliver(clear,false,F::G+195);
    Check(f.p2.authority.Revision(F::GuestSlot)!=firstRevision,"a signed clear revokes a published animation decision before the next script poll");
    const auto hidden=f.Read(F::G+196);
    Check(hidden&&!hidden->engaged&&hidden->expiresAt==F::G+930,"a current host clear reaches P2 on its existing ticket immediately");
    f.Deliver(positive,false,F::G+210);f.Deliver(clear,false,F::G+220);
    Check(!f.Read(F::G+221)->engaged&&f.Read(F::G+222)->expiresAt==hidden->expiresAt,
        "reordered positive and duplicate clear neither change nor extend the deadline");
    Check(!f.Read(F::G+930),"the explicit clear also expires and returns eligibility to stock");
    f.Deliver(positive,false,F::G+950);Check(!f.Read(F::G+950),"expired replay cannot start an engagement again");
}
inline void EngagementIdentity(){
    using F=EngagementPair;F f;const auto old=f.Prime();
    f.p1.authority.Forget(F::Link(true,F::H+10),F::HostScope,F::HostSlot,F::H+10);
    f.Deliver(f.Send(true,F::H+11),false,F::G+11);
    Check(!f.Read(F::G+12)->engaged,"host death withdraws the exact bound enemy with a signed clear");
    ++f.host.npc.generation;f.Observe(F::H+20,true);f.Deliver(f.Send(true,F::H+20),false,F::G+20);
    Check(!f.Read(F::G+20),"a reused host NPC first retires all proof of the old host generation");
    auto fresh=f.Round(F::H+21,F::G+21);
    const auto rebound=f.Read(F::G+21);Check(rebound&&rebound->engaged,"a new two-sided challenge can prove the replacement");
    ++f.host.seat1.generation;f.Observe(F::H+22,true);f.Deliver(f.Send(true,F::H+22),false,F::G+22);
    Check(!f.Read(F::G+22),"a swapped host participant invalidates an active positive before signing the new participant");
    fresh=f.Round(F::H+23,F::G+23);
    ++f.guest.seat0.generation;Check(!f.Read(F::G+25),"changing the physical P2 immediately invalidates the published source");
    f.Deliver(fresh,false,F::G+26);f.Deliver(old,false,F::G+27);
    Check(!f.Read(F::G+28),"packets for previous guest generations cannot attach to the same native IDs");
    f.Round(F::H+29,F::G+29);f.Round(F::H+30,F::G+30);
    const auto before=f.Read(F::G+30);
    ++f.guest.book;Check(!f.Read(F::G+31)&&f.p2.authority.Revision(F::GuestSlot)!=before->revision,
        "new roster generations retire all guest selector snapshots");
    ++f.guest.npc.slot;++f.guest.npc.generation;++f.guest.target.ordinal;
    Check(!f.Read(F::G+32),"a distinct spawn occurrence and canonical body require a new ticket");
    f.Deliver(fresh,false,F::G+33);Check(!f.Read(F::G+34),"a prior actor ID alone cannot authorize the replaced spawn");
    f.p2.authority.Begin(F::Link(false,F::G+40),F::GuestScope+1,F::G+40,true);
    f.Deliver(old,false,F::G+41);
    Check(!f.Read(F::G+42),"stale script or network passes cannot reselect a retired room");
}
inline void EngagementTiming(){
    using F=EngagementPair;F f;f.Prime();
    f.Observe(F::H+210,true);f.Read(F::G+210);
    const auto q=f.Send(false,F::G+210);f.Deliver(q,true,F::H+220);
    const auto delayed=f.Send(true,F::H+600);
    f.Deliver(delayed,false,F::G+230);
    const auto s=f.Read(F::G+231);
    Check(s&&s->engaged&&s->expiresAt==F::G+590,"the host's actual source age shortens a fresh guest response");
    Check(!f.Read(F::G+590),"re-reading the same signed proof never extends its original deadline");
    f.Observe(F::H+800,true);f.Read(F::G+800);
    const auto lateQuery=f.Send(false,F::G+800);f.Deliver(lateQuery,true,F::H+800);
    const auto late=f.Send(true,F::H+800);
    f.Read(F::G+1560);f.Deliver(late,false,F::G+1560);
    Check(!f.Read(F::G+1560),"an unseen packet delayed beyond its original guest ticket receives no extra lifetime");
    const auto next=f.Send(false,F::G+1561);f.Deliver(next,true,F::H+1561);
    Check(f.Send(true,F::H+1561).empty(),"continuous guest requests cannot sustain expired host observations");
}
}
inline void R15AwarenessUnits(){
    r15_awareness_fixture::Decisions();r15_awareness_fixture::AliasedSeat();r15_awareness_fixture::Pairing();
    r15_awareness_fixture::Wire(true);r15_awareness_fixture::Wire(false);
    r15_awareness_fixture::EngagementOrigin();r15_awareness_fixture::EngagementWire();
    r15_awareness_fixture::EngagementIdentity();r15_awareness_fixture::EngagementTiming();
}
