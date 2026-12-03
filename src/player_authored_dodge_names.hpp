#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace standalone::r97_melee {
// Retail one-character contextual evasions beyond the original signed action catalogue.
// Each uses an authored dodge clip and selects the hostile contextual-dodge-npc target.
inline constexpr std::array<std::uint64_t,122> AdditionalContextualDodges{{
    0x069b02c0df00849cULL, // player-2h-contextual-dodge-right-leap-b
    0x069b05c0df0089b5ULL, // player-2h-contextual-dodge-right-leap-a
    0x08867d31789fde23ULL, // player-2h-contextual-dodge-back-horiz-right-c
    0x08868231789fe6a2ULL, // player-2h-contextual-dodge-back-horiz-right-d
    0x0b08f3e35113abe7ULL, // player-contextual-dodge-back-downward-left-c
    0x13ddb1e30858f5fcULL, // player-contextual-exhausted-dodge-duck-a
    0x13ddb3e30858f962ULL, // player-contextual-exhausted-dodge-duck-c
    0x13ddb4e30858fb15ULL, // player-contextual-exhausted-dodge-duck-b
    0x13f4b8101c3e261eULL, // player-2h-contextual-dodge-back-charge
    0x170cd07d12d5f7e5ULL, // player-contextual-exhausted-dodge-front-charge
    0x17211918b9aeadd2ULL, // player-2h-contextual-dodge-right-upward-right-b
    0x17e04e9089554545ULL, // player-contextual-exhausted-dodge-left-charge
    0x1c587bee2f5dfd6cULL, // player-contextual-dodge-right-charge
    0x1c99af4060871ccdULL, // player-2h-contextual-dodge-right-charge
    0x1ef7eb18ecf1e4bcULL, // player-2h-contextual-dodge-left-charge
    0x21cae83d8a89ad3cULL, // player-contextual-exhausted-dodge-back-contextual-DEBUG-ALL
    0x26cd6df30e9bd11cULL, // player-contextual-exhausted-dodge-right-upward-right-a
    0x26cd6ff30e9bd482ULL, // player-contextual-exhausted-dodge-right-upward-right-c
    0x26cd70f30e9bd635ULL, // player-contextual-exhausted-dodge-right-upward-right-b
    0x27f5bd3716c94c7eULL, // player-contextual-dodge-back-downward-right-e
    0x27f5be3716c94e31ULL, // player-contextual-dodge-back-downward-right-d
    0x2ab8f1074f21974cULL, // player-2h-contextual-dodge-front-leap
    0x2d29b5c45ed6f66fULL, // player-contextual-dodge-left-charge
    0x30f0b1d3f099f307ULL, // player-contextual-exhausted-dodge-back-charge
    0x311311b1bd7dbdc6ULL, // player-contextual-dodge-forward-horiz-left-right-c
    0x311312b1bd7dbf79ULL, // player-contextual-dodge-forward-horiz-left-right-b
    0x311314b1bd7dc2dfULL, // player-contextual-dodge-forward-horiz-left-right-d
    0x41f335966eac8884ULL, // player-contextual-dodge-right-leap-a
    0x41f338966eac8d9dULL, // player-contextual-dodge-right-leap-b
    0x4465b55a53a5753fULL, // player-2h-contextual-dodge-left-horiz-left-b
    0x46b5944d86ef0bb8ULL, // player-contextual-exhausted-dodge-forward-horiz-left-right-c
    0x46b5954d86ef0d6bULL, // player-contextual-exhausted-dodge-forward-horiz-left-right-b
    0x46b5964d86ef0f1eULL, // player-contextual-exhausted-dodge-forward-horiz-left-right-a
    0x46b59b4d86ef179dULL, // player-contextual-exhausted-dodge-forward-horiz-left-right-d
    0x473dab401f6de603ULL, // player-2h-contextual-dodge-right-horiz-left-a
    0x4744b464fff73e67ULL, // player-contextual-exhausted-dodge-left-upward-right-a
    0x4be9d639c7bdcab2ULL, // player-2h-contextual-dodge-front-charge
    0x50fd09045e17869aULL, // player-contextual-exhausted-dodge-right-charge
    0x5450f6a6b6c675dcULL, // player-contextual-exhausted-dodge-back-upward-right-b
    0x5450f9a6b6c67af5ULL, // player-contextual-exhausted-dodge-back-upward-right-a
    0x546ddd8e7c4ec680ULL, // player-2h-contextual-dodge-right-downward-right-c
    0x546dde8e7c4ec833ULL, // player-2h-contextual-dodge-right-downward-right-b
    0x546ddf8e7c4ec9e6ULL, // player-2h-contextual-dodge-right-downward-right-a
    0x558dfebc69171cd8ULL, // player-2h-contextual-dodge-back-leap
    0x5c9356b99ac26963ULL, // player-2h-contextual-dodge-back-downward-right-c
    0x5c9358b99ac26cc9ULL, // player-2h-contextual-dodge-back-downward-right-a
    0x5d900eb206de7e46ULL, // player-2h-contextual-dodge-back-downward-left-c
    0x5d900fb206de7ff9ULL, // player-2h-contextual-dodge-back-downward-left-b
    0x5db7b16355fbb31dULL, // player-2h-contextual-dodge-left-downward-right-c
    0x5f57d94285eff5e6ULL, // player-contextual-dodge-left-downward-right-c
    0x5f57da4285eff799ULL, // player-contextual-dodge-left-downward-right-b
    0x6095f83661fe08a0ULL, // player-2h-contextual-dodge-right-horiz-right-a
    0x6095fb3661fe0db9ULL, // player-2h-contextual-dodge-right-horiz-right-b
    0x62cff970480863fbULL, // player-2h-contextual-dodge-back-upward-left-a
    0x6484f2f364f7a8ecULL, // player-contextual-exhausted-dodge-right-horiz-right-b
    0x6484f3f364f7aa9fULL, // player-contextual-exhausted-dodge-right-horiz-right-c
    0x6484f5f364f7ae05ULL, // player-contextual-exhausted-dodge-right-horiz-right-a
    0x65eb30f412cac024ULL, // player-contextual-exhausted-dodge-back-upward-left-a
    0x65eb33f412cac53dULL, // player-contextual-exhausted-dodge-back-upward-left-b
    0x82d974bd8ac14e86ULL, // player-contextual-exhausted-dodge-right-downward-right-d
    0x82d976bd8ac151ecULL, // player-contextual-exhausted-dodge-right-downward-right-b
    0x82d979bd8ac15705ULL, // player-contextual-exhausted-dodge-right-downward-right-a
    0x8564b15b42753b62ULL, // player-2h-contextual-dodge-left-leap
    0x866ccca7309c2d9dULL, // player-contextual-exhausted-dodge-right-contextual-DEBUG-ALL
    0x88da81b077da85c8ULL, // player-2h-contextual-dodge-right-downward-left-b
    0x8b520d5a6008868dULL, // player-contextual-dodge-left-leap
    0x8cbb2edbd8be8db2ULL, // player-contextual-exhausted-dodge-left-contextual-DEBUG-ALL
    0x914c973bb6625ddbULL, // player-2h-contextual-dodge-left-horiz-right-a
    0x92fb0ae8e01ccb47ULL, // player-contextual-dodge-front-charge
    0x94120def880ba3eaULL, // player-2h-contextual-dodge-right-contextual-DEBUG-ALL
    0x95e3946fb982b8fcULL, // player-contextual-dodge-right-upward-right-c
    0x95e3956fb982baafULL, // player-contextual-dodge-right-upward-right-b
    0x95e3966fb982bc62ULL, // player-contextual-dodge-right-upward-right-a
    0x9b7a2e4a1aa576a9ULL, // player-2h-contextual-dodge-back-contextual-DEBUG-ALL
    0x9fb7a330ae9d3c6bULL, // player-contextual-exhausted-dodge-back-downward-left-a
    0x9fb7a430ae9d3e1eULL, // player-contextual-exhausted-dodge-back-downward-left-b
    0x9fb7a530ae9d3fd1ULL, // player-contextual-exhausted-dodge-back-downward-left-c
    0x9fb7a630ae9d4184ULL, // player-contextual-exhausted-dodge-back-downward-left-d
    0xa7a8397f0ce809c5ULL, // player-2h-contextual-dodge-front-contextual-DEBUG-ALL
    0xa7dbb80e4ded4a7cULL, // player-contextual-dodge-front-contextual-DEBUG-ALL
    0xa9db6b42e75590d2ULL, // player-contextual-exhausted-dodge-front-contextual-DEBUG-ALL
    0xafc9f055a52d9f5bULL, // player-contextual-dodge-back-horiz-right-d
    0xafc9f355a52da474ULL, // player-contextual-dodge-back-horiz-right-a
    0xafc9f655a52da98dULL, // player-contextual-dodge-back-horiz-right-b
    0xb068a97baf2edfdcULL, // player-contextual-dodge-left-upward-left-a
    0xb35f16b0e9fc1313ULL, // player-contextual-dodge-back-leap
    0xb8f008112405f23cULL, // player-contextual-dodge-duck-c
    0xb8f009112405f3efULL, // player-contextual-dodge-duck-b
    0xb8f00a112405f5a2ULL, // player-contextual-dodge-duck-a
    0xbf529636c7677888ULL, // player-contextual-exhausted-dodge-back-downward-right-a
    0xbf529836c7677beeULL, // player-contextual-exhausted-dodge-back-downward-right-c
    0xbf529936c7677da1ULL, // player-contextual-exhausted-dodge-back-downward-right-b
    0xbf529a36c7677f54ULL, // player-contextual-exhausted-dodge-back-downward-right-e
    0xbf529b36c7678107ULL, // player-contextual-exhausted-dodge-back-downward-right-d
    0xc14451f78b7acf38ULL, // player-contextual-exhausted-dodge-back-horiz-left-b
    0xc14452f78b7ad0ebULL, // player-contextual-exhausted-dodge-back-horiz-left-c
    0xc14454f78b7ad451ULL, // player-contextual-exhausted-dodge-back-horiz-left-a
    0xc14457f78b7ad96aULL, // player-contextual-exhausted-dodge-back-horiz-left-d
    0xc1e88e2023b35fa5ULL, // player-contextual-dodge-front-leap
    0xca7452780f8e8551ULL, // player-contextual-dodge-back-charge
    0xcfb2054be47bcd27ULL, // player-contextual-exhausted-dodge-right-upward-left-a
    0xcfb2064be47bcedaULL, // player-contextual-exhausted-dodge-right-upward-left-b
    0xd43565fccc95e2d8ULL, // player-contextual-exhausted-dodge-left-horiz-right-a
    0xd43568fccc95e7f1ULL, // player-contextual-exhausted-dodge-left-horiz-right-b
    0xda26562100345cd0ULL, // player-contextual-exhausted-dodge-left-downward-left-b
    0xda26572100345e83ULL, // player-contextual-exhausted-dodge-left-downward-left-c
    0xe21cd9c499b1ae30ULL, // player-contextual-exhausted-dodge-back-horiz-right-c
    0xe21cdac499b1afe3ULL, // player-contextual-exhausted-dodge-back-horiz-right-b
    0xe21cdbc499b1b196ULL, // player-contextual-exhausted-dodge-back-horiz-right-a
    0xe21ce0c499b1ba15ULL, // player-contextual-exhausted-dodge-back-horiz-right-d
    0xe586dbe06e06c216ULL, // player-contextual-exhausted-dodge-left-upward-left-a
    0xe96540e7c63689c6ULL, // player-contextual-dodge-back-contextual-DEBUG-ALL
    0xefe4557d34d969a7ULL, // player-contextual-dodge-right-downward-right-a
    0xefe4567d34d96b5aULL, // player-contextual-dodge-right-downward-right-b
    0xf0c12d29623a1b28ULL, // player-contextual-exhausted-dodge-left-downward-right-c
    0xf0c12e29623a1cdbULL, // player-contextual-exhausted-dodge-left-downward-right-b
    0xf0c12f29623a1e8eULL, // player-contextual-exhausted-dodge-left-downward-right-a
    0xf0c13329623a255aULL, // player-contextual-exhausted-dodge-left-downward-right-e
    0xf0c13429623a270dULL, // player-contextual-exhausted-dodge-left-downward-right-d
    0xf99c2871ae862d7bULL, // player-contextual-exhausted-dodge-left-horiz-left-a
    0xf99c2971ae862f2eULL, // player-contextual-exhausted-dodge-left-horiz-left-b
    0xf99c2a71ae8630e1ULL, // player-contextual-exhausted-dodge-left-horiz-left-c
}};
inline bool AdditionalContextualDodge(std::uint64_t name){
    return std::binary_search(AdditionalContextualDodges.begin(),AdditionalContextualDodges.end(),name);
}
}
