#pragma once
#include "../src/breakable_glass_native.hpp"

namespace breakable_glass_tests {
namespace b=standalone::breakables;
namespace geo=b::geometry;
using b::Id;
using geo::Ptr;
using Bytes=std::vector<std::uint8_t>;

template<class T> void Store(Ptr address,const T& value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof(value));}
struct GlassGroup {
    std::array<std::uint8_t,0x270> object{};
    std::array<std::uint8_t,0x80> group{};
    std::array<std::uint8_t,geo::Stride*4> bodies{};
    std::array<std::array<std::uint8_t,0x20>,4> destruction{};
    std::array<std::array<std::int16_t,3>,4> pieces{};
    Id sid{},type{};
    explicit GlassGroup(Id id,Id kind):sid(id),type(kind){
        const auto owner=Owner(),g=reinterpret_cast<Ptr>(group.data());
        Store(owner+0xc0,sid);Store(owner+0x48,type);Store(owner+0x258,g);
        Store(g+8,owner);Store(g+0x14,4u);Store(g+0x60,Rigid(0));
        for(unsigned i=0;i<4;++i){
            const auto rigid=Rigid(i),parts=reinterpret_cast<Ptr>(destruction[i].data());
            Store(rigid+0x68,owner);Store(rigid+0x70,g);Store(rigid+0xc8,0x80200u);
            Store(rigid+0x84,static_cast<std::int16_t>(i));Store(rigid+0xd8,parts);
            pieces[i]={0,2,3};Store(parts+8,reinterpret_cast<Ptr>(pieces[i].data()));
            Count(i,3);
        }
    }
    Ptr Owner()const{return reinterpret_cast<Ptr>(object.data());}
    Ptr Rigid(unsigned slot)const{return reinterpret_cast<Ptr>(bodies.data())+slot*geo::Stride;}
    void Count(unsigned slot,std::uint16_t count){Store(reinterpret_cast<Ptr>(destruction[slot].data())+0x1a,count);}
    void Collapse(unsigned slot){Store(Rigid(slot)+0xc8,0x180200u);}
    static bool Joint(Ptr rigid,Id& name){
        std::int16_t index{};if(!geo::Read(rigid+0x84,index))return false;
        name=index<0?0:0xabc000ULL+static_cast<unsigned>(index);return true;
    }
    b::Key Key(unsigned slot)const{b::Key key;Check(geo::Identify(Rigid(slot),key,Joint),"capture authored key");return key;}
    Ptr Resolve(const b::Key& key)const{return geo::Resolve(key,[&](Id id){return id==sid?Owner():Ptr{};},Joint);}
};
inline b::Impact Hit(b::Cause cause){
    return {{1.25f,2.f,-8.5f,1.f},{0.6f,0.f,-0.8f,0.f},15.f,cause==b::Cause::Shot?4u:0u,
        {22.f,0.5f,3.f,1.f,0.f},cause==b::Cause::Shot?0x333dc56ddffd8ea0ULL:0};
}
inline void Identity(){
    GlassGroup a(11,100),bPeer(11,100),other(12,100),crate(11,101);
    auto key=a.Key(1);Check(a.Rigid(1)!=bPeer.Rigid(1)&&bPeer.Resolve(key)==bPeer.Rigid(1),"same authored pane at different addresses");
    Check(other.Resolve(key)==0&&crate.Resolve(key)==0,"same-looking object and wrong stock type refused");
    key.slot=2;Check(!bPeer.Resolve(key),"neighbor joint mismatch");key=bPeer.Key(2);
    Check(bPeer.Resolve(key)==bPeer.Rigid(2),"second pane owned by same object");
    key.slot=UINT16_MAX;Check(!bPeer.Resolve(key),"out of bounds rigid");
    key=a.Key(1);Store(bPeer.Rigid(1)+0x68,a.Owner());Check(!bPeer.Resolve(key),"cross-wired group rejected");
    std::swap(a.pieces[1][0],a.pieces[1][2]);
    Check(geo::State(a.Rigid(1))==geo::State(bPeer.Rigid(1)),"remaining piece hash ignores enumeration order");
    a.Count(1,2);Check(geo::State(a.Rigid(1))!=geo::State(bPeer.Rigid(1)),"partial fracture changes state");
    std::puts("PASS r295 authored breakable identity, neighboring panes and remaining-piece states");
}
inline void PairChannels(b::Channel& a,b::Channel& peer){
    nr_enemy::Signer signer{ej::Digest{}};
    const auto sign=[&](b::Span data){return signer.Mac(data);};
    const auto verify=[&](b::Span data,b::Span mac){const auto tag=sign(data);return std::equal(tag.begin(),tag.end(),mac.begin(),mac.end());};
    auto exchange=[&](b::Channel& from,b::Channel& to){
        from.Send(1000,sign,[&](b::Span packet){Check(to.Receive(packet,1000,verify),"signed breakable offer accepted");return true;});
    };
    exchange(a,peer);exchange(peer,a);exchange(a,peer);
    Check(a.Enabled()&&peer.Enabled(),"two scoped offers enable shared breakage");
}
inline void RoundTrip(bool host,native_join::Scene scene,b::Cause cause,bool already){
    GlassGroup owner(11,scene==native_join::Scene::Hub?301:302),copy(11,owner.type);
    const b::Room room{11,22,7,8,16,{101,102,scene==native_join::Scene::Encounter?5u:0u},scene};
    b::Seat from{room,host},to{room,!host};b::Channel sender,receiver;
    sender.Bind(from,1000);receiver.Bind(to,1000);PairChannels(sender,receiver);
    b::Break event{owner.Key(1),geo::State(owner.Rigid(1)),b::Collapsed,cause,Hit(cause)};
    event.detached=b::Detached({0,2,3},{});
    owner.Collapse(1);if(already)copy.Collapse(1);
    Check(sender.Publish(from,event,1001),"physical owner publishes observed change");
    nr_enemy::Signer signer{ej::Digest{}};
    const auto sign=[&](b::Span bytes){return signer.Mac(bytes);};
    const auto verify=[&](b::Span bytes,b::Span mac){const auto tag=sign(bytes);return std::equal(tag.begin(),tag.end(),mac.begin(),mac.end());};
    Bytes packet,ack;auto capture=[](Bytes& dst){return [&dst](b::Span p){dst.assign(p.begin(),p.end());return true;};};
    sender.Send(1002,sign,capture(packet));
    b::Packet decoded;Check(!packet.empty()&&b::Decode(b::Span(packet).first(packet.size()-32),decoded)&&decoded.change==event,"all signed geometry and cause round-trip");
    auto forged=packet;forged.back()^=1;
    Check(!receiver.Receive(forged,1003,verify)&&!sender.Receive(packet,1003,verify),"bad MAC and reflected player refused");
    Check(receiver.Receive(packet,1004,verify)&&receiver.Receive(packet,1004,verify),"two copies arrive before physics");
    unsigned calls{};bool loaded{};
    const auto apply=[&](b::Seat seat,const b::Break& e){
        Check(seat==to&&e==event,"peer room and exact impact");
        return b::Reconcile(e,[&](const b::Key& key){return loaded?copy.Resolve(key):Ptr{};},geo::State,
            [&](Ptr rigid,const b::Impact& hit){
                Check(rigid==copy.Rigid(1)&&hit==event.impact,"stock break on addressed pane with matching point and direction");
                ++calls;copy.Collapse(1);return true;
            },[&](Id state){return receiver.Known(seat,e.key,state);},geo::Attached);
    };
    receiver.Drain(1005,apply);Check(!calls,"unloaded target waits");
    loaded=true;receiver.Drain(1040,apply);
    Check(calls==(already?0u:1u)&&geo::State(copy.Rigid(1))==b::Collapsed&&geo::State(copy.Rigid(2))==event.before,"once, neighbor undisturbed");
    receiver.Send(1041,sign,capture(ack));Check(!ack.empty(),"completion acknowledged");
    Bytes retry;sender.Send(1125,sign,capture(retry));Check(retry==packet,"lost ack retransmits original serial");
    Check(receiver.Receive(retry,1126,verify),"completed serial receives another ack");receiver.Drain(1127,apply);
    receiver.Send(1128,sign,capture(ack));Check(sender.Receive(ack,1129,verify),"sender retires original change");
    Bytes extra;sender.Send(1260,sign,capture(extra));Check(extra.empty()&&calls==(already?0u:1u),"replay has no further effect or stock sound");
    to.room.guestBody++;receiver.Bind(to,1261);Check(!receiver.Receive(packet,1262,verify),"old body incarnation refused");
    receiver.Bind({},1263);Check(!receiver.Receive(packet,1264,verify),"legacy or unbound peer refuses replication");
}
inline void Partial(){
    GlassGroup copy(491,885);const auto key=copy.Key(1);
    const auto start=geo::State(copy.Rigid(1));copy.Count(1,2);const auto partial=geo::State(copy.Rigid(1));copy.Count(1,3);
    const b::Break first{key,start,partial,b::Cause::Shot,Hit(b::Cause::Shot)};
    const b::Break second{key,partial,b::Collapsed,b::Cause::Melee,Hit(b::Cause::Melee)};
    unsigned calls{};
    auto run=[&](const b::Break& e){return b::Reconcile(e,[&](const b::Key& k){return copy.Resolve(k);},geo::State,
        [&](Ptr,const b::Impact&){++calls;if(e.after==partial)copy.Count(1,2);else copy.Collapse(1);return true;},[](Id){return false;},geo::Attached);};
    Check(run(second)==b::Result::Wait&&run(first)==b::Result::Applied&&run(first)==b::Result::Already&&
        run(second)==b::Result::Applied&&run(first)==b::Result::Already&&calls==2,"out of order partial breaks reconcile");
    auto invalid=first;invalid.impact.direction[0]=std::numeric_limits<float>::quiet_NaN();
    Check(!b::Valid(invalid),"non-finite direction");invalid=first;invalid.cause=static_cast<b::Cause>(12);Check(!b::Valid(invalid),"unknown cause");
}
inline void Concurrent(){
    GlassGroup copy(711,303);const auto key=copy.Key(1);const auto start=geo::State(copy.Rigid(1));
    copy.Count(1,2);const auto ownerAfter=geo::State(copy.Rigid(1)); // owner lost child 3
    copy.pieces[1]={0,3,2};const auto localAfter=geo::State(copy.Rigid(1)); // copy already lost child 2
    Check(localAfter!=ownerAfter,"independent fragments have separate states");
    b::Break e{key,start,ownerAfter,b::Cause::Melee,Hit(b::Cause::Melee),b::Detached({0,2,3},{0,2})};
    unsigned calls{};
    const auto run=[&]{return b::Reconcile(e,[&](const b::Key& k){return copy.Resolve(k);},geo::State,
        [&](Ptr,const b::Impact&){++calls;copy.Count(1,1);return true;},[&](Id state){return state==start;},geo::Attached);};
    Check(run()==b::Result::Applied&&run()==b::Result::Already&&calls==1,"concurrent partial damage merges and only one new stock effect runs");
    const b::Room room{3,9,1,2,12,{3,5,88},native_join::Scene::Encounter};b::Channel owner,peer;
    owner.Bind({room,true},1000);peer.Bind({room,false},1000);PairChannels(owner,peer);
    // Span the full retail signed-index range in one impact, including a lost middle packet.
    e.detached=b::Detached({0,10001,21001,32767},{});
    Check(e.detached.bits.size()==4096&&owner.Publish({room,true},e,1001),"full-size signed piece mask");
    nr_enemy::Signer signer{ej::Digest{}};const auto sign=[&](b::Span bytes){return signer.Mac(bytes);};
    const auto verify=[&](b::Span bytes,b::Span mac){const auto tag=sign(bytes);return std::equal(tag.begin(),tag.end(),mac.begin(),mac.end());};
    std::vector<Bytes> frames;
    owner.Send(1002,sign,[&](b::Span p){frames.emplace_back(p.begin(),p.end());return true;});
    Check(frames.size()>1,"large authored slots fragmented");
    for(size_t i=frames.size();i-->1;){
        Check(frames[i].size()<=1280&&peer.Receive(frames[i],1003,verify)&&peer.Receive(frames[i],1004,verify),"reordered duplicate fragments");
    }
    Check(!peer.Pending()&&peer.Receive(frames[0],1005,verify)&&peer.Pending(),"incomplete mask never mutates physics");
    unsigned changes{};peer.Drain(1006,[&](b::Seat,const b::Break& received){Check(received==e,"all fragment slots restored");++changes;return b::Result::Applied;});
    for(auto& f:frames)Check(peer.Receive(f,1010,verify),"completed fragmented retry acknowledged");
    Check(changes==1&&!peer.Pending(),"one event after fragment replay");
    std::puts("PASS r295 simultaneous partial fractures merge with exact detached slots and reordered fragment retries");
}
inline void Capability(){
    const b::Room room{3,9,1,2,12,{3,5,88},native_join::Scene::Encounter};
    b::Channel a,peer;a.Bind({room,true},1000);peer.Bind({room,false},1000);
    ej::Message hello;hello.sender=44;hello.role=ej::Role::Join;hello.directionalMarks=true;
    const auto original=ej::Encode(hello);
    Check(original[34]==1&&!b::Marker(original)&&!a.Enabled(),"legacy join Hello stays compatible and cannot enable glass");
    auto data=b::Encode({{room,false},1,b::Kind::Offer,{}});
    data.resize(data.size()+32);
    Check(!a.Receive(data,1000,[](b::Span,b::Span){return false;})&&!a.Enabled(),"bad offer MAC cannot enable playback");
    PairChannels(a,peer);a.Bind({room,true},5700);
    Check(!a.Enabled()&&!a.Current(5700).room,"old capability expires when the peer ceases to offer it");
}
extern "C" {
    Id NrTestBreakAttack(Ptr,Ptr,Ptr);Id NrTestBreakSwing(Ptr,Ptr,Ptr);void NrTestBreakSlot(Id,Ptr,Id*);
    void NrTestBreakResume();
    extern void *NrBreakSlotResume,*NrBreakOnSlot,*NrBreakOnAttack,*NrBreakOnSwing;
}
inline std::array<Ptr,3> args{};
inline Id Args(Ptr a,Ptr b,Ptr c){args={a,b,c};return 73;}
inline void QueueOwnership(){
    namespace n=standalone::breakables::native;
    struct alignas(16) Record {Id handle{},reserved{};geo::NativeImpact data{};};
    static_assert(sizeof(Record)==0x60&&offsetof(Record,data)==0x10);
    std::array<Record,2> records{};const Ptr first=reinterpret_cast<Ptr>(records.data());
    const auto prior=n::image;n::image=reinterpret_cast<Ptr>(&first)-0x92a3618;
    GlassGroup asset(321,354);const auto rigid=asset.Rigid(1);
    Store(rigid+0x40,5u);Store(rigid+0x44,std::uint16_t{18});
    const Id handle=(Id{5}<<32)|18;
    geo::NativeImpact owner;owner.direction={1,0,0,0};
    const b::Room room{3,9,1,2,12,{3,5,88},native_join::Scene::Encounter};
    n::Queuing q{&handle,&owner,{{room,true},{45,67,8},b::Cause::Shot}};
    {
        n::During scope(n::queuing,static_cast<const n::Queuing*>(&q));
        n::Reserved(1,&owner,&handle);records[1].data=owner;
        records[1].data.response[4]=7.f; // Stock may leave an untagged clock undefined.
        Check(n::TakeSlot(rigid,&records[0].data).cause!=b::Cause::Shot,"adjacent queued contact cannot consume owner");
        Check(n::TakeSlot(rigid,&records[1].data).cause==b::Cause::Shot,"exact stock queue slot and rigid generation");
        Check(!n::TakeSlot(rigid,&records[1].data).seat.room,"physical contact consumed just once");
        n::Reserved(1,&owner,&handle);records[1].data.point[0]=4.f;
        Check(!n::TakeSlot(rigid,&records[1].data).seat.room,"foreign impulse reusing identical handle and slot refused");
        n::Reserved(1,&owner,&handle);records[1].data=owner;Store(rigid+0x40,6u);
        Check(!n::TakeSlot(rigid,&records[1].data).seat.room,"recycled rigid generation refused");
    }
    n::image=prior;
}
inline void Adapters(){
    NrBreakOnAttack=NrBreakOnSwing=NrBreakOnSlot=reinterpret_cast<void*>(&Args);
    NrBreakSlotResume=reinterpret_cast<void*>(&NrTestBreakResume);
    Check(NrTestBreakAttack(4,5,6)==73&&args==std::array<Ptr,3>{4,5,6},"stock attack R14 and original arguments");
    Check(NrTestBreakSwing(7,8,9)==73&&args==std::array<Ptr,3>{7,8,9},"stock melee performer stack slot");
    Id handle{};NrTestBreakSlot(13,44,&handle);
    Check(handle==13&&args==std::array<Ptr,3>{13,44,reinterpret_cast<Ptr>(&handle)},"exact reserved index and original live registers");
    NrBreakOnAttack=NrBreakOnSwing=NrBreakOnSlot=NrBreakSlotResume=nullptr;
    std::puts("PASS r295 retail attack and melee adapters preserve the source and the reserved physics queue slot");
}
inline void Run(){
    Identity();Capability();Adapters();QueueOwnership();Partial();Concurrent();
    for(bool host:{false,true})for(auto scene:{native_join::Scene::Hub,native_join::Scene::Encounter})
        for(auto cause:{b::Cause::Shot,b::Cause::Melee})for(bool already:{false,true})RoundTrip(host,scene,cause,already);
    std::puts("PASS r295 both players share shot and melee breaks once across replay, lost acknowledgments and prebroken glass");
}
}
