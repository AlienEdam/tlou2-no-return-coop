#pragma once
#include "session_evidence.hpp"
namespace standalone::injuries {
using evidence::Id;
struct Source {
    const char* route{"unattributed"};
    Id hit{},hostId{},guestId{},spawner{},ordinal{},caller{};
    float amount{};
};
inline thread_local Source source;
struct Damage {
    Source prior{source};
    explicit Damage(Source current){source=current;}
    ~Damage(){source=prior;}
};
struct Row {
    Id at{},scope{},binding{},episode{},player{},enemy{},victimMove{},attackMove{},category{};
    Id victimSlot{},enemySlot{},victimGeneration{},enemyGeneration{};
    Id selectedAt{},stockMove{},victimDraw{},enemyDraw{},victimClip{},enemyClip{};
    unsigned victimActionGeneration{},enemyActionGeneration{},victimStep{},enemyStep{};
    Source damage{};
    const char* gate{"accepted"};bool refused{};
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"scope\":"<<scope<<",\"binding\":"<<binding<<",\"episode\":"<<episode
         <<",\"source\":\""<<damage.route<<"\",\"hit\":"<<damage.hit<<",\"hostAttacker\":"<<damage.hostId
         <<",\"guestAttacker\":"<<damage.guestId<<",\"spawner\":"<<damage.spawner<<",\"occurrence\":"<<damage.ordinal
         <<",\"caller\":"<<damage.caller<<",\"amount\":"<<damage.amount<<",\"decision\":\""<<gate
         <<"\",\"victim\":"<<player<<",\"attacker\":"<<enemy<<",\"victimMove\":"<<victimMove
         <<",\"attackerMove\":"<<attackMove<<",\"category\":"<<category<<",\"victimClip\":"<<victimClip
         <<",\"attackerClip\":"<<enemyClip<<",\"firstStockSample\":"<<selectedAt<<",\"stockMove\":"<<stockMove
         <<",\"victimDraw\":"<<victimDraw<<",\"attackerDraw\":"<<enemyDraw<<'}';
    }
};
inline evidence::History<Row,32> journal;
inline thread_local Row* pending{};
inline std::atomic<Id> until{},enemySlot{};
struct Decision {
    Row r{};Row* previous{pending};
    Decision(Id now,Id scope,Id binding,Id episode,Id player,Id slot,Id generation){
        r.at=now;r.scope=scope;r.binding=binding;r.episode=episode;r.player=player;
        r.victimSlot=slot;r.victimGeneration=generation;r.damage=source;pending=&r;
    }
    ~Decision(){
        pending=previous;journal.Add(r);enemySlot=r.enemySlot;until=r.at+3000;
    }
};
inline bool Check(bool ok,const char* reason){
    if(!ok&&pending&&!pending->refused){pending->gate=reason;pending->refused=true;}
    return ok;
}
inline void Sample(Id now,Id scope,Id slot,Id generation,bool draw,Id move=0){
    if(!slot||now>until.load(std::memory_order_relaxed))return;
    journal.Edit([&]{
        if(!journal.count)return;
        auto& r=journal.rows[(journal.count-1)%journal.rows.size()];
        if(now<r.at||now-r.at>3000||scope!=r.scope)return;
        if(slot==r.victimSlot&&generation==r.victimGeneration){
            if(draw&&!r.victimDraw)r.victimDraw=now;
            if(!draw&&!r.selectedAt&&move){r.selectedAt=now;r.stockMove=move;}
        }else if(draw&&slot==r.enemySlot&&generation==r.enemyGeneration&&!r.enemyDraw)r.enemyDraw=now;
    });
}
}
