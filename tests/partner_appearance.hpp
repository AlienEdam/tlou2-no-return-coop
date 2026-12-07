#pragma once
#include "../src/lib/join-run/partner_animation_assets.hpp"
#include "../src/lib/action-follow/appearance_assets_catalog.hpp"
#include <map>
#include <string>
#include "secondary_pose.hpp"

namespace r23_partner_appearance_tests {
struct Bank {
    int acquire{1},loaded{},requests{},queries{};
};
struct Registry {
    std::map<std::string,Bank> records;
    int WantNamed(const char* name){auto& b=records[name];++b.requests;return b.acquire;}
    int LoadedNamed(const char* name){auto& b=records[name];++b.queries;return b.loaded;}
};
inline void Run(){
    r23_secondary_tests::Run();
    using native_join::appearance::PartnerAnimationBanks;
    constexpr std::uint64_t festival=0x38d0ce9f2b6359ecull,base=0x40374fcff5721b81ull,ellie=0x973b10e1bc98ab63ull;
    const auto* plan=nr::FindAppearanceAssets(festival);
    Check(plan&&plan->count==44&&std::string_view(nr::LookName(festival))=="jesse-player-festival",
        "P1 capture's remote look selects Jesse's 44-package festival outfit");
    bool head{},festivalBody{},faceInPlan{};
    if(plan)for(const auto index:std::span(plan->packages).first(plan->count)){
        const std::string_view name=nr::AppearancePackages[index];
        head|=name=="jesse-player-head";festivalBody|=name=="jesse-player-festival-body";faceInPlan|=name=="anim-jesse-facial";
    }
    Check(head&&festivalBody&&!faceInPlan,"the reported skin has its head and alternate body but its face animation bank is separate");
    Registry r;PartnerAnimationBanks banks;const auto valid=[]{return true;};const auto invalid=[]{return false;};
    const char* face="jesse-player-skel";
    const auto identify=[](std::string_view family){
        return tw_face_stream::ForBody(family,family=="jesse"?"jesse-player-skel":"ellie-skel");
    };
    const char* abbyMelee="anim-melee-abby-inf-t2";const char* ellieMelee="anim-melee-ellie-inf-t2";
    r.records[abbyMelee].loaded=1;
    Check(!banks.Poll(festival,100,r,invalid,identify)&&!banks.Poll(0,100,r,valid,identify)&&r.records[abbyMelee].requests==0,
        "missing native binding or unknown look cannot acquire any bank");
    {
        Registry changing;PartnerAnimationBanks pending;unsigned checks{};
        Check(!pending.Poll(festival,100,changing,[&]{return ++checks==1;},identify)&&!pending.Status().faceWanted&&
            pending.Poll(festival,101,changing,valid,identify)&&changing.records[face].requests==1,
            "native asset callbacks that lose their player keep the single held want and never publish stale readiness");
    }
    Check(banks.Poll(festival,100,r,valid,identify)&&banks.WaitingForFace(festival,100)&&r.records.size()==3&&
        std::string_view(banks.Status().facePackage)==face&&banks.Status().faceTotal==1&&banks.Status().faceWanted==1&&
        !banks.Status().faceReady&&banks.Status().meleeWanted==2&&banks.Status().meleeReady==1,
        "Jesse's pre-spawn poll requests the peer face and both infected-melee retarget banks");
    int existing{};
    Check(banks.KnownWant(face,r,existing)&&existing==1&&r.records[face].requests==1&&
        !banks.KnownWant("unrelated-level",r,existing),"collector shares a retained face reference without acquiring arbitrary packages");
    Check(!banks.Poll(festival,1099,r,valid,identify)&&r.records[face].queries==1&&
        !banks.WaitingForFace(festival,2600),"streaming work is rate limited and a slow optional bank cannot strand the partner");
    r.records[face].loaded=r.records[ellieMelee].loaded=1;
    Check(!banks.Poll(festival,2700,r,invalid,identify)&&!banks.Status().faceReady&&banks.Poll(festival,2700,r,valid,identify)&&
        banks.Status().faceReady==1&&banks.Status().meleeReady==2&&!banks.WaitingForFace(festival,2700),
        "only the verified bound actor can report a late native face load");
    r.records[face].loaded=0;banks.BeginAttempt();
    Check(banks.Poll(festival,2701,r,valid,identify)&&!banks.Status().faceReady&&banks.WaitingForFace(festival,2701)&&
        r.records[face].requests==1,"new ticket, life or place immediately queries the same skin and starts a fresh wait with retained ownership");
    r.records[face].loaded=1;
    Check(banks.Poll(base,2701,r,valid,identify)&&r.records[face].requests==1&&banks.Status().faceReady==1,
        "a different Jesse outfit reuses the held bank and checks current readiness");
    r.records["anim-ellie-facial-idles"].acquire=0;
    Check(banks.Poll(ellie,2702,r,valid,identify)&&banks.Status().faceTotal==2&&banks.Status().faceUnknown==1&&
        banks.Status().faceWanted==1&&!banks.Status().faceReady&&r.records[abbyMelee].requests==1,
        "swapping the peer to Ellie selects both Ellie face banks and retains existing melee references");
    r.records["anim-ellie-facial-idles"].acquire=r.records["anim-ellie-facial-idles"].loaded=
        r.records["anim-ellie-player-facial"].loaded=1;
    Check(banks.Poll(ellie,3702,r,valid,identify)&&banks.Status().faceReady==2&&!banks.WaitingForFace(ellie,3702),
        "late native definitions recover without selecting a foreign facial bank");
}
}
