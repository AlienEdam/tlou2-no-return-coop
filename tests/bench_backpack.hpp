// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "backpack_open.hpp"
#include "../src/animation_native.hpp"
#include "../src/encounter_departure.hpp"
#include "../src/bench_backpack.hpp"

namespace bench_backpack_tests {
namespace bench=standalone::bench;
namespace pub=backpack_publication_tests;
using namespace backpack_drawn_tests;
using backpack_drawn_tests::Check;
using Phase=inv::InventoryPhase;

namespace anim=standalone::animation;
using standalone::PlanPartner;
using Action=standalone::PartnerAction;
enum Ending : unsigned {WornExit,Withdraw,Direct,Rebind,Missing,NewActor,NewProp,Travel,Reconnect,Endings};

enum Repair : unsigned {Immediate,Delayed,ReplaceActor,ReplaceProp,Lookup,Repairs};
enum Opening : unsigned {Normal,ControllerOnly,RefusedClose,LooseOnly,Interrupted,SplitRetry,DoubleRetry,AcceptedGap,SecondOpen,ReopenGap};
inline unsigned hides{},shows{},refusals{};
inline void __fastcall SplitEnter(Ptr control,std::uint8_t option,std::uint8_t force){
    const auto& peer=pub::stock->peer;
    Check(bp::Same(bp::presented.owner,peer.owner)&&bp::Same(bp::presented.prop,peer.propHandle)&&
          bp::presented.art==peer.art,"cleanup already belongs to this private copy at stock entry");
    pub::Enter(control,option,force);
    Put(pub::stock->peer.prop+0x611,std::uint8_t{0});
    pub::Mask(pub::stock->loose,false);
}
inline void __fastcall LooseEnter(Ptr control,std::uint8_t option,std::uint8_t force){
    pub::Enter(control,option,force);
    pub::stock->Show(false,0);pub::Mask(pub::stock->loose,true);
}
inline void __fastcall RefuseLeave(Ptr control,std::uint8_t){
    Check(control==pub::stock->peer.control,"refuse only the private close");
    ++refusals;
}
inline void __fastcall IgnoreHide(Ptr prop,int view,bool secondary){
    Check(prop==pub::stock->peer.prop&&!view&&!secondary,"hide only the private ordinary view");
    ++hides;
}
inline void ShowPart(Ptr draw,std::uint64_t name,bool wear){
    Check(draw==pub::stock->worn.At()&&name==Worn&&wear,"repair only the known worn part");
    ++shows;pub::stock->worn.rows[0][0x384]|=std::byte{1};
}
inline std::uint64_t NoName(Ptr){return 0;}
inline void Visit(bool guest,native_join::Place room,Ending ending,Repair repair=Immediate,Opening opening=Normal){
    ControllerImage image;TestSeats seats(image.base);
    const auto art=guest?inv::Sid("backpack-abby"):inv::Sid("backpack-ellie-16");
    // Each fixture creates new objects in the same stack slots. Give them
    // distinct generations so the stock retry limiter sees separate lives.
    const unsigned life=4000*opening+10*(ending+Endings*(repair+Repairs*(unsigned(guest)+2*unsigned(room.sub==native_join::AquariumTask))));
    Player owner(image.base,28300+life,art),viewer(image.base,610+life,inv::Sid("backpack-ellie")),copy(image.base,810+life,art);
    const auto source=owner.Bind(image.base),local=viewer.Bind(image.base),peer=copy.Bind(image.base);
    seats.Set(source.owner,{});image.Bind(peer);
    std::array<std::byte,0xb0> localModels{};
    Put(local.actor+0x2c00,Addr(localModels));
    SkinJob body(source.actor,Worn),prop(source.prop,art),peerBody(peer.actor,Worn),peerProp(peer.prop,art);
    SkinJob localBody(local.actor,Worn),localProp(local.prop,local.art);
    pub::StockSwap stock{source,prop.draw,body.draw},swap{peer,peerProp.draw,peerBody.draw};
    const bench::SceneState hub{native_join::Scene::Hub,room,true,false};
    const auto read=[](bench::Id key,bench::Id& value){
        Check(key==inv::Sid("backpack-swapped?"),"stock flag name");value=1;return true;
    };
    stock.Show(false,0);
    Check(!bench::ObserveBackpack(hub,source.owner,100,read).at,"bench entry alone cannot remove a worn bag");
    stock.Show(true,0);
    const auto clear=bench::swapClear.load(),unknown=bench::swapUnknown.load(),positive=bench::swapSamples.load();
    for(unsigned flag:{0u,2u,3u})
        Check(!bench::ObserveBackpack(hub,source.owner,100,[&](auto,auto& result){
            result=flag;return flag!=3;
        }).at,"off, invalid and unreadable stock flags cannot open a bag");
    Check(bench::swapClear==clear+1&&bench::swapUnknown==unknown+2&&bench::swapSamples==positive,
          "one confirmed clear and two failed queries");
    Check(!bench::ObserveBackpack({},source.owner,100,read).at,"loading cannot publish the old room");
    Check(!bench::ObserveBackpack(hub,source.owner,100,[&](auto,auto& result){
        result=1;stock.Show(false,0);return true;
    }).at,"stock reattachment during the script read wins");
    stock.Show(true,0);
    const auto observed=bench::ObserveBackpack(hub,source.owner,100,read);
    Check(bench::swapClear==clear+1&&bench::swapSamples==positive+1&&observed.at==100,"same live owner and prop after stock flag read");
    bench::backpack.Publish(observed);
    inv::InventoryClock clock;
    inv::Inventory packet{};packet.bag={art,true,false,true,{.22f,1.06f,.52f},{0,0,0,1}};
    // InventoryClock uses host uptime. Start beyond the 2,550 ms return window from zero.
    constexpr bench::Id uptime=264449750;
    const auto ordinary=clock.Sample(14,uptime,true,false,true);
    Check(ordinary==Phase::Returning,"closed inventory reproduced the original misclassification");
    const auto phase=[&](auto place,auto now){return bench::BackpackPhase(ordinary,place,source.owner,packet.bag,now);};
    auto other=room;other.sub=room.sub==native_join::TheaterTask?native_join::AquariumTask:native_join::TheaterTask;
    Check(phase(other,100)==ordinary&&phase(room,99)==ordinary&&phase(room,201)==ordinary,"travel and stale reads");
    auto wrong=observed;++wrong.prop.generation;bench::backpack.Publish(wrong);
    Check(phase(room,100)==ordinary,"prop replacement");
    wrong=observed;++wrong.player.generation;bench::backpack.Publish(wrong);
    Check(phase(room,100)==ordinary,"seat replacement");
    bench::backpack.Publish(observed);
    packet.bag.placed=false;Check(phase(room,100)==ordinary,"missing placement");packet.bag.placed=true;
    Check(bench::BackpackPhase(Phase::Unknown,room,source.owner,packet.bag,100)==Phase::Unknown,"ineligible inventory stays disabled");
    packet.phase=phase(room,101);
    bp::ObserveInventory(source.owner,packet);
    Check(packet.phase==Phase::Holding&&packet.track.loose&&!packet.track.clip&&packet.track.stage==track::Stage::Holding,
          "completed bench swap publishes an owner hold with no invented craft clip");
    Check(!Signed(packet.track,packet.bag,guest,false).enabled,"older peer without drawn tracks");
    seats.Set(local.owner,peer.owner);swap.Show(false,0);
    const auto enter=bp::stockEnter;const auto leave=bp::stockLeave;
    bp::stockEnter=pub::Enter;bp::stockLeave=pub::Leave;pub::stock=&swap;
    const auto hide=bp::stockModelHide;
    const auto bind=[&](unsigned ticket){
        anim::Bind({local.owner,copy.owner,room,ticket,art});
        return anim::publishedBinding.load();
    };
    const auto first=bind(41);
    const auto display=[&](unsigned us){
        backpack_open_tests::SignedDisplay(local,peer,unsigned(first->traceId),packet,guest,us);
    };
    packet.phase=ordinary;packet.track.stage=track::Stage::Returning;
    display(1000000);display(1160000);
    Check(!swap.opens&&pub::Visible(peer.actor),"old returning stream waits for the absent craft proof");
    packet.phase=Phase::Holding;packet.track.stage=track::Stage::Holding;
    display(1200000);display(1200000);display(1359999);
    Check(!swap.opens,"a repeated packet or short hold cannot open the bag");
    const bool timed=opening==SplitRetry||opening==DoubleRetry;
    const bool reopen=opening==SecondOpen||opening==ReopenGap;
    if(reopen){
        display(1360000);display(1380000);
        Check(bp::openingAttempt.recorded&&bp::stockAttempts.last==bp::Change::None&&bp::VisibleOpenSwap(peer,Costume),
              "first open accepted and unchanged");
        bp::LeaveFrom(peer.control,1,0);
        Check(swap.closes==1&&!pub::Visible(peer.prop),"stock stowed the accepted bag");
    }
    if(opening==Interrupted){
        bp::stockEnter=SplitEnter;
        const auto before=bp::refused.load();
        bool interrupted=false;
        bp::DrawInventory(local.owner,peer.owner,first->traceId,packet,{},[&]{
            if(!interrupted&&bp::refused==before+1){
                const auto seen=bp::Bound(peer.owner);
                Check(seen.active&&!seen.visible&&!pub::Visible(peer.prop),"first stock read saw only the controller");
                Put(peer.actor+0x2f58,Ptr{});interrupted=true;
            }
            return true;
        },Costume,1360000);
        Check(interrupted&&swap.opens==1&&!swap.closes&&!bp::Bound(peer.owner).actor&&
              bp::presented.art==art&&!bp::wantedActor&&!bp::wantedProp&&!bp::remoteBound.load().controller,
              "failed follow-up defers writes without losing cleanup");
        Put(peer.actor+0x2f58,peer.control);
    }else if(opening==ReopenGap){
        const auto before=bp::opened.load();
        const auto openCopy=[&]{
            const auto live=bp::Bound(peer.owner);
            return bp::SameInstance(peer,live)&&live.active&&live.visible&&
                   pub::Visible(live.prop)&&!pub::Visible(live.actor)&&bp::VisibleOpenSwap(live,Costume);
        };
        bool missed=false;
        backpack_open_tests::SignedDisplay(local,peer,unsigned(first->traceId),packet,guest,1400000,[&]{
            if(!missed&&bp::opened==before+1){
                Check(swap.opens==2&&swap.closes==1&&openCopy(),"second open confirmed before the missed read");
                Put(peer.actor+0x2f58,Ptr{});missed=true;
            }
            return true;
        });
        Check(missed&&!bp::Bound(peer.owner).actor&&!bp::wantedActor&&!bp::wantedProp,
              "missed read after the successful second open pauses placement");
        const bool accepted=bp::openingAttempt.recorded&&!bp::openingAttempt.rejectedUs;
        Put(peer.actor+0x2f58,peer.control);
        Check(openCopy(),"same copy, both flags and both draws recovered before placement");
        bp::TrackedOffer offer{};
        for(unsigned us:{1420000u,1420000u,1499999u,1500000u}){
            display(us);
            Check(swap.opens==2&&swap.closes==1&&openCopy()&&bp::openingAttempt.recorded&&!bp::openingAttempt.rejectedUs&&
                  bp::TrackedOfferFor(peer.prop,offer)==bp::FloorCheck::Matched,
                  "same second open resumes placement without another close or open");
        }
        Check(accepted,"confirmed second open kept acceptance throughout the pause");
    }else if(opening==SecondOpen){
        bp::stockEnter=LooseEnter;bp::stockModelHide=backpack_open_tests::HideLoose;
        const auto before=bp::refused.load();
        bool missed=false;
        backpack_open_tests::SignedDisplay(local,peer,unsigned(first->traceId),packet,guest,1400000,[&]{
            if(!missed&&bp::refused==before+1){
                const auto seen=bp::Bound(peer.owner);
                Check(seen.actor&&!seen.active&&!seen.visible&&pub::Visible(peer.prop)&&swap.opens==2,
                      "second open left only the loose draw");
                Put(peer.actor+0x2f58,Ptr{});missed=true;
            }
            return true;
        });
        Check(missed&&!bp::openingAttempt.recorded&&bp::openingAttempt.rejectedUs==1400000&&
              !bp::remoteBound.load().controller&&!bp::wantedActor&&!bp::wantedProp&&bp::presented.art==art,
              "failed second open records rejection despite the missed follow-up read");
        Put(peer.actor+0x2f58,peer.control);
        bp::stockAttempts.at-=180; // Let the local limiter expire with only 20 ms of signed progress.
        bp::stockEnter=pub::Enter;display(1420000);
        Check(swap.opens==2&&!bp::presented.art&&!pub::Visible(peer.prop)&&pub::Visible(peer.actor),
              "clean up the loose draw without another open");
        display(1499999);
        Check(swap.opens==2,"second rejection still holds one microsecond early");
        display(1500000);
        Check(swap.opens==3&&bp::openingAttempt.recorded&&bp::VisibleOpenSwap(peer,Costume),
              "second rejection allows a new open at 100 ms");
    }else if(opening==AcceptedGap){
        display(1360000);
        bp::TrackedOffer offer{};
        Check(bp::openingAttempt.recorded&&bp::stockAttempts.last==bp::Change::Open&&
              bp::TrackedOfferFor(peer.prop,offer)==bp::FloorCheck::Matched&&bp::VisibleOpenSwap(peer,Costume),
              "signed hold already owns a visible private swap");
        // With no native locator in this fixture, the first check after the
        // no-change decision is the caller's follow-up controller read.
        bool missed=false;
        backpack_open_tests::SignedDisplay(local,peer,unsigned(first->traceId),packet,guest,1380000,[&]{
            if(!missed&&bp::stockAttempts.last==bp::Change::None){
                const auto live=bp::Bound(peer.owner);
                Check(bp::SameInstance(peer,live)&&live.active&&live.visible&&swap.opens==1&&!swap.closes,
                      "both flags still agree after the unchanged presentation");
                Put(peer.actor+0x2f58,Ptr{});missed=true;
            }
            return true;
        });
        Check(missed&&!bp::Bound(peer.owner).actor&&!bp::wantedActor&&!bp::wantedProp&&
              bp::TrackedOfferFor(peer.prop,offer)==bp::FloorCheck::OfferChanged&&
              bp::Same(bp::presented.owner,peer.owner)&&bp::Same(bp::presented.prop,peer.propHandle)&&bp::presented.art==art,
              "late miss suspends placement and preserves the exact cleanup target");
        if(ending==Direct){
            Put(peer.actor+0x2f58,peer.control);
            const auto held=bp::nativeLeaveHeld.load();
            bp::LeaveFrom(peer.control,0,0);
            Check(!swap.closes&&bp::nativeLeaveHeld==held+1&&bp::VisibleOpenSwap(peer,Costume),
                  "ordinary leave before the next display keeps the recovered bag open");
            for(unsigned us:{1380000u,1380000u,1390000u,1430000u,1479999u,1480000u}){
                display(us);
                const auto live=bp::Bound(peer.owner);
                Check(swap.opens==1&&!swap.closes&&bp::SameInstance(peer,live)&&live.active&&live.visible&&
                      bp::VisibleOpenSwap(live,Costume)&&bp::openingAttempt.recorded&&!bp::openingAttempt.rejectedUs&&
                      bp::TrackedOfferFor(peer.prop,offer)==bp::FloorCheck::Matched,
                      "same open bag resumes placement without a close or reopen through 100 ms");
            }
        }else{
            packet={};display(1390000);
            Check(!swap.closes&&bp::presented.art==art&&!bp::openingAttempt.recorded&&!bp::playRequest.load().binding&&
                  !bp::remoteBound.load().controller&&!bp::wantedActor&&!bp::wantedProp,"withdrawal while unreadable keeps only cleanup pending");
            Put(peer.actor+0x2f58,peer.control);
        }
    }else if(timed){
        bp::stockEnter=opening==SplitRetry?SplitEnter:backpack_open_tests::DuplicateEnter;
        bp::stockLeave=backpack_open_tests::PartialLeave;bp::stockModelHide=IgnoreHide;hides=0;
        display(1360000);
        Check(hides==1&&bp::presented.art,"an ignored hide leaves work during the retry interval");
        bp::stockModelHide=backpack_open_tests::HideLoose;
        for(unsigned step=1;step<=10;++step){
            display(1360000+(guest?0:step*9999));
            Check(swap.opens==1&&swap.closes==1&&!bp::presented.art&&!pub::Visible(peer.prop)&&pub::Visible(peer.actor),
                  "frozen and advancing holds allow cleanup but no repeat open");
        }
        display(1459999);
        Check(swap.opens==1,"no retry one microsecond early");
        bp::stockEnter=pub::Enter;bp::stockLeave=pub::Leave;display(1460000);
        Check(swap.opens==2&&swap.closes==1&&bp::VisibleOpenSwap(peer,Costume),"open again at 100 ms of signed time");
    }else if(opening!=Normal){
        Check(!bp::presented.art,"partial open starts without a saved target");
        hides=shows=refusals=0;
        bp::stockEnter=opening==ControllerOnly?SplitEnter:opening==LooseOnly?LooseEnter:backpack_open_tests::DuplicateEnter;
        bp::stockLeave=opening==RefusedClose?RefuseLeave:backpack_open_tests::PartialLeave;
        bp::stockModelHide=opening==RefusedClose?backpack_open_tests::HideLoose:IgnoreHide;
        display(1360000);
        const auto after=bp::Bound(peer.owner);
        Check(swap.opens==1&&swap.closes==unsigned(opening==ControllerOnly)&&refusals==unsigned(opening==RefusedClose)&&
              after.active==(opening==RefusedClose)&&after.visible==after.active&&pub::Visible(peer.prop)&&
              hides==unsigned(opening!=RefusedClose)&&bp::Same(bp::presented.owner,peer.owner)&&
              bp::Same(bp::presented.prop,peer.propHandle)&&!bp::wantedProp&&!bp::wantedActor,
              "keep each rejected open until the flags and ordinary draw agree");
    }else{
        display(1360000);display(1380000);
        Check(swap.opens==1&&bp::VisibleOpenSwap(peer,Costume)&&bp::meshToRender.bag.art==art&&
              inv::Track(bp::meshToRender.bag)&&std::abs(bp::meshToRender.bag.point[1]-1.06f)<.002f,
              "one visible private swap and signed owner placement");
    }
    bench::backpack.Publish({});
    if(ending==WornExit){
        packet={};packet.phase=clock.Sample(14,uptime+200,true,false,false);packet.bag={art,false};
        Check(packet.phase==Phase::Worn,"no synthetic inventory return tail");display(1400000);
    }else if(ending==Withdraw){packet={};display(1400000);if(opening==AcceptedGap)display(1420000);}
    else if(ending==Direct)bp::Restore(local.owner,peer.owner,first->traceId,[]{return true;},Costume);
    else{
        const bool travel=ending==Travel,reconnect=ending==Reconnect,retire=travel||reconnect;
        const auto action=PlanPartner(true,!reconnect,true,travel,false,false,true);
        Check(action==(retire?Action::Release:Action::Hold),"departure retires, one missing body holds");
        bp::TrackedOffer old{};
        Check((bp::TrackedOfferFor(peer.prop,old)==bp::FloorCheck::Matched)==(opening==Normal),
              "only an accepted open can own placement");
        anim::Bind({});
        Check(!anim::publishedBinding.load()&&!bp::wantedProp&&!bp::wantedActor&&!bp::playRequest.load().binding&&
              bp::TrackedOfferFor(peer.prop,old)!=bp::FloorCheck::Matched&&swap.closes==unsigned(opening==ControllerOnly),"unbind cancels pose and placement only");
        if(retire){
            bp::negotiated=false;bp::inventoryPeer=false;
            Check(PlanPartner(true,true,!reconnect,false,true,true,true)==Action::Release&&
                  PlanPartner(false,!reconnect,true,travel,false,false,true)==Action::Hold,
                  "finish retirement before a fresh spawn");
            if(reconnect)Check(PlanPartner(true,true,false,false,false,true,true)==Action::Release,
                               "a new ticket cannot retain the previous partner");
            seats.Set(local.owner,{});copy.actorSlot[1]=0;
            Check(standalone::GenerationGone(peer.owner,[](auto at,auto& v){return bp::mem::Read(at,v);}),
                  "old slot released");
            Check(PlanPartner(false,true,true,false,false,true,true)==Action::Present,"ready to spawn");
            copy.actorSlot[1]=peer.actor;
            bp::negotiated=true;bp::inventoryPeer=true;
        }else Check(PlanPartner(true,true,true,false,false,true,true)==Action::Present,"resume retained partner");
        // Reuse addresses, seat and art. Change just one generation in each replacement control.
        if(retire||ending==NewActor){
            ++copy.owner.generation;Put(peer.actor+0x94,copy.owner.generation);Put(peer.prop+0x600,copy.owner);
        }
        if(retire||ending==NewProp){
            ++copy.item.generation;Put(peer.prop+0x94,copy.item.generation);Put(peer.control+0x198,copy.item);
        }
        seats.Set(local.owner,copy.owner);
        auto next=bind(reconnect?42:41);
        auto live=bp::Bound(copy.owner);
        Check(next&&next->traceId!=first->traceId&&live.actor&&(opening==Interrupted?live.active&&!live.visible:pub::Visible(live.prop))&&
              (opening!=Normal||(live.active&&live.visible)),"new binding with a live loose bag");
        auto name=Costume;
        const auto resume=[&]{
            if(ending==Missing||ending==NewProp||travel)
                bp::Restore(local.owner,copy.owner,next->traceId,[&]{return next==anim::publishedBinding.load();},name,ShowPart);
            else backpack_open_tests::SignedDisplay(local,live,unsigned(next->traceId),{},guest,1400000);
        };
        const auto replace=[&]{
            if(repair==ReplaceActor){
                ++copy.owner.generation;Put(peer.actor+0x94,copy.owner.generation);Put(peer.prop+0x600,copy.owner);
            }else{
                ++copy.item.generation;Put(peer.prop+0x94,copy.item.generation);Put(peer.control+0x198,copy.item);
            }
            seats.Set(local.owner,copy.owner);next=bind(42);live=bp::Bound(copy.owner);
        };
        const auto unchanged=[&]{
            const auto actor=copy.actor,propBytes=copy.prop,controller=copy.controller;
            const auto bodyMask=peerBody.draw.control,propMask=peerProp.draw.control;
            const auto bodyRows=peerBody.draw.rows,propRows=peerProp.draw.rows;
            const auto root=peerProp.group.bytes;
            const auto closes=swap.closes,attempts=hides;
            resume();resume();
            Check(swap.closes==closes&&hides==attempts&&!shows&&!bp::presented.art&&
                  copy.actor==actor&&copy.controller==controller&&copy.prop==propBytes&&
                  bodyMask==peerBody.draw.control&&propMask==peerProp.draw.control&&
                  bodyRows==peerBody.draw.rows&&propRows==peerProp.draw.rows&&
                  root==peerProp.group.bytes,"no close, hide or movement on a replacement");
        };
        hides=shows=0;
        if(opening!=Normal&&opening!=AcceptedGap){
            bp::stockLeave=backpack_open_tests::PartialLeave;
            bp::stockModelHide=IgnoreHide;
            if(opening==RefusedClose)Sleep(205); // Allow the 180 ms stock close retry interval to pass.
            if(repair==ReplaceActor||repair==ReplaceProp){
                replace();
                unchanged();
            }else{
                resume();
                const auto stowed=bp::Bound(copy.owner);
                Check(!stowed.active&&!stowed.visible&&bp::presented.art&&hides==1&&
                      swap.closes==unsigned(opening!=LooseOnly)&&pub::Visible(peer.prop),
                      "retry a refused close and retain only unfinished draw work");
                bp::stockModelHide=backpack_open_tests::HideLoose;
                resume();resume();
                Check(!bp::presented.art&&bp::TrackedOfferFor(peer.prop,old)!=bp::FloorCheck::Matched,
                      "draw retry ends cleanup without restoring placement");
            }
        }else if(ending==Rebind||ending==Missing){
            Put(peer.actor+0x2f58,Ptr{});resume();
            Check(!swap.closes&&bp::presented.art&&!bp::wantedProp,"retry an unreadable binding without placement");
            Put(peer.actor+0x2f58,peer.control);
            bp::stockLeave=backpack_open_tests::PartialLeave;
            const bool delay=repair==Delayed||repair==ReplaceActor||repair==ReplaceProp;
            bp::stockModelHide=delay?IgnoreHide:backpack_open_tests::HideLoose;
            auto& bag=peerProp.draw;
            for(auto& row:bag.rows)row[0x386]=std::byte{2};
            if(repair==Lookup){
                name=NoName;
                peerBody.draw.rows[0][0x384]=std::byte{2};
            }
            const auto masked=bag.rows;
            resume();
            Check(swap.closes==1&&bag.rows==masked&&bag.control[0x48]==(delay?std::byte{3}:std::byte{2})&&
                  bag.control[0x49]==std::byte{3}&&bag.control[0x4a]==std::byte{3}&&hides==unsigned(delay)&&
                  bool(bp::presented.art)==(delay||repair==Lookup)&&!bp::wantedProp,
                  "temporary suppression neither skips nor confirms the ordinary hide");
            for(auto& row:bag.rows)row[0x386]=std::byte{3};
            if(repair==ReplaceActor||repair==ReplaceProp){
                replace();
                Check(live.actor&&!live.active&&!live.visible&&pub::Visible(live.prop),"replacement before draw retry");
                unchanged();
            }else{
                bp::stockModelHide=backpack_open_tests::HideLoose;
                if(repair==Lookup){
                    auto& row=peerBody.draw.rows[0];
                    Check(!shows&&row[0x384]==std::byte{2}&&pub::Visible(peer.actor),"unrelated row cannot confirm wear");
                    name=Costume;Put(Addr(row)+0x28,inv::Sid("other part"));resume();
                    Check(bp::presented.art&&!shows,"no matching body row keeps cleanup pending");
                    Put(Addr(row)+0x28,Worn);
                }
                resume();resume();
                Check(!bp::presented.art&&shows==unsigned(repair==Lookup)&&bag.control[0x48]==std::byte{2}&&
                      bp::TrackedOfferFor(peer.prop,old)!=bp::FloorCheck::Matched,"draw recovery consumes only cleanup");
            }
        }else unchanged();
    }
    if(ending<NewActor){
        const bool replaced=repair==ReplaceActor||repair==ReplaceProp;
        Check(swap.closes==unsigned(timed||reopen)+unsigned(opening!=LooseOnly&&!((opening==RefusedClose||opening==Interrupted)&&replaced)),
              "no further stock close on a draw retry or a replacement");
        if(repair!=ReplaceActor&&repair!=ReplaceProp)
            Check(!bp::presented.art&&bp::SubmittedWorn(peer,Costume)==bp::DrawState::Visible&&!pub::Visible(peer.prop),
                  "the named worn bag is visible and the loose bag stays hidden");
    }
    Check(!bp::wantedProp&&!bp::wantedActor&&!bp::playRequest.load().binding&&!bp::Bound(local.owner).active&&
          !stock.closes&&swap.opens==1+unsigned(timed||reopen)+unsigned(opening==SecondOpen),"no placement, replay or physical player change");
    anim::Bind({});
    bp::stockModelHide=hide;
    bp::stockEnter=enter;bp::stockLeave=leave;pub::stock=nullptr;bp::drawing::watched[0]=0;
}
enum PickupMode : unsigned {NormalSpeed=1,Cancelled,FlagCleared};
// Run the signed state through the movement buffer before drawing the two
// masks. A direct call to DrawInventory misses the newest-state override.
inline void Pickup(bool guest,native_join::Place room,PickupMode mode,std::ostream* trace=nullptr){
    const auto save=[&](const auto& value){
        if(trace)trace->write(reinterpret_cast<const char*>(&value),sizeof(value));
    };
    namespace motion=standalone::tw_movement;
    const unsigned attach=mode==NormalSpeed?37u:20u;
    const auto art=guest?inv::Sid("backpack-abby"):inv::Sid("backpack-ellie-16");
    const unsigned base=50000+100*mode+10*unsigned(guest)+20*unsigned(room.sub==native_join::AquariumTask);
    ControllerImage image;TestSeats seats(image.base);
    Player owner(image.base,base,art),viewer(image.base,base+1,inv::Sid("backpack-ellie")),copy(image.base,base+2,art);
    const auto source=owner.Bind(image.base),local=viewer.Bind(image.base),peer=copy.Bind(image.base);
    image.Bind(peer);
    std::array<std::byte,0xb0> models{};Put(local.actor+0x2c00,Addr(models));
    SkinJob body(source.actor,Worn),prop(source.prop,art),peerBody(peer.actor,Worn),peerProp(peer.prop,art);
    std::array<std::byte,0xb0> ownerModels{};Put(source.actor+0x2c00,Addr(ownerModels));
    SkinJob localBody(local.actor,Worn),localProp(local.prop,local.art);
    pub::StockSwap stock{source,prop.draw,body.draw},swap{peer,peerProp.draw,peerBody.draw};
    const auto enter=bp::stockEnter;const auto leave=bp::stockLeave;
    bp::stockEnter=pub::Enter;bp::stockLeave=pub::Leave;pub::stock=&swap;
    bp::ReleaseAuthority();swap.Show(false,0);
    const state::Identity id{room,art,3};
    state::Channel channel;channel.Bind(41,room,art);
    motion::Options options;options.fixedDelayMs=56;options.dequantize=false;motion::peer.Configure(options);
    join_flow::Bytes32 key{};key[1]=42;
    inv::InventoryClock clock;
    const bench::SceneState hub{native_join::Scene::Hub,room,true,false};
    unsigned overlap{},firstWorn{},closed{},lastLoose{};
    for(unsigned seq=1;seq<=attach+9;++seq){
        const unsigned ms=8000+16*seq;
        const bool off=seq<attach;
        bp::orientation::Pending capture;
        seats.Set(source.owner,{});stock.Show(off,0);
        const bool flag=mode!=FlagCleared||seq+2<attach;
        bench::backpack.Publish(bench::ObserveBackpack(hub,source.owner,ms,[&](auto,auto& value){value=flag;return true;}));
        state::Frame f{};f.ownerAlive=true;f.lifeStartSeq=1;
        auto& v=f.details.inventory;
        v.bag={art,off,false,off,{.22f,1.f+.012f*seq,.52f-.014f*seq},{0,0,0,1}};
        if(trace&&off)v.bag.rotation=r263_body_bag_tests::Raised(.09f*seq);
        const auto phase=clock.Sample(41,ms,true,false,off);
        v.phase=bench::BackpackPhase(phase,room,source.owner,v.bag,ms);
        if(off){
            v.body.rig=31;v.body.hierarchy=23;
            for(auto& q:v.body.rotation)q[3]=1;
            v.body.pelvis[0]=.012f*seq;
        }
        std::uint64_t selected{};
        bp::ObserveInventory(source.owner,v,&selected);
        Check(v.phase==(!off?Phase::Worn:flag?Phase::Holding:Phase::Returning)&&
              pub::Visible(source.prop)==off&&pub::Visible(source.actor)!=off,"owner swap and both masks");
        const auto send=[&](state::Kind kind,const state::Datagram& data){
            state::Header h{kind,id,seq,ms*1000ull},seen{};state::Span payload{};
            const auto wire=state::Wrap(h,guest,key,data);
            if(trace)trace->write(reinterpret_cast<const char*>(wire.data()),wire.size());
            Check(state::Open(wire,!guest,key,seen,payload)&&channel.Receive(seen,payload,41,ms,ms),"signed pickup stream");
        };
        state::Datagram animation(12);native_join::Put(animation.data(),seq,4);native_join::Put(animation.data()+4,ms,4);
        native_join::Put(animation.data()+9,1,2);
        send(state::Kind::Animation,animation);send(state::Kind::State,state::Encode(f,true,true,true,true,true));
        if(trace){
            capture.seats[0].Stage(source.owner,source.actor,{id.stream,seq,0,0,0,ms*1000ull,selected},v);
            bp::orientation::Sample(0,capture.seats[0],GetTickCount64(),[](Ptr p,native_join::Body& b){return bp::RenderWorld(p,b);},Costume);
        }
        seats.Set(local.owner,peer.owner);
        state::Remote latest{};motion::Display draw{};
        Check(channel.DrawWith(41,room,art,ms,16,latest,draw,[](auto n,auto bytes,double at){
            return motion::peer.Animation(n,static_cast<unsigned>(native_join::Get(bytes.data()+4,4)),at);
        }),"draw buffered pickup");
        if(!draw.locatorValid)continue;
        const auto& shown=latest.details.inventory;
        const unsigned hand=draw.fraction>=1?draw.upperSeq:draw.sourceSeq;
        bp::DrawInventory(local.owner,peer.owner,41,shown,{},[]{return true;},Costume,latest.inventorySourceUs,1);
        if(trace){
            save(draw.sourceSeq);save(draw.upperSeq);save(draw.fraction);save(latest.inventorySourceUs);
            save(shown.phase);save(shown.bag.rotation);save(shown.bag.point);save(swap.opens);save(swap.closes);
            save(pub::Visible(peer.prop));save(pub::Visible(peer.actor));save(bp::wantedProp.load()==peer.prop);
            save(bp::openingAttempt.route);save(bp::presented.art);
            const auto selectedSeq=hand>=attach?seq:hand;
            Check(latest.inventorySeq==selectedSeq&&latest.inventorySourceUs==1000ull*(8000+16*selectedSeq)&&
                latest.inventoryLower==draw.sourceSeq&&latest.inventoryUpper==draw.upperSeq&&
                latest.inventoryFraction==draw.fraction,"selected inventory and buffered endpoints survive the newest worn override");
            capture.seats[1].Stage(peer.owner,peer.actor,{latest.owner.stream,latest.inventorySeq,latest.inventoryLower,
                latest.inventoryUpper,latest.inventoryFraction,latest.inventorySourceUs},shown);
            bp::orientation::Sample(1,capture.seats[1],GetTickCount64(),
                [](Ptr p,native_join::Body& b){return bp::RenderWorld(p,b);},Costume);
        }
        if(hand>=attach&&!firstWorn)firstWorn=seq;
        if(swap.closes&&!closed)closed=seq;
        if(!off&&hand<attach)++overlap;
        if(hand<attach&&hand>=13){
            bp::TrackedOffer offer{};
            Check(swap.opens==1&&!swap.closes&&bp::VisibleOpenSwap(peer,Costume)&&
                  bp::TrackedOfferFor(peer.prop,offer)==bp::FloorCheck::Matched,"loose prop stays visible through the buffered pickup");
            const bool samePhase=draw.upperSeq<attach&&(mode!=FlagCleared||hand+2>=attach||draw.upperSeq+2<attach);
            const float sample=hand+(samePhase?draw.fraction:0.f);
            Check(inv::Valid(shown.body)&&std::abs(shown.body.pelvis[0]-.012f*sample)<.002f&&
                  std::abs(offer.bag.point[1]-(1.f+.012f*sample))<.002f&&
                  std::abs(offer.bag.point[2]-(.52f-.014f*sample))<.002f,"pickup position follows the displayed owner pose");
            lastLoose=seq;
        }
        if(hand>=attach)Check(!bp::wantedProp&&!bp::presented.art&&!pub::Visible(peer.prop)&&
            bp::SubmittedWorn(peer,Costume)==bp::DrawState::Visible&&swap.closes==1,"only the worn bag on the attachment frame");
    }
    Check(overlap>=2&&firstWorn&&lastLoose+1==firstWorn&&closed==firstWorn&&swap.opens==1&&
          !stock.closes&&!bp::Bound(local.owner).active,"one hand-back on the displayed source frame");
    std::printf("Pickup guest=%u aquarium=%u mode=%u owner=%u buffered=%u close=%u overlap=%u\n",
        unsigned(guest),unsigned(room.sub==native_join::AquariumTask),unsigned(mode),attach,firstWorn,closed,overlap);
    bench::backpack.Publish({});channel.Disconnect();motion::peer.Configure({});
    bp::stockEnter=enter;bp::stockLeave=leave;pub::stock=nullptr;bp::drawing::watched[0]=0;
}

inline void Run(){
    const bool previous=bp::drawTrackPeer.exchange(true);
    for(auto sub:{native_join::TheaterTask,native_join::AquariumTask})
        for(bool guest:{false,true})for(unsigned ending=0;ending<Endings;++ending){
            const auto last=ending==Missing?Lookup:ending==Rebind?ReplaceProp:Immediate;
            for(unsigned repair=0;repair<=last;++repair)
                Visit(guest,{native_join::HubNode,sub,0},Ending(ending),Repair(repair));
        }
    for(auto ending:{Rebind,Missing})for(auto opening:{ControllerOnly,RefusedClose,LooseOnly,Interrupted})
        for(auto repair:{Delayed,ReplaceActor,ReplaceProp})
            Visit(ending==Missing,{native_join::HubNode,native_join::TheaterTask,0},ending,repair,opening);
    for(bool frozen:{false,true})for(auto opening:{SplitRetry,DoubleRetry})
        Visit(frozen,{native_join::HubNode,native_join::TheaterTask,0},Direct,Immediate,opening);
    for(bool guest:{false,true})for(auto ending:{Direct,Withdraw,NewActor,NewProp})
        Visit(guest,{native_join::HubNode,native_join::TheaterTask,0},ending,Immediate,AcceptedGap);
    for(bool guest:{false,true})for(auto opening:{SecondOpen,ReopenGap})
        Visit(guest,{native_join::HubNode,native_join::TheaterTask,0},Direct,Immediate,opening);
    for(auto sub:{native_join::TheaterTask,native_join::AquariumTask})
        for(bool guest:{false,true})for(auto mode:{NormalSpeed,Cancelled,FlagCleared})
            Pickup(guest,{native_join::HubNode,sub,0},mode);
    bp::drawTrackPeer=previous;
    std::puts("PASS r696 workbench pickup follows the buffered hands and swaps both masks on the owner frame in both rooms and seats");
    std::puts("PASS r608 confirmed second backpack open survives a missed read and resumes placement without cycling");
    std::puts("PASS r608 ordinary leave after a missed read keeps the same backpack open until the next display");
    std::puts("PASS r608 failed loose-only second open waits 100 ms of signed time after a missed read");
    std::puts("PASS r608 late backpack read pauses placement, resumes without cycling for 100 ms and closes only the surviving copy on withdrawal");
    std::puts("PASS r608 interrupted backpack read preserves cleanup through both exits and skips either replacement");
    std::puts("PASS r608 partial and double backpack rejections allow cleanup and wait 100 ms on frozen and advancing holds");
    std::puts("PASS r608 both exits retain partial backpack opens, retry refused closes and skip replacements");
    std::puts("PASS r608 signed workbench backpack follows verified swaps and clear reads in both rooms and roles");
    std::puts("PASS r608 backpack retries after rebinding, closes once on withdrawal or missing movement and leaves replacements untouched on travel and reconnect");
    std::puts("PASS r608 ordinary backpack hide survives temporary suppression and retries missing worn parts without a second close");
}
}
