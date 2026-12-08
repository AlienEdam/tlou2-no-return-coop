#pragma once
#include "../src/grapple_rescue_input.hpp"

namespace grapple_rescue_press_tests {
namespace g=standalone::grapple_rescue;
using g::Id;
using g::Step;

struct Geometry {
    std::array<float,3> infectedOffset;
    std::array<float,4> helperRotation;
    g::Reach Measure() const{
        g::Pose helper{},infected{};
        helper.rotation=helperRotation;
        std::copy(infectedOffset.begin(),infectedOffset.end(),infected.position.begin());
        return g::MeasureReach(helper,infected);
    }
};
struct Tap {
    unsigned frame,releaseFrame,elapsedMs,oldMask;
    Geometry bodies;
};
// PC1's complete wall-grab input journal. Offsets are from the displayed helper to the infected.
inline constexpr Tap taps[]{
    {22515,22516,0,1, {{-1.358f,-0.001f,-0.973f}, {0,0.99464f,0,-0.103394f}}},
    {22527,22528,166,2, {{-0.846f,-0.001f,-0.812f}, {0,0.971521f,0,-0.236955f}}},
    {22538,22539,317,2, {{-0.577f,-0.001f,-0.649f}, {0,0.898017f,0,-0.43996f}}},
    {22548,22549,458,2, {{-0.552f,-0.001f,-0.671f}, {0,0.898017f,0,-0.43996f}}},
    {22558,22559,609,2, {{-0.543f,-0.001f,-0.707f}, {0,0.898017f,0,-0.43996f}}},
    {22567,22568,752,2, {{-0.563f,-0.001f,-0.750f}, {0,0.913152f,0,-0.407619f}}},
    {22578,22579,912,2, {{-0.520f,-0.001f,-0.745f}, {0,0.957275f,0,-0.289179f}}},
    {22589,22590,1065,2, {{-0.535f,-0.001f,-0.716f}, {0,0.939385f,0,-0.342865f}}},
    {22601,22602,1236,2, {{-0.551f,-0.001f,-0.699f}, {0,0.939385f,0,-0.342865f}}},
    {22613,22614,1413,2, {{-0.520f,-0.001f,-0.792f}, {0,0.93579f,0,-0.352558f}}},
    {22623,22624,1568,2, {{-0.451f,-0.001f,-0.805f}, {0,0.946567f,0,-0.322506f}}},
    {22634,22635,1724,2, {{-0.465f,-0.001f,-0.860f}, {0,0.946567f,0,-0.322506f}}},
    {22645,22646,1884,2, {{-0.504f,-0.001f,-1.028f}, {0,0.946575f,0,-0.322484f}}},
    {22656,22657,2046,2, {{-0.482f,-0.001f,-1.020f}, {0,0.94884f,0,-0.315757f}}},
    {22668,22669,2218,2, {{-0.365f,-0.001f,-0.936f}, {6.14495e-22f,0.91495f,2.61454e-22f,-0.403567f}}},
    {22680,22681,2381,2, {{-0.572f,-0.001f,-1.024f}, {6.65434e-22f,0.99747f,-5.62149e-23f,0.0710813f}}},
};
inline Id replayFrame{};
// Independent host body locators on the first two ordinary player wires in this episode.
struct OwnerSample {unsigned frame;Id tick;Geometry bodies;};
inline constexpr OwnerSample hostSamples[]{
    {24240,376630687,{{-1.393189f,-.000274f,-1.0289f},{0,.995453119f,0,-.0952531397f}}},
    {24255,376630953,{{-1.08255f,-.000274f,-.767853f},{0,.93335247f,0,-.358961195f}}}
};
inline Id ReadFrame(){return replayFrame;}
inline bool LastPass(Id press,const char* reason){
    const auto json=g::journal.Json();
    const auto at=json.rfind("{\"event\":\"ordinary queue pass-through\"");
    if(at==std::string::npos)return false;
    const auto row=json.substr(at,json.find('}',at)-at);
    return row.find("\"frame\":"+std::to_string(replayFrame)+",")!=std::string::npos&&
        row.find("\"press\":"+std::to_string(press)+",")!=std::string::npos&&
        row.find(std::string("\"reason\":\"")+reason+"\"")!=std::string::npos;
}
inline g::Message ReceiveRequest(const g::Grab& grab,Id scope,Id pressedAt,Id receivedAt,bool decisions=false){
    const nr_enemy::Link helper{.hostBoot=11,.joinBoot=22,.run=3,.encounter=4,
                                .at=pressedAt,.connected=true,.host=!grab.victimHost,.enabled=true};
    auto victim=helper;
    victim.host=grab.victimHost;victim.at=receivedAt;
    nr_enemy::Signer signer{ej::Digest{}};
    const auto sign=[&](g::Bytes b){return signer.Mac(b);};
    const auto verify=[&](g::Bytes b,g::Bytes tag){const auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    g::Channel received;
    g::channel.SendFrames(helper,scope,pressedAt+1,sign,[&](g::Bytes packet){
        Check(received.Receive(packet,victim,scope,receivedAt,verify,decisions,decisions),"grab owner verifies the queued physical request");
    });
    const auto request=received.Latest(scope,1);
    Check(request.step==Step::Request&&request.id==g::choice.current&&request.id.grab==grab,
          "physical queue published the press to the opposing grab owner");
    return request;
}
template<class Tick,class StockFit> void Replay(Id scope,const g::Cast& cast,Tick tick,unsigned& ordinary,bool& queueOnPoll,StockFit stockFit){
    const auto previousFrameClock=standalone::ordinary_transition::frameClock.exchange(&ReadFrame);
    const auto previousSerial=g::nextPress;
    for(bool victimHost:{true,false})for(auto variant:{g::Variant::Wall,g::Variant::Open}){
        g::ResetInput(scope);g::inputEnabled=true;g::nextPress=0;ordinary=0;
        for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
        const g::Grab grab{{8410816843716098218ull,cast.actor[2].id,cast.actor[2].id,1},1,variant,victimHost};
        const auto offer=[&](g::Reach reach,const char* refusal=nullptr){
            g::Candidate candidate{scope,GetTickCount64(),grab,cast,reach};
            candidate.helperRefusal=refusal;
            g::offered.store(std::make_shared<const g::Candidate>(candidate));
        };
        tick(false);
        g::OwnerChoice arbiter;
        for(unsigned i=0;i<std::size(taps);++i){
            const auto& tap=taps[i];replayFrame=tap.frame;
            Check(tap.releaseFrame==tap.frame+1&&(!i||tap.elapsedMs>taps[i-1].elapsedMs),"ordered mapped edges and releases");
            const auto reach=tap.bodies.Measure();
            Check((reach==g::Reach::Contact?0u:1u)==(tap.oldMask&1u),"recover recorded range bit from displayed rigs");
            // r306 only identifies the occupancy bit. Supply an occupied controller for those controls.
            standalone::victim_roots::Action action{};
            if(tap.oldMask&2u){action.instance=1;action.name=grab.Stock().sync;}
            offer(reach,g::HelperActionRefusal(cast,action));
            tick(true);
            if(i==0){
                Check(reach==g::Reach::Approach&&g::choice.deferred&&g::choice.current.press==1&&!ordinary,
                      "reserve press one before its ordinary switchblade selection");
                const auto request=ReceiveRequest(grab,scope,g::choice.since,hostSamples[0].tick);
                unsigned selections{};
                // The archive has no owner query. Supply stock fit here, and exercise refusal below.
                const auto fittingMove=[&]{++selections;return stockFit(request.id);};
                const auto decide=[&](Id now,g::Reach position){
                    return arbiter.Decide(request.id,grab,request.Fresh(now,g::PressLife),false,fittingMove,
                                          position==g::Reach::Approach);
                };
                const auto& first=hostSamples[0];const auto& next=hostSamples[1];
                Check(first.bodies.Measure()==g::Reach::Approach&&decide(first.tick,first.bodies.Measure())==Step::Request&&
                      !selections,"owner holds the original request outside stock contact");
                Check(next.bodies.Measure()==g::Reach::Contact&&decide(next.tick,next.bodies.Measure())==Step::Started&&
                      decide(next.tick+1,next.bodies.Measure())==Step::Started&&selections==1,
                      "stock selects the original press once at the next recorded host body placement");
                if(victimHost&&variant==g::Variant::Wall)
                    std::cout<<"Rescue input replay {\"press\":"<<request.id.press<<",\"helperFrame\":"<<tap.frame
                             <<",\"ownerWaitFrame\":"<<first.frame<<",\"ownerContactFrame\":"<<next.frame
                             <<",\"ownerElapsedMs\":"<<(next.tick-first.tick)<<",\"stockFitFixtureSelections\":"<<selections
                             <<",\"ordinaryCommands\":"<<ordinary<<"}\n";
                Check(g::choice.Reply(request.id,Step::Started)&&!g::choice.TakeOrdinary()&&arbiter.Release()&&
                      g::choice.Reply(request.id,Step::Released),"accepted tap leaves no ordinary command");
                g::channel.Clear(scope,1);
            }else{
                Check(ordinary==i&&LastPass(i+1,"helper melee action occupied"),
                      "every captured occupied tap passes through once with its own frame, press and named refusal");
            }
            replayFrame=tap.releaseFrame;tick(false);
        }

        // A second fresh tap during the wait cannot launch a competing ordinary swing.
        offer(g::Reach::Approach);tick(true);const auto original=g::choice.current;
        tick(false);tick(true);
        Check(g::choice.current==original&&g::choice.deferred&&ordinary==15,"later tap leaves the first reservation intact");
        const auto request=ReceiveRequest(grab,scope,g::choice.since,hostSamples[0].tick);
        g::OwnerChoice expired;unsigned queries{};
        const auto noStart=[&]{++queries;return true;};
        Check(expired.Decide(original,grab,request.Fresh(request.received+g::PressLife,g::PressLife),false,noStart,true)==Step::Ordinary&&
              !queries&&g::choice.Reply(original,Step::Ordinary),"waiting for range expires against the original publication");
        tick(false);tick(false);
        Check(ordinary==16&&!g::choice.TakeOrdinary(),"expiry restores the reserved ordinary command exactly once");

        offer(g::Reach::Contact);tick(true);const auto incompatible=g::choice.current;
        g::OwnerChoice declined;
        Check(declined.Decide(incompatible,grab,true,false,[]{return false;})==Step::Ordinary&&
              g::choice.Reply(incompatible,Step::Ordinary),"stock fit may refuse a valid input");
        tick(false);tick(false);Check(ordinary==17,"stock refusal restores exactly one ordinary command");
        for(auto reach:{g::Reach::Distant,g::Reach::Behind,g::Reach::Unmeasured}){
            offer(reach);tick(true);
            const char* reason=reach==g::Reach::Distant?"infected outside melee acquisition range":
                               reach==g::Reach::Behind?"infected outside helper facing":"helper or infected placement unavailable";
            Check(LastPass(g::mappedPress.press,reason),"named refusal for distance, facing and missing placement");
            tick(false);
        }
        Check(ordinary==20,"each rejected edge reaches the physical queue once");
        const auto splitPoll=[&](auto betweenEdgeAndQueue,const char* reason){
            offer(g::Reach::Contact);queueOnPoll=false;tick(true);
            const auto press=g::mappedPress.press;
            betweenEdgeAndQueue();queueOnPoll=true;tick(true);
            Check(LastPass(press,reason),"a changed offer between the mapped edge and the queue has a named refusal");
            tick(false);
        };
        splitPoll([]{g::offered.store({});},"grab offer ended before queue");
        splitPoll([]{
            auto changed=*g::offered.load();++changed.grab.token;
            g::offered.store(std::make_shared<const g::Candidate>(changed));
        },"grab changed before queue");
        splitPoll([]{
            auto changed=*g::offered.load();++changed.cast.actor[2].handle.generation;
            g::offered.store(std::make_shared<const g::Candidate>(changed));
        },"rescue actor binding unavailable or changed");
        splitPoll([]{g::mappedAt-=g::PressLife+1;},"melee press expired before queue");
        g::offered.store({});queueOnPoll=false;tick(true);
        offer(g::Reach::Contact);queueOnPoll=true;tick(true);
        Check(LastPass(g::nextPress,"button held before grab offer")&&ordinary==25,
              "an already-held button stays ordinary and identifies the missing fresh edge");
        tick(false);
    }
    g::ResetInput(scope);g::nextPress=previousSerial;
    standalone::ordinary_transition::frameClock.store(previousFrameClock);
    std::cout<<"PASS r308 rescue reservation on PC1 press 1, named refusals across 16 archived taps, both seats and variants\n";
}
}
