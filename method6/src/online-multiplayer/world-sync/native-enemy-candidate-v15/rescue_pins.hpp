#pragma once
namespace nr_rescue {
inline constexpr std::uintptr_t AnimationDurationRva=0x187b610,StopAnimationRva=0x1880000;
inline constexpr std::array<std::uint64_t,24> GrabFinishers{{
    0x011e350830e0cc7eULL, // npc-infected-wall-standing-struggle-finisher
    0x0190f8f413d64e89ULL, // npc-infected-standing-struggle-finisher
    0x0b5a2ea7a5d517e4ULL, // rogue-npc-fists-low-cover-standing-struggle-finisher
    0x0eb727221a7dd057ULL, // rogue-npc-prone-struggle-finisher
    0x26527b326ab8fb4cULL, // npc-prone-struggle-finisher
    0x318eac5728d3be75ULL, // npc-fists-low-cover-standing-struggle-finisher
    0x3add6004670d3292ULL, // npc-infected-low-cover-standing-struggle-finisher
    0x3d2da3d8cd63749bULL, // rogue-npc-fists-standing-struggle-finisher
    0x3e20a57e411c466eULL, // npc-fists-standing-struggle-finisher
    0x41367c71dd503200ULL, // rogue-npc-fists-wall-standing-struggle-finisher
    0x4a1d75023517710cULL, // npc-open-fw-eh-armor-counter-fistgrab-finisher
    0x4b6a48fa938af58bULL, // rogue-npc-infected-shambler-standing-struggle-finisher
    0x50581ab6eb55d95fULL, // npc-fists-wall-standing-struggle-finisher
    0x5b513082f67af70bULL, // npc-infected-crawler-front-struggle-finisher
    0x702f871bcaf9dfc6ULL, // rogue-npc-infected-standing-struggle-finisher
    0x73b748c7fe82da0eULL, // npc-1h-blunt-low-cover-struggle-finisher
    0x7b3f1cc67df47aa5ULL, // npc-infected-crawler-back-struggle-finisher
    0x7c3065814a5b9f00ULL, // npc-1h-blunt-standing-struggle-finisher
    0x7dbb05fe5eb93b11ULL, // npc-1h-blunt-wall-standing-struggle-finisher
    0xadd25aa83d19b4c3ULL, // rogue-npc-1h-blunt-standing-struggle-finisher
    0xccf0c1f068ec4d53ULL, // rogue-npc-1h-blunt-low-cover-struggle-finisher
    0xdc091b01f52d8ee6ULL, // npc-infected-shambler-standing-struggle-finisher
    0xdf696b18235bed08ULL, // rogue-npc-1h-blunt-wall-standing-struggle-finisher
    0xe8272c0a63390e02ULL, // rogue-npc-infected-crawler-front-struggle-finisher
}};
struct Pin {bool base;unsigned rva;std::uint64_t hash;};
inline constexpr Pin RescuePins[]{
    {true,0x1a0c50,0xdef78a3536103216ULL},
    {true,0x7ecb0,0x9bd9dcc8df200ad9ULL},
    {true,0xcd830,0x3d21d9f0e1d774c3ULL},
    {true,0xcd870,0xca14132d9e5f89b6ULL},
    {true,0x174e40,0x50f5d9c37665e5dfULL},
    {true,0x19f640,0x2ea66b15ce938e9aULL},
    {true,0x1a0ff0,0x2e3d1a0ae03c365aULL},
    {true,0x1a10d0,0xd3f7993dea667f08ULL},
    {true,0x1a8e20,0x3ed975db9402de21ULL},
    {true,0x623c0,0x4de9bfc48d52c303ULL},
    {true,0x1a0f20,0x2e3d1a0ae03c365aULL},
    {false,0x187b610,0xe327a8a9ba6a7603ULL},
    {false,0x1880000,0x3c22594d7d39bd56ULL},
};
}
