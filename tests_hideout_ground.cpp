// Reuse the actual r15 capture/transport/presenter harness, including its two
// native processor targets and controlled clock. The released comparator uses
// the same input without the hideout presenter that was missing from r98.
#define main JacksonGroundSuite
#include "tests_jackson_ground.cpp"
#undef main

namespace {
namespace shots=standalone::player_shots;
using Datagram=std::vector<std::uint8_t>;
struct Contact {Id cue,joint;};
constexpr std::array<Contact,4> gait{{{Cue("sfx-ellie-heel-wood-thick"),Cue("l_heel")},
    {Cue("sfx-ellie-toe-wood-thick"),Cue("r_toe")},{Cue("sfx-ellie-plant-wood-creaky"),Cue("l_ball")},
    {Cue("sfx-abby-scuff-wood-planks-loose"),Cue("r_ball")}}};
shots::Context theatre{};nr_enemy::Link book{};
void HubClock(Id at){
    testTick=at;theatre.link.at=at;book.at=at;
    shots::channel.SetContext(theatre,at);
    shots::channel.SetBodies({identity::BodyOf(local.Address()),identity::BodyOf(partner.Address())},at);
    Link(book,at);Bodies(local.Address(),partner.Address(),at);
}
Id EnterHub(bool host,Id peerInc,bool retainedEncounter,Id expectedNewInc=0){
    shots::channel.SetContext({},testTick);Link({},testTick);testTick+=1000;
    local.Init(host?111:222,9);partner.Init(host?222:111,10);other.Init(333,11);
    base=0x140000000;spawn=&Spawn;attached=&Attached;installed=true;processState=99;stockCalls=relayCalls=0;
    theatre={};theatre.link={101,202,0,0,testTick,true,host,true};
    theatre.scene=native_join::Scene::Hub;theatre.place={Cue("t2r-hub-proto"),Cue("t2r-theater-hub"),0};
    theatre.localLook=host?Cue("ellie-swim-alt"):Cue("ellie-patrol");
    theatre.remoteLook=host?Cue("ellie-patrol"):Cue("ellie-swim-alt");
    theatre.rules=385;theatre.board.fill(31);theatre.peerIncarnation=peerInc;
    book=theatre.link;if(retainedEncounter){book.run=17;book.encounter=1;}
    HubClock(testTick);
    const auto inc=shots::channel.AdvertisedIncarnation(testTick);Must(inc&&(!expectedNewInc||inc==expectedNewInc),"positive movement/FX body incarnation");
    return inc;
}
void HubSend(std::vector<Datagram>& datagrams){
    Send(testTick,[](Span p){return Signer().Mac(p);},[&](Span bytes){datagrams.emplace_back(bytes.begin(),bytes.end());return true;});
}
bool HubReceive(const Datagram& b){
    return Receive(b,testTick,[](Span data,Span sign){const auto m=Signer().Mac(data);return std::equal(m.begin(),m.end(),sign.begin(),sign.end());});
}
#ifndef NR_HIDEOUT_GROUND_R98
const Verify hubMac=[](Span bytes,Span signature){const auto tag=Signer().Mac(bytes);return std::equal(tag.begin(),tag.end(),signature.begin(),signature.end());};
Datagram SignedHubPacket(const shots::HideoutGroundScope& sender,const wire::Packet& p){
    const auto payload=hideout::Encode(p,sender.context.link.host);const auto mac=Signer().Mac(hideout::Authenticate(payload,sender,true));
    Datagram bytes(payload.begin(),payload.end());bytes.insert(bytes.end(),mac.begin(),mac.end());return bytes;
}
void VerifyEnvelope(const Datagram& data,const shots::HideoutGroundScope& sender){
    const auto live=shots::channel.HideoutGround(testTick);wire::Packet read{};
    Must(hideout::Open(data,live,testTick,hubMac,read)&&read.event.joint==gait.front().joint&&read.event.cue==gait.front().cue,
        "actual signed packet opens for the two bodies in the same theater");
    const auto denied=[&](auto change){auto copy=live;change(copy);Must(!hideout::Open(data,copy,testTick,hubMac,read),"different authenticated hub, board, look, role or life refused");};
    denied([](auto& s){++s.context.place.sub;});denied([](auto& s){++s.context.place.node;});denied([](auto& s){++s.context.place.start;});
    denied([](auto& s){s.context.board[19]^=1;});denied([](auto& s){++s.context.rules;});denied([](auto& s){++s.context.remoteLook;});
    denied([](auto& s){++s.incarnation;});denied([](auto& s){++s.context.peerIncarnation;});denied([](auto& s){s.context.scene=native_join::Scene::Encounter;});
    denied([](auto& s){s.context.link.host=!s.context.link.host;});denied([](auto& s){++s.context.link.hostBoot;});
    auto broken=data;broken[16]^=1;Must(!hideout::Open(broken,live,testTick,hubMac,read),"mutated cue fails signed verification");
    wire::Packet event{};event.serial=8000;event.event={Kind::Spatial,3,nr_contact_audio::Blade,left};
    Must(!hideout::Open(SignedHubPacket(sender,event),live,testTick,hubMac,read),"signed impact cannot enter hideout ground channel");
    event.event={Kind::Spatial,2,gait.front().cue,left};Must(!hideout::Open(SignedHubPacket(sender,event),live,testTick,hubMac,read),"wrong attachment shape refused");
    event.event={Kind::Spatial,3,gait.front().cue,left};event.age=451;Must(!hideout::Open(SignedHubPacket(sender,event),live,testTick,hubMac,read),"stale ground phase expires");
}
#endif
void HubDraw(){
#ifndef NR_HIDEOUT_GROUND_R98
    if(HideoutPending())PresentHideout(reinterpret_cast<void*>(1),testTick,shots::channel.HideoutGround(testTick));
#endif
}
void TheatreWalk(bool host,bool retained){
    const auto sourceInc=EnterHub(host,1,retained);
    const auto receiverInc=sourceInc+1;theatre.peerIncarnation=receiverInc;HubClock(testTick+1);
#ifndef NR_HIDEOUT_GROUND_R98
    const auto sender=shots::channel.HideoutGround(testTick);
#endif
    std::vector<std::vector<Datagram>> packets;unsigned authored{};const auto start=testTick;
    for(unsigned i=0;i<gait.size();++i){
        std::array<float,3> pos{.32f*i,0.f,1.f};Put(local.bytes.data(),0x130,pos);
        HubClock(start+60+210*i);NativeCue(local,gait[i].cue,gait[i].joint);++authored;
        // Other traffic must not acquire a hideout spatial-audio serial.
        NativeCue(other,gait[i].cue,gait[i].joint);NativeCue(other,gait[i].cue,gait[i].joint,&local);NativeCue(local,nr_contact_audio::Blade);
        AttachedHook(gait[i].cue,local.bytes.data(),0,3,nullptr,nullptr,0);
        AttachedHook(gait[i].cue,local.bytes.data(),gait[i].joint,7,nullptr,nullptr,0);
        std::vector<Datagram> sent;HubSend(sent);HubClock(testTick+55);HubSend(sent);HubClock(testTick+55);HubSend(sent);
        packets.push_back(std::move(sent));
    }
    Must(authored==4,"owned walking material contacts generated in the native callback");
    EnterHub(!host,sourceInc,retained,receiverInc);const auto observed=testTick;
#ifndef NR_HIDEOUT_GROUND_R98
    VerifyEnvelope(packets.front().front(),sender);
#endif
    for(unsigned i=0;i<gait.size();++i){
        std::array<float,3> pos{.32f*i,0.f,1.f};Put(partner.bytes.data(),0x130,pos);
        HubClock(observed+60+210*i);
        // Model the observer's native walker producing alternate contacts during
        // a pose-layer handoff. The owner's actual four surface/joint pairs are intact.
        if((i&1)==0)NativeCue(partner,gait[i].cue,gait[i].joint);
#ifdef NR_HIDEOUT_GROUND_R98
        if(retained)Must(!packets[i].empty()&&wire::Marker(packets[i][0]),"r98 after an encounter can capture a stale NSA1 packet in the hub");
        else Must(packets[i].empty(),"r98 zero-epoch hideout has no authored ground packet");
#else
        Must(packets[i].size()==3&&hideout::Marker(packets[i][0])&&packets[i][0].size()==hideout::Bytes,"ground-only hideout sends bounded material/attachment data with original and retries");
#endif
        for(const auto& p:packets[i])if(!p.empty()){HubReceive(p);HubReceive(p);}
#ifndef NR_HIDEOUT_GROUND_R98
        if(i==3)processState=1;
#endif
        HubClock(testTick+30);HubDraw();
#ifndef NR_HIDEOUT_GROUND_R98
        if(i&1){
            auto& played=processes[(nextProcess-1)%processes.size()];const auto gen=played.generation;
            Must(NativeCue(partner,gait[i].cue,gait[i].joint)==gen,"later duplicate reuses same live native generation, including slow bank");
            if(i==3){played.State(99);processState=99;HubClock(testTick+55);HubDraw();}
        }
#endif
    }
#ifdef NR_HIDEOUT_GROUND_R98
    Must(stockCalls==2&&relayCalls==0,"old hideout gate loses two unproduced observer-native contacts");
    std::printf("r98 %s retainedEncounter=%d owner=%u observerNative=%u observerRelay=%u\n",host?"P1-to-P2":"P2-to-P1",retained,authored,stockCalls,relayCalls);
#else
    Must(stockCalls==2&&relayCalls==2&&!HideoutPending(),"four owner contacts = two matching local + two material-specific relay, no duplicate");
    const auto proof=groundLog::journal.Snapshot();
    for(unsigned i=0;i<gait.size();++i){bool found=false;for(const auto& row:proof.recent.values){
        if(row.tick>=observed&&row.cue==gait[i].cue&&row.joint==gait[i].joint&&row.mode==3&&row.encounter==0&&
           row.actor==identity::BodyOf(partner.Address()).id&&row.serial&&row.route==((i&1)?groundLog::Route::Played:groundLog::Route::MatchedNative))found=true;}
        Must(found,"each audible outcome retains the original wood material, foot joint, remote actor and zero encounter");}
    const auto calls=stockCalls+relayCalls;HubClock(testTick+1000);HubDraw();Must(stockCalls+relayCalls==calls,"stopped partner remains silent without a new contact");
    std::printf("v3 %s retainedEncounter=%d owner=%u observerNative=%u observerRelay=%u\n",host?"P1-to-P2":"P2-to-P1",retained,authored,stockCalls,relayCalls);
    Must(proof.hideout.count>0&&proof.hideoutCounts[static_cast<unsigned>(groundLog::Route::MatchedRelay)]>=2,"hideout results stay in their separate evidence ring");
    wire::Packet unsent{};unsent.serial=UINT64_C(0xf0000000);unsent.event={Kind::Spatial,3,gait[0].cue,gait[0].joint};
    const auto oldLife=SignedHubPacket(sender,unsent);partner.Init(4333,202);HubClock(testTick+5);
    const auto before=counts.received.load();HubReceive(oldLife);HubClock(testTick+31);HubDraw();
    Must(counts.received.load()==before&&stockCalls+relayCalls==calls,"real body reincarnation rejects a previous, never-seen serial");
    if(retained){
        auto stale=book;stale.host=!stale.host;unsent.link=stale;
        const auto payload=wire::Encode(unsent);const auto mac=Signer().Mac(payload);
        Datagram bytes(payload.begin(),payload.end());bytes.insert(bytes.end(),mac.begin(),mac.end());HubReceive(bytes);
        Must(counts.received.load()==before&&!HideoutPending(),"authenticated encounter audio cannot cross into an already-returned hideout");
    }
#endif
    shots::channel.SetContext({},testTick);Link({},testTick);
}
#ifndef NR_HIDEOUT_GROUND_R98
#include "tests_wood_ground.hpp"
#ifndef NR_WOOD_GROUND_R108
#include "tests_additive_ground_at_rest.hpp"
#endif
#endif
}
int main(){
    for(const bool retained:{false,true})for(const bool host:{true,false})TheatreWalk(host,retained);
#ifndef NR_HIDEOUT_GROUND_R98
    wood_ground::Run(true);wood_ground::Run(false);
#ifndef NR_WOOD_GROUND_R108
    std::puts("PASS hideout authored material audio, both roles, original wood mix and one emitter per foot contact");
    for(const bool host:{true,false})for(const bool hub:{false,true})additive_ground::Run(host,hub);
#ifdef NR_ADDITIVE_GROUND_R110
    std::puts("PASS r110 additive material gait reproduces 35 speculative starts on both roles");
#else
    std::puts("PASS stationary additive material gait, 35 archived contacts, both roles, signed wet plants and native splashes");
#endif
#endif
    for(const bool host:{true,false}){
        EnterHub(host,9001,true);rested_ground::Cadence(HubClock,host,true);
        shots::channel.SetContext({},testTick);Link({},testTick);
    }
#endif
    if(JacksonGroundSuite()!=0)return 2;
#ifdef NR_HIDEOUT_GROUND_R98
    std::puts("PASS r98 hideout missing walking footsteps reproduced in both directions");
#else
    std::puts("PASS hideout ground moving partner, both roles, original material/joint, scoped deduplication, stop");
#endif
}
