#pragma once
#include "session_evidence.hpp"
#include <array>
#include <cstdint>

// Stock keeps new enemies out of P1's region only. When both players cover
// every region, its retry returns markers beside P2. Choose among the markers
// stock already found safe. With no marker clear of both players, keep stock.
namespace standalone::spawn_distance {
using Id=std::uint64_t;
inline constexpr float Clear=15.f;
inline constexpr unsigned Capacity=64;
inline constexpr Id Reuse=10000;
class Choice {
    struct Marker {Id id{};bool clear{};};
    struct Use {Id scope{},id{},at{};};
    std::array<Marker,Capacity> markers_{};
    std::array<Use,Capacity> uses_{};
    unsigned count_{},next_{};
    evidence::Point p1_{},p2_{};
    Id scope_{};
    void* vm_{};
    bool open_{};
    unsigned Uses(Id id,Id now)const{
        unsigned n{};
        for(const auto& u:uses_)n+=u.scope==scope_&&u.id==id&&now>=u.at&&now-u.at<=Reuse;
        return n;
    }
public:
    bool Begin(void* vm,Id scope,evidence::Point p1,evidence::Point p2){
        count_=0;open_=vm&&scope&&p1.known&&p2.known;
        vm_=vm;scope_=scope;p1_=p1;p2_=p2;
        return open_;
    }
    void Cancel(){open_=false;}
    void Add(void* vm,Id marker,evidence::Point at){
        if(!open_||vm!=vm_||!marker)return;
        if(count_==Capacity){open_=false;return;} // Never choose from half a list.
        markers_[count_++]={marker,at.known&&at.Distance(p1_)>=Clear&&at.Distance(p2_)>=Clear};
    }
    // Zero keeps the stock marker.
    Id Pick(void* vm,Id stock,Id now){
        if(!open_||vm!=vm_)return 0;
        open_=false;
        const Marker* best{};unsigned least{},clear{};bool listed{};
        for(unsigned i=0;i<count_;++i){
            const auto& m=markers_[i];
            listed|=m.id==stock;
            if(!m.clear)continue;
            ++clear;
            const auto n=Uses(m.id,now);
            if(!best||n<least||(n==least&&m.id==stock)){best=&m;least=n;}
        }
        if(!listed||!clear||clear==count_)return 0;
        uses_[next_++%Capacity]={scope_,best->id,now};
        return best->id==stock?0:best->id;
    }
};
inline thread_local Choice pending;
}
