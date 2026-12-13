#pragma once
#include "host_motion_timing.hpp"
#include "infected_pose_recovery.hpp"
#include "status_frame_service.hpp"

namespace infected_locomotion_tests {
namespace ht=standalone::host_timing;
namespace hm=standalone::host_motion;
using host_timing_tests::Check;
using host_timing_tests::Source;
namespace recovery=standalone::infected_pose_recovery;
void CheckRecoveryTail();
inline void RecoveryControls(){
    CheckRecoveryTail();
    const recovery::Scope life{1,2,3,4};
    const auto seed=recovery::Select({},life,1,100000,1000000);
    const auto held=recovery::Select(seed,life,2,116000,1000000);
    Check(held.saved && held.shown==seed.shown,"save the repeated authenticated pose");
    auto resumed=recovery::Select(held,life,3,132000,1100000);
    Check(resumed.saved && resumed.shown==1020800 && recovery::Weight(held,resumed)>.207f &&
          recovery::Weight(held,resumed)<.209f,"blend the first resumed draw using elapsed guest time");
    for(unsigned n=4;n<32;++n)
        resumed=recovery::Select(resumed,life,n,132000+16000ull*(n-3),1100000+16000ll*(n-3));
    Check(!resumed.saved && resumed.shown==resumed.source,"finish recovery at normal running cadence");
    Check(!recovery::Select(held,{1,2,3,5},3,132000,1100000).saved &&
          !recovery::Select(held,{1,2,4,4},3,132000,1100000).saved &&
          !recovery::Select(held,{1,3,3,4},3,132000,1100000).saved &&
          !recovery::Select(held,{2,2,3,4},3,132000,1100000).saved,"ownership, timeline, revision and stream fence");
    Check(!recovery::Select(held,life,4,132000,1100000).saved &&
          !recovery::Select(held,life,3,300000,1100000).saved &&
          !recovery::Select(held,life,3,132000,1300000).saved &&
          !recovery::Select(held,life,3,132000,990000).saved,"missed frame, outage, restart and rewind reseed");
    Check(!recovery::Select(seed,life,2,116000,1100000).saved,"a jump without a known held pose stays direct");
    std::puts("PASS ordinary infected recover from a measured pose hold on the guest draw clock");
}
inline void ReplayPose(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);
    recovery::Sample last{};
    recovery::Id life{},frame{},us{};recovery::Stamp time{};
    while(in>>life>>frame>>us>>time){
        last=recovery::Select(last,{life,1,1,1},frame,us,time);
        out<<last.shown<<'\n';
    }
    Check(in.eof()&&out.good(),"complete ordinary pose recovery tape");
}
// Feed the latest sampled host pose through a status pause. Events are ordered
// microseconds: capture, status checkpoint, or ordinary network service.
inline void ReplayStatusService(const char* input,const char* output){
    std::ifstream in(input);
    std::ofstream out(output);
    Check(in.good()&&out.good(),"open cadence replay files");
    std::uint64_t now{},capture{},lastOld{},lastNew{};
    standalone::status_writer::FrameService service(0);
    char kind{};
    while(in>>now>>kind){
        if(kind=='C'){capture=now;continue;}
        Check(kind=='N'||kind=='S',"recognized service event");
        const bool normal=kind=='N';
        if(normal)lastOld=capture;
        if(normal||service.Due(now)){
            lastNew=capture;
            service.Served(now);
        }
        out<<now<<' '<<lastOld<<' '<<lastNew<<'\n';
    }
    Check(in.eof()&&out.good(),"complete cadence replay");
}
inline void GapControls(){
    using standalone::infected_locomotion::Stream;
    const unsigned origin=0xffff0000u;
    Stream s;
    auto seed=[&](float step){
        s.Clear();
        for(unsigned n=0;n<5;++n)
            s.Push(Source(n+1,1000000+20000*n,origin+20000*n,n*step));
    };
    seed(.1f);
    auto at=[&](hm::Time t){return s.Draw(t,t);};
    const auto last=at(1230000);
    const auto part=at(1250000);
    Check(part.phase==hm::Phase::Extrapolated && part.capture-last.capture==18000 &&
          std::abs(part.pose.position[0]-.49f)<.0001f,"root and wrapped clock ease together");
    const auto cap=at(1330000);
    Check(cap.phase==hm::Phase::Held && cap.capture-last.capture==50000 &&
          std::abs(cap.pose.position[0]-.65f)<.0001f && at(1360000).pose==cap.pose,
          "capped extension holds its last pose, clock and heading");
    s.Push(Source(6,1360000,origin+160000,.45f));
    const auto returning=at(1360000);
    Check(returning.pose==cap.pose && returning.capture==cap.capture && !s.Projected(),
          "return starts at the visible capped root and clock");
    const auto early=at(1362000);
    Check(static_cast<std::int32_t>(early.capture-returning.capture)>0,
          "a shallow returning bracket continues advancing its clock");
    const auto corrected=at(1460000);
    Check(std::abs(corrected.pose.position[0]-(.45f+.25f*std::exp(-1.f)))<.0001f &&
          static_cast<std::int32_t>(corrected.capture-returning.capture)>0,
          "return error decays at the Twelve Weeks time constant");
    seed(.5f);
    Check(std::abs(at(1330000).pose.position[0]-2.5f)<.0001f,"speed and distance limits");
    s.Push(Source(6,1400000,origin+100000,1.9f));
    at(1500000);
    Check(at(1640000).phase==hm::Phase::Held && !s.Projected(),"reversal blocks a new continuation");
    seed(.1f);
    auto turn=Source(6,1100000,origin+100000,.5f);
    turn.pose.rotation={0,1,0,0};s.Push(turn);
    Check(at(1350000).pose==turn.pose && !s.Projected(),"changed heading holds the host pose");
    seed(0.f);
    Check(!at(1350000).pose.position[0] && !s.Projected(),"stationary track holds");
    s.Clear();
    Check(!at(1350001).Ready() && !s.Projected(),"ownership reset revokes a prediction");
    std::puts("PASS ordinary infected bounded root and clip clock continuation and correction");
}
inline void Controls(){
    standalone::status_writer::FrameService service(100000);
    Check(!service.Due(114999)&&service.Due(115000),"status yields at the ordinary network interval");
    service.Served(116000);
    Check(!service.Due(130999)&&service.Due(131000),"service interval follows the actual transport pass");
    RecoveryControls();
    GapControls();
    standalone::infected_locomotion::Stream jitter;
    const auto sample=[&](unsigned seq,hm::Time at,unsigned capture){
        jitter.Push(Source(seq,at,capture,static_cast<float>(seq)));
    };
    sample(1,1000000,10000);
    sample(2,1180000,30000);
    Check(jitter.Draw(1280000,1280000).capture==30000,"one burst keeps the normal margin");
    sample(3,1310000,50000);
    auto buffered=jitter.Draw(1420000,1420000);
    Check(buffered.phase==hm::Phase::Interpolated && buffered.capture>30000 && buffered.capture<50000,
          "a second transit spike keeps a bracketing root beyond the base delay");
    sample(4,1310000,250001);
    auto coalesced=jitter.Draw(1459999,1459999);
    Check(coalesced.capture>249990 && coalesced.capture<250001,
          "a same-burst discontinuity coalesces at the pending deadline");
    Check(jitter.Draw(1460000,1460000).capture==250001,"adaptive margin ends within 150 ms");
    jitter.Clear();
    sample(1,2000000,10000);
    sample(2,2130000,30000);
    Check(jitter.Draw(2230000,2230000).capture==30000,"new ownership starts with the normal margin");
    ht::Playback track;
    hm::History history;
    const unsigned stamp=0xffff0000u;
    const auto put=[&](unsigned seq,hm::Time at,unsigned capture,float x){
        auto s=Source(seq,at,capture,x);
        if(history.Push(s)&&track.locomotion.Active())track.locomotion.Push(s);
    };
    const auto draw=[&](unsigned frame,hm::Time now){return track.SelectLocomotion(history,frame,now,now);};
    put(1,1000000,stamp,0);Check(draw(1,1000000).Ready(),"seed ordinary host root");
    put(2,1040000,stamp+40000,4);
    auto c=draw(2,1090000);
    Check(c.phase==hm::Phase::Interpolated&&c.capture==stamp+20000&&c.pose.position[0]==2,
          "second pose starts a blend on arrival instead of holding through startup");
    put(3,1100000,stamp+80000,8);
    c=draw(3,1160000);
    Check(c.capture==stamp+60000&&c.pose.position[0]==6,
          "steady root and wrapped animation clock share the fixed 100 ms margin");
    put(1,1170000,stamp,77);
    Check(draw(4,1240000).pose.position[0]==8,"an older sequence cannot displace the host endpoint");
    c=draw(5,1300000);
    Check(c.phase==hm::Phase::Held&&c.pose.position[0]==8,"expired input holds the verified endpoint");
    put(4,1310000,stamp+310000,9);
    Check(draw(6,1310000).pose.position[0]==8,"late resumption starts at the held endpoint");
    c=draw(7,1360000);Check(c.pose.position[0]==8.5f,"recovery blends across the available pair");
    Check(!track.Confirm(history,c,7,stamp),"old animation endpoint cannot rewind ordinary root playback");
    track.OwnerTookOver(true);
    Check(!track.locomotion.Active()&&!draw(8,1600000).Ready(),"protected ownership revokes the track and stale data cannot rearm it");
    track.Reset();Check(!track.locomotion.Active(),"life reset discards every knot");
    std::puts("PASS ordinary infected share a buffered host pose and hold through a receipt gap");
}
inline void Replay(const char* input,const char* output,const char* arrivals=nullptr){
    std::ofstream ledger;
    if(arrivals){ledger.open(arrivals);Check(ledger.good(),"open arrival ledger");ledger<<std::setprecision(10);}
    hm::Time recorded{},drawIndex{},segment{};
    std::ifstream in(input);std::ofstream out(output);out<<std::setprecision(10);
    standalone::infected_locomotion::Stream stream;char op{};
    while(in>>op){
        if(op=='R'){stream.Clear();recorded=0;++segment;continue;}
        hm::Time now{};in>>now;
        if(op=='P'||op=='S'){
            hm::Source s{};s.received=now;in>>s.sequence>>s.captured>>s.age;
            for(auto& x:s.pose.position)in>>x;
            if(op=='S')for(auto& q:s.pose.rotation)in>>q;
            if(arrivals && stream.Projected()){
                // An arrival probes a copy. Only real render callbacks advance the replay.
                auto probe=stream;
                const auto c=probe.Draw(now,now);
                if(probe.Projected() && c.upper.sequence!=recorded && s.sequence>c.upper.sequence &&
                   static_cast<std::int32_t>(s.captured-c.upper.captured)>0){
                    recorded=c.upper.sequence;
                    ledger<<segment<<' '<<drawIndex<<' '<<now<<' '<<c.upper.sequence<<' '<<s.sequence;
                    for(float x:c.upper.pose.position)ledger<<' '<<x;
                    for(float x:c.pose.position)ledger<<' '<<x;
                    for(float x:s.pose.position)ledger<<' '<<x;
                    ledger<<'\n';
                }
            }
            stream.Push(s);
        }else if(op=='D'){
            ++drawIndex;const auto c=stream.Draw(now,now);
            out<<int(c.Ready())<<' '<<c.capture<<' '<<hm::PhaseNames[static_cast<unsigned>(c.phase)];
            for(auto x:c.pose.position)out<<' '<<x;
            out<<'\n';
        }else throw std::runtime_error("invalid locomotion replay operation");
        Check(bool(in),"incomplete locomotion input");
    }
    Check(in.eof()&&out.good(),"complete locomotion replay");
}
}

