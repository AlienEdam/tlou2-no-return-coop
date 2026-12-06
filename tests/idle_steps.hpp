namespace r263_player_cues_tests {
namespace gait=standalone::player_gait;
using Pos=standalone::ground_motion::Position;
using Rot=standalone::ground_motion::Rotation;
using Flags=standalone::ground_motion::Flags;
constexpr Rot front{0,0,0,1};
void Sample(Native& actor,Id scope,Id now,Pos p={},Rot q=front,Flags f={},bool ordinary=true){
    gait::ownerRest.Observe(GaitBody(identity::BodyOf(actor.Address())),scope,now,ordinary,p,q,f);
}
void CombatClock(Id at){testTick=at;theatre.link=topology;theatre.link.at=at;
    shots::channel.SetContext(theatre,at);shots::channel.SetBodies({identity::BodyOf(local.Address()),identity::BodyOf(partner.Address())},at);Clock(at);}
Id CombatRoom(bool host,Id peerInc){
    shots::channel.SetContext({},testTick);Reset(host);
    theatre={};theatre.scene=native_join::Scene::Encounter;theatre.link=topology;theatre.place={Cue("t2r-assault"),Cue("t2r-jackson-assault"),topology.run};
    theatre.localLook=host?Cue("ellie-swim-alt"):Cue("ellie-patrol");theatre.remoteLook=host?Cue("ellie-patrol"):Cue("ellie-swim-alt");
    theatre.rules=385;theatre.board.fill(31);theatre.peerIncarnation=peerInc;CombatClock(testTick);return shots::channel.AdvertisedIncarnation(testTick);
}
template<class Tick> void Hold(Tick tick,Id scope){
    const auto began=testTick;
    for(unsigned t=0;t<=750;t+=25){tick(began+t);Sample(local,scope,testTick);}
}
void FootRun(bool host,bool hub){
    using namespace wood_ground;
    shots::channel.SetContext({},testTick);Reset(host);
    const auto localInc=hub?EnterHub(host,1,true):CombatRoom(host,1);
    const auto clock=hub?HubClock:CombatClock;theatre.peerIncarnation=localInc+1;clock(testTick+1);
    const auto feet=host?abbyWood:ellieWood;
    foot_emitter::surface=&Surface;foot_emitter::additive=&Additive;foot_emitter::ready=true;
    footEffectSpawnVerified=true;additiveRestVerified=true;
    const auto owner=GaitBody(identity::BodyOf(local.Address()));
    const Id epoch=session.version;
    Hold(clock,epoch);
    Must(gait::ownerRest.Current(owner,testTick)==gait::OwnerRest::State::Still,"current physical owner certified after continuous still pose");
    const auto localAtRest=ownerRestContacts.load();
    for(unsigned i=0;i<6;++i){clock(testTick+25);Sample(local,epoch,testTick);
        Must(NativeFoot(local,feet[i%4],levels[i%4])!=0,"physical player's local audio still calls stock");}
    std::vector<Datagram> packets;HubSend(packets);Datagram rest;
    for(const auto& p:packets){if(p[3]=='Q')rest=p;else Must(p[3]=='C',"no material or generic gait was sent while standing");}
    Must(!rest.empty()&&ownerRestContacts==localAtRest+6,"two native material paths generate a signed rest lease and zero remote footsteps");
    clock(testTick+15);Sample(local,epoch,testTick,{.035f,0,0});
    Must(gait::ownerRest.Current(owner,testTick)==gait::OwnerRest::State::Active,"walking immediately invalidates idle");
    Must(NativeFoot(local,feet[0],levels[0])!=0,"real foot plant after stop calls stock");
    packets.clear();HubSend(packets);Datagram move,contact;
    for(const auto& p:packets){if(p[3]=='Q')move=p;if(p[3]=='2')contact=p;}
    Must(!contact.empty()&&!move.empty(),"real plant retains original material and sends immediate movement withdrawal");
    clock(testTick+96);Sample(local,epoch,testTick,{.075f,0,0});packets.clear();HubSend(packets);Datagram moveRetry;
    for(const auto& p:packets)if(p[3]=='Q')moveRetry=p;
    Must(!moveRetry.empty()&&moveRetry!=move,"a lost first movement withdrawal is retried on its own signed sequence");
    if(hub)EnterHub(!host,localInc,true,localInc+1);else Must(CombatRoom(!host,localInc)==localInc+1,"paired encounter incarnations match");
    auto bad=rest;bad.back()^=0x80;HubReceive(bad);Must(!peerGait.Current(testTick),"unsigned or corrupt still report cannot suppress a partner");
    HubReceive(rest);HubReceive(rest);Must(peerGait.Current(testTick),"opposite seat accepts the signed current body room and ignores duplicate");
    observer.clear();const auto stock=stockCalls;
    for(unsigned i=0;i<9;++i){clock(testTick+12);Must(!NativeFoot(partner,feet[i%4],levels[i%4]),"speculative replica wood contact is silent when the owner is at rest");}
    Must(stock==stockCalls&&observer.empty(),"an idle replica produced zero processes");
    Must(NativeFoot(other,feet[0],levels[0])!=0,"unrelated NPC footsteps remain native");
    HubReceive(moveRetry);HubReceive(rest);HubReceive(move);Must(!peerGait.Current(testTick),"reordered prior rest/withdrawal reports cannot undo current movement");
    HubReceive(contact);HubReceive(contact);clock(testTick+30);if(hub)HubDraw();else Draw();
    Must(observer.size()==1&&observer[0].joint==feet[0].joint&&observer[0].values==levels[0]&&observer[0].actor==partner.Address(),
         "both seats hear the same foot and authored material once when walking resumes");
    auto late=peerGait;Must(late.Accept(late.sequence+1,true,testTick)&&!late.Current(testTick+351),"silence expires after lost movement/ownership updates");
    clock(testTick+30);Hold(clock,epoch+1);Sample(local,epoch+1,testTick,{0,0,0},{0,.1f,0,.9949874f});
    Must(gait::ownerRest.Current(GaitBody(identity::BodyOf(local.Address())),testTick)==gait::OwnerRest::State::Active,"turning in place keeps authored foot contacts");
    clock(testTick+20);Flags action{};action[7]=1;Sample(local,epoch+1,testTick,{},front,action);
    Must(gait::ownerRest.Current(GaitBody(identity::BodyOf(local.Address())),testTick)==gait::OwnerRest::State::Unknown,"attacks are never ordinary idling");
    foot_emitter::ready=false;foot_emitter::surface=nullptr;foot_emitter::additive=nullptr;
    Sample(local,0,testTick,{},front,{},false);shots::channel.SetContext({},testTick);Link({},testTick);
    if(hub)EnterHub(!host,localInc,true);else CombatRoom(!host,localInc);
    HubReceive(rest);Must(!peerGait.Current(testTick),"an old authenticated idle body cannot silence its replacement in the same encounter");
    shots::channel.SetContext({},testTick);Link({},testTick);
}
void PublishedRevive(bool host){
    using namespace wood_ground;
    namespace rescue=standalone::revive_tracks;
    shots::channel.SetContext({},testTick);Reset(host);
    const auto localInc=CombatRoom(host,1);
    theatre.peerIncarnation=localInc+1;CombatClock(testTick+1);
    foot_emitter::surface=&Surface;foot_emitter::additive=&Additive;foot_emitter::ready=true;
    footEffectSpawnVerified=true;additiveRestVerified=true;
    const auto mine=identity::BodyOf(local.Address()),peer=identity::BodyOf(partner.Address());
    const auto epoch=session.version;Hold(CombatClock,epoch);
    const auto& feet=host?abbyWood:ellieWood;
    std::vector<Datagram> emitted;HubSend(emitted);
    Must(sentRest&&PhysicalGaitState(mine,testTick)==gait::OwnerRest::State::Still,"a real owner has a current idle heartbeat before rescue");
    std::array<rescue::Frame,2> pair{};
    for(unsigned i=0;i<2;++i){
        auto& f=pair[i];f.actor=i?partner.Address():local.Address();f.generation=i?peer.generation:mine.generation;
        f.attempt=912;f.stamp=testTick;f.expires=testTick+100;
    }
    rescue::drawing.Set(pair); // The animation worker has not consumed either seat.
    for(unsigned i=0;i<2;++i){
        const auto& f=pair[i];
        Must(!rescue::drawing.AllowsOrdinary(i,f.actor,f.generation,testTick),"published seat rejects ordinary idle pose and bag ownership before first render");
        Must(rescue::drawing.AllowsOrdinary(i,f.actor,f.generation+1,testTick)&&
             rescue::drawing.AllowsOrdinary(i,pair[1-i].actor,f.generation,testTick),"another body generation or actor never inherits rescue");
    }
    Must(PhysicalGaitState(mine,testTick)==gait::OwnerRest::State::Unknown,"previous physical idle evidence cannot silence the new rescue");
    const auto filtered=ownerRestContacts.load(),muted=peerRestContacts.load();
    const auto queued=counts.groundCaptured.load();
    Must(NativeFoot(local,feet[0],levels[0])&&counts.groundCaptured==queued+1&&ownerRestContacts==filtered,
         "an authored physical contact during rescue is retained for the other PC");
    emitted.clear();HubSend(emitted);
    bool relay=false,withdraw=false;
    for(const auto& p:emitted){if(p[3]=='2')relay=true;if(p[3]=='Q'&&!p[p.size()-33])withdraw=true;}
    Must(relay&&withdraw&&!sentRest,"the ordinary signed material event and immediate withdrawal both leave the source");
    peerGait.Accept(peerGait.sequence+1,true,testTick);
    Must(NativeFoot(partner,feet[1],levels[1])&&peerRestContacts==muted,"even an earlier peer idle lease cannot suppress the partner's authored contact");
    CombatClock(testTick+100);
    for(unsigned i=0;i<2;++i){
        const auto& f=pair[i];
        Must(rescue::drawing.AllowsOrdinary(i,f.actor,f.generation,testTick),"ordinary body and backpack presentation resume at the original expiry");
    }
    Hold(CombatClock,epoch);peerGait.Accept(peerGait.sequence+1,true,testTick);
    Must(PhysicalGaitState(mine,testTick)==gait::OwnerRest::State::Still&&
         !NativeFoot(partner,feet[1],levels[1])&&peerRestContacts==muted+1,"freshly certified ordinary idle again suppresses a speculative replica contact");
    rescue::drawing.Release(testTick,false);foot_emitter::ready=false;foot_emitter::surface=nullptr;foot_emitter::additive=nullptr;
    Sample(local,0,testTick,{},front,{},false);shots::channel.SetContext({},testTick);Link({},testTick);
}

void Run(){
    for(const auto host:{true,false})for(const auto hub:{true,false})FootRun(host,hub);
    for(const bool host:{false,true})PublishedRevive(host);
    std::puts("PASS r263 published revive owns both seats before rendering, preserves authored foot contacts and releases idle and backpack presentation");
    std::puts("PASS r263 idle footsteps stay silent, signed walking material resumes in hideout and encounter on both seats");
}
}
