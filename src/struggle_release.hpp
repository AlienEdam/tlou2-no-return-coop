#pragma once
#include <array>
#include <atomic>
#include <cstdint>

// A player mashing out of a grab is still pressing melee when their partner
// kills the enemy. Those last presses must not become a swing.
namespace standalone::struggle_release {
using Id=std::uint64_t;
inline constexpr std::array<Id,6> Struggles{
    0x5338de5a78a316a6ULL, // npc-infected-standing-struggle
    0x76883cbce76ce9dbULL, // npc-infected-wall-standing-struggle
    0x8925be554133dbf7ULL, // npc-infected-low-cover-standing-struggle
    0x68c69550039c704dULL, // npc-infected-crawler-front-standing-struggle
    0x90f3c142ace354a7ULL, // npc-infected-crawler-back-standing-struggle
    0xbb45674a7b532b23ULL  // npc-infected-shambler-standing-struggle
};
constexpr bool Struggle(Id move){for(auto s:Struggles)if(s==move)return true;return false;}
struct Guard {
    static constexpr Id Quiet=600;
    std::atomic<Id> player{},began{},armed{},ignored{};
    void Arm(Id body,Id now){player=body;began=now;++armed;}
    bool Blocks(Id body,Id now)const{
        const auto at=began.load();
        return body&&at&&player.load()==body&&now>=at&&now-at<Quiet;
    }
    void Clear(){player=0;began=0;}
};
inline Guard guard;
}
