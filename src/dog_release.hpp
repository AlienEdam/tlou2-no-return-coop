#pragma once
#include <array>
#include <cstdint>

// A partner's bullet that lands on a dog ends the dog's hold on this PC's
// player. The victim's PC runs the hold, so the release is decided there.
namespace standalone::dog_release {
using Id=std::uint64_t;
inline constexpr Id Life=250;
// One exact paired action. A later grab has another instance or generation.
struct Hold {
    std::uintptr_t instance{};unsigned generation{};
    explicit operator bool()const{return instance!=0;}
    bool operator==(const Hold&)const=default;
};
enum class Look {Unreadable,Free,Other,Holding};
struct Reading {Look look{};Hold hold{};};
enum class Next {Wait,Drop,Release};
// The hold must be the one that was running when the shot landed. An unreadable
// controller may be read again briefly. Anything else spends the shot.
constexpr Next Decide(const Reading& now,const Hold& shot,bool standing,Id age){
    if(age>Life)return Next::Drop;
    if(now.look==Look::Unreadable)return Next::Wait;
    return now.look==Look::Holding&&now.hold==shot&&standing?Next::Release:Next::Drop;
}
template<class Actor> class Queue {
    struct Shot {Id scope{},at{};Actor dog{};Hold hold{};};
    std::array<Shot,4> shots_{}; // Script thread only.
    unsigned next_{};
public:
    std::uint64_t noted{},released{},refused{};
    void Note(Id scope,Id at,const Actor& dog,const Reading& seen){
        if(!scope||!at||seen.look!=Look::Holding||!seen.hold)return;
        for(auto& s:shots_)if(s.at&&s.scope==scope&&s.dog==dog&&s.hold==seen.hold){s.at=at;return;}
        ++noted;
        shots_[next_++%shots_.size()]={scope,at,dog,seen.hold};
    }
    template<class Inspect,class Standing,class Abort>
    void Service(Id scope,Id now,Inspect inspect,Standing standing,Abort abort){
        for(auto& s:shots_){
            if(!s.at)continue;
            const auto age=now>=s.at?now-s.at:0;
            const auto next=s.scope!=scope||age>Life?Next::Drop:Decide(inspect(s.dog),s.hold,standing(),age);
            if(next==Next::Wait)continue;
            if(next==Next::Release){if(abort(s.dog))++released;else ++refused;}
            s={};
        }
    }
};
}
