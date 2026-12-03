#pragma once
#include "../action-follow/look_catalog.hpp"
#include "../../method6/src/online-multiplayer/action-follow/peer_face_assets.hpp"
#include <array>
#include <cstdint>
#include <string_view>

namespace native_join::appearance {
// r97 requests the face matching the peer's actual outfit. Both infected-melee
// banks are shared retarget sources, irrespective of the selected character.
inline constexpr std::array MeleeBanks{"anim-melee-abby-inf-t2","anim-melee-ellie-inf-t2"};
inline constexpr char YoungEllieFace[]="anim-ellie-14-player-facial";
inline constexpr char PlayableDinaFace[]="dina-player-skel";
enum class FaceRig { Unresolved,Family,YoungEllie,PlayableDina };

// A look's parts can reference other characters' skeletons for retargeting.
// Its typed LookData record names the selected skeleton at +0x10.
template<class Read>
FaceRig FaceFromLookRecord(std::uint64_t look,std::string_view family,std::uintptr_t record,Read read){
    if(family!="ellie"&&family!="dina")return FaceRig::Family;
    std::uint64_t type{},actual{};std::uintptr_t name{};
    if(record<0x10008||(record&7)||!read(record-8,type)||type!=0xbf24e1b6bade9dccull||
       !read(record,actual)||actual!=look||!read(record+0x10,name)||name<0x10000)return FaceRig::Unresolved;
    const std::string_view expected=family=="ellie"?"ellie-14-skel":PlayableDinaFace;
    for(std::size_t i=0;i<=expected.size();++i){
        char value{};
        if(!read(name+i,value))return FaceRig::Unresolved;
        if(value!=(i==expected.size()?'\0':expected[i]))return FaceRig::Family;
    }
    return family=="ellie"?FaceRig::YoungEllie:FaceRig::PlayableDina;
}

// A bound actor's live animation resource takes precedence over the outfit
// record. Check the hierarchy mirror and the resource again before using it.
template<class Read>
FaceRig FaceFromBoundActor(std::uint64_t look,std::string_view family,std::uintptr_t actor,Read read){
    if(family!="ellie"&&family!="dina")return FaceRig::Family;
    std::uint64_t actual{};std::uintptr_t instance{},resource{},hier{},mirror{},confirm{};
    std::uint32_t skeleton{},hierarchy{};
    if(!actor||!read(actor+0x180,actual)||actual!=look||
       !read(actor+0x1c0,instance)||!instance||!read(instance+0x28,resource)||!resource||
       !read(resource+0x50,hier)||!hier||!read(instance+0xd8,mirror)||mirror!=hier||
       !read(resource+0x34,skeleton)||!skeleton||!read(hier+4,hierarchy)||!hierarchy||
       !read(actor+0x1c0,confirm)||confirm!=instance||!read(instance+0x28,confirm)||confirm!=resource||
       !read(resource+0x50,confirm)||confirm!=hier)return FaceRig::Unresolved;
    if(family=="ellie"&&skeleton==0x9a018a16u&&hierarchy==0x1fc2728fu)return FaceRig::YoungEllie;
    if(family=="dina"&&skeleton==0x5810a940u&&hierarchy==0x7f459d9fu)return FaceRig::PlayableDina;
    return FaceRig::Family;
}
struct PartnerBankStatus {
    const char* facePackage="";
    unsigned faceTotal{},faceWanted{},faceReady{},faceUnknown{};
    unsigned meleeWanted{},meleeReady{},meleeUnknown{};
};
class PartnerAnimationBanks {
    static constexpr auto FamilyCount=nr::PeerFaceBanks.size();
    static constexpr auto FaceCount=FamilyCount+2;
    static constexpr auto Count=FaceCount+MeleeBanks.size();
    std::array<bool,Count> held_{};
    std::uint64_t look_{},started_{},lastPoll_{};
    bool polled_{};
    PartnerBankStatus status_;
    static const char* Name(std::size_t i){
        if(i<FamilyCount)return nr::PeerFaceBanks[i].package;
        if(i==FamilyCount)return YoungEllieFace;
        if(i==FamilyCount+1)return PlayableDinaFace;
        return MeleeBanks[i-FaceCount];
    }
    static bool Selected(std::size_t i,std::string_view family,FaceRig rig){
        if(rig==FaceRig::YoungEllie&&family=="ellie")return i==FamilyCount;
        if(rig==FaceRig::PlayableDina&&family=="dina")return i==FamilyCount+1;
        return rig!=FaceRig::Unresolved&&i<FamilyCount&&nr::PeerFaceBanks[i].character==family;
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
    bool Poll(std::uint64_t look,std::uint64_t now,Backend& backend,Current current,Identify identify){
        if(polled_&&look_==look&&now>=lastPoll_&&now-lastPoll_<1000)return false;
        const auto* entry=nr::FindLook(look);
        if(!entry||!current())return false;
        const std::string_view outfit=entry->name;
        const auto family=outfit.substr(0,outfit.find('-'));
        const auto rig=family=="ellie"||family=="dina"?identify(family):FaceRig::Family;
        PartnerBankStatus updated;
        for(std::size_t i=0;i<Count;++i){
            const bool face=i<FaceCount;
            if(face){
                if(!Selected(i,family,rig))continue;
                if(!updated.faceTotal)updated.facePackage=Name(i);
                ++updated.faceTotal;
            }
            const int acquired=Acquire(i,backend);
            if(acquired==0){++(face?updated.faceUnknown:updated.meleeUnknown);continue;}
            if(acquired!=1)continue;
            ++(face?updated.faceWanted:updated.meleeWanted);
            if(backend.LoadedNamed(Name(i))==1)++(face?updated.faceReady:updated.meleeReady);
        }
        if(!current())return false;
        if(look_!=look||now<lastPoll_)started_=now;
        look_=look;lastPoll_=now;polled_=true;status_=updated;return true;
    }
    template<class Backend,class Current> bool Poll(std::uint64_t look,std::uint64_t now,Backend& backend,Current current){
        return Poll(look,now,backend,current,[](std::string_view){return FaceRig::Family;});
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
