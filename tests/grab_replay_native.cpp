// SPDX-License-Identifier: GPL-3.0-only
// Offline memory adapter for the exact selection callback. No VM or game.
#include <optional>
#include <iostream>
#include "../src/paired_down.hpp"
#include "../src/grab_replay.hpp"
#include "../src/lib/method6/enemy/grab_moves.hpp"
namespace standalone::partner_grab_prompt {constexpr std::uint64_t GrabType=968119338704262950ULL;}
using U=std::uint64_t;
struct Handle {U slot{};unsigned generation{};bool operator==(const Handle&)const=default;};
struct Actor {Handle handle{};U id{};};
struct Controller : standalone::paired_down::Action {U definition{};bool operator==(const Controller&)const=default;};
constexpr Actor player{{10,7},21},npc{{20,8},31},other{{30,9},32};
Controller victimMove{{100,12,{13,1,2},4},9},attackMove{{200,7351526084272508116ULL,{13,1,2},15},9};
std::array<Handle,4> roles{npc.handle,player.handle},registered=roles;
U fixtureCategory=13238071714262013557ULL;
namespace nr_runner { constexpr U Sid(std::string_view name){return name=="melee-npc-synced-finisher"?13238071714262013557ULL:0;} }
#include "../src/lib/enemy/types.hpp"
namespace standalone::grab_replay::native {
namespace mem {
using Handle=::Handle;
U Player(int){return 25;}
U Resolve(Handle h){return h.slot;}
bool Read(U at,std::array<Handle,4>& h){h=at==100+0x1108?roles:registered;return true;}
bool Read(U at,U& v){v=fixtureCategory;return at==9+0x10;}
}
namespace hp {
std::atomic<U> ownerBody=10;
struct Seat{Actor actor=player;U body=10;};
Seat ReadSeat(int){return {};}
}
namespace vr {
bool SameHandle(Handle a,Handle b){return a==b;}
bool NoActor(Handle h){return !h.slot;}
bool RoleClip(U def,unsigned role,U& clip){
    if(attackMove.name==8083828409592569798ULL){
        clip=role?11386280692515484533ULL:7550877424118519227ULL;return def!=0;
    }
    clip=role?15619632348320740927ULL:17115588826622919978ULL;return def!=0;
}
}
namespace guest_combat {Actor Identify(U who){return who==20?npc:who==30?other:player;}}
namespace r20_off_guard {bool infected=true;bool Infected(U){return infected;}}
namespace tracks {
unsigned fault{},reads{};
std::optional<Controller> Current(Actor actor,U,bool physical,bool* seen=nullptr){
    if(actor.id==other.id||(!physical&&fault==1)||(physical&&fault==2))return {};
    if(seen)*seen=true;
    if(physical&&++reads==2){
        if(fault==3)return Controller{};
        if(fault==4){auto changed=victimMove;++changed.generation;return changed;}
    }
    return physical?victimMove:attackMove;
}
}
namespace enemies {
std::atomic<U> scopeVersion=1;bool worldActive=true;
struct Book{
    nr_enemy::View saved{{1,1,1,7,31,3},1,true,true,true,false,true,0,50.f,45};
    Book(){saved.enrolledHandle=npc.handle.slot;saved.enrolledGeneration=npc.handle.generation;}
    bool busy{};
    bool TryLocal(U,nr_enemy::View& v){if(busy)return false;v=saved;return true;}
}book;
}
#include "grab_replay_decision.inl"
}
int main(){
    namespace gr=standalone::grab_replay;
    namespace nat=gr::native;
    gr::Cast result{};
    for(bool host:{false,true}){
        const auto capture=[&]{return nat::Capture(1,host,10,21,7,result);};
        if(!capture()||result.move.clips[0]!=15619632348320740927ULL||result.move.clips[1]!=17115588826622919978ULL)return 1;
        if(result.patientAction||result.holderAction||result.patientBody||result.holderBody)return 16;
        standalone::bite_down::enabled=true;
        if(!capture()||!standalone::bite_down::Registered(result)||result.patientBody!=10||result.holderBody!=20||
           result.patientAction!=100||result.holderAction!=200||result.patientGeneration!=4||result.holderGeneration!=15||
           result.victimAction!=12||result.move.action!=attackMove.name)return 17;
        ++nat::enemies::book.saved.enrolledGeneration;
        if(capture())return 19;
        --nat::enemies::book.saved.enrolledGeneration;
        ++registered[1].generation;if(capture())return 18;registered=roles;
        standalone::bite_down::enabled=false;
        ++registered[1].generation;if(capture())return 2;registered=roles;
        ++fixtureCategory;if(capture())return 3;--fixtureCategory;
        nat::enemies::book.saved.friendly=true;if(capture())return 4;nat::enemies::book.saved.friendly=false;
        nat::r20_off_guard::infected=false;if(capture())return 5;nat::r20_off_guard::infected=true;
        ++attackMove.lineage.step;if(capture())return 6;--attackMove.lineage.step;
        if(nat::Capture(1,host,10,21,6,result)||nat::Capture(2,host,10,21,7,result))return 7;
    }
    std::puts("PASS r755 opt-in selection retains both issuing allocations and refuses a changed reciprocal role");
    std::puts("PASS r559d production selection before a sampler, reciprocal roles, category, physical generation, hostile target and scope");
    for(bool host:{false,true})for(bool wall:{false,true}){
        const auto capture=[&]{result={};return nat::Capture(1,host,10,21,7,result);};
        fixtureCategory=standalone::partner_grab_prompt::GrabType;
        victimMove.name=attackMove.name=wall?8541143475342338523ULL:5996787383996192422ULL;
        victimMove.lineage=attackMove.lineage={wall?171798691840ULL:442381631488ULL,3,wall?32767u:0u};
        const standalone::injuries::Source hit{"physical hit",871,host?31u:45u,host?45u:31u,7,3};
        if(capture()||!result.HitByGrabber(hit,host)||result.HitByGrabber(hit,!host)||result.move.Valid())return 8;
        const auto prior=result;
        for(unsigned i=1;i<=7;++i){
            standalone::injuries::Row sample{};gr::TraceSelection observation(sample,&prior);
            nat::tracks::fault=i==5?2:i==7?1:i;nat::tracks::reads=0;
            if(i==5)++registered[1].generation;
            if(i==6)roles[0]=other.handle;
            if(i==7)++victimMove.generation;
            result={};if(capture()||result.struggle||!sample.refused)return 14;
            if((std::string_view(sample.gate)=="missing controller")!=(i<=2))return 15;
            if(i==5)--registered[1].generation;
            if(i==6)roles[0]=npc.handle;
            if(i==7)--victimMove.generation;
        }
        nat::tracks::fault=0;
        nat::enemies::book.busy=true;
        if(capture()||!result.rosterBusy||result.struggle||result.move.Valid()||result.enemySlot!=prior.enemySlot||
           result.lineage!=prior.lineage||result.move.ownerEnemy!=prior.move.ownerEnemy)return 11;
        nat::enemies::book.busy=false;
        if(capture()||result.rosterBusy||!result.struggle)return 12;
        ++registered[0].generation;if(capture()||result.struggle)return 9;registered=roles;
        fixtureCategory=13238071714262013557ULL;
        victimMove.name=attackMove.name=8083828409592569798ULL;
        ++victimMove.lineage.step;++attackMove.lineage.step;
        if(!capture()||!prior.SamePair(result)||!standalone::victim_roots::Follows(result.lineage,prior.lineage)||
           result.move.clips!=std::array<U,2>{11386280692515484533ULL,7550877424118519227ULL})return 10;
    }
    std::puts("PASS r634 absent controller only, changed holder with unreadable action, contradictory roles, second empty or replaced");
    std::puts("PASS r587 native selection binds wall and open struggle to a reciprocal stock successor on either seat");
}
