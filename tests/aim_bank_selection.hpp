#pragma once
#include "../src/lib/join-run/assets.hpp"
#include <map>
#include <string>

namespace aim_bank_selection_tests {
using namespace native_join::appearance;
inline constexpr std::uint64_t Swim=0x973b10e1bc98ab63ull,Patrol=0xb24049aeb2888ba3ull,
    Dina=0x57e7ad8e62d36813ull,NpcDina=0xc9e19167573aee93ull;

inline constexpr char YoungEllieFace[]="anim-ellie-14-player-facial", PlayableDinaFace[]="dina-player-skel";
inline constexpr auto PlayableDinaBaseIndex=std::find(std::begin(nr::AppearancePackages),std::end(nr::AppearancePackages),
                                                     std::string_view(PlayableDinaFace))-std::begin(nr::AppearancePackages);
static_assert(PlayableDinaBaseIndex<std::size(nr::AppearancePackages));
struct Memory {
    static constexpr std::uintptr_t Base=0x10000,Record=Base+0x40,Actor=Base+0x100,
        Instance=Base+0x350,Resource=Base+0x480,Hierarchy=Base+0x540,Name=Base+0x600;
    std::array<std::uint8_t,0x700> bytes{};
    template<class T> bool Read(std::uintptr_t at,T& out)const{
        if(at<Base||at-Base>bytes.size()-sizeof(T))return false;
        std::memcpy(&out,bytes.data()+(at-Base),sizeof(T));return true;
    }
    template<class T> void Put(std::uintptr_t at,T v){std::memcpy(bytes.data()+(at-Base),&v,sizeof(v));}
    void Outfit(std::uint64_t look,const char* skeleton){
        Put(Record-8,0xbf24e1b6bade9dccull);Put(Record,look);Put(Record+0x10,Name);
        std::memcpy(bytes.data()+(Name-Base),skeleton,std::strlen(skeleton)+1);
    }
    void Rig(std::uint64_t look,std::uint32_t skeleton,std::uint32_t hierarchy){
        Put(Actor+0x180,look);Put(Actor+0x1c0,Instance);Put(Instance+0x28,Resource);
        Put(Resource+0x50,Hierarchy);Put(Instance+0xd8,Hierarchy);
        Put(Resource+0x34,skeleton);Put(Hierarchy+4,hierarchy);
    }
};
struct Registry {
    RetainedBaseWants base;
    std::map<std::string,int> wants,reads,loaded;
    bool absentYoung{};
    int Indexed(std::uint16_t index){
        return base.Want(index,[&](std::uint16_t id){++wants[nr::AppearancePackages[id]];return 1;});
    }
    int WantNamed(const char* name){
        return WantPartnerBank(name,[&](std::uint16_t index){return Indexed(index);},
            [&](const char* bank){++wants[bank];return absentYoung&&std::string_view(bank)==YoungEllieFace?0:1;});
    }
    int LoadedNamed(const char* name){++reads[name];return loaded[name];}
};
inline void Run(){
    const auto* youngBank=tw_face_stream::ForBody("ellie","ellie-14-skel");
    const auto* adult=tw_face_stream::ForBody("ellie","ellie-skel");
    const auto* playableDina=tw_face_stream::ForBody("dina","dina-player-skel");
    const auto* npcDina=tw_face_stream::ForBody("dina","dina-skel");
    Memory m;const auto read=[&](std::uintptr_t at,auto& v){return m.Read(at,v);};
    const auto record=[&](std::uint64_t look,std::string_view family){return FaceFromLookRecord(look,family,Memory::Record,read);};
    const auto bound=[&](std::uint64_t look,std::string_view family){return FaceFromBoundActor(look,family,Memory::Actor,read);};
    m.Outfit(Swim,"ellie-14-skel");
    Check(record(Swim,"ellie")==youngBank&&record(Patrol,"ellie")==nullptr,
        "Young Ellie's mounted skeleton belongs to the exact remote look");
    m.Put(Memory::Record-8,0ull);
    Check(record(Swim,"ellie")==nullptr,"a foreign record type cannot supply a face bank");
    m.Outfit(Swim,"ellie-skel");
    Check(record(Swim,"ellie")==adult,"the same unmodded Swim look retains both adult banks");
    m.Outfit(Swim,"ellie-14-skel-extra");
    Check(record(Swim,"ellie")==nullptr,"skeleton prefixes never select a bank");
    m.Outfit(Dina,"dina-player-skel");
    Check(record(Dina,"dina")==playableDina,"playable Dina selects the facial clips in her skeleton package");
    m.Outfit(NpcDina,"dina-skel");
    Check(record(NpcDina,"dina")==npcDina,"ordinary NPC Dina retains her authored family bank");

    m.Rig(Swim,0x9a018a16,0x1fc2728f);
    Check(bound(Swim,"ellie")==youngBank&&bound(Patrol,"ellie")==nullptr,
        "the bound actor's look, skeleton and hierarchy identify the mounted young Ellie");
    m.Put(Memory::Instance+0xd8,Memory::Resource);
    Check(bound(Swim,"ellie")==nullptr,"an animation resource in transition cannot identify a replacement rig");
    m.Rig(Dina,0x5810a940,0xa7f46141);
    Check(bound(Dina,"dina")==nullptr,"a foreign hierarchy cannot confirm the playable Dina bank");
    m.Rig(Dina,0x5810a940,0x7f459d9f);
    Check(bound(Dina,"dina")==playableDina,"both playable Dina rig IDs must agree");
    m.Rig(Patrol,0xaa644c88,0x5abe1b4c);
    Check(bound(Patrol,"ellie")==adult,"the reverse direction retains the adult patrol receiver");
    m.Rig(NpcDina,0x0a42ba10,0xa7f46141);
    Check(bound(NpcDina,"dina")==npcDina,"NPC Dina's live skeleton selects her own facial bank");

    const auto current=[]{return true;};Registry young;PartnerAnimationBanks banks;unsigned resolutions{};
    m.Outfit(Swim,"ellie-14-skel");
    const auto identify=[&](std::string_view family){++resolutions;return record(Swim,family);};
    Check(!banks.Poll(0,99,young,current,identify)&&!banks.Poll(Swim,99,young,[]{return false;},identify)&&!resolutions,
        "unknown looks and lost bindings cannot query or want a facial bank");
    Check(banks.Poll(Swim,100,young,current,identify)&&banks.Status().faceTotal==1&&banks.Status().faceWanted==1&&
        !banks.Status().faceReady&&std::string_view(banks.Status().facePackage)==YoungEllieFace&&
        banks.Status().meleeWanted==8&&young.wants.size()==9&&banks.WaitingForFace(Swim,100),
        "the mounted look requests the young facial bank, Ellie melee and the shared paired-action banks");
    int held{};
    Check(banks.KnownWant(YoungEllieFace,young,held)&&held==1&&young.wants[YoungEllieFace]==1&&
        !banks.Poll(Swim,1099,young,current,identify)&&resolutions==1&&!banks.WaitingForFace(Swim,2600),
        "the collector and optional poll share ownership, rate limit look reads and keep the spawn wait bounded");
    young.loaded[YoungEllieFace]=1;
    Check(banks.Poll(Swim,2700,young,current,identify)&&banks.Status().faceReady==1&&young.wants[YoungEllieFace]==1,
        "late arrival is credited to the verified young bank");
    banks.BeginAttempt();m.Outfit(Swim,"ellie-skel");
    Check(banks.Poll(Swim,2701,young,current,identify)&&banks.Status().faceTotal==2&&
        std::string_view(banks.Status().facePackage)=="anim-ellie-player-facial"&&
        young.wants["anim-ellie-player-facial"]==1&&young.wants["anim-ellie-facial-idles"]==1,
        "reusing a look in another attempt checks its new actual dependency");
    Registry missing;missing.absentYoung=true;PartnerAnimationBanks pending;m.Outfit(Swim,"ellie-14-skel");
    Check(pending.Poll(Swim,10,missing,current,identify)&&pending.Status().faceUnknown==1&&!pending.Status().faceReady&&
        !pending.WaitingForFace(Swim,10),"an unregistered optional bank is never reported ready and cannot stall spawn");

    for(bool baseFirst:{false,true}){
        Registry dina;PartnerAnimationBanks partner;dina.loaded[PlayableDinaFace]=1;
        if(baseFirst)Check(dina.Indexed(static_cast<std::uint16_t>(PlayableDinaBaseIndex))==1,"the base outfit holds Dina's skeleton");
        m.Rig(Dina,0x5810a940,0x7f459d9f);
        Check(partner.Poll(Dina,22,dina,current,[&](auto family){return bound(Dina,family);})&&
            dina.Indexed(static_cast<std::uint16_t>(PlayableDinaBaseIndex))==1&&partner.KnownWant(PlayableDinaFace,dina,held)&&held==1&&
            dina.base.Count()==1&&dina.wants[PlayableDinaFace]==1&&!dina.wants.contains("anim-dina-facial")&&
            partner.Status().faceTotal==1&&partner.Status().faceReady==1&&std::string_view(partner.Status().facePackage)==PlayableDinaFace,
            "playable Dina's base, collector and facial lookups retain one native want in either order");
    }
    Registry full;
    std::uint16_t firstRefused{};bool refused=false;
    for(std::uint16_t i=0;i<std::size(nr::AppearancePackages);++i){
        if(i==PlayableDinaBaseIndex)continue;
        if(full.Indexed(i)!=1&&!refused){firstRefused=i;refused=true;}
    }
    Check(refused&&full.base.Count()==383,"Dina retains one reserved slot after other outfits meet the optional budget");
    full.loaded[PlayableDinaFace]=1;
    PartnerAnimationBanks capped;
    Check(capped.Poll(Dina,22,full,current,[&](auto family){return bound(Dina,family);})&&full.base.Count()==384&&
        capped.Status().faceWanted==1&&capped.Status().faceReady==1&&full.wants[PlayableDinaFace]==1&&
        full.Indexed(firstRefused)!=1&&full.base.Count()==384,
        "Dina uses the reserved skeleton slot once while an additional off-budget package remains refused");
}
}
