#pragma once
#include <array>
#include <cstdint>

// A partner's bullet that lands on a dog ends the dog's hold on this PC's
// player. The victim's PC runs the hold, so the release is decided there.
namespace standalone::dog_release {
using Id=std::uint64_t;
inline constexpr Id Life=250;
template<class Actor> struct Shot {Id scope{},at{};Actor dog{};};
enum class Look {Unreadable,Free,Other,Holding};
enum class Next {Wait,Drop,Release};
// A shot frees only a hold that is running when it lands. An unreadable
// controller may be read again briefly. Anything else spends the shot.
constexpr Next Decide(Look look,bool standing,Id age){
    if(age>Life)return Next::Drop;
    if(look==Look::Unreadable)return Next::Wait;
    return look==Look::Holding&&standing?Next::Release:Next::Drop;
}
template<class Actor> class Queue {
    std::array<Shot<Actor>,4> shots_{}; // Script thread only.
    unsigned next_{};
public:
    std::uint64_t noted{},released{},refused{};
    void Note(Id scope,Id at,const Actor& dog){
        if(!scope||!at)return;
        ++noted;
        for(auto& s:shots_)if(s.at&&s.scope==scope&&s.dog==dog){s.at=at;return;}
        shots_[next_++%shots_.size()]={scope,at,dog};
    }
    template<class Inspect,class Standing,class Abort>
    void Service(Id scope,Id now,Inspect inspect,Standing standing,Abort abort){
        for(auto& s:shots_){
            if(!s.at)continue;
            const auto age=now>=s.at?now-s.at:0;
            const auto next=s.scope!=scope?Next::Drop:Decide(age>Life?Look::Free:inspect(s.dog),standing(),age);
            if(next==Next::Wait)continue;
            if(next==Next::Release){if(abort(s.dog))++released;else ++refused;}
            s={};
        }
    }
};
}
