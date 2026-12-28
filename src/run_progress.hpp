// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <span>

// r829: rejoin needs to know what a saved run holds after its player left or
// crashed. The run script reports its own saved values. Nothing is changed.
namespace standalone::run_progress {
using Id=std::uint64_t;
enum class At : unsigned {Loaded,Respite,Won,Count};
// What this player carries: every item the game lists, and how many. A count of
// -1 means it was not read, which is different from an empty bag.
struct Gear {
    static constexpr int Most=128;
    int count{-1};bool cut{};
    std::array<Id,Most> item{};std::array<int,Most> amount{};
};
template<class Count,class At,class Amount> Gear ReadGear(Count count,At at,Amount amount){
    Gear g{};int n{};
    if(!count(n)||n<0||n>4096)return g;
    g.cut=n>Gear::Most;const int most=g.cut?Gear::Most:n;
    for(int i=0;i<most;++i)if(!at(i,g.item[i])||!amount(g.item[i],g.amount[i]))return {};
    g.count=most;return g;
}
struct Row {
    Id tick{},look{},attempt{},depth{},completed{},index{};
    std::uint32_t seed{},mode{};std::int32_t character{};
    At at{};unsigned role{},scene{};bool resumed{},paired{};
    Gear gear{};
};
// command, place, encounter-depth, completed-encounters, encounter-index, resumed
inline bool Parse(std::span<const Id> a,Row& row){
    if(a.size()!=6||a[1]>=Id(At::Count))return false;
    row.at=At(a[1]);row.depth=a[2];row.completed=a[3];row.index=a[4];row.resumed=(a[5]&0xff)!=0;
    return true;
}
struct Journal {
    static constexpr unsigned Limit=64;
    std::mutex lock;std::array<Row,Limit> rows{};Id count{},refused{};
    void Add(const Row& row){std::lock_guard g(lock);rows[count++%Limit]=row;}
    void Refuse(){std::lock_guard g(lock);++refused;}
    void Json(std::ostream& out){
        static constexpr const char* names[]{"loaded","respite","won"};
        std::lock_guard g(lock);
        out<<"{\"count\":"<<count<<",\"refused\":"<<refused<<",\"rows\":[";
        for(Id i=count>Limit?count-Limit:0,n=0;i<count;++i,++n){
            const auto& r=rows[i%Limit];
            out<<(n?",":"")<<"{\"tick\":"<<r.tick<<",\"at\":\""<<names[unsigned(r.at)]<<"\",\"depth\":"<<r.depth
               <<",\"completed\":"<<r.completed<<",\"index\":"<<r.index<<",\"resumed\":"<<(r.resumed?"true":"false")
               <<",\"seed\":"<<r.seed<<",\"mode\":"<<r.mode<<",\"character\":"<<r.character<<",\"look\":\""<<r.look
               <<"\",\"role\":"<<r.role<<",\"scene\":"<<r.scene<<",\"attempt\":"<<r.attempt
               <<",\"paired\":"<<(r.paired?"true":"false")<<",\"itemCount\":"<<r.gear.count<<",\"itemsCut\":"<<(r.gear.cut?"true":"false")<<",\"items\":[";
            for(int k=0;k<r.gear.count;++k)out<<(k?",":"")<<"[\""<<r.gear.item[k]<<"\","<<r.gear.amount[k]<<']';
            out<<"]}";
        }
        out<<"]}";
    }
};
inline Journal journal;
}
