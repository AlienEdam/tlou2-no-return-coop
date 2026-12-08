#pragma once
#include "../src/enemy_puppet_motion.hpp"
#include <fstream>
#include <iomanip>

namespace enemy_puppet_tests {
using guest_chase_tests::Require;
namespace puppet=standalone::enemy_puppet;
namespace loc=standalone::ordinary_locator;
using Id=std::uint64_t;

// Modeled inputs carry the guest's received packet and its recorded stock landing.
// The independent host draw is deliberately absent from this file.
inline void Archive(const char* input,const char* output,bool nativeDisplacement){
    std::ifstream in(input);
    std::ofstream out(output);
    unsigned track{},priorTrack{},ordinary{},fresh{},spatial{},continuous{};
    Id frame{},now{},seq{},received{},rows{};
    puppet::Pose recorded{},previousRecorded{},wire{},shown{};
    puppet::Playback playback;
    out<<std::setprecision(9);
    while(in>>track){
        in>>frame>>now>>continuous>>ordinary>>fresh>>spatial>>seq>>received;
        for(auto* pose:{&recorded,&wire})
            for(unsigned i=0;i<3;++i)in>>pose->position[i];
        Require(bool(in),"complete enemy puppet replay input");
        const bool sameDrawnRig=track==priorTrack&&continuous;
        const bool active=sameDrawnRig&&ordinary&&!spatial;
        const bool local=loc::SelectRootSource(true,false,fresh,false,loc::CopyMotion::Local)==loc::RootSource::Stock;
        // A retained frame uses the original journal's exact decimal readback during scoring.
        Require(local,"local replay preserves the archived, already evaluated rig");
        auto reason=puppet::Decision::LocalStock;
        if(!active){
            playback={};
            if(nativeDisplacement&&sameDrawnRig&&!spatial){
                // A writer can lose its body mapping while the same rig remains visible.
                // Carry that rig's native displacement from the previous displayed position.
                for(unsigned i=0;i<3;++i)
                    shown.position[i]=static_cast<float>(double(shown.position[i])+
                        (double(recorded.position[i])-previousRecorded.position[i]));
            }else shown=recorded;
        }else{
            const standalone::enemy_roots::Sample packet{wire,track,0,static_cast<std::uint32_t>(seq),static_cast<std::uint32_t>(received*1000)};
            reason=playback.Draw(shown,fresh?&packet:nullptr,seq,received,frame,now);
            shown=playback.shown;
        }
        out<<track<<' '<<frame<<' '<<local<<' '<<static_cast<unsigned>(reason);
        for(unsigned i=0;i<3;++i)out<<' '<<shown.position[i];
        out<<'\n';previousRecorded=recorded;priorTrack=track;++rows;
    }
    Require(rows&&in.eof()&&out.good(),"complete chronological puppet readbacks");
    std::cout<<"PASS archived enemy puppet and local controls on "<<rows<<" draws\n";
}

template<class Readback> void SignedStun(const standalone::r20_awareness::Binding& guest,nr_enemy::Link route,
                                        Id scope,unsigned slot,Id at,Readback readback){
    namespace awareness=standalone::r20_awareness;
    auto& receiver=standalone::r15_awareness::channel.authority;
    auto sender=std::make_unique<awareness::Authority>();
    auto from=route;from.host=true;auto host=guest;host.npc.id=guest.target.hostId;
    Require(host.Valid(true)&&guest.Valid(false),"stun receipt identifies both physical players and the mapped infected");
    receiver.Begin(route,scope,at,true);sender->Begin(from,scope,at,true);
    sender->ObserveHost(from,scope,slot,host,at,false,{},0,awareness::Stun::Active);
    receiver.Guest(route,scope,slot,guest,at);
    nr_enemy::Signer signer{encounter_join::Digest{19,27}};
    auto sign=[&](auto bytes){return signer.Mac(bytes);};
    auto verify=[&](auto bytes,auto mac){auto check=sign(bytes);return std::equal(check.begin(),check.end(),mac.begin(),mac.end());};
    for(unsigned i=0;i<2;++i){
        auto request=[&](auto data){sender->Receive(data,from,scope,at,verify);};
        auto answer=[&](auto data){receiver.Receive(data,route,scope,at,verify);};
        receiver.Send(route,scope,at,sign,request);sender->Send(from,scope,at,sign,answer);
    }
    const auto proof=receiver.ReadGuestState(route,scope,guest,at);
    Require(proof&&proof->stun==awareness::Stun::Active,"authenticated stun reaches the guest for this generation");
    readback();
    receiver.Begin(route,scope,at,false);
}

inline void ClockControls(){
    puppet::Playback model;
    puppet::Pose rig{},arrival{};arrival.position[0]=20;arrival.rotation={0,1,0,0};
    standalone::enemy_roots::Sample sample{arrival,11,0,1,100000};
    using D=puppet::Decision;
    Require(model.Draw(rig,&sample,1,100,1,100)==D::Follow&&model.shown.position==rig.position,
            "a fresh stream begins at the displayed transform");
    model.Draw(rig,&sample,1,100,2,116);
    Require(model.shown.position[0]>0&&model.shown.position[0]<=.5761f&&model.shown.rotation!=rig.rotation,
            "one bounded step blends translation and rotation");
    auto once=model.shown;
    model.Draw(arrival,nullptr,0,0,2,126);
    Require(model.shown.position==once.position&&model.shown.rotation==once.rotation,"all writers reuse the same pose");
    Require(model.Draw(once,nullptr,0,0,3,132)==D::Hold&&model.shown.position==once.position,"packet loss holds the displayed rig");
    sample.sequence=2;sample.capturedUs=148000;sample.body.position[0]=21;
    Require(model.Draw(once,&sample,2,148,4,148)==D::Follow,"a recovered stream begins at the held rig");
    sample.sequence=1;sample.capturedUs=100000;
    Require(model.Draw(once,&sample,1,100,5,164)==D::Hold,"a reordered packet cannot move the copy");
    model={};sample.body=rig;sample.sequence=1;sample.capturedUs=100000;
    model.Draw(rig,&sample,1,100,1,100);
    sample.body.position[0]=30;sample.sequence=2;sample.capturedUs=116000;
    Require(model.Draw(rig,&sample,2,116,2,116)==D::Follow&&model.shown.position[0]<1,"one large host packet is bounded");
    sample.sequence=3;sample.capturedUs=132000;
    Require(model.Draw(model.shown,&sample,3,132,3,132)==D::Spatial&&model.shown.position[0]==30,
            "a confirmed host relocation has its exact landing");
}

template<class Clock,class StockSetter>
void ReferencePriority(const standalone::enemy_animation::Map& map,standalone::infected_archetype::Kind kind,Id now,Clock clock,StockSetter stockSetter){
    namespace opts=standalone::playback_options;
    namespace en=standalone::enemies;
    using D=puppet::Decision;
    using S=puppet::Site;
    static std::uintptr_t heldBody;
    static Id through;
    heldBody=map.actor;through=now;
    const auto priorReader=opts::referenceHold.exchange(+[](std::uintptr_t body,Id at){return heldBody==body&&at<=through;});
    const bool priorReference=opts::reference.exchange(true),priorRoot=opts::ownerRoot.load();
    unsigned writes{};
    const auto present=[&](S site,bool acquireAtWrite=false){
        return en::DrivePuppet(map,kind,site,now,clock,[&](const auto&,const auto& current){
            if(acquireAtWrite)heldBody=map.actor;
            if(!current())return false;
            ++writes;return true;
        },nullptr);
    };
    for(bool ownerRoot:{false,true}){
        opts::ownerRoot=ownerRoot;
        Require(stockSetter(),"the native setter passes through the stock pose while a signed reference owns this infected");
        for(auto site:{S::Navigation,S::Presenter})
            Require(present(site)==D::Signed&&writes==0,"the live signed role owns its infected at every puppet writer");
    }
    heldBody=0;
    Require(present(S::Presenter,true)==D::Changed&&writes==0,"a signed reference acquired at submission cancels puppet placement");
    through=now-1;
    Require(present(S::Presenter)==D::Follow&&writes==1,"an expired reference gives the infected back to puppet playback");
    heldBody=map.actor+1;through=now;
    Require(present(S::Presenter)==D::Follow&&writes==2,"a reference on a different body leaves this puppet free");
    heldBody=map.actor;opts::reference=false;
    Require(present(S::Presenter)==D::Follow&&writes==3,"native pair playback ignores the reference reader");
    opts::referenceHold=priorReader;opts::reference=priorReference;opts::ownerRoot=priorRoot;
}
}
