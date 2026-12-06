#pragma once
#include "lib/run-join/encounter-join/weapon_art_catalog.hpp"

namespace standalone::equipment {
inline constexpr std::uint64_t HealthKit=0xa4311670996f650aULL;
inline constexpr std::uint64_t FreshMs=350;
inline bool Fresh(std::uint64_t at,std::uint64_t now){return at&&now>=at&&now-at<=FreshMs;}
inline bool FreshReport(std::uint16_t sampledAge,std::uint64_t received,std::uint64_t now){
    return sampledAge<=FreshMs&&Fresh(received,now)&&now-received<=FreshMs-sampledAge;
}
struct Held {
    bool valid{};
    std::uint64_t id{};
    bool operator==(const Held&)const=default;
    bool Known()const{return valid&&(!id||encounter_join::FindWeaponArt(id));}
};
struct Observation {
    bool valid{},switching{},attached{};
    std::uint64_t id{};
    std::uintptr_t object{};
    bool propLayout=true;
    bool operator==(const Observation&)const=default;
};
struct Model {
    std::uint64_t ticket{},node{},sub{},look{};
    std::uint32_t start{},generation{},localGeneration{};
    std::uintptr_t local{},partner{},component{},inventory{},drawContext{},attachments{};
    bool operator==(const Model&)const=default;
};
enum class Result {Idle,Unsupported,Switching,Settling,Blocked,Loading,Granted,Drew,Holstered,Matched,Selected,Reattached};
class Presenter {
    Model binding_{};
    Held target_{};
    std::uint64_t changed_{},retry_{},artReady_{};
    unsigned gives_{},requests_{};bool clearedForeign_{};
public:
    void Reset(){*this={};}
    template<class Natives> Result Step(const Model& model,Held target,Observation seen,std::uint64_t now,Natives& game,bool ownerLayout=false){
        if(!model.ticket||!target.Known()){Reset();return Result::Idle;}
        if(model!=binding_||target!=target_){
            binding_=model;target_=target;changed_=now;retry_=artReady_=0;gives_=requests_=0;clearedForeign_=false;
        }
        // In retail, drawing the health kit starts a heal. Its use is owned by the actual player.
        if(target.id==HealthKit)return Result::Unsupported;
        if(!seen.valid||seen.switching)return Result::Switching;
        if(seen.id==target.id&&(!target.id||seen.attached)){
            requests_=0;clearedForeign_=false;
            if(ownerLayout)retry_=0;
            return Result::Matched;
        }
        if(seen.id==target.id&&!seen.propLayout)return Result::Selected;
        if(ownerLayout&&target.id&&seen.id&&seen.id!=target.id&&!clearedForeign_&&now>=retry_){
            if(!game.Current())return Result::Blocked;
            bool has{};
            if(game.Art(target.id)&&game.Has(target.id,has)&&has){
                const bool ok=game.SelectInstant(target.id);clearedForeign_=ok;retry_=now+(ok?150:100);
                return ok?Result::Drew:Result::Blocked;
            }
            // The other player's previous gun must leave the hand while newly
            // requested art is streaming. Never substitute the local player's gun.
            const bool ok=game.SelectInstant(0);clearedForeign_=ok;retry_=now+100;
            return ok?Result::Holstered:Result::Blocked;
        }
        if(now<changed_||now-changed_<100||now<retry_)return Result::Settling;
        if(!game.Current())return Result::Blocked;
        if(seen.id==target.id){
            // A rebuilt or newly loaded mesh can lag its existing selected item.
            // Repair the attachment and visibility without replaying an inventory action.
            const bool ok=game.RepairHand(seen);
            retry_=now+(ok?100:200);
            return ok?Result::Reattached:Result::Blocked;
        }
        if(!target.id){
            const bool ok=game.SelectInstant(0);
            retry_=now+(ok?(++requests_>=3?3000:500):250);
            return ok?Result::Holstered:Result::Blocked;
        }
        if(!game.Art(target.id)){artReady_=0;retry_=now+150;return Result::Loading;}
        bool has{};
        if(!game.Has(target.id,has)){retry_=now+250;return Result::Blocked;}
        if(!has){
            if(gives_>=3){retry_=now+2000;return Result::Blocked;}
            // As in r97, allow the loaded art to settle before provisioning the replica.
            if(!artReady_)artReady_=now;
            if(now-artReady_<1000){retry_=now+100;return Result::Loading;}
            const bool ok=game.Give(target.id);
            if(ok)++gives_;
            retry_=now+(ok?(ownerLayout?50:1000):250);
            return ok?Result::Granted:Result::Blocked;
        }
        const bool ok=game.SelectInstant(target.id);
        retry_=now+(ok?(++requests_>=3?3000:500):250);
        return ok?Result::Drew:Result::Blocked;
    }
};
}
