#pragma once
#include "bystander_routes.hpp"
#include "standing_reference.hpp"

namespace r242_tests {
using namespace standalone;
namespace by=standalone::bystander;
using by::Id;
using by::Pose;
using by::Roots;
using by::FrameRoute;
using r234_tests::ReadPose;

// Independent game runs supply the two clip-local tracks. Adapt their measured
// single-body offsets to the engine's doubled alignment channel for Expected().
struct ArchivedClips {
    std::array<Id,2> entities{},clips{};
    Roots zero{},at{};
    float phase{};
    bool Aligned(Id entity,Id clip,const Pose&,float t,Pose& out)const{
        for(unsigned i=0;i<2;++i)
            if(entity==entities[i]&&clip==clips[i])return r240_tests::ChannelAt(zero[i],at[i],phase)(t,out);
        return false;
    }
};
inline Pose Interpolate(Pose a,const Pose& b,float t){
    for(unsigned i=0;i<3;++i)a.position[i]+=t*(b.position[i]-a.position[i]);
    a.rotation=player_math::BlendRotation(a.rotation,b.rotation,t);
    return a;
}
inline void Controls(){
    r195_tests::Observer o;by::AttackRoutes routes;routes.Reset(o.scope);
    auto m=o.Opening(30,nr_runner::Sid("switchblade-right-parry-stalker-sync"));
    r224_tests::Performers(m);
    auto& pair=*m.performers;
    pair.player.clip=nr_runner::Sid("inf-stalker-parry-switchblade-forehand--ellie");
    pair.infected.clip=nr_runner::Sid("inf-stalker-parry-switchblade-forehand--stalker");
    const auto original=pair;
    auto decision=routes.Receive(o.scope,m,{},false);
    Check(decision.Bystander()&&!decision.NativePair()&&decision.mode==0,"counter has exactly one writer in the native attack profile");
    auto end=m;++end.serial;end.ended=true;
    Check(routes.Receive(o.scope,end,{},false).Bystander(),"the owner's END retains both registered performers");
    auto unbound=end;unbound.performers.reset();
    Check(!r97_melee::ValidPlayerAction(unbound),"an uncatalogued counter without the owner's performers is refused");
    auto next=r195_tests::Next(m,nr_runner::Sid("switchblade-light-attack-1"));next.serial=end.serial+1;
    r224_tests::Performers(next);
    Check(routes.Receive(o.scope,next,{},false).NativePair(),"next signed player attack retains the episode's native setting");
    std::swap(pair.player.clip,pair.infected.clip);
    Check(!by::StalkerKnifeCounter(pair),"swapped role rows cannot qualify");
    pair=original;++pair.infected.move;
    Check(!by::StalkerKnifeCounter(pair),"a different infected action cannot qualify");
    pair=original;pair.player.role=1;pair.infected.role=0;
    Check(!by::StalkerKnifeCounter(pair)&&routes.Receive(o.scope,m,{},false).Bystander(),"infected-led grab retains its existing route");
}
struct Counter {
    by::AttackRoutes routes;
    by::Frame frame{};
    r195_tests::Observer host;
    r97_melee::Move move{};
    ArchivedClips game{};
    Roots first{},last{};
    Pose oldFirst{},oldLast{};
    unsigned samples{};
    float maxPosition{},maxHeading{};
    void Begin(std::istream& in){
        Id action{},spawner{},hostId{},guestId{},name{},playerClip{},infectedClip{},controlAction{};
        Id episode{},root{},firstWire{},previous{};unsigned occurrence{},pg{},ig{},revision{},phase{};
        in>>action>>spawner>>occurrence>>hostId>>guestId>>name>>playerClip>>infectedClip>>pg>>ig>>revision>>controlAction;
        in>>episode>>root>>firstWire>>phase>>previous;
        Check(bool(in)&&((action==1366&&revision==225&&controlAction==1118)||(action==445&&revision==217&&controlAction==2785)),
              "separate archived game supplies the matching counter");
        move=host.Opening(episode,name);move.serial=firstWire;move.phase={root,previous,phase};
        move.spawner=spawner;move.hostId=hostId;move.guestId=guestId;
        move.ordinal=static_cast<std::uint16_t>(occurrence);
        move.performers=r97_melee::NativePair{{name,playerClip,pg,0},{name,infectedClip,ig,1}};
        routes.Reset(host.scope);
        auto& s=frame.move;s.action=s.stage=action;s.target=by::SignedTarget(move);
        s.move=s.enemyMove=name;s.victim=1;s.clips={playerClip,infectedClip};s.solved=true;s.seconds={1.f,1.f};
        s.ticket.playerWire=move.serial;s.ticket.generation={pg,ig};
        game.entities={host.pair.attacker.id,hostId};game.clips=s.clips;
        Check(routes.Observe(host.scope,frame,false).route==FrameRoute::AwaitTicket,"early counter frames wait for the matching signed move");
        const auto choice=routes.Receive(host.scope,move,{},false);
        Check(choice.Bystander()&&!choice.NativePair(),"both recorded role rows choose the common-reference playback");
        samples=0;maxPosition=maxHeading=0;
    }
    void Sample(std::istream& in){
        Id playerWire{},previous{};unsigned phaseIndex{};float alpha{};
        in>>frame.sequence>>frame.move.stage>>playerWire>>phaseIndex>>previous>>game.phase>>alpha;
        frame.move.ticket.playerWire=playerWire;
        if(playerWire&&playerWire!=move.serial){
            Check(playerWire>move.serial,"reliable stage order for this registered counter");
            move.serial=playerWire;move.phase.previous=previous;move.phase.index=phaseIndex;
            Check(routes.Receive(host.scope,move,{},false).Bystander(),"later confirmed player ticket retains the selected role clips");
        }
        frame.move.reference=ReadPose(in);const Roots owner{ReadPose(in),ReadPose(in)};const auto old=ReadPose(in);
        const auto refA=ReadPose(in);const Roots a{ReadPose(in),ReadPose(in)};
        const auto refB=ReadPose(in);const Roots b{ReadPose(in),ReadPose(in)};
        Check(alpha>=0&&alpha<=1&&game.phase>0,"recorded counter is bracketed by independent samples");
        Check(routes.Observe(host.scope,frame,false).route==FrameRoute::Bystander&&!by::SourceRefusal(frame.move),
              "signed frame admits the solved native layers");
        for(unsigned i=0;i<2;++i){
            game.at[i]=Interpolate(r240_tests::Offset(refA,a[i]),r240_tests::Offset(refB,b[i]),alpha);
            if(!samples)game.zero[i]=game.at[i];
        }
        std::array<by::ClipRoot,2> placement{};Roots out{};
        Check(by::Expected(game,frame.move,game.entities,game.phase,placement,out),"native layer placement reads each actor's own clip");
        for(unsigned i=0;i<2;++i){
            const auto& shown=out[i].position;const auto& physical=owner[i].position;
            maxPosition=(std::max)(maxPosition,std::hypot(shown[0]-physical[0],shown[1]-physical[1],shown[2]-physical[2]));
            maxHeading=(std::max)(maxHeading,by::Degrees(by::Yaw(out[i])-by::Yaw(owner[i])));
        }
        if(!samples){first={out[0],owner[0]};oldFirst=old;}
        last={out[0],owner[0]};oldLast=old;++samples;
    }
    void Finish()const{
        const auto owner=r240_tests::Bearing(first[1],last[1]);
        const auto error=by::Degrees(r240_tests::Bearing(first[0],last[0])-owner);
        const auto original=by::Degrees(r240_tests::Bearing(oldFirst,oldLast)-owner);
        Check(samples==(frame.move.action==1366?19u:31u)&&original>150.f&&error<=15.f&&maxPosition<=.30f&&maxHeading<=15.f,
              "held-out tracks reproduce both owner roles on each draw and the owner's shove direction");
        std::cout<<"r242 counter "<<frame.move.action<<" draws="<<samples<<" recordedDegrees="<<original
                 <<" replayDegrees="<<error<<" maxMetres="<<maxPosition<<" maxHeading="<<maxHeading<<'\n';
    }
};
inline void Run(){
    Controls();
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R242_COUNTER",path,MAX_PATH))return;
    std::ifstream in{std::filesystem::path(path)};Counter c;unsigned count=0;
    char tag{};
    while(in>>tag){
        if(tag=='C'){if(count)c.Finish();c.Begin(in);++count;}
        else{Check(tag=='S'&&count,"counter replay has a signed opening");c.Sample(in);}
    }
    Check(count==2&&in.eof(),"both post-melee counter recordings were read");c.Finish();
    std::cout<<"PASS r242 both recorded stalker knife counters use the owner reference and preserve grab routing\n";
}
}
