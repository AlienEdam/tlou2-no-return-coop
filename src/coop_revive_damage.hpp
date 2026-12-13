#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace standalone::coop_revive_health {
// The retail damage method uses two single-precision multiplies, truncates the
// remaining armor to an integer, then carries only the excess through to HP.
struct Health {
    int current{}, maximum{}, armor{};
    float fraction{}, multiplier{}, difficulty{};
    bool Valid()const {
        return maximum>0&&maximum<=1000000&&current>=0&&current<=maximum&&armor>=0&&
            std::isfinite(fraction)&&fraction>=0.f&&fraction<1.f&&
            std::isfinite(multiplier)&&multiplier>=0.f&&std::isfinite(difficulty)&&difficulty>=0.f;
    }
};
struct Loss {float points{};bool candidate{};};
inline Loss HealthLoss(const Health& hp,float amount) {
    if(!hp.Valid()||!std::isfinite(amount)||amount<=0.f)return {};
    float scaled=(amount*hp.multiplier)*hp.difficulty;
    if(!(scaled>0.f))return {};
    if(hp.armor){
        const float left=static_cast<float>(hp.armor)-scaled;
        if(left>=0.f)return {};
        // Out-of-range input is a would-kill amount. Avoid an invalid float-to-int conversion.
        if(left>static_cast<float>((std::numeric_limits<int>::min)())){
            const float excess=static_cast<float>(-static_cast<int>(left));
            if(excess<=0.f)return {};
            scaled=((excess/(hp.difficulty*hp.multiplier))*hp.multiplier)*hp.difficulty;
        }
    }
    const float remaining=(static_cast<float>(hp.current)+hp.fraction)-scaled;
    return {scaled,remaining<1.f};
}
template<class Roster,class Link>
bool PatientHitSource(const Roster& enemy,const Link& link,std::uint64_t source){
    return source&&enemy.key&&enemy.key.id==source&&enemy.key.run==link.run&&
        enemy.key.encounter==link.encounter&&enemy.alive&&!enemy.killed&&!enemy.friendly;
}
// This caller tests the dispatch result before invoking the stock player response.
inline constexpr std::uintptr_t PlayerResponseDispatchReturn=0xb7c7b6;
inline std::uint8_t PatientDispatchResult(std::uintptr_t caller){
    return caller==PlayerResponseDispatchReturn?1:0;
}
struct DamageProtection {
    int mode{},floor{};
    bool modeApplies{},respectHitGrace{},force{},respectModeTwo{};
    bool immunityActive{},stockLastChance{};
    bool IgnoresDamage()const {
        return !force&&((mode==4&&modeApplies)||(respectHitGrace&&immunityActive));
    }
    bool HoldsFloor()const {
        return !force&&floor>0&&((mode==1&&modeApplies)||(mode==2&&respectModeTwo));
    }
};
inline int RestoredHealth(int maximum) {
    return maximum>0?(std::max)(1,(maximum*2+2)/5):0;
}
inline bool NeedsSecondaryDeath(bool stockAcknowledged,bool ownerStillAlive,int primaryHp,int secondaryHp){
    return stockAcknowledged&&ownerStillAlive&&primaryHp==0&&secondaryHp>0;
}
struct Card {
    std::uintptr_t task{},definition{};
    std::uint64_t node{},sub{};
    std::uint32_t start{};
    bool Matches(const Card& now,bool detached)const{
        return task&&definition&&node&&sub&&start&&task==now.task&&definition==now.definition&&node==now.node&&sub==now.sub&&
            (start==now.start||(detached&&!now.start));
    }
};
template<class View> bool RetainOwner(const View& view,std::uint64_t savedBinding,
        const Card& saved,const Card& current,bool samePhysical,bool closing){
    return !closing&&savedBinding&&savedBinding==view.binding&&(view.localDown||view.terminal)&&
        samePhysical&&saved.Matches(current,true);
}
template<class View,class Seat>
bool SameInjuredOwner(const View& view,std::uint64_t binding,const Seat& old,const Seat& current,
                      const Card& saved,const Card& now){
    return view.ProtectsFromHits(binding,true)&&!view.detached&&
        old.body&&current.body&&old.actor==current.actor&&current.component&&
        saved.Matches(now,false);
}
template<class Channel> bool ClaimDown(Channel& channel,std::uint64_t now,std::uint64_t binding,bool owner){
    const auto view=channel.Inspect(now);
    if(!binding||view.binding!=binding||view.terminal)return false;
    if(!owner)return !view.detached&&(view.armed||view.negotiated||view.localDown||view.remoteDown);
    if(view.localDown)return true;
    if(view.armed&&channel.Down(now,binding))return true;
    const auto again=channel.Inspect(now);
    return again.binding==binding&&again.localDown&&!again.terminal;
}
}
