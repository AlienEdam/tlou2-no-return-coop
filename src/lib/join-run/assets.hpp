#pragma once
#include "ui.hpp"
#include "partner_outfits.hpp"
#include "../action-follow/appearance_assets.hpp"
#include "../../partner_backpack_banks.hpp"
#include "../../partner_backpack_evidence.hpp"

namespace native_join::appearance {
// Matches the string-list ABI used by LookDependenciesReady -> CollectLook.
// The engine bounds both arrays. Give names more room than its 2 KiB scratch
// buffer, and reject capacity saturation rather than accepting truncated output.
struct NameList {
    char* bytes{};
    std::int32_t used{},byteCapacity{};
    const char** names{};
    std::int32_t count{},nameCapacity{};
};
static_assert(sizeof(NameList)==32&&offsetof(NameList,names)==16&&offsetof(NameList,count)==24);
struct Dependencies {
    std::array<char,16384> bytes{};
    std::array<const char*,128> names{};
    NameList list;
    Dependencies():list{bytes.data(),0,static_cast<int>(bytes.size()),names.data(),0,static_cast<int>(names.size())}{}
    Dependencies(const Dependencies&)=delete;
    Dependencies& operator=(const Dependencies&)=delete;
    bool Append(const char* name){
        const auto length=std::strlen(name)+1;
        if(list.count+1>=list.nameCapacity||length>=static_cast<unsigned>(list.byteCapacity-list.used))return false;
        for(int i=0;i<list.count;++i)if(std::strcmp(names[i],name)==0)return true;
        auto* target=bytes.data()+list.used;std::memcpy(target,name,length);
        names[list.count++]=target;list.used+=static_cast<int>(length);return true;
    }
    bool Valid() const {
        if(list.bytes!=bytes.data()||list.names!=names.data()||list.byteCapacity!=static_cast<int>(bytes.size())||
            list.nameCapacity!=static_cast<int>(names.size())||list.used<0||list.used>=list.byteCapacity||list.count<0||list.count>=list.nameCapacity)return false;
        const auto begin=reinterpret_cast<std::uintptr_t>(bytes.data());
        for(int i=0;i<list.count;++i){
            const auto at=reinterpret_cast<std::uintptr_t>(names[i]);
            if(at<begin||at>=begin+static_cast<unsigned>(list.used))return false;
            const auto size=std::min<std::size_t>(128,begin+static_cast<unsigned>(list.used)-at);
            const auto* end=static_cast<const char*>(std::memchr(names[i],0,size));
            if(!end||end==names[i])return false;
            for(const char* p=names[i];p!=end;++p)
                if(!((*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='_'))return false;
        }
        return true;
    }
};
inline void CopyName(std::array<char,128>& out,const char* name){out.fill(0);std::memcpy(out.data(),name,std::strlen(name));}
inline bool InBasePlan(const nr::AppearanceAssetPlan& plan,const char* name){
    for(unsigned i=0;i<plan.count;++i)if(std::strcmp(nr::AppearancePackages[plan.packages[i]],name)==0)return true;
    return false;
}
// All requests originate in the game's collector for the exact remote look.
// Retain at most 128 additional type-2 wants for the entire process, alongside
// the baseline loader's 384-entry pool. No level wants or asset eviction.
template<class Backend> class Supplemental {
    Backend& backend_;
    std::array<std::array<char,128>,128> held_{};
    unsigned count_{};
public:
    explicit Supplemental(Backend& backend):backend_(backend){}
    int Poll(const Dependencies& deps,const nr::AppearanceAssetPlan& plan,AssetDetail& detail,std::uint64_t bagArt=0){
        const auto now=bagArt?GetTickCount64():0;
        if(!deps.Valid()){detail.check="invalid_native_dependency_list";return -1;}
        unsigned additions=0;bool ready=true;detail.missing.fill(0);detail.missingState=0;
        for(int i=0;i<deps.list.count;++i){
            const char* name=deps.names[i];const int state=backend_.State(name);
            if(bagArt)standalone::partner_backpack::evidence::resources.Observe(
                bagArt,"dependencyState",name,state,state!=2&&state!=5,now);
            if(state<0){detail.check="native_dependency_query_fault";CopyName(detail.missing,name);return -1;}
            if(state==5)continue; // Same non-package state skipped by LookDependenciesReady.
            if(state!=2){ready=false;if(!detail.missing[0]){CopyName(detail.missing,name);detail.missingState=static_cast<unsigned>(state);}}
            if(InBasePlan(plan,name))continue;
            bool held=false;for(unsigned h=0;h<count_;++h)if(std::strcmp(held_[h].data(),name)==0){held=true;break;}
            if(held)continue;
            if(count_==held_.size()){
                detail.check="supplemental_asset_budget_reached";
                if(bagArt)standalone::partner_backpack::evidence::resources.Observe(bagArt,detail.check,name,-1,true,now);
                return -1;
            }
            if(additions==4){
                if(bagArt)standalone::partner_backpack::evidence::resources.Observe(bagArt,"wantDeferredByPollBudget",name,state,true,now);
                ready=false;continue;
            }
            CopyName(held_[count_],name);
            if(backend_.WantName(held_[count_].data())!=1){detail.check="native_dependency_request_refused";CopyName(detail.missing,name);return -1;}
            ++count_;++additions;CopyName(detail.lastRequested,name);
        }
        detail.extraWants=count_;
        if(!ready)detail.check="loading_native_dependencies";
        return ready?1:0;
    }
};
// Loader deadlines restart for each local-player generation. Native retained
// wants do not: reacquiring them on every encounter would leak references.
class RetainedBaseWants {
    std::array<std::uint16_t,384> held_{};
    std::size_t count_{},optionalCount_{};
    static constexpr auto Reserved=std::count(outfits::DefaultPackages.begin(),outfits::DefaultPackages.end(),true);
public:
    template<class Acquire> int Want(std::uint16_t index,Acquire acquire) {
        if(index>=std::size(nr::AppearancePackages))return -1;
        if(std::find(held_.begin(),held_.begin()+count_,index)!=held_.begin()+count_)return 1;
        const bool optional=!outfits::DefaultPackages[index];
        if(count_==held_.size()||(optional&&optionalCount_>=held_.size()-Reserved)||acquire(index)!=1)return -1;
        if(optional)++optionalCount_;
        held_[count_++]=index;return 1;
    }
    std::size_t Count()const{return count_;}
};
template<class Indexed,class Named>
int WantPartnerBank(const char* name,Indexed indexed,Named named){
    // Playable face streams can belong to a base appearance package. Both
    // callers must share its retained reference regardless of request order.
    if(name&&std::string_view(name).ends_with("-skel"))
        for(std::uint16_t i=0;i<std::size(nr::AppearancePackages);++i)
            if(std::string_view(name)==nr::AppearancePackages[i])return indexed(i);
    return named(name);
}
class NativeAssets:public nr::NativeAppearanceAssets {
    std::uintptr_t game_,registry_{};
    Supplemental<NativeAssets> supplemental_;
    RetainedBaseWants baseWants_;
    std::uint64_t nextInventoryWant_{};
    bool inventoryWantsHeld_{};
    std::uint64_t sampledBagArt_{},nextBagBankSample_{};
    bool Systems(std::uintptr_t& registry,std::uintptr_t& manager)const{
        std::uintptr_t cache{};std::uint32_t buckets{};
        return native::Read(game_+nr::profile::AssetRegistry,registry)&&registry>=0x10000&&!(registry&7)&&
            (!registry_||registry==registry_)&&native::Read(game_+nr::profile::AssetManager,manager)&&manager>=0x10000&&!(manager&7)&&
            native::Read(game_+nr::profile::AssetStringCache,cache)&&cache>=0x10000&&!(cache&7)&&
            native::Read(manager+0x108,buckets)&&buckets&&buckets<0x1000000;
    }
    bool Resolve(std::uint64_t look,std::array<std::uint64_t,4>& ref){
        __try{reinterpret_cast<void*(__fastcall*)(void*,std::uint64_t)>(game_+pin::ResolveLook.rva)(ref.data(),look);return true;}
        __except(NR_FREEZE_FILTER(75, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
    bool Collect(std::array<std::uint64_t,4>& ref,NameList& list){
        __try{reinterpret_cast<void(__fastcall*)(void*,void*)>(game_+pin::CollectLook.rva)(ref.data(),&list);return true;}
        __except(NR_FREEZE_FILTER(76, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
    int NativeReady(std::array<std::uint64_t,4>& ref,AssetDetail& report){
        using Fn=bool(__fastcall*)(void*,void*,bool,void*,void*,void*,bool);
        report.nativeLoaded=report.nativeTotal=0;
        __try{return reinterpret_cast<Fn>(game_+pin::LookReady.rva)(reinterpret_cast<void*>(game_+nr::profile::LookManager),
            ref.data(),true,nullptr,&report.nativeLoaded,&report.nativeTotal,false)?1:0;}
        __except(NR_FREEZE_FILTER(77, EXCEPTION_EXECUTE_HANDLER)){return -1;}
    }
    bool Definition(std::uint64_t look,std::uint64_t context,std::uint32_t variant){
        using Fn=void*(__fastcall*)(void*,std::uint64_t,std::uint64_t,std::uint32_t);
        __try{reinterpret_cast<Fn>(game_+pin::CharacterDefinition.rva)(&detail.definition,look,context,variant);return true;}
        __except(NR_FREEZE_FILTER(78, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
public:
    // A look's costume dependency list can omit the bank used by the owner's
    // body commands. Both retail inventory banks use the base loader's pool.
    void RetainInventoryBanks(std::uint64_t now){
        if(inventoryWantsHeld_||now<nextInventoryWant_)return;
        nextInventoryWant_=now+250;
        inventoryWantsHeld_=standalone::backpack_clips::RetainBanks(nr::AppearancePackages,[this](auto index){return Want(index);});
    }
    void ObserveInventoryBanks(std::uint64_t art,std::uint64_t now){
        if(sampledBagArt_==art&&now<nextBagBankSample_)return;
        sampledBagArt_=art;nextBagBankSample_=now+500;
        for(const auto* name:nr::AppearancePackages){
            if(!standalone::backpack_clips::Bank(name))continue;
            const int state=State(name);
            standalone::partner_backpack::evidence::resources.Observe(art,"animationBankState",name,state,state!=2,now);
        }
    }
    outfits::Plan outfitPlan;
    std::string_view selectedFamily;
    void Select(std::uint64_t look,std::uint64_t familyLook){
        outfitPlan=outfits::For(look);selectedFamily=outfits::Family(nr::LookName(familyLook));
        partnerBanks.BeginAttempt();detail={};detail.look=look;
    }
    AssetDetail detail;
    PartnerAnimationBanks partnerBanks;
    explicit NativeAssets(std::uintptr_t game):nr::NativeAppearanceAssets(game),game_(game),supplemental_(*this){}
    // Honor a custom prop only if the installed game's own backpack constructor
    // declares it. An arbitrary signed character or world look cannot become gear.
    bool DeclaredBackpack(std::uint64_t art){
        if(art==0xde9b4cc92a73dff0ULL||art==0xf572c5628acf7083ULL)return true;
        using Find=std::uintptr_t(__fastcall*)(std::uint64_t);
        for(const auto key:{0x07a8203f2443ef8eULL,0xea57f22039958840ULL}){
            std::uintptr_t record{},rows{};int count{};
            __try{record=reinterpret_cast<Find>(game_+0x1357750)(key);}
            __except(NR_FREEZE_FILTER(76,EXCEPTION_EXECUTE_HANDLER)){return false;}
            if(!record||!native::Read(record,count)||count<=0||count>512||!native::Read(record+8,rows)||!rows)continue;
            for(int i=0;i<count;++i){
                std::uint64_t result{};
                if(!native::Read(rows+std::size_t(i)*16+8,result))break;
                if(art==result)return true;
            }
        }
        return false;
    }
    int PollBackpack(std::uint64_t art){
        auto& history=standalone::partner_backpack::evidence::resources;
        const auto now=GetTickCount64();
        const auto result=[&](int code,const char* check,const char* name="",unsigned loaded=0,unsigned total=0){
            history.Observe(art,check,name,code,code!=1,now,loaded,total);
            return code;
        };
        std::uintptr_t registry{},manager{};if(!Systems(registry,manager))return result(0,"assetSystems");
        nr::AppearanceAssetPlan plan{};
        for(std::uint16_t i=0;i<std::size(nr::AppearancePackages);++i){
            const char* name=nr::AppearancePackages[i];
            if(std::string_view(name).starts_with("backpack-")&&nr::AppearancePackageId(name)==art){
                if(Want(i)!=1)return result(0,"baseWant",name);
                plan.packages[plan.count++]=i;break;
            }
        }
        if(!plan.count&&!DeclaredBackpack(art))return result(-1,"undeclaredBagLook");
        std::array<std::uint64_t,4> reference{};std::uint64_t type{};
        if(!Resolve(art,reference)||reference[0]<0x10008||(reference[0]&7u)||
           !native::Read(reference[0]-8,type)||type!=0xbf24e1b6bade9dccULL)return result(0,"lookRecord");
        auto collector=reference;Dependencies deps;AssetDetail report{};
        if(!Collect(collector,deps.list))return result(0,"collectDependencies");
        const int extra=supplemental_.Poll(deps,plan,report,art);
        if(extra!=1)return result(extra,report.check,report.missing.data());
        const int native=NativeReady(reference,report);
        return result(native,"nativeLookReady","",report.nativeLoaded,report.nativeTotal);
    }
    int Want(std::uint16_t index){
        std::uintptr_t registry{},manager{};if(!Systems(registry,manager))return -1;
        const int result=baseWants_.Want(index,[&](std::uint16_t package){return nr::NativeAppearanceAssets::Want(package);});
        if(result!=1)detail.check="indexed_package_request_refused";
        return result;
    }
    int WantNamed(const char* name){
        return WantPartnerBank(name,[&](std::uint16_t index){return Want(index);},
            [&](const char* bank){return nr::NativeAppearanceAssets::WantNamed(bank);});
    }
    template<class Current>
    bool PollPartnerBanks(std::uint64_t look,std::uint64_t now,std::uintptr_t partner,Current current){
        return partnerBanks.Poll(look,now,*this,current,[&](std::string_view family){
            const auto read=[](std::uintptr_t at,auto& value){return native::Read(at,value);};
            if(partner){
                const auto rig=FaceFromBoundActor(look,family,partner,read);
                if(rig)return rig;
            }
            std::array<std::uint64_t,4> reference{};
            if(!Resolve(look,reference))return static_cast<const tw_face_stream::Bank*>(nullptr);
            const auto* rig=FaceFromLookRecord(look,family,reference[0],read);
            if(rig)return rig;
            return outfitPlan.alternate?FaceFromLookRecord(outfitPlan.alternate->base,family,reference[0],read):nullptr;
        },selectedFamily);
    }
    int State(const char* name)const{
        std::uintptr_t registry{},manager{};if(!Systems(registry,manager))return -1;
        std::array<std::uint64_t,4> state{};
        using Fn=void*(__fastcall*)(void*,void*,std::uint64_t);
        __try{reinterpret_cast<Fn>(game_+pin::QueryAsset.rva)(reinterpret_cast<void*>(manager),state.data(),nr::AppearancePackageId(name));}
        __except(NR_FREEZE_FILTER(79, EXCEPTION_EXECUTE_HANDLER)){return -1;}
        const auto value=static_cast<std::uint32_t>(state[1]);return value<=5?static_cast<int>(value):-1;
    }
    int WantName(const char* name){
        int bankResult{};if(partnerBanks.KnownWant(name,*this,bankResult))return bankResult;
        for(std::uint16_t i=0;i<std::size(nr::AppearancePackages);++i)
            if(std::strcmp(nr::AppearancePackages[i],name)==0)return Want(i);
        return nr::NativeAppearanceAssets::WantNamed(name);
    }
    int Ready(std::uint64_t look,std::uintptr_t actor){
        if(detail.look!=look){detail={};detail.look=look;}
        detail.definition=0;detail.type=0;
        if(!look||look!=outfitPlan.seed.look){detail.check="outfit_selection_changed";return -1;}
        std::uint64_t context{};std::uint32_t variant{};
        if(!native::Read(actor+0xc0,context)||!native::Read(actor+0x190,variant)){detail.check="local_character_context_unavailable";return 0;}
        std::array<std::uint64_t,4> reference{};
        if(!Resolve(look,reference)){detail.check="look_resolver_fault";return -1;}
        if(reference[0]<0x10008||(reference[0]&7)||!native::Read(reference[0]-8,detail.type)||detail.type!=0xbf24e1b6bade9dccull){
            detail.check="look_record_unavailable_or_wrong_type";return 0;
        }
        std::uint64_t resolved{};
        if(!native::Read(reference[0],resolved)||(resolved!=look&&(!outfitPlan.alternate||resolved!=outfitPlan.alternate->base))){
            detail.check="unverified_outfit_base";return -1;
        }
        Dependencies deps;auto collectedReference=reference;
        if(!Collect(collectedReference,deps.list)){detail.check="native_dependency_collection_fault";return -1;}
        if(!deps.Valid()){detail.check="invalid_native_dependency_list";return -1;}
        if(outfitPlan.mountedOnly){
            const auto* rig=FaceFromLookRecord(resolved,selectedFamily,reference[0],
                [](auto at,auto& value){return native::Read(at,value);});
            if(!rig||!deps.list.count||!deps.Append(rig->body.data())){detail.check="unverified_playable_body";return -1;}
        }
        if(outfitPlan.alternate)for(const char* name:outfitPlan.alternate->unindexed){
            if(!name)break;
            // A prop label need not itself be a package. The native collector resolves its contents.
            const int registered=HasNamedDefinition(name);
            if(registered<0||(registered==1&&!deps.Append(name))){detail.check="unverified_alternate_part";return -1;}
        }
        const int extra=supplemental_.Poll(deps,outfitPlan.seed,detail);if(extra<0)return -1;
        const int ready=NativeReady(reference,detail);
        if(ready<0){detail.check="native_dependency_readiness_fault";return -1;}
        if(!extra||!ready){if(extra)detail.check="native_dependencies_not_ready";return 0;}
        if(!Definition(look,context,variant)){detail.check="character_definition_fault";return -1;}
        if(!detail.definition){detail.check="character_definition_unavailable";return 0;}
        detail.check="character_and_native_dependencies_ready";return 1;
    }
};
}
