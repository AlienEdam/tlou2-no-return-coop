#pragma once
#include <cstdint>

namespace standalone::victim_roots {
struct Lineage {
    std::uint64_t id{UINT64_MAX};std::uint32_t step{},context{};
    bool operator==(const Lineage&)const=default;
    bool Valid()const{return id!=UINT64_MAX;}
};
static_assert(sizeof(Lineage)==16);
inline bool Follows(const Lineage& next,const Lineage& prior){
    return prior.Valid()&&prior.step!=UINT32_MAX&&next.id==prior.id&&next.step==prior.step+1&&next.context==prior.context;
}
struct Action {
    std::uintptr_t instance{};
    std::uint64_t name{};
    Lineage lineage{};
    std::uint32_t generation{};
    bool operator==(const Action&)const=default;
    bool Matches(const Action& actual)const{
        return instance&&instance==actual.instance&&name==actual.name&&(!lineage.Valid()||lineage==actual.lineage);
    }
};
}
