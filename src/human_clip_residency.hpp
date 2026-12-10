#pragma once
#include "retail_pins.hpp"
#include <atomic>
#include <string_view>

namespace standalone::human_clip {
using Id=std::uint64_t;
enum class Residency {Unknown,Absent,Resident};
inline std::atomic<Id> managerAddress{};
inline void Configure(Id image){
    for(const auto& pin:retail::human_clip::Pins)if(!pin_match::Matches(image,pin)){managerAddress=0;return;}
    managerAddress=image+retail::human_clip::Manager;
}
constexpr Id BankKey(std::string_view name){
    Id h=0xcbf29ce484222325ULL;
    for(unsigned char c:name)h=(h^c)*0x100000001b3ULL;
    return h;
}
// Read only the two maps that can produce the stock ready result. Its definition
// fallback never returns ready. Reads that race, fault or exceed the walk budget stay unknown.
struct BankRead {
    Id manager{},record{},asset{};
    std::array<Id,2> buckets{},head{},sentinel{};
    std::array<unsigned,2> count{};
    unsigned state{};Residency result{};
    bool operator==(const BankRead&)const=default;
};
template<class Read> BankRead ReadBank(Id managerPtr,Id key,Read read){
    BankRead b{};
    if(!managerPtr||!key||!read(managerPtr,b.manager)||b.manager<0x10000)return {};
    for(unsigned i=0;i<2;++i){
        const auto offset=i?0x110u:0x78u;
        if(!read(b.manager+offset,b.buckets[i])||b.buckets[i]<0x10000||
           !read(b.manager+offset+0x90,b.count[i])||!b.count[i]||b.count[i]>=0x1000000)return {};
        const auto bucket=static_cast<unsigned>(key)%b.count[i];
        if(!read(b.buckets[i]+8ull*bucket,b.head[i])||!read(b.buckets[i]+8ull*b.count[i],b.sentinel[i]))return {};
        auto node=b.head[i];unsigned steps{};
        while(node&&node!=b.sentinel[i]){
            Id found{};
            if(++steps>32||node<0x10000||!read(node+0x10,found))return {};
            if(found==key){
                if(!read(node+0x18,b.asset))return {};
                if(b.asset){
                    if(!read(b.asset+0x40,b.state))return {};
                    b.record=node;
                    b.result=b.state==11||b.state==12?Residency::Resident:Residency::Absent;
                    return b;
                }
                break;
            }
            if(!read(node,node))return {};
        }
    }
    b.result=Residency::Absent;return b;
}
template<class Read> Residency ResidentAtMiss(Id managerPtr,Id key,Read read){
    const auto a=ReadBank(managerPtr,key,read);
    return a.result!=Residency::Unknown&&a==ReadBank(managerPtr,key,read)?a.result:Residency::Unknown;
}
}
