#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>
// r36, generated from sidbase (tools/method6/gen_r36.py). The other character's variant of each grab struggle track
// (abby <-> ellie, both directions; zombie halves "--inf-f" too). P1 plays it when animate_ of the sent clip makes no
// request on the other player's character (r34/r35: every "--abby" struggle on P2's character on P1).
namespace nr_enemy::hub {
inline constexpr std::array<std::pair<std::uint64_t,std::uint64_t>,44> GrabAlternates{{
    {0x065f97db6520774fULL,0x6c87c816f76d9887ULL}, // inf-runner-vs-ellie-wall-struggle-ellie-success--ellie -> inf-runner-vs-abby-wall-struggle-success--abby
    {0x09a16720dee0dbdcULL,0x6bf87455d860f7c1ULL}, // ellie-infected-standing-struggle-success--inf-f -> abby-infected-standing-struggle-success--inf-f
    {0x0a0e5198f473f875ULL,0xf9abce2984ee3e80ULL}, // infected-standing-struggle-enter-front-hit--abby -> infected-standing-struggle-enter-front-hit--ellie
    {0x0d2ee10db83d50ccULL,0xf25cf8cfa4838797ULL}, // infected-standing-struggle--abby -> infected-standing-struggle--ellie
    {0x1ece1a247e2d2f19ULL,0xc3e74b43348cff96ULL}, // buddy-m-1hblade-saves-ellie-inf-wall-struggle--inf-f -> buddy-m-1hblade-saves-abby-inf-wall-struggle--inf-f
    {0x213716d7851438c4ULL,0x9332fd3e59ec919dULL}, // inf-runner-vs-abby-wall-struggle-enter--inf-f -> inf-runner-vs-ellie-wall-struggle-enter--inf-f
    {0x29213a95c2bd93acULL,0xd6dbad49bee6bd98ULL}, // inf-runner-vs-abby-wall-struggle-fail--abby -> inf-runner-vs-ellie-wall-struggle-fail--ellie
    {0x2a90c90604308f74ULL,0x7c6eb4c8d96b38a0ULL}, // buddy-m-1hblade-saves-ellie-inf-wall-struggle--ellie -> buddy-m-1hblade-saves-abby-inf-wall-struggle--abby
    {0x34dff5b1550fe07dULL,0xde8349476a6f0ceaULL}, // inf-runner-vs-ellie-wall-struggle-fail--inf-f -> inf-runner-vs-abby-wall-struggle-fail--inf-f
    {0x3a82ac808e06ddb8ULL,0x6c15b91cb5ac4206ULL}, // inf-runner-vs-ellie-wall-struggle-enter--ellie -> inf-runner-vs-abby-wall-struggle-enter--abby
    {0x3a93ca52a47cd030ULL,0x8d22989577262059ULL}, // abby-pullout-inf-struggle--inf -> ellie-pullout-inf-struggle--inf
    {0x3f2fc18a0a9549e4ULL,0xe9cc94cd4db0ec01ULL}, // infected-standing-struggle-enter-back-hit--ellie -> infected-standing-struggle-enter-back-hit--abby
    {0x4249cc863c0aae0dULL,0x6ecdd98f3bc689b9ULL}, // inf-runner-vs-ellie-wall-struggle--ellie -> inf-runner-vs-abby-wall-struggle--abby
    {0x435a2c69eb17ad71ULL,0x803c5a481468cb72ULL}, // buddy-m-1hblade-saves-ellie-inf-open-struggle--inf-f -> buddy-m-1hblade-saves-abby-inf-open-struggle--inf-f
    {0x43676faf32b0459bULL,0xb2108da23f35a9cbULL}, // abby-pullout-inf-struggle--abby -> ellie-pullout-inf-struggle--ellie
    {0x4d2b304cfb8aa3aeULL,0x7ab955865192d841ULL}, // inf-runner-vs-player-low-cover-struggle-success--inf-f -> inf-runner-vs-abby-low-cover-struggle-success--inf-f
    {0x620013184cce11b3ULL,0xbdfeba205e387e12ULL}, // infected-standing-struggle-fail--abby -> infected-standing-struggle-fail--ellie
    {0x6bf87455d860f7c1ULL,0x09a16720dee0dbdcULL}, // abby-infected-standing-struggle-success--inf-f -> ellie-infected-standing-struggle-success--inf-f
    {0x6c15b91cb5ac4206ULL,0x3a82ac808e06ddb8ULL}, // inf-runner-vs-abby-wall-struggle-enter--abby -> inf-runner-vs-ellie-wall-struggle-enter--ellie
    {0x6c87c816f76d9887ULL,0x065f97db6520774fULL}, // inf-runner-vs-abby-wall-struggle-success--abby -> inf-runner-vs-ellie-wall-struggle-ellie-success--ellie
    {0x6ecdd98f3bc689b9ULL,0x4249cc863c0aae0dULL}, // inf-runner-vs-abby-wall-struggle--abby -> inf-runner-vs-ellie-wall-struggle--ellie
    {0x793a06bd254a1d22ULL,0xea9d531568a9a217ULL}, // inf-runner-vs-ellie-wall-struggle-ellie-success--inf-f -> inf-runner-vs-abby-wall-struggle-success--inf-f
    {0x7ab955865192d841ULL,0x4d2b304cfb8aa3aeULL}, // inf-runner-vs-abby-low-cover-struggle-success--inf-f -> inf-runner-vs-player-low-cover-struggle-success--inf-f
    {0x7c6eb4c8d96b38a0ULL,0x2a90c90604308f74ULL}, // buddy-m-1hblade-saves-abby-inf-wall-struggle--abby -> buddy-m-1hblade-saves-ellie-inf-wall-struggle--ellie
    {0x803c5a481468cb72ULL,0x435a2c69eb17ad71ULL}, // buddy-m-1hblade-saves-abby-inf-open-struggle--inf-f -> buddy-m-1hblade-saves-ellie-inf-open-struggle--inf-f
    {0x8d22989577262059ULL,0x3a93ca52a47cd030ULL}, // ellie-pullout-inf-struggle--inf -> abby-pullout-inf-struggle--inf
    {0x9332fd3e59ec919dULL,0x213716d7851438c4ULL}, // inf-runner-vs-ellie-wall-struggle-enter--inf-f -> inf-runner-vs-abby-wall-struggle-enter--inf-f
    {0xa9386f1d808e03b5ULL,0xac2a1d0ef1ae7969ULL}, // ellie-infected-standing-struggle-success--ellie -> abby-infected-standing-struggle-success--abby
    {0xac2a1d0ef1ae7969ULL,0xa9386f1d808e03b5ULL}, // abby-infected-standing-struggle-success--abby -> ellie-infected-standing-struggle-success--ellie
    {0xb2108da23f35a9cbULL,0x43676faf32b0459bULL}, // ellie-pullout-inf-struggle--ellie -> abby-pullout-inf-struggle--abby
    {0xbdfeba205e387e12ULL,0x620013184cce11b3ULL}, // infected-standing-struggle-fail--ellie -> infected-standing-struggle-fail--abby
    {0xc2e8103a8433c9d1ULL,0xcf6f5ba47be104d4ULL}, // inf-runner-vs-abby-wall-struggle--inf-f -> inf-runner-vs-ellie-wall-struggle--inf-f
    {0xc3e74b43348cff96ULL,0x1ece1a247e2d2f19ULL}, // buddy-m-1hblade-saves-abby-inf-wall-struggle--inf-f -> buddy-m-1hblade-saves-ellie-inf-wall-struggle--inf-f
    {0xcf6f5ba47be104d4ULL,0xc2e8103a8433c9d1ULL}, // inf-runner-vs-ellie-wall-struggle--inf-f -> inf-runner-vs-abby-wall-struggle--inf-f
    {0xd6dbad49bee6bd98ULL,0x29213a95c2bd93acULL}, // inf-runner-vs-ellie-wall-struggle-fail--ellie -> inf-runner-vs-abby-wall-struggle-fail--abby
    {0xde705fc86f4fd6e9ULL,0xf79138b5dec92cabULL}, // inf-runner-vs-abby-low-cover-struggle-success--abby -> inf-runner-vs-player-low-cover-struggle-success--ellie
    {0xde8349476a6f0ceaULL,0x34dff5b1550fe07dULL}, // inf-runner-vs-abby-wall-struggle-fail--inf-f -> inf-runner-vs-ellie-wall-struggle-fail--inf-f
    {0xe9cc94cd4db0ec01ULL,0x3f2fc18a0a9549e4ULL}, // infected-standing-struggle-enter-back-hit--abby -> infected-standing-struggle-enter-back-hit--ellie
    {0xea9d531568a9a217ULL,0x793a06bd254a1d22ULL}, // inf-runner-vs-abby-wall-struggle-success--inf-f -> inf-runner-vs-ellie-wall-struggle-ellie-success--inf-f
    {0xf25cf8cfa4838797ULL,0x0d2ee10db83d50ccULL}, // infected-standing-struggle--ellie -> infected-standing-struggle--abby
    {0xf4a0a7c5fb4b5804ULL,0xf7973bc3a1cac68cULL}, // buddy-m-1hblade-saves-abby-inf-open-struggle--abby -> buddy-m-1hblade-saves-ellie-inf-open-struggle--ellie
    {0xf79138b5dec92cabULL,0xde705fc86f4fd6e9ULL}, // inf-runner-vs-player-low-cover-struggle-success--ellie -> inf-runner-vs-abby-low-cover-struggle-success--abby
    {0xf7973bc3a1cac68cULL,0xf4a0a7c5fb4b5804ULL}, // buddy-m-1hblade-saves-ellie-inf-open-struggle--ellie -> buddy-m-1hblade-saves-abby-inf-open-struggle--abby
    {0xf9abce2984ee3e80ULL,0x0a0e5198f473f875ULL}, // infected-standing-struggle-enter-front-hit--ellie -> infected-standing-struggle-enter-front-hit--abby
}};
inline std::uint64_t GrabAlternate(std::uint64_t sid){
    const auto it=std::lower_bound(GrabAlternates.begin(),GrabAlternates.end(),sid,[](const auto& p,std::uint64_t v){return p.first<v;});
    return it!=GrabAlternates.end()&&it->first==sid?it->second:0;}
inline std::uint64_t AltOr(std::uint64_t sid){const auto a=GrabAlternate(sid);return a?a:sid;}
}
