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
    Id now{1};
    unsigned Event(Step step,std::initializer_list<Id> args={}){
        return gate.Event(key,bodies,factor,step,{args.begin(),args.size()},++now);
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
    unsigned Poll(float main,float other,Id listener=Sid("wait-enable")){
        return Event(Step::Compare,{Bits(main),Bits(other),Sid("setup-split"),listener});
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
inline void Run(){Matrix();Lifetimes();Observations();Garage();}
}
