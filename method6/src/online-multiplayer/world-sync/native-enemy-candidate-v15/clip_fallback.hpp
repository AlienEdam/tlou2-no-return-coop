#pragma once
// r56 per-clip fallback for the other player's character (pure: no game calls, compiled by player_replay_tests.cpp too).
//
// Until r55 one clip that this PC lacks refused the owner's whole list, so the copy almost never drew it and the sender kept
// full skeleton frames (r54 live: 0 of 10,863 draws on PcA's PC; every Abby list carries her braid-collider clips, which only
// her own PC loads). An empty pose in the clip's place alone is not enough: the next blend copies that bind pose over the
// whole body (blend A=0 B=1 -> 1 at weight 1, then into slot 0), and an additive slot adds it (r44 / r45 distortion).
//
// The list is a pose-slot dataflow graph (Twelve Weeks anim-internal.hpp): nothing is deleted or renumbered. Here:
//  - a missing clip still becomes an empty pose into its own slot (a real, always finite producer) and that slot is
//    marked substituted;
//  - blends and feathers {op, A, B, dst, mode, weight}: base A real, layer B substituted -> B := A and weight := 0, so the
//    destination is exactly A, with A's own mask (the empty pose's all-ones mask never reaches it); otherwise the
//    destination is substituted when A or B is;
//  - a clip or empty pose into a slot clears it; flip / mirror keep it; op 0x0F carries it from d1 to d2 and never clears
//    d2 (its exact copy semantics are not proven);
//  - the foot-placement step (leg-fix-ik) reading a substituted slot (d6, d7) or slot 0 refuses the list, as does a
//    substituted slot 0 at the terminator (the whole body would be the bind pose).
// Refused lists fall back to the copy's own native list, as before. On the saved r52 lists 981 of 1,018 friend lists and 472
// of 499 PcA lists with a missing clip become drawable this way (the rest: foot placement reads a removed layer).
#include "anim_census_core.hpp"
#include <cstdint>
#include <cstring>

namespace nr_replay {
struct ClipFallback {
    enum class Refusal : std::uint8_t {None,SlotRange,FootPlacement,FinalPose};
    std::uint64_t substituted{};unsigned missing{},zeroed{};Refusal refused{};
    static bool InRange(std::uint32_t slot){return slot<64;}
    bool Has(std::uint32_t slot) const {return (substituted>>slot)&1u;}
    void Set(std::uint32_t slot,bool on){const auto bit=std::uint64_t{1}<<slot;substituted=on?(substituted|bit):(substituted&~bit);}
    // A clip this PC lacks, replaced in place by an empty pose into `slot`.
    bool Missing(std::uint32_t slot){if(!InRange(slot)){refused=Refusal::SlotRange;return false;}Set(slot,true);++missing;return true;}
    // Any other command, already in its final place (out[0] = command word). Returns false when the list must be refused.
    bool Command(std::uint32_t* c,bool keepOverlayInputs=false){
        using namespace nr_census;
        if(refused!=Refusal::None)return false;
        const auto op=CmdOp(c[0]),size=CmdSize(c[0]);
        switch(op){
        case OpClip:if(size<5||!InRange(c[4]))return Refuse(Refusal::SlotRange);Set(c[4],false);return true;
        case OpEmpty:if(size<2||!InRange(c[1]))return Refuse(Refusal::SlotRange);Set(c[1],false);return true;
        case OpBlend:case OpFeather:{
            if(size<6||!InRange(c[1])||!InRange(c[2])||!InRange(c[3]))return Refuse(Refusal::SlotRange);
            if(!substituted){return true;}
            const bool a=Has(c[1]),b=Has(c[2]);
            if(b&&!a){
                if(!keepOverlayInputs){c[2]=c[1];const float zero=0.0f;std::memcpy(c+5,&zero,4);++zeroed;}
                Set(c[3],false);
            }
            else Set(c[3],a||b);
            return true;}
        case Op0F:if(size<3||!InRange(c[1])||!InRange(c[2]))return Refuse(Refusal::SlotRange);if(Has(c[1]))Set(c[2],true);return true;
        case OpPlugin:if(size>=8&&substituted&&(Has(0)||(InRange(c[6])&&Has(c[6]))||(InRange(c[7])&&Has(c[7]))))return Refuse(Refusal::FootPlacement);
            return true;
        case OpTerm:if(Has(0))return Refuse(Refusal::FinalPose);return true;
        default:return true; // header, flip, mirror: no slot change
        }
    }
    bool Refuse(Refusal why){refused=why;return false;}
};
} // namespace nr_replay
