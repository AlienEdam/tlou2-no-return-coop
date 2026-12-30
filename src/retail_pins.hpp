#pragma once
#include "pin_match.hpp"
#include <array>
#include <cstdint>
namespace standalone::retail::human_fire {
// Full predicate ranges include their direct call sites, across the split
// unwind entries. Match the callees too before enabling any observation.
inline constexpr std::array Pins{
    pin_match::Pin{"human fire eligibility",0x4e82e0,2292,0x486d4b46afe78fd9ULL},
    pin_match::Pin{"human snapshot refresh",0x2d11b0,14063,0x9ea10d38796d5facULL},
    pin_match::Pin{"human snapshot refresh call",0x4ec1bd,5,0x0b90b8eb030de7dbULL},
    pin_match::Pin{"enemy detail levels",0x4b8ef0,2783,0x4bf74119c478af54ULL},
    pin_match::Pin{"enemy may be hidden",0x4f7d20,706,0x1ffd0ec08228ccb8ULL},
    pin_match::Pin{"enemy may be hidden call",0x4b948f,5,0x63f09e0b0d356bc8ULL},
    pin_match::Pin{"human snapshot cast",0x4ec080,45,0x56f1e1a06ac60c14ULL},
    pin_match::Pin{"world point of a body",0x133db30,274,0xa7fb8a0de78cd044ULL},
    pin_match::Pin{"human cover point choice",0x215ea80,748,0xdad69716cc8bc1f7ULL},
    pin_match::Pin{"human movement response",0x4e8be0,896,0xabbe68ec8cb43335ULL},
    pin_match::Pin{"eligible fire dispatch",0x4e9ee0,75,0x2c0b90a4c170c358ULL},
    pin_match::Pin{"human fire obstruction",0x4e2090,1280,0x23ccab8fdce4e917ULL},
    pin_match::Pin{"human fire target check",0x4db3d0,185,0x09460d5bff7a5c94ULL},
    pin_match::Pin{"human fire threshold",0x5d4910,467,0xef1f9a646fc10fa1ULL},
    pin_match::Pin{"human forced miss",0x4e9b90,551,0x226ea19254fe48e5ULL},
    pin_match::Pin{"human fire facing",0x4e8100,472,0x9092a871934e67ffULL},
    pin_match::Pin{"human fire context player",0xdabea0,135,0x5987fea7657ee89fULL},
    pin_match::Pin{"human fire player test",0x1ce5c80,45,0x5ee72a8df073e2b3ULL},
    pin_match::Pin{"player direction input",0x1d9d190,89,0xa792ec92f52824adULL},
    pin_match::Pin{"player captive predicate",0xea9870,66,0x465393eb74a67ab5ULL},
    pin_match::Pin{"player captive lookup",0xea9e80,256,0xeb033785ee40ffe0ULL},
    pin_match::Pin{"coordinator appraise call",0x694dd5,5,0xa71b1b7082bbf2e6ULL},
    pin_match::Pin{"coordinator candidate passes",0x6d2220,989,0x00852c8db9c7732eULL},
    pin_match::Pin{"appraise contact",0x6cce80,17093,0xee7491110f9f6924ULL},
    pin_match::Pin{"contact admissibility",0x6b9f40,329,0x40d1f76010811433ULL},
    pin_match::Pin{"human current target",0x4894d0,62,0x0229ee4c5291a98aULL},
    pin_match::Pin{"human scripted or selected target",0x489510,190,0x3dfa05e095fd36f0ULL},
    pin_match::Pin{"human selected entity",0x489340,64,0x4ff15cd6d73987e4ULL},
    pin_match::Pin{"selected contact key",0x6c4c50,73,0x9c583b7be947b1abULL},
    pin_match::Pin{"contact key lookup",0x6c8b90,300,0xe93004598d58a123ULL},
    pin_match::Pin{"contact key",0x6b6470,8,0x5ede0705a8614099ULL},
    pin_match::Pin{"contact validity",0x6ba1d0,11,0xb2ca75e7369b3568ULL},
    pin_match::Pin{"contact entity bit",0x6b9cd0,23,0x148316e0acfbebefULL},
    pin_match::Pin{"contact entity record",0x6b6300,8,0xc8113bf8db074cbaULL},
    pin_match::Pin{"contact entity body",0x6bd8f0,54,0xfe6228851f737f9dULL},
    pin_match::Pin{"contact entity handle",0x6bd930,32,0xff854ca2b5106cdaULL},
    pin_match::Pin{"contact sight",0x6b80e0,31,0xb17a57a386a3f8d3ULL},
    pin_match::Pin{"contact forced miss flag",0x6b5550,13,0xe192e2c1643bf7a2ULL},
    pin_match::Pin{"contact last stimulus",0x6b65e0,121,0x67a2170dbe0edde0ULL},
    pin_match::Pin{"contact last seen",0x6b66c0,67,0xf55c9d47fcbceef0ULL},
    pin_match::Pin{"contact last heard",0x6b6540,115,0x669f22d96c92ef02ULL},
    pin_match::Pin{"weapon aimed handle copy",0x4e48d1,79,0x1681470dda87c563ULL}};
}
namespace standalone::retail::paired_kill {
inline constexpr pin_match::Pin DirectEvent{"synchronous actor dispatch",0x1573598,20,0x3f849ae6392c37d7ULL};
inline constexpr pin_match::Pin FinisherDebit{"finisher primary health debit",0x1d4fbb0,65,0x6e5f7965137648f2ULL};
inline constexpr std::array Pins{
    pin_match::Pin{"kill-player",0xc94680,297,0xc3f3a6c528d26b37ULL},
    pin_match::Pin{"kill-player-no-anim",0xc947b0,429,0xb7372fc6f9a6c936ULL},
    pin_match::Pin{"fact-set",0x210b190,594,0x51cc3f9492e2c205ULL},
    pin_match::Pin{"character-set-invincibility",0x2108d70,260,0x45e652e246759913ULL}};
}
namespace standalone::retail {
namespace partner_look {
inline constexpr std::array Pins{
    pin_match::Pin{"player look controller",0xbaf97b,26,0xc5455b586afc83c3ULL},
    pin_match::Pin{"choose point of interest",0xce660a,25,0x6a3693073086b7ULL},
    pin_match::Pin{"player look settings",0xce5e66,32,0x3643fc27dc0d8d1aULL},
    pin_match::Pin{"look selection",0xce6ab7,54,0xf0cef3d15cef27abULL},
    pin_match::Pin{"look object choice",0xce7149,51,0x8a96b67de117c20bULL},
    pin_match::Pin{"look destination",0xce7355,7,0x7359c87b971f66d6ULL},
    pin_match::Pin{"look object handle",0xce73c2,88,0x4ebd57263670625ULL},
    pin_match::Pin{"look object resolution",0x310e08,47,0x4624305c7d91ad46ULL},
    pin_match::Pin{"clear look object",0xce7ea9,75,0xdb6ba9b6841e80f6ULL}};
}
namespace rescue_camera {
inline constexpr pin_match::Pin Target{"force-melee-camera-target",0xe6ede0,0xf1,0xb436d675d77546c2ULL};
inline constexpr pin_match::Pin Registration{"force-melee-camera-target registration",0x166f80,0x50,0xcffaf0e69471b7f6ULL};
}
namespace paired_death {
// The Active and NetClient NPC updates test death immediately before
// dispatching the death action and its follow-up on the same actor.
inline constexpr std::array Checks{
    pin_match::Pin{"NPC Active death decision",0x482869,40,0x11ac0075b6f7fb93ULL},
    pin_match::Pin{"NPC NetClient death decision",0x4db241,40,0x11ac0075b6f7fb93ULL}};
constexpr bool Dispatch(std::uintptr_t caller){
    return caller==Checks[0].rva+12||caller==Checks[1].rva+12;
}
}
namespace partner_floor {
inline constexpr pin_match::Pin SetMode{"partner health SetMode",0x1fed030,57,0xe8f010e6ebe836d2ULL};
inline constexpr pin_match::Pin ResponseKills{"partner health ResponseKills",0xb74fe8,80,0xde93f34defd6c7a4ULL};
inline constexpr pin_match::Pin DieKill{"partner health DieKill",0xb7d9e6,14,0xb37c1140df8d7d16ULL};
inline constexpr pin_match::Pin FallKill{"partner health FallKill",0xb7bf54,14,0xb37c1140df8d7d16ULL};
inline constexpr pin_match::Pin NoAnimKill{"player death without animation",0xb7d561,14,0xb37c1140df8d7d16ULL};
inline constexpr pin_match::Pin PrimaryKillA{"player primary health kill A",0xb7de18,14,0xb37c1140df8d7d16ULL};
inline constexpr pin_match::Pin PrimaryKillB{"player primary health kill B",0xb7dfe4,14,0xb37c1140df8d7d16ULL};
inline constexpr std::array Pins{SetMode,ResponseKills,DieKill,FallKill,
                                 NoAnimKill,PrimaryKillA,PrimaryKillB};
inline constexpr std::array<std::uintptr_t,8> KillReturns{0xb7500a,0xb7501e,0xb75038,DieKill.rva+DieKill.size,
    FallKill.rva+FallKill.size,NoAnimKill.rva+NoAnimKill.size,PrimaryKillA.rva+PrimaryKillA.size,PrimaryKillB.rva+PrimaryKillB.size};
}
namespace extra_bench {
inline constexpr pin_match::Pin WriteTools{"set-symbol",0x1ffd890,0x11a,0xf20a4c94313aa6f4ULL};
inline constexpr pin_match::Pin LightState{"get-boolean",0x1ffb9d0,0x104,0x897bfb4a1a0852e9ULL};
inline constexpr pin_match::Pin LightEvent{"send-event",0x16528f0,0xc1,0x775fa70e4e3418f4ULL};
inline constexpr pin_match::Pin LightCount{"darray-count",0x1bcc680,0xfa,0xc263f9b90367b9fdULL};
inline constexpr pin_match::Pin Spawn{"spawn-object",0xd61020,0x263,0xf75076e1c23dff66ULL};
inline constexpr pin_match::Pin ReadSaved{"get-bound-frame",0x1ffbae0,0x178,0xe10f34ef45d86a7eULL};
inline constexpr pin_match::Pin WriteSaved{"set-bound-frame",0x1ffd150,0x131,0x8fc646c998ce351aULL};
inline constexpr pin_match::Pin ReadSpawner{"get-spawner-locator",0xd48d90,0x1e8,0xa3b3c2612559f879ULL};
inline constexpr pin_match::Pin WriteSpawner{"set-spawner-locator",0xd5e350,0x109,0xf5e11f70005a1810ULL};
inline constexpr pin_match::Pin ReadObject{"get-object-locator",0xd45510,0x189,0xa2321c300357ff3cULL};
inline constexpr pin_match::Pin Tools{"get-symbol",0x1ffc6e0,0x104,0x739a431d1b36a1a6ULL};
inline constexpr pin_match::Pin State{"get-script-state",0x1ffc2c0,0x91,0x1817e084b3bd313dULL};
inline constexpr pin_match::Pin Prompt{"interactable-enabled?",0x1bb4b30,0xa3,0x755e55f82f72cc6ULL};
inline constexpr pin_match::Pin Tag{"tag-symbol",0x1fff470,0xc5,0xf31749bbfb54ea8fULL};
inline constexpr std::array Pins{
    Spawn,ReadSaved,WriteSaved,ReadSpawner,WriteSpawner,ReadObject,Tools,State,Prompt,Tag,
    WriteTools,LightState,LightEvent,LightCount,
    pin_match::Pin{"set-symbol registration",0x259eb0,0x50,0xeed210978cf9c5c8ULL},
    pin_match::Pin{"get-boolean registration",0x2594b0,0x50,0x56e38f13340a32e7ULL},
    pin_match::Pin{"send-event registration",0x1e4090,0x50,0x4a4e3a3cea2058dbULL},
    pin_match::Pin{"darray-count registration",0x224090,0x50,0x57a2de86697dc9abULL},
    pin_match::Pin{"spawn-object registration",0x158590,0x50,0xbd73a83b6e6d5ec7ULL},
    pin_match::Pin{"get-bound-frame registration",0x259500,0x50,0xb1590750ff14d50ULL},
    pin_match::Pin{"set-bound-frame registration",0x259c80,0x50,0xde13949cd467e216ULL},
    pin_match::Pin{"get-spawner-locator registration",0x151570,0x50,0x4875eb6d7de0f07cULL},
    pin_match::Pin{"set-spawner-locator registration",0x157aa0,0x50,0x78ae3832bd0512e6ULL},
    pin_match::Pin{"get-object-locator registration",0x150620,0x50,0xcaa0ca49a504985bULL},
    pin_match::Pin{"get-symbol registration",0x2598c0,0x50,0x3f73fc0852b138baULL},
    pin_match::Pin{"get-script-state registration",0x259780,0x50,0x387f25dd04f1b218ULL},
    pin_match::Pin{"interactable-enabled? registration",0x222980,0x50,0x13aa0f34cd645e70ULL},
    pin_match::Pin{"tag-symbol registration",0x25a680,0x50,0x43bfc49ddeca13dfULL}
};
}
namespace bench {
inline constexpr std::uintptr_t Set=0x9373d98,Get=0x9373d00,Clear=0x9373c58,SpawnBinding=0x3d56410;
inline constexpr pin_match::Pin Spawn{"spawn-weapon-process",0x42a020,543,0x3f009214e976aefbULL};
inline constexpr pin_match::Pin Exists{"entity-exists?",0xd3ee20,0x87,0xc7c48fdebdb13804ULL};
inline constexpr pin_match::Pin Kill{"kill-entity",0xd4ef60,0x21,0x782a4d8d92cd1ca5ULL};
inline constexpr pin_match::Pin Place{"set-object-locator",0xd5b8c0,0xb9,0x08cae5be39476454ULL};
inline constexpr pin_match::Pin Create{"weapon process creation",0x115e780,329,0x6e6af4688770a3c6ULL};
inline constexpr std::array Pins{
    Spawn,Kill,Exists,Place,Create,
    pin_match::Pin{"entity-exists? registration",0x14e3b0,0x35,0x344cd4f5f1c1f123ULL},
    pin_match::Pin{"kill-entity result",0xd4efc0,0x16c,0x25def521c2c87593ULL},
    pin_match::Pin{"spawn-weapon-process registration",0x8b3e0,0x35,0x483fb4033275c0b7ULL},
    pin_match::Pin{"weapon descriptor submission",0x115e610,353,0x193a70d099e65d43ULL},
    pin_match::Pin{"ddict-set binding",0x224d10,0x35,0x04beb5197c2450b6ULL},
    pin_match::Pin{"ddict-get binding",0x224ae0,0x35,0x9682cc4d91876aeaULL},
    pin_match::Pin{"ddict-clear binding",0x224900,0x35,0x68796b0b4f95f4ecULL}
};
}
namespace knowledge {
inline constexpr std::uintptr_t BeforeReserve=0x6c3bfc, Finish=0x6c3d1c, StimulusReturn=0x6c3292, EntityTable=0x2bdca10;
inline constexpr std::array Pins={
    pin_match::Pin{"stimulus refusal and cleanup",0x6c327a,0x28,0xe390e183152f81f5ULL},
    pin_match::Pin{"knowledge frame and existing eviction",0x6c3b30,0xd3,0xa7e7574eb8e89885ULL},
    pin_match::Pin{"knowledge reservation before publication",BeforeReserve,0x47,0x791108ab687f2695ULL},
    pin_match::Pin{"knowledge initialization and frame exit",0x6c3d05,0x41,0x838b4f4c21fa8f02ULL},
    pin_match::Pin{"fixed heap first free reservation",0x1257740,0xc3,0x99bb14bf94920e29ULL},
    pin_match::Pin{"full entity state machine construction",0x6b0dd0,0xa0,0x310d59fea0f5b5adULL},
    pin_match::Pin{"concrete knowledge entity construction",0x6c79f0,0x35,0xbf327611954af620ULL},
    pin_match::Pin{"knowledge initial awareness state",0x6b85ac,0x20,0x1bd12caf9b19e38ULL}};
}
namespace scoreboard {
inline constexpr pin_match::Pin TextCast{"score section TextCast",0x20183d0,48,0x129b3407b9448947ULL};
inline constexpr pin_match::Pin ComponentCast{"score section ComponentCast",0x1ff6540,48,0x14e2da61cdac8a3dULL};
inline constexpr pin_match::Pin HoverBinding{"score section HoverBinding",0x1e8e2dc,22,0x528324c1c8d0c430ULL};
inline constexpr pin_match::Pin ChildNameSearch{"score section ChildNameSearch",0x1e51d30,272,0xaf23ad11fe45e16bULL};
inline constexpr pin_match::Pin CheckedFind{"score section CheckedFind",0x1e51810,48,0x996660b7783be770ULL};
inline constexpr pin_match::Pin DisableFocus{"score section DisableFocus",0x1ff9910,27,0x45d8f6b47c73dbffULL};
// Stock Menu2 text lookup references the primary localization table directly.
inline constexpr std::uintptr_t NameTable=0x36b3070;
inline constexpr pin_match::Pin NameLookup{"score character name table and lookup",0x201891c,32,0x7735298600ecdd81ULL};
inline constexpr std::array SectionPins{DisableFocus,ChildNameSearch,CheckedFind,TextCast,ComponentCast,HoverBinding};
// Optional. The scoreboard can still publish a final with unavailable accuracy.
inline constexpr pin_match::Pin ReadSymbol{"typed script symbol",0x1e1cb50,0x5c,0x504ec55f88b6c0cfULL};
inline constexpr pin_match::Pin ResolveArray{"script darray resolution",0x1bca4a0,0xc9,0xc284b3dbd7ad39ffULL};
inline constexpr std::array AccuracyPins{
    ReadSymbol,ResolveArray,
    pin_match::Pin{"script service",0x1270a80,0x1f,0xc81ea5af8bb0d5e9ULL},
    pin_match::Pin{"script field lookup",0x1e1c9c0,0x69,0xa56f98016778c728ULL},
    pin_match::Pin{"get-symbol parent fallback",0x1ffc767,0x39,0xd72aef11b9a4f8d0ULL},
    pin_match::Pin{"darray count",0x1bcc680,0xfa,0xc263f9b90367b9fdULL},
    pin_match::Pin{"darray at",0x1bcbd80,0x193,0x6c5c5679d130f6e2ULL},
    pin_match::Pin{"darray operand",0x1bcf540,0xcc,0x62ff28eca47afb13ULL},
    pin_match::Pin{"darray storage dispatch",0x1bce5e0,0xd2,0xd56e88ab7f72045eULL},
    pin_match::Pin{"dynamic box read",0x1bce6c0,0x193,0xdbba85ae6b8d547eULL},
    pin_match::Pin{"dynamic count and capacity",0x1bca8ac,0xe,0x260adcf8722f9241ULL},
    pin_match::Pin{"direct storage of tags through 13",0x1bcfb70,0x1b6,0x23e6fb01b025c117ULL}
};
inline constexpr pin_match::Pin FormatNumber{"localized number into caller buffer",0x14b0730,0x3c7,0xc36eb6fbcc8fb7caULL};
inline constexpr std::array PercentPins{
    FormatNumber,NameLookup,
    pin_match::Pin{"score number registration",0x14c7d0,0x50,0xd82010f20be1cdbcULL},
    pin_match::Pin{"score number arguments",0xd39630,0x124,0xf9fdd3ed05c3e7f1ULL},
    pin_match::Pin{"score number options",0x14adc40,0x2d,0x17e26c79d448c0eULL},
    pin_match::Pin{"score number table and dispatch",0x14ada00,0xf6,0xf34efeb6f8dc3623ULL},
    pin_match::Pin{"score number digits",0x14da760,0x199,0x98f86208c122c925ULL}
};
inline constexpr std::uintptr_t Fired=0x3409c0,Impact=0x340ba0;
inline constexpr pin_match::Pin ReadInt{"checked score-tab integer field",0x1e1ca30,90,0x2357f7cf79439029ULL};
inline constexpr std::array<std::uintptr_t,7> Calls{0xb97799,0x11900b7,0x11a0692,0x905e52,0x1156472,0x5057b1,0x505307};
inline constexpr std::array<std::uintptr_t,7> Targets{Fired,Fired,Impact,Impact,Impact,0x1b8b1d0,0x1573330};
inline constexpr std::array Pins{
    ReadInt,
    pin_match::Pin{"ordinary npc-died event and its victim and killer",0x505715,161,0xec5b4d9f3fc52d5bULL},
    pin_match::Pin{"alternate npc-died event and its victim and killer",0x505210,252,0x7f7499595e3b5ce3ULL},
    pin_match::Pin{"stock get-int32 checks the explicit script and its parent",0x1ffc135,54,0xd57bed5919b74cebULL},
    pin_match::Pin{"stock profile hit, headshot and fired indices",0x33d6c3,94,0x8c453fc1147fe6bfULL},
    pin_match::Pin{"fire statistic from held weapon",0xb97775,41,0x7e62b3dbbfc4295bULL},
    pin_match::Pin{"flame statistic from held weapon",0x1190094,40,0x74a70198c2e7c7e0ULL},
    pin_match::Pin{"projectile statistic with stock hit classification",0x11a0651,70,0x6197bfbc5d26d79dULL},
    pin_match::Pin{"second stock attack hit statistic",0x905e0d,74,0x1e94c1904d7bd01cULL},
    pin_match::Pin{"area impact's source process handle",0x11562cc,64,0xef1d153f5980900eULL},
    pin_match::Pin{"area hit statistic from verified source record",0x1156454,35,0xa3d3a55ce21da62bULL},
    pin_match::Pin{"stock fired increment and missing index",0x3409db,37,0x84c779ebc749e43cULL},
    pin_match::Pin{"stock hit and head increments and classification bit",0x340bba,85,0x50fb6e114a87a49fULL}
};
}
namespace leg_ik {
inline constexpr std::uintptr_t Controller=0x1f45db0,Solve=0x1f4ca80,SolveCall=0x21152e3,
    NormalCall=0x1f4d2b4,Normal=0x1246220;
inline constexpr std::array<std::uintptr_t,9> SolverJoints{0x1f4cb2f,0x1f4cb77,0x1f4cb87,0x1f4d077,0x1f4d087,
    0x1f4d09b,0x1f4d0f2,0x1f4d10b,0x1f4d20b};
inline constexpr std::array SolverPins{
    pin_match::Pin{"leg controller update",Controller,0xd0b,0xfd0385c362152cacULL},
    pin_match::Pin{"foot solver arguments",0x211525f,0x89,0x70c4e7cbe4d3f531ULL},
    pin_match::Pin{"per leg evaluation, ankle normalization and check",Solve,0xa2c,0x890c28d5ee2db2abULL},
    pin_match::Pin{"ground result, leg state and entry",0x204ec20,0x19a,0xc563e29304aa6bdcULL}
};
inline constexpr std::uintptr_t JointCall=0x204ec3d, ReadJoint=0x14f4900;
inline constexpr pin_match::Pin JointSelection{"leg joint lookup and indices",0x204ec20,34,0x20bf9307534d19aeULL};
inline constexpr pin_match::Pin JointBank{"joint evaluation and pose bank row",ReadJoint,50,0xe7515625a0b897daULL};
inline constexpr std::uintptr_t GroundCall=0x204ec9f, ApplyGround=0x204a620;
inline constexpr pin_match::Pin GroundInputs{"leg ground inputs and result buffer",0x204ec42,128,0x794978b51aa2439aULL};
inline constexpr std::uintptr_t BoundPoseCall=0x1f46267;
inline constexpr pin_match::Pin FrameRead{"leg IK stack output, actor bound frame and pose call",BoundPoseCall-32,64,0x686cbd24c2338442ULL};
}
namespace mark_voice {
inline constexpr std::uintptr_t KnownCharacter=0x330ffa,AfterTableRead=0x3310a5,Languages=0x36b56c0;
inline constexpr pin_match::Pin EmptyCharacter{"exact mark speaker guard",0x330fe3,23,0x785a173681f804d0ULL};
inline constexpr pin_match::Pin TableCharacter{"exact mark speaker table input",0x33109d,16,0xf6c71aeb2f41723dULL};
inline constexpr pin_match::Pin ExactArgs{"exact stream controller and request arguments",0x330ef4,30,0xf8d76af93f0ad564ULL};
inline constexpr pin_match::Pin Language{"selected language descriptor",0x14da900,34,0x5df3e1031c2cd9eaULL};
inline constexpr pin_match::Pin EnglishPath{"speech language and virtual archive path",0x329fa4,65,0x7824fefcc3d1f03fULL};
inline constexpr pin_match::Pin SpeechFile{"stock exact speech availability",0x329f70,32,0x57215f0e8fb2becaULL};
inline constexpr pin_match::Pin EventRecord{"typed VOX event resolver",0x32dbf0,34,0x97777fef8ed68659ULL};
inline constexpr pin_match::Pin CharacterTable{"stock character event lookup",0x32b720,31,0x294a2afd19e28355ULL};
inline constexpr pin_match::Pin StockFallback{"external character table search",0x32b7c7,51,0x194da05a6f479edaULL};
inline constexpr std::uintptr_t SubtitleDatabase=0x36b3150,SystemicDatabase=0x36b31c0;
inline constexpr pin_match::Pin TextLookupEntry{"stock text database ID lookup",0x14af010,27,0x42ddfdf979a588d0ULL};
inline constexpr pin_match::Pin TextLanguage{"text database selected language descriptor",0x14af482,20,0x18305071e286d8feULL};
inline constexpr std::array Pins={EmptyCharacter,TableCharacter,ExactArgs,Language,EnglishPath,SpeechFile,EventRecord,CharacterTable,StockFallback};
}
// KERNEL32.dll import, verified in the pinned x64 image.
inline constexpr std::uintptr_t ExitProcessImport=0x2a8c8c8,TerminateProcessImport=0x2a8c6a8;
namespace rescue_save_event {
inline constexpr std::uintptr_t LookupCall=0xee0a6c,LookupActor=0x1c59a00;
inline constexpr std::uintptr_t Call=0xef7a0e,Interpreter=0x1355de0;
inline constexpr pin_match::Pin VictimLookup{"type 109 evaluates the actor program and resolves its returned name",0xee0a3b,54,0xc78da0c33868978dULL};
inline constexpr pin_match::Pin Arguments{"stock save event action and row arguments",0xef79c0,0x53,0xf7d52f552a5fb61dULL};
}
inline constexpr std::uintptr_t PartnerBlendEntry=0x169b778;
namespace player_progress {
inline constexpr std::uintptr_t ResetStore=0xdb0c16, AfterReset=0xdb0c3a, InitRestoreCall=0xdb0c6d;
inline constexpr std::uintptr_t SwapRestoreCall=0xdb2c04, ActorComponent=0x1c20;
inline constexpr std::uint64_t ShortHolster=0x7802ccb0d1a4af1bULL;
inline constexpr pin_match::Pin InitReset{"player initialization resets all four upgrade lanes",0xdb0c0d,112,0x62584cbefe815dc2ULL};
inline constexpr pin_match::Pin SwapRestore{"checkpoint upgrade row and inventory swap",0xdb2bce,61,0x2760708287a11adaULL};
inline constexpr pin_match::Pin SaveRecord{"local inventory and upgrade checkpoint row",0xdbf7db,46,0x95b0674b95dd889fULL};
inline constexpr pin_match::Pin RestoreState{"stock upgrade restore and events",0xd2dca0,343,0x2a073d16b9f7eb3dULL};
inline constexpr pin_match::Pin SaveState{"stock inventory flag collection and upgrade save",0xd2de00,208,0x440426878862aff6ULL};
inline constexpr pin_match::Pin ShortWheel{"second short slot reads short-gun-second-holster",0x1024b85,30,0xdaae35443635a32eULL};
inline constexpr pin_match::Pin RememberPlayer{"checkpoint remembers inventory and upgrades for its selected actor",0x1204444,244,0x0ffee571dca0f3b9ULL};
inline constexpr pin_match::Pin RefreshPlayer{"current checkpoint refresh uses its selected actor",0x1204a2b,84,0xbe9af394366516f2ULL};
inline constexpr pin_match::Pin ContextPlayer{"stock context player selection",0xdabea0,32,0xf129d08befca0fdbULL};
inline constexpr std::array Pins={InitReset,SwapRestore,SaveRecord,RestoreState,SaveState,ShortWheel,RememberPlayer,RefreshPlayer,ContextPlayer};
}
namespace inventory_event {
inline constexpr pin_match::Pin Add{"inventory row addition and both item broadcasts",0xab7160,0x109c,0x04142039f996e162ULL};
inline constexpr pin_match::Pin Init{"inventory owner initialization",0xbc8460,0xa0,0xa27c20fc71592994ULL};
inline constexpr pin_match::Pin Destroy{"inventory deleting destructor",0xbc4160,0x36,0x712ab31e569f5c09ULL};
inline constexpr pin_match::Pin Move{"inventory relocation",0xbc9830,0x7d,0x6f032634f9372056ULL};
inline constexpr std::array Pins{Add,Init,Destroy,Move,
    pin_match::Pin{"player inventory allocation",0xbc53a0,0x80,0xff10e36cb7bd1241ULL},
    pin_match::Pin{"player index from spawn options",0xdb014c,0xd,0xb682bdc3261a27eaULL},
    pin_match::Pin{"player constructs components",0xdb0a3e,5,0xdbca2d646d5569f3ULL},
    pin_match::Pin{"player installs inventory then initializes owner",0xda14a7,0x1c,0xb517753485458d12ULL},
    pin_match::Pin{"player relocates inventory in range",0xc7008e,0x3c,0x6321b970987d3e63ULL},
    pin_match::Pin{"registered actor name",0x1342320,0x23a,0x42185d0eb742df3bULL},
    pin_match::Pin{"retire player by index",0xdb6310,0xa0,0x37fc9c7039479852ULL},
    pin_match::Pin{"retire handle and clear generation",0x13414c0,0x5ff,0xb817b951286d24eaULL},
    pin_match::Pin{"player retirement",0xdb7d60,0x232,0x63606ebcef67d467ULL},
    pin_match::Pin{"player deleting destructor",0xd99db0,0x3a,0x264c01cf11b1ee53ULL},
    pin_match::Pin{"player destroys components before base",0xd997d0,0x469,0x12e2a144d79cadb3ULL},
    pin_match::Pin{"player deletes owned inventory",0xda3f40,0x752,0x7bf10a3911c3991fULL}};
inline constexpr std::uintptr_t Existing=0xab77a0,New=0xab815f;
}
namespace inventory_diagnostic {
inline constexpr std::uintptr_t SpawnEntityBinding=0x4118848,PickupFullBinding=0x41089b8;

inline constexpr pin_match::Pin Counts{"stock pickup quantity in first matching inventory row",0xab6cc0,0x39,0x536b52655bcbb9fdULL};
inline constexpr pin_match::Pin Full{"stock pickup full for brick and bottle",0xdb8740,0x138,0x33554f3d0974351cULL};
inline constexpr pin_match::Pin LongUpgrade{"stock upgrade lookup used by second long holster",0xd2d2b0,0x2b,0xfa0f299fd59ff92bULL};
inline constexpr pin_match::Pin FeatureFlag{"stock saved flag and override lookup",0x1e46b20,0x9c,0xe4787ab5353f98bdULL};
inline constexpr pin_match::Pin SelectionBase{"physical inventory selection object",0xbc64f0,5,0x857c6411bf47b374ULL};
inline constexpr pin_match::Pin SlotDefinition{"bounded weapon wheel definition lookup",0xbc1440,0x20,0x3f75943f403b7cabULL};
inline constexpr pin_match::Pin SlotItem{"bounded weapon wheel item lookup",0xbc1460,0x30,0x8a91fb3446768967ULL};
inline constexpr pin_match::Pin WheelBinding{"weapon wheel item binding uses current inventory selection",0xbca8e0,0x82,0x71aab4037b24c309ULL};
inline constexpr pin_match::Pin Wheel{"second long weapon selection requires long-gun-second-holster",0x1024ba3,0x23,0x54bd2166a8189ac2ULL};
}
namespace partner_post_anim {
inline constexpr pin_match::Pin JobClockSource{"animation clock through extraction",0xdcf5b0,0xc5,0x0aeb473a24a3c94aULL};
inline constexpr std::uintptr_t JobClockCall=0xdcf5ff;
inline constexpr pin_match::Pin Evaluator{"animation list evaluator and return buffer",0x300060,0x330,0xc249534c3f7f53afULL};
inline constexpr pin_match::Pin TargetSource{"motion target returned before local subtraction",0xaefc40,0x22d,0xbb6b18aa22b6236aULL};
inline constexpr std::uintptr_t TargetCall=0xaefd5e,TargetHelper=0x300060,PhysicsCall=0x1d37a1f;
inline constexpr pin_match::Pin MotionParent{"stock reads and copies the resolved parent pose",0x133e1f0,46,0x178836f5b3c1e4fcULL};
inline constexpr std::uintptr_t ParentCall=0x133e1fd,ParentResolve=0x15f9980;
inline constexpr pin_match::Pin MotionSource{"animation motion extraction",0xdcf650,37,0x28c10854636ea86dULL};
inline constexpr pin_match::Pin ControllerRead{"player collision controller for motion update",0xdcf68e,7,0x94980346634ea3a9ULL};
inline constexpr pin_match::Pin MotionStore{"conditional displacement store through following call",0xdcf79f,43,0x1998599d241bc496ULL};
inline constexpr pin_match::Pin ClearStore{"adjustment followed by displacement clear",0xde7aaa,55,0xd277c733c4f5fbcfULL};
inline constexpr std::uintptr_t ExtractCall=0xdcf670,Extract=0xaefc40,AfterStoreCall=0xdcf7c5,AfterStore=0xaddf00,
                                BeforeClearCall=0xde7ab0;
inline constexpr pin_match::Pin DeltaInput{"player post-animation displacement and adjustment call",
    0xa9ab0e, 0x54, 0xf1844c6bdc11809cULL};
inline constexpr pin_match::Pin LandingInput{"ground landing displacement through velocity move",
    0xba845c,0x1f1,0x96a7a99dde7bf8bfULL};
inline constexpr std::uintptr_t LandingCall=0xba859c;
inline constexpr std::uintptr_t AdjustCall = 0xa9ab5d, Adjust = 0x1d37a00;
}
namespace partner_probe {
inline constexpr pin_match::Pin OriginGetter{"playable ground probe origin and its two source paths",0xda9770,0xf3,0xa272ed9e39661716ULL};
inline constexpr std::uintptr_t WorldCall=0xda97e0, WorldTarget=0x133db30;
inline constexpr std::uintptr_t FallbackCall=0xda984d, FallbackTarget=0x1b02610;
inline constexpr std::uintptr_t OriginReturn=0x1b0a2a1;
inline constexpr pin_match::Pin VelocityCall{"ground probe reads player-space velocity",0x1b0a0a9,6,0xbecad77fbef5dc50ULL};
}
namespace human_melee {
inline constexpr pin_match::Pin PlayerPublished{"player controller reads definition after publishing action handle",0xec9b92,10,0x79728a4396a8dfb5ULL};
inline constexpr pin_match::Pin Definition{"published action definition",0xede220,32,0x1402016aa08fce93ULL};
inline constexpr pin_match::Pin BeginAssetCall{"melee role requests authored clip",0xe2e266,10,0x2dee46b91cefcf9cULL};
inline constexpr pin_match::Pin ActorAsset{"actor resolves clip through its own table",0x1444a80,32,0x22fcac9ca6c83682ULL};
}
namespace failed_results {
inline constexpr pin_match::Pin Named{"named process lookup",0x1449ee0,0x146,0x14555f194744e835ULL};
inline constexpr pin_match::Pin Alternate{"secondary named process lookup",0x1449e90,0x46,0xf777397027474685ULL};
inline constexpr pin_match::Pin AsScript{"process state script",0x1e1aac0,0x18,0x18164cfabb849164ULL};
inline constexpr pin_match::Pin ReadBool{"typed script boolean",0x1e1c890,0x5e,0x1ec02eef947fa42bULL};
inline constexpr pin_match::Pin ParentScript{"inherited script variable",0x1ffbf30,0x5c,0x318bb2e5e12989d0ULL};
inline constexpr pin_match::Pin Top{"foreground page excluding closing pages",0x1e3f780,0x3b,0x722802902585cb62ULL};
inline constexpr pin_match::Pin MessageBox{"stock message box cast",0x1e428d0,0x2d,0xb2a12eca88a53432ULL};
inline constexpr pin_match::Pin TabAt{"selected score tab",0x20229a0,0x62,0xfb26be465c0fb77fULL};
inline constexpr pin_match::Pin ScriptOperand{"explicit script name resolution",0x1c46d00,0x16c,0x99b7206c47066211ULL};
inline constexpr pin_match::Pin DialogFactory{"stock dialog result type",0x1e417f0,0x26,0xb0ff3e66e0c78d0ULL};
inline constexpr pin_match::Pin InputStack{"stock input owner's page stack",0x1b3e940,0xf3,0x2e7a8b30edac0088ULL};
inline constexpr pin_match::Pin FocusEligible{"stock focus eligibility through ancestors",0x1ff5940,0xbf,0x3e15d7d97bf1f0bdULL};
inline constexpr pin_match::Pin FocusSelector{"stock focus destination and eligibility calls",0x1ffa2c6,0x37,0xad4a409302129b83ULL};
inline constexpr pin_match::Pin DefaultFocus{"stock menu default navigation target",0x2005c00,0x74,0xc804d6a07b6b41d6ULL};
inline constexpr std::uintptr_t TabType=0x9587338;
inline constexpr std::array Pins{Named,Alternate,AsScript,ReadBool,ParentScript,Top,MessageBox,TabAt,ScriptOperand,DialogFactory,
                                 InputStack,FocusEligible,FocusSelector,DefaultFocus};
}
namespace human_clip {
inline constexpr std::uintptr_t OrderedRow=0x14f0610, ResidentSkeleton=0x1351da0, RetargetEnabled=0x84ecfd3;
inline constexpr std::array RetargetPins{
    pin_match::Pin{"ordered source and receiving skeletons",OrderedRow,0x33,0x7da7e709a67bd7b7ULL},
    pin_match::Pin{"resident source skeleton handle",ResidentSkeleton,0x78,0x0e79f919ae633ef4ULL},
    pin_match::Pin{"ordinary clip direct and retarget dispatch",0x169b1ab,0xc1,0x02b1dddf9acfbc7fULL},
    pin_match::Pin{"ordinary clip segment masks and joint map",0x169b557,0x76,0x06f82fea7aab98d2ULL},
    pin_match::Pin{"receiving pose allocation, retarget and slot write",0x169b633,0xf0,0x7dfe0689a11b5325ULL},
    pin_match::Pin{"source segment mask selection",0x168f1ae,0x4e,0x6ad2270a8d183119ULL},
    pin_match::Pin{"source pose template allocation and copy",0x168f2da,0x29,0xc7fa88f016d5f8b0ULL},
    pin_match::Pin{"ordered locator translation scale",0x160aea2,0x3a,0x0fcf3bc919fc0bcbULL}
};
inline constexpr std::uintptr_t Manager=0x4250be0;
inline constexpr std::array Pins{
    pin_match::Pin{"actor asset readiness query",0x1a511b0,0x1df,0xdaa5900c72bfe335ULL},
    pin_match::Pin{"actor asset ready states",0x1e9de00,12,0xe7b8a0391e8652c6ULL},
    pin_match::Pin{"actor asset loading states",0x1e9de20,12,0x1ecf6d5d72ba3246ULL},
    pin_match::Pin{"actor asset transition states",0x1e9de90,12,0x869900baf468bcc2ULL}
};
}
namespace hit_visual {
// The physical projectile and material query are independent of the NPC wound selector.
inline constexpr std::array Pins{
    pin_match::Pin{"stock actor part-effect info constructor",0x1c2ec30,0x90,0x422c17c08a37c02bULL},
    pin_match::Pin{"character part-effect builder",0x1b0c160,0x48,0x0d7640f8aecfac9dULL},
    pin_match::Pin{"effect control binds the actor and authored event",0x393f80,0x8c,0xd2b52dced201130cULL},
    pin_match::Pin{"actor part-effect dispatcher",0x38a260,0x68,0x9ab570d298993af3ULL},
    pin_match::Pin{"retail object event prepares actor part-effect",0x1b04824,0x82,0xb943ea0a50970125ULL},
    pin_match::Pin{"bullet victim and original attack descriptor",0x11a0280,0x70,0xca61473901b85cf1ULL},
    pin_match::Pin{"pellet transform owner becomes material victim",0x11a7e2b,0x2c,0xd665df2e208939baULL},
    pin_match::Pin{"ordinary collision direct bursts and authored bundle",0x11a838c,0x37c,0x89371f6bf69ac214ULL},
    pin_match::Pin{"material query copies contact, weapon and clock",0x11a2951,0xb9,0x76698f43bb5ced7aULL},
    pin_match::Pin{"material query registers copied context and callback",0x11a2b38,0x65,0xef7b5ab2026b6282ULL},
    pin_match::Pin{"completed query passes original material context",0x11a4870,0x166,0x3e1a2ed310fce7d0ULL},
    pin_match::Pin{"mesh query submit",0x1643230,0x24b,0xbf16c4c93ce64145ULL},
    pin_match::Pin{"authored material passes selected particle groups",0x11a7730,0x110,0x99719e1da2207569ULL},
    pin_match::Pin{"ordinary particle frame and live manager submission",0x11a8c34,0xee,0xbfa0e68ff809c81ULL},
    pin_match::Pin{"bound frame world pose setter",0x133e9f0,0xac,0x2c9282a54462c5efULL},
    pin_match::Pin{"collision joint result for the completed ray",0x20482f0,0x318,0xb5bbf8fa3567ee94ULL},
    pin_match::Pin{"wait-raycast-get-object-joint registration",0x260250,0x50,0x69bb2a9e62ca0763ULL},
    pin_match::Pin{"actor reference from the collision transform",0x16ca9d0,0x30,0x5276ff54568e83a5ULL},
    pin_match::Pin{"collision row to rendered joint name",0x1c0cd80,0x50,0x5a2a56542965370cULL},
    pin_match::Pin{"model joint lookup for attachment",0x1e04ac0,0xed,0x72385d9f82778812ULL},
    pin_match::Pin{"stock constructor for a joint-attached locator",0xd430f0,0x1f8,0xe1d86906b591d788ULL}
};
}
namespace human_observation {
// Script getters on the supported retail image. Failure disables only this observation.
inline constexpr pin_match::Pin Behavior{"npc-get-current-behavior",0x639340,153,0x31e71c309f61aed6ULL};
inline constexpr pin_match::Pin Cover{"npc-in-cover?",0x63e090,181,0xd049b736bd55b853ULL};
}
namespace human_replication {
inline constexpr pin_match::Pin CopyShot{"stock copy of firearm parameters",0x117db50,647,0x370e7cb5a1e94ccfULL};
inline constexpr pin_match::Pin CommitShot{"stock firearm discharge",0x1183570,125,0x643fdba6929921c4ULL};
inline constexpr pin_match::Pin CoverPosition{"cover resource position getter",0x1d79ae0,0x10,0x20ce5c4b7ad6d233ULL};
inline constexpr pin_match::Pin CoverLocator{"cover point transformed by record locator",0x1d79110,0x8f,0xccc31431578904aaULL};
inline constexpr pin_match::Pin CoverParent{"cover record attached process and generation",0x1d79fe0,0x37,0x95b465a2fc1455d3ULL};
inline constexpr pin_match::Pin ReleasePoint{"stock NPC emission release point",0x11835eb,0x1d,0xdb107aaa1b7acb01ULL};
inline constexpr pin_match::Pin LaunchLatch{"stock emitter consumes the vector override",0x118cf6e,0x84,0xe3820dd767fe4d00ULL};
}
namespace rescue_search {
// The nullable row query, repeated lookup and resolver share the verified preparation region.
inline constexpr std::uintptr_t CheckedRowCall=0xe41c19,UseRowCall=0xe41c2a,AttackerRow=0xe51870;
inline constexpr std::uintptr_t HelperUseCall=0xe41c32, ResolveRow=0xe51920;
// The same search reads the helper row again after the first use: a second pair whose
// result reaches the bound-world reader at +0xe41ce5 unchecked (the r339 crash), and a
// later pair on the same list whose results stock null-checks.
inline constexpr std::uintptr_t SecondRowCall=0xe41c5c, SecondUseCall=0xe41c64;
inline constexpr std::uintptr_t LaterRowCall=0xe428da, LaterUseCall=0xe428eb;
inline constexpr std::array UsePins{
    pin_match::Pin{"rescue nullable helper row",CheckedRowCall,5,0x1bdc350fd7b34e81ULL},
    pin_match::Pin{"rescue repeated helper row",UseRowCall,5,0xa094899ea404898aULL},
    pin_match::Pin{"rescue first helper resolution",HelperUseCall,5,0x7e321f129dc98862ULL},
    pin_match::Pin{"rescue second helper row",SecondRowCall,5,0x2a3e73c3555f917cULL},
    pin_match::Pin{"rescue second helper resolution",SecondUseCall,5,0x87a2c830366bfe74ULL},
    pin_match::Pin{"rescue later helper row",LaterRowCall,5,0x09a9a459958e43dfULL},
    pin_match::Pin{"rescue later helper resolution",LaterUseCall,5,0x560f74455e2443a7ULL}
};
}
namespace clicker_search {
inline constexpr std::uintptr_t Search=0xe41b10, Fit=0xe3f760, GatherCall=0xe41fbe, Gather=0xe51b50;
inline constexpr pin_match::Pin Pins[]{
    {"retail FindMeleeMove entry",Search,40,0x05a479974efebfc7ULL},
    {"melee candidate fit entry",Fit,0x2f,0xecccc5678e42f5c3ULL},
    {"stock candidate and original search parameters passed to fit",0xe4275d,0x61,0xa1981297f7038077ULL},
    {"stock search retains its original parameter address",0xe41b89,0xe,0xd5f031187252edc2ULL},
    {"stock candidate gather entry",Gather,40,0x1c305662328b8e30ULL},
    {"stock move search gathers its candidate groups",GatherCall,5,0x669929003e210487ULL}
};
}
namespace rescue_capture {
inline constexpr std::array EventPrograms{
    pin_match::Pin{"registered character event query",0x166620,80,0x90121ef14e1d40d7ULL},
    pin_match::Pin{"character lookup and active event query",0xe6c380,252,0x32577b7c2fbfa615ULL},
    pin_match::Pin{"current action, row register and eligibility",0xedc400,448,0xef6ca2bcc8a1273aULL},
    pin_match::Pin{"stock event window clock arguments",0xef71d0,145,0xe1de8f0ad5dbc179ULL},
    pin_match::Pin{"current melee attack script",0xe7c3f0,162,0xe04df079f3606725ULL},
    pin_match::Pin{"player action reference script",0xc9e5b0,172,0xa1b3bcc315db41c0ULL}
};
inline constexpr std::array EventCalls{
    pin_match::Pin{"event victim lookup",0xe6c3dc,5,0xb4c9e026ff73c4fcULL},
    pin_match::Pin{"event character conversion",0xe6c3e9,5,0x91c8f0a28900eb42ULL},
    pin_match::Pin{"event scan from script",0xe6c446,5,0x4d835946d8b39fa5ULL},
    pin_match::Pin{"event scan first track",0xedc44f,5,0x0fb51f41fa65b1e9ULL},
    pin_match::Pin{"event scan second track",0xedc460,5,0xaf5a8bcfb3f7378aULL},
    pin_match::Pin{"event scan current definition",0xedc478,5,0xfcdd6c8a597b71a8ULL},
    pin_match::Pin{"event row time result",0xedc533,5,0x631ffda07e982032ULL},
    pin_match::Pin{"event row eligibility result",0xedc569,5,0x22cd5616abb90fdeULL},
    pin_match::Pin{"current attack argument lookup",0xe7c443,5,0xfe46c38c69f472dbULL},
    pin_match::Pin{"current attack definition read",0xe7c461,5,0x83b28d9da4ecf598ULL},
    pin_match::Pin{"action reference context player",0xc9e60f,5,0x038b800bf88fa2c3ULL}
};
inline constexpr std::array<unsigned,11> EventTargets{
    0x1c46740,0x1ce5c50,0xedc400,0xedceb0,0xedceb0,0x1574bc0,0xef71d0,0xef8fe0,0x402820,0xede220,0xdabea0
};
inline constexpr std::array Gates{
    pin_match::Pin{"Find common pair veto",0xe41f07,6,0x1a5a96887dfca786ULL},
    pin_match::Pin{"Find defender state A veto",0xe41f5e,6,0xea459b197bc9c5acULL},
    pin_match::Pin{"Find defender state B veto",0xe41f78,6,0x5962bc2b8f05600eULL}
};
inline constexpr std::array NamedLookups{
    pin_match::Pin{"explicit move lookup during gather",0xe51be9,5,0x55c8e4ca1d881a9eULL},
    pin_match::Pin{"named set lookup during gather",0xe51c22,5,0x56cfb8f5072e86e3ULL}
};
inline constexpr pin_match::Pin RescueVmDispatch{"rescue VM instruction dispatch",0x13560a0,27,0x55c2be8a01c53c1dULL};
inline constexpr pin_match::Pin VmPredicateReturn{"VM returns the selected predicate register",0x135695a,16,0x0ced101b892a99eeULL};
inline constexpr pin_match::Pin RatingWorker{"stock candidate rating job",0xe40930,40,0xbab928e97eeaf860ULL};
}
namespace traversal {
inline constexpr std::uintptr_t RootRead=0xdef982,GetWorld=0x133db30,
    CollisionWrite=0x1d3788e,SetWorldPosition=0x1dc9470,
    EventCall=0xdf022f,SendEvent=0x1a4d8c0,VaultLabel=0x2d06ae8,ClamberLabel=0x2d06b00;
inline constexpr pin_match::Pin Pins[]{
    {"collision solver passes its world position to the resolved body",0x1d377b0,227,0x5de345424ce7d4f5ULL},
    {"ClimbJump controller and player argument",0xdef92c,10,0xfc9cba284362f6aeULL},
    {"ClimbJump reads its player's world BoundFrame",0xdef970,23,0x001da8254e4b2256ULL},
    {"same routine selects the vault or clamber event",0xdf01f7,61,0x8c1cb446e7b463deULL},
    {"stock event forwards six parameters and returns",0x1a4d8c0,280,0x133b4d8db9be9ddfULL},
    {"retail vault event name",0x2d06ae8,18,0x5da468574e2b12e2ULL},
    {"retail clamber event name",0x2d06b00,20,0xfa51adb0f80e5660ULL},
    {"stock current process state name comparison",0x13413d0,33,0x79d2422b1e3b050bULL},
    {"stock enclosing process state name comparison",0x1341430,35,0x52cc444b06600a33ULL},
    {"retail Jump and Fall state tests",0xad6039,33,0xebdf96471e3a49b6ULL},
    {"retail LedgeClimbUp state test",0xd9c9dc,18,0xa208d6f761d22d81ULL},
    {"retail LedgeDrop state test",0xb2d852,18,0x378795571cff7122ULL},
    {"retail FallingGrab state test",0x3d6404,18,0xa3f1f6f6e3ef169dULL}
};
}
namespace motion_writer {
// The pinned retail physicalizer reads the character's composite, then tests its four-byte motion type.
inline constexpr std::uintptr_t RagdollComposite=0x898, CompositeMotion=0x68;
inline constexpr std::uint32_t PhysicsDriven=3;
inline constexpr std::uintptr_t MatrixCommit=0x1354f50, RootLocalPoseReturn=0x1d5a89f,
    JobMatrixReturn=0x17b9a68, ActorMatrixReturn=0x17b88c6;
inline constexpr pin_match::Pin Pins[]{
    {"frame group copies all four submitted rows to the destination",MatrixCommit,0xcf,0xa40ae0e8a7940172ULL},
    {"UpdateRootLocator saves the returned navigation pose at actor+0x1d60",0x1d59820,30,0xc1abb5cf284aa66fULL},
    {"UpdateRootLocator submits its computed local pose",RootLocalPoseReturn-16,16,0x1a52c073ceef7a39ULL},
    {"animation job 0x40 passes the resolved actor body to the frame group",JobMatrixReturn-33,33,0x6385b698890a325aULL},
    {"actor frame update submits its composed bound frame to the frame group",ActorMatrixReturn-33,33,0x59bea7e9701d80fbULL},
    {"frame group selects the instance world matrix",0x15746eb,11,0xa0c296970cc6fc36ULL},
    {"frame group tail-calls the measured matrix commit",0x15747bc,5,0xb9d88aa03e202c31ULL},
};
}
namespace stability {
inline constexpr pin_match::Pin ProneExit{"prone exit",0xa58bd0,128,0x1d8135b71bddc5afULL};
inline constexpr pin_match::Pin ProneAdjacent{"adjacent prone query",0xa58c50,32,0x7e5199a982acf2b6ULL};
inline constexpr std::uintptr_t ProneExitResume=0xa58be2,ProneAdjacentResume=0xa58c5d;
inline constexpr std::uintptr_t ProcessJob=0x133fc90;
inline constexpr std::uintptr_t Scheduler = 0x4249f80, GroupManager = 0x8e04d40;
inline constexpr std::uintptr_t Push = 0x15ba850, Disable = 0x15ba930, Pop = 0x15be730;
inline constexpr std::uintptr_t ActorPushReturn = 0xae9026, ActorPopReturn = 0xae902d;
inline constexpr std::uintptr_t ReportCall = 0x15be9e5, ReportTarget = 0x122f1e0;
inline constexpr std::uintptr_t CompactCall = 0x2ba3c2, Compact = 0x14476d0;
inline constexpr std::array CompactionPins{
    pin_match::Pin{"game loop invokes process manager compaction",0x2ba3ba,18,0x7641c21c4bd5405cULL},
    pin_match::Pin{"registered ProcessMgr::CompactProcessMemory",0x1447700,0x2f,0xb92a8307d811d5e2ULL},
};
inline constexpr std::array SchedulerPins{
    pin_match::Pin{"completed job counter and wake table",0x126e0ca,0x46,0x04764ed1f15e55d4ULL},
    pin_match::Pin{"waiting job keys, two counters and thresholds",0x126f030,0x108,0xa484734b9743ffffULL},
    pin_match::Pin{"waiting array list, counter and threshold",0x126f3da,0x55,0x5d7e3b621168354dULL},
    pin_match::Pin{"job function and argument",0x126e015,8,0xa44bc371799e5523ULL},
    pin_match::Pin{"counter registration source and value",0x1234a7d,0x32,0x6503da9f58c60b90ULL},
    pin_match::Pin{"suspended fiber slot in wait record",0x126ea6d,0x90,0x12abd218d6c91f40ULL},
    pin_match::Pin{"ordinary worker timed idle wait",0x126ef48,0x27,0x1f452736b800a9a8ULL},
};
inline constexpr std::array ActionPins{
    pin_match::Pin{"shared action command manager",0x15baad0,8,0x769249a96e6223f8ULL},
    pin_match::Pin{"enable action group",Push,0x88,0x538bba59f4f81458ULL},
    pin_match::Pin{"select matching action group",Pop,0x82,0x8d3d3da70832772aULL},
    pin_match::Pin{"action group signed count check",0x15be833,0x20,0x3ba2022d03e37eeeULL},
    pin_match::Pin{"action group failed check and breakpoint",0x15be9bf,0x2d,0xe046a62bf1628fdeULL},
    pin_match::Pin{"player component toggles group two",0xae8ffb,0x36,0x64adb8e59d5eb350ULL},
    pin_match::Pin{"disable forwards to group stack",0x15ba930,12,0x4d5648313d1ab0d3ULL},
};
}
namespace melee_blend {
inline constexpr std::uintptr_t Call=0xe2e58e, Script=0x1355de0;
inline constexpr pin_match::Pin ArgumentsAndCall{
    "animation begin passes seven blend arguments",0xe2e57c,23,0x55ab8f315c868fe5ULL};
inline bool Verify(std::uintptr_t base){return pin_match::Matches(base,ArgumentsAndCall);}
}
namespace gunshot {
inline constexpr std::uintptr_t ProjectileSurfaceReturn=0x11a7a78,CollisionSurfaceReturn=0x11a7ccc;
inline constexpr pin_match::Pin ProjectileSurface{
    "direct projectile material and shooter attribution",0x11a7870,0x208,0x864f9f32354158d7ULL};
inline constexpr pin_match::Pin CollisionSurface{
    "direct collision material and optional projection tangent",0x11a7ab0,0x21c,0x75fd74d0c6605cb8ULL};
inline constexpr std::uintptr_t NpcWoundReturn=0x497e80, MaterialReturn=0x11a8391;
inline constexpr pin_match::Pin NpcWound{
    "NPC firearm injury selection and stock result",0x497e60,0x46,0xbdf388422c56a47cULL};
inline constexpr pin_match::Pin Material{
    "alternate pellet material query",0x11a8362,0x2f,0xc96bd8bba4899802ULL};
}
namespace player_collision {
inline constexpr std::uintptr_t DoMove=0x1d2f060, Center=0x1d35440;
// The same hidden-result ABI at each call: controller, out, origin, final
// displacement, stock collision filter and two flags.
inline constexpr std::array<std::uintptr_t,6> Calls{
    0x1d3af70,0x1d3b1ec,0x1d3b582,0x1d3bb68,0x1d3b7a5,0x1d3b9e7};
inline constexpr pin_match::Pin Pins[]{
    {"ground world sweep",0x1d3af48,0x2d,0x5d1b7a3125f3c4caULL},
    {"melee XZ world sweep",0x1d3b1c6,0x2b,0x3699f08804de7144ULL},
    {"free move world sweep",0x1d3b55b,0x2c,0xc4cb014d0ae0417eULL},
    {"ground slide world sweep",0x1d3bb42,0x2b,0x93539ad1a88c58b5ULL},
    {"point-to-point world sweep",0x1d3b77d,0x2d,0x435992f8deec06cdULL},
    {"ungrounded point-to-point world sweep",0x1d3b9c3,0x29,0x0824cfacf2add1bfULL},
    {"animation selects point-to-point from the player world root",0xa9ad79,0x72,0xd5cd0fc106d04fddULL},
    {"point-to-point subtracts its supplied start",0x1d3b724,0x12,0x3cbf82cc69f0953fULL},
    {"ungrounded point-to-point subtracts its supplied start",0x1d3b976,0x14,0x46ed040c18d427d4ULL},
    {"controller world center and rotated offset",Center,0xf3,0xe9b7d210f354c048ULL},
    {"world move input and collision filter",0x1d2f0d5,0x24,0xc3c91feffc0f1dafULL},
    {"world move result and returned destination",0x1d301dc,0x3e,0x7eb71eabb3f3db70ULL}
};
}
namespace breakable {
inline constexpr std::uintptr_t Queue=0x1e7c7a0,Apply=0x1e7acb0,Destruct=0x20fcbc0,Release=0x1a77e50;
inline constexpr std::uintptr_t Object=0x1b0a970,Joint=0x1c0cd80,ClassSymbol=0x1c8f510,ClassIndex=0x1c8f7d0;
inline constexpr pin_match::Pin Pins[]={
    {"breakable attack source and class",0x360ef0,0x110,0x3a01b08b0778c3a4ULL},
    {"breakable attack rigid and queue call",0x361414,0x1d,0x8276925594a52058ULL},
    {"breakable queue reservation, copy and overflow",Queue,0xcb,0xec54e94cc27ce395ULL},
    {"breakable rigid generation and index",0x15f8e90,0x24,0x08c52daefff60103ULL},
    {"breakable destruction gate and locked stock call",Apply,0xb1,0xe7c24763b713f6c6ULL},
    {"breakable swing performer",0x2056210,0x85,0xb026463a0464a5dcULL},
    {"breakable swing point and impulse",0x2056616,0xb5,0xe8e3951336d1968cULL},
    {"breakable queue drain, stride and release",0x1cd03e0,0xa1,0x34cd0881af36525bULL},
    {"breakable stock object identity",0x9321fe,0x12,0xeb917bbe540c7eafULL},
    {"breakable owner lookup",Object,0x87,0x94d47c208ab0464aULL},
    {"breakable rigid joint symbol",Joint,0x5a,0x6b7fef133709a2a0ULL},
    {"breakable object rigid group",0x85f300,0x34,0x69bcb8f831de04adULL},
    {"breakable remaining children",0x20fcb50,0x3e,0xb036d8d683ff3de2ULL},
    {"breakable child slot layout",0x20fd1d0,0x1a,0x0d1dcf55824be852ULL},
    {"breakable collapsed state",0x20fd78e,0x42,0x863a5cdfa564e3deULL},
    {"breakable stock success return",0x20fe40e,0x46,0xf832b674ae6c1ee7ULL},
    {"breakable class to symbol",ClassSymbol,0x2c,0x9d756465dfbf7857ULL},
    {"breakable symbol to class",ClassIndex,0x33,0x2d68cfd823d4d270ULL},
    {"stock destruction context and owner",Destruct,0xb9,0xbb86b76b8479277eULL},
    {"physics lock release",Release,0x20,0x1396bd63a509be58ULL},
    {"local physics attribution clock",0x1a76580,9,0x013262fc943e95baULL},
    {"physics group owner backreference",0x1e04bb0,0x1e,0xf8dcd2cba7da37e2ULL},
    {"stock breakable remaining piece predicate",0x1e7b3a0,0x2b,0x5ffa85312cb93ecfULL},
    {"nonexplosive attack flags",0x3611d2,0x10,0x674f949e82061e6fULL},
    {"network breakable object lookup and type",0x924052,0x23,0x374db719077c452bULL},
    {"breakable-breaking event",0x20fde10,0x26,0x0df0e87553cf579aULL},
    {"breakable-collapsed event",0x20fdfa0,0x1c,0x903cdbf82ba760daULL},
    {"breakable attack constructor",0xedacc4,0xe5,0xd20148aaa1a2c4f1ULL},
    {"breakable melee dispatch",0xedaef8,0x15,0x330120edd40acddbULL},
    {"breakable bullet dispatch",0x11a0ae1,0x14,0xbc613825b0d6ac91ULL},
};
inline bool Verify(std::uintptr_t base){
    for(const auto& p:Pins)if(!pin_match::Matches(base,p))return false;
    return true;
}
}

namespace backpack {
inline constexpr std::uintptr_t propAttachmentJob=0x1e66a10,propCompleteCall=0x1e66ad2,propComplete=0x1b0c1a0,
    propPoseJob=0x1159e50,propPublishCall=0x1159f7b,propPublish=0x1e61e60,
    groupWorldCommit=0x1354f50,wornChildName=0xda71b0,wornChildLookup=0x1e22ea0,
    hideWornChild=0x1482880,showWornChild=0x14881c0,showWornPart=0x1488380;
inline constexpr std::uintptr_t placeFrameGroup=0x15745d0;
inline constexpr std::uintptr_t skinCopyCall=0x169aff3,skinCopy=0x1699bd0;
inline constexpr pin_match::Pin inventoryRenderPins[]{
    {"apply the authored frame group offset to the object locator",placeFrameGroup,0x1f1,0x766ff11d95e9f38cULL},
    {"animation job submits the populated segment",skinCopyCall,5,0x6630fb89d05d9528ULL},
    {"segment skin palette destination and source range",0x1699d88,0xb5,0x351628c8e84c3d74ULL},
    {"skin palette uses the segment inverse bind and model matrices",0x218a680,0x13b,0xf26adbb0b8a7763aULL},
    {"final three affine skin rows per joint",0x21925c0,0x26c,0x15e113468a23e797ULL},
    {"evaluated model joint to world",0x1353420,0x20b,0x57f9734d6973d691ULL},
    {"prop attachment writes its locator and renderer before its own completion",propAttachmentJob,0xc7,0x04f4ce92de7d0bd6ULL},
    {"final prop completion call",propCompleteCall,5,0xeff88709c972f20fULL},
    {"backpack-specific job registration",0x1158cb0,0x2c,0xaa94f974ef4319f2ULL},
    {"backpack job resolves its prop and typed parent",propPoseJob,0x7d,0x71a13db9f79bc7ecULL},
    {"backpack job applies its parent pose and publishes",0x1159ed3,0xad,0x7a02972f68e6d721ULL},
    {"prop publication uses the job object",propPublish,0x1c,0x335d4276a1f1ade7ULL},
    {"stock object completion",propComplete,0x30,0x7771edbb723b909fULL},
    {"frame group stages its authored offset in the secondary world matrix",0x15745d0,0x1bc,0x4ad15e110b8254b9ULL},
    {"frame group invalidates cached worlds and commits its prepared affine",groupWorldCommit,0x120,0x9684b5ff410bbccfULL},
    {"stock costume selects its two worn child names",wornChildName,0x426,0xedd5b55c34422be0ULL},
    {"stock name to child collection index",wornChildLookup,0xe0,0x26cdf31b7aa742dbULL},
    {"costume lookup uses child index and generation checked collection",0x1e23700,0x50,0x491baecb491772c9ULL},
    {"hide the worn child primary rows",hideWornChild,0x55,0x7a3e67d44bad1bf8ULL},
    {"show the worn child primary rows",showWornChild,0x55,0x046c0a63556e1144ULL},
    {"show the named worn part",showWornPart,0x60,0x9a9a388ff569618aULL},
};
}

inline constexpr char gameHash[]="5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31";
// Existing one-argument VM registration, also identified by the passive stun observer.
inline constexpr std::uintptr_t KneeQuery=0x640160;
namespace spawn {
inline constexpr pin_match::Pin spawnPosition{"get-locator-position",0xd44c80,0x101,0x1e31373c98975700ULL},
    spawnRotation{"get-locator-rotation",0xd44d90,0x102,0xe1a25e6adeea7c87ULL},
    spawnFrame{"alloc-bound-frame",0xd51240,0x21d,0x1da5fb7ec7abd8aaULL},
    spawnMesh{"player-get-nav-mesh",0xc9f130,0x98,0x18b5e0ceee798315ULL},
    spawnProject{"find-closest-point-on-nav-mesh",0x210e290,0x589,0x699042411e0f8dc6ULL},
    spawnTagged{"get-spawners-by-tag",0xd4a2e0,0xea,0xfe6363dbe3cb45cULL},
    spawnUnobstructed{"wait-raycast-hit-nothing?",0x2048610,0x35f,0xda468a2d868a79f6ULL},
    spawnHitFraction{"wait-raycast-t",0x2048c60,0x327,0xe4ed594bbae24b7aULL};
}

namespace resource {
inline constexpr std::uintptr_t npcDrop=0x4ed530,npcEquipment=0x4f1f00,npcWeapon=0x4f3de0,
    spawnItem=0x42eff0,itemAmount=0x880330,ammoAmount=0x880250,authoredPoseCall=0xd48ee2,spawnPoseCall=0x42f02a;
inline constexpr pin_match::Pin lootPins[]{
    {"NPC drop producer",npcDrop,0x3d,0xd4ecf14924c88938ULL},
    {"NPC equipment drop producer",npcEquipment,0x39,0x74110d6c7ee722fcULL},
    {"NPC weapon drop producer",npcWeapon,0x32,0xb233261a37c188caULL},
    {"death selects loot then dispatches the owning NPC",0x5060ee,0x6e,0x543e837cff61cbc3ULL},
    {"enemy item descriptor contains its producer's id",0x4ee4ab,0xde,0x4f41662d2b0028c0ULL},
    {"stock spawn from resolved type, locator, amount and ammunition",spawnItem,0x1b1,0x66fac208bf8539f5ULL},
    {"successful stock spawner locator and its returned world frame",0xd48ed6,0x2f,0x82222a769c3e15c4ULL},
    {"spawn-item-pickup resolves the script's locator",0x42f01d,0x12,0x5cd6c4d1adce992aULL},
    {"spawn passes the resolved pose to its typed initializer",0x42f132,0x25,0x905c57e146e8f031ULL},
    {"empty spatial parent for a world pickup",0x133d780,0x3e,0x8caa5c3130526fc7ULL},
    {"world pickup locator from the host pose",0x133d870,0x6a,0x1395c3ae1fde333cULL},
    {"typed pickup initializer reads the selected contents",0x884d62,0x24,0x98bbb9f7974b853cULL},
    {"final native item, quantity, ammunition and upgrade bundle",0x885808,0x24,0x446bfa52da37b296ULL},
    {"openable restores its prior result",0x88f063,0x46,0xe7e9ce6246b5100cULL},
    {"openable passes its identity to the scavenge child",0x88f5fe,0xb9,0x3642bc3d97af7e0aULL},
    {"openable retains the created child handle",0x88f77a,0x41,0x83bc9e283b81ef05ULL},
    {"get-ammo-amount on the stock controller",ammoAmount,0xdd,0xa5356b3c801e903bULL},
    {"get-item-amount on the stock controller",itemAmount,0xdd,0x89858b13bdece42cULL},
    {"copy typed process arguments",0x8838b0,0x130,0x86123719f773426aULL},
    {"explicit pickup art overrides spawner art",0x153a720,0x5b,0xd6db080265edb4a2ULL}
};
inline bool LootVerified(std::uintptr_t base){
    for(const auto& p:lootPins)if(!pin_match::Matches(base,p))return false;
    return true;
}
inline constexpr pin_match::Pin worldResourcePins[]{
    {"world pickup process setup",0x884c60,0x30,0x01b11c445baeda46ULL},
    {"script pickup process setup",0x87ab80,0x30,0x2a06f52bb3649082ULL},
    {"world pickup owns its interaction controller",0x88595f,0x3b,0x6419bf6dff36ef05ULL},
    {"script pickup owns the same interaction controller",0x87ad0e,0x41,0x7df7212c4b8130aaULL},
    {"openable setup clears opened and child-picked flags",0x88e2e0,0x70,0xc5ffa28784fa2ae9ULL},
    {"process to its authored spawner",0x304890,8,0x0a2c9e43d02d9145ULL},
    {"get-spawner-name reads its definition symbol",0xd49655,0x26,0xd6930d48d6892c0ULL},
    {"get-spawner-level reads its level symbol",0xd48d4c,0x1a,0xb04de5a52b3a9325ULL},
    {"get-spawner-position takes the first vector of the resolved frame",0xd497fa,0x15,0x8ea6c39a72643c84ULL},
    {"spawner frame starts with the authored local transform before parenting",0x1bc39b7,0xf,0xdef38ee74cb0f507ULL},
    {"initial world transform of a loose resource",0x133db30,0x112,0xa7fb8a0de78cd044ULL},
    {"stock pickup resolves get-item-id",0x880410,0x11b,0x332271ea25449a72ULL},
    {"stock native pickup item symbol",0x8849c0,0xe,0x76a53ec76d28e16aULL},
    {"pickup completion and synchronous argument use",0x881adf,0x38,0x6fb45dba74a5c704ULL},
    {"stock pickup interaction tail has no borrowed mode consumer",0x1bbad30,3,0x69bc481c23de2d4dULL},
    {"pickup mode symbol",0x880add,0x12,0x5a060df5ee11e351ULL},
    {"pickup mode flags",0x880e16,0x27,0x34fabfd0bc241569ULL},
    {"openable reads its prior opened state and optional actor",0x88eeb0,0x94,0x0b61fb4bd9e77989ULL},
    {"openable persists its selected contents and opened state",0x88f419,0x32,0x7f3b42f80896ec2cULL},
    {"stock actor-free open from a closed object",0x5e51b3,0x46,0xefc8860643799df1ULL},
    {"stock restore uses the open action with an empty actor",0x88def2,0x37,0x5c75ec2327f01643ULL}
};
inline bool WorldResourcesVerified(std::uintptr_t base){
    for(const auto& pin:worldResourcePins)if(!pin_match::Matches(base,pin))return false;
    return true;
}
}
inline constexpr std::uintptr_t meleePollCall=0xece12c,meleePoll=0xece150,meleeComboCall=0xece261,
    meleeCommandRead=0x1d9d2e0,meleeQueueCall=0xece2c8,meleeEnqueue=0xec1ef0,meleeClearOne=0xe71fd0;
inline constexpr pin_match::Pin grappleInputPins[]{
    {"physical controller passes its queue and owner once per update",0xece0c0,0x74,0x7e7aebc0b9cf4855ULL},
    {"physical command state, clock and direction operands",0xece181,0x50,0x49c3eca81f62a639ULL},
    {"mapped melee combo predicate and normal melee queue insertion",0xece246,0x87,0x90c5452efdda14c2ULL},
    {"mapped melee-attack-combo symbol getter",0xe8efb0,0x11,0x983f635a70c01610ULL},
    {"melee command queue shift and value-copy insertion",meleeEnqueue,0x542,0x456cfd50f3800fa3ULL},
    {"physical melee command reader",meleeCommandRead,0x95,0x39c4ad4539998a3aULL},
    {"native melee clock scale",0x2af562c,4,0xe522d3b33f9d7e7cULL},
    {"stock reads the fifth named-start argument",0xe79f8a,0x16,0xe515bc63ff89264eULL},
    {"fifth argument sets the inverse condition override",0xe7a102,0x1a,0xf677acdfb5346b69ULL},
    {"selection calls the definition predicate and rejects a failed required check",0xe3fef3,0x70,0x8073823858bb6e77ULL},
    {"named candidate supplies its definition and the two actor symbols to the VM",0xe3fd87,0x54,0x5098574dbaf4f947ULL},
    {"first stock candidate registry check and false branch",0xe3f7e5,0xd,0x251d3978926b42ccULL},
    {"stock candidate registry lookup by definition name",0xe84e50,0x58,0x1b946012fa074ef3ULL},
    {"invalidate-single-melee-command-queue registration",0x167f10,0x50,0x2d06580adb477d7aULL},
    {"invalidate the named command on the resolved actor",meleeClearOne,0xbe,0x72071a69b45ffd11ULL},
    {"melee-debug-text-file-line-fail registration",0x165450,0x50,0x176899b3bedad5b1ULL},
    {"stock melee predicate failure reads expression, file and line",0xe68170,0xab,0x91649b924731f2a0ULL}
};
struct Pin {std::uintptr_t at; std::uint64_t hash; const char* name{};};
inline constexpr std::uintptr_t controllerVelocity=0x1d379f0;
inline constexpr std::uintptr_t npcDealFlameDamage=0x634770,flameSubmitReturn=0x634851;
inline constexpr std::uintptr_t submitDamageEvent=0x3951f0,nearFlameSubmitReturn=0x360183,groundFlameSubmitReturn=0x3603de;
inline constexpr std::uintptr_t explosionAttackTable=0x2b44518;
inline constexpr std::uintptr_t enemyDamageDispatch=0x395360;
inline constexpr std::uintptr_t singleBulletDispatchCall=0x11a0aee;
inline constexpr std::uintptr_t npcTakeDamage=0x64ca50;
inline constexpr std::uintptr_t positionalHitReturn=0x64cc98;
inline constexpr std::uintptr_t objectLocator=0xd45510;
inline constexpr std::uintptr_t worldClockMultiplier=0x423f00;
inline constexpr std::uintptr_t gameClockNow=0xd3afb0;
inline constexpr std::uintptr_t playerHealth=0xc91b40;
inline constexpr std::uintptr_t playerTakeDamage=0xca8910;
inline constexpr std::uintptr_t buddyPathUpdateCall=0xb0ed33;
inline constexpr std::uintptr_t buddyPathUpdate=0xb107a0;
inline constexpr std::uintptr_t playerPathUpdateCall=0xb0ed3b;
inline constexpr std::uintptr_t playerPathUpdate=0xb123f0;
inline constexpr std::uintptr_t cameraHudQueryCall=0x824db2;
inline constexpr std::uintptr_t cameraHudQuery=0xf7a730;
inline constexpr std::uintptr_t conditionalHudCleanupCall=0xf7b71e;
inline constexpr std::uintptr_t playerDestroyCall=0xd99dbf, playerDestroy=0xd997d0;
inline constexpr std::uintptr_t destroyHudDispatch=0xd999d7, destroyHudReturn=0xd999e3;
inline constexpr std::uintptr_t sharedHudHandle=0x955a728;
inline constexpr std::uintptr_t hudCleanup=0x1f21570;
inline constexpr std::uintptr_t promptReceiverCall=0x87e2a9;
inline constexpr std::uintptr_t promptReceiver=0x1f21500;
inline constexpr std::uintptr_t promptDispatch=0x87e2b6;
inline constexpr std::uintptr_t promptSkip=0x87e2e9;
inline constexpr std::uintptr_t actorLookupCompare=0xe52000;
inline constexpr std::uintptr_t actorLookupNext=0xe52006;
inline constexpr std::uintptr_t layerPlaybackDispatch=0x1880412;
inline constexpr std::uintptr_t layerQueryFalse=0x188042a;
inline constexpr std::uintptr_t widgetFirstChildCall=0x1e544e4;
inline constexpr std::uintptr_t widgetFirstChild=0x1340b10;
inline constexpr std::uintptr_t attachmentCall=0xdbb2bb;
inline constexpr std::uintptr_t attachments=0x1ceb380;
inline constexpr std::uintptr_t modelJoint=0x1353e10;
inline constexpr std::uintptr_t worldJoint=0x1353b80;
inline constexpr std::uintptr_t frameCall=0x2bb67b;
inline constexpr std::uintptr_t frameCallee=0x1d065e0;
inline constexpr std::uintptr_t nameCall=0xdb0093;
inline constexpr std::uintptr_t initNameCall=0xdb19f9;
inline constexpr std::uintptr_t seatNames=0xdb19c5;
inline constexpr std::uintptr_t nameCallee=0x1342320;
inline constexpr std::uintptr_t firstHub=0x104ce50;
inline constexpr std::uintptr_t storeHub=0x104be10;
inline constexpr std::uintptr_t scriptStoreHub=0x1050595;
inline constexpr std::uintptr_t cloudDirectA=0x5a10b2,cloudDirectB=0x5a13c7,cloudDirectC=0x11b49e5;
inline constexpr std::uintptr_t cloudStartA=0x5a119a,cloudStartB=0x5a14a8;
inline constexpr std::uintptr_t worldCloud=0x11b4c30;
inline constexpr std::uintptr_t startCloud=0x11b3f70;
inline constexpr std::uintptr_t cloudResource=0x1357770;
inline constexpr std::uintptr_t cloudLifetime=0x11b4d50;
inline constexpr std::uintptr_t setRoot=0x1dc93c0;
inline constexpr std::uintptr_t infectedNavigationStep=0x1d4ed90;
inline constexpr std::uintptr_t killProcessTree=0x13414c0;
inline constexpr std::uintptr_t retireHandle=0x1341480;
inline constexpr std::uintptr_t widgetFind=0x1e51810;
inline constexpr std::uintptr_t taskSelect=0x1b73b10;
inline constexpr std::uintptr_t findDefinition=0x1c31df0;
inline constexpr std::uintptr_t setRunInfo=0x104c440;
inline constexpr std::uintptr_t setDifficulty=0x424240;
inline constexpr std::uintptr_t currentSymbol=0xd64710;
inline constexpr std::uintptr_t broadcast=0x1650830;
inline constexpr std::uintptr_t scriptInHub=0x104fc60;
inline constexpr std::uintptr_t scriptPaused=0xd542f0;
inline constexpr std::uintptr_t spawnRegistration=0xdc22e9;
inline constexpr std::uintptr_t spawnOptions=0xdc248b;
inline constexpr std::uintptr_t slotFromSpawn=0xdc2306;
inline constexpr std::uintptr_t nameArgs=0xdb007d;
inline constexpr std::uintptr_t readFocus=0x1b3e830;
inline constexpr std::uintptr_t takeFocus=0x1ffa270;
inline constexpr std::uintptr_t cameraAssist=0x824940;
inline constexpr std::uintptr_t assistCall=0x81f2b8;
inline constexpr std::uintptr_t pickCamera=0xc5d7c0;
inline constexpr std::uintptr_t addListener=0x1a52c90;
inline constexpr std::uintptr_t removeListener=0x1a53630;
inline constexpr std::uintptr_t addListenerCall=0x1e5f028;
inline constexpr std::uintptr_t removeListenerTail=0x1e5f1e1;
inline constexpr std::uintptr_t listenerOwnerStore=0x1e5f00c;
inline constexpr std::uintptr_t listenerNode=0x380a398;
inline constexpr Pin pins[]={
    {controllerVelocity,0xa64132b13612bf2dULL,"controllerVelocity"},
    {enemyDamageDispatch,0x939e11d427358fe3ULL,"enemyDamageDispatch"},
    {singleBulletDispatchCall,0x42d80d5826f6354bULL,"singleBulletDispatchCall"},
    {npcTakeDamage,0xf3c662e8587cc093ULL,"npcTakeDamage"},
    {objectLocator,0x488276f111f51d31ULL,"objectLocator"},
    {worldClockMultiplier,0x465ac3e49d3cfadeULL,"worldClockMultiplier"},
    {gameClockNow,0x63da9e6f9806db2bULL,"gameClockNow"},
    {playerHealth,0x6fda10fb8c949186ULL,"playerHealth"},
    {playerTakeDamage,0x031f7f45bccea3bdULL,"playerTakeDamage"},
    {buddyPathUpdateCall,0x0dacff2fe7864448ULL,"buddyPathUpdateCall"},
    {buddyPathUpdate,0x16e373f7cb47c481ULL,"buddyPathUpdate"},
    {playerPathUpdateCall,0xc682394092aed1cfULL,"playerPathUpdateCall"},
    {playerPathUpdate,0x762f6d54ae161357ULL,"playerPathUpdate"},
    {cameraHudQueryCall,0x0f57bb02dfb31bf5ULL,"cameraHudQueryCall"},
    {cameraHudQuery,0x2acd539c67062037ULL,"cameraHudQuery"},
    {conditionalHudCleanupCall,0x834e905282953932ULL,"conditionalHudCleanupCall"},
    {playerDestroyCall,0x1ce9640f2ab5885aULL,"playerDestroyCall"},
    {playerDestroy,0x712a6ad2c005bd32ULL,"playerDestroy"},
    {destroyHudDispatch,0x1acfe1953d71dfa1ULL,"destroyHudDispatch"},
    {hudCleanup,0x0bb20d549d04b2beULL,"hudCleanup"},
    {promptReceiverCall,0xf4fc4be4201a084eULL,"promptReceiverCall"},
    {promptReceiver,0x05c3d17f82e99b97ULL,"promptReceiver"},
    {promptDispatch,0x269ff27ff885bd64ULL,"promptDispatch"},
    {promptSkip,0x887ca64d66139391ULL,"promptSkip"},
    {actorLookupCompare,0x72196c536f267c30ULL,"actorLookupCompare"},
    {actorLookupNext,0xde8e7cd4045fcc35ULL,"actorLookupNext"},
    {0x1880400,0x4dc04d2e9d48f3bdULL,"0x1880400"}, // Layer and current playback lookups
    {layerPlaybackDispatch,0x27eb74415c8c1a25ULL,"layerPlaybackDispatch"},
    {layerQueryFalse,0x7cff16d5ec36516cULL,"layerQueryFalse"},
    {widgetFirstChildCall,0x548c84903307c252ULL,"widgetFirstChildCall"},
    {widgetFirstChild,0xebb577a27b4ebea7ULL,"widgetFirstChild"},
    {attachmentCall,0xc80a2de285d69175ULL,"attachmentCall"},
    {attachments,0x693afc7d03b65582ULL,"attachments"},
    {modelJoint,0xb90a5a52e9fdd0caULL,"modelJoint"},
    {worldJoint,0xb7227852e86092d4ULL,"worldJoint"},
    {frameCall,0x7177dda6216709b4ULL,"frameCall"},
    {frameCallee,0x7a2e0b0887703473ULL,"frameCallee"},
    {nameCall,0x9464a20105a2c595ULL,"nameCall"},
    {initNameCall,0x848a40d667c6cae5ULL,"initNameCall"},
    {seatNames,0x85ef1546d61395f1ULL,"seatNames"},
    {nameCallee,0x32c3188333e252ecULL,"nameCallee"},
    {firstHub,0x3dae458ca676990bULL,"firstHub"},
    {storeHub,0x52bafe594efcecf2ULL,"storeHub"},
    {scriptStoreHub,0x6ecac15b010ebd1fULL,"scriptStoreHub"},
    {0x5a1020,0xa36069d4423d90cbULL,"cloudSourceA"},
    {0x5a1335,0x777085d2e8b65224ULL,"cloudSourceB"},
    {0x11b4914,0x93f65eceb1bcda9bULL,"cloudSourceC"},
    {cloudDirectA-5,0xbde598885db9ff06ULL,"cloudDirectA"},
    {cloudDirectB-5,0x43138b538cbf8fa5ULL,"cloudDirectB"},
    {cloudDirectC-5,0x99618da46cf0e95dULL,"cloudDirectC"},
    {cloudStartA-5,0x2279362e5ac2d40fULL,"cloudStartA"},
    {cloudStartB-5,0x01d257c55f260d72ULL,"cloudStartB"},
    {worldCloud,0xab8c76944cc1e786ULL,"worldCloud"},
    {startCloud,0x1b7104053d34a71fULL,"startCloud"},
    {cloudResource,0x526afecb6a35f140ULL,"cloudResource"},
    {cloudLifetime,0xfbae3e0a6ac2eefULL,"cloudLifetime"},
    {setRoot,0xd876ce32c60310f9ULL,"setRoot"},
    {infectedNavigationStep,0xa7c6a58a9bd87134ULL,"infectedNavigationStep"},
    {0x1d59828,0x1e2e1ade18b549f8ULL,"0x1d59828"}, // navigation caller consumes the returned world locator
    {0x1d5987f,0xfa19e1d055466b26ULL,"0x1d5987f"}, // caller's locator-valid flag
    {killProcessTree,0x3895c2cbe7d92595ULL,"killProcessTree"},
    {retireHandle,0xecd5a4b78809947dULL,"retireHandle"},
    {widgetFind,0xb80cb8dc81d115e4ULL,"widgetFind"},
    {taskSelect,0x35594c143e8c4767ULL,"taskSelect"},
    {findDefinition,0x8e15c01b112a67cbULL,"findDefinition"},
    {setRunInfo,0x900b26d9f4f02d9aULL,"setRunInfo"},
    {setDifficulty,0xa4a6ebc0c18ae7f9ULL,"setDifficulty"},
    {currentSymbol,0x1e1928617b184694ULL,"currentSymbol"},
    {broadcast,0xb6be265e4bf38af1ULL,"broadcast"},
    {scriptInHub,0xcfea16fa2062b633ULL,"scriptInHub"},
    {scriptPaused,0x1e7c9beb1225ea69ULL,"scriptPaused"},
    {spawnRegistration,0x603facf49695b57dULL,"spawnRegistration"},
    {spawnOptions,0xe004795763b99b2aULL,"spawnOptions"},
    {slotFromSpawn,0x6332f54787afcfa4ULL,"slotFromSpawn"},
    {nameArgs,0xbbd787e4bcd70489ULL,"nameArgs"},
    {readFocus,0x6a9e83eb559ccc5aULL,"readFocus"},
    {takeFocus,0x7699b3e372b6c0bfULL,"takeFocus"},
    {cameraAssist,0x354ccb3471b67d51ULL,"cameraAssist"},
    {assistCall,0x7d0222e6b03b6439ULL,"assistCall"},
    {pickCamera,0x7453f39e7bcaae5aULL,"pickCamera"},
    {addListener,0x302125ab6e6069f7ULL,"addListener"},
    {removeListener,0x42064fd1ccd376fcULL,"removeListener"},
    {addListenerCall,0x4c3f035774c92a25ULL,"addListenerCall"},
    {removeListenerTail,0x58d470317bc70c70ULL,"removeListenerTail"},
    {listenerOwnerStore,0x63521d22868006feULL,"listenerOwnerStore"},
};
inline bool Matches(std::uintptr_t base, Pin p) {
    return pin_match::Matches(base,{p.name,p.at,32,p.hash});
}
}

namespace standalone::stun_finder_pins {
inline constexpr pin_match::Pin Finder{"physical target finder",0xec4fb0,1439,0x28f1e36d784e77a2ULL};
inline constexpr pin_match::Pin Selector{"physical controller target selection",0xec6aa0,0x154,0xfd6cc7c5ee447669ULL};
inline constexpr pin_match::Pin ObjectFilter{"finder object type test",0x4fb010,0x2d,0x2bd7c35026ad83f1ULL};
// Verified direct edges in tools/evidence/replay_signed_wound_stun.py.
inline constexpr unsigned Participant=0xec5e17,CachedVeto=0xec6af3,WinnerCopy=0xec6b7a;
inline constexpr unsigned ParticipantTarget=0xedcb90,CachedVetoTarget=0xedc400,WinnerCopyTarget=0xe36eb0;
inline constexpr unsigned CommandBegin=0xed04aa,StrikeCall=0xed0789,CommandEnd=0xed08fb;
inline constexpr unsigned QueryHandleRead=0xec6b8c;
inline constexpr std::array<unsigned,5> EarlySites{0xec4ffa,0xec5027,0xec5034,0xec5054,0xec5092};
}

namespace standalone::retail {
namespace door {
inline constexpr pin_match::Pin PlayerOpen{"TW player door interaction",0xb63250,32,0x50d16aed0ab1f7f0ULL};
inline constexpr pin_match::Pin Remap{"player animation leaf remap",0x1444d80,46,0x69b10307a90deb89ULL};
inline constexpr pin_match::Pin AnalogOpen{"analog door open-event method",0x358310,32,0x6775be147c6d619dULL};
inline constexpr pin_match::Pin IsOpen{"registered is-door-open? typed predicate",0x35c9e0,0x45,0x486afebe9a6c7667ULL};
inline constexpr pin_match::Pin Box{"new-boxed-value",0xd52500,40,0x2170a839ff9fc9ebULL};
inline constexpr std::array Required{PlayerOpen,Remap,AnalogOpen,IsOpen,Box,human_melee::ActorAsset,
    pin_match::Pin{"named world object",breakable::Object,0x87,0x94d47c208ab0464aULL},
    pin_match::Pin{"script send-event",0x16528f0,0xc1,0x775fa70e4e3418f4ULL}};
}
}
namespace standalone::retail::game_input {
inline constexpr std::array Pins{
    pin_match::Pin{"game window input",0x19e2240,1662,0x95de5432e3362b9aULL},
    pin_match::Pin{"game input packet call",0x19e239f,5,0x4410185f07359f86ULL},
    pin_match::Pin{"game input packet",0x19e04e0,223,0xe5572241c7603208ULL}};
}
namespace standalone::retail::voice_wheel {
inline constexpr unsigned PivotAs=0x2003220,ScalePs=0x2003770,ReadPivotSs=0x20025d0,PivotSs=0x20032b0,Tint=0x1e5cbe0;
inline constexpr std::array Pins{
    pin_match::Pin{"widget anchored position",PivotAs,48,0x5001d8b8a81bfdd6ULL},
    pin_match::Pin{"widget scale",ScalePs,48,0xc2e606de0d5b6580ULL},
    pin_match::Pin{"widget screen position read",ReadPivotSs,48,0x1b697dc235bee2a1ULL},
    pin_match::Pin{"widget screen position",PivotSs,48,0x2e2de7a1084e6a57ULL},
    pin_match::Pin{"widget tint",Tint,48,0xd3def8e5c347c616ULL},
    pin_match::Pin{"widget creation",0x1e4f220,48,0xc68db29a8a0b7441ULL}};
}
namespace standalone::retail::run_gear {
inline constexpr std::array Pins{
    pin_match::Pin{"player item count",0xcb1990,47,0x8dab4cf21b13c99cULL},
    pin_match::Pin{"player item at",0xcb1950,56,0x1817e4a174498fb2ULL},
    pin_match::Pin{"player item amount",0xcb1910,49,0xf74ddf5db91c20d5ULL}};
}
namespace standalone::retail::camera_history {
// Exact entry bytes from the project's camera input and mouse fixtures.
inline constexpr pin_match::Pin Look{"effective look command",0x158fae0,16,0xa01af66ba6098ff4ULL};
inline constexpr pin_match::Pin Block{"normal camera no input",0x1fc72f0,16,0xfe6cf8993e3e69ebULL};
inline constexpr pin_match::Pin Steer{"normal camera turn",0x1fc4f90,16,0xce42b02a5c08e362ULL};
inline constexpr pin_match::Pin Mouse{"aim mouse turn",0x162a9f0,16,0x8e0da3b093b982c6ULL};
inline constexpr std::array Pins{Look,Block,Steer,Mouse};
}
namespace standalone::retail::impact {
inline constexpr std::array Pins{
    pin_match::Pin{"shake registration",0x7fce0,0x50,0xf8a126e7be91d0feULL},
    pin_match::Pin{"shake VM bridge",0x409cf0,0x19c,0x7a15e6e195bec677ULL},
    pin_match::Pin{"rumble registration",0x21f680,0x50,0x998b3b889ad989d2ULL},
    pin_match::Pin{"pad zero and rumble call",0x1b777b0,0xc1,0xfbf444dd010d0578ULL},
    pin_match::Pin{"nested frame invocation",0x13568c8,0x30,0xe133c06aa1805988ULL},
    pin_match::Pin{"hit controller or fallback",0xb7f1ff,0x40,0xc26b1d1e37c548ccULL},
    pin_match::Pin{"impact shake",0xaea820,0xd5,0x81094be99c287f53ULL},
    pin_match::Pin{"shake slot identity",0x1f22420,0x54,0xfbdadb947692c3a6ULL},
    pin_match::Pin{"apply shake",0x1f24640,0x25b,0x3b8528fdfbd403c7ULL},
    pin_match::Pin{"individual contribution",0x1f22750,0x77,0xa1ff1367c55ffe51ULL},
    pin_match::Pin{"assist axes",0x8249c4,0x137,0x862da634cb506cd7ULL},
    pin_match::Pin{"assist input",0x81f260,0x5d,0x3d0039488b0d61c7ULL},
    pin_match::Pin{"assist stick",0x8250c8,0x16,0x17cb75f08275fb8bULL},
    pin_match::Pin{"lens read",0x1692820,0x26,0x32a1c1c3a30aa779ULL},
};
}
namespace standalone::retail::voice_rows {
inline constexpr pin_match::Pin Event{"VOX event definition",0x32dbf0,50,0xd54349c838888620ULL};
inline constexpr pin_match::Pin Character{"VOX character row",0x32b720,64,0x5a8481bdd9e8d20bULL};
inline constexpr pin_match::Pin Dispatch{"VOX queue dispatch",0x333fd3,27,0x9b6d261c5de2ab5eULL};
inline constexpr std::array Pins{Event,Character,Dispatch};
}
namespace standalone::retail::speech {
enum Site : unsigned {
    Script, NoSpeaker, AiApproach, Manager, ManagerReturn, Route, Pending, Allocate, Enqueue, Process, Role, SpeakerGate, ProcessExit, Select, SelectorGate, Map, Row, Range, Value, Exists, Single, Merged, Best, SelectionExit, Vox, Bank, Character, VoxReturn, Result, Take, Start, Interrupt, Stop, End, Subtitle, ExactCharacter, ExactResult
};
inline constexpr std::array Pins{
    pin_match::Pin{"rescue speech Script",0x31ce50,16,0xe14599cd9585109cULL},
    pin_match::Pin{"rescue speech NoSpeaker",0x31cfbb,16,0x74a3779e119a2ee9ULL},
    pin_match::Pin{"rescue speech AiApproach",0x710fb2,16,0x111f6a7665819024ULL},
    pin_match::Pin{"rescue speech Manager",0x319b10,16,0xa4e5becdf1756227ULL},
    pin_match::Pin{"rescue speech ManagerReturn",0x319d06,16,0xe3a39db2db07aa37ULL},
    pin_match::Pin{"rescue speech Route",0x31a160,16,0x48fac62f13027b4aULL},
    pin_match::Pin{"rescue speech Pending",0x31a3ec,16,0xafb4b0bacf25b36dULL},
    pin_match::Pin{"rescue speech Allocate",0x31a4ce,16,0x1a6217ede36a6a6bULL},
    pin_match::Pin{"rescue speech Enqueue",0x31a627,16,0x40ee834e6d136b2fULL},
    pin_match::Pin{"rescue speech Process",0x317ee0,16,0x48fac62f13027b4aULL},
    pin_match::Pin{"rescue speech Role",0x317f4a,16,0x64544d5b96f833c9ULL},
    pin_match::Pin{"rescue speech SpeakerGate",0x317f9b,16,0xe52cfc6aea76109aULL},
    pin_match::Pin{"rescue speech ProcessExit",0x318090,16,0xd1ea19130a9b2651ULL},
    pin_match::Pin{"rescue speech Select",0x3180c0,16,0xc3acfddf612200c0ULL},
    pin_match::Pin{"rescue speech SelectorGate",0x31815e,16,0x278dea8b533e2efaULL},
    pin_match::Pin{"rescue speech Map",0x3164c2,16,0x6d60720efab5a575ULL},
    pin_match::Pin{"rescue speech Row",0x1bdf371,16,0x8dded3cd630c0620ULL},
    pin_match::Pin{"rescue speech Range",0x1bdf75d,16,0xf637c89ca93f51a2ULL},
    pin_match::Pin{"rescue speech Value",0x1bdf7dd,16,0x6669c0b1c0284902ULL},
    pin_match::Pin{"rescue speech Exists",0x1bdf9d6,16,0x2742646e1f1a553bULL},
    pin_match::Pin{"rescue speech Single",0x316608,16,0x8464651d4c2f369eULL},
    pin_match::Pin{"rescue speech Merged",0x316825,16,0xf4f71af2f5b4a128ULL},
    pin_match::Pin{"rescue speech Best",0x3181aa,16,0x7691d2ac98649130ULL},
    pin_match::Pin{"rescue speech SelectionExit",0x31884e,16,0x2037a7d50bc4c98aULL},
    pin_match::Pin{"rescue speech Vox",0x32f820,16,0x13ef71227231fdbaULL},
    pin_match::Pin{"rescue speech Bank",0x32b7ec,16,0x7ae88d08a964bb29ULL},
    pin_match::Pin{"rescue speech Character",0x330504,16,0xfe424027b955ed97ULL},
    pin_match::Pin{"rescue speech VoxReturn",0x32f8cf,16,0x6f061ac480164d8eULL},
    pin_match::Pin{"rescue speech Result",0x330e2e,16,0x180826413f4727f7ULL},
    pin_match::Pin{"rescue speech Take",0x331620,16,0x622dfbddcacfe5b9ULL},
    pin_match::Pin{"rescue speech Start",0x324f0f,16,0x476aaaa05ef5c865ULL},
    pin_match::Pin{"rescue speech Interrupt",0x32cec0,16,0xd2f2e723d42f86ccULL},
    pin_match::Pin{"rescue speech Stop",0x3372d0,16,0xaf5f1a295f68d493ULL},
    pin_match::Pin{"rescue speech End",0x325992,16,0x174fdc2831ae45e0ULL},
    pin_match::Pin{"rescue speech Subtitle",0x153ea30,16,0xcec41c453048c572ULL},
    pin_match::Pin{"VOX exact row",0x3310ad,16,0x71d2170befe6ddc9ULL},
    pin_match::Pin{"VOX exact result",0x3315db,16,0x8b580ed0b9c52e9dULL},
};
}

namespace standalone::retail::bite {
inline constexpr std::array Pins{
    pin_match::Pin{"live dispatch to eligibility",0xee10eb,5,0xdf34f2562101d1c0ULL},
    pin_match::Pin{"eligibility defender death test",0xef9236,6,0x895257d7e0a2ed16ULL},
    pin_match::Pin{"eligibility script evaluation",0xef9965,5,0x1978c7fcf2cbb490ULL},
    pin_match::Pin{"character health registration",0x1672f0,32,0x40d4b6f389cd4fbdULL},
    pin_match::Pin{"character health getter",0xe6f650,40,0xacb74e76950a81b0ULL}
};
inline constexpr std::uintptr_t HealthBinding=0x4127ca0;
inline constexpr auto EligibilityReturn=Pins[0].rva+Pins[0].size;
inline constexpr auto DeathReturn=Pins[1].rva+Pins[1].size;
}

namespace standalone::retail::shield {
// player-end-meatshield. The registered wrapper resolves the physical player,
// loads its shield controller and calls the controller's end method.
inline constexpr std::uintptr_t EndSymbol=0x169b5d,End=0xe77660,PhysicalPlayer=0xdabea0;
inline constexpr pin_match::Pin EndDispatch{"player-end-meatshield dispatch",End+9,31,0x626570c9f74be058ULL};
inline constexpr pin_match::Pin Pins[]{
    {"shield player test",0xe80330,42,0x01043f597f324e68ULL},
    {"shield player identity",0xe776a0,118,0x890d6f79817772d3ULL},
    {"shield NPC test",0xe802a0,9,0xbd4efe0b76e9a931ULL},
    {"shield presence from held actor",0xeaa720,24,0x2ea95dffeb1e24a2ULL},
    {"shield two handles",0xea9e80,128,0x159c750fe962cd3cULL},
    {"held actor id",0x304790,14,0x369c082fac52d23cULL},
    {"human shield conditions",0x4d22a0,313,0xfa2f5c050b26a666ULL},
    {"human active attack",0x4d1cc0,33,0x4bdf129177db03daULL},
    {"human current action handle",0x623810,43,0xc5bfc72874cb7e39ULL},
    {"attack definition",0xede220,12,0xb91b56ddc6588f10ULL},
    {"definition revision test",0x1574bc0,63,0x227a896db5cf463cULL},
    {"single player count",0x3ab4f0,6,0x31b5d0af35a4361fULL},
    {"player registry",0xda90a0,154,0x46efcf43432386cbULL},
    {"game service",0x1270a80,14,0xa5a5ddf8cfb071fcULL},
    {"shield physical player",0xdabea0,135,0x5987fea7657ee89fULL},
};
}
