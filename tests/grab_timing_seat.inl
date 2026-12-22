// SPDX-License-Identifier: GPL-3.0-only
// Included once per VM. The generated includes are verbatim production code.
// Each VM has its own publication, health samples, room and driver.
namespace coop_revive {
using namespace rv;
inline rv::Channel channel;
}
inline rv::Room room{{91,182,7,3,0,true,false,true},1,{37,49}};
inline bool missingPartner{},missingCard{},badAttacker{},interact{};
inline int health=100;
inline U patientPool=110,lastVitals{};
inline unsigned firstScans{};
inline unsigned fades{},plays{};
inline std::array<unsigned,2> starts{};
inline bool foreignOpponent{},released{},switched{};
inline std::string_view holdFault{};
constexpr Actor second{{40,10},51};
float firstPhase{};
constexpr Actor npc{{20,8},Observer?45u:31u};
namespace enemies {
std::atomic<U> scopeVersion=1;
bool worldActive=true;
nr_enemy::Link CurrentLink(){return room.link;}
struct Game {void* context;};
struct Book {
    nr_enemy::View TrialView(U,unsigned){
        nr_enemy::View row{};
        row.key={7,3,1,7,npc.id,3};row.paired=row.alive=true;row.peerId=Observer?31:45;
        return row;
    }
    bool TryLocal(U id,nr_enemy::View& v){
        v=TrialView(7,3);
        if(id==second.id){v.key.spawner=8;v.key.id=id;v.peerId=65;}
        return id==npc.id||id==second.id;
    }
} book;
}
namespace native_join {
struct Body {std::array<float,3> v{};};
bool ValidBody(const Body&){return true;}
enum class Scene {Encounter};
struct Shared {bool actorAllowed=true;} shared;
namespace native {
using Handle=::Handle;
constexpr U game=1;
bool Paused(){return false;}
Scene CurrentScene(){return Scene::Encounter;}
Handle Seat(unsigned i){return i?partner.handle:player.handle;}
U Resolve(Handle h){return h==npc.handle&&badAttacker?0:h.slot;}
U Player(unsigned i){return Resolve(Seat(i));}
bool Read(U address,U& value){
    if(address==10||address==30)value=game+1000;
    else if(address==10+0x610)value=patientPool;
    else if(address==30+0x610)value=missingPartner?0:130;
    else if(address==110||address==120||address==130)value=game+2000;
#ifdef PLAYBACK
    else if(address==9+0x10&&fixtureStruggle)value=partner_grab_prompt::GrabType;
#endif
    else if(address==9+0x10||address==11+0x10)value=nr_runner::Sid("melee-npc-synced-finisher");
    else return false;
    return true;
}
bool Read(U address,std::array<Handle,4>& roles){
    if(switched&&(address==300+0x1108||address==400+0x1108)){
        roles={second.handle,player.handle};return true;
    }
    roles={npc.handle,foreignOpponent?partner.handle:player.handle};
    if(address==100+0x1108){
        if(holdFault=="victim-holder")roles[0]=second.handle;
        return holdFault!="victim-roles";
    }
    if(holdFault=="other-patient")roles[1]=partner.handle;
    return address==200+0x1108&&holdFault!="attack-roles";
}
}
}
namespace mem=native_join::native;
namespace guest_combat {
using ::Actor;
constexpr U HealthVtable=2000;
Actor Identify(U body){return body==40?second:body==20&&!badAttacker?npc:body==10?player:body==30?partner:Actor{};}
}
namespace r15_context {bool OwnsIdleFrame(){return true;}}
namespace animation {
bool ReadWorldBody(U body,native_join::Body& b){b.v[0]=body==10?0.f:1.f;return body==10||body==30;}
bool OwnedEncounterPartner(Handle h,U body,unsigned run){return h==partner.handle&&body==30&&run==7;}
}
namespace actors {
using standalone::actors::departing;
health_api::Card CurrentPlace(native_join::Scene){return missingCard?health_api::Card{}:health_api::Card{1,2,3,4,7};}
}
namespace partner_health {std::atomic<U> cachedPrimary{};}
namespace scoreboard {
int From(nr_enemy::Link){return 0;}
struct Ledger {void Restore(int,U){}} ledger;
}
namespace coop_revive_health {
using namespace health_api;
using Ptr=std::uintptr_t;
using DWORD=unsigned;
using SetFn=void(*)(void*,int);
using DeliverFn=void(*)();
using DeadFn=bool(*)(Ptr);
constexpr U PlayerTable=1000;
struct Pin {U rva{};} KillPlayer;
unsigned GetCurrentThreadId(){return 1;}
#include "seats.inl"
Ptr Physical(){return mem::Player(0);}
#include "readseat.inl"
Card CurrentCard(){return actors::CurrentPlace(mem::CurrentScene());}
bool Closing(unsigned run,bool=false){return run!=7;}
#include "binding.inl"
#include "target.inl"
void ForgetUnrelatedDamage(U){}
bool SpectatorVitals(U,U,Health&){return false;}
#include "sethp.inl"
bool Vitals(U h,Health& hp){
    lastVitals=h;
    hp={h==120?0:health,100};
    return (h==110||h==120)&&holdFault!="vitals";
}
bool Dead(const Seat&,bool& dead){dead=stockDeadNow;return holdFault!="death-read";}
#include "restore.inl"
void FinishSecondary(const Pair&,U){}
#include "release.inl"
}
namespace hp=coop_revive_health;
namespace coop_revive_play {
using Id=U;
using DWORD=unsigned;
constexpr U verified=mem::game;
constexpr Id Sid(std::string_view name){return name=="interact-hold"?1:name=="interact"?2:3;}
namespace input {
constexpr U image=verified,Command=4;
bool IsLocalContext(U obj){return obj==10;}
bool Invoke(U,void*,const U* key,U& result){result=*key==Sid("interact-hold")&&interact;return true;}
}
namespace equipment {
struct Context {};
template<class Work> bool InScope(Context&,U,Work fn){return fn();}
}
DWORD GetForegroundWindow(){return 1;}
DWORD GetCurrentProcessId(){return 2;}
void GetWindowThreadProcessId(DWORD,DWORD* id){*id=GetCurrentProcessId();}
int GetAsyncKeyState(int){return 0;}
std::uint16_t PadButtons(U){return 0;}
#include "hold.inl"
HoldInput holding;
#include "input.inl"
std::uint16_t HelperFacing(void*,Seats){return 1;}
U presented{};
bool offer{},sampledHold{},deferred{};
void Present(void*,Seats seats,rv::View v,U now){
    deferred=v.deferFall;presented=now;offer=v.patientOffer||v.canOffer;sampledHold=seats.interactHeld;
}
namespace retail {constexpr int Commands=0;}
void Control(void*,int,std::initializer_list<U>){}
}
namespace coop_revive_interact {std::atomic<unsigned> glyphFrames{};void Clear(){}}
namespace coop_revive_target {void Publish(hp::Pair,rv::View,U){} void Clear(){}}
namespace coop_revive_ring {void Clear(void*){}}
namespace revive_tracks {constexpr std::uint16_t UnknownHelper=0;}
namespace coop_death_native {
// Supply the owner scene at the first eligible frame. Use the actual guarded
// release path and simulated stock call, without a native camera or timeline.
void Tick(void* vm,rv::View view,U now){
    const auto key=coop_death::From(view);
    if(view.terminal&&key.Valid()&&key.VictimHost()==room.link.host)hp::ReleaseTerminal(now,vm);
}
}
void RecordInput(U,coop_revive_play::Seats,rv::View,U,bool,bool=false,const char* =nullptr,const char* =nullptr){}
void ObserveSeats(rv::View,hp::Pair){}
bool available=true;
#ifdef PLAYBACK
namespace grab_replay {
#if __has_include("bite_down.hpp")
namespace bite_down=standalone::bite_down;
#endif
using namespace gr;
namespace vr {
bool SameHandle(Handle a,Handle b){return a==b;}
bool NoActor(Handle h){return !h.slot;}
bool RoleClip(U def,unsigned role,U& clip){
    clip=def==11?(role?333:444):(role?111:222);
    return def!=0;
}
}
namespace r20_off_guard {bool Infected(U body){return body==20||body==40;}}
namespace tracks {
std::optional<Controller> Current(Actor actor,U,bool physical,bool* =nullptr){
    if(switched&&physical)return Controller{{300,14,{15,1,2},6},11};
    if(actor==second)return switched?Controller{{400,2222,{15,1,2},17},11}:Controller{};
    if(holdFault==(physical?"victim-read":"attack-read"))return {};
    if(released||(physical&&holdFault=="victim-empty"))return Controller{};
    if(fixtureStruggle)return Controller{{physical?100u:200u,fixtureStruggle,{13,0,2},4},9};
    auto action=physical?Controller{{100,12,{13,1,2},4},9}:Controller{{200,1111,{13,1,2},15},9};
    if(holdFault==(physical?"victim-move":"attack-move"))++action.name;
    if(holdFault=="both-stage"||(physical&&holdFault=="victim-stage"))++action.lineage.step;
    return action;
}
}
namespace paired_down=standalone::paired_down;
#include "grab_replay_decision.inl"
namespace r97_melee {
struct Pair {
    Actor player,enemy;
    U playerBody,enemyBody;
    bool Live(unsigned)const{return player.Matches(playerBody)&&enemy.Matches(enemyBody);}
};
Pair Actors(void*,nr_enemy::View,unsigned i){return {i?partner:player,npc,mem::Player(i),20};}
}
namespace enemy_stun {
enum class Stun {Unknown,Clear,Active};
Stun ReadHost(enemies::Game game,U id){
    if(game.context!=&room||id!=npc.id||holdFault=="stun-read")return Stun::Unknown;
    return holdFault=="local-stun"?Stun::Active:Stun::Clear;
}
struct Facts {
    enemies::Game game;
    Stun Read(Actor actor){
        if(game.context!=&room||actor!=npc||holdFault=="fact-read")return Stun::Unknown;
        return holdFault=="guest-stun"?Stun::Active:Stun::Clear;
    }
};
}
// Only engine queries and layer commands are simulated. Run the real
// placement, duration, start confirmation, cancellation and service code.
unsigned live{},lookups{},alignments{};
unsigned Role(U clip){return clip==111?0:1;}
namespace tracks {
struct Observed:Instance {float seconds=3.f;};
std::optional<Observed> Sample(U,U clip,bool* complete=nullptr){
    if(holdFault=="first-scan"&&!Role(clip)){
        ++firstScans;
        if(complete)*complete=false;
        return {};
    }
    if(complete)*complete=true;
    const unsigned i=Role(clip);
    if(!(live&(1u<<i)))return {};
    Observed token{};token.art=31;token.data=41;token.instance=i+1;token.sampler=i+10;return token;
}
}
namespace bystander {
using namespace standalone::bystander;
namespace clips {
struct Script {
    U image{};void* context{};
    float Seconds(U,U,bool=false){++lookups;return clockMs<readyAt?0.f:duration;}
    bool Aligned(U,U,Pose,float,Pose&){++alignments;return !noAlignment;}
    bool PlayLayer(U,U clip,Pose*,float phase,float,auto verify,U* command=nullptr){
        if(!verify())return false;
        const unsigned i=Role(clip);
        if(i&&failSecond)return false;
        if(!i)firstPhase=phase;
        if(command)*command=i+100;
        ++starts[i];live|=1u<<i;plays|=1u<<i;return true;
    }
    bool Fade(U,U clip,float){const auto bit=1u<<Role(clip);fades|=bit;live&=~bit;return true;}
};
}
}
namespace by {
bool Displayed(Actor a,U,bystander::Pose&){return a!=second||holdFault!="missing-pose";}
struct Pair {Actor defender{},attacker{};};
struct Source {struct {U sequence{};} last;Pair actors;} source;
struct Reference {struct {U scope{};Pair pair;} draw;} referencePlayback;
struct Active {bool playing{};Pair actors;} active;
struct Current {struct {struct {struct {U spawner{},occurrence{};} target;} move;} frame;};
std::optional<Current> current;
void EndSource(bystander::clips::Script&,U,U){}
void EndReference(bystander::clips::Script&,bool){}
unsigned drops{};
void Drop(bystander::clips::Script&,bool){++drops;active.playing=false;}
}
namespace tw_state {struct Frames {std::atomic<unsigned> oneWayMs{};} frames;}
U GetTickCount64(){return clockMs;}
#if __has_include("standing_playback.inl")
#include "standing_scene_fixture.inl"
#endif
#include "decision.inl"
}
}
#endif
#include "frame.inl"
void Frame(){
    resolving=&mem::Resolve;attackerId=npc.id;
#ifdef PLAYBACK
    gr::presenting=grab_replay::driver.play.mask!=0;
    gr::cleaning=grab_replay::driver.Cleaning();
    gr::service=&grab_replay::Service;
#if __has_include("standing_playback.inl")
    gr::prime=&grab_replay::Prime;
#endif
    rv::canPresent=&grab_replay::CanPresent;
    gr::capture=&grab_replay::Capture;
#endif
    auto& ch=coop_revive::channel;
    hp::installed=true;hp::stockSet=[](void*,int v){health=v;};
    room.link.at=clockMs;
    if(room.link.connected)ch.Set(room,clockMs,{10,21,7});
    Script(&room,clockMs,false);
}
