#pragma once
#include "tests_contextual_dodge_motion.hpp"
#include <cstdio>

namespace ground_motion_tests {
using namespace contextual_dodge_motion_tests;
namespace gm=standalone::ground_motion;

struct Wire {
    state::Channel& channel;
    bool sourceGuest{};
    Id at=100000,us=9000000;
    state::Frame f{};
    const join_flow::Bytes32 secret{21,100};
    Wire(state::Channel& c,bool guest):channel(c),sourceGuest(guest){
        channel.Bind(ticket,scene,remoteLook);
        f.owner={scene,remoteLook,7};f.ownerAlive=true;f.lifeStartSeq=1;f.locator.rotation[3]=1.f;
        f.commands.assign(12,0);f.commands[9]=8;
    }
    bool Emit(state::Kind kind,Id stamp,bool corrupt=false){
        const auto payload=kind==state::Kind::State?state::Encode(f):f.commands;
        auto packet=state::Wrap({kind,f.owner,f.seq,stamp},sourceGuest,secret,payload);
        if(corrupt)packet.back()^=1;
        state::Header h;join_flow::Span content;
        return state::Open(packet,!sourceGuest,secret,h,content)&&channel.Receive(h,content,ticket,at,static_cast<double>(at));
    }
    void Next(unsigned ms=20){++f.seq;at+=ms;us+=ms*1000ull;}
    void Pair(bool reverse=false){Next();
        const auto a=state::Kind::Animation,s=state::Kind::State;
        Require(Emit(reverse?a:s,us)&&Emit(reverse?s:a,us),"two signed owner packet types qualified normally");
    }
    void Quiet(){for(unsigned i=0;i<33;++i)Pair((i&1)!=0);}
    Id Witness()const{return channel.FootMotionWitness(ticket,scene,remoteLook,at);}
};

inline void Authenticated(bool guest){
    state::Channel chan;Wire w(chan,guest);
    for(unsigned i=0;i<48;++i){w.Next();Require(w.Emit(state::Kind::State,w.us),"cached states still enter the movement receiver");}
    Require(!w.Witness(),"even one second of signed fallback state cannot prove physical stillness");
    w.Next();Require(!w.Emit(state::Kind::Animation,w.us,true)&&w.Emit(state::Kind::State,w.us),"wrong MAC never confirms an owner read");
    w.Next();Require(w.Emit(state::Kind::State,w.us)&&w.Emit(state::Kind::Animation,w.us+1)&&!w.Witness(),"different owner timestamps cannot match");
    for(unsigned i=0;i<22;++i)w.Pair();
    Require(!w.Witness(),"a short stop preserves footsteps");
    for(unsigned i=0;i<14;++i){w.f.locator.rotation[3]=(i&1)?1.f:-1.f;w.f.locator.position[0]=(i&1)?.0008f:0.f;w.Pair();}
    Require(w.Witness()!=0,"signed stationary native root tolerates serialization jitter and quaternion double covering");
    w.Next();Require(w.Emit(state::Kind::Animation,w.us)&&w.Witness()!=0,"one in-flight adjacent animation may bridge a just-confirmed stationary pair");
    Require(w.Emit(state::Kind::State,w.us)&&w.Witness()!=0,"reordered matching packets may certify the same source frame");
    Require(!w.Emit(state::Kind::State,w.us)&&!w.Emit(state::Kind::Animation,w.us),"duplicate packets do not enter the source history");
    w.at+=126;Require(!w.Witness(),"freshness cannot be renewed by a duplicate");w.Quiet();
    w.f.locator.position[0]+=.035f;w.Next();Require(w.Emit(state::Kind::State,w.us)&&!w.Witness(),"a moving state immediately reopens native gait before its animation arrives");
    Require(w.Emit(state::Kind::Animation,w.us)&&!w.Witness(),"movement begins a fresh quiet interval");
    w.Quiet();Require(w.Witness()!=0,"settled source may qualify again");
    for(unsigned i=0;i<6;++i){w.f.locator.position[0]+=.006f;w.Pair();}
    Require(!w.Witness(),"many small steps accumulate against the stationary anchor");
    w.Quiet();w.f.locator.rotation={0,.08715574f,0,.9961947f};w.Pair();Require(!w.Witness(),"turning in place preserves a planted turn");
    w.Quiet();w.f.locator.position[1]+=.10f;w.Pair();Require(!w.Witness(),"vertical movement and landings reopen native footsteps");
    for(unsigned flag:{3,4,5,6,7,8}){
        w.Quiet();Require(w.Witness()!=0,"reestablished quiet control");
        w.f.flags[flag]=1;w.Pair();Require(!w.Witness(),"signed sprint/jump/fire/reload/melee/fly veto");
        w.f.flags[flag]=0;
    }
    w.Quiet();w.f.flags[1]=1;w.Pair();Require(!w.Witness(),"stance transition rearms native contacts");
    w.Quiet();++w.f.seq;w.Pair();Require(!w.Witness(),"dropped source sequence restarts the observation");
    w.Quiet();w.us-=100000;w.Pair();Require(!w.Witness(),"source clock reversal cannot certify stillness");
    w.Quiet();w.at-=90;w.Pair();Require(!w.Witness(),"receiver clock reversal cannot certify stillness");
    w.Quiet();w.f.ownerAlive=false;w.f.lifeStartSeq=w.f.seq+1;w.Pair();Require(!w.Witness(),"dead source has no stationary gait proof");
    w.f.ownerAlive=true;w.f.lifeStartSeq=w.f.seq+1;w.Pair();Require(!w.Witness(),"new life starts from empty proof");
    w.Quiet();++w.f.owner.stream;w.Pair();Require(!w.Witness(),"a new owner stream starts from empty proof");
    w.Quiet();chan.Bind(ticket+1,scene,remoteLook);Require(!w.Witness(),"a new local binding ticket retires the old source");
    chan.Disconnect();
}

inline void Staggered(bool stateLeads){
    state::Channel channel;Wire w(channel,false);w.Quiet();Require(w.Witness()!=0,"initially still source");
    const auto lead=stateLeads?state::Kind::State:state::Kind::Animation;
    const auto lag=stateLeads?state::Kind::Animation:state::Kind::State;
    w.Next();Require(w.Emit(lead,w.us)&&w.Witness()!=0,"one packet ahead may bridge a freshly certified pair");
    for(unsigned i=0;i<55;++i){
        const auto previous=w.f.seq;const auto oldUs=w.us;w.Next();const auto next=w.f.seq;
        Require(w.Emit(lead,w.us)&&!w.Witness(),"two unconfirmed source frames never extend a certificate");
        w.f.seq=previous;Require(w.Emit(lag,oldUs)&&w.Witness()!=0,"the earlier signed pair qualifies the newest adjacent packet throughout sustained interleave");
        w.f.seq=next;
    }
    w.at+=61;Require(!w.Witness(),"the single-frame grace never becomes a stale locator license");
    channel.Disconnect();
}

inline void NativeSeats(bool sourceGuest){
    Fixture f;NativeLease native(f,sourceGuest);f.Rows(false);
    namespace tw=standalone::tw_player_native;
    namespace anim=standalone::animation;
    const auto old=anim::publishedBinding.load();
    const auto reader=gm::reader.exchange(&tw::PartnerGroundStill);
    struct Restore {anim::LeasePtr lease;gm::Reader read;~Restore(){gm::reader.store(read);anim::publishedBinding.store(lease);state::frames.Disconnect();}} restore{old,reader};
    anim::Binding b{};b.local=f.physical.handle;b.partner=f.replica.handle;b.place=scene;b.look=remoteLook;b.ticket=ticket;
    const auto lease=std::make_shared<const anim::Lease>(b);anim::publishedBinding.store(lease);
    Wire w(state::frames,sourceGuest);w.Quiet();
    const auto permits=[&]{return gm::SustainedStill(f.actor,w.at);};
    Require(permits()&&!gm::SustainedStill(Address(f.physical.object),w.at)&&!gm::SustainedStill(Address(f.enemy),w.at),"both role directions certify only the selected partner");
    Put(f.actor+0x180,remoteLook+1);Require(!permits(),"changed outfit cannot use earlier motion proof");Put(f.actor+0x180,remoteLook);
    players::dodgeBody=f.actor;players::dodgeUntil=w.at+180;Require(!permits(),"a confirmed dodge keeps its local footwork");players::dodgeBody=0;players::dodgeUntil=0;
    f.Rows(true,false);Require(!permits(),"an active single-participant melee action keeps its footwork");
    f.Rows(true,true);Require(!permits(),"a shared grab or melee keeps its footwork");f.Rows(false);
    Put(f.actor+0x94,std::uint32_t{15});Require(!permits(),"recycled partner generation cannot use the old motion proof");Put(f.actor+0x94,std::uint32_t{14});
    Put(Address(f.replica.health)+0x40,std::int32_t{});Require(!permits(),"locally dead body is ineligible");Put(Address(f.replica.health)+0x40,std::int32_t{10});
    b.place.start+=1;anim::publishedBinding.store(std::make_shared<const anim::Lease>(b));Require(!permits(),"changed room cannot inherit stationary evidence");
    anim::publishedBinding.store(lease);Require(permits(),"restored exact control is still fresh");
    const auto session=tw::publicSession.exchange({});Require(!permits(),"closed authenticated session is ineligible");tw::publicSession.store(session);
    state::frames.Bind(ticket,scene,remoteLook);Require(!permits(),"even an identical same-room binding resets a new actor's motion");
}
inline void Run(){
    for(bool guest:{false,true}){Authenticated(guest);Staggered(guest);NativeSeats(guest);}
    std::puts("PASS fresh signed owner motion gates stationary partner gait on both seats");
}
}
