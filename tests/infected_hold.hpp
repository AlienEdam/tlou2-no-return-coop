#pragma once
namespace r190_tests {
inline void Run(){
    namespace m=standalone::r97_melee;
    namespace p=standalone::player_dodge;
    m::Move move{};move.name=71;move.performers=m::NativePair{{71,101,32,1},{89,109,28,0}};
    p::Pair bindings{};bindings.attackerBody=10;bindings.defenderBody=20;
    const auto ordered=p::NativeOrder(bindings,p::InfectedFirst(move));
    Check(ordered.attackerBody==20&&ordered.defenderBody==10&&m::ValidPerformers(*move.performers,71),"infected leads the signed action against the partner");
    auto local=*move.performers;
    local.player.generation++;
    Check(p::SameLocalPerformers(*move.performers,local),"local allocations are independently generated");
    std::swap(local.player.role,local.infected.role);
    Check(!p::SameLocalPerformers(*move.performers,local),"reversed local roles cannot confirm a hold");
    local.player.role=local.infected.role;
    Check(!m::ValidPerformers(local,71),"duplicate role denied");
    std::puts("PASS r190 native infected-led pairs preserve signed performer order");
}
}
