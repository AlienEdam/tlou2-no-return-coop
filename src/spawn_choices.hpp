#pragma once
#include "wave_trace.hpp"
#include "session_evidence.hpp"
#include "spawn_partner.hpp"
#include "spawn_distance.hpp"
#include "lib/run-join/encounter-start/start_core.hpp"
#include <bit>
#include <sstream>
#include <span>

namespace standalone::spawn_choices {
using wave_trace::Id;
using encounter_start::Sid;
// RegionTest records the original answer. Only AvoidPartner can add an occupied region.
inline constexpr Id AvoidPartner=Sid("nr-wave-avoid-partner");
inline constexpr Id RootFrame=Sid("nr-wave-root-frame"),RegionTest=Sid("nr-wave-player-region"),
    Region=Sid("nr-wave-region-result"),Occupied=Sid("nr-wave-occupied-test"),
    Together=Sid("nr-wave-together-test"),Available=Sid("nr-wave-available-test"),
    Sight=Sid("nr-wave-sight-result"),Retry=Sid("nr-wave-retry-region"),Empty=Sid("nr-wave-empty-group"),
    Door=Sid("nr-wave-door-check"),Anchor=Sid("nr-wave-anchor-check"),Pick=Sid("nr-wave-picked-marker"),
    Missing=Sid("nr-wave-missing-locator"),
    ClearBegin=Sid("nr-wave-clear-begin"),ClearPoint=Sid("nr-wave-clear-point"),ClearPick=Sid("nr-wave-clear-pick");
inline constexpr std::array Commands{RootFrame,RegionTest,AvoidPartner,Region,Occupied,Together,Available,Sight,Retry,Empty,Door,Anchor,Pick,Missing,ClearBegin,ClearPoint,ClearPick};
inline constexpr std::array Reasons{"unknown","player region","no positions","already used","distance rank","accepted"};
enum class RegionCheck : unsigned char { None, Player, Locator, Skipped };
struct Row {
    wave_trace::Room room{};
    Id scope{},tick{},frame{},marker{},region{},anchor{},playerSymbol{},spawner{},initial{},index{},authored{},choices{};
    evidence::Point position{},p1{},p2{};
    bool host{};
    RegionCheck check{};
    unsigned localInside{2},partnerInside{2};
    evidence::Point ownerRoot{};
    Id received{},ownerSeq{},ownerStream{},ownerLife{},pass{},raw{};
    const char* decision{};
    bool effective{};
    const char* stage{};
    const char* result{};
    void Write(std::ostream& o)const{
        o<<"{\"stage\":\""<<stage<<"\",\"result\":\""<<result<<"\",\"hostBoot\":"<<room.host<<",\"guestBoot\":"<<room.guest
         <<",\"run\":"<<room.run<<",\"encounter\":"<<room.encounter<<",\"scope\":"<<scope<<",\"tick\":"<<tick
         <<",\"frame\":"<<frame<<",\"marker\":"<<marker<<",\"region\":"<<region<<",\"playerSymbol\":"<<playerSymbol;
        o<<",\"host\":"<<host;
        if(check==RegionCheck::Skipped){
            o<<",\"tested\":false,\"test\":null,\"skipReason\":\"earlier match\"";
        }else if(check==RegionCheck::Locator){
            o<<",\"tested\":true,\"test\":\"locator-in-region?\"";
        }else if(check==RegionCheck::Player){
            o<<",\"tested\":true,\"test\":\"player-in-region?\"";
            o<<",\"argument\":2,\"localRootInRegion\":"<<(localInside==2?"null":localInside?"true":"false")
             <<",\"partnerRootInRegion\":"<<(partnerInside==2?"null":partnerInside?"true":"false");
        }
        if(anchor)o<<",\"anchor\":"<<anchor;
        if(decision){
            o<<",\"raw\":"<<raw<<",\"effective\":"<<effective<<",\"pass\":"<<pass
             <<",\"reason\":\""<<decision<<"\",\"ownerStream\":"<<ownerStream<<",\"ownerLife\":"<<ownerLife
             <<",\"ownerSequence\":"<<ownerSeq<<",\"sampleAgeMs\":";
            if(received&&tick>=received)o<<tick-received;else o<<"null";
            o<<",\"ownerRoot\":";ownerRoot.Json(o);
        }
        if(spawner)o<<",\"spawner\":"<<spawner<<",\"stockMarker\":"<<initial<<",\"row\":"<<index<<",\"authoredCount\":"<<authored
                    <<",\"stockChoices\":"<<choices;
        o<<",\"point\":";position.Json(o);o<<",\"player\":";p1.Json(o);o<<",\"partner\":";p2.Json(o);
        o<<",\"playerDistance\":";evidence::Distance(o,position,p1);o<<",\"partnerDistance\":";
        evidence::Distance(o,position,p2);o<<"}\n";
    }
};
template<class Current>
Id Decision(std::span<const Id> a,void* context,Id tick,Current current,Row& r){
    const auto probe=spawn_partner::pending;
    spawn_partner::pending={};
    if(a.size()!=7||a[0]!=AvoidPartner)return 0;
    const auto why=probe.Decide(context,a[1],a[5],a[6],a[2],a[3],a[4],tick,current);
    r.stage="region decision";r.region=a[1];r.raw=a[2];r.effective=a[2]||!why;
    r.result=r.effective?"occupied":"stock checks";r.pass=a[5]==2?2:1;
    r.decision=why?why:"partner inside";
    r.ownerSeq=probe.sample.sequence;r.ownerStream=probe.sample.stream;r.ownerLife=probe.sample.life;
    r.received=probe.sample.received;r.ownerRoot=probe.sample.point;
    return why?0:1;
}
inline bool Decode(std::span<const Id> a,Row& r){
    if(a.empty())return false;
    const auto cmd=a[0];
    if(cmd==RegionTest&&a.size()==5&&a[3]<=2&&a[4]<=2){
        r.check=RegionCheck::Player;
        r.stage="player-in-region?";r.region=a[1];r.result=a[2]?"inside":"outside";
        r.localInside=static_cast<unsigned>(a[3]);r.partnerInside=static_cast<unsigned>(a[4]);
    }else if(cmd==Region&&a.size()==3&&a[2]<Reasons.size()){
        r.stage="region";r.region=a[1];r.result=Reasons[a[2]];
    }else if(((cmd==Occupied||cmd==Together)&&a.size()==5)||
             (cmd==Available&&a.size()==6&&a[5]<=1)){
        r.stage=cmd==Occupied?"player region":cmd==Together?"selected region":"available region";
        const bool skipped=cmd==Available&&a[5]!=0;
        r.check=skipped?RegionCheck::Skipped:RegionCheck::Locator;
        r.marker=a[1];r.region=a[2];r.playerSymbol=skipped?0:a[3];
        r.result=skipped?"not tested":a[4]?"inside":"outside";
    }else if(cmd==Sight&&a.size()==3){
        r.stage="raycast";r.marker=a[1];r.result=a[2]?"safe":"unsafe";
    }else if((cmd==Retry||cmd==Empty)&&a.size()==1){
        r.stage="raycast";r.result=cmd==Retry?"retry region":"clear group";
    }else if((cmd==Anchor||cmd==Door)&&a.size()==7){
        r.stage=cmd==Anchor?"last anchor":"doorway";r.marker=a[1];r.anchor=a[2];r.result=a[3]?"inside":"outside";
        std::array<float,3> p{};
        for(unsigned i=0;i<3;++i)p[i]=std::bit_cast<float>(static_cast<unsigned>(a[i+4]));
        r.position=evidence::Point::From(p);
    }else if(cmd==Missing&&a.size()==3){
        r.stage="doorway";r.marker=a[1];r.anchor=a[2];r.result="missing locator";
    }else if(cmd==Pick&&a.size()==7){
        r.stage="before wait-spawn-npc";r.index=a[1];r.authored=a[2];r.spawner=a[3];r.initial=a[4];r.marker=a[5];r.choices=a[6];
        r.result=r.initial!=r.marker?"changed marker":r.choices?"stock marker":"schema fallback";
    }else return false;
    return true;
}
// Keep candidate traffic separate so it cannot evict any birth, binding or call.
template<unsigned N> class Journal {
    std::array<Row,N> rows_{};
    std::atomic_flag writing_=ATOMIC_FLAG_INIT;
    std::atomic<unsigned> size_{},lost_{};
public:
    unsigned Size()const{return size_.load(std::memory_order_acquire);}
    unsigned Lost()const{return lost_.load();}
    bool Full()const{return Size()==N;}
    void Note(const Row& row){
        if(writing_.test_and_set(std::memory_order_acquire)){++lost_;return;}
        const auto n=Size();
        if(n<N){rows_[n]=row;size_.store(n+1,std::memory_order_release);}
        else ++lost_;
        writing_.clear(std::memory_order_release);
    }
    std::string Line(unsigned n)const{
        std::ostringstream o;o.imbue(std::locale::classic());rows_[n].Write(o);return o.str();
    }
};
inline Journal<32768> journal;
inline wave_trace::Output output;
inline std::atomic<unsigned> observedActions{};
inline std::string Status(){
    using std::to_string;
    return "{\"actionMask\":"+to_string(observedActions.load())+",\"records\":"+to_string(journal.Size())+
        ",\"dropped\":"+to_string(journal.Lost())+",\"saved\":"+to_string(output.saved.load())+
        ",\"full\":"+to_string(output.full||journal.Full())+",\"failed\":"+to_string(output.failed.load())+"}";
}
}
