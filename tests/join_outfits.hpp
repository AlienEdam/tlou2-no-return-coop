#pragma once
#include "../src/lib/join-run/partner_outfits.hpp"

namespace join_outfit_tests {
namespace outfits=native_join::outfits;
using native_join::menu::Sid;
struct Registry {
    unsigned acquired{};
    int loaded=1,definition=1;
    std::uint64_t expected{};
    int Want(std::uint16_t i){++acquired;return i<std::size(nr::AppearancePackages)?1:-1;}
    int Loaded(std::uint16_t)const{return loaded;}
    int Ready(std::uint64_t look,std::uintptr_t actor)const{return look==expected&&actor?definition:0;}
};
inline void Run(){
    const auto plaid=Sid("ellie-plaid");
    const auto plan=outfits::For(plaid);
    Check(plaid==0x1cc6fc12c1d5e5cdull&&plan.alternate&&plan.alternate->base==Sid("ellie-alt-skin")&&
          plan.seed.count==62&&!nr::FindAppearanceAssets(plaid),"archived PC3 plaid resolves its alternate and base");
    for(const char* name:{"ellie-skel","ellie-body","ellie-backpack-gas-can","ellie-backpack-zip-cloth-skel",
                         "ellie-jacket-cloth","ellie-jacket-cloth-skel"})
        Check(native_join::appearance::InBasePlan(plan.seed,name),"plaid inherits its skeleton and expands its stock cloth references");
    for(const auto& row:outfits::Alternates){
        const auto expanded=outfits::For(row.requested);
        const auto* base=nr::FindAppearanceAssets(row.base);
        Check(base&&expanded.seed.count==base->count+row.count,"every alternate contains its full base and verified extra packages");
        for(unsigned i=0;i<expanded.seed.count;++i){
            const auto index=expanded.seed.packages[i];
            Check(index<std::size(nr::AppearancePackages)&&
                  std::count(expanded.seed.packages.begin(),expanded.seed.packages.begin()+expanded.seed.count,index)==1,
                  "every alternate package is indexed and unique");
        }
    }
    const char* examples[]={"ellie-plaid","abby-80s-holster","dina-player-patrol","joel-player-t1-hero","lev-player-white-shirt",
        "tommy-player-uncharted","yara-player-safehouse","jesse-player-festival","manny-player-finding-dad","mel-player-seattle",
        "marlene-player","bill-player-western"};
    for(unsigned c=0;c<std::size(examples);++c){
        const auto look=Sid(examples[c]);const auto p=outfits::For(look);
        outfits::Selection choice;choice.Begin(look,c);
        Check(p.seed.count>2&&choice.requested==choice.display&&choice.fallback==Sid(outfits::Defaults[c]),
              "stock outfit and same-character replacement");
        Registry registry;registry.expected=look;registry.definition=0;
        nr::AppearanceAssetLoader<Registry> loader(registry);
        for(unsigned t=100;t<4000;t+=100)Check(!loader.Step(look,1,t,&p.seed),"native definition is mandatory");
        registry.definition=1;registry.loaded=0;
        Check(!loader.Step(look,1,4000,&p.seed),"native package state is mandatory");
        registry.loaded=1;
        for(unsigned t=4100;t<5100;t+=100)Check(!loader.Step(look,1,t,&p.seed),"ready state must settle");
        Check(loader.Step(look,1,5100,&p.seed)&&registry.acquired==p.seed.count,"exact selected look settles, one want per package");
        if(look!=choice.fallback)Check(choice.Substitute("fixture")&&choice.display==choice.fallback&&choice.requested==look&&
              !choice.Substitute("duplicate"),"fallback keeps the signed identity and changes display only once");
    }
    for(const auto& base:nr::AppearanceAssetPlans){
        const auto p=outfits::For(base.look);
        Check(!p.mountedOnly&&!p.alternate&&p.seed.count==base.count&&p.seed.packages==base.packages,
              "all original full plans keep their package indices");
    }
    native_join::appearance::RetainedBaseWants pool;
    unsigned granted=0;const auto acquire=[&](auto){++granted;return 1;};
    for(std::uint16_t i=0;i<outfits::DefaultPackages.size();++i)if(!outfits::DefaultPackages[i])pool.Want(i,acquire);
    for(std::uint16_t i=0;i<outfits::DefaultPackages.size();++i)if(outfits::DefaultPackages[i])
        Check(pool.Want(i,acquire)==1,"fallback wants remain available after unrelated costumes exhaust their allowance");
    Check(pool.Count()==384&&granted==384,"default reservation keeps the original process budget");
    const auto unseen=Sid("fixture-future-outfit");
    outfits::Selection fallback;fallback.Begin(unseen,3);
    Check(outfits::For(unseen).mountedOnly&&fallback.Substitute("unverified_playable_body")&&fallback.display==Sid("joel-player"),
          "an unknown look can use mounted metadata or the signed character's verified default");
    native_join::Flow host;
    Check(host.AcceptHost(true,true,100),"authenticated host joins the fixture");
    host.Observe(native_join::Scene::Hub,true,true);
    Registry delayed;delayed.expected=fallback.display;
    nr::AppearanceAssetLoader<Registry> retry(delayed);
    const auto replacement=outfits::For(fallback.display);
    bool ready=false;
    for(unsigned t=100;t<5000&&!ready;t+=100)ready=retry.Step(fallback.display,1,t,&replacement.seed);
    Check(ready&&host.Paired()&&host.ActorAllowed()&&
          standalone::PlanPartner(true,true,true,false,false,true,fallback.requested==unseen)==standalone::PartnerAction::Present,
          "a verified replacement can remain present while the same signed join keeps moving");
    namespace tw=standalone::tw_state;
    tw::Header notice{tw::Kind::TraversalHello};notice.seq=1;notice.owner.stream=outfits::NoticeVersion;
    notice.owner.look=plaid;notice.owner.place.node=Sid("ellie");notice.sourceUs=7;
    join_flow::Bytes32 key{};key[0]=41;
    for(bool guest:{false,true}){
        auto wire=tw::Wrap(notice,guest,key,{});tw::Header decoded;join_flow::Span payload;
        Check(tw::Open(wire,!guest,key,decoded,payload)&&decoded.owner.stream==outfits::NoticeVersion&&
              outfits::CurrentNotice(decoded.sourceUs,6,decoded.owner.look,decoded.owner.place.node,plaid,0),
              "signed outfit notice from either seat");
        wire.back()^=1;Check(!tw::Open(wire,!guest,key,decoded,payload),"modified notice is refused");
    }
    Check(!outfits::CurrentNotice(7,7,plaid,Sid("ellie"),plaid,0)&&
          !outfits::CurrentNotice(7,0,plaid,Sid("abby"),plaid,0)&&
          !outfits::CurrentNotice(7,0,plaid,Sid("ellie"),unseen,0),"old, foreign-family and stale-look reports are refused");
    standalone::animation::Binding copy{};copy.look=plaid;copy.displayedLook=Sid("ellie");
    Check(copy.ActorLook()==Sid("ellie")&&copy.look==plaid,"native readback and signed movement use the correct outfit identities");
    std::puts("PASS partner outfits resolve stock alternates, verify packages and retain same-character fallback identity");
}
}
