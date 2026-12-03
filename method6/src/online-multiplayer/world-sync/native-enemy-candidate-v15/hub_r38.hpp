#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
// r38, generated from sidbase (tools/method6/gen_r38.py). SIDs are FNV-1a 64 of the names.
namespace nr_enemy::hub {
// melee moves with "parry" ending in -sync or -enter (a counter against an attack in progress)
inline constexpr std::array<std::uint64_t,61> ParryMoves{
    0x07276a2f7cb56f69ULL,0x0858aad8127508e8ULL,0x0b5f098b281ebf43ULL,0x13098e79df10ae23ULL,0x15a6d8c9e383a216ULL,0x1ca66153da786c0cULL,
    0x1fa4c8882649f951ULL,0x23641abc633a3f8fULL,0x253934826eb3bdfaULL,0x287ac24e03a56287ULL,0x2d2cfbe06812d76dULL,0x3309fdd6fda921b9ULL,
    0x38ba891cadbb3cf4ULL,0x3ba586d5898f27d4ULL,0x3d2f41badad93037ULL,0x47b4b11ab1141f82ULL,0x4c972ae21b4c8bb0ULL,0x5105af1392650925ULL,
    0x5a2297e68261a890ULL,0x5bc93c874c7777e2ULL,0x5e0bdc40e3e81ca1ULL,0x5f4e8ea3673300a3ULL,0x67291b2cdbacab33ULL,0x6f2ba71fee1ea779ULL,
    0x742d958858700882ULL,0x7a35cf60ebc0444aULL,0x7c0f488f572a57e3ULL,0x7d1aaf76fda8fc8eULL,0x837dfa6498a14556ULL,0x85aa5d12ee49f832ULL,
    0x86b0e40ee3029a30ULL,0x926d1268e90f7412ULL,0x92703b218ac3c6c0ULL,0x9f6a58bc83636ed9ULL,0x9f6c89a170553015ULL,0xa10467ec2641e864ULL,
    0xa8af14f27f6b32eaULL,0xb2f8bc1414f56fdcULL,0xb394cf440040a1bdULL,0xb543e0331b048a17ULL,0xb6386c1f0e9e4704ULL,0xba017406ac4b8387ULL,
    0xbc3fe6649869a82aULL,0xd18fb70a9f976c04ULL,0xd2c7f31e6cb717b7ULL,0xd30b94059c6b7f5dULL,0xd3c3bcf81d232625ULL,0xd4cb21575bdf6016ULL,
    0xd5ce07882e9dccd0ULL,0xd89154cccacfec96ULL,0xd8b40d4b7aea6439ULL,0xdcb4a0aa3541ff07ULL,0xdd2cba96c6b7bbcbULL,0xdd66d246e162c87fULL,
    0xe0c60db9eca60fbaULL,0xe2663e05786538dbULL,0xe638467a402bc845ULL,0xf67b1e0ab2406e77ULL,0xf74e4961c9628231ULL,0xfb40bbf344ceaf30ULL,
    0xffb00a453ee638b2ULL,
};

// character tracks of the workbench weapon take-apart / put-together clips (they need the weapon prop)
inline constexpr std::array<std::uint64_t,26> WorkbenchGunClips{
    0x0272ce83c3d63ce4ULL,0x0a65ba75c7fbc0efULL,0x1215037c9fc09877ULL,0x174b275711563ce5ULL,0x1f4499adbd713826ULL,0x246a93a73b1dbb97ULL,
    0x3ebac3cc91f059ecULL,0x3fa6358513433a0aULL,0x5a9f3ba830cef082ULL,0x5efbad0028ef8bf7ULL,0x5f32a262a93f124bULL,0x63328ddc158bccd0ULL,
    0x66efa6747512c709ULL,0x678f8cf6929e10e9ULL,0x6b6ad1bf7691128dULL,0x7291de2c297ded3bULL,0x8e9128ba6f4c760eULL,0x9033775ccd295778ULL,
    0x9422d4f0120a3ae2ULL,0x9fb276e384593b8aULL,0xc07fba6a217a1c4dULL,0xc7b4dacda7c6a1b7ULL,0xca1414719a9bbed3ULL,0xcbaf3cbaced27dfcULL,
    0xe062e19168efb03bULL,0xfb44a957e67d2e31ULL,
};

inline bool ParryMove(std::uint64_t sid){return std::binary_search(ParryMoves.begin(),ParryMoves.end(),sid);}
inline bool WorkbenchGunClip(std::uint64_t sid){return std::binary_search(WorkbenchGunClips.begin(),WorkbenchGunClips.end(),sid);}
}
