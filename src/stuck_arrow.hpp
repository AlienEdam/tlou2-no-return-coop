#pragma once
#include <cstdint>
#include <optional>

// A bowman's arrow stays in the player and drains health until the player
// pulls it out. A downed player cannot: only look and move stay available.
// Left in, it stops the player from standing up after the revive and takes
// the revived health too. The game's own command removes it while down.
namespace standalone::stuck_arrow {
using Id=std::uint64_t;
inline constexpr Id Again=250;
struct Clear {
    Id next{};
    std::uint64_t removed{},refused{};
    template<class Stuck,class Remove> bool Tick(bool down,Id now,Stuck stuck,Remove remove){
        if(!down){next=0;return false;}
        if(now<next)return false;
        const std::optional<bool> lodged=stuck();
        if(!lodged||!*lodged)return false;
        next=now+Again;
        if(!remove()){++refused;return false;}
        ++removed;return true;
    }
};
}
