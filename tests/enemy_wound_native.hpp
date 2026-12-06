#pragma once
#include "../src/enemy_wound_native.hpp"
#include <cstdio>
#include <stdexcept>

namespace r262_enemy_wound_native_tests {
namespace native=standalone::enemy_wound_native;
using native::Id;
using native::Ptr;
using native::Fields;
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class T> void Write(Ptr at,const T& v){std::memcpy(reinterpret_cast<void*>(at),&v,sizeof(v));}
inline constexpr Id Weapon=0x226ce34a4802fa8cULL,Table=0xf62375983134f175ULL;
inline constexpr Id Head=0xe5986422566daccfULL,Chest=0x124dba87990a8635ULL;
inline unsigned draws{};
inline Ptr expectedAsset{};
inline std::uint8_t returnSeverity{};
inline unsigned changedIndex{},changedLevel{};
inline bool extraRegion{};
inline Ptr __fastcall Draw(Ptr output,Ptr record,Ptr actor,std::uint8_t mode,Ptr,std::uint8_t,Ptr){
    Ptr selected{};Require(standalone::r15_audio::identity::Read(record,selected)&&selected==expectedAsset&&mode==2,"wrong wound renderer");
    Write(output+0x18,returnSeverity);
    const auto update=static_cast<std::uint32_t>(changedLevel<<16);
    Write(actor+0x1a40+4*changedIndex,update);++draws;
    if(extraRegion)Write(actor+0x1a40,std::uint32_t{3u<<16});
    return output;
}
struct Art{
    alignas(16) std::array<std::byte,0xe0> bytes{};
    alignas(16) std::array<std::byte,0xe8> record{};
    Ptr def(){return reinterpret_cast<Ptr>(bytes.data());}
    Ptr descriptor(){return reinterpret_cast<Ptr>(record.data());}
    Art(Id region){Write(def()+8,1u);Write(def()+0x10,region);Write(descriptor(),def());Write(descriptor()+0x18,Table);}
};
inline Fields Pick(Art& art,Id sid,unsigned index,unsigned level,std::uint8_t severity){
    native::Owner owner;owner.input.weapon=Weapon;owner.Remember(art.def(),sid);
    Fields f{};
    Require(native::SelectedFields(owner,art.descriptor(),f,[&](Id name,Id table){return name==sid&&table==Table?art.def():0;}),
        "only an actual authored selection enters the message");
    native::Levels before{},after{};after[index]=level<<16;
    Require(native::Observed(f,before,after,severity,false),"game returned chosen appearance");
    return f;
}
inline void Run(){
    Art removed{Head},intact{Head},torso{Chest};
    const auto head=Pick(removed,0x55a1,0,3,3);
    const auto ear=Pick(intact,0x55a2,0,1,1);
    const auto chest=Pick(torso,0x55a3,4,1,1);
    Require(head.effect!=ear.effect&&head.joint==ear.joint&&ear.effect!=chest.effect&&chest.joint!=head.joint,
            "destructive head, intact head and lethal torso retain three actual authored choices");
    native::Levels plain{};Fields none{};none.weapon=Weapon;
    Require(!native::Observed(none,plain,plain,0,false),"a hit without a selected wound never creates one");
    native::Owner owner;owner.input.weapon=Weapon;owner.Remember(removed.def(),head.effect);
    Require(!native::SelectedFields(owner,removed.descriptor(),none,[](Id,Id){return Ptr{};}),"missing typed resource refuses");
    Require(!native::SelectedFields(owner,torso.descriptor(),none,[](Id,Id){return Ptr{};}),"different candidate refuses");
    owner.Remember(removed.def(),head.effect,Table);Write(removed.descriptor()+0x18,Id{});
    Require(native::SelectedFields(owner,removed.descriptor(),none,[&](Id n,Id t){return n==head.effect&&t==Table?removed.def():0;})&&none.table==Table,
            "model-specific empty table lane recovered from the observed typed lookup");
    Write(removed.descriptor()+0x18,Table);
    alignas(16) std::array<std::byte,0x1c80> npc{};
    const auto victim=reinterpret_cast<Ptr>(npc.data());
    const auto previous=native::applyOriginal;native::applyOriginal=Draw;draws=0;
    auto play=[&](Art& art,const Fields& value,unsigned region,unsigned grade){
        npc.fill(std::byte{});
        alignas(16) std::array<std::byte,0x50> output{};output.fill(std::byte{0xcc});
        expectedAsset=art.def();returnSeverity=value.severity;changedIndex=region;changedLevel=grade;
        native::Peer peer{victim,expectedAsset,0,&value};
        native::ShowSelected(peer,reinterpret_cast<Ptr>(output.data()),art.descriptor(),victim,0);
        Require(peer.entered&&peer.matched&&peer.applied,"observed native result agrees on target");
        Require(std::all_of(output.begin(),output.begin()+0x48,[](auto b){return b==std::byte{};}),"named helper gets empty result after rendering");
    };
    play(removed,head,0,3);play(intact,ear,0,1);play(torso,chest,4,1);
    auto plainHit=chest;plainHit.severity=1;plainHit.changedRegions=0;plainHit.levels={};
    play(torso,plainHit,4,0);
    native::Peer wrong{victim,removed.def(),0,&head};alignas(16) std::array<std::byte,0x50> neutral{};
    native::ShowSelected(wrong,reinterpret_cast<Ptr>(neutral.data()),torso.descriptor(),victim,0);
    Require(draws==4&&!wrong.matched&&!wrong.applied,"refuse a valid name that selected a different local mesh without issuing");
    npc.fill(std::byte{});expectedAsset=torso.def();returnSeverity=1;changedIndex=4;changedLevel=1;extraRegion=true;
    native::Peer badResult{victim,expectedAsset,0,&chest};
    native::ShowSelected(badResult,reinterpret_cast<Ptr>(neutral.data()),torso.descriptor(),victim,0);
    Require(badResult.entered&&badResult.matched&&!badResult.applied,"extra head alteration on a torso draw is detected");
    extraRegion=false;npc.fill(std::byte{});
    alignas(16) native::Descriptor corpse{};corpse.asset=torso.def();corpse.table=Table;
    native::Peer afterDeath{victim,expectedAsset,0,&chest};
    Require(native::FromCorpse(afterDeath,corpse)&&afterDeath.applied&&draws==6,
        "the already-dead NPC uses the selected lower visual route without the named helper or gameplay attack");
    const native::Levels clean{};
    auto plan=clean;plan[0]=3u<<16;
    Require(!native::FitsPlan(clean,plan,chest),"unexpected destructive head in the local torso descriptor refused before the draw");
    const standalone::r15_audio::identity::Body identity{10,11,12};
    native::AppearanceReceipt last{identity,30,torso.def(),15,200,chest,clean};
    Require(last.Covers(identity,30,torso.def(),15,299,chest,clean)&&!last.Covers(identity,30,torso.def(),16,299,chest,clean)&&
        !last.Covers({10,11,13},30,torso.def(),15,299,chest,clean)&&!last.Covers(identity,30,intact.def(),15,299,ear,clean)&&
        !last.Covers(identity,30,torso.def(),15,299,plainHit,clean),"only the same current previously presented resource can be acknowledged without another draw");
    native::applyOriginal=previous;
    native::Pose home{{10,0,0,1},{0,0,0,1}},away{{-8,0,3,1},{0,1,0,0}};
    Fields local=head;native::Vec point{},ray{};
    Require(native::Localize(local,home,{11,2,1},{1,0,0})&&native::Project(local,away,point,ray)&&
        point==native::Vec{-9,2,2}&&ray==native::Vec{-1,0,0},"contact follows observer's translated and rotated corpse");
    native::Pose bad=home;bad.rotation={0,0,0,0};Require(!native::Project(local,bad,point,ray),"invalid orientation refused");
    alignas(16) std::array<std::byte,0x650> fake{};
    const Ptr object=reinterpret_cast<Ptr>(fake.data());Write(object+0x610,Ptr{0x123456});
    Require(native::MatchingReplayComponent(0x123456,object)&&!native::MatchingReplayComponent(0x123457,object)&&
            !native::MatchingReplayComponent(0,object),"only the exact native replay component can suppress its own effect");
    const standalone::r15_audio::identity::Body localSeat{1,2,3},peerSeat{4,5,6};
    Require(native::MirroredFirearm(true,0x123456,object,peerSeat,peerSeat)&&!native::MirroredFirearm(true,0x123456,object,localSeat,peerSeat)&&
        !native::MirroredFirearm(false,0x123456,object,peerSeat,peerSeat),"simultaneous physical shooter and previous-revision shots retain native FX");
    Write(object+0x108,static_cast<std::uint32_t>(0x10001));
    Require(!standalone::enemy_animation::RootParentReadable(object,0),"invalid BoundFrame parent stops before the native world-pose lookup");
    const auto text=native::Details(head);
    Require(text.find(std::to_string(head.effect))!=std::string::npos&&text.find("\"regionLevels\":[3,")!=std::string::npos,"field receipt preserves the selected wound");
    std::puts("PASS r262 native firearm wound selection preserves changed and intact heads, torso, placed injuries and single application");
}
}
