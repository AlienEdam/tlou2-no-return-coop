// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cstring>
#include "../src/paired_kill_cache.hpp"

// Drive the production polling paths against synthetic resident memory.
namespace paired_kill_tests::poll {
using namespace standalone::paired_kill;
using Action=standalone::victim_roots::Action;
using Lineage=standalone::victim_roots::Lineage;
inline Ring<128> journal;
#define POLL_CHECK(expr) Check(bool(expr),#expr)
unsigned refresh{};
U Refresh(){++refresh;return 0;}
namespace mem {
struct Handle{U slot{};unsigned generation{};bool operator==(const Handle&)const=default;};
U game=10,slot[2]{100000,0};
U Player(unsigned seat){return slot[seat];}
unsigned char bytes[700000]{};
template<class T> void Set(U a,T v){POLL_CHECK(a<sizeof(bytes)-sizeof v);std::memcpy(bytes+a,&v,sizeof v);}
template<class T> bool Read(U a,T& v){
    if(a==game+0xede220){Refresh();return false;}
    if(!a||a>sizeof(bytes)-sizeof v)return false;
    std::memcpy(&v,bytes+a,sizeof v);return true;
}
U Resolve(Handle h){unsigned gen{};return h.slot&&Read(h.slot+0x94,gen)&&gen==h.generation?h.slot:0;}
}
struct Actor{
    mem::Handle handle{};U id{};
    bool operator==(const Actor&)const=default;
    bool Matches(U body)const{return body&&mem::Resolve(handle)==body;}
};
namespace guest_combat{
U HealthVtable=33;
Actor Identify(U b){unsigned g{};if(!b||!mem::Read(b+0x94,g))return {};return {{b,g},b+100};}
}
namespace tw_player_locator{U PlayerVtable=1;}
namespace tw_player_paired{
U ControllerTable=2;
enum class State{Ordinary,Paired};
namespace detail{
struct Process{U live{};unsigned generation{};bool operator==(const Process&)const=default;};
struct R{Process process{};bool operator==(const R&)const=default;};
struct Observation{State state{};R rows[2]{};Process action{};bool operator==(const Observation&)const=default;};
Observation observed{};
Observation Observe(U,U,bool){return observed;}
}}
namespace melee_getter{U Slot=0xe90,NpcGetter=3,NpcControllerAction=4;}
namespace infected_matcher{
struct BoundSample{U art{},player{};float time{};bool absolute{};};
float phase=.8f;U offset{},unavailable{};bool missing{};
template<class R>bool ReadBoundSample(U instance,BoundSample& b,R){if(missing||instance==unavailable)return false;b.art=instance+1000;b.player=instance+100+offset;b.time=phase;return true;}
}
namespace victim_roots{
bool SameHandle(mem::Handle a,mem::Handle b){return a==b;}
bool NoActor(mem::Handle a){return !a.slot;}
bool RoleClip(U,unsigned i,U& out){out=77+i;return true;}
bool HumanRoleClip(U p,unsigned i,U& out){return RoleClip(p,i,out);}
}
namespace enemy_animation{unsigned Family(U){return 1;}}
namespace nr_enemy{struct View{struct Key{U id{},run{},encounter{},spawner{},occurrence{};}key;U peerId{};};}
namespace enemies{
U frame=99;
std::atomic<U> scopeVersion{11};U WaveFrame(){return frame;}
struct Book{bool TryObserveLocal(U,nr_enemy::View&){return false;}}book;
}
namespace bystander{
enum class RoleProof{RegisteredRows,SeparateControllers};
struct ActorRow{U body,id,slot;unsigned generation;};
struct Target{U host{},guest{},spawner{},occurrence{};bool operator==(const Target&)const=default;};
struct Stage{U action{1},stage{2},move{50},enemyMove{50},victim{};Target target{200100,200101,10,1};
    U clips[2]{78,77};float seconds[2]{};struct Roles{RoleProof proof{};}roles;};
struct Frame{Stage move{};U sequence{1};bool released{};};
bool RegisteredPair(const auto& obs,const auto& c,const auto& cast){
    return obs.action.live==c.instance&&obs.rows[0].process.live==cast[0].body&&
        obs.rows[1].process.live==cast[1].body;
}
}
namespace by{
U traceOwnerPublished{};
struct Actors{U attackerBody=100000,defenderBody=200000;Actor attacker,defender;};
struct Source{bystander::Frame last;Actors actors;Action player;}source;
struct Active{Actors actors;bystander::Stage stage;U scope=11,began=555;bool playing=true;}active;
struct Received{bystander::Frame frame;}incoming;
Received* current=&incoming;
}
namespace r28_grab{unsigned Classify(U name){return name==800?4:0;}}
Row Stamp(Kind k){Row r;r.kind=k;r.segment=1;r.frame=enemies::frame;r.us=r.frame*1000;r.pair.room.scope=11;return r;}
#include "../src/paired_kill_poll.inl"
using mem::Set;
void Data(U b,U pool,U ac,U name){
    Set(b+0x94,7u);Set(b+0x610,pool);Set(pool,U{43});Set(pool+0x40,20);Set(pool+0x70,2);
    Set(b+0x1b8,ac);Set(ac+0x20,1u);Set(ac+0x28,ac+100);Set(ac+120,std::uint8_t{1});
    Set(ac+108,ac+200);Set(ac+208,2u);Set(ac+200+0x640,1u);Set(ac+200+0x638,ac+3000);
    Set(ac+3000,ac+3100);Set(ac+3100,ac+3200);Set(ac+3100+0x12,std::uint16_t{1});
    Set(ac+3200,ac+3300);Set(ac+3300+0x108,name);Set(ac+4300+0x18,name);Set(ac+4300+0x38,ac+4500);
    Set(ac+4500+0x1c,30.f);Set(ac+4500+0x22,std::uint16_t{61});
}
Room room{11,1,2,3,4,true};
void tick(unsigned seat=0){++enemies::frame;Poll(room,seat,enemies::frame);}
Batch take(){
    Batch b;journal.Take(b);return b;
}
Row ask(){
    journal.Put(Stamp(Kind::Kill),Match::Physical,Verified,nullptr,RequestPlayback);
    auto b=take();POLL_CHECK(b.rows.size()==1);
    return b.rows.at(0);
}
bool has(const Batch& b,Kind kind){return std::any_of(b.rows.begin(),b.rows.end(),[&](const auto& row){return row.kind==kind;});}
inline void Run(){
    constexpr U V=100000,A=200000,C=300000,N=310000,X=320000,H=400000,B=410000,J=420000;
    Data(V,H,500000,78);Data(A,B,510000,77);
    Set(V,U{11});Set(V+0x3108,C);Set(C,U{12});Set(C+0x118,V);
    Set(A,U{430000});Set(430000+0xe90,U{13});Set(A+0x1bc8,U{440000});Set(440008,U{450000});
    Set(450000+0x28,N);Set(N,U{460000});Set(460000+0xe8,U{14});
    Set(X+0x94,8u);Set(X+0xe90,U{470000});Set(X+0xe98,U{480000});Set(X+0xea0,U{481000});
    Set(X+0xeb0,6u);Set(470000,U{50});Set(C+0x130,mem::Handle{X,8});Set(N+0x18,mem::Handle{X,8});
    Set(X+0xede-0xede,U{reinterpret_cast<U>(&Refresh)});
    tick();POLL_CHECK(!journal.Pending());
    Set(480000+0x58,6u);tick();POLL_CHECK(!journal.Pending());
    by::source.actors.defender=guest_combat::Identify(A);
    by::source.player=*Current(guest_combat::Identify(V),V,true);
    by::traceOwnerPublished=1;tick();POLL_CHECK(!has(take(),Kind::Start));
    by::traceOwnerPublished=0;
    auto& rows=tw_player_paired::detail::observed;
    rows.state=tw_player_paired::State::Paired;
    rows.action={X,8};rows.rows[0].process={A,7};rows.rows[1].process={V,7};
    Set(X+0x1108,mem::Handle{A,7});Set(X+0x1118,mem::Handle{V,7});
    Set(X+0xd18,Lineage{42,2,3});
    Set(N+0x18,mem::Handle{});tick();auto b=take();
    POLL_CHECK(has(b,Kind::Cast)&&b.rows.back().value&&!b.rows.back().pair.interval&&!ask().pair.interval);
    Set(N+0x18,mem::Handle{X,8});tick();POLL_CHECK(has(take(),Kind::Start));
    constexpr U Y=340000;
    Set(Y+0x94,9u);Set(Y+0xe90,U{471000});Set(Y+0xe98,U{480000});Set(Y+0xea0,U{481000});
    Set(Y+0xeb0,6u);Set(471000,U{50});Set(N+0x18,mem::Handle{Y,9});
    Set(Y+0xd18,Lineage{43,2,3});Set(Y+0x1108,mem::Handle{A,7});Set(Y+0x1118,mem::Handle{V,7});
    POLL_CHECK(!ask().pair.interval);
    tick();b=take();
    POLL_CHECK(has(b,Kind::Exit)&&has(b,Kind::Lost)&&has(b,Kind::Cast)&&!has(b,Kind::Start)&&!ask().pair.interval);
    POLL_CHECK(b.rows.front().pair.attacker.instance==X&&watches[0].replaced);
    infected_matcher::phase=1;tick();POLL_CHECK(!has(take(),Kind::Sample));
    Set(Y+0xd18,Lineage{42,2,3});Set(Y+0x1118,mem::Handle{});tick();b=take();
    POLL_CHECK(has(b,Kind::Cast)&&!has(b,Kind::Exit)&&!ask().pair.interval);
    Set(Y+0x1118,mem::Handle{V,7});tick();POLL_CHECK(has(take(),Kind::Start));
    POLL_CHECK(ask().pair.Mutual());
    Set(Y+0x1118,mem::Handle{});POLL_CHECK(!ask().pair.interval);Set(Y+0x1118,mem::Handle{V,7});
    infected_matcher::missing=true;auto request=ask();infected_matcher::missing=false;
    POLL_CHECK(request.check==PlaybackCheck::Missing&&request.pair.Mutual()&&request.pair.move==50);
    POLL_CHECK(request.pair.attacker.id==A+100&&request.pair.victim.id==V+100&&request.requestPhase[0]<0);
    const auto prior=request.pair.interval;
    ++infected_matcher::offset;request=ask();--infected_matcher::offset;
    POLL_CHECK(request.check==PlaybackCheck::Changed&&request.previousInterval==prior&&!request.pair.interval);
    POLL_CHECK(request.pair.attacker.id==A+100&&request.pair.victim.id==V+100&&!request.pair.move&&
               !request.pair.attacker.clip&&!request.pair.victim.controller&&!request.pair.registered);
    infected_matcher::phase=.2f;request=ask();
    POLL_CHECK(request.check==PlaybackCheck::Rewound&&!request.pair.interval&&!request.pair.move);
    std::puts("PASS r533 S11 missing sampler preserves cast and move, replacement and rewind retain only actor facts");
    tick();POLL_CHECK(has(take(),Kind::Start)&&ask().requestPhase[0]==.2f);
    std::puts("PASS r533 B4 B5 between-poll sampler and rewind, early cast, unrelated same clip, reciprocal linked actions");
    rows={};Set(N+0x18,mem::Handle{X,8});
    for(bool named:{true,false}){
        Set(C+0x130,mem::Handle{X,8});tick();POLL_CHECK(has(take(),Kind::Start));
        Set(C+0x130,mem::Handle{X,10});tick();POLL_CHECK(has(take(),Kind::Gap));
        Set(471000,U{800});Set(Y+0x1108,mem::Handle{});Set(Y+0x1118,mem::Handle{});
        Set(C+0x130,named?mem::Handle{Y,9}:mem::Handle{});tick();b=take();
        POLL_CHECK(has(b,Kind::Separate)&&!has(b,Kind::Struggle)&&!has(b,Kind::Successor));
        POLL_CHECK(b.rows.back().value==(named?800:0)&&!b.rows.back().pair.interval);
    }
    Set(C+0x130,mem::Handle{X,8});tick();POLL_CHECK(has(take(),Kind::Start));
    Role hp{};unsigned seat{};int whole{};
    POLL_CHECK(ZeroOwner(H,hp,seat,whole)&&whole==20);
    Set(H+0x40,0);Set(H+0x44,.5f);POLL_CHECK(ZeroOwner(H,hp,seat,whole)&&!whole&&hp.fraction==.5f);
    Set(H+0x44,1.f);POLL_CHECK(!ZeroOwner(H,hp,seat,whole));
    Set(H+0x44,0.f);POLL_CHECK(ZeroOwner(H,hp,seat,whole)&&!whole&&!hp.fraction);
    Set(V+0x94,9u);POLL_CHECK(!ask().pair.interval);Set(V+0x94,7u);
    std::puts("PASS r533 S6 S7 post-gap escape and empty, held, fractional, invalid and zero HP");
    Set(B+0x70,4);tick();POLL_CHECK(has(take(),Kind::ModeRead));
    const U active=watches[0].p.interval;
    Set(N+0x18,mem::Handle{});tick();b=take();
    POLL_CHECK(has(b,Kind::Exit)&&b.rows.front().pair.interval==active&&!has(b,Kind::Lost));
    POLL_CHECK(!ask().pair.interval&&watches[0].exitAt);
    tick();POLL_CHECK(!has(take(),Kind::Exit));
    Set(C+0x130,mem::Handle{Y,9});Set(B+0x70,2);tick();b=take();
    POLL_CHECK(has(b,Kind::Successor)&&!has(b,Kind::Struggle)&&b.rows.front().value==800&&
               b.rows.front().pair.interval==active&&!b.rows.front().pair.registered);
    POLL_CHECK(has(b,Kind::ModeRead)&&b.rows.back().pair.interval==active&&!b.rows.back().pair.registered);
    POLL_CHECK(!b.rows.back().pair.attacker.instance&&b.rows.back().pair.attacker.pool==B);
    Set(C+0x130,mem::Handle{X,8});Set(N+0x18,mem::Handle{X,8});tick();take();
    const U victimFirst=watches[0].p.interval;
    infected_matcher::missing=true;
    Set(C+0x130,mem::Handle{Y,9});tick();b=take();
    infected_matcher::missing=false;
    POLL_CHECK(has(b,Kind::Successor)&&b.rows.front().value==800&&has(b,Kind::Tail));
    POLL_CHECK(watches[0].p.attacker.phase<0&&!watches[0].gap);
    Set(N+0x18,mem::Handle{});tick();b=take();
    POLL_CHECK(has(b,Kind::Exit)&&b.rows.front().pair.interval==victimFirst&&!has(b,Kind::Successor));
    Set(C+0x130,mem::Handle{X,8});Set(N+0x18,mem::Handle{X,8});tick();take();
    std::puts("PASS r533 S14 solo successor and stored return after exit, later exit after solo successor");
    Set(N+0x18,mem::Handle{X,10});tick();b=take();
    POLL_CHECK(has(b,Kind::Gap)&&!has(b,Kind::Exit)&&!ask().pair.interval);
    Set(N+0x18,mem::Handle{X,8});tick();take();
    Set(B+0x70,4);tick();take();mem::slot[0]=0;Set(B+0x70,2);tick();b=take();
    POLL_CHECK(has(b,Kind::Tail)&&has(b,Kind::ModeRead)&&!b.rows.back().pair.attacker.partner);
    POLL_CHECK(!ask().pair.interval&&watches[0].modes.Back());
    mem::slot[0]=V;tick();take();Set(B+0x70,4);tick();take();
    std::puts("PASS r533 S9 S10 attacker-first exit, unreadable handle, unrelated action and same-pool tail return");
    Set(J,U{43});Set(J+0x70,4);Set(A+0x610,J);tick();POLL_CHECK(has(take(),Kind::Start));
    Set(J+0x70,2);tick();b=take();
    POLL_CHECK(has(b,Kind::ModeRead)&&watches[0].modes.pool==J&&watches[0].modes.first==4);
    Set(A+0x610,B);Set(B+0x70,2);tick();take();Set(B+0x70,4);tick();take();
    Set(A+0x610,J);Set(J+0x70,4);tick();take();
    POLL_CHECK(ask().pair.interval);
    mem::slot[0]=0;Set(J+0x70,2);infected_matcher::phase=1;tick();b=take();
    POLL_CHECK(has(b,Kind::Tail)&&has(b,Kind::ModeRead)&&watches[0].p.attacker.phase==1);
    POLL_CHECK(watches[0].modes.first==4&&!watches[0].p.registered&&!ask().pair.interval);
    Set(A+0x610,B);tick();b=take();POLL_CHECK(has(b,Kind::Lost)&&!has(b,Kind::ModeRead));
    Set(A+0x610,J);mem::slot[0]=V;tick();take();mem::slot[0]=0;
    Set(480000+0x58,5u);tick();POLL_CHECK(has(take(),Kind::Gap)&&watches[0].p.attacker.instance==X);
    Set(480000+0x58,6u);Clear(0);mem::slot[1]=V;
    by::active.actors.attacker=guest_combat::Identify(V);by::active.actors.defender=guest_combat::Identify(A);
    tick(1);b=take();POLL_CHECK(has(b,Kind::Start)&&watches[1].p.playing);
    Set(N+0x18,mem::Handle{X,10});tick(1);b=take();POLL_CHECK(!has(b,Kind::VisualEnd)&&watches[1].p.attacker.instance==X&&watched[2]==V);
    Set(N+0x18,mem::Handle{X,8});tick(1);take();Handback(11,by::active.stage,554);POLL_CHECK(!journal.Pending());
    Set(J+0x70,4);tick(1);POLL_CHECK(has(take(),Kind::ModeRead));
    for(U missing:{U{503300},U{513300}}){
    const U copy=watches[1].p.interval;
    Handback(11,by::active.stage,555);POLL_CHECK(has(take(),Kind::VisualEnd));
    infected_matcher::unavailable=missing;
    tick(1);POLL_CHECK(!has(take(),Kind::Start)&&watches[1].closed&&watches[1].p.interval==copy);
    infected_matcher::unavailable=0;
    Set(N+0x18,mem::Handle{});tick(1);b=take();
    POLL_CHECK(has(b,Kind::Exit)&&b.rows.front().pair.interval==copy&&!has(b,Kind::Lost));
    Set(J+0x70,2);tick(1);b=take();
    POLL_CHECK(has(b,Kind::ModeRead)&&watches[1].modes.Back()&&!has(b,Kind::Exit));
    Set(C+0x130,mem::Handle{});tick(1);b=take();
    POLL_CHECK(has(b,Kind::Successor)&&b.rows.front().value==0&&!has(b,Kind::Struggle));
    Set(C+0x130,mem::Handle{X,8});Set(N+0x18,mem::Handle{X,8});
    Clear(1);tick(1);take();Set(J+0x70,4);tick(1);take();
    }
    Clear(1);mem::slot[1]=0;mem::slot[0]=V;
    constexpr U other=220000,controller=360000;
    Data(other,421000,530000,77);
    Set(other,U{430000});Set(other+0x1bc8,U{441000});Set(441008,U{451000});
    Set(451000+0x28,controller);Set(controller,U{460000});
    Set(Y+0x1108,mem::Handle{other,7});Set(Y+0x1118,mem::Handle{V,7});
    for(bool mutual:{true,false}){
        Clear(0);Set(C+0x130,mem::Handle{X,8});Set(N+0x18,mem::Handle{X,8});tick();take();
        const auto old=watches[0].p.interval;
        Set(N+0x18,mem::Handle{});tick();POLL_CHECK(has(take(),Kind::Exit));
        Set(C+0x130,mem::Handle{Y,9});Set(controller+0x18,mutual?mem::Handle{Y,9}:mem::Handle{});
        tick();b=take();
        POLL_CHECK(has(b,Kind::Successor)&&b.rows.front().value==800&&b.rows.front().pair.interval==old&&
                   !b.rows.front().pair.registered&&!has(b,Kind::Exit)&&
                   !has(b,Kind::ModeRead)&&has(b,Kind::Start)==mutual);
        for(const auto& row:b.rows)
            POLL_CHECK(row.kind!=Kind::Struggle||row.pair.interval!=old);
    }
    std::puts("PASS r536 handback tolerates either missing sampler and a different NPC preserves only the raw successor");
    std::puts("PASS r533 S13 copy handback keeps timing closed through delayed exit and same-pool return");
    POLL_CHECK(!refresh);
    std::puts("PASS r533 N2 active and tail pool replacement, handback, no refresh");
}
#undef POLL_CHECK
}
