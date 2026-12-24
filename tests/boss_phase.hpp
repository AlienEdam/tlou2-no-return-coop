// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/boss_phase.hpp"
#include <set>
#include <sstream>

namespace boss_phase_tests {
namespace bp=standalone::boss_phase;
using bp::Id;
using bp::Sid;
using bp::Step;
inline Id Bits(float x){return std::bit_cast<std::uint32_t>(x);}
struct Fixture {
    bp::Gate gate;
    bp::Attempt key{11,12,6,9,bp::Split.room};
    bp::Bodies bodies{{1,16786},{2,20350},0,1};
    unsigned factor{2};
    Id now{1},departed{};
    unsigned Event(Step step,std::initializer_list<Id> args={}){
        return gate.Event(key,bodies,factor,step,{args.begin(),args.size()},++now,departed);
    }
    void Main(bool verify=true){
        const Id scaled=1040*factor;
        Check(Event(Step::Main,{4,1040,1040})==factor,"difficulty health is multiplied once");
        if(verify)Event(Step::MainRead,{scaled,scaled,Bits(float(scaled)),Bits(float(scaled))});
    }
    void Carried(bool verify=true,unsigned base=700){
        const Id scaled=base*factor;
        Check(Event(Step::Carried,{4,Bits(float(base)),Bits(float(base))})==(factor==1?0:factor),"only scale a live carried body above stock");
        if(verify&&factor>1)Event(Step::CarriedRead,{scaled,scaled,Bits(float(scaled)),Bits(float(scaled))});
    }
    void Listen(){Event(Step::Listener,{Sid("wait-enable")});}
    void Release(){Event(Step::Released,{Sid("setup-split")});}
    void Setup(){Main();Carried();Listen();Release();}
    void Leave(){
        departed=key.ticket;key={0,0,0,departed+1,key.room};factor=1;
    }
    unsigned Compare(float main,float other,Id state,Id listener,float maximum=0,float second=0){
        const std::initializer_list<Id> args{Bits(main),Bits(other),state,listener};
        const auto result=Event(Step::Poll,args);
        if(result!=bp::ReadHealth)return result;
        const bool read=key.room==bp::Split.room?
            Event(Step::LiveHealth,{Bits(maximum),Bits(main),Bits(second),Bits(other)})!=0:
            Event(Step::LiveHealth,{Bits(maximum),Bits(main)})!=0;
        return read?Event(Step::Compare,args):0;
    }
    unsigned Poll(float main,float other,Id listener=Sid("wait-enable")){
        return Compare(main,other,Sid("setup-split"),listener);
    }
    bool Split(float main,float other,bool alive=true){
        if(!alive)return false;
        const auto f=Poll(main,other);
        return f&&main+other<1100.f*f&&Event(Step::Claim);
    }
};
inline void Matrix(){
    unsigned raw{},checks{},ready{},suppressed{},positive{};
    for(unsigned f=1;f<=8;++f)for(int main:{960*int(f),1040*int(f),2080,700*int(f),0}){
        std::set<int> values{0,1,119,120,700,700*int(f)};
        for(int d:{-1,0,1})values.insert((std::max)(0,1100*int(f)-main+d));
        for(int carried:values)for(bool alive:{true,false}){
            if(alive&&main<=0)continue;
            ++raw;
            const bool stock=alive&&main+carried<1100*int(f);
            for(unsigned mask=0;mask<32;++mask){
                const bool same=mask&1,m=mask&2,c=mask&4,listener=mask&8,released=mask&16;
                const bool eligible=bp::Ready(same,m,c,listener,released);
                Check(eligible==(mask==31),"all five proofs are required");
                ++checks;ready+=eligible;positive+=eligible&&stock;suppressed+=!eligible&&stock;
                Fixture x;x.factor=f;
                // The fixed 2080 input at factors 6-8 puts the synthetic
                // near-threshold passenger above the usual 700 * factor.
                x.Main(m);x.Carried(c,1100);
                if(listener)x.Listen();
                if(released)x.Release();
                if(!same)++x.bodies.main.generation;
                const bool actual=x.Split(float(main),float(carried),alive);
                // At one the model is still counted, while the shipped path
                // must leave the stock comparison untouched for every mask.
                if(actual!=(stock&&(f==1||eligible))){
                    std::cerr<<"phase case "<<f<<' '<<main<<' '<<carried<<' '<<mask<<' '<<x.gate.Current().reason<<'\n';
                    Check(false,"readiness matrix, strict comparison and stock bypass");
                }
            }
        }
    }
    Check(raw==623&&checks==19936&&ready==623&&positive==168&&suppressed==5208,"archived readiness distribution");
    std::puts("PASS r806 boss phase 19936 readiness cases, 623 comparisons, 168 ready splits, 5208 modeled suppressions and stock 1x");
}
inline void Lifetimes(){
    unsigned timelines{};
    for(bool guest:{false,true})for(unsigned f:{1u,2u,8u})for(unsigned change=0;change<4;++change){
        Fixture x;x.factor=f;
        if(guest)x.bodies={{3,9234},{4,12484},0,1};
        x.Main();x.Carried();x.Listen();
        if(change==1){++x.key.ticket;x.gate.Reset();}
        if(change==2)++x.bodies.carried.generation;
        if(change==3)x.key.host+=10;
        x.Release();
        if(change){
            Check(!x.Poll(1040.f*f,59.f*f)||(f==1),"new life cannot use prior work");
            x.Setup();
        }
        unsigned count{};
        for(unsigned d:{0u,640*f,640*f+1,640*f+2}){
            // A stock state change retires the update track even at 1x.
            if(!count||f!=1)count+=x.Split(float(1040*f-d),700.f*f);
            Check(count==(d>640*f?1u:0u),"retry, replacement and new session trigger once");
        }
        ++timelines;
    }
    Check(timelines==24,"both seats and four reset cases");
    for(unsigned f=2;f<=8;++f){
        Fixture x;x.factor=f;x.Setup();
        Check(x.Poll(1040.f*f,0)==f,"eligible reading");
        ++x.bodies.main.generation;
        Check(!x.Event(Step::Claim)&&!x.Split(1040.f*f,0),"replacement between comparison and dispatch");
        x.Setup();x.factor=1;
        Check(!x.Split(1040.f*f,60.f*f)&&x.Split(1040.f*f,60.f*f-1),"a lost agreement cannot change a latched factor");
        x.gate.Reset();
        Check(x.gate.Latest().claimed==1&&!x.gate.Current().key,"reset retains diagnostics only");
    }
    Fixture changed;changed.Setup();
    Check(changed.Poll(2080,119)==2,"scaled comparison ready before a session switch");
    ++changed.key.guest;changed.factor=1;
    Check(!changed.Event(Step::Claim),"a later stock session cannot dispatch a scaled comparison");
    Fixture retained;retained.Setup();++retained.bodies.main.generation;
    retained.Main();
    Check(!retained.Event(Step::Carried,{4,Bits(1400),Bits(119)})&&!retained.Poll(2080,119),
          "a retained passenger is neither scaled twice nor ready before its new opening");
    retained.Listen();retained.Release();
    Check(retained.Split(2080,119),"a fresh reading of the same scaled passenger permits the replacement opening");
    std::puts("PASS r806 boss phase 24 two-seat lifetimes, both generation changes, retry, new session and lease loss");
}
inline void Observations(){
    for(bool guest:{false,true}){
        Fixture x;if(guest)x.bodies={{3,9234},{4,12484},0,1};
        Check(!x.Split(2080,0),"opening frame cannot use missing carried HP");
        x.Main(false);x.Carried(false);x.Listen();x.Release();
        x.Event(Step::MainRead,{2080,2080,Bits(1040),Bits(2080)});
        x.Event(Step::CarriedRead,{1400,1400,Bits(1400),Bits(700)});
        Check(!x.Split(2080,119),"unconfirmed scaled values fail closed");
        x.Event(Step::MainRead,{2080,2080,Bits(2080),Bits(2080)});
        x.Event(Step::CarriedRead,{1400,1400,Bits(1400),Bits(1400)});
        Check(!x.Event(Step::Main,{4,1040,1040})&&!x.Event(Step::Carried,{4,Bits(1400),Bits(119)}),"repeated setup cannot heal or multiply again");
        Check(!x.Poll(2080,119,Sid("complete"))&&!x.Poll(2080,-1)&&!x.Poll(2080,NAN),"bad listener and invalid input");
        const auto saved=x.bodies.carried;x.bodies.carried={};
        Check(!x.Split(2080,0),"disappearing body is not zero health");x.bodies.carried=saved;
        Check(!x.Split(2080,120)&&x.Split(2080,119),"play2 later main 2080, modeled carried 119 versus 120");
        x.Event(Step::Received);x.Event(Step::Sent);x.bodies.mode=4;
        x.Event(Step::Protected,{Bits(2080),Bits(119),Sid("setup-split"),Sid("wait-enable")});
        x.Event(Step::Entered,{Bits(2080),Bits(119),Sid("wait-for-split"),Sid("check-split")});
        x.bodies.mode=1;x.Event(Step::Restored,{Bits(2080),Bits(0),Sid("wait-for-split"),Sid("complete")});
        const auto& r=x.gate.Current();const auto& e=r.events[0];
        Check(e.before.mode==0&&e.after.mode==4&&e.entered.state==Sid("wait-for-split")&&e.restored.mode==1&&
              e.sent&&e.received&&r.firstBlocked.main==2080&&r.factor==2,"retain before, delivery, entered state and readback");
        std::ostringstream out;bp::Write(out,r);
        Check(out.str().find("\"mode\":4")!=std::string::npos&&out.str().find("\"mainHp\":2080")!=std::string::npos,"phase status");
    }
    std::puts("PASS r806 play2 body generations, 2080 HP, strict 119/120 edge, stale inputs, delivery and mode readbacks");
}
inline void Garage(){
    for(unsigned f=1;f<=8;++f){
        Fixture x;x.factor=f;x.bodies.carried={};x.key.room=bp::Garage.room;
        const Id max=1450*f;const float two=float(max)*.667f,three=float(max)*.334f;
        auto cmp=[&](float hp,float threshold,unsigned n){
            return x.Event(Step::Compare,{Bits(hp),Bits(threshold),n==1?Sid("phase-one"):Sid("phase-two"),n});
        };
        Check(x.Event(Step::Total,{4,1450,1450})==f&&x.Event(Step::Main,{4,max,max})==1,"garage scales total once");
        x.Event(Step::MainRead,{max,max,Bits(float(max)),Bits(float(max))});
        Check(bool(cmp(two,two,1))==(f==1),"no early garage clamp");
        x.Event(Step::Thresholds,{Bits(two),Bits(three)});
        Check(bool(cmp(two,two,1))==(f==1),"wait for control release");
        x.Event(Step::Released,{Sid("phase-one")});
        if(f>1)Check(!cmp(three,three,2)&&!cmp(two,two-1,1),"no skipped phase or stale threshold");
        for(unsigned n:{1u,2u}){
            const auto threshold=n==1?two:three;
            Check(cmp(threshold,threshold,n)==f&&x.Event(Step::Claim)==1,"inclusive threshold can dispatch");
            if(f>1)Check(!cmp(threshold,threshold,n),"one clamp per phase");
        }
    }
    std::puts("PASS r806 Courthouse opening, two scaled thresholds, phase order and one clamp per phase at factors 1-8");
}
inline void MissedReadings(){
    for(bool guest:{false,true})for(unsigned f:{2u,8u}){
        for(unsigned lost=0;lost<5;++lost){
            Fixture x;x.factor=f;
            if(guest)x.bodies={{3,9234},{4,12484},0,1};
            const auto lives=x.bodies;
            const float m=1040.f*f,c=700.f*f;
            x.Main(false);
            if(lost==0)x.bodies.main={};
            x.Event(Step::MainRead,{1040*f,1040*f,Bits(lost==1?0.f:m),Bits(m)});
            x.bodies=lives;x.Carried(false);
            if(lost==2)x.bodies.carried={};
            x.Event(Step::CarriedRead,{700*f,700*f,Bits(c),Bits(c)});
            x.bodies=lives;
            if(lost==3)x.bodies.carried={};
            x.Listen();x.bodies=lives;
            auto poll=[&](float hp,float maxMain,float maxCarried){
                return x.Compare(hp,c,Sid("setup-split"),Sid("wait-enable"),maxMain,maxCarried);
            };
            Check(!poll(400.f*f-1,0,0),"pending health cannot open early");
            if(lost==4)x.bodies.main={};
            x.Release();x.bodies=lives;
            if(lost<=2){
                for(unsigned i=0;i<64;++i)Check(!poll(400.f*f-1,m-1,c-1),"no timeout on a wrong maximum");
                Check(!x.gate.Current().claimed,"a rejected poll cannot dispatch");
            }
            Check(poll(m,m,c)==f,"the repeating action repairs a single missing observation");
            Check(!x.Split(400.f*f,c),"equality still waits");
            unsigned splits{};
            for(unsigned i=0;i<64;++i)splits+=x.Split(400.f*f-1,c);
            Check(splits==1&&x.gate.Current().claimed==1,"one split in 64 checks after a missed read");
            Check(x.gate.Current().main.recovered==(lost<2)&&x.gate.Current().carried.recovered==(lost==2),
                  "only the missed health proof was recovered");
        }
        Fixture late;late.factor=f;late.Main(false);late.Carried(false);late.Listen();late.Release();
        const float m=1040.f*f,c=700.f*f;
        auto live=[&](float hp,float carried){
            return late.Compare(hp,carried,Sid("setup-split"),Sid("wait-enable"),m,c);
        };
        Check(!live(NAN,0)&&!live(m+1,c+1)&&!live(0,-1),"invalid current HP cannot prove a setter");
        Check(live(m,60.f*f-1)==f&&late.Event(Step::Claim),"damage before the first valid poll does not require healing");
        Fixture changed;changed.factor=f;changed.Main();changed.Carried(false);changed.Listen();changed.Release();
        Check(changed.Event(Step::Poll,{Bits(m),Bits(c),Sid("setup-split"),Sid("wait-enable")})==bp::ReadHealth,
              "request a fresh maximum");
        ++changed.bodies.main.generation;
        Check(!changed.Event(Step::LiveHealth,{Bits(m),Bits(m),Bits(c),Bits(c)})&&!changed.Split(m,1),
              "replacement between poll and readback cannot verify old health");
    }
    std::puts("PASS r806 missed setup readings on both seats, 64 blocked checks, strict equality and one split in 64 checks");
}
inline void Departures(){
    unsigned cases{};
    for(bool guest:{false,true})for(unsigned f:{2u,8u}){
        Fixture x;x.factor=f;
        if(guest)x.bodies={{3,9234},{4,12484},0,1};
        x.Setup();
        Check(x.Poll(1040.f*f,700.f*f)==f,"verified opening before departure");
        x.Leave();
        const auto saved=x.bodies;x.bodies.carried={};
        Check(!x.Split(1040.f*f,0),"missing body after departure");
        x.bodies=saved;
        Check(!x.Split(400.f*f,700.f*f),"local crossing still uses strict comparison");
        unsigned splits{};
        for(unsigned i=0;i<64;++i)splits+=x.Split(400.f*f-1,700.f*f);
        Check(splits==1&&x.gate.Current().factor==f&&x.gate.Current().local,"local decision survives loss exactly once");
        ++cases;
        for(bool between:{false,true}){
            Fixture g;g.factor=f;g.key.room=bp::Garage.room;g.bodies.carried={};
            if(guest)g.bodies.main={3,9234};
            const Id maximum=1450*f;
            const float m=float(maximum),two=m*.667f,three=m*.334f;
            Check(g.Event(Step::Total,{4,1450,1450})==f&&g.Event(Step::Main,{4,maximum,maximum})==1,"court setup");
            const auto life=g.bodies.main;
            g.bodies.main={};
            g.Event(Step::MainRead,{maximum,maximum,Bits(m),Bits(m)});
            g.Event(Step::Thresholds,{Bits(two),Bits(three)});g.Event(Step::Released,{Sid("phase-one")});
            g.bodies.main=life;
            auto poll=[&](float hp,float threshold,unsigned n){
                return g.Compare(hp,threshold,n==1?Sid("phase-one"):Sid("phase-two"),n,m);
            };
            Check(poll(m,two,1)==f&&g.gate.Current().main.recovered,"court live setup readback");
            if(!between)g.Leave();
            Check(!poll(three,three,2),"local court phases cannot skip the first clamp");
            Check(poll(two,two,1)==f&&g.Event(Step::Claim)&&!poll(two,two,1),"one first clamp at equality");
            if(between)g.Leave();
            Check(poll(three,three,2)==f&&g.Event(Step::Claim)&&!poll(three,three,2)&&
                  g.gate.Current().claimed==3&&g.gate.Current().local,"departure between clamps preserves phase order");
            if(!between)++cases;
        }
    }
    Check(cases==8,"two seats, two factors and two rooms");
    Fixture pending;pending.Main();pending.Carried(false);pending.Listen();pending.Release();pending.Leave();
    Check(!pending.Split(799,1400),"departure alone cannot verify a missed reading");
    Check(pending.Compare(799,1400,Sid("setup-split"),Sid("wait-enable"),2080,1400)==2&&
          pending.Event(Step::Claim)&&!pending.Split(799,1400),"same-life recovery after departure still splits once");
    Fixture gap;gap.Setup();gap.Leave();gap.departed=0;
    Check(!gap.Split(799,1400),"an unbound key alone is not a confirmed departure");
    Fixture later;later.Setup();later.Leave();++later.departed;
    Check(!later.Split(799,1400),"a later attempt cannot reuse the old ticket");
    for(unsigned change=0;change<4;++change){
        Fixture a;a.Setup();a.Leave();
        Check(a.Poll(799,1400)==2,"local dispatch ready");
        if(change==0)++a.bodies.main.generation;
        if(change==1)++a.bodies.carried.generation;
        if(change==2||change==3){a.key={11,change==2?12u:23u,7,11,bp::Split.room};a.departed=0;a.factor=8;}
        Check(!a.Event(Step::Claim)&&!a.Split(799,1400)&&!a.gate.Current().claimed&&
              !a.gate.Current().factor,"no local decision or factor transfers to a replacement or a new pairing");
        if(change>=2){a.Setup();Check(a.Split(8320,479),"fresh setup can choose a new factor");}
    }
    Fixture retained;retained.Setup();++retained.bodies.main.generation;
    const auto passenger=retained.bodies.carried;retained.bodies.carried={};retained.Main();
    retained.bodies.carried=passenger;
    Check(!retained.Event(Step::Carried,{4,Bits(1400),Bits(119)})&&!retained.Split(2080,119),
          "a briefly unseen surviving passenger is not multiplied or released twice");
    std::puts("PASS r806 eight departures, four between clamps, local life checks, new attempts and replacement isolation");
}
inline void GarageDeparture(){
    unsigned cases{};
    for(bool guest:{false,true})for(unsigned f:{2u,8u}){
        Fixture start;start.key.room=bp::Garage.room;start.factor=f;
        start.bodies={{guest?3u:1u,guest?9234u:16786u},{}};
        const auto life=start.bodies.main;
        const Id total=1450*f;
        const float m=float(total),two=m*.667f,three=m*.334f;
        const auto read=[&](Fixture& x){x.Event(Step::MainRead,{total,total,Bits(m),Bits(m)});};
        const auto open=[&](Fixture& x){
            x.Event(Step::Thresholds,{Bits(two),Bits(three)});
            x.Event(Step::Released,{Sid("phase-one")});
        };
        // Leaving before A15 has no scaled total to carry forward.
        auto solo=start;solo.Leave();
        Check(solo.Event(Step::Total,{4,1450,1450})==1&&solo.Event(Step::Main,{4,1450,1450})==1,
              "stock setup when the peer left before the calculation");
        Check(start.Event(Step::Total,{4,1450,1450})==f,"capture the opening factor at A15");
        auto mismatch=start;mismatch.Leave();
        Check(!mismatch.Event(Step::Main,{4,1450,1450})&&!mismatch.Event(Step::Main,{4,total,1450})&&
              mismatch.Event(Step::Main,{4,total,total})==1,"only the captured total can be written");
        for(unsigned cut=0;cut<5;++cut)for(unsigned miss=0;miss<3;++miss){
            auto x=start;
            if(cut==0)x.Leave();
            if(miss==1)x.bodies.main={};
            Check(x.Event(Step::Main,{4,total,total})==1,"departure cannot cancel the matching A16 write");
            x.bodies.main=life;
            if(cut==1)x.Leave();
            if(miss==2)x.bodies.main={};
            read(x);x.bodies.main=life;
            if(cut==2)x.Leave();
            open(x);
            if(cut==3)x.Leave();
            auto first=[&](float maximum){return x.Compare(two,two,Sid("phase-one"),1,maximum);};
            auto second=[&]{return x.Compare(three,three,Sid("phase-two"),2,m);};
            if(miss==2){
                for(unsigned i=0;i<64;++i)Check(!first(1450),"unscaled maximum cannot prove the write");
            }
            Check(!second()&&first(m)==f&&x.Event(Step::Claim)==1,"first clamp after verified setup only");
            if(cut==4)x.Leave();
            Check(!first(m)&&!x.Event(Step::Main,{4,total,total}),"no duplicate clamp or health restoration");
            Check(second()==f&&x.Event(Step::Claim)==1&&!second(),"second clamp exactly once");
            const auto& r=x.gate.Current();
            Check(r.key==start.key&&r.factor==f&&r.local&&r.main.life==life&&r.main.maximum==total&&
                  r.main.verified&&r.main.recovered==(miss==2)&&r.claimed==3&&
                  r.events[0].before.tick<r.events[1].before.tick,"one opening, same body and two ordered clamps");
            ++cases;
        }
        for(unsigned change=0;change<4;++change){
            auto x=start;
            if(change==0)++x.bodies.main.generation;
            if(change==1){x.Leave();++x.bodies.main.slot;}
            if(change==2){++x.key.guest;++x.key.ticket;}
            if(change==3)++x.key.start;
            Check(!x.Event(Step::Main,{4,total,total}),"stale A16 cannot spend a different opening's total");
            read(x);open(x);
            Check(!x.Compare(two,two,Sid("phase-one"),1,m)&&!x.Event(Step::Claim),"old readback cannot authorize a clamp");
            x.factor=change==1?1u:3u;
            const Id fresh=1450*x.factor;
            Check(x.Event(Step::Total,{4,1450,1450})==x.factor&&x.Event(Step::Main,{4,fresh,fresh})==1,
                  "replacement or new pairing takes a fresh total");
            x.Event(Step::MainRead,{fresh,fresh,Bits(float(fresh)),Bits(float(fresh))});
            Check(x.gate.Current().main.verified&&x.gate.Current().factor==x.factor,"new opening verifies independently");
        }
    }
    Check(cases==60,"both seats, both factors, five departure points and two missed lookups");
    std::puts("PASS r806 60 Courthouse departures with one setup write, matching readback and both ordered clamps");
}
inline void Run(){Matrix();Lifetimes();Observations();Garage();MissedReadings();Departures();GarageDeparture();}
}
