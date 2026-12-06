#pragma once
namespace nr_feedback {
inline std::uint64_t ThirdPersonShot(std::uint64_t cue){
    switch(cue){
    case 0x06b585a4a8a4f8d6ULL: return 0xb32abeb51c0a2e96ULL; // sfx-shotgun-remington-pump-npc
    case 0x0eb01351acc125e3ULL: return 0xf6fc7dd1f86096b5ULL; // sfx-pistol-glock-npc
    case 0x147a6c384ef17211ULL: return 0xddbee004d0a8fa81ULL; // sfx-pistol-beretta-npc-suppressed-mp
    case 0x33905a406d7ff8baULL: return 0x2c2438012551a2ccULL; // sfx-pistol-deagle-npc-suppressed-mp
    case 0x3ad01010ecee0a1cULL: return 0x9640f5b6ebab035cULL; // sfx-shotgun-remington-pump-npc-mp
    case 0x4224a0e7f837db5bULL: return 0x895a2df55bae16edULL; // sfx-rifle-m4-npc
    case 0x4dde5999c20a9af1ULL: return 0x3190f7dadbaf65e1ULL; // sfx-pistol-beretta-npc-suppressed
    case 0x4e6392dba74ae76bULL: return 0xf531cf30f9edca4bULL; // sfx-shotgun-basic-npc-suppressed-mp
    case 0x4feeb209996f7b10ULL: return 0x27821eef35cb3e5aULL; // sfx-rifle-mini-14-npc-suppressed-mp
    case 0x5558c6b83b1f0042ULL: return 0xfd8d562e47078f22ULL; // sfx-shotgun-baserri-over-under-npc
    case 0x67a2dd4f2f132c72ULL: return 0xaafffe01e8437ef2ULL; // sfx-shotgun-dbl-barrel-abby-npc
    case 0x6be08404d04a0b31ULL: return 0xd1ab51ab2a364b03ULL; // sfx-sniper-rifle-bolt-npc
    case 0x7785bc2f0f758340ULL: return 0x27aae5ef0a3d9f20ULL; // sfx-pistol-revolver-357-npc-mp
    case 0x7f78ccea55960a84ULL: return 0xa8f796d8b52e8e9aULL; // sfx-pistol-glock-npc-suppressed
    case 0x813fe5e577af85c5ULL: return 0x259ce9dad56b48a7ULL; // sfx-rifle-remington-bolt-npc
    case 0x8c587d2b0a89511aULL: return 0xd975296f567ba31aULL; // sfx-rifle-dina-npc
    case 0x8c701eb01794b692ULL: return 0x0a18b927eb1c6592ULL; // sfx-galil-npc
    case 0x8e109e5a8078c44dULL: return 0xf637a6961b17bdedULL; // sfx-pistol-glock-burst-npc-fac
    case 0x9060e5dc09eae8a5ULL: return 0x798d5e09c690f7d3ULL; // sfx-rifle-mini-14-npc-mp
    case 0x9241465d1bbe9da2ULL: return 0x5333360663a5cc02ULL; // sfx-pistol-revolver-357-npc
    case 0x962ffac98c68615eULL: return 0x03d2900824d3f0deULL; // sfx-shotgun-pump-npc
    case 0x9ce8a54c948b7081ULL: return 0x339c1871e2863073ULL; // sfx-rifle-vepr-npc
    case 0x9fc2e29f1018d018ULL: return 0x8008697aad51b478ULL; // sfx-shotgun-basic-npc-mp
    case 0xbbe98edbd95b81b3ULL: return 0x0994d3affe3177e1ULL; // sfx-pistol-deagle-npc-mp
    case 0xbe27af1eedd54721ULL: return 0x87805aaa90c4fcdfULL; // sfx-rifle-vepr-npc-mp
    case 0xbf96b0808dc5d5adULL: return 0xfd2c31dd9bf352dbULL; // sfx-rifle-remington-bolt-npc-mp
    case 0xc8fcc77d1e0cc07bULL: return 0x69473d5ee314708dULL; // sfx-pistol-xcaliber-npc
    case 0xc973066b73178e8aULL: return 0xc4777dae248b3feaULL; // sfx-pistol-ruger-npc
    case 0xd0089f650f4cda93ULL: return 0x966c1543a6f841c1ULL; // sfx-pistol-shotgun-npc-mp
    case 0xd83d8478c65bab93ULL: return 0x39c19a5c528f1c73ULL; // sfx-pistol-revolver-357-npc-suppressed-mp
    case 0xd8c84ddf6d327cdaULL: return 0x2cd0d88baac495caULL; // sfx-pistol-beretta-npc-mp
    case 0xdbe2241fb6c2e39fULL: return 0xaa1b6dad01ade951ULL; // sfx-pistol-revolver-taurus-npc
    case 0xdfbd494e2b74f406ULL: return 0x45db8bed284e3ea6ULL; // sfx-rifle-tommy-npc
    case 0xdfcb665ab723fea4ULL: return 0x1189d3bf4b39dec4ULL; // sfx-pistol-glock-burst-npc-suppressed-fac
    case 0xf462efad38609f06ULL: return 0x4f89a41eb3153fa6ULL; // sfx-bow-fire-npc
    case 0xf5363301a2ac71a0ULL: return 0x077e5be855a581d0ULL; // sfx-pistol-beretta-npc
    default: return cue;
    }
}
// Retail discharge families that can also arrive through general SFX descriptors.
inline bool Discharge(std::uint64_t cue){
    switch(cue){
    case 0x4f89a41eb3153fa6ULL: // sfx-bow-fire-npc
    case 0xf462efad38609f06ULL: // sfx-bow-fire-player
    case 0x0a18b927eb1c6592ULL: // sfx-galil-npc
    case 0x8c701eb01794b692ULL: // sfx-galil-player
    case 0x077e5be855a581d0ULL: // sfx-pistol-beretta-npc
    case 0x2cd0d88baac495caULL: // sfx-pistol-beretta-npc-mp
    case 0x3190f7dadbaf65e1ULL: // sfx-pistol-beretta-npc-suppressed
    case 0xddbee004d0a8fa81ULL: // sfx-pistol-beretta-npc-suppressed-mp
    case 0xf5363301a2ac71a0ULL: // sfx-pistol-beretta-player
    case 0xd8c84ddf6d327cdaULL: // sfx-pistol-beretta-player-mp
    case 0x4dde5999c20a9af1ULL: // sfx-pistol-beretta-player-suppressed
    case 0x147a6c384ef17211ULL: // sfx-pistol-beretta-player-suppressed-mp
    case 0xb28cb448482e289dULL: // sfx-pistol-browning-npc
    case 0xe0cdb66cbbc434d5ULL: // sfx-pistol-browning-scar-npc
    case 0x73c5ea8b909c48e6ULL: // sfx-pistol-colt-1911-manny-npc
    case 0xe630e8b0a2713641ULL: // sfx-pistol-colt-1911-tommy-npc
    case 0xedb4efc826f02b85ULL: // sfx-pistol-cz75-dina-npc
    case 0x0994d3affe3177e1ULL: // sfx-pistol-deagle-npc-mp
    case 0x2c2438012551a2ccULL: // sfx-pistol-deagle-npc-suppressed-mp
    case 0xbbe98edbd95b81b3ULL: // sfx-pistol-deagle-player-mp
    case 0x33905a406d7ff8baULL: // sfx-pistol-deagle-player-suppressed-mp
    case 0xf637a6961b17bdedULL: // sfx-pistol-glock-burst-npc-fac
    case 0x1189d3bf4b39dec4ULL: // sfx-pistol-glock-burst-npc-suppressed-fac
    case 0x8e109e5a8078c44dULL: // sfx-pistol-glock-burst-player-fac
    case 0xdfcb665ab723fea4ULL: // sfx-pistol-glock-burst-player-suppressed-fac
    case 0xf6fc7dd1f86096b5ULL: // sfx-pistol-glock-npc
    case 0xa8f796d8b52e8e9aULL: // sfx-pistol-glock-npc-suppressed
    case 0x0eb01351acc125e3ULL: // sfx-pistol-glock-player
    case 0x7f78ccea55960a84ULL: // sfx-pistol-glock-player-suppressed
    case 0x5333360663a5cc02ULL: // sfx-pistol-revolver-357-npc
    case 0x27aae5ef0a3d9f20ULL: // sfx-pistol-revolver-357-npc-mp
    case 0x39c19a5c528f1c73ULL: // sfx-pistol-revolver-357-npc-suppressed-mp
    case 0x9241465d1bbe9da2ULL: // sfx-pistol-revolver-357-player
    case 0x7785bc2f0f758340ULL: // sfx-pistol-revolver-357-player-mp
    case 0xd83d8478c65bab93ULL: // sfx-pistol-revolver-357-player-suppressed-mp
    case 0xd55dc9a46050bb4eULL: // sfx-pistol-revolver-player
    case 0x57e8e0a81591adb0ULL: // sfx-pistol-revolver-scar-npc
    case 0xaa1b6dad01ade951ULL: // sfx-pistol-revolver-taurus-npc
    case 0x3d3145508e582b87ULL: // sfx-pistol-revolver-taurus-owen-player
    case 0xdbe2241fb6c2e39fULL: // sfx-pistol-revolver-taurus-player
    case 0xc4777dae248b3feaULL: // sfx-pistol-ruger-npc
    case 0xc973066b73178e8aULL: // sfx-pistol-ruger-player
    case 0x966c1543a6f841c1ULL: // sfx-pistol-shotgun-npc-mp
    case 0xd0089f650f4cda93ULL: // sfx-pistol-shotgun-player-mp
    case 0x69473d5ee314708dULL: // sfx-pistol-xcaliber-npc
    case 0xc8fcc77d1e0cc07bULL: // sfx-pistol-xcaliber-player
    case 0x3b5ecbed1d2b6fcfULL: // sfx-rifle-bolt-scar-npc
    case 0xd975296f567ba31aULL: // sfx-rifle-dina-npc
    case 0x8c587d2b0a89511aULL: // sfx-rifle-dina-player
    case 0xa06dc980f29d1381ULL: // sfx-rifle-lever-action-npc
    case 0x521783a7846d1c36ULL: // sfx-rifle-m14-npc
    case 0x895a2df55bae16edULL: // sfx-rifle-m4-npc
    case 0x4224a0e7f837db5bULL: // sfx-rifle-m4-player
    case 0x276ac1a2a309b78fULL: // sfx-rifle-mini-14-npc
    case 0x798d5e09c690f7d3ULL: // sfx-rifle-mini-14-npc-mp
    case 0x27821eef35cb3e5aULL: // sfx-rifle-mini-14-npc-suppressed-mp
    case 0x9060e5dc09eae8a5ULL: // sfx-rifle-mini-14-player-mp
    case 0x4feeb209996f7b10ULL: // sfx-rifle-mini-14-player-suppressed-mp
    case 0x41f5c8631ba1009eULL: // sfx-rifle-mpx5-npc
    case 0x92888f87d1a6720bULL: // sfx-rifle-mpx5-player-suppressed
    case 0x259ce9dad56b48a7ULL: // sfx-rifle-remington-bolt-npc
    case 0xfd2c31dd9bf352dbULL: // sfx-rifle-remington-bolt-npc-mp
    case 0x813fe5e577af85c5ULL: // sfx-rifle-remington-bolt-player
    case 0xbf96b0808dc5d5adULL: // sfx-rifle-remington-bolt-player-mp
    case 0x45db8bed284e3ea6ULL: // sfx-rifle-tommy-npc
    case 0xdfbd494e2b74f406ULL: // sfx-rifle-tommy-player
    case 0x4ca7be7d9180eec0ULL: // sfx-rifle-vepr-burst-player
    case 0x339c1871e2863073ULL: // sfx-rifle-vepr-npc
    case 0x87805aaa90c4fcdfULL: // sfx-rifle-vepr-npc-mp
    case 0x9ce8a54c948b7081ULL: // sfx-rifle-vepr-player
    case 0xbe27af1eedd54721ULL: // sfx-rifle-vepr-player-mp
    case 0x7a71b68a1a165a78ULL: // sfx-shotgun-baserri-over-under-dragons-breath-player
    case 0xfd8d562e47078f22ULL: // sfx-shotgun-baserri-over-under-npc
    case 0x5558c6b83b1f0042ULL: // sfx-shotgun-baserri-over-under-player
    case 0x8008697aad51b478ULL: // sfx-shotgun-basic-npc-mp
    case 0xf531cf30f9edca4bULL: // sfx-shotgun-basic-npc-suppressed-mp
    case 0x9fc2e29f1018d018ULL: // sfx-shotgun-basic-player-mp
    case 0x4e6392dba74ae76bULL: // sfx-shotgun-basic-player-suppressed-mp
    case 0x1a1f5732df9aa1c8ULL: // sfx-shotgun-dbl-barrel-abby-dragons-breath-player
    case 0xaafffe01e8437ef2ULL: // sfx-shotgun-dbl-barrel-abby-npc
    case 0x67a2dd4f2f132c72ULL: // sfx-shotgun-dbl-barrel-abby-player
    case 0xd49a2b9eec389581ULL: // sfx-shotgun-dbl-barrel-scar-npc
    case 0x03d2900824d3f0deULL: // sfx-shotgun-pump-npc
    case 0x962ffac98c68615eULL: // sfx-shotgun-pump-player
    case 0xb32abeb51c0a2e96ULL: // sfx-shotgun-remington-pump-npc
    case 0x9640f5b6ebab035cULL: // sfx-shotgun-remington-pump-npc-mp
    case 0x06b585a4a8a4f8d6ULL: // sfx-shotgun-remington-pump-player
    case 0x3ad01010ecee0a1cULL: // sfx-shotgun-remington-pump-player-mp
    case 0xd1ab51ab2a364b03ULL: // sfx-sniper-rifle-bolt-npc
    case 0x6be08404d04a0b31ULL: // sfx-sniper-rifle-bolt-player
        return true;
    default:return false;
    }
}
inline std::uint64_t SparePistolCue(std::uint64_t cue){
    switch(cue){
    case 0x3190f7dadbaf65e1ULL:
    case 0xddbee004d0a8fa81ULL:
    case 0x4dde5999c20a9af1ULL:
    case 0x147a6c384ef17211ULL:
    case 0x1189d3bf4b39dec4ULL:
    case 0xdfcb665ab723fea4ULL:
    case 0xa8f796d8b52e8e9aULL:
    case 0x7f78ccea55960a84ULL:
        return 0x3190f7dadbaf65e1ULL; // sfx-pistol-beretta-npc-suppressed
    case 0x077e5be855a581d0ULL:
    case 0x2cd0d88baac495caULL:
    case 0xf5363301a2ac71a0ULL:
    case 0xd8c84ddf6d327cdaULL:
    case 0xb28cb448482e289dULL:
    case 0xe0cdb66cbbc434d5ULL:
    case 0xf637a6961b17bdedULL:
    case 0x8e109e5a8078c44dULL:
    case 0xf6fc7dd1f86096b5ULL:
    case 0x0eb01351acc125e3ULL:
    case 0xc4777dae248b3feaULL:
    case 0xc973066b73178e8aULL:
        return 0x077e5be855a581d0ULL; // sfx-pistol-beretta-npc
    default:return 0;
    }
}

}
