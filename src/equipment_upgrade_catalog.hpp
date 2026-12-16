#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
namespace standalone::equipment {
// Stock weapon-upgrades.bin. The normal *weapon-upgrade-bundles* row order is the
// bit order used by the game in every difficulty. Grounded overrides bundle effects.
// benchUpgrades is the count in the matching No Return workbench definition's
// upgrade map. Art, inventory membership and ordinary bundles alone are insufficient.
struct UpgradePlan { std::uint64_t weapon; unsigned count; std::array<std::uint64_t,5> bundles; unsigned benchUpgrades{}; };
inline constexpr std::array<UpgradePlan,44> UpgradePlans={{
    {0x06503ccfb2e00d21ULL,1,{0x4c2683c96aa8ba7aULL}}, // hammer-modern
    {0x0ea9c87d8b77f1c8ULL,2,{0x4556c46198819f37ULL,0x200e94be4fcc7473ULL}}, // shotgun-remington-pump-black
    {0x12058893db29e333ULL,1,{0x4c2683c96aa8ba7aULL}}, // baseball-bat
    {0x14a29fcb8457079cULL,1,{0x4c2683c96aa8ba7aULL}}, // machete
    {0x226cdcf298320a8cULL,5,{0xd43d62f3ec108303ULL,0xfb53b37243dbda2dULL,0xe87c93d62f4284d3ULL,0x8c778fecf75ba524ULL,0x1430303e4764895aULL},4}, // pistol-beretta
    {0x253e69372b4f0763ULL,5,{0x47e8e354bb57c9eaULL,0x1dfc250709846299ULL,0xc1c63c0320cfd8f5ULL,0xfb53b37243dbda2dULL,0x0ac7b708a0b98706ULL},3}, // bow-ellie
    {0x26d89529c712a454ULL,1,{0x4c2683c96aa8ba7aULL}}, // short-pipe
    {0x2bb2c011d62c43c8ULL,1,{0x4c2683c96aa8ba7aULL}}, // hatchet
    {0x2f1414e8345d7dd4ULL,3,{0xd43d62f3ec108303ULL,0x8a772acf9b31dfeeULL,0x8c778fecf75ba524ULL}}, // shotgun-remington-pump-ellie-npc
    {0x2fa67b1df8f2b5e1ULL,1,{0x4c2683c96aa8ba7aULL}}, // tomahawk-sp
    {0x3a149a7a0a394965ULL,3,{0xfb53b37243dbda2dULL,0xc1074ffbe7efe44bULL,0x1b1f7939520281d4ULL},3}, // pistol-xcaliber
    {0x3ba894e8fafb8c73ULL,1,{0x4c2683c96aa8ba7aULL}}, // axe-scar
    {0x403725831f1dfc41ULL,1,{0x4c2683c96aa8ba7aULL}}, // baseball-bat-metal
    {0x459791256888aa2fULL,1,{0x4c2683c96aa8ba7aULL}}, // hammer-scar
    {0x4f161d6b34db5edbULL,1,{0x4c2683c96aa8ba7aULL}}, // dagger
    {0x5970d8cb67aebceeULL,2,{0x4556c46198819f37ULL,0x200e94be4fcc7473ULL}}, // pistol-revolver-militia
    {0x6373f07d73160f61ULL,1,{0x4c2683c96aa8ba7aULL}}, // torch
    {0x6b18f8f12b2690b2ULL,3,{0x45214ead76dc0cf5ULL,0xaacfbb50a1294163ULL,0x8ece059ad360b651ULL},3}, // shotgun-baserri-over-under
    {0x6bf50128ce9b87eaULL,1,{0x4c2683c96aa8ba7aULL}}, // axe-fireman
    {0x6f9e0b5e4629587bULL,5,{0x45214ead76dc0cf5ULL,0x8c778fecf75ba524ULL,0xc1074ffbe7efe44bULL,0x8fc199542e5778c1ULL,0x69013967a5405f01ULL},4}, // rifle-vepr
    {0x70ba08b56a9b22ddULL,5,{0xd43d62f3ec108303ULL,0xfb53b37243dbda2dULL,0xe87c93d62f4284d3ULL,0x8c778fecf75ba524ULL,0x1430303e4764895aULL},4}, // pistol-glock
    {0x7850a97713aa8a2dULL,1,{0x4c2683c96aa8ba7aULL}}, // pipe-wrench
    {0x7919a42b5e526bc7ULL,1,{0x4c2683c96aa8ba7aULL}}, // crowbar
    {0x805befa5c99a31b1ULL,3,{0xfb53b37243dbda2dULL,0xc1074ffbe7efe44bULL,0xf064fc538a0e8a67ULL},3}, // crossbow
    {0x868ea3fb28c27b15ULL,3,{0xc1c63c0320cfd8f5ULL,0xfb53b37243dbda2dULL,0x0ac7b708a0b98706ULL}}, // bow-npc-ellie
    {0x8d6843d0484b5aa2ULL,1,{0x4c2683c96aa8ba7aULL}}, // lead-pipe
    {0xa0a29ec9ea2baf97ULL,2,{0x4556c46198819f37ULL,0x200e94be4fcc7473ULL}}, // rifle-bolt-m24
    {0xa30c6c79c0d90efaULL,1,{0x4c2683c96aa8ba7aULL}}, // hatchet-scar
    {0xa66f06a92d7b8ce2ULL,1,{0x4c2683c96aa8ba7aULL}}, // machete-wood
    {0xbe9124bb0b3d79c5ULL,1,{0x4c2683c96aa8ba7aULL}}, // scythe-scar
    {0xc6131876c66c6a2eULL,3,{0xd43d62f3ec108303ULL,0x8a772acf9b31dfeeULL,0x8c778fecf75ba524ULL},3}, // shotgun-remington-pump
    {0xc6afbbf38e92b34aULL,1,{0x4c2683c96aa8ba7aULL}}, // pickaxe-player
    {0xcae096b9f46d66d0ULL,1,{0x4c2683c96aa8ba7aULL}}, // two-by-four
    {0xcb677fda51f70fa2ULL,2,{0x4556c46198819f37ULL,0x200e94be4fcc7473ULL}}, // pistol-militia
    {0xd4d0cecfc25f903fULL,2,{0x4556c46198819f37ULL,0x200e94be4fcc7473ULL}}, // rifle-mini-14
    {0xe188148a8219399eULL,1,{0x4c2683c96aa8ba7aULL}}, // machete-scar
    {0xe2894bc89a31fefbULL,4,{0x45214ead76dc0cf5ULL,0x1dbefe87c9aa514fULL,0xc1074ffbe7efe44bULL,0x3b5e229adb1ca157ULL},4}, // rifle-remington-bolt
    {0xe734c4190553ed1bULL,1,{0x4c2683c96aa8ba7aULL}}, // axe
    {0xe8c559dc9e07ba1cULL,1,{0x4c2683c96aa8ba7aULL}}, // club-2h-scar
    {0xf1f32e33a0373a25ULL,4,{0xd43d62f3ec108303ULL,0xfb53b37243dbda2dULL,0x3185367947123104ULL,0xeb0f19725f7318a9ULL},4}, // pistol-revolver-taurus
    {0xf7441d1018dc1613ULL,5,{0x47e8e354bb57c9eaULL,0x1dfc250709846299ULL,0xc1c63c0320cfd8f5ULL,0xfb53b37243dbda2dULL,0x0ac7b708a0b98706ULL}}, // bow-workbench
    {0xf8fb7fb35fcabb32ULL,1,{0x4c2683c96aa8ba7aULL}}, // club-1h-police
    {0xf9037df770f23481ULL,1,{0x4c2683c96aa8ba7aULL}}, // club-1h-scar
    {0xfdeb4cd86a821850ULL,1,{0x4c2683c96aa8ba7aULL}}, // hatchet-modern
}};
inline constexpr const UpgradePlan* FindUpgradePlan(std::uint64_t weapon){
    const auto it=std::lower_bound(UpgradePlans.begin(),UpgradePlans.end(),weapon,
        [](const UpgradePlan& plan,std::uint64_t id){return plan.weapon<id;});
    return it!=UpgradePlans.end()&&it->weapon==weapon?&*it:nullptr;
}
inline constexpr std::uint64_t AllowedUpgradeMask(std::uint64_t weapon){
    const auto* plan=FindUpgradePlan(weapon);
    return plan?(1ULL<<plan->count)-1:0;
}
}
