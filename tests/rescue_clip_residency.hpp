#pragma once
#include "../src/lib/join-run/partner_animation_assets.hpp"
#include "../src/lib/method6/enemy/clip_packages.hpp"
#include <map>

namespace rescue_clip_residency_tests {
namespace g=standalone::grapple_rescue;
namespace appearance=native_join::appearance;
using g::Id;
using g::Step;

struct Registry {
    std::map<std::string,unsigned> wants;
    bool mounted{};
    Id missing{};
    int WantNamed(const char* name){++wants[name];return 1;}
    int LoadedNamed(const char*)const{return mounted;}
    bool Has(unsigned role,Id clip) const{
        namespace index=nr_clip_packages;
        if(!mounted||clip==missing)return false;
        const auto rows=std::equal_range(std::begin(index::Clips),std::end(index::Clips),clip);
        for(auto row=rows.first;row!=rows.second;++row){
            const auto i=row-std::begin(index::Clips);
            const auto ns=index::Namespaces[i];
            // Fixture rig imports, independently of the selected stock definition.
            const bool fits=role==0?ns==0x74ee4562:role==1?(ns==0xaa644c88||ns==0x4f0cc758):ns==0x2696d0b4;
            if(fits&&wants.contains(index::Names[index::Packages[i]]))return true;
        }
        return false;
    }
};

struct Press {
    unsigned helperFrame,ownerFrame,serial,token;
    bool victimHost;
    g::Variant variant;
    g::Target target;
    std::array<unsigned,3> ownerGen;
    grapple_rescue_press_tests::Geometry geometry;
};
inline constexpr Press presses[]{
    {39677,47277,1,1,true,g::Variant::Open,{8410816843716098218ULL,8419387590394666736ULL,8419387590394666736ULL,5},
     {58121,54365,152688},{{.94f,0,-.261f},{0,.20286f,0,.979208f}}},
    {41733,49128,2,19,true,g::Variant::Wall,{8410816843716098218ULL,8419388689906294947ULL,8419388689906294947ULL,4},
     {58121,54365,152669},{{.28f,.09132f,-.863f},{0,.969806f,0,.243876f}}},
    {42992,35401,1,22,false,g::Variant::Open,{5454861603677196160ULL,14514635994184636453ULL,14514635994184636453ULL,0},
     {49305,45208,84421},{{-1.09f,.0086f,-.421f},{0,.992581f,0,.121581f}}}
};

inline void Warm(Registry& registry,Id look){
    appearance::PartnerAnimationBanks banks;
    const auto none=[](std::string_view)->const tw_face_stream::Bank*{return nullptr;};
    Check(banks.Poll(look,100,registry,[]{return true;},none),"normal partner appearance requests the stock banks");
    banks.BeginAttempt();
    Check(banks.Poll(look,200,registry,[]{return true;},none),"retained package survives a new partner ticket");
    for(const auto package:appearance::melee_assets::RescuePackages){
        const auto bank=nr_clip_packages::Names[package];
        int held{};
        Check(banks.KnownWant(bank,registry,held)&&held==1&&registry.wants.at(bank)==1,"one retained reference per rescue bank");
    }
}
inline unsigned passNotes{};
inline void CountPass(Id,const g::Message& msg){
    Check(msg.step==Step::Passed&&msg.decision->refusal==g::Refusal::Behind,"observer receives the helper's named refusal");
    ++passNotes;
}
inline void Transport(){
    nr_enemy::Link host{.hostBoot=5,.joinBoot=6,.run=3,.encounter=4,.at=1000,.connected=true,.host=true,.enabled=true};
    auto guest=host;guest.host=false;
    nr_enemy::Signer signer{ej::Digest{}};
    const auto sign=[&](g::Bytes b){return signer.Mac(b);};
    auto verify=[&](g::Bytes b,g::Bytes tag){auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    namespace melee=standalone::r97_melee;
    melee::Messages h{melee::Stream::PlayerDodges},p{melee::Stream::PlayerDodges};
    const auto greet=[&](melee::Messages& from,melee::Messages& to,auto here,auto there,auto revision,Id at){
        here.at=there.at=at;
        auto deliver=[&](g::Bytes packet){to.Receive(packet,there,1,at,verify);return true;};
        from.Send<decltype(revision)::value>(here,1,at,sign,deliver,true);
    };
    using Old=std::integral_constant<melee::PlayerCatalogue,melee::PlayerCatalogue::IncludeRescueFamilies>;
    using New=std::integral_constant<melee::PlayerCatalogue,melee::PlayerCatalogue::IncludeRescueReadiness>;
    greet(h,p,host,guest,New{},1000);greet(p,h,guest,host,Old{},1000);
    Check(!h.SupportsRescueReadiness(1)&&!p.SupportsRescueReadiness(1),"older family peers keep their wire format");
    greet(p,h,guest,host,New{},4000);
    Check(h.SupportsRescueReadiness(1)&&p.SupportsRescueReadiness(1)&&!p.SupportsRescueReadiness(2),"signed two-seat readiness is encounter-scoped");

    g::Channel sender,receiver;
    const g::Grab grab{presses[0].target,1,g::Variant::Open,true};
    const g::ClipDecision reason{0,g::Refusal::Behind};
    for(Id serial:{5u,6u})sender.Publish(1,1000,{grab,serial},Step::Passed,{},false,g::Family::Knife,reason);
    std::vector<std::vector<std::uint8_t>> packets;
    sender.SendFrames(guest,1,1001,sign,[&](g::Bytes bytes){packets.emplace_back(bytes.begin(),bytes.end());});
    Check(packets.size()==2,"adjacent direct refusals both survive before the network tick");
    passNotes=0;
    for(auto it=packets.rbegin();it!=packets.rend();++it){
        Check(!receiver.Receive(*it,host,1,1002,verify,true),"unnegotiated rescue detail is declined");
        auto damaged=*it;damaged.back()^=1;
        Check(!receiver.Receive(damaged,host,1,1002,verify,true,true,&CountPass),"refusal details require authentication");
        for(unsigned i=0;i<2;++i)
            Check(receiver.Receive(*it,host,1,1002,verify,true,true,&CountPass),"reordered and repeated pass receipt");
    }
    Check(passNotes==2&&!receiver.Latest(1,1).sequence,"each local pass is journalled once by the owner and cannot replace a pending request");
    sender.Publish(1,1003,{grab,7},Step::Ordinary,{},false,g::Family::Knife,{g::ClipDecision{0,g::Refusal::StockFit}});
    sender.SendFrames(host,1,1004,sign,[&](g::Bytes packet){
        Check(receiver.Receive(packet,guest,1,1005,verify,true,true),"signed owner refusal");
    });
    g::HelperChoice input;
    Check(input.Reserve(grab,7,1000)&&receiver.Reply(1).decision->refusal==g::Refusal::StockFit&&
          input.Reply(receiver.Reply(1).id,Step::Ordinary)&&!input.Reply(receiver.Reply(1).id,Step::Ordinary)&&
          input.TakeOrdinary()&&!input.TakeOrdinary(),"identical refusal and one fallback on a declined stock fit");
}

template<class Tick,class Stock> void Replay(Id scope,const g::Cast& cast,Tick tick,unsigned& ordinary,bool& queue,Stock stockFit){
    Transport();
    const auto oldFrame=standalone::ordinary_transition::frameClock.exchange(&grapple_rescue_press_tests::ReadFrame);
    const auto oldPress=g::nextPress;
    for(unsigned i=0;i<=std::size(presses);++i){
        const bool mirrored=i==std::size(presses);
        auto p=mirrored?presses[1]:presses[i];
        if(mirrored)p.victimHost=false;
        g::ResetInput(scope);g::inputEnabled=true;g::nextPress=p.serial-1;ordinary=0;queue=true;
        for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
        g::HoldLifetime hold;hold.serial=p.token-1;
        g::Grab sample{p.target,0,p.variant,p.victimHost};
        std::array<g::Actor,3> actors{};
        const std::array<Id,3> ids{2390881404679526655ULL,5008278420455340480ULL,p.target.host};
        for(unsigned role=0;role<3;++role)actors[role]={{0x100u+role,p.ownerGen[role]},ids[role]};
        standalone::victim_roots::Action native{0x1000,p.variant==g::Variant::Open?0x5338de5a78a316a6ULL:0x76883cbce76ce9dbULL,{},7};
        const auto offer=hold.Bind(sample,actors,native,0,false);
        Check(offer.token==p.token&&p.geometry.Measure()==g::Reach::Contact,"archived occurrence, first tap and displayed contact");

        Registry grabbed,helping;
        constexpr Id ellie=0x1b8811323cbfdd13ULL,joel=0x75dbb2fe9cc07dfeULL;
        Warm(grabbed,p.victimHost?ellie:joel);Warm(helping,p.victimHost?joel:ellie);
        const auto atOwner=[&](unsigned role,Id clip){return grabbed.Has(role,clip);};
        const auto atHelper=[&](unsigned role,Id clip){return helping.Has(role,clip);};
        Check(!g::ReadyFamilies(offer,g::AllFamilies,atOwner),"a pending native want cannot authorize a rescue");
        grabbed.mounted=true;
        Check(g::HelperClips(offer,0,atHelper).refusal==g::Refusal::OwnerClips,"a cold owning seat names its own failed gate");
        const auto ready=g::ReadyFamilies(offer,g::AllFamilies,atOwner);
        Check(ready==(g::FamilyBit(g::Family::Blade)|g::FamilyBit(g::Family::Fists))&&
              g::HelperClips(offer,ready,atHelper).refusal==g::Refusal::HelperClips,"the other seat must resolve every role");
        helping.mounted=true;helping.missing=offer.Stock(g::Family::Blade).clips[2];
        Check(g::HelperClips(offer,ready,atHelper).families==g::FamilyBit(g::Family::Fists),"one unavailable infected role excludes that entire family");
        helping.missing=0;
        g::Candidate candidate{scope,GetTickCount64(),offer,cast,p.geometry.Measure()};
        candidate.decision=g::HelperClips(offer,ready,atHelper);
        g::offered.store(std::make_shared<const g::Candidate>(candidate));
        tick(false);grapple_rescue_press_tests::replayFrame=p.helperFrame;tick(true);
        const auto sent=grapple_rescue_press_tests::ReceiveRequest(offer,scope,g::choice.since,1000,true);
        Check(sent.id.press==p.serial&&sent.decision==candidate.decision&&g::choice.deferred&&!ordinary,"first physical tap reserved and authenticated");

        if(p.variant==g::Variant::Wall){
            native.instance+=0x100;native.generation++;
            Check(hold.Bind(sample,actors,native,0,false,true)==offer,"a continuously witnessed wall loop keeps the offer across a native rebuild");
        }
        g::OwnerChoice arbiter;unsigned starts{};std::optional<g::Family> selected;
        const auto select=[&]{
            selected=g::SelectForPress(true,sent.decision,[&](g::Family family){
                if(g::MissingClip(offer.Stock(family),atOwner)||!stockFit(sent.id,family))return g::Trial::Next;
                ++starts;return g::Trial::Started;
            });
            return selected.has_value();
        };
        for(unsigned retry=0;retry<2;++retry)
            Check(arbiter.Decide(sent.id,hold.grab,sent.Fresh(1001,g::PressLife),false,select)==Step::Started,"single reserved rescue start");
        nr_enemy::Link victim{.hostBoot=11,.joinBoot=22,.run=3,.encounter=4,.at=1001,.connected=true,.host=p.victimHost,.enabled=true};
        auto helper=victim;helper.host=!victim.host;
        nr_enemy::Signer auth{ej::Digest{}};
        const auto sign=[&](g::Bytes b){return auth.Mac(b);};
        const auto verify=[&](g::Bytes b,g::Bytes tag){const auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
        g::Channel response,received;
        Check(selected.has_value(),"stock fit selected one permitted family");
        response.Publish(scope,1001,sent.id,arbiter.result,{},false,*selected);
        response.SendFrames(victim,scope,1002,sign,[&](g::Bytes packet){
            Check(received.Receive(packet,helper,scope,1003,verify,true,true),"helper authenticates the owner's stock start");
        });
        const auto reply=received.Reply(scope,sent.id);
        Check(starts==1&&reply.family==*selected&&g::choice.Reply(reply.id,reply.step)&&!g::choice.TakeOrdinary()&&!ordinary,
              "no ordinary swing under a successful signed rescue");
        std::cout<<(mirrored?"Rescue mirrored-wall control helper frame ":"Rescue residency replay helper frame ")<<p.helperFrame<<" owner frame "<<p.ownerFrame<<" grab "<<p.token
                 <<" press "<<p.serial<<" victimHost "<<p.victimHost<<" family "<<static_cast<unsigned>(*selected)<<" starts "<<starts<<" ordinary "<<ordinary<<" (mounted rig and stock-fit fixture)\n";
        hold.End();Check(hold.Bind(sample,actors,native,0,true)!=offer,"a real release fences the old token");
        native.lineage={70,4,1};hold.Bind(sample,actors,native,0,false,true);
        const auto beforeNewAction=hold.grab;
        ++native.instance;++native.generation;native.lineage={71,0,1};
        Check(hold.Bind(sample,actors,native,0,false,true)!=beforeNewAction,"a new native lineage on the same cast fences an old press");
        auto different=actors;++different[2].handle.generation;
        const auto rebound=hold.grab;
        Check(hold.Bind(sample,different,native,0,true,true)!=rebound,"an infected generation change ends continuity");
    }
    g::ResetInput(scope);g::nextPress=oldPress;standalone::ordinary_transition::frameClock.store(oldFrame);
    std::cout<<"PASS r314 paired rescue banks, first reserved open and wall presses, continuous grab identity and mirrored refusals\n";
}
}
