#pragma once
// Method6 r30: infected grab stages started on controlled copies like attack stages (r29: grab lunges never played on P2, so
// P2's copies looked open to front grabs and P2 was never grabbed). Wind-up/lunge (tell, tell-idle, swing), the grab
// connecting (enter/intro) and the struggle itself. Never the outcome: -success-* (the player wins) comes from that
// player's own move; -finisher (the zombie wins) is never started on a copy. Generated from the SID base names.
#include <algorithm>
#include <array>
#include <cstdint>
namespace nr_enemy::interaction {
inline constexpr std::array<std::uint64_t,22> GrabMoves{
    0x16c02bae5d8b3108ULL /* npc-infected-crawler-back-standing-struggle-enter */,
    0x1a0dc09c5c69c980ULL /* npc-infected-crawler-standing-struggle-swing */,
    0x2c2148bb41be6b7eULL /* npc-infected-standing-struggle-tell */,
    0x4bbc569803db42f7ULL /* npc-infected-back-standing-struggle-enter */,
    0x5338de5a78a316a6ULL /* npc-infected-standing-struggle */,
    0x67c90880aef3cf14ULL /* npc-infected-shambler-standing-struggle-swing */,
    0x68c69550039c704dULL /* npc-infected-crawler-front-standing-struggle */,
    0x6f5d7d52d1556fa4ULL /* npc-infected-runner-front-standing-struggle-intro */,
    0x714700d5cfcec424ULL /* npc-infected-contextual-struggle-swing */,
    0x76883cbce76ce9dbULL /* npc-infected-wall-standing-struggle */,
    0x8925be554133dbf7ULL /* npc-infected-low-cover-standing-struggle */,
    0x89b6b22c5ea7a537ULL /* npc-infected-stalker-front-standing-struggle-tell */,
    0x8ee84c65a2165906ULL /* npc-infected-crawler-front-standing-struggle-enter */,
    0x8f5f473974727195ULL /* npc-infected-standing-struggle-swing */,
    0x90f3c142ace354a7ULL /* npc-infected-crawler-back-standing-struggle */,
    0x914b8dd8bbc228ddULL /* npc-infected-contextual-struggle-tell */,
    0x9d0b2edb8be2bb43ULL /* npc-infected-front-standing-struggle-enter */,
    0xacc45c6c65e7f42bULL /* npc-infected-standing-struggle-tell-to1 */,
    0xbb45674a7b532b23ULL /* npc-infected-shambler-standing-struggle */,
    0xc9d58241e8868cbfULL /* npc-infected-standing-struggle-tell-idle */,
    0xe4a34875b245270dULL /* npc-infected-shambler-standing-struggle-tell */,
    0xea6f79b8175ab789ULL /* npc-infected-crawler-standing-struggle-tell */
};
// Stages that mean the grab has connected: started even while the copy is still busy with its lunge.
inline constexpr std::array<std::uint64_t,11> GrabConnects{
    0x16c02bae5d8b3108ULL,
    0x4bbc569803db42f7ULL,
    0x5338de5a78a316a6ULL,
    0x68c69550039c704dULL,
    0x6f5d7d52d1556fa4ULL,
    0x76883cbce76ce9dbULL,
    0x8925be554133dbf7ULL,
    0x8ee84c65a2165906ULL,
    0x90f3c142ace354a7ULL,
    0x9d0b2edb8be2bb43ULL,
    0xbb45674a7b532b23ULL
};
// r31: the player wins the struggle (reported by the grabbed player's PC; the zombie-wins finisher is never replayed).
inline constexpr std::array<std::uint64_t,9> GrabSuccesses{
    0x3396ebf47f42ebceULL /* npc-infected-crawler-front-struggle-success */,
    0x3f7e581ba092371dULL /* npc-infected-shambler-standing-struggle-success */,
    0x625112e93f953346ULL /* npc-infected-wall-standing-struggle-success-abby */,
    0x77d513f986eac2b4ULL /* npc-infected-standing-struggle-success-ellie */,
    0x892e5bee8de8c86aULL /* npc-infected-low-cover-standing-struggle-success-abby */,
    0xbbf1ea22d682d7d1ULL /* npc-infected-standing-struggle-success-abby */,
    0xc4cd7675820348f9ULL /* npc-infected-low-cover-standing-struggle-success-ellie */,
    0xe58fde479d823fbdULL /* npc-infected-wall-standing-struggle-success-ellie */,
    0xe913951b4ed82b70ULL /* npc-infected-crawler-back-struggle-success */
};
inline bool GrabSuccess(std::uint64_t sid){return std::binary_search(GrabSuccesses.begin(),GrabSuccesses.end(),sid);}
// r31: stages the grabbed player's PC reports to the host (the grab connecting, the struggle, the player winning).
inline bool GrabReported(std::uint64_t sid);
inline bool GrabMove(std::uint64_t sid){return std::binary_search(GrabMoves.begin(),GrabMoves.end(),sid);}
inline bool GrabConnect(std::uint64_t sid){return std::find(GrabConnects.begin(),GrabConnects.end(),sid)!=GrabConnects.end();}
inline bool GrabReported(std::uint64_t sid){return GrabConnect(sid)||GrabSuccess(sid);}
}
