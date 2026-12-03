#pragma once
#include "melee_query.hpp"
#include "r15_awareness.hpp"
#include "runner_trace.hpp"

namespace standalone::r21_attack_trace {
using Id=std::uint64_t;
enum : unsigned { Runner=1, Partner=2, Valid=4, CombatKnown=8, InCombat=16 };
struct Sample {
    Id scope{}, subject{}, move{}, attacker{}, defender{};
    unsigned generation{}, flags{};
    bool operator==(const Sample&)const=default;
};
struct Published {
    Sample last{};
    Id at{};
    bool Due(const Sample& next,Id now)const{
        return last!=next||!at||now<at||now-at>=250;
    }
    void Emit(const Sample& next,Id now){
        if(!Due(next,now))return;
        std::array<float,8> fields{};
        for(unsigned i=0;i<4;++i)fields[i]=static_cast<float>((next.defender>>(16*i))&0xffffu);
        fields[4]=static_cast<float>(next.generation&0xffffu);
        fields[5]=static_cast<float>(next.generation>>16);
        if(runner_trace::Push(runner_trace::Kind::HostMeleeState,next.flags,next.subject,next.move,next.attacker,fields)){
            last=next;at=now;
        }
    }
};
// Runs only in practice, on the same admitted host script callback that reads the NPC move.
// Movement samples and these observations use the same monotonic clock on PC1.
inline void Observe(void* context,Id scope,Id run,Id now,const nr_enemy::View& view,const melee_query::Reading& seen){
    if(!runner_trace::Runner(view.key.id))return;
    static Published npcLog{},partnerLog{};
    static Id lastProbe{},previousScope{},previousNpc{};
    static unsigned previousGeneration{},combat{};
    const auto bound=enemies::Resolve(context,view.key);
    if(!bound||bound.id!=view.key.id)return;
    const bool change=previousScope!=scope||previousNpc!=bound.id||previousGeneration!=bound.generation;
    const bool probe=change||!lastProbe||now<lastProbe||now-lastProbe>=180;
    enemies::Game game{context};
    if(probe){
        previousScope=scope;previousNpc=bound.id;previousGeneration=bound.generation;lastProbe=now;
        Id answer{};
        combat=r17_perception::Query(game,r15_awareness::Pins[1],{bound.id},answer)
            ? (CombatKnown|(answer?InCombat:0u)) : 0u;
    }
    npcLog.Emit({scope,bound.id,seen.move,seen.attacker,seen.defender,bound.generation,
                 Runner|combat|(seen.valid?Valid:0u)},now);
    if(!probe||game.Faulted())return;
    namespace mem=native_join::native;
    const auto handle=mem::Seat(1);const auto body=mem::Resolve(handle);
    const auto partner=guest_combat::Identify(body);
    if(!partner.id||partner.id==bound.id||!animation::OwnedEncounterPartner(handle,body,static_cast<unsigned>(run)))return;
    const auto move=melee_query::Read(game,partner.id);
    if(!partner.Matches(body)||mem::Resolve(mem::Seat(1))!=body)return;
    partnerLog.Emit({scope,partner.id,move.move,move.attacker,move.defender,partner.handle.generation,
                     Partner|combat|(move.valid?Valid:0u)},now);
}
}
