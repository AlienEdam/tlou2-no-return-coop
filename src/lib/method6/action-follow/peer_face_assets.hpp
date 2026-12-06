#pragma once
#include <array>
#include <string_view>

namespace nr {
struct PeerFaceBank { std::string_view character; const char* package; };
inline constexpr std::array PeerFaceBanks{
    PeerFaceBank{"abby","anim-abby-player-facial"}, PeerFaceBank{"dina","anim-dina-facial"},
    PeerFaceBank{"ellie","anim-ellie-player-facial"}, PeerFaceBank{"ellie","anim-ellie-facial-idles"},
    PeerFaceBank{"jesse","anim-jesse-facial"}, PeerFaceBank{"joel","anim-joel-facial"},
    PeerFaceBank{"lev","anim-lev-facial"}, PeerFaceBank{"manny","anim-manny-facial"},
    PeerFaceBank{"mel","anim-mel-facial"}, PeerFaceBank{"tommy","anim-tommy-facial"},
    PeerFaceBank{"yara","anim-yara-facial"}
};
inline bool PeerFacePackage(std::string_view name){
    for(const auto& bank:PeerFaceBanks)if(name==bank.package)return true;
    return false;
}
}
