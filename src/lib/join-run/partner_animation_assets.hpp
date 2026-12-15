#pragma once
#include "../action-follow/look_catalog.hpp"
#include "../../paired_melee_assets.hpp"
#include <array>
#include <cstdint>
#include <string_view>

namespace native_join::appearance {
namespace melee_assets=standalone::paired_melee_assets;
// The mounted LookData names the selected body. Its dependency list can also
// contain donor skeletons, so a matching package somewhere in that list is insufficient.
template<class Read>
const tw_face_stream::Bank* FaceFromLookRecord(std::uint64_t look,std::string_view family,
                                             std::uintptr_t record,Read read){
    std::uint64_t type{},actual{};
    std::uintptr_t name{};
    if(record<0x10008||(record&7)||!read(record-8,type)||type!=0xbf24e1b6bade9dccull||
       !read(record,actual)||actual!=look||!read(record+0x10,name)||name<0x10000)return nullptr;
    std::array<char,64> body{};
    for(std::size_t i=0;i<body.size();++i){
        if(!read(name+i,body[i]))return nullptr;
        if(!body[i])return tw_face_stream::ForBody(family,{body.data(),i});
    }
    return nullptr;
}

template<class Read>
const tw_face_stream::Bank* FaceFromBoundActor(std::uint64_t look,std::string_view family,
                                             std::uintptr_t actor,Read read){
    std::uint64_t actual{};std::uintptr_t instance{},resource{},hier{},mirror{},confirm{};
    std::uint32_t skeleton{},hierarchy{};
    if(!actor||!read(actor+0x180,actual)||actual!=look||
       !read(actor+0x1c0,instance)||!instance||!read(instance+0x28,resource)||!resource||
       !read(resource+0x50,hier)||!hier||!read(instance+0xd8,mirror)||mirror!=hier||
       !read(resource+0x34,skeleton)||!skeleton||!read(hier+4,hierarchy)||!hierarchy||
       !read(actor+0x1c0,confirm)||confirm!=instance||!read(instance+0x28,confirm)||confirm!=resource||
       !read(resource+0x50,confirm)||confirm!=hier)return nullptr;
    const auto* bank=tw_face_stream::ForRig(skeleton,hierarchy);
    return bank&&bank->family==family?bank:nullptr;
}
struct PartnerBankStatus {
    const char* facePackage="";
    unsigned faceTotal{},faceWanted{},faceReady{},faceUnknown{};
    unsigned meleeWanted{},meleeReady{},meleeUnknown{};
};
class PartnerAnimationBanks {
    static constexpr auto FaceCount=std::size(tw_face_stream::Packages);
    static constexpr auto Count=FaceCount+melee_assets::Banks.count;
    std::array<bool,Count> held_{};
    std::uint64_t look_{},started_{},lastPoll_{};
    bool polled_{};
    PartnerBankStatus status_;
    static const char* Name(std::size_t i){
        if(i<FaceCount)return tw_face_stream::Packages[i];
        return melee_assets::index::Names[melee_assets::Banks.entries[i-FaceCount].package];
    }
    template<class Backend> int Acquire(std::size_t i,Backend& backend){
        if(held_[i])return 1;
        const int result=backend.WantNamed(Name(i));
        if(result==1)held_[i]=true;
        return result;
    }
public:
    void BeginAttempt(){
        look_=started_=lastPoll_=0;polled_=false;status_={};
    }
    // The native look collector may also report one of these names. Share the
    // retained reference with it rather than issuing a second want.
    template<class Backend> bool KnownWant(const char* name,Backend& backend,int& result){
        for(std::size_t i=0;i<Count;++i)if(std::string_view(name)==Name(i)){
            result=Acquire(i,backend);return true;
        }
        return false;
    }
    template<class Backend,class Current,class Identify>
    bool Poll(std::uint64_t look,std::uint64_t now,Backend& backend,Current current,Identify identify,std::string_view selectedFamily={}){
        if(polled_&&look_==look&&now>=lastPoll_&&now-lastPoll_<1000)return false;
        const auto* entry=nr::FindLook(look);
        if((!entry&&selectedFamily.empty())||!current())return false;
        const std::string_view outfit=entry?std::string_view(entry->name):selectedFamily;
        const auto family=outfit.substr(0,outfit.find('-'));
        const auto* rig=identify(family);
        PartnerBankStatus updated;
        const auto poll=[&](std::size_t i,unsigned& unknown,unsigned& wanted,unsigned& ready){
            const int acquired=Acquire(i,backend);
            if(acquired==0)++unknown;
            if(acquired==1){
                ++wanted;
                if(backend.LoadedNamed(Name(i))==1)++ready;
            }
        };
        if(rig&&rig->family==family){
            for(const auto i:rig->packages){
                if(i==tw_face_stream::NoPackage)continue;
                if(!updated.faceTotal)updated.facePackage=Name(i);
                ++updated.faceTotal;
                poll(i,updated.faceUnknown,updated.faceWanted,updated.faceReady);
            }
        }
        for(unsigned i=0;i<melee_assets::Banks.count;++i){
            if(melee_assets::Banks.entries[i].For(family))
                poll(FaceCount+i,updated.meleeUnknown,updated.meleeWanted,updated.meleeReady);
        }
        if(!current())return false;
        if(rig&&rig->family==family)tw_face_stream::Request(*rig);
        if(look_!=look||now<lastPoll_)started_=now;
        look_=look;lastPoll_=now;polled_=true;status_=updated;return true;
    }
    const PartnerBankStatus& Status()const{return status_;}
    // Overlap the prefetch with the outfit loader. A slow optional face bank
    // gets a bounded head start and continues polling after the verified spawn.
    bool WaitingForFace(std::uint64_t look,std::uint64_t now)const{
        return polled_&&look_==look&&status_.faceReady+status_.faceUnknown<status_.faceTotal&&
            now>=started_&&now-started_<2500;
    }
};
}
