// SPDX-License-Identifier: GPL-3.0-only
// Offline adapter for the production owner, publisher and repair loops.
// Compile separately with /std:c++20 /EHsc /I src. No game dependencies.
#include <algorithm>
#include <optional>
#include <thread>
#include <array>
#include <new>
#include <cstdlib>
#define REQUIRE(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<" " #x "\n";std::exit(1);}}while(false)
#include <iostream>
#include "../src/paired_down.hpp"
using U=std::uint64_t;
using Action=standalone::paired_down::Action;
struct Handle{U slot;unsigned generation;bool operator==(const Handle&)const=default;};
struct Actor{Handle handle;U id;bool Matches(U body)const{return body==handle.slot;}bool operator==(const Actor&)const=default;};
constexpr Actor ellie{{10,7},21},fixture_enemy{{20,8},31};
struct Controller:Action{U definition{};bool operator==(const Controller&)const=default;};
Controller fixture_v{{100,12,{13,1,2},4},9},fixture_a{{200,15,{13,1,2},5},9};
std::array<Handle,4> fixture_roles{fixture_enemy.handle,ellie.handle},npcRoles=fixture_roles;
Handle damage=fixture_enemy.handle,fixture_seat=ellie.handle;
float phases[2]={.1f,.3f};
namespace nr_enemy{
struct Key{U run{},encounter{},id{};U spawner=7,occurrence=3;bool operator==(const Key&)const=default;explicit operator bool()const{return id;}};
struct View{Key key;U peerId;bool friendly{},killed{},peerKilled{},guestDeathReported{};};
}
namespace standalone{
namespace victim_roots{
bool SameHandle(Handle x,Handle y){return x==y;}
bool NoActor(Handle h){return !h.slot;}
bool RoleClip(U d,unsigned pos,U& clip){clip=10+pos;return d;}
}
namespace retail::partner_floor{
constexpr std::array<U,5> KillReturns{101,102,103,104,105};
}
unsigned sets{},debits{};
namespace guest_combat{
constexpr U FinisherReturn=106;
struct Blow{U incomingTarget=10,incomingEvent=300;paired_down::Witness witness{};};
Blow hit;
struct Slot{Blow* Get(){return &hit;}}physicalBlow;
float damageAmount=16000.f;
bool Amount(U,float& raw){raw=damageAmount;return true;}
bool NativeCause(U,U){return true;}
bool NativeFinisherMarker(bool measured,float raw){return measured&&raw>=15000&&raw<=20000;}
Actor Identify(U who){return who==20?fixture_enemy:ellie;}
auto originalHealth=+[](void* pool,float amount,unsigned a,unsigned b,unsigned c,unsigned d){
    REQUIRE(pool==reinterpret_cast<void*>(50)&&amount==16000&&a==0&&b==0&&c==1&&d==0);++debits;
};
}
namespace enemies{
std::atomic<U> scopeVersion{1};
bool worldActive=true;
struct Book{
    bool busy{};
    void (*overlap)(){};
    bool TryLocal(U id,nr_enemy::View& row){REQUIRE(!busy);if(overlap)overlap();row={{2,3,id},45};return true;}
    nr_enemy::View TrialView(U,U){return {{2,3,31},45};}
}book;
}
namespace r20_off_guard{bool human{};bool Infected(U){return !human;}}
namespace r15_context{bool OwnsIdleFrame(){return true;}}
namespace coop_revive_health{
std::atomic<U> ownerComponent{50},ownerBody{10};
bool watchPatientComponent{},closing{},seatReadable=true;
auto stockSet=+[](void* pool,int n){REQUIRE(pool==reinterpret_cast<void*>(50)&&n==0);++sets;};
struct EnvironmentDelivery{static inline bool current=false;};
struct ActorDelivery{static inline bool current=false;};
struct Replay{template<class T,class F> static void Invoke(T*,F f){f();}};
bool Replaying(U){return false;}
struct Place{
    U start=2,task=3,definition=4,node=5,sub=6;
    bool Matches(Place p,bool detached)const{return node==p.node&&(start==p.start||(detached&&!p.start));}
}card;
struct Seat{Actor actor=ellie;U body=10,component=50;};
struct Link{U run=2,encounter=3;bool host=true;bool Fresh(U)const{return true;}};
struct Pair{Seat physical{};Link link{};U version=1,binding=11;Place place{};};
struct Target{Pair pair;bool owner=true;Seat Body()const{return pair.physical;}};
bool Resolve(U,U,Target&){return true;}
bool refused{};
const char* BindRefusal(U){
    if(refused)return "missing partner";
    ownerBody=10;ownerComponent=50;return nullptr;
}
Pair Snapshot(){Pair p;p.physical.component=ownerComponent.load();return p;}
bool Current(Pair,Seat,bool){return true;}
bool Dead(Seat,bool& d){d=false;return true;}
Place CurrentCard(){return card;}
Seat ReadSeat(int){return {{fixture_seat,ellie.id},seatReadable?10u:0u,50};}
bool Closing(U){return closing;}
bool SeatCurrent(Seat,bool){return seatReadable;}
unsigned writes{};
struct Health{int current=1;float fraction{};}readback;
bool Vitals(U,Health& h){h=readback;return true;}
bool SetLivingFloor(Seat){++writes;return true;}
}
namespace coop_revive{
enum class Cause {None,Wipe};
struct Verdict{Cause cause{};};
struct View{U binding=11;bool terminal=false,localDown=false,detached=false,armed=true;Verdict deathVerdict{};};
struct Ch{
    View view{};
    View Inspect(U){return view;}
    template<class F> bool ReplayStanding(U,F f){
        if(view.terminal||view.localDown||view.deathVerdict.cause!=Cause::None)return false;
        f();return true;
    }
    template<class F> bool CoverNativeDeath(U,U,F f){if(!f())return false;view.localDown=true;return true;}
}channel;
}
namespace bystander{
using Id=U;
struct Pose{};
struct Stage{unsigned victim=0;std::array<U,2> clips{11,10};bool solved=true;};
struct Frame{
    U sequence=1;Stage move{};Pose infected{},playerLayer{};
    std::optional<Pose> grabbedPlayer{},terminalRoles{};
    float elapsed{};bool released{};
    std::optional<std::array<float,2>> referencePhases;
};
struct Ch{
    U ack{},ends{},updates{};
    bool HandedBack(U scope,U wire){return ack==wire&&scope==1;}
    void Publish(U,U,const Frame& f,bool edge){
        if(edge){REQUIRE(f.released);++ends;}else{REQUIRE(!f.released);++updates;}
    }
}ch;
Ch& FromOwner(bool){return ch;}
namespace native{
struct ReleasedPair{U scope{},wire{};Actor victim{},npc{};Action player{},enemy{};};
ReleasedPair releasedPair,retiredPair;
U scriptScope=1,sourceSequence=30;
struct Pair{Actor attacker=ellie,defender=::fixture_enemy;U attackerBody=10,defenderBody=20;nr_enemy::Key enemy{2,3,31};U peer=45;};
struct Source{Frame last{};Pair actors{};Action player=fixture_v,enemy=fixture_a;bool hostOwned{};U start{},rootAt{};}source;
bool GrabPairSample(const Frame&){return true;}
bool Displayed(Actor,U,Pose&){return true;}
#include "paired_down_publish.inl"
struct Game{U base;void* context;};
void EndSource(Game,U scope,U now){
    auto f=source.last;f.released=true;f.sequence=++sourceSequence;
    PublishEnd(scope,now,f);source.last.sequence=0;
}
struct BodyFlags{bool collider{},reactions{};};
namespace mem{U resolved=20;U Resolve(Handle){return resolved;}}
namespace combat{
struct Result{const char* outcome{};std::optional<BodyFlags> applied;};
unsigned writes{};bool readable{};
bool Apply(Actor a,U body,bool copy,BodyFlags flags,bool restoring,Result*){
    REQUIRE(a==fixture_enemy&&body==20&&!copy&&restoring&&flags.reactions);
    if(!readable)return false;
    ++writes;return true;
}
}
std::array<Actor,2> Traced(Pair p){return {p.attacker,p.defender};}
namespace evidence{
struct Note{U scope,now,wire;Stage stage;Actor actor;unsigned role;BodyFlags before,want;
    std::optional<BodyFlags> applied;const char* what;const char* result;};
struct Journal{unsigned notes{};void Control(Note){++notes;}}journal;
}
#include "paired_down_restore.inl"
}
}
namespace paired_down::native{
namespace mem{
using Handle=::Handle;
constexpr U game=10000;
U Resolve(Handle x){return x.slot;}
U Player(int){return 25;}
Handle Seat(int){return fixture_seat;}
bool Read(U at,std::array<Handle,4>& r){r=at==100+0x1108?fixture_roles:npcRoles;return true;}
bool Read(U,Handle& h){h=damage;return true;}
}
U sampler=1;
std::optional<Controller> Current(Actor,U,bool player){return player?fixture_v:fixture_a;}
struct Cursor{U instance{},sampler{};float phase{};};
std::optional<Cursor> Sample(U body,U){float f=phases[body==10?0:1];if(f<0)return {};return Cursor{body,body+sampler,f};}
}
}

#include "paired_down_owner.inl"

int main(){
    namespace pd=standalone::paired_down;
    namespace nat=pd::native;
    namespace hp=standalone::coop_revive_health;
    namespace by=standalone::bystander;
    namespace pub=by::native;
    namespace rescue=standalone::coop_revive;
    namespace guest=standalone::guest_combat;
    namespace roster=standalone::enemies;
    using standalone::sets;using standalone::debits;
    using S=pd::Signal;
    const auto player=fixture_v,npc=fixture_a;
    pd::intercept=nat::Intercept;pd::holding=nat::Holding;pd::measure=nat::Measure;pd::enabled=true;pd::peerScope=1;
    auto capture=[]{
        guest::hit.witness={};nat::Capture(300,10,guest::hit.witness);
    };
    auto setup=[&]{
        REQUIRE(!nat::live);roster::scopeVersion=1;rescue::channel.view={};
        hp::seatReadable=true;hp::card={};hp::closing=false;hp::ownerBody=10;hp::ownerComponent=50;
        hp::readback={};hp::writes=sets=debits=0;fixture_seat=ellie.handle;
        fixture_v=player;fixture_a=npc;phases[0]=.15f;phases[1]=.2f;
        by::ch={};pub::source={};pub::releasedPair={};pub::retiredPair={};capture();
    };
    auto tick=[](U n){nat::Tick(&fixture_seat,n,false);};
    auto kill=[](S kind=S::Set,U caller=99999,float raw=16000.f){
        if(caller==99999)caller=kind==S::Debit?10106:10101;
        return pd::Request({kind,caller,raw,{0,0,1,0}},50,100);
    };
    setup();
    REQUIRE(!kill(S::Die)&&!kill(S::Quiet)&&!kill(S::Set,10104)&&!kill(S::Set,10105));
    REQUIRE(!kill(S::Debit,0,20)&&!kill(S::Debit,0,16000)&&!kill(S::Debit,10101,16000));
    REQUIRE(!pd::Request({S::Debit,10106,16000,{1,0,1,0}},50,100));
    // PC3, run 1. The same clicker is present but the frenzy hit has no pair.
    fixture_v={};fixture_a={};guest::damageAmount=2000;capture();
    REQUIRE(!pd::Request({S::Debit,0,2000,{}},50,83961140)&&!nat::live);
    fixture_v=player;fixture_a=npc;capture();REQUIRE(!kill(S::Debit,10106,2000));
    guest::damageAmount=16000;setup();
    hp::ActorDelivery::current=true;REQUIRE(!kill());hp::ActorDelivery::current=false;
    damage={90,7};REQUIRE(!kill());damage=fixture_enemy.handle;
    ++nat::sampler;REQUIRE(!kill());--nat::sampler;
    ++fixture_a.generation;REQUIRE(!kill());--fixture_a.generation;
    npcRoles[1]={};REQUIRE(!kill());npcRoles=fixture_roles;
    phases[0]=-1;REQUIRE(!kill());phases[0]=.15f;
    standalone::r20_off_guard::human=true;REQUIRE(!kill());standalone::r20_off_guard::human=false;
    guest::damageAmount=10;REQUIRE(!kill());guest::damageAmount=16000;
    REQUIRE(!nat::live&&!hp::writes);
    std::cout<<"PASS r534 scripted and deferred symbols, nested setter, missing sampler, replaced cast, foreign hit, human bypass\n";
    setup();
    roster::book.overlap=[]{
        roster::book.busy=true;
        std::thread second([]{REQUIRE(pd::Request({S::Set,10101},50,100));});
        second.join();roster::book.busy=false;
    };
    REQUIRE(kill());roster::book.overlap=nullptr;
    pub::source.last.move.solved=false;REQUIRE(!pub::PublishHeld(1,101));
    pub::source.last.move.solved=true;
    pub::source.last.referencePhases=std::array<float,2>{0.f,0.f};
    phases[0]=.4f;phases[1]=.6f;REQUIRE(pub::PublishHeld(1,115));tick(115);
    REQUIRE(pub::source.last.referencePhases->at(0)==.4f&&pub::source.last.referencePhases->at(1)==.6f);
    phases[0]=1;phases[1]=.8f;REQUIRE(pub::PublishHeld(1,120));tick(120);
    fixture_v={};phases[1]=.9f;REQUIRE(pub::PublishHeld(1,130));
    REQUIRE(pub::source.last.referencePhases->at(0)==1&&pub::source.last.referencePhases->at(1)==.9f);
    phases[1]=-1;REQUIRE(pub::PublishHeld(1,135)&&pub::source.rootAt==130);
    fixture_a={};tick(140);REQUIRE(hp::writes==1&&!nat::live);
    setup();hp::readback.fraction=.25f;REQUIRE(kill());fixture_v={};tick(200);
    REQUIRE(sets==1&&!rescue::channel.view.localDown);
    std::cout<<"PASS r534b frenzy bypass, equal nested debit, first overlap, alignment recovery and live reference clocks\n";
    for(unsigned shorter:{0u,1u}){
        setup();REQUIRE(kill());
        {
            nat::Read pin;roster::book.busy=true;
            std::thread worker([&]{REQUIRE(kill()&&kill(S::Debit)&&!kill(S::Set,10104));});
            const auto copy=pin.entry->initial;worker.join();
            REQUIRE(copy.wait.since==100&&nat::live.load()==pin.entry);roster::book.busy=false;
        }
        phases[shorter]=1;tick(125);
        (shorter?fixture_a:fixture_v)={};phases[shorter]=-1;
        REQUIRE(pub::PublishHeld(1,130));tick(130);
        REQUIRE(by::ch.updates==1&&!by::ch.ends&&!hp::writes);
        phases[1-shorter]=1;REQUIRE(pub::PublishHeld(1,155));tick(155);
        REQUIRE(by::ch.ends==1&&!hp::writes);
        by::ch.ack=pub::releasedPair.wire-1;tick(220);REQUIRE(!hp::writes);
        by::ch.ack=pub::releasedPair.wire;tick(310);tick(320);
        REQUIRE(!nat::live&&hp::writes==1&&rescue::channel.view.localDown&&!sets&&!debits);
    }
    std::cout<<"PASS r534 duplicate during VM copy and busy roster, either controller cleared, longer role, delayed matching END\n";
    // Partner stab replaces the attacker's action. A shot can clear it entirely.
    for(bool stab:{false,true}){
        setup();REQUIRE(kill());tick(110);REQUIRE(!hp::writes);
        if(stab)++fixture_a.generation;else fixture_a={};
        tick(125);tick(150);REQUIRE(!nat::live&&hp::writes==1&&!sets&&rescue::channel.view.localDown);
        setup();if(stab)++fixture_a.generation;else fixture_a={};
        tick(125);REQUIRE(!nat::live&&!hp::writes&&!rescue::channel.view.localDown);
    }
    std::cout<<"PASS r534b partner stab replacement and shot exit before and after lethal contact\n";
    setup();REQUIRE(kill());hp::ownerBody=hp::ownerComponent=0;hp::seatReadable=false;hp::card.task=0;
    tick(110);REQUIRE(nat::live&&!sets);hp::seatReadable=true;hp::card={};tick(120);REQUIRE(nat::live);
    fixture_a={};tick(130);REQUIRE(!nat::live&&hp::writes==1&&!sets);
    REQUIRE(hp::ownerBody==10&&hp::ownerComponent==50);
    setup();REQUIRE(kill());hp::refused=true;fixture_a={};tick(140);
    REQUIRE(!nat::live&&sets==1&&!hp::writes);hp::refused=false;
    setup();REQUIRE(kill());roster::scopeVersion=2;rescue::channel.view.binding=0;hp::card.start=0;
    tick(150);tick(160);REQUIRE(sets==1&&!nat::live&&!hp::writes);
    for(U now:{200u,33000u}){
        setup();REQUIRE(kill(S::Debit));roster::scopeVersion=3;rescue::channel.view.binding=33;tick(now);
        REQUIRE(!nat::live&&debits==1&&!sets&&!hp::writes);
    }
    setup();REQUIRE(kill());hp::closing=true;tick(140);REQUIRE(!nat::live&&sets==1);
    setup();REQUIRE(kill());++hp::card.node;tick(140);REQUIRE(!nat::live&&!sets&&!hp::writes);
    setup();REQUIRE(kill());++fixture_seat.generation;tick(140);REQUIRE(!nat::live&&!sets&&!hp::writes);
    setup();REQUIRE(kill());rescue::channel.view.deathVerdict.cause=rescue::Cause::Wipe;
    tick(120);REQUIRE(!nat::live&&!sets&&!hp::writes);
    std::cout<<"PASS r534 pause gap, disconnect, rejoin either side of timeout, exact debit flags, travel, replacement, team verdict\n";
    for(int value:{0,45}){
        setup();REQUIRE(kill());hp::readback.current=value;tick(32100);tick(32200);
        REQUIRE(!nat::live&&sets==1&&hp::writes==1&&!rescue::channel.view.localDown);
    }
    setup();REQUIRE(kill());rescue::channel.view.armed=false;hp::seatReadable=false;
    tick(32100);REQUIRE(nat::live&&!sets);hp::seatReadable=true;tick(33000);REQUIRE(sets==1&&!nat::live);
    setup();REQUIRE(kill(S::Debit));fixture_v={};hp::readback.current=0;tick(140);
    REQUIRE(!nat::live&&hp::writes==1&&debits==1&&!rescue::channel.view.localDown);
    setup();phases[0]=phases[1]=1;REQUIRE(kill());tick(105);tick(605);
    REQUIRE(!nat::live&&hp::writes==1&&pd::unconfirmed);
    setup();phases[0]=phases[1]=1;tick(150);pub::EndSource({},1,160);tick(190);
    REQUIRE(!nat::live&&!hp::writes&&!sets&&!debits&&by::ch.ends==1);
    std::cout<<"PASS r534 ignored floor, zero primary with live secondary, stalled timer, lost echo, late kill and live escape\n";
    pub::repairs[1]={{},1,7,100,{}, {true,true}};
    pub::RetryControls(99);REQUIRE(pub::Repairing()&&!pub::evidence::journal.notes);
    pub::RetryControls(110);REQUIRE(pub::Repairing()&&!pub::combat::writes);
    pub::combat::readable=true;pub::RetryControls(130);
    REQUIRE(!pub::Repairing()&&pub::combat::writes==1&&pd::restored==1);
    pub::repairs[1]={{},1,8,200,{}, {true,true}};pub::mem::resolved=25;
    pub::RetryControls(250);pub::RetryControls(701);
    REQUIRE(!pub::Repairing()&&pub::combat::writes==1&&pd::abandoned==1&&pub::evidence::journal.notes==4);
    std::cout<<"PASS r534 restore unreadable then verified, changed generation refused, expired and traced\n";
    nat::Collect();
}
