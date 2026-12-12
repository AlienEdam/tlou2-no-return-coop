#pragma once
#include "pair_alignment.hpp"
#include "infected_melee_frame.hpp"
#include <numbers>
#include <optional>

namespace standalone::paired_body {
using pair_alignment::Pose;
struct Anchor {
    Pose relative{};
    std::uint32_t firstPhase{},playerBodyGeneration{},infectedBodyGeneration{};
    std::uint64_t proofOf{}; // Earlier wire serial when its two controllers become readable after commit.
    bool operator==(const Anchor&)const=default;
    bool ValidFor(std::uint32_t phase)const{
        return firstPhase<=phase&&(!proofOf||firstPhase)&&playerBodyGeneration&&infectedBodyGeneration&&pair_alignment::Valid(relative);
    }
};
inline constexpr unsigned WireBytes=3*4+4*4+3*4+8;

// Both world bodies are sampled on one owner callback. A controller transition
// or a moving parent during the reads invalidates the sample.
template<class Read,class Bound>
std::optional<Pose> Measure(std::uintptr_t player,std::uintptr_t infected,Read read,Bound bound,Pose* infectedWorld=nullptr){
    Pose p{},i{},checkPlayer{},checkInfected{},relative{};
    if(!player||!infected||player==infected||!bound()||!read(player,p)||!read(infected,i)||
       !read(player,checkPlayer)||!read(infected,checkInfected)||!bound()||
       !pair_alignment::SamePlayerPose(p,checkPlayer)||!pair_alignment::SamePlayerPose(i,checkInfected)||
       !pair_alignment::Relative(i,p,relative)||!pair_alignment::Valid(relative))return {};
    if(infectedWorld)*infectedWorld=i;
    return relative;
}

// The owner's optional stock inputs are world-space. Keep their individual
// positions and orientations in the same infected-relative space as the bodies.
inline bool RebaseInput(const Pose& source,const Pose& host,nr_enemy::Pose& frame){
    Pose relative{},world{};
    const auto& p=frame.position;
    if(!pair_alignment::Relative(source,{{p[0],p[1],p[2],1},frame.rotation},relative)||
       !pair_alignment::Compose(host,relative,world))return false;
    frame={{world.position[0],world.position[1],world.position[2]},world.rotation};
    return true;
}
inline bool RebaseInput(const Pose& source,const Pose& host,infected_melee_frame::Frame& frame){
    const auto half=frame.yaw*.5f;
    nr_enemy::Pose input{frame.position,{0,std::sin(half),0,std::cos(half)}};
    if(!RebaseInput(source,host,input))return false;
    const auto facing=player_math::Rotate(input.rotation,{0,0,1,0});
    if(std::hypot(facing[0],facing[2])<.0001f)return false;
    frame={input.position,std::atan2(facing[0],facing[2])};
    return true;
}

struct Correction {
    const char* outcome{"not-applied"};
    float metres{},degrees{};
    bool issued{},completed{},verified{};
    Pose before{},target{};
    float ownerMetres{-1},ownerDegrees{-1},relativeMetres{-1},relativeDegrees{-1};
    float targetOwnerMetres{-1},targetOwnerDegrees{-1};
    std::uint64_t ownerSourceUs{};
    double comparisonTickMs{};
    struct Mismatch {float ownerMetres{},ownerDegrees{},relativeMetres{},relativeDegrees{};std::uint64_t sourceUs{};};
    std::optional<Mismatch> firstMismatch{};
};
inline void Difference(const Pose& before,const Pose& after,float& metres,float& degrees){
    const auto& a=before.position;const auto& b=after.position;
    metres=std::hypot(b[0]-a[0],b[1]-a[1],b[2]-a[2]);
    double dot{},aa{},bb{};
    for(unsigned i=0;i<4;++i){
        const double x=before.rotation[i],y=after.rotation[i];
        dot+=x*y;aa+=x*x;bb+=y*y;
    }
    const auto cosine=std::clamp(std::abs(dot)/std::sqrt(aa*bb),0.,1.);
    degrees=static_cast<float>(2.*std::acos(cosine)*180./std::numbers::pi);
}

enum class Placement { InPlace, Proposed, Wait };
struct Plan {
    Placement kind{Placement::Wait};
    Pose before{},infected{},target{};
    std::uint64_t movementLease{};
    bool ownerFrame{};
};
inline constexpr float PositionTolerance=.12f, AngleTolerance=6.f;
inline std::optional<Pose> FollowerTarget(const Pose& first,const Pose& signedHuman,const Pose& leader,const Pose& liveLeader,
                            const Pose& follower,const Pose& liveFollower){
    const auto close=[](const Pose& a,const Pose& b){
        if(!r97_commands::ValidRoot(a)||!r97_commands::ValidRoot(b))return false;
        float distance{},angle{};Difference(a,b,distance,angle);
        return distance<=PositionTolerance&&angle<=AngleTolerance;
    };
    Pose relative{},target{};
    if(!close(first,signedHuman)||!close(leader,liveLeader)||!r97_commands::ValidRoot(liveFollower)||
       !pair_alignment::Relative(leader,follower,relative)||!pair_alignment::Compose(liveLeader,relative,target)||
       close(target,liveFollower))return {};
    return target;
}
inline bool ContactMatches(const Pose& player,const Pose& infected,const Pose& expected,const Correction* measurement=nullptr){
    if(!r97_commands::ValidRoot(player)||!r97_commands::ValidRoot(infected)||!r97_commands::ValidRoot(expected))return false;
    float metres{},degrees{};Difference(player,expected,metres,degrees);
    if(metres>.30f)return false;
    if(degrees>15.f){
        // A modest local turn can lag a moving owner. Require the signed target
        // to agree with the independently measured owner on both axes.
        if(degrees>45.f||!measurement||!measurement->ownerSourceUs||!(measurement->comparisonTickMs>0)||
           !(measurement->targetOwnerMetres>=0&&measurement->targetOwnerMetres<=.30f)||
           !(measurement->targetOwnerDegrees>=0&&measurement->targetOwnerDegrees<=AngleTolerance))return false;
    }
    const auto& a=player.position;const auto& b=expected.position;const auto& c=infected.position;
    float length{},dot{};
    for(unsigned i=0;i<3;++i){const float axis=b[i]-c[i];length+=axis*axis;dot+=(a[i]-c[i])*axis;}
    return length<=.0025f||dot>0;
}
// Compare like instants first. A small correction that resolves a measured
// copy error still matters: never spend more than half the requested change
// as tolerance. At larger distances the ordinary r197 paired traces set the cap.
inline Placement AttributeMeasurements(Correction& c,float drift,float turn){
    if(drift>PositionTolerance||turn>AngleTolerance){
        c.outcome="copy changed since matched owner tick";return Placement::InPlace;
    }
    // A large translation needs independent positional agreement even if
    // the two players are facing different ways. The same rule applies to turns.
    const auto supported=[](float request,float copyError,float targetError,float tolerance,float noise){
        if(request<=noise)return true;
        return copyError>(std::min)(tolerance,request*.5f)&&targetError<copyError&&
               targetError<=(std::max)(tolerance,copyError-request*.5f);
    };
    const bool translation=supported(c.relativeMetres,c.ownerMetres,c.targetOwnerMetres,PositionTolerance,.001f);
    const bool rotation=supported(c.relativeDegrees,c.ownerDegrees,c.targetOwnerDegrees,AngleTolerance,.1f);
    // Sub-tolerance incidental motion can accompany a corroborated change on the
    // other axis, but a matching copy never authorizes a correction on its own.
    const bool positionNeeded=c.relativeMetres>.001f&&translation;
    const bool rotationNeeded=c.relativeDegrees>.1f&&rotation;
    if((!translation&&c.relativeMetres>PositionTolerance)||(!rotation&&c.relativeDegrees>AngleTolerance)||
       (!positionNeeded&&!rotationNeeded)){
        c.outcome="infected-side mismatch";
        if(!c.firstMismatch)c.firstMismatch=Correction::Mismatch{c.ownerMetres,c.ownerDegrees,c.relativeMetres,c.relativeDegrees,c.ownerSourceUs};
        return Placement::InPlace;
    }
    c.outcome="proposed";return Placement::Proposed;
}

inline Placement Attribute(Correction& c,const Pose& matchedCopy,const Pose& owner,
                           const Pose& liveCopy,const Pose& target){
    Difference(matchedCopy,owner,c.ownerMetres,c.ownerDegrees);
    Difference(liveCopy,target,c.relativeMetres,c.relativeDegrees);
    Difference(target,owner,c.targetOwnerMetres,c.targetOwnerDegrees);
    float drift{},turn{};
    Difference(matchedCopy,liveCopy,drift,turn);
    return AttributeMeasurements(c,drift,turn);
}

// setCopy is bound to the original partner body. It marks issued immediately
// before the native setter, so even a failed completion cannot write twice.
template<class Read,class SetCopy,class Admitted>
bool Align(Correction& correction,const Pose& relative,std::uintptr_t physical,std::uintptr_t copy,
           std::uintptr_t infected,Read read,SetCopy setCopy,Admitted admitted){
    if(!physical||!copy||!infected||physical==copy||physical==infected||copy==infected||
       !pair_alignment::Valid(relative)||!admitted())return false;
    if(correction.verified)return true;
    if(!correction.issued){
        Pose anchor{};
        if(!read(infected,anchor)||!read(copy,correction.before)||
           !pair_alignment::Compose(anchor,relative,correction.target)||!admitted())return false;
        float metres{},degrees{};
        Difference(correction.before,correction.target,metres,degrees);
        if(metres<=.0001f&&degrees<=.01f){
            correction.outcome="already-aligned";correction.verified=true;return true;
        }
        const auto sameAnchor=[&]{
            Pose current{},currentCopy{};
            return read(infected,current)&&pair_alignment::SamePlayerPose(anchor,current)&&
                   (correction.issued||(read(copy,currentCopy)&&pair_alignment::SamePlayerPose(correction.before,currentCopy)))&&admitted();
        };
        correction.completed=setCopy(correction.target,sameAnchor,correction.issued);
        if(!correction.issued)return false;
        correction.metres=correction.degrees=-1;
        correction.outcome="locator-readback-pending";
    }
    Pose actual{};
    if(!admitted()||!read(copy,actual)||!admitted())return false;
    Difference(correction.before,actual,correction.metres,correction.degrees);
    if(!correction.completed||!pair_alignment::SamePlayerPose(correction.target,actual))return false;
    correction.outcome="applied";correction.verified=true;return true;
}
}
