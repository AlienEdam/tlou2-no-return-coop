// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_history.hpp"
#include "revive_transport.hpp"
#include "../src/grapple_rescue_native.hpp"

namespace combat_history_tests {
namespace gr=standalone::grab_replay;
namespace rv=standalone::coop_revive;
namespace rescue=standalone::grapple_rescue;
namespace obs=standalone::obs;
inline unsigned clockCalls{};
inline void RescueDecision(){
    const auto clock=standalone::ordinary_transition::frameClock.exchange(+[]()->Id{++clockCalls;return 2048;});
    const auto saved=rescue::turn::window;
    const rescue::Attempt id{{{81,101,102,3},16,rescue::Variant::Wall,true},7};
    rescue::RescueDraws draws{};
    draws[0].clip=701;draws[0].phase=.5f;
    Pose reference{};reference.position[0]=3.f;
    const nr_enemy::Link link{301,302,1,2,1,true,true,true};
    const bool alignment=standalone::rescue_alignment::enabled;
    const auto decide=[&](bool on,bool journal){
        standalone::rescue_alignment::enabled=journal;
        h::archive=on;
        h::Batch batch;
        auto& w=rescue::turn::window;
        w={};w.id=id;w.scope=7;
        rescue::Channel owner;
        clockCalls=0;
        rescue::turn::Sample(id,draws,"owner sample",reference);
        Expect(!clockCalls,"owner decision queried render clock");
        // Publish assigns the phase before the older alignment journal stamps
        // it and its poses. Keep those reads in the whole-call comparison.
        owner.Publish(7,100,id,rescue::Step::Phase,draws,false,rescue::Family::Knife,{},reference);
        const auto published=clockCalls;
        const auto phase=owner.Published(7,rescue::Lane(rescue::Step::Phase));
        Expect(phase.id==id&&phase.draws==draws&&phase.reference==reference,"owner phase changed");
        rescue::turn::Sample(phase.id,phase.draws,"signed",phase.reference);
        rescue::Presentation play{};
        Expect(rescue::PlayLocalContact({},phase,{},116,play),"unrelated local contact blocked");
        Expect(w.samples==draws&&w.reference==reference&&clockCalls==published,"signed decision queried render clock");
        return std::pair{rescue::Encode(link,phase,16),clockCalls};
    };
    const auto off=decide(false,true),on=decide(true,true);
    const auto isolated=decide(true,false);
    Expect(off==on&&isolated.first==off.first&&!isolated.second,"changed packet or whole-call read count");
    standalone::rescue_alignment::enabled=alignment;
    rescue::turn::window=saved;
    standalone::ordinary_transition::frameClock=clock;
    std::printf("PASS r739 rescue decisions add zero frame reads, identical phase bytes, %u prior alignment clock calls after publication\n",on.second);
}
struct Retry {
    gr::Request req{};
    bool ordinary{};
    gr::Request Waiting(Id){return {};}
    gr::Request Visual(Id,gr::End&,gr::End,const gr::WaitCheck&){return req;}
    gr::End StopVisual(const gr::Request&,Id,gr::End end){return end;}
    void LocalBite(const gr::Request&,Id,const standalone::bite_down::Frame&,gr::End){
        Expect(false,"disabled local bite intercepted a playback retry");
    }
    bool StartVisual(const gr::Request&,Id,unsigned){return true;}
    const char* WaitRefusal(const gr::Request&,gr::End&){return nullptr;}
    gr::End Check(const gr::Request&,bool,bool){return gr::End::None;}
    bool OrdinarySource(){return ordinary;}
    bool Prepare(const gr::Request&,std::array<float,2>& seconds,Id){seconds={2.f,2.f};return true;}
    bool Play(unsigned i,const gr::Request&,float,gr::Playback& play,bool){play.issued[i].retryable=true;return false;}
    std::optional<float> Phase(unsigned,const gr::Request&,gr::Instance&){return {};}
    gr::Cleanup Fade(unsigned,const gr::Request&,gr::Instance&){return gr::Cleanup::Gone;}
};
inline void Switches(){
    auto& ring=obs::rings[obs::Bite];
    for(unsigned mode=0;mode<4;++mode){
        const bool decisions=!(mode&1),history=!(mode&2);
        const bool configured=h::Configure([&](std::wstring_view key){
            if(key==L"TraceCombatDecisions")return decisions;
            Expect(key==L"TraceCombatHistory","unexpected history option");return history;
        });
        Expect(configured==decisions&&h::On()==(mode==0)&&obs::enabled,"wrong history gate");
        const auto first=ring.total.load(),at=h::sequence.load();
        Retry api;
        api.req.local=true;api.req.cue.episode=7;api.req.cast.successor=true;
        gr::Driver driver;
        Expect(!driver.Tick(api,api,100,0)&&driver.play.issued[0].retryable,"missing retry");
        api.ordinary=true;
        Expect(!driver.Tick(api,api,116,0),"pending ordinary grab changed");
        gr::ObservePlayback(api.req,0,"play already issued",0);
        gr::ObservePlayback(api.req,0,"play no longer current",0);
        gr::ObserveRole(api.req,0,"pending layer",0);
        Expect(ring.total-first==(mode?1u:5u)&&h::sequence-at==(mode?0u:6u),"wrong playback trace count");
        obs::Row last{};
        Expect(ring.Copy(ring.total,last)&&std::string_view(last.event)=="pending layer","old trace disabled");
    }
    h::archive=true;
    std::puts("PASS r739 four trace combinations silence only the new playback diagnostics");
}
inline void EndUnderLock(){
    rv::canPresent=[](Id,Id,const rv::LocalBody&,Id){return true;};
    gr::capture=[](Id,bool,Id slot,Id,unsigned gen,gr::Cast& cast){
        cast={{gr::standingMove,34,43,44,gr::standingClips,2},slot,83,gen,93};return true;
    };
    const auto sign=[](rv::Bytes){return std::array<std::uint8_t,32>{};};
    for(bool host:{false,true}){
        gr::enabled=false;gr::peerScope=0;
        r249_revive_transport_tests::Pair<decltype(sign)> pair(sign);
        pair.guest.room.generation=pair.host.room.generation;pair.Ready();
        auto& seat=host?pair.host:pair.guest;
        gr::peerScope=seat.room.generation;gr::enabled=true;
        const auto binding=seat.See(pair.at).binding;
        pair.Knock(seat);
        auto& lane=h::lanes[h::Bite];
        lane.Drain([](const h::Event&){return true;});
        unsigned visible{},checks{};
        const auto scan=[&]{lane.Drain([&](const h::Event& e){
            if(std::string_view(e.name)=="presentation"&&e.data[9]==Id(gr::Event::End))++visible;
            return true;
        });};
        seat.channel.CoverNativeDeath(seat.Time(pair.at+451),binding,[&]{
            ++checks;scan();
            Expect(!visible&&h::pending.Get(),"bite end visible during decision");
            return false;
        });
        scan();Expect(checks==1&&visible==1,"missing or repeated bite end");
    }
    std::puts("PASS r739 both patient seats defer the bite end until the revive decision unlocks");
}
// A dedicated process keeps the channel fixtures independent of other suites.
inline void Decisions(){RescueDecision();Switches();EndUnderLock();}
}
