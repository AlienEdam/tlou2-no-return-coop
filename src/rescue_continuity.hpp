#pragma once
#include "grapple_rescue.hpp"
#include "rescue_turn.hpp"

namespace standalone::grapple_rescue {
using PairRoots=std::array<Pose,2>;
struct PairPlan {
    Pose reference{};
    PairRoots proposed{};
    const char* refusal{};
};
struct PairDrift {
    std::array<std::array<float,3>,2> correction{};
    bool valid{};
    // On entry the displayed grabber anchors both copies. Measure the
    // helper-relative error too. After a capped step the copies may show
    // that step or still be on the previous draw. Check both predictions.
    std::array<std::array<float,3>,2> remaining{};
    bool measured{};
};
inline PairPlan PlanCopies(const RescueDraws& stock,const RescueDraws& shown,bool first,PairDrift* drift=nullptr){
    PairPlan plan{};
    // Solve the stock helper frame backwards from the visible struggle.
    // A turned physical helper is never a new pivot for the two copies.
    Pose offset{};
    if(!pair_alignment::Relative(stock[2].world,stock[0].world,offset)||
       !pair_alignment::Compose(shown[2].world,offset,plan.reference))
        return {{},{},"unavailable struggle reference"};
    const auto& helper=shown[0].world;
    const auto& anchor=first?plan.reference:helper;
    for(unsigned i=0;i<2;++i){
        if(!pair_alignment::Relative(stock[0].world,stock[i+1].world,offset)||
           !pair_alignment::Compose(anchor,offset,plan.proposed[i])||!bystander::ValidPose(plan.proposed[i])){
            plan.refusal="invalid stock pair";return plan;
        }
    }
    // Reuse the rescue playback tolerances for position and facing.
    if(!pair_alignment::SamePlayerPose(helper,plan.reference,64.f,.96f))
        plan.refusal="helper turned away";
    if(plan.refusal)return plan;
    PairDrift next{};next.valid=true;
    next.measured=first&&drift&&pair_alignment::SamePlayerPose(helper,plan.reference,
        StockContactMetres*StockContactMetres*.25f,.96f);
    float scale=1.f;
    for(unsigned i=0;i<2;++i){
        const auto& from=shown[i+1].world;
        const auto& target=plan.proposed[i];
        Pose aligned{};
        if(next.measured&&(!pair_alignment::Relative(stock[0].world,stock[i+1].world,offset)||
           !pair_alignment::Compose(helper,offset,aligned)))next.measured=false;
        float distance2{},change2{},residual2{};
        for(unsigned axis=0;axis<3;++axis){
            const float correction=target.position[axis]-from.position[axis];
            next.correction[i][axis]=correction;
            const float change=correction-(!first&&drift&&drift->valid?drift->correction[i][axis]:0.f);
            if(next.measured)next.remaining[i][axis]=aligned.position[axis]-target.position[axis];
            if(!first&&drift&&drift->measured){
                const float delta=correction-drift->remaining[i][axis];
                residual2+=delta*delta;
            }
            distance2+=correction*correction;change2+=change*change;
        }
        // Keep the opening and facing limits. Once moving, accept a larger
        // residual only if it has built up gradually. Never apply it in one step.
        const bool continuous=!first&&drift&&drift->measured&&residual2<=.18f*.18f;
        if(!pair_alignment::SamePlayerPose(from,target,64.f,.96f)||
           (distance2>.18f*.18f&&change2>.18f*.18f&&!continuous)){
            plan.refusal=i?"infected discontinuity":"saved player discontinuity";return plan;
        }
        if(distance2>.18f*.18f)scale=(std::min)(scale,.1799f/std::sqrt(distance2));
    }
    if(scale<1.f){
        next.measured=true;
        for(unsigned i=0;i<2;++i)for(unsigned axis=0;axis<3;++axis){
            const float applied=scale*next.correction[i][axis];
            plan.proposed[i].position[axis]=shown[i+1].world.position[axis]+applied;
            next.remaining[i][axis]=next.correction[i][axis]-applied;
        }
    }
    if(drift)*drift=next;
    return plan;
}

namespace continuity {
struct Placement {
    rescue_turn::Key key{};
    Id sequence{};
    Pose signedHelper{},localHelper{};
    PairRoots old{};
    PairPlan plan{};
};
inline void Write(std::ostream& s,const Placement& r){
    rescue_turn::Write(s,r.key);
    s<<",\"sequence\":"<<r.sequence<<",\"signedHeadingRadians\":"<<bystander::Yaw(r.signedHelper)
     <<",\"localHeadingRadians\":"<<bystander::Yaw(r.localHelper)<<",\"solvedReference\":";
    rescue_turn::Write(s,rescue_turn::Sample{r.plan.reference});
    const auto pair=[&](const PairRoots& roots){
        s<<'[';rescue_turn::Write(s,rescue_turn::Sample{roots[0]});s<<',';
        rescue_turn::Write(s,rescue_turn::Sample{roots[1]});s<<']';
    };
    s<<",\"old\":";pair(r.old);s<<",\"proposed\":";pair(r.plan.proposed);
    s<<",\"decision\":\""<<(r.plan.refusal?r.plan.refusal:"continuous")<<"\"}";
}
inline rescue_turn::Ring<Placement,256> placements;
}
}
