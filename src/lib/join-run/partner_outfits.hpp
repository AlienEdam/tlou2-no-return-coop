#pragma once
#include "../action-follow/appearance_assets_catalog.hpp"
#include "menu_document.hpp"

namespace native_join::outfits {
using Id=std::uint64_t;
struct Alternate {
    Id requested,base;
    unsigned count;
    std::array<std::uint16_t,32> extra;
    std::array<const char*,8> unindexed;
};
inline constexpr Alternate Alternates[]={
#include "partner_outfit_rows.inl"
};
// Retail characters-available order. These are full looks with generated plans.
inline constexpr const char* Defaults[]={"ellie","abby","dina-player","joel-player","lev-player","tommy-player",
    "yara-player","jesse-player","manny-player","mel-player","marlene-player","bill-player"};
inline constexpr auto DefaultPackages=[]{
    std::array<bool,std::size(nr::AppearancePackages)> result{};
    for(auto name:Defaults){
        const auto look=menu::Sid(name);
        for(const auto& plan:nr::AppearanceAssetPlans)if(plan.look==look){
            for(unsigned i=0;i<plan.count;++i)result[plan.packages[i]]=true;
            break;
        }
    }
    return result;
}();
inline std::string_view Family(std::string_view outfit){return outfit.substr(0,outfit.find('-'));}
inline const Alternate* Alias(Id look){
    const auto* end=std::end(Alternates);
    const auto* row=std::lower_bound(std::begin(Alternates),end,look,[](const auto& a,Id id){return a.requested<id;});
    return row!=end&&row->requested==look?row:nullptr;
}
inline Id DefaultFor(Id requested,unsigned character){
    const auto* row=Alias(requested);
    if(const auto* entry=nr::FindLook(row?row->base:requested)){
        const auto family=Family(entry->name);
        for(auto name:Defaults)if(Family(name)==family)return menu::Sid(name);
    }
    return character<std::size(Defaults)?menu::Sid(Defaults[character]):0;
}
struct Plan {
    nr::AppearanceAssetPlan seed{};
    const Alternate* alternate{};
    bool mountedOnly{};
};
inline Plan For(Id look){
    Plan plan;
    plan.alternate=Alias(look);
    if(const auto* fixed=nr::FindAppearanceAssets(plan.alternate?plan.alternate->base:look)){
        plan.seed=*fixed;
        if(plan.alternate)for(unsigned i=0;i<plan.alternate->count;++i)plan.seed.packages[plan.seed.count++]=plan.alternate->extra[i];
    }else{
        plan.mountedOnly=true;
        // The player bag is selected outside LookData, just as for the archived plans.
        for(std::uint16_t i=0;i<std::size(nr::AppearancePackages);++i){
            std::string_view name=nr::AppearancePackages[i];
            if(name=="backpack-rogue-ellie-base"||name=="backpack-abby-santa-barbara")plan.seed.packages[plan.seed.count++]=i;
        }
    }
    plan.seed.look=look;
    return plan;
}
static_assert([]{
    for(const auto& row:Alternates){
        bool found=false;
        for(const auto& base:nr::AppearanceAssetPlans)if(base.look==row.base){
            if(row.count>row.extra.size()||base.count+row.count>base.packages.size())return false;
            found=true;break;
        }
        if(!found)return false;
        for(unsigned i=0;i<row.count;++i)if(row.extra[i]>=std::size(nr::AppearancePackages))return false;
    }
    return true;
}());
inline constexpr unsigned NoticeVersion=0x3154464f; // OFT1
inline bool CurrentNotice(Id serial,Id previous,Id requested,Id displayed,Id localLook,unsigned character){
    return serial>previous&&requested&&displayed&&requested==localLook&&displayed!=requested&&displayed==DefaultFor(requested,character);
}
struct Selection {
    Id requested{},display{},fallback{};
    const char* reason="none";
    void Begin(Id look,unsigned character){
        requested=display=look;fallback=DefaultFor(look,character);reason="none";
    }
    bool Substitute(const char* why){
        if(!fallback||display==fallback)return false;
        display=fallback;reason=why;return true;
    }
};
}
