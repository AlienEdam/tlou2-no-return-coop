#pragma once
#include "tests_r163_dodge_counter_inputs.hpp"
namespace r179_tests {
inline void Run(){
    namespace root=standalone::tw_player_dodge_root;
    namespace melee=standalone::r97_melee;
    struct Case {const char* name;std::uint64_t id;const char* player;const char* npc;};
    const Case cases[]{
        {"switchblade-quick-neck-stab-sync",397205379711215632ULL,"ellie-knife-kill-quick-neck-stab--ellie","ellie-knife-kill-quick-neck-stab--npc-f"},
        {"switchblade-charge-stab-sync",1334356947716427669ULL,"ellie-knife-kill-charge-stab--ellie","ellie-knife-kill-charge-stab--npc-f"},
        {"switchblade-low-cover-chest-stab-sync",5265244719330642485ULL,"ellie-knife-low-cover-kill-chest-stab--ellie","ellie-knife-low-cover-kill-chest-stab--npc-f"}
    };
    for(const auto& c:cases){
        alignas(16) std::array<std::uintptr_t,0x140/8> def{};
        std::array<std::uint64_t,5> attacker{},defender{};
        attacker[4]=nr_runner::Sid(c.player);defender[4]=nr_runner::Sid(c.npc);
        def[0]=nr_runner::Sid(c.name);def[1]=nr_runner::Sid("player-switchblade-finishers");def[2]=nr_runner::Sid("unsorted");
        def[0x68/8]=reinterpret_cast<std::uintptr_t>(attacker.data());
        def[0x70/8]=reinterpret_cast<std::uintptr_t>(defender.data());
        const auto address=reinterpret_cast<std::uintptr_t>(def.data());
        Check(def[0]==c.id&&attacker[4]!=defender[4]&&!root::PlayerOnlyDefinition(address)&&!melee::PlayerMeleeName(c.id),
              "archived unsigned lethal actor and defender definitions stay outside the player-only catalogue");
        melee::Move signedMove{};signedMove.name=c.id;signedMove.spawner=1;signedMove.hostId=2;signedMove.guestId=3;signedMove.witnessedPair=true;
        signedMove.performers=melee::NativePair{{c.id,attacker[4],71,0},{c.id,defender[4],82,1}};
        namespace pd=standalone::player_dodge;
        pd::Pair pair{};pair.attackerBody=10;pair.defenderBody=11;
        const auto loaded=[&](auto body,auto clip,auto definition,bool first){
            return definition==address&&body==(first?10u:11u)&&clip==(first?attacker[4]:defender[4]);
        };
        Check(melee::ValidPlayerMelee(signedMove)&&!pd::CheckPairResources(*signedMove.performers,pair,address,address,loaded),
              "both authored tracks resolve on their own actors");
        Check(pd::CheckPairResources(*signedMove.performers,pair,address,address,[&](auto,auto,auto,bool first){return first;})&&
              pd::CheckPairResources(*signedMove.performers,pair,address,0,loaded),"a missing defender clip or definition refuses before stock");
        using namespace dodge_input_tests;
        Fixture f;NativeLease native(f,true);auto host=native.link,guest=host;host.host=true;guest.host=false;
        const Id now=guest.at,scope=f.scope;
        melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
        const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
        const auto verify=[&](auto bytes,auto tag){const auto mac=sign(bytes);return std::equal(tag.begin(),tag.end(),mac.begin(),mac.end());};
        const auto toP2=[&](auto bytes){return tx.Receive(bytes,guest,scope,now,verify);};
        const auto toHost=[&](auto bytes){return rx.Receive(bytes,host,scope,now,verify);};
        melee::Messages legacy(melee::Stream::PlayerDodges);
        legacy.Send<melee::PlayerCatalogue::IncludeDebitFinishers>(host,scope,now,sign,toP2,true);
        Check(!tx.Publish(scope,now,signedMove),"older peer leaves its reliable queue free");
        rx.Send<melee::PlayerCatalogue::IncludeNativePairs>(host,scope,now,sign,toP2,true);
        tx.Send<melee::PlayerCatalogue::IncludeNativePairs>(guest,scope,now,sign,toHost,true);
        Check(tx.SupportsNativePairs(scope)&&rx.SupportsNativePairs(scope),"both endpoints negotiate pair evidence");
        Check(tx.Publish(scope,now,signedMove)!=0,"outside-catalogue authenticated native pair publishes");
        tx.Send(guest,scope,now,sign,toHost);melee::Move delivered{};
        Check(rx.Take(scope,now,delivered)&&delivered.performers==signedMove.performers&&delivered.name==c.id,
              "wire authenticates and preserves the two exact performer rows");
        signedMove.performers->infected.generation=0;
        Check(!melee::ValidPlayerMelee(signedMove),"zero performer generation is refused");
        def[0x70/8]=0;
        Check(root::PlayerOnlyDefinition(address),"single performer control uses the same retail predicate");
    }
    std::puts("PASS r179 native performer pairs negotiate, verify both clips and preserve the lethal debit");
}
}
