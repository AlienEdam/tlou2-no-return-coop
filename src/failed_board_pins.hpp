#pragma once
#include "tw_player_inputs.hpp"
#include "tw_player_locator.hpp"
namespace standalone::failed_board::retail {
inline constexpr unsigned State=0x1ffc2c0;
inline constexpr unsigned Boolean=0x1ffb9d0;
inline constexpr unsigned Top=0x1b3c3a0;
inline constexpr unsigned Contains=0x1b3c5a0;
inline constexpr unsigned Shown=0x1b3c6a0;
inline constexpr unsigned Show=0x1b3d8a0;
inline constexpr unsigned Focus=0x1b3d720;
inline constexpr unsigned Push=0x1b3cea0;
inline constexpr unsigned ResolveStack=0x1b3ec80;
inline constexpr unsigned PushOrReactivate=0x1e41820;
inline constexpr unsigned CurrentTab=0x2021010;
inline constexpr unsigned TabAt=0x20210d0;
inline constexpr unsigned ShowTab=0x2021600;
inline constexpr unsigned Visible=0x1e8f0c0;
inline constexpr unsigned SetVisible=0x1e8ee80;
inline constexpr unsigned FocusComponent=0x1b3d410;
inline constexpr unsigned Pop=0x1b3c890;
inline constexpr unsigned FirstScoreChild=0x1e8f5e0;
inline constexpr unsigned QuitToMainMenu=0x421940;
inline constexpr unsigned MenuTaskLookup=0x1b73890;
inline constexpr unsigned CommandActive=0xd4c710;
inline constexpr tw_player_inputs::detail::Pin QuitEntry{"quit-to-main-menu",QuitToMainMenu,0x7e,0x2fa841507d1c222eULL};
inline constexpr tw_player_inputs::detail::Pin QuitRegistration{"quit-to-main-menu registration",0x88f00,0x50,0xae1b8b5c4e8d3df9ULL};
inline constexpr std::array MenuReturnPins{
    tw_player_inputs::detail::Pin{"stock menu task lookup",MenuTaskLookup,0xb0,0x3517a8f5b4a6985eULL},
    tw_player_inputs::detail::Pin{"stock menu task active check",0x1be3b80,8,0x2fb6c079085c2616ULL},
    QuitEntry,QuitRegistration,
};
inline bool MenuReturnSupported(std::uintptr_t image){
    return image&&std::all_of(MenuReturnPins.begin(),MenuReturnPins.end(),
        [&](const auto& p){return tw_player_inputs::detail::Matches(image,p);});
}
inline constexpr std::array Pins{
    QuitEntry,QuitRegistration,
    tw_player_inputs::detail::Queries[tw_player_inputs::detail::Command].entry,
    tw_player_inputs::detail::Queries[tw_player_inputs::detail::Command].registration,
    tw_player_inputs::detail::Pin{"menu2-get-current-tab",0x2021010,0xb6,0xb7aacc25aaddd2a3ULL},
    tw_player_inputs::detail::Pin{"menu2-get-current-tab registration",0x25c3b0,0x50,0x8ade3efca51946b0ULL},
    tw_player_inputs::detail::Pin{"menu2-get-tab-at-index",0x20210d0,0xda,0x192745d4785a1c72ULL},
    tw_player_inputs::detail::Pin{"menu2-get-tab-at-index registration",0x25c400,0x50,0x6b7a94962e488068ULL},
    tw_player_inputs::detail::Pin{"menu2-show-tab",0x2021600,0xd1,0x0e940055aafb5eb4ULL},
    tw_player_inputs::detail::Pin{"menu2-show-tab registration",0x25c5e0,0x50,0x6579f733e12cb65aULL},
    tw_player_inputs::detail::Pin{"gui2-widget-visible?",0x1e8f0c0,0xb3,0xb9001bdb90295ad9ULL},
    tw_player_inputs::detail::Pin{"gui2-widget-visible? registration",0x242b40,0x50,0x78a9da960572a3b4ULL},
    tw_player_inputs::detail::Pin{"gui2-set-widget-visible",0x1e8ee80,0xe7,0xc079a5f5e7ee07dbULL},
    tw_player_inputs::detail::Pin{"gui2-set-widget-visible registration",0x242a50,0x50,0x475a6a6ab25b2fe3ULL},
    tw_player_inputs::detail::Pin{"menu2-set-focus-to-component",0x1b3d410,0xe9,0x3d484f258cbf9b6eULL},
    tw_player_inputs::detail::Pin{"menu2-set-focus-to-component registration",0x21d6e0,0x50,0x0d01c669058f22edULL},
    tw_player_inputs::detail::Pin{"menu2-pop-page",0x1b3c890,0xf5,0x61a7749bd6f5d3dcULL},
    tw_player_inputs::detail::Pin{"menu2-pop-page registration",0x21d410,0x50,0x951cfe6e50b3f10eULL},
    tw_player_inputs::detail::Pin{"gui2-get-first-child-widget typed entry",0x1e8f5e0,0x87,0xa5ae4ae0db677447ULL},
    tw_player_inputs::detail::Pin{"gui2-get-first-child-widget registration",0x242ca0,0x30,0xbc341b5d8efb034dULL},
    tw_player_inputs::detail::Pin{"get-script-state",0x1ffc2c0,0x91,0x1817e084b3bd313dULL},
    tw_player_inputs::detail::Pin{"get-script-state registration",0x259780,0x50,0x387f25dd04f1b218ULL},
    tw_player_inputs::detail::Pin{"get-boolean",0x1ffb9d0,0x104,0x897bfb4a1a0852e9ULL},
    tw_player_inputs::detail::Pin{"get-boolean registration",0x2594b0,0x50,0x56e38f13340a32e7ULL},
    tw_player_inputs::detail::Pin{"menu2-get-top-page-in-stack",0x1b3c3a0,0x104,0xd589ef97deb83204ULL},
    tw_player_inputs::detail::Pin{"menu2-get-top-page-in-stack registration",0x21d230,0x50,0x8876a66fb101900fULL},
    tw_player_inputs::detail::Pin{"menu2-is-page-on-stack?",0x1b3c5a0,0xff,0x2f19ec935ac64a38ULL},
    tw_player_inputs::detail::Pin{"menu2-is-page-on-stack? registration",0x21d2d0,0x50,0x4b09b5f998106b51ULL},
    tw_player_inputs::detail::Pin{"menu2-is-page-stack-shown?",0x1b3c6a0,0xf2,0xab34cd5276723760ULL},
    tw_player_inputs::detail::Pin{"menu2-is-page-stack-shown? registration",0x21d320,0x50,0xce16135b9204009dULL},
    tw_player_inputs::detail::Pin{"menu2-show-page-stack",0x1b3d8a0,0xd5,0xde39ba78f7aebde3ULL},
    tw_player_inputs::detail::Pin{"menu2-show-page-stack registration",0x21d7d0,0x50,0xb47fa084d391ee32ULL},
    tw_player_inputs::detail::Pin{"menu2-set-focus-to-page-stack",0x1b3d720,0x180,0x2d3935eeebf7552aULL},
    tw_player_inputs::detail::Pin{"menu2-set-focus-to-page-stack registration",0x21d730,0x50,0x39f7616fefcd4629ULL},
    tw_player_inputs::detail::Pin{"menu2-push-page",0x1b3cea0,0x119,0x8d3646d74a0f6d01ULL},
    tw_player_inputs::detail::Pin{"menu2-push-page registration",0x21d500,0x50,0xc757c5c192a44c2dULL},
    tw_player_inputs::detail::Pin{"ResolveStack",0x1b3ec80,0x84,0x300b6e898b88924eULL},
    tw_player_inputs::detail::Pin{"PushOrReactivate",0x1e41820,0x379,0x65a46dfc1afdd89bULL},
    tw_player_inputs::detail::Pin{"raw first child",0x1340b10,0x1d,0x5e92ae13f8838391ULL},
    tw_player_inputs::detail::Pin{"raw next child",0x1340b50,0x1d,0xf43da1172285ce69ULL},
    tw_player_inputs::detail::Pin{"script tutorial receiver send",0x16528f0,0xc1,0x775fa70e4e3418f4ULL},
    tw_player_inputs::detail::Pin{"widget locator",0x1e8f190,0x36,0x425d90118e585ffbULL},
};
inline bool Verify(std::uintptr_t image){
    if(!image||!std::all_of(Pins.begin(),Pins.end(),[&](const auto& p){return tw_player_inputs::detail::Matches(image,p);}))return false;
    return tw_player_locator::MatchImagePointers(image,[&](auto pointers){
        std::uintptr_t entry{};return native_join::native::Read(image+0x380b180,entry)&&entry==pointers+FirstScoreChild;
    });
}
}
