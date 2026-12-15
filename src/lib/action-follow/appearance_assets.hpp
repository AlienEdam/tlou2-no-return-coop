#pragma once
#include "asset_profile.hpp"
#include "appearance_assets_catalog.hpp"
#include <atomic>

namespace nr {
inline std::uint64_t AppearancePackageId(const char* name) {
    std::uint64_t id=0xcbf29ce484222325ull;
    for(;*name;++name) { id^=static_cast<unsigned char>(*name);id*=0x100000001b3ull; }
    return id;
}
enum class AssetLoadResult { Idle, Loading, Settling, Ready, Unsupported, Capacity, Timeout, Fault };
inline const char* AssetLoadResultName(AssetLoadResult result) {
    switch(result) {
    case AssetLoadResult::Idle:return "idle";
    case AssetLoadResult::Loading:return "loading_outfit_dependencies";
    case AssetLoadResult::Settling:return "verifying_loaded_outfit";
    case AssetLoadResult::Ready:return "outfit_dependencies_ready";
    case AssetLoadResult::Unsupported:return "outfit_has_no_verified_asset_plan";
    case AssetLoadResult::Capacity:return "outfit_asset_budget_reached_restart_required";
    case AssetLoadResult::Timeout:return "outfit_dependencies_timed_out";
    default:return "outfit_loader_fault";
    }
}

// Native calls run only in the original co-op look-update callback. This owns
// one persistent type-2 want per package, never a level want. Wants remain held
// for this process: releasing them during an asynchronous rebuild caused the
// kind of missing-character dependency seen in the .15 crash. The pool below
// bounds retention and refuses further outfits rather than evicting live assets.
class NativeAppearanceAssets {
    std::uintptr_t game_;
    std::atomic<std::uintptr_t> registry_{};
    bool Systems(std::uintptr_t& registry,std::uintptr_t& manager) const {
        std::uintptr_t cache{};std::uint32_t buckets{};
        return Read(game_+profile::AssetRegistry,registry) && registry>=0x10000 && !(registry&7)
            && Read(game_+profile::AssetManager,manager) && manager>=0x10000 && !(manager&7)
            && Read(game_+profile::AssetStringCache,cache) && cache>=0x10000 && !(cache&7)
            && Read(manager+0x108,buckets) && buckets && buckets<0x1000000;
    }
public:
    explicit NativeAppearanceAssets(std::uintptr_t game):game_(game) {}
    int Want(std::uint16_t index) {
        if(index>=std::size(AppearancePackages)) return -1;
        std::uintptr_t registry{},manager{};
        const auto owned=registry_.load();
        if(!Systems(registry,manager) || (owned && owned!=registry)) return -1;
        using Construct=void*(__fastcall*)(void*,std::uint16_t,const char*);
        using Add=void(__fastcall*)(void*,const void*,bool);
        alignas(16) std::array<std::uint8_t,64> info{};
        __try {
            reinterpret_cast<Construct>(game_+profile::ConstructActorWant)(info.data(),2,AppearancePackages[index]);
            std::uint16_t kind{};std::uint64_t id{},definition{};
            std::memcpy(&kind,info.data()+0x20,sizeof(kind));
            std::memcpy(&id,info.data()+8,sizeof(id));
            std::memcpy(&definition,info.data()+0x10,sizeof(definition));
            if(kind!=2 || id!=AppearancePackageId(AppearancePackages[index]) || !definition) return -1;
            info[0x22]=static_cast<std::uint8_t>((info[0x22]&0xfc)|2); // Original mod's retained actor-want flags.
            std::uintptr_t current{},other{};
            if(!Systems(current,other) || current!=registry) return -1;
            reinterpret_cast<Add>(game_+profile::AddActorWant)(reinterpret_cast<void*>(registry),info.data(),true);
            registry_.store(registry);
            return 1;
        } __except(NR_FREEZE_FILTER(34, EXCEPTION_EXECUTE_HANDLER)) { return -1; }
    }
    // r41: one persistent type-2 want for a package by name (same calls and checks as Want): 1 held, 0 the engine knows no
    // such package, -1 not now (systems not ready, other registry or a fault). Used for the infected-melee animation packages.
    int HasNamedDefinition(const char* name) const {
        std::uintptr_t definitions{},table{};
        if(!name||!Read(game_+profile::LevelDefinitions,definitions)||!definitions||
           !Read(definitions+0x5dd8,table)||!table)return -1;
        using Find=void*(__fastcall*)(void*,std::uint64_t);
        __try {
            return reinterpret_cast<Find>(game_+profile::FindLevelDefinition)(
                reinterpret_cast<void*>(definitions),AppearancePackageId(name))?1:0;
        } __except(NR_FREEZE_FILTER(35, EXCEPTION_EXECUTE_HANDLER)) {return -1;}
    }
    int WantNamed(const char* name) {
        std::uintptr_t registry{},manager{};
        const auto owned=registry_.load();
        if(!name || !Systems(registry,manager) || (owned && owned!=registry)) return -1;
        using Construct=void*(__fastcall*)(void*,std::uint16_t,const char*);
        using Add=void(__fastcall*)(void*,const void*,bool);
        alignas(16) std::array<std::uint8_t,64> info{};
        __try {
            // The constructor asserts on an absent definition before it returns an inspectable want.
            const int registered=HasNamedDefinition(name);
            if(registered!=1)return registered;
            reinterpret_cast<Construct>(game_+profile::ConstructActorWant)(info.data(),2,name);
            std::uint16_t kind{};std::uint64_t id{},definition{};
            std::memcpy(&kind,info.data()+0x20,sizeof(kind));
            std::memcpy(&id,info.data()+8,sizeof(id));
            std::memcpy(&definition,info.data()+0x10,sizeof(definition));
            if(kind!=2 || id!=AppearancePackageId(name)) return -1;
            if(!definition) return 0;
            info[0x22]=static_cast<std::uint8_t>((info[0x22]&0xfc)|2); // Original mod's retained actor-want flags.
            std::uintptr_t current{},other{};
            if(!Systems(current,other) || current!=registry) return -1;
            reinterpret_cast<Add>(game_+profile::AddActorWant)(reinterpret_cast<void*>(registry),info.data(),true);
            registry_.store(registry);
            return 1;
        } __except(NR_FREEZE_FILTER(35, EXCEPTION_EXECUTE_HANDLER)) { return -1; }
    }
    int LoadedNamed(const char* name) const {
        std::uintptr_t registry{},manager{};
        const auto owned=registry_.load();
        if(!name || !Systems(registry,manager) || (owned && owned!=registry)) return -1;
        using State=void*(__fastcall*)(void*,void*,std::uint64_t);
        std::array<std::uint64_t,4> result{};
        __try {
            reinterpret_cast<State>(game_+profile::QueryActorAsset)(reinterpret_cast<void*>(manager),result.data(),AppearancePackageId(name));
        } __except(NR_FREEZE_FILTER(36, EXCEPTION_EXECUTE_HANDLER)) { return -1; }
        return static_cast<std::uint32_t>(result[1])==2?1:0;
    }
    int Loaded(std::uint16_t index) const {
        if(index>=std::size(AppearancePackages)) return -1;
        std::uintptr_t registry{},manager{};
        const auto owned=registry_.load();
        if(!Systems(registry,manager) || (owned && owned!=registry)) return -1;
        using State=void*(__fastcall*)(void*,void*,std::uint64_t);
        std::array<std::uint64_t,4> result{};
        __try {
            reinterpret_cast<State>(game_+profile::QueryActorAsset)(reinterpret_cast<void*>(manager),result.data(),
                AppearancePackageId(AppearancePackages[index]));
        } __except(NR_FREEZE_FILTER(37, EXCEPTION_EXECUTE_HANDLER)) { return -1; }
        return static_cast<std::uint32_t>(result[1])==2?1:0;
    }
    int Ready(std::uint64_t look,std::uintptr_t actor) const {
        const auto* plan=FindAppearanceAssets(look);
        if(!plan) return 0;
        for(std::size_t i=0;i<plan->count;++i) { const int loaded=Loaded(plan->packages[i]);if(loaded!=1) return loaded; }
        std::uint64_t context{};std::uint32_t variant{};
        if(!Read(actor+0xc0,context) || !Read(actor+0x190,variant)) return 0;
        using Resolve=void*(__fastcall*)(void*,std::uint64_t);
        using LookReady=bool(__fastcall*)(void*,void*,bool,void*,void*,void*,bool);
        using Definition=void*(__fastcall*)(void*,std::uint64_t,std::uint64_t,std::uint32_t);
        std::array<std::uint64_t,4> reference{};std::uint32_t definition{};
        __try {
            reinterpret_cast<Resolve>(game_+profile::ResolveLook)(reference.data(),look);
            std::uint64_t type{};
            if(reference[0]<0x10008 || (reference[0]&7) || !Read(reference[0]-8,type)
                || type!=0xbf24e1b6bade9dccull) return 0;
            if(!reinterpret_cast<LookReady>(game_+profile::LookDependenciesReady)
                (reinterpret_cast<void*>(game_+profile::LookManager),reference.data(),true,nullptr,nullptr,nullptr,false)) return 0;
            // The native rebuild dereferences the character produced from this
            // definition. A LookData record alone did not prevent the .15 crash.
            reinterpret_cast<Definition>(game_+profile::ResolveCharacterDefinition)(&definition,look,context,variant);
            return definition?1:0;
        } __except(NR_FREEZE_FILTER(38, EXCEPTION_EXECUTE_HANDLER)) { return -1; }
    }
};

// Adapter injection lets tests model delayed loads, timeouts and exact want
// ownership without invoking the game. A callback may request at most four new
// packages per 100 ms. A failed/expired selection never retries every frame:
// past the deadline the retained wants are re-checked once per second for a late
// completion, and no further packages are acquired.
template<class Adapter> class AppearanceAssetLoader {
    Adapter& adapter_;
    std::array<std::uint16_t,384> held_{};
    std::size_t heldCount_{};
    std::uint64_t look_{};
    Clock startedAt_{},lastPoll_{},readySince_{};
    bool started_{},polled_{},readyTracking_{},overdue_{},rolledBack_{};
    bool Held(std::uint16_t index) const {
        return std::find(held_.begin(),held_.begin()+heldCount_,index)!=held_.begin()+heldCount_;
    }
public:
    AssetLoadResult result=AssetLoadResult::Idle;
    std::uint32_t wanted{},loaded{},total{};
    std::uint64_t lateReadies{};
    explicit AppearanceAssetLoader(Adapter& adapter):adapter_(adapter) {}
    std::size_t HeldCount() const { return heldCount_; }
    bool ReadyFor(std::uint64_t look) const { return look && look_==look && result==AssetLoadResult::Ready; }
    void InvalidateReady() { readyTracking_=false;if(result==AssetLoadResult::Ready) result=AssetLoadResult::Loading; }
    bool Step(std::uint64_t look,std::uintptr_t actor,Clock now,const AppearanceAssetPlan* plan=nullptr) {
        if(result==AssetLoadResult::Fault) return false;
        if(look!=look_) {
            look_=look;started_=polled_=readyTracking_=overdue_=rolledBack_=false;wanted=loaded=total=0;result=AssetLoadResult::Idle;
        }
        if(result==AssetLoadResult::Unsupported || result==AssetLoadResult::Capacity || rolledBack_) return false;
        if(!plan)plan=FindAppearanceAssets(look);
        if(!plan||plan->look!=look) { result=AssetLoadResult::Unsupported;return false; }
        total=plan->count;
        if(!started_) {
            std::size_t missing=0;
            for(std::size_t i=0;i<plan->count;++i) if(!Held(plan->packages[i])) ++missing;
            if(heldCount_+missing>held_.size()) { result=AssetLoadResult::Capacity;return false; }
            started_=true;startedAt_=now;
        }
        if(now<startedAt_) { rolledBack_=true;result=AssetLoadResult::Timeout;return false; }
        if(!overdue_ && result!=AssetLoadResult::Ready && now-startedAt_>=30000) { overdue_=true;result=AssetLoadResult::Timeout; }
        const Clock interval=overdue_?1000:100;
        if(polled_ && now>=lastPoll_ && now-lastPoll_<interval) return ReadyFor(look);
        const bool gap=polled_ && (now<lastPoll_ || now-lastPoll_>interval*5);
        polled_=true;lastPoll_=now;wanted=loaded=0;unsigned additions=0;
        for(std::size_t i=0;i<plan->count;++i) {
            const auto index=plan->packages[i];
            // Past the deadline too: dev7 stuck at 44 of 47 when it only got short turns.
            if(!Held(index) && additions<4) {
                if(adapter_.Want(index)!=1) { result=AssetLoadResult::Fault;return false; }
                held_[heldCount_++]=index;++additions;
            }
            if(Held(index)) {
                ++wanted;
                const int ready=adapter_.Loaded(index);
                if(ready<0) { result=AssetLoadResult::Fault;return false; }
                if(ready==1) ++loaded;
            }
        }
        const int ready=loaded==total?adapter_.Ready(look,actor):0;
        if(ready<0) { result=AssetLoadResult::Fault;return false; }
        if(ready!=1) { readyTracking_=false;result=overdue_?AssetLoadResult::Timeout:AssetLoadResult::Loading;return false; }
        if(!readyTracking_ || gap) { readyTracking_=true;readySince_=now; }
        result=now>=readySince_ && now-readySince_>=1000?AssetLoadResult::Ready:AssetLoadResult::Settling;
        if(result==AssetLoadResult::Ready && overdue_) { overdue_=false;++lateReadies; }
        return result==AssetLoadResult::Ready;
    }
};
}
