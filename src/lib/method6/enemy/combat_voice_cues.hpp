#pragma once
namespace nr_feedback {
struct CombatCue { std::uint64_t sid; bool pain; };
inline constexpr CombatCue VoiceCues[]{
    {0x033e5ad3a6152131ULL,false}, // vox-eff-gen-fight-give-kick-lrg
    {0x04d69b07713a28d7ULL,true}, // vox-eff-gen-fight-take-med
    {0x08a8f5e0572a05b6ULL,true}, // vox-eff-gen-fight-take-throw-grab
    {0x0c9b0be1039bcbb6ULL,true}, // vox-eff-gen-fight-take-face
    {0x0f7ab50777d0ccd2ULL,true}, // vox-eff-gen-fight-take-lrg
    {0x0fc96a970bb5fc55ULL,true}, // vox-eff-gen-fight-take-face-med
    {0x1312ce1fb5dc13c5ULL,true}, // vox-eff-gen-hit-by-explosion
    {0x14c273d6959141d9ULL,false}, // vox-eff-gen-fight-give-hvy-short
    {0x1acca097129d6468ULL,true}, // vox-eff-gen-fight-take-face-lrg
    {0x235bdfee9cf936d8ULL,true}, // vox-eff-gen-hit-brick-2
    {0x235be2ee9cf93bf1ULL,true}, // vox-eff-gen-hit-brick-1
    {0x28a0085def259477ULL,false}, // vox-eff-gen-fight-give-remove-stealth
    {0x28c540e29de5b399ULL,true}, // vox-eff-gen-fight-take-lrg-blnt
    {0x2b4d16046387efa9ULL,true}, // vox-eff-gen-fight-take-knockdown
    {0x2cf0b1ce8d7c319eULL,false}, // vox-eff-gen-fight-give-lrg-shrt
    {0x2f905fff9d876071ULL,true}, // vox-eff-gen-fight-take-wpn-med
    {0x2fb8c30473fdf581ULL,true}, // vox-eff-gen-fight-take-sml-shrp
    {0x2ff26b078995c800ULL,true}, // vox-eff-gen-fight-take-hvy
    {0x336b6f382ff62645ULL,false}, // vox-eff-gen-fight-give-push
    {0x3a081186c5968eb3ULL,false}, // vox-eff-gen-fight-give-stab-stealth
    {0x3ad3950790603549ULL,true}, // vox-eff-gen-fight-take-gut
    {0x3b963d0748015e74ULL,false}, // vox-eff-gen-fight-give-combo-lrg-long
    {0x43b754bb0e807ae6ULL,true}, // vox-eff-gen-hit-by-throwable
    {0x43edf05197200468ULL,true}, // vox-eff-gen-fight-take-hit-ground
    {0x49060efaa92911a3ULL,false}, // vox-eff-gen-fight-give-lrg-short
    {0x4ec257cbef5b9a2fULL,true}, // vox-eff-gen-fight-take-med-blnt-gut
    {0x56112ea400cfc337ULL,false}, // vox-eff-gen-fight-give-grab
    {0x5784efe741bc2a55ULL,false}, // vox-eff-jol-eff-uni-wounded-fight-give
    {0x5930cbc935a1b696ULL,true}, // vox-eff-gen-hit-by-fire
    {0x5a987b99a1680651ULL,false}, // vox-eff-gen-fight-give-hvy-ultra
    {0x5fbfd26134461dbfULL,false}, // vox-eff-gen-fight-give-hvy-long
    {0x632fb925df89b921ULL,true}, // vox-eff-gen-fight-take-throw
    {0x6709e0d44ef3146dULL,false}, // vox-eff-gen-fight-give-lrg-long
    {0x68254729a2259242ULL,false}, // vox-eff-gen-fight-give-struggle-finish
    {0x69688a6121b8a258ULL,true}, // vox-eff-gen-hit-by-shotgun
    {0x6c08ec35b9ea5c71ULL,false}, // vox-eff-gen-fight-give-throw-tell
    {0x8300e3e050282aceULL,false}, // vox-eff-gen-fight-give-machete-hack
    {0x837c6a85d4d9ce4cULL,false}, // vox-eff-gen-fight-give-large
    {0x8d38f5edc433835dULL,true}, // vox-eff-gen-fight-take-knockdow
    {0x8dabfb133f7eabd1ULL,true}, // vox-eff-gen-fight-take-slam-med
    {0x970dcd2abc237847ULL,false}, // vox-eff-gen-fight-give-vy-short
    {0x98ab893f97c01f0eULL,false}, // vox-eff-gen-fight-give-med-short
    {0x9a4dc22d684616e1ULL,false}, // vox-eff-gen-fight-give-wpn-sml
    {0x9d0e9a0a59dcd0b3ULL,true}, // vox-eff-gen-fight-take-hvy-blnt
    {0x9ee8742dfc17924bULL,false}, // vox-eff-gen-fight-give-wpn-med
    {0xa0709a8090b0e4dcULL,true}, // vox-eff-gen-hit-by-rifle
    {0xa60b9e2dffb460beULL,false}, // vox-eff-gen-fight-give-wpn-lrg
    {0xa79083e7223fa876ULL,true}, // vox-eff-gen-fight-take-throw-impact
    {0xa7a3ce2ea07db5d7ULL,true}, // vox-eff-gen-fight-take-med-shrp
    {0xa9e2fd5fbda2c1f4ULL,true}, // vox-eff-gen-fight-take-lrg-shrp
    {0xab95e30e19ecdfbdULL,false}, // vox-eff-gen-fight-give-finisher
    {0xad0c26d99c382c5bULL,false}, // vox-eff-gen-fight-give-wnd-med
    {0xaf8c3dff59bb2e56ULL,true}, // vox-eff-gen-fight-take-stunned
    {0xb06eac5b6310c22bULL,false}, // vox-eff-gen-fight-give-lrg-ultra
    {0xb16963930746697aULL,false}, // vox-eff-gen-fight-give-combo-hvy-short
    {0xb49b50d9a03019aeULL,false}, // vox-eff-gen-fight-give-wnd-lrg
    {0xb75f2c0e4482032bULL,false}, // vox-eff-gen-fight-give-sml
    {0xb7c4a45ec1abfc20ULL,true}, // vox-eff-gen-fight-take-disorient
    {0xb96f219f97fcffe2ULL,true}, // vox-eff-gen-fight-take-med-blnt
    {0xbbeb76af47128accULL,false}, // vox-eff-gen-fight-give-combo-lrg-short
    {0xbfbb4bf5665eb13fULL,true}, // vox-eff-gen-hit-by-acid-cloud
    {0xc31e4cf1d7d20745ULL,false}, // vox-eff-gen-fight-give-xsml
    {0xc7666a5075c6d33cULL,false}, // vox-eff-gen-fight-give-mede
    {0xc769fef8e2c09580ULL,false}, // vox-eff-gen-fight-give-lrg-windup
    {0xc8b66b56180f6f3eULL,true}, // vox-eff-gen-hit-by-bullet
    {0xc904a10606fcfa15ULL,true}, // vox-eff-gen-hit-by-rifle-mpx5
    {0xc9a68a0e4f2169b1ULL,false}, // vox-eff-gen-fight-give-med
    {0xcc2f2f0c94905bd7ULL,false}, // vox-eff-gen-fight-give-throw
    {0xcf47c23d2ca53f0aULL,true}, // vox-eff-gen-fight-take-med-shrp-gut
    {0xd0bba00e52b1d8ccULL,false}, // vox-eff-gen-fight-give-lrg
    {0xd1d2a107549a7385ULL,true}, // vox-eff-gen-fight-take-sml
    {0xd5cb4df9f0b778f1ULL,false}, // vox-eff-gen-fight-give-exhstd
    {0xdec5780ecfbe6e97ULL,false}, // vox-eff-gen-fight-give-med-windup
    {0xe0823c03cc3a22c1ULL,true}, // vox-eff-gen-fight-take-snowball
    {0xe26e97811f3cd2c4ULL,true}, // vox-eff-gen-fight-take-sml-blnt
    {0xe319b4ac7785352fULL,true}, // vox-eff-gen-hit-by-arrow
    {0xe37b05ee1ae4eeefULL,false}, // vox-eff-gen-fight-give-disarm
    {0xe85dc06268b1966cULL,false}, // vox-eff-gen-fight-give-struggle-stealth
    {0xf0422d627b465da6ULL,false}, // vox-eff-gen-fight-give-combo-hvy-long
    {0xf3b19fbf69b871f1ULL,true}, // vox-eff-gen-hit-by-stun-bomb
    {0xf6ce557b7adf04beULL,true}, // vox-eff-gen-fight-take-hvy-shrp
};
inline const CombatCue* VoiceCue(std::uint64_t sid){
    const auto end=std::end(VoiceCues);
    const auto p=std::lower_bound(std::begin(VoiceCues),end,sid,[](auto a,auto b){return a.sid<b;});
    return p!=end&&p->sid==sid?p:nullptr;
}
inline constexpr auto InfectedMedium=nr_contact_audio::Cue("vox-eff-gen-inf-fight-take-med");
inline constexpr auto InfectedBlunt=nr_contact_audio::Cue("vox-eff-gen-inf-fight-take-med-blnt");
inline constexpr auto InfectedSharp=nr_contact_audio::Cue("vox-eff-gen-inf-fight-take-med-shrp");
inline bool InfectedPain(std::uint64_t sid){
    return sid==InfectedMedium||sid==InfectedBlunt||sid==InfectedSharp;
}
inline bool EnemyPainCue(std::uint64_t sid){
    if(const auto* cue=VoiceCue(sid);cue&&cue->pain)return true;
    return InfectedPain(sid);
}

}
