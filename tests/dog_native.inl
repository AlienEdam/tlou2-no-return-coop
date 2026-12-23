// Native command fixtures replace type/health and the final world setter.
// Capture, transport codec, receiver lease, clip lookup and command list are real.
namespace dog_tests {
namespace d=standalone::dog;
namespace hm=standalone::host_motion;
namespace ob=standalone::ordinary_binding;
using Id=std::uint64_t;
static Id frame{};
static hm::History history;
static d::Pairing pair;
static hm::Pose finalRig;
static bool allow{};
static unsigned writes{};
static bool MockLive(d::Token t,Id a){
    const auto e=d::Get(t);
    return e.token&&a&&e.life.actor==a&&cmd::ReceiverRig(a)==e.life.rig&&cmd::ReceiverSkeleton(a)==e.life.visible;
}
static unsigned Clock(d::Token t,Id actor,Id current){
    return MockLive(t,actor)&&current==frame&&history.Latest()?history.Latest()->captured:0;
}
static bool Place(d::Token t,Id a,unsigned stamp,Id received,Id current){
    if(!allow||!MockLive(t,a)||current!=frame)return false;
    const auto choice=pair.Select(history,current,nr_replay::NowUs(),stamp,received);
    if(!choice.Ready()||pair.Owns(frame))return false;
    finalRig=choice.pose;++writes;pair.submitted=frame;return true;
}
void Native(Id id,unsigned occurrence,unsigned hostGen,unsigned guestGen){
    using namespace r58_twin_native;
    using enum cmd::Arrival;
    const auto oldClock=d::clock.exchange(Clock);
    const auto oldPlace=d::place.exchange(Place);
    const auto oldLive=d::validate.exchange(MockLive);
    const auto oldFrame=standalone::ordinary_transition::frameClock.exchange(+[](){return frame;});
    // Root clocks advance across fixtures. Keep this between r205 and r208.
    const Id scope=205779+occurrence;
    const auto oldActor=actor;
    Begin(true,id);
    const auto handle=std::array<Id,2>{0,mapped.actor};
    ob::Gate gate;gate.Open(1);
    mapped.key={scope,d::Armored,static_cast<std::uint16_t>(occurrence)};
    mapped.id=mapped.peerId=id;mapped.generation=hostGen;mapped.nativeHandle=Address(handle);
    mapped.room={6554525659656740903ULL,7963553238260275870ULL,5,1,22};
    Set(actor.actor,0x180,mapped.look);Set(actor.actor,0x80,mapped.nativeHandle);
    Set(actor.actor,0xc0,id);Set(actor.actor,0x94,hostGen);
    nr_enemy::View v{};v.key={5,1,22,d::Armored,id,mapped.key.occurrence};v.slot=occurrence;
    v.peerId=id;v.alive=v.peerAlive=v.paired=true;
    d::Probe p{};auto& l=p.life;
    l.room=mapped.room;l.key=v.key;l.scope=scope;l.peer=id;l.actor=mapped.actor;l.handle=mapped.nativeHandle;
    l.look=mapped.look;l.generation=hostGen;l.host=true;l.type=3;l.component=5;l.table=7;
    l.visible=LocalSkin;l.rig={LocalSkin,7,72};p.readable=p.typed=p.healthy=p.stable=true;
    const auto post=[&]{
        const standalone::ordinary_animation::Slot member{d::Armored,mapped.key.occurrence,
            {standalone::ordinary_animation::Life::Bound,"verified dog"}};
        cmd::SetActors(std::span(&mapped,1),host,scope,Count(),{},std::span(&member,1));
        cmd::Refresh(scope,Count());
    };
    mapped.dog=d::Publish(v,p);post();phase=9.f;
    cmd::Record packet{};
    Require(!JobDrewHost()&&cmd::Take(0,scope,nr_replay::NowUs(),packet,nullptr,&mapped.room)&&
            packet.payload.front()==nr_replay::human::Frame,"verified host dog publishes rig-tagged commands");
    cmd::Sent(packet);
    host=false;l.host=false;l.generation=mapped.generation=guestGen;Set(actor.actor,0x94,guestGen);
    mapped.admission={&gate,1};mapped.dog=d::Publish(v,p);
    frame=100+occurrence*20;pair={};history.Reset();writes=0;allow=true;
    post();
    const unsigned stamp=FirstUs+3*Step;
    packet.captureUs=stamp;
    const auto receive=[&](const cmd::Record& r){return cmd::ReceiveAuthenticated(scope,r,{},Count());};
    if(occurrence%2)Require(receive(packet)==Buffered,"frame first buffers without a root");
    Require(!JobDrewHost()&&!writes,"no root cannot suppress stock");
    const auto wall=nr_replay::NowUs();
    for(unsigned i=0;i<=6;++i){
        const auto ago=(6-i)*Step;
        Require(root::Push(mapped.key,i+1,FirstUs+i*Step,{},Count()-ago/1000,wall-ago),"dog command clock");
    }
    hm::Pose left{},right{};left.position[0]=3;right.position[0]=7;
    Require(history.Push({left,1,wall-64000,0,stamp-Step})&&history.Push({right,2,wall-32000,0,stamp+Step}),"dog root bracket");
    if(!(occurrence%2)){
        Require(!JobDrewHost()&&!writes,"root alone cannot replace the native job");
        Require(receive(packet)==Stored,"root first stores a frame");
    }
    post();
    Require(JobDrewHost()&&writes==1&&finalRig.position[0]==5&&pair.Owns(frame),"one dog job and interpolated root agree");
    Require(receive(packet)==Refused,"reordered frame refused");
    ++frame;allow=false;
    Require(!JobDrewHost()&&writes==1,"a refused root restores the stock job cursor");
    allow=true;
    Set(actor.clipData,4,8u);Require(!JobDrewHost(),"foreign clip hierarchy refused");Set(actor.clipData,4,7u);
    Set(actor.clip,nr_census::ClipSkelId,OtherSkin);Require(!JobDrewHost(),"missing local dog clip refused");SetRig(LocalSkin,LocalSkin,false);
    Require(!JobDrewHost(false,true),"physical wound retains its job");
    for(unsigned offset:{1u,5u,9u}){
        auto bad=packet;++bad.sequence;bad.payload[offset]^=1;
        Require(receive(bad)==Refused,"different sender skeleton, hierarchy or joint count");
    }
    auto native=packet;++native.sequence;native.payload={nr_replay::human::Native};
    Require(receive(native)==Refused,"native marker cannot grant dog ownership");
    auto badTag=native;badTag.payload={0xff};
    Require(receive(badTag)==Refused,"unsupported command tag");
    Set(actor.skel,0x48,71u);Require(!JobDrewHost(),"changed job rig cannot inherit playback");
    SetRig(LocalSkin,LocalSkin,false);Set(actor.actor,0x94,guestGen+1);
    Require(!JobDrewHost()&&writes==1,"replacement cannot inherit the dog queue");
    gate.Close();d::entries[v.slot].store({});
    cmd::SetActors({},false,scope,Count());cmd::Refresh(scope,Count());
    actor=oldActor;root::EnableFrameClock(false);
    d::clock=oldClock;d::place=oldPlace;d::validate=oldLive;standalone::ordinary_transition::frameClock=oldFrame;
}
}
