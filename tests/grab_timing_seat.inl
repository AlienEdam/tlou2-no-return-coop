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
inline unsigned fades{},plays{};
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
    bool TryLocal(U,nr_enemy::View& v){v=TrialView(7,3);return true;}
} book;
}
namespace native_join {
enum class Scene {Encounter};
struct Shared {bool actorAllowed=true;} shared;
namespace native {
using Handle=::Handle;
constexpr U game=0;
bool Paused(){return false;}
Scene CurrentScene(){return Scene::Encounter;}
Handle Seat(unsigned i){return i?partner.handle:player.handle;}
U Resolve(Handle h){return h==npc.handle&&badAttacker?0:h.slot;}
U Player(unsigned i){return Resolve(Seat(i));}
bool Read(U address,U& value){
    if(address==10||address==30)value=1000;
    else if(address==10+0x610)value=110;
    else if(address==30+0x610)value=missingPartner?0:130;
    else if(address==110||address==130)value=2000;
    else if(address==9+0x10)value=nr_runner::Sid("melee-npc-synced-finisher");
    else return false;
    return true;
}
bool Read(U address,std::array<Handle,4>& roles){
    roles={npc.handle,player.handle};return address==100+0x1108||address==200+0x1108;
}
}
}
namespace mem=native_join::native;
namespace guest_combat {
using ::Actor;
constexpr U HealthVtable=2000;
Actor Identify(U body){return body==20?npc:body==10?player:body==30?partner:Actor{};}
}
namespace animation {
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
bool Vitals(U h,Health& hp){hp={health,100};return h==110;}
bool Dead(const Seat&,bool& dead){dead=stockDeadNow;return true;}
#include "restore.inl"
void FinishSecondary(const Pair&,U){}
#include "release.inl"
}
namespace hp=coop_revive_health;
namespace coop_revive_play {
struct Seats {
    const char* inputSource{};
    U object[2]{10,30};
    Actor player[2]{::player,partner};
    float metres=1;
    bool interactHeld{};
    bool Current(unsigned i)const{return player[i].Matches(object[i]);}
};
Seats Sample(void*,unsigned,U,bool){Seats seats;seats.interactHeld=interact;return seats;}
std::uint16_t HelperFacing(void*,Seats){return 1;}
void Present(void*,Seats,rv::View,U){}
template<class F> bool OnOwner(const Seats&,F fn){return fn();}
namespace retail {constexpr int Commands=0;}
int Sid(const char*){return 1;}
void Control(void*,int,std::initializer_list<int>){}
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
using namespace gr;
namespace vr {
bool SameHandle(Handle a,Handle b){return a==b;}
bool NoActor(Handle h){return !h.slot;}
bool RoleClip(U def,unsigned role,U& clip){clip=role?111:222;return def!=0;}
}
namespace r20_off_guard {bool Infected(U body){return body==20;}}
namespace tracks {
std::optional<Controller> Current(Actor,U,bool physical){
    return physical?Controller{{100,12,{13,1,2},4},9}:Controller{{200,1111,{13,1,2},15},9};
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
enum class Stun {None,Active};
Stun ReadHost(enemies::Game,U){return Stun::None;}
struct Facts {enemies::Game game;Stun Read(Actor){return Stun::None;}};
}
namespace bystander {
namespace clips {struct Script {void* context{};};}
struct Pose {};
}
U GetTickCount64(){return clockMs;}
#include "decision.inl"
    bool Prepare(const Request&,std::array<float,2>& seconds,Id){
        seconds={duration,duration};return duration!=0&&clockMs>=readyAt;
    }
    bool Play(unsigned i,const Request&,float phase,Instance& token){
        if(i&&failSecond)return false;
        if(!i)firstPhase=phase;
        token.instance=i+1;plays|=1u<<i;return true;
    }
    std::optional<float> Phase(unsigned,const Request&,Instance&){return {};}
    Cleanup Fade(unsigned i,const Request&,Instance&){fades|=1u<<i;return Cleanup::Gone;}
};
Driver driver;
Api api;
bool Service(void*,End why){return presenting=driver.Tick(api,coop_revive::channel,clockMs,0,why);}
}
#endif
#include "frame.inl"
void Frame(){
    resolving=&mem::Resolve;attackerId=npc.id;
#ifdef PLAYBACK
    gr::presenting=grab_replay::driver.play.request.cue.episode!=0;
    gr::service=&grab_replay::Service;
    rv::canPresent=&grab_replay::CanPresent;
    gr::capture=&grab_replay::Capture;
#endif
    auto& ch=coop_revive::channel;
    hp::installed=true;hp::stockSet=[](void*,int v){health=v;};
    room.link.at=clockMs;
    if(room.link.connected)ch.Set(room,clockMs,{10,21,7});
    Script(&room,clockMs,false);
}
