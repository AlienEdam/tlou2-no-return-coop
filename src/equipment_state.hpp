#pragma once
#include "run-join/native-encounter-join/weapon_art_catalog.hpp"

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
enum class Result {Idle,Unsupported,Switching,Settling,Blocked,Loading,Granted,Drew,Holstered,Matched,Selected};
class Presenter {
    Model binding_{};
    Held target_{};
    std::uint64_t changed_{},retry_{},artReady_{},unattached_{};
    unsigned gives_{},requests_{};bool refreshed_{};
public:
    void Reset(){*this={};}
    template<class Natives> Result Step(const Model& model,Held target,Observation seen,std::uint64_t now,Natives& game){
        if(!model.ticket||!target.Known()){Reset();return Result::Idle;}
        if(model!=binding_||target!=target_){
            binding_=model;target_=target;changed_=now;retry_=artReady_=unattached_=0;gives_=requests_=0;refreshed_=false;
        }
        // In retail, drawing the health kit starts a heal. Its use is owned by the actual player.
        if(target.id==HealthKit)return Result::Unsupported;
        if(!seen.valid||seen.switching)return Result::Switching;
        if(seen.id==target.id&&(!target.id||seen.attached)){unattached_=0;requests_=0;refreshed_=false;return Result::Matched;}
        if(seen.id==target.id&&!seen.propLayout)return Result::Selected;
        if(now<changed_||now-changed_<100||now<retry_)return Result::Settling;
        if(!game.Current())return Result::Blocked;
        if(seen.id==target.id){
            // An appearance rebuild can retain the component ID and lose its mesh.
            // Allow the engine to attach it before queuing a real holster/draw.
            if(!unattached_)unattached_=now;
            if(refreshed_||now-unattached_<750)return Result::Settling;
        }else unattached_=0;
        if(!target.id||seen.id==target.id){
            const bool ok=game.Holster();
            if(ok&&seen.id==target.id)refreshed_=true;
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
            retry_=now+(ok?1000:250);
            return ok?Result::Granted:Result::Blocked;
        }
        const bool ok=game.Draw(target.id);
        retry_=now+(ok?(++requests_>=3?3000:500):250);
        return ok?Result::Drew:Result::Blocked;
    }
};
}
