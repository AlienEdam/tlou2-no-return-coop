#pragma once
#include "../src/pair_reference.hpp"
#include "owner_role_draws.hpp"
#include <iomanip>

namespace reference_playback_tests {
using namespace standalone;
using namespace bystander;
struct ChannelSample {float phase{};Pose pose{};};
struct Script {
    std::array<std::vector<ChannelSample>,2> channels{};
    std::array<Id,2> ids{11,12};
    std::array<float,2> lengths{1,1};
    mutable LayerPhases animated=MissingLayers;
    mutable Roots placed{};
    mutable unsigned sets{},plays{};
    unsigned Role(Id entity)const{Check(entity==ids[0]||entity==ids[1],"copy or infected role");return entity==ids[1];}
    float Seconds(Id entity,Id)const{return lengths[Role(entity)];}
    bool Aligned(Id entity,Id,const Pose&,float phase,Pose& out)const{
        const auto& rows=channels[Role(entity)];
        if(rows.empty())return false;
        auto right=std::lower_bound(rows.begin(),rows.end(),phase,[](const auto& row,float t){return row.phase<t;});
        if(right==rows.end()){out=rows.back().pose;return true;}
        if(right==rows.begin()){out=right->pose;return true;}
        const auto& left=right[-1];const float weight=(phase-left.phase)/(right->phase-left.phase);
        out=left.pose;
        for(unsigned i=0;i<3;++i)out.position[i]+=(right->pose.position[i]-left.pose.position[i])*weight;
        out.rotation=player_math::BlendRotation(left.pose.rotation,right->pose.rotation,weight);return true;
    }
    std::optional<float> CurrentPhase(Id entity,Id)const{
        const float t=animated[Role(entity)];return t<0?std::nullopt:std::optional<float>{t};
    }
    template<class Current> bool PlayLayer(Id entity,Id,const Pose* reference,float phase,float,Current current)const{
        if(!reference||!current())return false;
        ++plays;animated[Role(entity)]=phase;return true;
    }
    bool Place(Id entity,const Pose& pose)const{++sets;placed[Role(entity)]=pose;return true;}
};
inline void Run(){
    namespace opts=playback_options;
    using G=player_traversal::Gate;
    const auto previousPair=opts::reference.load(),previousRoot=opts::ownerRoot.load();
    auto f=r232_tests::Example();f.referencePhases=LayerPhases{.2f,.7f};
    opts::Configure(L"native",L"legacy",L"owner");
    Check(!opts::ownerRoot&&!UsesReference(f),"explicit legacy wins over alias and native passes the existing frame");
    opts::Configure(L"reference",L"",L"owner");
    Check(opts::ownerRoot&&UsesReference(f),"both switches and the compatibility alias");
    auto old=f;old.referencePhases.reset();Check(!UsesReference(old),"older format keeps old dispatch");
    using namespace r232_tests;
    for(bool host:{false,true}){
        Channel owner(host),observer(host);std::vector<std::uint8_t> bytes;
        owner.Publish(1,100,f,true);
        owner.SendFrames(Link(host),1,101,Sign,[&](Bytes b){bytes.assign(b.begin(),b.end());},true,true,true,true,true,true);
        const auto recv=[&](const auto& packet,bool capable){return observer.Receive(packet,Link(!host),1,102,Verify,true,true,true,true,true,capable);};
        Check(bytes[3]==(host?'A':'9')&&!recv(bytes,false),"opt-in generation on either seat");
        auto bad=bytes;bad[TicketPayloadBytes]^=1;
        Check(!recv(bad,true)&&recv(bytes,true),"authenticated phase extension");
        const auto row=observer.Pop(1);Check(row&&row->frame.referencePhases==f.referencePhases&&row->frame.move.reference==f.move.reference,"owner reference and both phases round trip");
        Check(recv(bytes,true)&&!observer.Pop(1),"duplicate does not restart pair");
    }
    for(bool nativeSeatIsHost:{false,true}){
        namespace melee=standalone::r97_melee;
        melee::Messages nativeSeat{melee::Stream::PlayerDodges},refSeat{melee::Stream::PlayerDodges};
        const auto nativeLink=Link(nativeSeatIsHost),refLink=Link(!nativeSeatIsHost);
        std::vector<std::vector<std::uint8_t>> regular,wanted;
        auto collect=[](auto& packets){return [&packets](Bytes b){packets.emplace_back(b.begin(),b.end());return true;};};
        auto nativeOut=collect(regular),referenceOut=collect(wanted);
        opts::reference=false;
        nativeSeat.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(nativeLink,1,nativeLink.at,Sign,nativeOut,true);
        opts::reference=true;
        refSeat.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(refLink,1,refLink.at,Sign,referenceOut,true);
        for(const auto& b:regular)refSeat.Receive(b,refLink,1,refLink.at,Verify);
        for(const auto& b:wanted)nativeSeat.Receive(b,nativeLink,1,nativeLink.at,Verify);
        Check(nativeSeat.PeerWantsReference(1)&&!refSeat.PeerWantsReference(1)&&!nativeSeat.PeerWantsReference(2),
              "only the requesting observer activates the scoped reference producer on the opposite seat");
    }
    Script api;
    for(unsigned i=0;i<2;++i){Pose a{},b{};a.position[0]=float(i);b=a;b.position[2]=2;api.channels[i]={{0,a},{1,b}};}
    f.move.reference={};f.move.reference.position[1]=3;f.move.seconds={1,1};
    ReferenceLayers layers;Check(!layers.Draw(api,f.move,api.ids,*f.referencePhases,0,[]{return true;}),"place both ordered clips");
    Check(api.plays==2&&api.sets==2&&api.placed[0].position[1]==3&&std::abs(api.placed[1].position[2]-.7f)<.001f&&api.animated==*f.referencePhases,"signed phases drive both authored root channels");
    Check(!layers.Draw(api,f.move,api.ids,*f.referencePhases,0,[]{return true;})&&api.plays==2,"duplicate phases do not restart layers");
    auto endPhases=*f.referencePhases;
    Check(!UpdateReferenceEnd(endPhases,true,false,MissingLayers)&&endPhases==*f.referencePhases,"retained END keeps its original sample on the same cast");
    Check(UpdateReferenceEnd(endPhases,true,true,{.7f,.9f})&&endPhases==LayerPhases{.7f,.9f},"final signed phases replace a retained sample");
    Check(!UpdateReferenceEnd(endPhases,false,true,{1,1})&&endPhases==MissingLayers,"a changed cast cannot supply either retained END role");
    const auto count=api.sets;
    Check(layers.Draw(api,f.move,api.ids,{-1,.2f},0,[]{return true;})&&layers.Draw(api,f.move,api.ids,*f.referencePhases,.151f,[]{return true;})&&
          layers.Draw(api,f.move,api.ids,*f.referencePhases,0,[]{return false;})&&api.sets==count,"missing, stale and physical takeover cannot place either role");
    for(const Id transit:{Id(0),Id(20),Id(100),Id(150)}){
        const float life=float(SampleLife(transit))*.001f;ReferenceLayers slow;
        Check(!slow.Draw(api,f.move,api.ids,*f.referencePhases,life,[]{return true;},life)&&slow.placedMask==3,"both roles draw through the same travel allowance");
        Check(slow.Draw(api,f.move,api.ids,*f.referencePhases,life+.001f,[]{return true;},life)&&!slow.placedMask,"neither role draws past it");
    }
    for(auto gate:{G::Ordinary,G::Dodge,G::Cover,G::Knife,G::Held,G::Parent,G::Unverified,G::Paired,G::SignedHold}){
        Check(tw_player_root_owner::OwnerMayPlace(gate,true,false)&&!tw_player_root_owner::OwnerMayPlace(gate,true,true),"active reference wins in all states");
        Check(tw_player_root_owner::OwnerMayPlace(gate,false,false)==(gate!=G::Paired&&gate!=G::SignedHold),"native pairs retain both roles");
    }
    opts::reference=previousPair;opts::ownerRoot=previousRoot;
    std::puts("PASS r334 negotiated owner reference places both measured clip phases on either observer");
    std::puts("PASS r334 partner root switch retains native pairs and yields only to a live reference in reference mode");
}
inline void ReadPose(std::istream& in,Pose& p){
    for(unsigned i=0;i<3;++i)in>>p.position[i];p.position[3]=1;
    for(auto& q:p.rotation)in>>q;
    Check(bool(in)&&ValidPose(p),"valid archived input pose");
}
inline void ReplayRoots(const char* input,const char* output){
    using namespace tw_player_root_owner;
    std::ifstream in(input);std::ofstream out(output);
    Check(in.good()&&out.good(),"open archived partner roots");out<<std::setprecision(10);
    unsigned index{},gate{},live{};
    while(in>>index>>gate>>live){
        std::array<std::array<double,3>,3> choices{};
        for(auto& xyz:choices)for(auto& v:xyz)in>>v;
        Check(bool(in)&&gate<=unsigned(player_traversal::Gate::Admission)&&live<=1,"valid root gate and role");
        for(unsigned mode=0;mode<4;++mode){
            const auto writer=ChooseWriter(mode&1,mode&2,(mode&2)&&live,static_cast<player_traversal::Gate>(gate));
            const auto& xyz=choices[unsigned(writer)];
            out<<index<<' '<<mode<<' '<<unsigned(writer)<<' '<<xyz[0]<<' '<<xyz[1]<<' '<<xyz[2]<<'\n';
        }
    }
    Check(in.eof()&&out.good(),"complete archived root replay");
}
inline void Replay(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);Check(in.good()&&out.good(),"open archived role fixtures");
    out<<std::setprecision(10);
    unsigned index{},victim{};
    while(in>>index>>victim){
        auto f=r232_tests::Example();auto& stage=f.move;stage.victim=victim;
        LayerPhases phases{};in>>stage.clips[0]>>stage.clips[1]>>phases[0]>>phases[1];
        f.referencePhases=phases;ReadPose(in,stage.reference);
        Script api;Roots recorded{};
        for(unsigned role=0;role<2;++role){
            ReadPose(in,recorded[role]);unsigned count{};in>>count;Check(count&&count<1024,"archived phase channel size");
            for(unsigned i=0;i<count;++i){
                ChannelSample row;in>>row.phase;ReadPose(in,row.pose);api.channels[role].push_back(row);
            }
        }
        for(unsigned mode=0;mode<4;++mode){
            playback_options::Configure(mode&2?L"reference":L"native",mode&1?L"owner":L"legacy",L"");
            Roots draw=recorded;
            if(UsesReference(f)){
                ReferenceLayers layers;
                Check(!layers.Draw(api,stage,api.ids,phases,0,[]{return true;}),"archive reference drew both roles");
                for(unsigned i=0;i<2;++i)draw[i]=owner_role_draw_tests::ReadDraw(i,recorded[i],api.placed[i]);
            }
            out<<index<<' '<<mode;
            for(const auto& p:draw){for(unsigned j=0;j<3;++j)out<<' '<<p.position[j];for(float q:p.rotation)out<<' '<<q;}
            out<<'\n';
        }
    }
    Check(in.eof()&&out.good(),"complete archived mode replay");
}
}
