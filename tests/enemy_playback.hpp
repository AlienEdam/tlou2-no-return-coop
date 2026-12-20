#pragma once
#include "../src/enemies.hpp"
#include "../src/enemy_playback.hpp"

float R49NativeEnemyDraw();
namespace r49_playback_tests {
namespace rt=standalone::r97_roots;
namespace en=standalone::enemies;
namespace net=encounter_join;
constexpr unsigned Count=51,StepUs=16700,RawStart=2000704;
constexpr std::uint64_t WallStart=10000000;
using Wire=std::array<std::uint8_t,nr_enemy::WireBytes>;
using Tape=std::array<Wire,Count>;

inline nr_enemy::Packet Frame(unsigned index){
    nr_enemy::Sample s{};
    s.hostBoot=951;s.joinBoot=952;s.run=31;s.encounter=1;s.look=0x711;
    s.spawner=0x8701;s.occurrence=2;s.sequence=index+1;s.capturedUs=RawStart+index*StepUs;
    s.poseReady=true;s.pose.position[0]=static_cast<float>(index*StepUs)/100000.f;
    return {nr_enemy::Kind::Observation,true,s.hostBoot,s.joinBoot,s.sequence,s.run,s.encounter,s};
}
inline std::uint64_t Arrival(unsigned i,bool burst){
    auto time=WallStart+i*StepUs;
    if(burst&&i>=18)time=(std::max)(time,WallStart+17*StepUs+198000);
    return time;
}
inline void Transfer(bool guest,unsigned port,const nr_enemy::Signer& signer,Tape& tape){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"open the two-process enemy clock fixture");
    net::Udp udp(net::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=net::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    std::array<bool,Count> seen{};unsigned received{};
    std::array<std::uint8_t,1> request{1},done{2};
    auto start=GetTickCount64(),last=std::uint64_t{};
    while(GetTickCount64()-start<4000){
        const auto now=GetTickCount64();
        if(guest&&(!last||now-last>=100)){Check(udp.Send(peer,request),"request the signed captures");last=now;}
        std::array<std::uint8_t,nr_enemy::WireBytes> bytes{};sockaddr_in from{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes)){
            if(!peer.Same(from))continue;
            if(!guest&&n==1&&bytes[0]==2)return;
            if(!guest&&n==1&&bytes[0]==1){
                for(unsigned i=0;i<Count;++i)Check(udp.Send(peer,signer.Sign(Frame(i))),"send the signed host capture");
            }else if(guest&&n==bytes.size()){
                nr_enemy::Packet packet{};Check(signer.Read(bytes,packet)&&packet.serial>=1&&packet.serial<=Count,"verify the host capture");
                const auto index=static_cast<unsigned>(packet.serial-1);
                if(!seen[index]){seen[index]=true;tape[index]=bytes;++received;}
            }
        }
        if(guest&&received==Count){Check(udp.Send(peer,done),"complete the two-process transfer");return;}
        Sleep(1);
    }
    throw std::runtime_error("Enemy playback loopback transfer timed out");
}
inline void ClockEdges(){
    namespace playback=standalone::enemy_playback;
    playback::History h{};float frame=13;
    h.Append(1000000,6000000,frame);h.Append(1016000,6019000,frame);
    Check(h.Last().localMs==6017&&std::abs(frame-13.06f)<.001f,"one millisecond offset recovery and host frame estimate");
    h.Append(1032000,6034000,frame);Check(h.Last().localMs==6033,"two milliseconds of transit tolerance");
    const auto estimate=frame;h.Append(1032000,6134000,frame);
    Check(frame==estimate&&h.Count()==3&&h.Last().localMs==6033,"repeated capture never re-ages a frame");
    h.Append(1048000,6048000,frame);Check(h.Last().localMs==6048,"faster arrivals immediately lower the offset");
    for(int i=4;i<13;++i)h.Append(1000000+16000*i,6000000+16000*i,frame);
    Check(h.Count()==8&&h.First().sourceUs==1080000,"only the eight most recent distinct captures participate");
    playback::Position c{};
    const auto t=c.Select(h,frame,6240000);
    Check(t==1191500&&c.Select(h,frame,6239000)==t,"newest half-millisecond bound and a late draw thread");
    h.Append(1210000,7510000,frame);
    Check(c.Select(h,frame,7520000)>t&&c.atNewest,"restart after a long gap stays within the new host frame");
    playback::History batch{};batch.Append(1000000,6000000,frame);batch.Append(1000800,6000000,frame);
    batch.Append(1002000,6002000,frame);
    Check(batch.AtLocalTime(6000)==1000800&&batch.AtLocalTime(6001)==1001400,"equal mapped milliseconds select the latest capture in the group");
}
inline void Endpoint(bool guest,unsigned port,std::string_view profile){
    const bool burst=profile=="burst";
    Check(burst||profile=="steady","known enemy clock profile");
    net::Digest secret{};secret[0]=76;nr_enemy::Signer signer(secret);Tape tape{};
    Transfer(guest,port,signer,tape);
    if(!guest){std::cout<<"{\"captures\":"<<Count<<"}\n";return;}
    ClockEdges();rt::EnableFrameClock(true);en::Pair(secret);
    const auto address=net::MakeAddress(L"127.0.0.1",port+1);
    const auto sample=Frame(0).sample;
    const rt::Key key{en::scopeVersion.load(),sample.spawner,sample.occurrence},paired{key.scope,key.spawner,key.occurrence,7};
    std::vector<std::int64_t> selected,legacy;
    unsigned received{};std::int64_t first{};rt::Clock clock{};
    for(std::uint64_t wall=WallStart;wall<=WallStart+960000;wall+=4000){
        while(received<Count&&Arrival(received,burst)<=wall){
            const auto at=Arrival(received,burst),ms=at/1000;
            en::channel.LinkState({sample.hostBoot,sample.joinBoot,sample.run,sample.encounter,ms,true,false,true});
            if(!received){
                auto broken=tape[0];broken.back()^=1;
                en::Receive(broken,address.value,address,ms,at);
                en::Receive(tape[0],net::MakeAddress(L"127.0.0.1",port+3).value,address,ms,at);
                Check(!rt::Timing(key,clock),"a wrong peer or broken observation cannot seed a playback clock");
            }
            Check(en::Receive(tape[received],address.value,address,ms,at),"receive through the ordinary guest observation route");
            const auto owner=Frame(received).sample;
            const auto observed=en::channel.IncomingFor(key.spawner,key.occurrence);
            Check(observed&&observed->sequence==owner.sequence,"the normal guest channel accepted this host frame");
            rt::Pose pose{};pose.position[0]=owner.pose.position[0];
            Check(rt::Push(paired,received+1,owner.capturedUs,pose,ms,at),"protect the independent paired-victim timeline");
            if(!received)Check(rt::Unwrap(key,RawStart,first),"host clock anchor");
            ++received;
        }
        rt::Display screen{},old{},placed{};
        Check(rt::Timing(key,clock)&&clock.timeline&&rt::Sample(key,wall,screen)&&rt::Sample(paired,wall,old)&&!old.clock.timeline,"ordinary and signed victim select their own clocks");
        const auto time=rt::Presented(clock.timeline,wall);
        Check(time==screen.sourceUs&&time<=clock.last&&(!selected.size()||time-first>=selected.back()),"two draws share a monotone source within received history");
        const rt::Draw draw{1001,2,3,time,1,true,clock.timeline};
        Check(rt::AtDraw(key,draw,wall/1000,placed)&&placed.sourceUs==time&&
            std::abs(placed.pose.position[0]-(time-first)/100000.0)<.0002,"the recorded draw time places the enemy on the same interpolated frame");
        selected.push_back(time-first);legacy.push_back(old.sourceUs-first);
    }
    const auto counts=rt::PlaybackCounts();
    Check(counts[0]==selected.size()&&counts[1]>0,"one decision per actor and draw time, including newest holds");
    const auto previous=clock.timeline;const auto lastUs=RawStart+(Count-1)*StepUs;
    const auto originalOffset=clock.offset;
    Check(rt::Push(key,Count+1,lastUs,{},11500,11500000)&&rt::Timing(key,clock)&&clock.timeline==previous&&clock.offset==originalOffset,
          "duplicate host time cannot renew the capture's arrival or generation");
    Check(rt::Push(key,Count+2,2,{},11600,11600000)&&rt::Timing(key,clock)&&clock.timeline!=previous&&!rt::Presented(previous,11600000),
          "a genuine capture reset invalidates the old animation clock even in the same actor slot");
    rt::Display ignored{};
    Check(!rt::AtDraw(key,{1001,2,3,clock.first,1,false,previous},11600,ignored)&&
          !rt::AtDraw(key,{1001,2,3,clock.last+1,1,true,clock.timeline},11600,ignored),"a displaced clock or future root cannot place the enemy");
    const auto nativeFrame=R49NativeEnemyDraw();
    const rt::Key wrapping{0x490010,sample.spawner,3};
    Check(rt::Push(wrapping,1,0xffffc000u,{},18000,18000000)&&rt::Push(wrapping,2,0x00003d00u,{},18032,18032000)&&
          rt::Timing(wrapping,clock)&&clock.timeline&&clock.last-clock.first==32000&&
          rt::Presented(clock.timeline,18048000)>clock.first,"the ordinary clock interpolates across a uint32 owner timestamp wrap");
    const auto withoutMove=rt::Presented(clock.timeline,18056000,{1,rt::ClockRead::Preview});
    Check(rt::Presented(clock.timeline,18052000,{1,rt::ClockRead::Advance,7})<withoutMove&&
          rt::Presented(clock.timeline,18056000,{1,rt::ClockRead::Preview,0,7})==withoutMove,
          "handback restores the running clock from before the carried draw");
    rt::EnableFrameClock(false);
    const rt::Key practice{0x499999,sample.spawner,2};
    Check(rt::Push(practice,1,0xffffc000u,{},20000,20000000)&&rt::Push(practice,2,0x00003d00u,{},20032,20032000)&&
          rt::Timing(practice,clock)&&!clock.timeline&&clock.last-clock.first==32000&&!rt::Sample(practice,21000000,ignored),
          "practice retains the old wrapped source clock and stale timeout");
    auto list=[](const auto& values){std::cout<<'[';for(std::size_t i=0;i<values.size();++i){if(i)std::cout<<',';std::cout<<values[i];}std::cout<<']';};
    std::cout<<"{\"captures\":"<<received<<",\"sameFrameDraws\":"<<selected.size()<<",\"newestHolds\":"<<counts[1]
             <<",\"nativeCommandRootMatched\":true,\"nativeCommandFrame\":"<<nativeFrame<<",\"sourceUs\":";
    list(selected);std::cout<<",\"legacyUs\":";list(legacy);std::cout<<"}\n";
}
}
