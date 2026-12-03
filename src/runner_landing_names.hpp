#pragma once
#include <array>
#include <cstdint>

namespace standalone::runner_swing {
// Each retail standing runner strike references its own follow-through in its event list.
struct Landing { std::uint64_t strike, follow; };
inline constexpr std::array<Landing,12> Landings{{
    {0x48726a7cd24c41cbULL,0xab0dbe977b723c5cULL}, // npc-infected-runner-lt-foot-3m-horiz-swing-a
    {0xd6c1766b77db7d59ULL,0x16ed111bb537a0c1ULL}, // npc-infected-runner-lt-foot-horiz-combo-swing
    {0x5771dde51b8a3c62ULL,0x2fb0340edaf024f1ULL}, // npc-infected-runner-lt-foot-3m-upward-swing-a
    {0x97fce4b9e79e3266ULL,0xd9d5506048225b06ULL}, // npc-infected-runner-lt-foot-upward-combo-swing
    {0x69544574eecbac3fULL,0xed8198b8875fed4cULL}, // npc-infected-runner-lt-foot-3m-downward-swing-a
    {0x865c895c41dc6dd7ULL,0xf958b7032c5008cfULL}, // npc-infected-runner-lt-foot-downward-combo-swing
    {0xdfa2ba6576015fd1ULL,0x89eda898c566a4e2ULL}, // npc-infected-runner-rt-foot-3m-horiz-swing-a
    {0x7cd5306369fc0f4fULL,0xbfdf9d903b714d37ULL}, // npc-infected-runner-rt-foot-horiz-combo-swing
    {0xb95b3c9ad7f94698ULL,0x1f3a601e8cd977e7ULL}, // npc-infected-runner-rt-foot-3m-upward-swing-a
    {0x8bb7f6044577ad54ULL,0xb668af467acc419cULL}, // npc-infected-runner-rt-foot-upward-combo-swing
    {0x48ebb3dfdceac2d1ULL,0x2efe097dad457406ULL}, // npc-infected-runner-rt-foot-3m-downward-swing-a
    {0x7c97d21b6518ec29ULL,0x49084754014d16f1ULL}, // npc-infected-runner-rt-foot-downward-combo-swing
}};

// Standing player hit reactions in the retail melee table, sorted by action ID.
// The physical player supplies the actual selection for this strike.
inline constexpr std::array<std::uint64_t,58> StandingFlinches{{
    0x0a0391994e3ab4b0ULL, // ellie-1h-hr-back-center-b
    0x0a0394994e3ab9c9ULL, // ellie-1h-hr-back-center-a
    0x0c5858374226f592ULL, // ellie-1h-hr-back-right-shoulder-from-left-a
    0x263f5d3ecb5a4c21ULL, // ellie-1h-hr-left-horizontal-d
    0x263f5e3ecb5a4dd4ULL, // ellie-1h-hr-left-horizontal-c
    0x263f5f3ecb5a4f87ULL, // ellie-1h-hr-left-horizontal-b
    0x263f603ecb5a513aULL, // ellie-1h-hr-left-horizontal-a
    0x4474dc5aa5fcdeeeULL, // ellie-1h-hr-hip-front-left-from-left-a
    0x44ee49facdf3b14bULL, // ellie-1h-hr-hip-back-left-from-right-a
    0x44ee4afacdf3b2feULL, // ellie-1h-hr-hip-back-left-from-right-b
    0x44ee4bfacdf3b4b1ULL, // ellie-1h-hr-hip-back-left-from-right-c
    0x44ee4cfacdf3b664ULL, // ellie-1h-hr-hip-back-left-from-right-d
    0x45ab7961a6229c20ULL, // ellie-1h-hr-chest-front-horizontal-a
    0x47e08b270836a27bULL, // ellie-1h-hr-right-horizontal-a
    0x52097691f2113fe8ULL, // ellie-1h-hr-left-upward-b
    0x52097991f2114501ULL, // ellie-1h-hr-left-upward-a
    0x592206b2b6e60f68ULL, // ellie-1h-hr-chest-front-downward-c
    0x592207b2b6e6111bULL, // ellie-1h-hr-chest-front-downward-b
    0x592208b2b6e612ceULL, // ellie-1h-hr-chest-front-downward-a
    0x5970d801dac709a0ULL, // ellie-1h-hr-right-upward-a
    0x61c92f11190ff7a7ULL, // ellie-1h-hr-chest-back-upward-a
    0x6701f6f5e9cc2b56ULL, // ellie-1h-hr-head-left-a
    0x74952431e165ba8bULL, // ellie-1h-hr-back-left-shoulder-from-left-a
    0x77558dea69823e64ULL, // ellie-2h-hr-back-center-a
    0x775590ea6982437dULL, // ellie-2h-hr-back-center-b
    0x790d681697bc2804ULL, // ellie-1h-hr-head-back-center-c
    0x790d691697bc29b7ULL, // ellie-1h-hr-head-back-center-b
    0x790d6a1697bc2b6aULL, // ellie-1h-hr-head-back-center-a
    0x8240a43efac823efULL, // ellie-1h-hr-hip-back-left-from-left-b
    0x8240a53efac825a2ULL, // ellie-1h-hr-hip-back-left-from-left-a
    0x8a613f9179b856d8ULL, // ellie-1h-hr-hip-front-right-from-left-b
    0x8a61409179b8588bULL, // ellie-1h-hr-hip-front-right-from-left-c
    0x8a61429179b85bf1ULL, // ellie-1h-hr-hip-front-right-from-left-a
    0x9214a7b25ba05f8eULL, // ellie-1h-hr-rt-ft-chest-front-horizontal-a
    0xa1ed02547d5328a7ULL, // ellie-1h-hr-head-right-a
    0xa1ed03547d532a5aULL, // ellie-1h-hr-head-right-b
    0xa419336ce991c1caULL, // ellie-1h-hr-hip-back-right-from-right-a
    0xa8cb9fc3f20f9e48ULL, // ellie-1h-hr-left-downward-a
    0xae8998c235d2da8bULL, // ellie-1h-hr-chest-front-upward-a
    0xb41ce87079bea594ULL, // ellie-1h-hr-right-shoulder-from-left-a
    0xb41ceb7079beaaadULL, // ellie-1h-hr-right-shoulder-from-left-b
    0xb865fdc9f29e4c53ULL, // ellie-1h-hr-back-center-upward-a
    0xd3fd43e4db39f9dfULL, // ellie-1h-hr-hip-front-left-from-right-a
    0xd3fd44e4db39fb92ULL, // ellie-1h-hr-hip-front-left-from-right-b
    0xdf33447e748bb603ULL, // ellie-1h-hr-hip-front-right-from-right-b
    0xdf33457e748bb7b6ULL, // ellie-1h-hr-hip-front-right-from-right-a
    0xdfff4711eeb146cdULL, // ellie-1h-hr-hip-back-right-from-left-a
    0xe4746dd6079aee4cULL, // ellie-1h-hr-right-shoulder-from-right-b
    0xe47470d6079af365ULL, // ellie-1h-hr-right-shoulder-from-right-a
    0xe7752b3d9e1606a8ULL, // ellie-1h-hr-back-left-shoulder-from-right-a
    0xe7752d3d9e160a0eULL, // ellie-1h-hr-back-left-shoulder-from-right-c
    0xe7752e3d9e160bc1ULL, // ellie-1h-hr-back-left-shoulder-from-right-b
    0xe8ddcebbf416217bULL, // ellie-1h-hr-back-right-shoulder-from-right-a
    0xe8ddcfbbf416232eULL, // ellie-1h-hr-back-right-shoulder-from-right-b
    0xff2274e817fa17a0ULL, // ellie-1h-hr-head-front-c
    0xff2275e817fa1953ULL, // ellie-1h-hr-head-front-b
    0xff2276e817fa1b06ULL, // ellie-1h-hr-head-front-a
    0xff227be817fa2385ULL, // ellie-1h-hr-head-front-d
}};
}
