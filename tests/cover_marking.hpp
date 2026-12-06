#pragma once
#include "../src/enemy_ping_cover.hpp"
#include "enemy_ping_transport.hpp"
#include <cstdio>
namespace r263_cover_marking_tests {
using namespace enemy_ping_tests;
namespace marker=standalone::enemy_ping_hud;
struct Screen {float depth{},left{},right{},bottom{},top{};Id id{};};
using Results=std::array<marker::ProbeHit,marker::CoverProbes.size()>;
Results Cast(std::initializer_list<Screen> scene){
    Results hits{};
    for(unsigned i=0;i<hits.size();++i){const auto p=marker::CoverProbes[i];hits[i].checked=true;float nearest=61;
        for(const auto& box:scene){const float x=p.side*(box.depth/60.f),y=p.up*(box.depth/60.f);
            const float dx=std::max({box.left-x,x-box.right,0.f}),dy=std::max({box.bottom-y,y-box.top,0.f});
            if(box.depth<nearest&&dx*dx+dy*dy<=p.radius*p.radius){nearest=box.depth;hits[i].object=box.id;}}
    }return hits;
}
void CoverRun(Id enemy,Id ally){
    constexpr Id wall=99;const auto classify=[&](Id id){return id==wall?marker::UnderReticle::World:id==ally?marker::UnderReticle::ExcludedActor:marker::UnderReticle::Hostile;};
    const Screen body{16,-.32f,.32f,-.55f,.3f,enemy};
    const auto broadOnly=Cast({body});Require(marker::CoveredTarget(broadOnly,classify).object==enemy,"unobstructed actual enemy");
    auto beside=Cast({{8,.10f,3,-2,2,wall},body});
    Require(beside[0].object==wall&&marker::CoveredTarget(beside,classify).object==enemy,"stock sphere grazes wall but a visible centered target remains markable");
    auto over=Cast({{9,-4,4,-3,.045f,wall},body});
    auto target=marker::CoveredTarget(over,classify);
    Require(over[0].object==wall&&over[1].object==wall&&target.object==enemy&&target.probe==2,"the exposed head of a crouching enemy is visible above cover");
    auto blocked=Cast({{8,-3,3,-3,3,wall},body});
    Require(!marker::CoveredTarget(blocked,classify).object,"solid wall blocks every actual path");
    auto friendly=Cast({{10,-.04f,.04f,-.04f,.04f,ally},body});Require(!marker::CoveredTarget(friendly,classify).object,"looking directly at a friendly never marks the enemy behind them");
    auto ambiguous=over;ambiguous[4]={enemy+5,true};Require(!marker::CoveredTarget(ambiguous,classify).object,"two different edge hostiles cannot be selected by accident");
    ambiguous=over;ambiguous[0]={enemy+5,true};Require(!marker::CoveredTarget(ambiguous,classify).object,"broad adjacent hostile must agree with the visible edge");
    auto partial=over;partial[4].checked=false;Require(!marker::CoveredTarget(partial,classify).object,"a truncated sweep cannot assume all silhouette probes agree");
}
template<class Sign> void CoverNetwork(bool host,const Sign& mac){
    using namespace enemy_ping_tests;
    Seat<Sign> source(host,mac),observer(!host,mac);auto& actor=source.roster.runner;
    const auto current=actor;actor.paired=false;actor.peerAlive=false;actor.peerId=0;
    nr_enemy::Key observed{};bool pending=false;const auto target=ping::FromLocal(source.roster,source.room.link,actor.key.id,&observed,&pending);source.At(10);
    Require(target==Runner&&observed==actor.key&&pending&&source.channel.Publish(source.room,target,701,10,observed,pending),"a visible live hostile can be acquired before its peer row arrives");
    source.Draw(26);Require(source.drawn.empty()&&source.heard.empty()&&source.Send(27).empty(),"unpaired native bodies never receive a HUD, voice, offer or effect");
    actor=current;source.Draw(50);
    auto offer=source.Send(50);Require(offer.size()==1&&observer.Read(offer.front(),53),"cover acquisition uses the ordinary signed mark offer");
    auto probe=observer.Send(53);Require(probe.size()==1&&source.Read(probe.front(),56),"ordinary mark challenge returns to the marking player");
    auto confirm=source.Send(56);Require(confirm.size()==1&&observer.Read(confirm.front(),60),"hostile occurrence confirmed on the opposite seat");
    observer.Draw(60);source.Draw(70);observer.Draw(70);
    Require(source.drawn.size()==1&&observer.drawn.size()==1&&source.drawn[0]==actor.key.id&&observer.drawn[0]==observer.roster.runner.key.id&&
         source.heard.size()==1&&observer.heard.size()==1,"normal three-second marker and one marking quote survive cover acquisition on both seats");
    source.Draw(3020);observer.Draw(3020);Require(source.drawn.empty()&&observer.drawn.empty(),"both stock marks expire");
    source.At(3030);Require(source.channel.Publish(source.room,target,701,3030,observed),"next physical press admitted after expiry");
    ++actor.key.book;source.Draw(3031);Require(source.drawn.empty(),"replacement body cannot inherit the original local crosshair selection");
}
template<class Sign> void Run(const Sign& mac){
    for(const auto host:{true,false}){CoverRun(host?1:2,host?22:21);CoverNetwork(host,mac);}
    std::puts("PASS r263 exposed enemies mark on both seats, solid cover and friendlies block, the stock timer and single quote remain");
}
}
