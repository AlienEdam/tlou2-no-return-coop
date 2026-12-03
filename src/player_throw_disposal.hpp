#pragma once
#include "player_throw_impact.hpp"
#include "world-sync/native-enemy-candidate-v15/native.hpp"

namespace standalone::player_throw_disposal {
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using Pin=tw_player_inputs::detail::Pin;
namespace ident=r15_audio::identity;
inline constexpr Pin KillSymbol{"stock kill-entity script symbol",0x153510,0x30,0xfc4ef675ed2b1fabULL};
inline constexpr Pin KillBinding{"stock kill-entity binding initializer",0x1534f0,0x13,0x5e8bf817df47ff34ULL};
inline constexpr Pin Kill{"stock kill-entity wrapper",0xd4ef60,0x21,0x782a4d8d92cd1ca5ULL};
inline constexpr Pin KillBody{"retire exactly the resolved process",0xd4efc0,0x16c,0x25def521c2c87593ULL};
inline thread_local void* gameFrame{};
struct Frame {
    void* previous{};
    explicit Frame(void* ctx):previous(gameFrame){gameFrame=ctx;}
    ~Frame(){gameFrame=previous;}
    Frame(const Frame&)=delete;Frame& operator=(const Frame&)=delete;
};
inline bool Verify(Ptr base){
    for(const auto& pin:{KillSymbol,KillBinding,Kill,KillBody})
        if(!tw_player_inputs::detail::Matches(base,pin))return false;
    return true;
}
inline bool Retire(Ptr base,ident::Body identity){
    const auto ptr=ident::Resolve(identity);
    Id id{},out[2]{};
    if(!gameFrame||!base||!ptr||!ident::Read(ptr+0xc0,id)||!id||ident::BodyOf(ptr)!=identity)return false;
    return nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(base+Kill.rva),out,1,&id,gameFrame)&&out[0]==1;
}
}
