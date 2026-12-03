#pragma once
#include "tests_contextual_dodge_motion.hpp"

namespace infected_start_frame_tests {
using namespace contextual_dodge_motion_tests;
namespace frame=standalone::infected_melee_frame;
using P=std::array<float,3>;
struct alignas(16) ActorBuffer { std::array<std::byte,0x400> data{}; };
inline void Locator(std::uintptr_t at,const P& position,float yaw){
    Put(at+0x10,std::array<float,8>{0,0,0,0,0,0,0,1});
    Put(at+0x30,position);
    Put(at+0x40,std::array<float,4>{0,std::sin(yaw*.5f),0,std::cos(yaw*.5f)});
}
inline void RecordedReference(P player,P enemy,P reference,std::array<float,4> rotation){
    ActorBuffer a,b,action;
    const auto ap=Address(a.data),bp=Address(b.data),proc=Address(action.data);
    Locator(ap+0x100,player,0);Locator(bp+0x100,enemy,0);
    Put(proc+0x270,reference);Put(proc+0x280,rotation);
    const auto original=frame::Measured(proc,ap,bp);
    Require(original&&original->position==reference&&std::abs(original->yaw-2.f*std::atan2(rotation[1],rotation[3]))<1e-5f,
            "retail action supplies its own world origin and facing");
    P distant=reference;distant[0]+=10.f;Put(proc+0x270,distant);
    Require(!frame::Measured(proc,ap,bp),"a previous enemy's distant reference cannot be published");
}
struct Positions {P ownerPlayer,ownerEnemy,observerPlayer,observerEnemy;float gap;};
constexpr Positions measured[]{
    {{403.904755f,1.759506f,236.564850f},{403.179871f,1.740701f,237.297867f},{404.123962f,1.775992f,236.321091f},{403.174744f,1.740703f,237.294891f},.0059f},
    {{400.623871f,1.741445f,238.003082f},{399.438599f,2.816037f,238.452850f},{401.015228f,1.742295f,237.781509f},{401.252838f,1.741427f,236.886795f},2.6266f},
    {{405.968750f,1.739887f,233.930222f},{405.997406f,1.788351f,234.984009f},{405.272644f,1.740786f,232.440506f},{404.321320f,1.742935f,232.057724f},3.3726f},
    {{405.111420f,1.740900f,232.778427f},{406.033264f,1.740139f,232.881592f},{404.588562f,1.741892f,232.850052f},{403.616974f,1.743826f,232.862762f},2.4164f},
    {{405.978363f,1.740195f,232.769867f},{406.948883f,1.736552f,232.841843f},{403.730133f,1.743701f,232.962051f},{402.758972f,1.745188f,233.011749f},4.1934f}
};
inline void PrepareCopy(const Positions& p){
    ActorBuffer partner,infected,physical,temporary;
    const auto a=Address(partner.data),b=Address(infected.data),self=Address(physical.data),copy=Address(temporary.data);
    Locator(a+0x100,p.observerPlayer,1.2f);Locator(b+0x100,p.observerEnemy,-.2f);Locator(copy,p.observerPlayer,1.2f);
    const auto original=temporary.data,partnerBefore=partner.data,enemyBefore=infected.data;
    // R121 saved the bodies, but did not send or log the stock reference. Use a controlled
    // reference at the recorded owner enemy for this geometry replay, including the reversed pair.
    const frame::Frame source{p.ownerEnemy,std::atan2(p.ownerPlayer[0]-p.ownerEnemy[0],p.ownerPlayer[2]-p.ownerEnemy[2])};
    const auto distance=[](P x,P y){return std::hypot(x[0]-y[0],x[1]-y[1],x[2]-y[2]);};
    Require(std::abs(distance(p.ownerEnemy,p.observerEnemy)-p.gap)<.0002f,"recorded world-space gap");
    frame::Original saved{};
    Require(frame::Prepare(copy,a,b,self,source,saved)==frame::Prepared::Applied,"observer may use the nearby signed reference");
    P actual{};std::array<float,4> rotation{};
    Require(mem::Read(copy+0x30,actual)&&actual==source.position&&mem::Read(copy+0x40,rotation)&&
            std::abs(2.f*std::atan2(rotation[1],rotation[3])-source.yaw)<1e-5f,"exact source world frame at the stock start");
    frame::Release(copy,source,saved);
    unsigned starts{};bool used{};
    const auto stock=[&]{P initial{};Require(mem::Read(copy+0x30,initial)&&initial==source.position,"game start receives the measured frame");++starts;};
    Require(frame::StartCopy(copy,a,b,self,source,used,[]{return true;},stock)&&used&&starts==1,
            "the stock selector runs once at the shared position");
    Require(!frame::StartCopy(copy,a,b,self,source,used,[]{return false;},stock)&&!used&&starts==1,
            "a different local fight cannot reach this stock start");
    Require(temporary.data==original&&partner.data==partnerBefore&&infected.data==enemyBefore,"restore the copy and preserve both actor locators");
    for(auto alias:{a,b,self})Require(frame::Prepare(alias+0x100,a,b,self,source,saved)==frame::Prepared::Unchanged,"live actors cannot be used as script storage");
    auto distant=source;distant.position[2]+=20;
    Require(frame::Prepare(copy,a,b,self,distant,saved)==frame::Prepared::Unchanged,"different area cannot relocate the start");
    Put(copy+0x10,1.f);Require(frame::Prepare(copy,a,b,self,source,saved)==frame::Prepared::Unchanged,"foreign parent cannot be used");
}
inline void Exchange(bool ownerHost,bool modern){
    constexpr Id scope=1220,now=11450;
    nr_enemy::Link source{};source.enabled=source.connected=true;source.host=ownerHost;source.hostBoot=215;source.joinBoot=217;
    source.run=3;source.encounter=4;source.at=now;auto dest=source;dest.host=!source.host;
    melee::Messages sender(melee::Stream::PlayerDodges),receiver(melee::Stream::PlayerDodges);
    const join_flow::Bytes32 key{91,122};
    const auto sign=[&](join_flow::Span bytes){return join_flow::Sha(key,{bytes});};
    const auto verify=[&](join_flow::Span bytes,join_flow::Span tag){
        const auto expected=sign(bytes);return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());};
    const auto ack=[&](auto bytes){return sender.Receive(bytes,source,scope,now,verify);};
    if(modern)receiver.Send<melee::PlayerCatalogue::IncludeInfectedFrames>(dest,scope,now,sign,ack,true);
    else receiver.Send<melee::PlayerCatalogue::IncludeFreeSwings>(dest,scope,now,sign,ack,true);
    Require(sender.SupportsInfectedFrames(scope)==modern,"only the new advertisement enables world placement");
    auto msg=Opening(0);msg.witnessedPair=true;msg.name=nr_runner::Sid("infected-hr-left-horizontal-d");
    const frame::Frame sample{measured[3].ownerEnemy,2.1f};msg.startFrame=sample;
    Require(sender.Publish(scope,now,msg)!=0,"queue signed stage with optional world placement");
    std::vector<std::uint8_t> wire;
    const auto keep=[&](auto b){wire.assign(b.begin(),b.end());return true;};
    sender.Send(source,scope,now,sign,keep);
    Require(wire.size()==(modern?140u:124u),"older receiver gets the original byte layout");
    auto corrupt=wire;corrupt[corrupt.size()-33]^=1;
    melee::Move got{};receiver.Receive(corrupt,dest,scope,now,verify);
    Require(!receiver.Take(scope,now,got),"unverified frame cannot enter a receiving move");
    auto other=dest;++other.encounter;receiver.Receive(wire,other,scope,now,verify);
    Require(!receiver.Take(scope,now,got),"foreign encounter cannot place the enemy");
    receiver.Receive(wire,dest,scope,now,verify);receiver.Receive(wire,dest,scope,now,verify);
    Require(receiver.Take(scope,now,got)&&got.name==msg.name&&got.startFrame==(modern?std::optional{sample}:std::nullopt),"same action and its exact measured frame");
    Require(!receiver.Take(scope,now,got),"duplicate stage does not place twice");
}
inline void Run(){
    RecordedReference({305.429077f,-140.125732f,190.919891f},{305.778809f,-140.125732f,191.315872f},
                      {305.761230f,-140.125732f,191.318939f},{0,-.939648628f,0,.342140943f});
    RecordedReference({308.388519f,-140.125732f,191.832672f},{308.400818f,-140.125732f,191.393814f},
                      {308.448303f,-140.125732f,191.303238f},{0,-.022361873f,0,.999749959f});
    for(const auto& p:measured)PrepareCopy(p);
    for(bool host:{false,true})for(bool modern:{false,true})Exchange(host,modern);
    std::puts("PASS r122 infected start frames, five paired positions and signed legacy/current observers");
}
}
