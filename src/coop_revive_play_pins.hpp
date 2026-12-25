#pragma once
#include "tw_player_inputs.hpp"
namespace standalone::coop_revive_play::retail {
using Pin=tw_player_inputs::detail::Pin;
using Binding=tw_player_inputs::detail::Binding;
enum Native {Commands,Prone,Crouch,Stand,ArrowStuck,RemoveArrows,Count};
inline constexpr std::array<Binding,Count> Natives{{
{{"joypad-disable-all-commands-except",0xd4cdd0,0x3e,0xaac0d69f4c843075ULL},{"joypad-disable-all-commands-except registration",0x152cd0,0x50,0xd352ca3287847521ULL}},
{{"player-force-prone",0xc9def0,0x50,0x6d655ff6a92e90c2ULL},{"player-force-prone registration",0x13bf40,0x50,0x3a5781f656f1e871ULL}},
{{"player-force-crouch",0xc9cc70,0x3a,0xbcde1acecdf01848ULL},{"player-force-crouch registration",0x13b720,0x50,0xc14c04b8854cd1dbULL}},
{{"player-force-stand",0xc9e130,0x33,0xad54a5e06ce46176ULL},{"player-force-stand registration",0x13c080,0x50,0x668a5cba3ff2fdd1ULL}},
{{"player-is-arrow-stuck?",0x41f4f0,0x44,0x2ad756e017018cb8ULL},{"player-is-arrow-stuck? registration",0x883c0,0x50,0x42f284b7109071c0ULL}},
{{"kill-all-arrows-stuck-in-player",0x11480e0,0x2e,0x461b5e5725bed64fULL},{"kill-all-arrows-stuck-in-player registration",0x19e4b0,0x50,0x3078f678ef4fff72ULL}},
}};
enum Hud {Request,GetIcon,SetText,SetRing,RefreshIcon,HudCount};
inline constexpr std::array<Pin,HudCount> Widgets{{
{"Request",0xf1f290,0x3f,0x886105e31cf060d1ULL},
{"GetIcon",0xf7c870,0x6a,0xa663b5a1ef916202ULL},
{"SetText",0x201a720,0xad,0xb403568f32429fdaULL},
{"SetRing",0x205ba10,0x94,0x11fa4ae03e54d196ULL},
{"RefreshIcon",0xf58c10,0x2420,0xee4543ae6fd4edbdULL},
}};
}
