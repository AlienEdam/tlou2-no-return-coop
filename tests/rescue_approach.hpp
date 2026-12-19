#pragma once
#include "../src/grapple_rescue_wire.hpp"
#include "../src/rescue_event.hpp"
#include "tw_player_locator.hpp"

namespace rescue_approach_tests {
namespace g=standalone::grapple_rescue;
inline void ReplaySelections(const char* path){
    std::ifstream rows(path);
    unsigned press{},found{},requireFit{},observed{};
    g::Id predicate{},callerPassed{};
    unsigned decisions{};
    while(rows>>press>>found>>requireFit>>predicate>>observed>>callerPassed){
        const bool admit=g::StockSelectedPredicate(found!=0,requireFit!=0,predicate,observed!=0,callerPassed);
        std::cout<<"press "<<press<<" stock selection "<<(admit?"admitted":"refused")<<"\n";
        ++decisions;
    }
    Check(rows.eof()&&decisions,"read the archived stock searches");
}
inline void SprintContact(){
    using namespace standalone;
    using g::Pose;
    const auto distance=[](const Pose& a,const Pose& b){
        return std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2]);
    };
    // Positions from the two LAN taps and first contacts. The available
    // headings are from the tap. The later step is a motion stress control.
    struct Sample {g::Id edge,token;Pose tap,contact,enemy;float metres;};
    const Sample samples[]{
        {18,514025981072257ull,{{-405.824f,14.702f,-169.45f,1},{0,-.765065f,0,.643953f}},
         {{-406.021f,14.702f,-169.505f,1},{0,-.765065f,0,.643953f}},
         {{-407.109f,14.702f,-169.999f,1},{0,.964643f,0,-.263559f}},.205f},
        {20,566342977717014ull,{{-399.613f,14.9371f,-166.63f,1},{0,.991383f,0,.130991f}},
         {{-399.584f,14.9478f,-166.739f,1},{0,.991383f,0,.130991f}},
         {{-399.358f,14.7791f,-168.172f,1},{0,.99958f,0,.0289742f}},.113f}
    };
    for(const auto& s:samples){
        const g::Attempt id{{{18,35,71,2},s.token,g::Variant::Open,false},s.edge};
        const g::RescuePress press{{s.token,43048},1032,s.contact,g::Assist::Placed,s.enemy,true};
        Check(std::abs(distance(s.tap,s.contact)-s.metres)<.001f&&
              !pair_alignment::SamePlayerPose(s.tap,s.contact,.01f,.98f),"recorded motion exceeds ten centimetres");
        Pose moving=s.contact;
        for(unsigned i=0;i<3;++i)moving.position[i]+=s.contact.position[i]-s.tap.position[i];
        g::ContactFit fit;
        Check(!fit.Check(press,false,s.contact,s.enemy)&&fit.Check(press,false,moving,s.enemy)==g::PoseRefusal,
              "motion after search cannot commit a stale fit");
        g::ContactFit next;
        Check(!next.Check(press,false,moving,s.enemy)&&next.origin&&next.origin->position==moving.position&&
              !next.Check(press,false,moving,s.enemy),"new stock fit uses physical TW pose");
        g::Message request{id,g::Step::Request};request.hostHold=press;
        const g::ApproachGrant grant{id,press.hold,2500};
        g::OwnerChoice owner;g::HelperChoice input;unsigned issues{};
        Check(input.Reserve(id.grab,id.press,1000,true),"one signed tap");
        const auto attempt=[&]{
            return owner.Decide(id,id.grab,grant.Matches(request,1047),false,[&]{++issues;return true;});
        };
        Check(attempt()==g::Step::Started&&attempt()==g::Step::Started&&issues==1&&
              input.Reply(id,g::Step::Started)&&!input.TakeOrdinary(),"one start per LAN tap");
        Check(!grant.Matches(request,2501),"original grant expires");
        ++request.hostHold->hold.generation;
        Check(!grant.Matches(request,1047),"changed generation refused");
    }
    std::puts("PASS r618 L18 and L20 replay 20.5 and 11.3 cm moves with one current fit, one start and the original grant");
    const Pose signedBody{{-403.206f,14.702f,-164.041f,1},{0,-.3026f,0,-.953118f}};
    const Pose oldCopy{{-403.258f,14.702f,-164.113f,1},{0,-.301844f,0,-.953357f}};
    // P5 contact position and last available approach heading.
    const Pose enemy{{-402.348f,14.702f,-162.751f,1},{0,.0720729f,0,.997399f}};
    const g::RescuePress guest{{4,51552},1172,signedBody,g::Assist::Placed,enemy,true};
    g::ContactFit copy;
    Check(std::abs(distance(oldCopy,signedBody)-.089f)<.001f&&
          copy.Check(guest,true,{},enemy)==g::PoseRefusal&&copy.Check(guest,true,oldCopy,enemy)==g::RangeRefusal&&
          !copy.origin&&!copy.Check(guest,true,signedBody,enemy),"P5 waits for the uncorrected receiver to reach stock contact");
    Pose outside{};outside.position[2]=1.6f;
    Check(g::StockPressReach(Pose{},outside)==g::Reach::Distant,"exclusive contact limit");
    const g::Attempt id{{{18,35,71,2},3,g::Variant::Open,true},4};
    const Pose echo{{-401.286f,14.7291f,-171.939f,1},{0,.209678f,0,.977771f}};
    const Pose body{{-401.139f,14.7914f,-171.588f,1},{0,.200609f,0,.979671f}};
    const Pose infected{{-400.865f,14.716f,-170.57f,1},{0,-.140754f,0,.990045f}};
    g::LocalContactStart local{id,echo,true,{},2400};
    g::Message start{id,g::Step::Started},phase{id,g::Step::Phase};
    start.family=phase.family=g::Family::Fists;phase.draws[0].clip=15777585829887183822ull;
    Check(distance(body,echo)>.38f&&local.Opening(start,phase,{},body,infected),"P4 intro still fits current contact");
    Pose offset{};offset.position[2]=.25f;
    const auto reference=bystander::Solve(body,offset);
    Check(pair_alignment::SamePlayerPose(bystander::Compose(reference,offset),body)&&
          !local.Opening(start,phase,{},body,outside),"P4 recovers physical opening only inside reach");
    phase.draws[0].clip=id.grab.Stock(phase.family).clips[0];
    Check(!local.Opening(start,phase,{},body,infected),"no re-solve of synchronized action");
    g::Message request{id,g::Step::Request},offer{{id.grab,0},g::Step::Offer};
    request.hostHold=offer.hostHold=guest;request.received=offer.received=2300;
    Check(!local.CanRefresh(request,offer,{},2339)&&local.CanRefresh(request,offer,{},2340)&&
          !local.CanRefresh(request,offer,{},2401),"contact refresh preserves the local deadline");
    local.updates[local.count++]=body;
    Check(local.Echo(echo)&&local.Echo(body)&&!local.Echo(outside),"accept only a signed local sample");
    ++offer.hostHold->hold.episode;
    Check(!local.CanRefresh(request,offer,{},2340),"other hold cannot refresh");
    g::journal.Note("sprint fit control",1,id,0,{},{},nullptr,g::RangeRefusal,nullptr,
                    g::RangeSample{signedBody,enemy,{},{},false,oldCopy,g::RangeRefusal});
    const auto json=g::journal.Json();
    Check(json.find("\"helperDriftM\":")!=std::string::npos&&json.find("\"currentDistanceM\":")!=std::string::npos&&
          json.find("\"gate\":\"final range check failed\"")!=std::string::npos,"range trace has measured breakdown");
    std::puts("PASS r618 P4 current opening and P5 delayed copy keep stock reach, signed contact and distinct refusal diagnostics");
}
inline void BetweenChecks(bool localHost,const g::Message& offer,const g::RescuePress& placed){
    using g::Step;
    const auto scope=standalone::enemies::scopeVersion.load();
    g::ResetInput(scope);
    const g::Attempt id{offer.id.grab,7};
    g::Candidate candidate{scope,1000,id.grab};
    candidate.cast.actor[0]={{128,19},11};
    g::edgeOffer=std::make_shared<const g::Candidate>(candidate);
    g::mappedPress=id;g::mappedAt=1000;g::rescueEdge=placed;g::watching=true;
    Check(g::HandleSignedPress(),"reserved sprint before controller gap");
    g::choice.Button(false);g::rescueEdge.reset();g::edgeOffer.reset();
    const auto first=g::channel.Published(scope,1);
    g::LocalContactStart contact{id,placed.helper,true,candidate.cast,2400};
    auto moved=placed;moved.helper.position[0]=.2f;
    g::ContactFit fit;
    g::OwnerChoice owner;
    unsigned calls{};
    const auto frame=[&](const g::Message& request,bool restored){
        const auto previous=owner;
        g::PressSearch search;
        const auto result=owner.Decide(id,id.grab,true,request.step==Step::Cancel,[&]{
            if(g::SprintOccupied(request,g::Action{})||(localHost&&g::InterruptedSprint(scope,id)))return false;
            if((localHost&&!restored)||(!localHost&&fit.Check(*request.hostHold,true,moved.helper,placed.grabber))){
                search.resample=true;return false;
            }
            ++calls;return true;
        });
        search.Wait(owner,previous,result,true);
    };
    frame(first,false);
    Check(!owner.last.press&&!calls&&contact.CanRefresh(first,offer,candidate.cast,1050),"missing victim or lagging copy waits");
    struct Descriptor {g::Id definition;g::mem::Handle helper;};
    Descriptor other{0,candidate.cast.actor[0].handle};
    const auto commit=[&](g::Id result){g::ObservedCommit(&other,result,g::SprintAtMoveEntry(&other));};
    commit(0);
    ++other.helper.generation;commit(12);--other.helper.generation;
    g::Selection entry{id,scope};entry.selected=&other;
    Check(g::selecting.Prepare(),"helper entry selection storage");
    g::WithSelection(entry,[&]{commit(13);});
    Check(!g::InterruptedSprint(scope,id)&&g::channel.Published(scope,1).sequence==first.sequence,
          "failed move, replacement helper and rescue entry leave sprint reserved");
    commit(14);
    const auto cancel=g::channel.Published(scope,1);
    Check(g::Valid(cancel,localHost)&&cancel.id==id&&cancel.step==Step::Cancel&&cancel.sequence>first.sequence,
          "successful competing commit immediately replaces the request");
    g::PublishSprintRefresh(g::channel,scope,contact,first,moved,1050);
    Check(!contact.count&&g::channel.Published(scope,1).sequence==cancel.sequence,"cached refresh cannot undo cancellation");
    Check(!fit.Check(moved,!localHost,moved.helper,placed.grabber),"restored contact would fit the new position");
    frame(localHost?first:cancel,true);frame(first,true);
    Check(!calls&&owner.last==id&&g::choice.Reply(id,owner.result)&&!g::choice.TakeOrdinary(),
          "idle controller and restored contact cannot start or swing");
    Check(g::choice.Reserve(id.grab,8,1100,true,true)&&!g::InterruptedSprint(scope,g::choice.current),"fresh tap is independent");
    g::ResetInput(scope);g::channel.Clear(scope,1);
}
inline void DelayedCommit(const g::Grab& grab,const g::RescuePress& placed){
    const auto scope=standalone::enemies::scopeVersion.load();
    g::ResetInput(scope);
    g::Candidate candidate{scope,1000,grab};
    candidate.cast.actor[0]={{128,19},11};
    struct Descriptor {g::Id definition;g::mem::Handle helper;};
    Descriptor other{0,candidate.cast.actor[0].handle};
    const auto reserve=[&](g::Id serial){
        g::edgeOffer=std::make_shared<const g::Candidate>(candidate);
        g::mappedPress={grab,serial};g::mappedAt=1000;g::rescueEdge=placed;g::watching=true;
        Check(g::HandleSignedPress()&&g::choice.current==g::mappedPress,"reserve a fresh signed tap");
        g::choice.Button(false);
    };
    const auto empty=g::SprintAtMoveEntry(&other);
    reserve(10);
    const auto prior=g::SprintAtMoveEntry(&other);
    Check(!empty&&prior==10&&g::choice.Reply({grab,10},g::Step::Ordinary),"move entry copies only the pending tap");
    g::sprintReservation.Clear();
    reserve(11);
    const auto active=g::channel.Published(scope,1);
    for(auto old:{empty,prior}){
        g::ObservedCommit(&other,17,old);
        bool retry{};
        Check(g::channel.CheckSprint(scope,true,active,retry)==g::Refusal::None&&
              g::channel.Published(scope,1).sequence==active.sequence,"delayed success cannot retire the next tap");
    }
    for(bool inputBusy:{false,true}){
        if(inputBusy)reserve(12);
        const auto id=g::choice.current;
        auto& mutex=inputBusy?g::inputLock:g::CameraReadFixture::Lock(g::channel);
        rescue_camera_target_tests::DuringWrite(mutex,[&]{
            const auto entry=g::SprintAtMoveEntry(&other);
            g::ObservedCommit(&other,18,entry);
            return entry==id.press&&g::InterruptedSprint(scope,id);
        });
        const auto cancel=g::channel.Published(scope,1);
        Check(cancel.id==id&&cancel.step==g::Step::Cancel&&g::channel.Published(scope,1).sequence==cancel.sequence&&
              g::choice.Reply(id,g::Step::Ordinary)&&!g::choice.TakeOrdinary(),"one cancellation after writer contention");
        g::sprintReservation.Clear();
    }
    g::ResetInput(scope);g::channel.Clear(scope,1);
}
inline void CachedGuestContact(const g::Attempt& id,const g::RescuePress& placed,g::ClipDecision moves){
    using namespace standalone;
    using g::Step;
    nr_enemy::Link guest{11,22,3,4,1000,true,false,true},host=guest;host.host=true;
    nr_enemy::Signer signer{ej::Digest{}};
    const auto verify=[&](g::Bytes bytes,g::Bytes tag){
        const auto mac=signer.Mac(bytes);return std::equal(mac.begin(),mac.end(),tag.begin());
    };
    enum class Change {Cancel,NextTap,Refresh,Heartbeat};
    for(auto change:{Change::Cancel,Change::NextTap,Change::Refresh,Change::Heartbeat})for(unsigned when:{0u,1u,2u,3u}){
        if(change==Change::Heartbeat&&when!=3)continue;
        g::Channel sender,receiver;
        const auto accept=[&](const g::Message& m){
            auto bytes=g::Encode(guest,m,0);
            const auto tag=signer.Mac(bytes);bytes.insert(bytes.end(),tag.begin(),tag.end());
            Check(receiver.Receive(bytes,host,1,1060,verify,true,true,nullptr,false,true,true),"receive signed guest decision");
        };
        sender.Publish(1,1000,id,Step::Request,{},false,g::Family::Knife,moves,{},placed);
        const auto first=sender.Published(1,1);
        accept(first);
        auto refresh=placed;refresh.helper.position[0]=.2f;refresh.tick=1040;
        sender.Publish(1,1040,id,Step::Request,{},false,g::Family::Knife,moves,{},refresh);
        accept(sender.Published(1,1));
        const auto cached=receiver.Latest(1,1);
        g::ContactFit fit;
        Check(fit.Check(placed,true,refresh.helper,placed.grabber)==g::PoseRefusal&&
              !fit.Check(*cached.hostHold,true,refresh.helper,placed.grabber),"only the second position fits the copy");
        const auto replace=[&]{
            auto next=id;
            if(change==Change::NextTap)++next.press;
            if(change==Change::Cancel)
                sender.Publish(1,1060,id,Step::Cancel,{},false,g::Family::Knife,g::ClipDecision{0,g::Refusal::Expired},{},{},true);
            else{
                auto latest=refresh;latest.tick=1060;if(change==Change::Refresh)latest.helper.position[0]=.4f;
                sender.Publish(1,1060,next,Step::Request,{},false,g::Family::Knife,moves,{},latest);
            }
            accept(sender.Published(1,1));
            accept(cached);
        };
        g::PressSearch search;g::OwnerChoice owner;
        const auto previous=owner;
        unsigned selections{},calls{};
        const auto attempt=[&]{
            return owner.Decide(id,id.grab,true,false,[&]{
                return g::SelectForPress(true,cached.decision,[&](g::Family){
                    if(receiver.CheckSprint(1,false,cached,search.resample)!=g::Refusal::None)return g::Trial::Refused;
                    ++selections;
                    if(when==1)replace();
                    if(receiver.CheckSprint(1,false,cached,search.resample)!=g::Refusal::None)return g::Trial::Refused;
                    ++calls;search.FinishMove(true,false);
                    if(when==3&&calls==1){replace();return g::Trial::Next;}
                    if(when==2)replace();
                    return g::Trial::Started;
                }).has_value();
            });
        };
        if(!when)replace();
        const auto outcome=attempt();
        if(when==3){
            const bool unchanged=change==Change::Heartbeat;
            Check(calls==(unchanged?2u:1u)&&outcome==(unchanged?Step::Started:Step::Ordinary)&&
                  !search.Wait(owner,previous,outcome,true)&&attempt()==outcome&&calls==(unchanged?2u:1u),
                  "after a decline only identical contact continues, no replay");
            continue;
        }
        Check(selections==(when?1u:0u)&&calls==(when==2?1u:0u),"recheck guest decision before selection and issue");
        if(when==2){
            Check(outcome==Step::Started&&attempt()==Step::Started&&calls==1&&owner.Release(),"late change cannot replay a start");
        }else{
            const bool retry=search.Wait(owner,previous,outcome,true);
            Check(outcome==Step::Ordinary&&retry==(change==Change::Refresh),"only a newer contact may retry within the grant");
            if(retry){
                const auto latest=receiver.Latest(1,1);
                g::ContactFit fresh;
                Check(receiver.CheckSprint(1,false,latest,search.resample)==g::Refusal::None&&
                      !fresh.Check(*latest.hostHold,true,latest.hostHold->helper,placed.grabber),"replacement contact gets its own fit");
            }
        }
    }
}
inline void SprintDecisions(){
    std::puts("PASS r623 S4 signed heartbeat between moves, changed fit, Cancel and next press");
    using namespace standalone;
    using g::Step;
    using g::Pose;
    Pose helper{},enemy{};
    enemy.position[2]=1.f;
    const g::RescuePress placed{{93,17},1000,helper,g::Assist::Placed,enemy,true};
    const g::ClipDecision moves{g::FamilyBit(g::Family::Knife)|g::FamilyBit(g::Family::Blade)};
    for(bool localHost:{false,true}){
        const g::Attempt id{{{18,35,71,2},73,g::Variant::Open,!localHost},6};
        g::Message offer{{id.grab,0},Step::Offer};
        offer.hostHold=placed;offer.received=1000;
        BetweenChecks(localHost,offer,placed);
        DelayedCommit(id.grab,placed);
        if(!localHost)CachedGuestContact(id,placed,moves);
        for(unsigned missing=0;missing<=3;++missing){
            g::Channel wire;
            wire.Publish(1,1000,id,Step::Request,{},false,g::Family::Knife,moves,{},placed,true);
            const auto first=wire.Published(1,1);
            g::HelperChoice input;
            Check(input.Reserve(id.grab,id.press,1000,true),"one waiting sprint tap");
            input.Button(false);
            g::LocalContactStart contact{id,helper,true,{},2400};
            const auto role=g::MissingDisplay([&](unsigned index){return index!=missing;});
            constexpr const char* names[]{"helper display unavailable","victim display unavailable","infected display unavailable"};
            Check(missing==3?!role:role&&std::string_view(role)==names[missing],"missing display identifies its role");
            const g::Action other{123,456};
            Check(!contact.CanRefresh(first,offer,{},1010)&&g::CancelBusySprint(wire,1,1010,first,other),
                  "a new action between refreshes cancels before a missing display can delay it");
            const auto cancel=wire.Published(1,1);
            Check(g::Valid(cancel,localHost)&&cancel.step==Step::Cancel&&cancel.id==id&&cancel.sequence>first.sequence,
                  "the cancellation replaces the signed contact");
            Check(!g::CancelBusySprint(wire,1,1020,cancel,g::Action{})&&
                  !contact.CanRefresh(wire.Published(1,1),offer,{},1060),"idle and renewed contact cannot refresh a canceled tap");
            g::OwnerChoice owner;
            unsigned calls{};
            const auto frame=[&](const g::Message& request,const g::Action& action,bool displayed){
                const bool occupied=g::SprintOccupied(request,action);
                g::PressSearch search;
                const auto previous=owner;
                const auto outcome=owner.Decide(request.id,id.grab,true,request.step==Step::Cancel,[&]{
                    if(occupied)return false;
                    if(!displayed){search.resample=true;return false;}
                    ++calls;return true;
                });
                search.Wait(owner,previous,outcome,true);
                return outcome;
            };
            Check(frame(first,{},false)==Step::Ordinary&&!owner.last.press,"an idle missing pose can wait");
            Check(frame(localHost?first:cancel,other,!role)==Step::Ordinary&&owner.last==id&&
                  frame(first,{},false)==Step::Ordinary&&frame(first,{},true)==Step::Ordinary&&!calls,
                  "occupied then idle with renewed contact never opens the same press");
            Check(input.Reply(id,owner.result)&&!input.TakeOrdinary(),"cancellation cannot swing");
            auto standing=first;standing.hostHold->sprint=false;
            Check(!g::CancelBusySprint(wire,1,1090,standing,other),"standing tap keeps the original busy wait");
        }
        g::OwnerChoice owner;
        unsigned calls{},families{};
        const auto decide=[&]{
            g::PressSearch search;
            const auto previous=owner;
            const auto result=owner.Decide(id,id.grab,true,false,[&]{
                return g::SelectForPress(true,moves,[&](g::Family move){
                    ++families;
                    if(move==g::Family::Knife){
                        ++calls;search.FinishMove(true,false);return g::Trial::Next;
                    }
                    g::ContactFit fit;
                    Pose moved=helper;moved.position[0]=.02f;
                    Check(!fit.Check(placed,false,helper,enemy)&&fit.Check(placed,false,moved,enemy)==g::PoseRefusal,
                          "second move loses its fit before the call");
                    search.FinishMove(false,true);return g::Trial::Refused;
                }).has_value();
            });
            Check(!search.Wait(owner,previous,result,true),"a later move cannot reopen an issued press");
            return result;
        };
        Check(decide()==Step::Ordinary&&decide()==Step::Ordinary&&families==2&&calls==1,
              "one stock decline, one pre-call pose change and no calls next frame");
        for(float height:{1.19f,1.21f}){
            auto update=placed;update.grabber.position[1]=height;
            const bool inside=height<1.2f;
            Check(g::StockPressReach(helper,update.grabber)==g::Reach::Contact&&
                  (g::ApproachBand(helper,update.grabber)==g::Reach::Contact)==inside,
                  "first sprint contact checks height even when stock distance and direction fit");
            g::Channel wire;
            wire.Publish(1,1000,id,Step::Request,{},false,g::Family::Knife,moves,{},placed,true);
            g::LocalContactStart contact{id,helper,true,{},2400};
            const auto request=wire.Published(1,1);
            Check(contact.CanRefresh(request,offer,{},1040),"refresh within the original grant");
            g::PublishSprintRefresh(wire,1,contact,request,update,1040);
            const auto refreshed=wire.Published(1,1);
            Check(refreshed.step==(inside?Step::Request:Step::Cancel)&&refreshed.sequence>request.sequence&&
                  contact.count==(inside?1u:0u),"refresh preserves the height boundary");
            g::ContactFit fit;
            Check((fit.Check(placed,!localHost,helper,update.grabber)==nullptr)==inside,
                  "current host contact also checks the height boundary");
        }
    }
    std::puts("PASS r618 delayed successes from no tap or an older tap spare both helpers' new reservations");
    std::puts("PASS r618 matching moves retire once with the input or channel writer busy");
    std::puts("PASS r618 signed Cancel and newer taps stop cached guest contact before selection and issue");
    std::puts("PASS r618 a newer guest contact needs a fresh fit and late decisions cannot replay a start");
    std::puts("PASS r618 both helpers retire an occupied sprint through missing poses, idle and renewed contact without another tap");
    std::puts("PASS r618 helper commits during missing display or copy lag leave zero calls, refreshes and swings after idle");
    std::puts("PASS r618 a clean decline and a second move losing its pose issue one call across two frames");
    std::puts("PASS r618 initial contact, refresh and current fit admit 1.19 m and reject 1.21 m on both seats");
    g::Live hold{};nr_enemy::Link link{};
    std::optional<g::RangeSample> range=g::RangeSample{helper,enemy,{},{},false,helper,"current stock contact"};
    g::StartContext ctx{hold,link,1,2500,g::Family::Knife,placed,&range};
    ctx.initial=range;
    Pose finalEnemy=enemy;finalEnemy.position[2]=1.75f;
    ctx.predicate=g::RangeSample{helper,finalEnemy,{},{},false,helper,g::RangeRefusal};
    const g::Attempt refused{{{18,35,71,2},73,g::Variant::Open,false},9};
    g::Refusal failure{};
    Pose later=enemy;later.position[2]=1.70f;
    const auto recheck=[&]{
        const auto reason=ctx.fit.Check(placed,false,helper,later);
        range=g::RangeSample{helper,later,{},{},false,helper,reason};
        return reason;
    };
    Check(g::AfterStockDecline(ctx,refused,1350,failure,recheck)==g::Trial::Refused&&failure==g::Refusal::Contact,
          "later range failure keeps the gameplay refusal");
    Check(range&&range->infected.position[2]==1.75f&&range->gate==g::RangeRefusal&&
          ctx.initial->infected.position[2]==1.f,"final predicate uses its own inputs");
    const auto log=g::journal.Json();
    const auto event=log.rfind("live check after range failure");
    Check(event!=std::string::npos&&log.find("\"currentDistanceM\":1.7,",event)!=std::string::npos,
          "later live check has its own distance");
    ctx.predicate.reset();ctx.missingPredicatePose="victim placement unavailable";
    Check(g::AfterStockDecline(ctx,refused,1350,failure,recheck)==g::Trial::Refused&&!range&&
          ctx.missingPlacement==ctx.missingPredicatePose,"missing predicate inputs retain the role without borrowing numbers");
    std::puts("PASS r618 missing displays name the role and failed stock range uses separate predicate measurements");
    std::puts("PASS r618 early refusal keeps 1.75 m or the missing role apart from 1.00 m initial and 1.70 m later contact");
}
inline void Run(){
    PlacedGap();
    SprintContact();
    // NativeBoundary restores the world counter, but the channel retains
    // the newest room used by earlier input fixtures in this process.
    const auto room=standalone::enemies::scopeVersion.load();
    standalone::enemies::scopeVersion.store((std::max)(room,g::CameraReadFixture::Scope(g::channel)));
    SprintDecisions();
    standalone::enemies::scopeVersion.store(room);
    {
        namespace b=standalone::bystander;
        const auto pose=[](float x,float z,float degrees){
            const auto half=degrees*std::numbers::pi_v<float>/360.f;
            return g::Pose{{x,14.7f,z,1},{0,std::sin(half),0,std::cos(half)}};
        };
        // Recorded local starting headings, synthetic clip transforms.
        for(float heading:{132.f,351.f,211.f,1.f,0.f,180.f,270.f}){
            const auto local=pose(-414.f,-155.f,heading);
            for(float turn:{0.f,179.f,-177.f,92.f}){
                auto offset=pose(.04f,-.68f,turn);offset.position[1]=0;
                const auto align=[&](const g::Pose& ap,g::Pose& out){out=b::Compose(ap,offset);return true;};
                const auto ap=g::SavedPlayerReference(local,align);
                Check(ap&&standalone::pair_alignment::SamePlayerPose(b::Compose(*ap,offset),local),
                      "first victim sample recovers full local position and direction");
                if(turn==179.f)Check(b::Degrees(b::Yaw(b::Compose(local,offset))-b::Yaw(local))>175.f,
                      "raw body as action reference reproduces the reverse turn");
            }
        }
        const g::Pose local{};
        Check(!g::SavedPlayerReference(local,[](const auto&,auto&){return false;}),"missing clip fails closed");
        Check(!g::SavedPlayerReference(local,[](const auto&,auto& p){p.position[0]=1;return true;}),
              "mismatched stock round trip is rejected");
        std::puts("PASS r610 saved player reference restores heading and position across 28 local clip combinations");
    }
    {
        g::Message witness{};
        witness.step=g::Step::Offer;witness.sequence=1;witness.received=100;
        witness.id.grab.target={11,22,33,1};
        witness.id.grab.token=g::HoldGenerations(17,21);
        witness.decision=g::ClipDecision{g::AllFamilies};
        standalone::bystander::Stage stage{};
        stage.action=19;stage.move=stage.enemyMove=73;stage.ticket.playerWire=22;
        stage.ticket.generation={17,21};stage.target=witness.id.grab.target;
        Check(g::GuestHoldMatches(witness,stage,101),"signed physical struggle matches the displayed guest and infected");
        Check(!g::GuestHoldMatches(witness,stage,101+g::OfferLife),"expired physical struggle refused");
        ++stage.ticket.generation[1];
        Check(!g::GuestHoldMatches(witness,stage,101),"new infected action refused");
        --stage.ticket.generation[1];++stage.target.occurrence;
        Check(!g::GuestHoldMatches(witness,stage,101),"other spawn refused");
        --stage.target.occurrence;stage.victim=1;
        Check(!g::GuestHoldMatches(witness,stage,101),"physical guest must be the grabbed role");
        stage.victim=0;witness.decision->families=0;
        Check(!g::GuestHoldMatches(witness,stage,101),"withdrawn struggle refused");
    }
    std::puts("PASS r451 reverse rescue offer requires the fresh physical victim and matching observer action generations");
    {
        g::Message press{};press.step=g::Step::Request;press.hostDecision=true;
        press.id.grab.target={11,22,33,0};press.id.grab.token=139741055975192;
        press.id.press=2;press.hostHold=g::RescuePress{};press.hostHold->assist=g::Assist::Admitted;
        press.received=57922921;
        Check(g::AwaitGuestRebind(press,press.received+17),"fresh reverse press can await the next observed frame");
        Check(!g::AwaitGuestRebind(press,press.received+g::PressLife+1),"missing struggle cannot renew the press deadline");
        press.hostHold->assist=g::Assist::Placed;
        Check(!g::AwaitGuestRebind(press,press.received),"a placed request cannot rearm the grant");
        press.hostHold->assist=g::Assist::Admitted;press.step=g::Step::Cancel;
        Check(!g::AwaitGuestRebind(press,press.received),"cancellation remains final");
    }
    std::puts("PASS r454 fresh reverse rescue input survives a missing observation before grant");
    {
        g::Message request{};request.id={{{11,22,33,1},73,g::Variant::Open,false},4};
        request.hostDecision=true;request.step=g::Step::Request;request.received=1000;
        request.hostHold=g::RescuePress{};request.hostHold->assist=g::Assist::Admitted;
        request.hostHold->hold={771,66769};
        const g::ApproachGrant grant{request.id,request.hostHold->hold,2500};
        const auto held=request.id.grab;
        Check(grant.WaitForGuestObservation(request,held,1072)&&grant.WaitForGuestObservation(request,held,1742)&&
              grant.WaitForGuestObservation(request,held,1642),"observed floor gaps fit the original grants");
        request.decision=g::ClipDecision{0,g::Refusal::HelperDown};
        Check(!grant.WaitForGuestObservation(request,held,1072),"helper refusal cannot be postponed");
        request.decision.reset();
        Check(grant.WaitForGuestObservation(request,{},1742)&&!grant.WaitForGuestObservation(request,held,2401)&&
              !grant.WaitForGuestObservation(request,held,2501),"a second missing observation retains the grant within its original deadlines");
        auto replacement=held;++replacement.token;
        Check(!grant.WaitForGuestObservation(request,replacement,1742),"a different observed hold ends the wait");
        request.received=85829937;
        const g::ApproachGrant recorded{request.id,request.hostHold->hold,request.received+1500};
        Check(recorded.WaitForGuestObservation(request,held,85830640)&&
              recorded.WaitForGuestObservation(request,{},85830671),"Joel press 13 keeps its original grant after the second missing frame");
        request.received=1000;
        ++request.hostHold->hold.episode;
        Check(!grant.WaitForGuestObservation(request,held,1100),"changed signed hold cannot continue a grant");
        request.hostHold->hold=grant.hold;request.step=g::Step::Cancel;
        Check(!grant.WaitForGuestObservation(request,held,1100),"cancel cannot wait for a guest observation");
        request.step=g::Step::Request;request.hostHold->assist=g::Assist::Placed;
        Check(!grant.WaitForGuestObservation(request,held,1100),"a missing witness cannot admit a placed search");
    }
    std::puts("PASS granted rescue waits one missing guest observation within the original deadlines");
    constexpr g::Id predicate=17;
    Check(g::StockSelectedPredicate(true,true,predicate,false,0),"stock returned a required fit from a worker");
    Check(g::StockSelectedPredicate(true,true,predicate,true,predicate),"caller observed the same fit");
    Check(!g::StockSelectedPredicate(false,true,predicate,false,0) &&
          !g::StockSelectedPredicate(true,false,predicate,false,0) &&
          !g::StockSelectedPredicate(true,true,0,false,0) &&
          !g::StockSelectedPredicate(true,true,predicate,true,0) &&
          !g::StockSelectedPredicate(true,true,predicate,true,predicate+1),
          "failed, unchecked, missing and contradictory results refused");
    std::puts("PASS r451 host honors the stock worker selection for a required rescue fit");
    {
        g::Pose enemy{},target{};target.position[2]=-.8f;
        auto replica=target;replica.position[0]+=.05f;
        Check(g::ReplicaAtContact(replica,target,enemy),"ordinary replica at signed stock contact");
        replica.position[0]+=.06f;
        Check(!g::ReplicaAtContact(replica,target,enemy),"drift outside TW admission");
        replica=target;replica.position[2]=target.position[2]=.8f;
        Check(!g::ReplicaAtContact(replica,target,enemy),"matched poses outside stock cone");
    }
    std::puts("PASS r443 replicated helper contact keeps the signed pose and stock cone checks");
    // Signed helper positions delivered on host presses 1, 9 and 10.
    // Rotation is a fixture input. The archive retains only contact XYZ.
    {
        tw_player_locator_tests::Fixture receiver;
        for(const auto& xyz : {std::array{402.635f,1.74104f,237.563f},
                               std::array{403.688f,1.74096f,237.245f},
                               std::array{402.857f,1.74107f,237.309f}}){
            const native_join::Body signedPose{{xyz[0],xyz[1],xyz[2],1,0,0,0,1}};
            receiver.Select(signedPose);
            Check(receiver.Apply(signedPose) && receiver.state.good && receiver.state.step==4 &&
                  receiver.remote.Pose().local.v==signedPose.v && receiver.local.Pose().local.v==native_join::Body{}.v,
                  "signed rescue contact missed its bound helper or moved the physical victim");
        }
    }
    tw_player_locator_tests::Units();
    std::puts("PASS r437 three signed rescue contacts place the bound TW helper in the locator fixture");
    standalone::rescue_event::Sample lookup{};
    lookup.asked=lookup.bound=true;lookup.queries=1;lookup.event=218;lookup.filter=0;lookup.mask=1;
    lookup.victim=11;lookup.actor=11;lookup.generation=31;lookup.helperGeneration=44;
    lookup.actorId=22;lookup.actorGeneration=44;
    Check(lookup.ResolvedHelper(22,202,202,101,11,31),"verified stock helper alias resolves to the grabbed seat");
    Check(!lookup.ResolvedHelper(22,303,202,101,11,31)&&!lookup.ResolvedHelper(22,202,202,101,11,32),
          "other stock character and rebound victim keep the stock lookup");
    lookup.queries=2;
    Check(!lookup.ResolvedHelper(22,202,202,101,11,31),"ambiguous event query keeps the stock lookup");
    g::Pose already{},grabber{};
    already.position={401.164f,1.7413f,237.253f,1};
    grabber.position={400.743f,1.91093f,237.795f,1};
    grabber.rotation={0,-.234636f,0,.972083f};
    Check(g::ApproachBand(already,grabber)==g::Reach::Contact,"press five remains stock contact at the grant");
    g::Pose physical{},enemy{};
    physical.position={0,1.2f,2.6f,1};
    Check(g::ApproachBand(physical,enemy)==g::Reach::Approach,"inclusive horizontal and height bounds on the wrong side");
    physical.position[1]=1.21f;
    Check(!g::InBand(g::ApproachBand(physical,enemy)),"height outside approach");
    physical.position={0,0,2.61f,1};
    Check(!g::InBand(g::ApproachBand(physical,enemy)),"distance outside approach");
    physical.position[2]=1.3f;
    Check(g::StockPressReach(physical,enemy)==g::Reach::Behind,"r401 retains angle refusal");
    for(bool hostHelper:{false,true})for(auto variant:{g::Variant::Open,g::Variant::Wall}){
        nr_enemy::Link sender{11,22,3,4,1000,true,hostHelper,true},peer=sender;peer.host=!sender.host;
        const g::Attempt id{{{18,35,71,2},7,variant,!hostHelper},1};
        const auto& move=id.grab.Stock(g::Family::Blade);
        Check(move.intro&&move.clips[0]&&move.clips[2],"variant selects stock role pair");
        g::Pose helperOffset{},infectedOffset{};
        helperOffset.position[0]=variant==g::Variant::Wall?.45f:0.f;helperOffset.position[2]=-1.f;
        auto contact=g::ContactPose(enemy,infectedOffset,helperOffset);
        Check(contact&&g::StockPressReach(*contact,enemy)==g::Reach::Contact,"authored contact inside stock cone");
        auto fallback=g::ConeContact(physical,enemy);
        Check(g::StockPressReach(fallback,enemy)==g::Reach::Contact,"stock-cone fallback also reaches contact");
        const auto half=g::ApproachPose(physical,*contact,125);
        Check(half.position[2]<physical.position[2]&&half.position[2]>contact->position[2]&&
              g::ApproachPose(physical,*contact,250).position==contact->position,"bounded blend reaches exact target");
        g::Channel channel;
        g::RescuePress press{{91,12},1000,physical,g::Assist::Admitted};
        channel.Publish(1,1000,id,g::Step::Request,{},false,g::Family::Knife,g::ClipDecision{g::AllFamilies},{},press);
        auto msg=channel.Published(1,1);g::Message decoded{};
        auto bytes=g::Encode(sender,msg,0);
        Check(g::Decode(bytes,peer,decoded)&&decoded.hostHold->assist==g::Assist::Admitted&&decoded.id==id,"signed request body retains variant and seat");
        nr_enemy::Signer signer{ej::Digest{}};
        const auto mac=[&](g::Bytes b){return signer.Mac(b);};
        const auto verify=[&](g::Bytes b,g::Bytes tag){auto m=mac(b);return std::equal(m.begin(),m.end(),tag.begin());};
        auto tag=mac(bytes);bytes.insert(bytes.end(),tag.begin(),tag.end());g::Channel receiver;
        Check(!receiver.Receive(bytes,peer,1,1000,verify,true,true,nullptr,false,true,false)&&
              receiver.Receive(bytes,peer,1,1000,verify,true,true,nullptr,false,true,true),"switch off rejects assisted request; negotiated peer accepts");
        bytes.back()^=1;
        Check(!receiver.Receive(bytes,peer,1,1000,verify,true,true,nullptr,false,true,true),"invalid assist signature refused");
        msg.hostHold->assist=g::Assist::Off;
        auto old=g::Encode(sender,msg,0);tag=mac(old);old.insert(old.end(),tag.begin(),tag.end());
        Check(receiver.Receive(old,peer,1,1000,verify,true,true,nullptr,false,true,false),"r401 request still decodes with switch off");
        nr_enemy::Link host=sender;host.host=true;auto guest=host;guest.host=false;
        channel.Publish(1,1000,id,g::Step::Approach,{},false,g::Family::Knife,{},{},{},true);
        Check(g::Decode(g::Encode(host,channel.Published(1,2),0),guest,decoded)&&decoded.step==g::Step::Approach,"only host grants movement");
        press.assist=g::Assist::Placed;press.helper=*contact;
        channel.Publish(1,1250,id,g::Step::Request,{},false,g::Family::Knife,g::ClipDecision{g::FamilyBit(g::Family::Blade)},{},press);
        Check(g::Decode(g::Encode(sender,channel.Published(1,1),0),peer,decoded)&&decoded.hostHold->helper.position==contact->position&&
              decoded.hostHold->assist==g::Assist::Placed,"acting seat signs measured contact for one selected family");
        g::Pose drifted=enemy;drifted.position[2]+=.8f;
        Check(g::StockPressReach(press.helper,drifted)==g::Reach::Distant&&g::GrantedContact(*decoded.hostHold,drifted)==g::Reach::Contact,
              "small receiver drift cannot undo acting-seat contact on the current grant");
        drifted.position[2]+=2.f;
        Check(g::GrantedContact(*decoded.hostHold,drifted)!=g::Reach::Contact,"wrong-grab placement retains stock refusal");
        g::ApproachGrant grant{id,press.hold,1500};
        Check(grant.Matches(decoded,1250)&&!grant.Matches(decoded,1501),"matching placed request before grant deadline only");
        ++decoded.hostHold->hold.generation;
        Check(!grant.Matches(decoded,1250),"stale grab generation cannot consume a grant");
        --decoded.hostHold->hold.generation;grant={};
        Check(!grant.Matches(decoded,1250),"released grant cannot consume a placed request");
        g::OwnerChoice owner;auto changed=id.grab;++changed.token;unsigned starts{};
        auto start=[&]{++starts;return true;};
        Check(owner.Decide(id,changed,true,false,start)==g::Step::Ordinary&&!starts,"stale identity cannot start");
        owner={};Check(owner.Decide(id,id.grab,true,false,start)==g::Step::Started&&owner.Release()&&
            owner.Decide(id,id.grab,true,false,start)==g::Step::Released&&starts==1,"released grant cannot start twice");
    }
    Check(g::MovementGate(true,true,false)==g::MoveGate::Wait&&g::MovementGate(true,false,false)==g::MoveGate::Obstructed&&
          g::MovementGate(false,false,true)==g::MoveGate::Stop&&g::MovementGate(true,false,true)==g::MoveGate::Advance,
          "blocked target and released cast suppress movement before any placement");
    g::Pose heldEnemy{},helper{};
    helper.position[2]=-2.f;
    Check(g::ApproachBand(helper,heldEnemy)==g::Reach::Approach,"obstruction with only approach distance cannot submit contact");
    helper.position[2]=-.8f;
    Check(g::ApproachBand(helper,heldEnemy)==g::Reach::Contact,"helper walking into the stock cone supplies natural contact");
    std::puts("PASS r454 blocked rescue approach stops assisted movement and admits only measured natural contact");
    std::puts("PASS r408 rescuer admission, stock open and wall contact, signed seats, blocked path, stale and released grabs and switch off");
}
}
