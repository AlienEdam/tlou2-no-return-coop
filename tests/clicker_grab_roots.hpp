#pragma once
#include "bystander.hpp"
#include "../src/bystander_performers.hpp"

namespace r232_tests {
using namespace standalone::bystander;
using r207_tests::Root;
using r207_tests::Distance;

inline bool Close(const Pose& a,const Pose& b){
    double ab=0,aa=0,bb=0;
    for(unsigned i=0;i<4;++i){ab+=double(a.rotation[i])*b.rotation[i];aa+=double(a.rotation[i])*a.rotation[i];bb+=double(b.rotation[i])*b.rotation[i];}
    const double degrees=2*std::acos(std::min(1.,std::abs(ab)/std::sqrt(aa*bb)))*180/std::numbers::pi;
    return Distance(a,b)<=.30f&&degrees<=15.;
}
inline Frame Example(){
    auto f=r207_tests::Example();f.move.ticket={5,226,0,{73,74},.1f,.1f};
    f.grabbedPlayer=Root(20,3,18,103);
    return f;
}
inline auto Sign(Bytes data){
    std::array<std::uint8_t,32> key{};
    return encounter_join::Hmac(key,data);
}
inline bool Verify(Bytes data,Bytes tag){return std::ranges::equal(Sign(data),tag);}
inline std::vector<std::uint8_t> Signed(std::vector<std::uint8_t> data){
    const auto tag=Sign(data);data.insert(data.end(),tag.begin(),tag.end());return data;
}
inline nr_enemy::Link Link(bool host){return {17,28,4,2,100,true,host,true};}
inline Received Exchange(const Frame& f,bool host){
    Channel owner(host),observer(host);
    owner.Publish(1,100,f,true);
    std::vector<std::uint8_t> packet,ack;
    const auto capture=[&](Bytes b){packet.assign(b.begin(),b.end());};
    owner.SendFrames(Link(host),1,101,Sign,capture,true,true);
    Check(packet.size()==GrabPayloadBytes+TagBytes&&packet[3]==(host?'4':'3'),"measured performer packet follows its origin");
    auto receive=[&](const auto& bytes){return observer.Receive(bytes,Link(!host),1,102,Verify,true,true);};
    auto altered=packet;altered[TicketPayloadBytes+1]^=1;
    Check(!receive(altered)&&!observer.Receive(packet,Link(!host),1,102,Verify,true,false),"performer positions require authentication and capability");
    Channel wrong(!host);
    Check(!wrong.Receive(packet,Link(!host),1,102,Verify,true,true),"opposite origin cannot consume the packet");
    Check(receive(packet),"observer accepts the two measured performers");
    auto row=observer.Pop(1);
    Check(row&&row->frame.grabbedPlayer==f.grabbedPlayer&&row->frame.infected==f.infected,"performer roles survive the wire");
    Check(receive(packet)&&!observer.Pop(1),"duplicate sample cannot restart a grab");
    observer.SendFrames(Link(!host),1,104,Sign,[&](Bytes b){ack.assign(b.begin(),b.end());},true,true);
    Check(!ack.empty()&&owner.Receive(ack,Link(host),1,105,Verify,true,true),"acknowledgment returns to its own origin");
    unsigned retries{};owner.SendFrames(Link(host),1,146,Sign,[&](Bytes){++retries;},true,true);
    Check(!retries,"acknowledged start is retired");
    return *row;
}
inline void Controls(bool host){
    auto f=Example();const auto row=Exchange(f,host);
    Channel stream(host);Playback pending;
    auto initial=f;initial.grabbedPlayer.reset();
    const auto deliver=[&](const Frame& sent,Id now){
        const auto bytes=Signed(Encode(Link(host),sent,false,0,true,true,host));
        Check(stream.Receive(bytes,Link(!host),1,now,Verify,true,true),"ordered grab update verifies");
        return stream.Pop(1);
    };
    const auto first=deliver(initial,110);
    Check(first&&!first->frame.grabbedPlayer,"a target can arrive before the two measured bodies");
    pending.StageSeen(first->frame);pending.AwaitGrabRoots(first->frame);
    Check(pending.writer==Writer::AI&&pending.retryLocal&&pending.attemptedWire==f.sequence&&!pending.deniedAction,
          "NPC nomination keeps ordinary control until measured roots arrive");
    auto next=f;++next.sequence;const auto ready=deliver(next,126);
    Check(ready&&GrabPairSample(ready->frame)&&ready->frame.sequence>pending.attemptedWire&&pending.MayPlay(ready->frame,.01f),
          "later measured roots can acquire the same signed grab");
    pending.Conflict();pending.AwaitGrabRoots(next);
    Check(!pending.MayPlay(next,.01f),"a real local fight cannot reopen with a later pair");
    GrabPlacement placement;
    const auto authored=Root(0,0,0,0);
    Check(!placement.Draw(0,f,false,false,{},{})&&placement.Draw(0,f,false,true,authored,authored)==authored,"stale first packet preserves stock");
    for(unsigned i=0;i<2;++i){
        const Pose expected=i?f.infected:*f.grabbedPlayer;
        Check(placement.Draw(i,f,true,true,authored,authored)==expected,"each performer owns its world root");
        const auto duplicate=placement.Draw(i,f,true,true,authored,authored);
        Check(duplicate&&Distance(*duplicate,expected)<.0001f&&Degrees(Yaw(*duplicate)-Yaw(expected))<.01f,"duplicate evaluation is stable");
        const auto moved=placement.Draw(i,f,true,true,Root(.1f,0,0,0),authored);
        Check(moved&&std::abs(Distance(*moved,expected)-.1f)<.0001f,"local animation advances between packets");
    }
    Check(FreshRunnerSample(row,250,1,150)&&!FreshRunnerSample(row,251,1,150),"age includes signed queue and transit");
    {
        Received slow=row;slow.at=1000;slow.queueMs=0;
        for(const Id transit:{Id(0),Id(6),Id(20),Id(21),Id(60),Id(100),Id(150)}){
            const Id left=SampleLife(transit)-transit;
            Check(left>=130&&left<=150&&(transit>20||SampleLife(transit)==150),"a slow link keeps 130 ms after arrival");
            Check(FreshRunnerSample(slow,1000+left,transit)&&!FreshRunnerSample(slow,1001+left,transit),"the lease ends on time at every delay");
        }
        Check(SampleLife(400)==280&&!FreshRunnerSample(slow,1000,300),"the travel allowance is capped");
        std::puts("PASS r822 owner measurements stay usable on slow links and still expire");
    }
    auto invalid=f;invalid.move.victim=1;
    Check(!GrabPairSample(invalid),"a player attack cannot publish grab roots");
    invalid=f;invalid.grabbedPlayer->position[0]+=100;
    Check(!GrabPairSample(invalid),"distant performers cannot share a sample");
    invalid=f;invalid.move.ticket.generation[1]=0;
    Check(!GrabPairSample(invalid),"both performer generations are required");
    auto terminal=f;terminal.released=true;terminal.grabbedPlayer.reset();++terminal.sequence;
    Channel observer(host);
    auto terminalBytes=Signed(Encode(Link(host),terminal,false,0,true,true,host));
    Check(observer.Receive(terminalBytes,Link(!host),1,108,Verify,true,true)&&observer.Pop(1)->frame.released,"release clears both measured performers");
    Check(observer.Receive(Signed(Encode(Link(host),f,false,0,true,true,host)),Link(!host),1,109,Verify,true,true)&&!observer.Pop(1),"old grab cannot reacquire after END");
    auto legacy=Signed(Encode(Link(false),f,false,0,true,false));
    Channel old;
    Check(legacy[3]=='2'&&old.Receive(legacy,Link(true),1,105,Verify,true,false)&&!old.Pop(1)->frame.grabbedPlayer,"mixed-version guest keeps its original payload");
    Channel reverse(true);unsigned sends{};reverse.Publish(1,100,f,true);
    reverse.SendFrames(Link(true),1,101,Sign,[&](Bytes){++sends;},true,false);
    Check(!sends,"older guest is never sent a host grab");
}
inline void Archived(){
    wchar_t input[MAX_PATH]{};
    const auto countChars=GetEnvironmentVariableW(L"NR_R232_GRAB",input,MAX_PATH);
    if(!countChars)return;
    Check(countChars<MAX_PATH,"r232 archived render fixture path fits");
    std::ifstream stream{std::filesystem::path(input)};Check(stream.good(),"r232 archived render fixture opens");
    Id spawner{},hostId{},guestId{},action{},stage{},wire{},age{};unsigned count{},baselineMisses{};
    while(stream>>spawner>>hostId>>guestId>>action>>stage>>wire>>age){
        std::array<Roots,3> samples{};
        for(auto& pair:samples)for(auto& pose:pair){
            for(unsigned i=0;i<3;++i)stream>>pose.position[i];
            for(auto& q:pose.rotation)stream>>q;
            Check(bool(stream)&&ValidPose(pose),"archive contains a complete, evaluated rig");
        }
        const auto& [previousOwner,nextOwner,observer]=samples;
        if(!Close(observer[0],nextOwner[0])||!Close(observer[1],nextOwner[1]))++baselineMisses;
        auto f=Example();f.sequence=wire;f.move.action=action;f.move.stage=stage;f.move.target={spawner,hostId,guestId,0};
        f.move.ticket.allocation=action;f.grabbedPlayer=previousOwner[0];f.infected=previousOwner[1];
        for(bool host:{false,true}){
            const auto row=Exchange(f,host);GrabPlacement placement;
            for(unsigned i=0;i<2;++i){
                const auto result=placement.Draw(i,row.frame,FreshRunnerSample(row,row.at+age,0,150),true,observer[i],observer[i]);
                Check(result&&Close(*result,nextOwner[i]),"earlier measured root meets both limits at the next independent render");
            }
        }
        ++count;
    }
    Check(stream.eof()&&count==49&&baselineMisses>40,"49 independent matched samples reproduce the earlier placement failure");
    std::cout<<"PASS r232 archived grab draws "<<count<<" in both directions, original observer outside limits "<<baselineMisses<<"\n";
}
inline void PhysicalClaim(){
    using namespace standalone::tw_player_paired;
    using standalone::infected_melee_draw::OnlyReplicaTarget;
    const native_join::native::Handle npc{100,17},physical{300,15},replica{400,16};
    Check(OnlyReplicaTarget({npc,replica},npc,physical,replica),"verified remote-only target");
    Check(!OnlyReplicaTarget({npc,physical},npc,physical,replica),"physical victim owns its solo lead-in");
    Check(!OnlyReplicaTarget({npc,{400,18}},npc,physical,replica),"recycled partner target remains protected");
    Check(!OnlyReplicaTarget({npc,replica},npc,replica,replica),"ambiguous seats remain protected");
    const ActorRow infected{1001,211,100,17};
    detail::Observation rows{};rows.state=State::Ordinary;rows.action.live=804;
    rows.rows[0].address=61;rows.rows[0].process={100,17,1001};rows.rows[0].id=211;
    Check(OnlyRegisteredClicker(rows,infected),"one authenticated NPC performer with a nominated defender");
    auto player=rows;player.rows[1].address=62;player.rows[1].process={300,15,1002};player.rows[1].id=212;
    Check(!OnlyRegisteredClicker(player,infected),"registered defender retains local grab authority");
    player.rows[1].process={};Check(!OnlyRegisteredClicker(player,infected),"unresolved transition retains physical authority");
    auto stale=rows;++stale.rows[0].process.generation;Check(!OnlyRegisteredClicker(stale,infected),"reused actor slot");
    rows.state=State::Unverified;Check(!OnlyRegisteredClicker(rows,infected),"unreadable local action");
    std::puts("PASS human root yields only a verified replica nomination and preserves the physical victim");
}
inline void Additive(bool host,bool directional,bool measuredAdditive){
    using namespace standalone::clicker_reaction;
    const standalone::hits::Scope scope{41,59,1,1};
    const Key key{scope,{8646814886783720135ULL,0,43,44},1,host};
    const Id at=1000,add=encounter_start::Sid("inf-hr-add-right");
    auto book=std::make_unique<Ledger>();
    standalone::clicker_reaction::Sample sample{};
    sample.body=17;sample.committed=true;sample.symbol=add;sample.onset=at;sample.candidates=2;sample.index=1;
    book->Wound(key,host,6,42,17,sample,1,at,true);
    std::vector<Witness> sent;
    auto send=[&](const Key&,const Witness& chosen){sent.push_back(chosen);return true;};
    const auto tick=[&](Id t,unsigned frame,float phase){
        book->Evaluate(scope,t,frame,[&](const Row&,bool&)->std::optional<float>{
            return measuredAdditive?std::optional<float>{.04f}:std::nullopt;
        },[&](const Row&,StunSearch& search,Id time,Id rendered){
            search.Observe(at,time,rendered,r231_tests::Reading(directional?0:4,phase),[](Id){return 2.f;});
        });
        book->Pending(scope,t,send,host);
    };
    tick(at+16,20,.002f);
    Check(sent.empty(),"provisional additive cannot preempt a directional witness");
    tick(at+32,21,.009f);
    if(directional){
        Check(sent.size()==1&&sent[0].fromLayer&&sent[0].symbol==stunClips[0]&&sent[0].firstFrame==21,
              "a progressing directional layer on the same shooter takes precedence");
    }else{
        Check(sent.empty(),"no inferred standing stun when the native layer is silent");
        tick(at+140,30,0);
        Check(sent.size()==1&&sent[0].symbol==add&&!sent[0].fromLayer&&bool(sent[0].firstTick)==measuredAdditive,
              "the original additive retains its genuine evaluation state");
    }
}
inline void Run(){
    Controls(false);Controls(true);PhysicalClaim();Archived();
    for(bool host:{false,true}){Additive(host,true,true);Additive(host,false,true);Additive(host,false,false);}
    std::cout<<"PASS r232 additive and primary wound evaluation in both directions with physical grab priority\n";
    std::cout<<"PASS r232 measured clicker grab performers on both observers, authenticated release and legacy peers\n";
}
}

