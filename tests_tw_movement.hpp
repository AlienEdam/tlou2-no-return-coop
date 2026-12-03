#pragma once
#include "src/tw_movement.hpp"
#include "tests_tw_movement_stock.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace tw_movement_fixture {
namespace tw = standalone::tw_movement;
namespace original = tw_stock_reference;

struct Counters {
    unsigned states{}, rejected{}, lists{}, draws{}, placed{}, buffered{}, rawVectors{};
    unsigned interpolatedVectors{}, clocks{}, cleared{};
};

class Differential {
    std::string name_;
    tw::Timeline subject_;
    original::NetPlayer reference_{};
    bool hasDraw_{};
    double previousDraw_{}, operationTime_{};
    uint32_t sequence_{};
    [[noreturn]] void Mismatch(const std::string& field,double expected,double got) const {
        std::ostringstream detail;
        detail << std::setprecision(15) << "Twelve Weeks differential " << name_
               << " at " << operationTime_ << " ms, seq " << sequence_ << ", " << field
               << ", reference " << expected << ", standalone " << got;
        throw std::runtime_error(detail.str());
    }
    void Equal(const char* field,bool expected,bool got) const {
        if(expected!=got)Mismatch(field,expected,got);
    }
    void Near(const std::string& field,double expected,double got,double tolerance=.00005) const {
        if(!std::isfinite(got)||!std::isfinite(expected)||std::abs(got-expected)>tolerance)
            Mismatch(field,expected,got);
    }
    template<size_t N>
    void CompareLanes(const char* field,const float (&expected)[N],const std::array<float,N>& got) const {
        for(size_t i=0;i<N;++i){
            if(!std::isfinite(got[i])||std::abs(got[i]-expected[i])>.00005)
                Mismatch(std::string(field)+"["+std::to_string(i)+"]",expected[i],got[i]);
        }
    }
public:
    Counters counts{};
    explicit Differential(const std::string& name,tw::Options options={}) : name_(name) {
        subject_.Configure(options);
        subject_.Reset();
        tw_ref_reset(options.smoothing,options.rebase,options.dequantize,options.pacedAnimation,
                     options.fixedDelayMs,options.predictionFactor,options.maxPredictionMs);
    }
    void State(uint32_t seq,double arrival,double sampleMs,bool jump=false) {
        operationTime_=arrival;sequence_=seq;
        const double s=sampleMs*.001;
        tw::Locator root{};
        root.position={float(12.+1.6*s+(jump?11.:0.)),float(-2.+.6*std::sin(s*2.4)),
                       float(-18.+1.7*std::sin(s*1.8))};
        const double ang=s*2.2;
        root.rotation={float(std::sin(ang)*.6),float(std::sin(ang)*.8),0.f,float(std::cos(ang))};
        tw::Vectors vectors{};
        for(unsigned j=0;j<5;++j){
            const unsigned k=4*j;
            double v=s*(.34+j*.39)+.16*j;
            // Unit FK quaternions alternate equivalent signs. The middle group is
            // deliberately non-unit so its four scalars must remain unnormalized.
            const double sign=(j!=2&&((seq+j)%4)<2)?-1.:1.;
            if(j==2){
                vectors[k]=float(3.4+std::cos(v));vectors[k+1]=float(2.*std::sin(v));
                vectors[k+2]=float(-3.1+.1*s);vectors[k+3]=float(2.2-.07*s);
            }else{
                vectors[k]=float(sign*.36*std::sin(v));vectors[k+1]=float(sign*.48*std::sin(v));
                vectors[k+2]=float(sign*.8*std::sin(v));vectors[k+3]=float(sign*std::cos(v));
            }
        }
        original::PlayerNetState state{};
        state.posX=root.position[0];state.posY=root.position[1];state.posZ=root.position[2];
        state.rotX=root.rotation[0];state.rotY=root.rotation[1];state.rotZ=root.rotation[2];
        state.rotW=root.rotation[3];std::copy(vectors.begin(),vectors.end(),state.animSpine);
        const bool expected=original::Receive(reference_,state,seq,arrival);
        const bool got=subject_.State(seq,root,&vectors,arrival);
        Equal("state acceptance",expected,got);
        if(expected)++counts.states;else ++counts.rejected;
    }
    void Animation(uint32_t seq,uint32_t raw,double arrival) {
        operationTime_=arrival;sequence_=seq;
        int cleared=0;
        const uint32_t expected=tw_ref_animation(seq,raw,arrival,&cleared);
        bool actualClear=false;
        const uint32_t got=subject_.Animation(seq,raw,arrival,&actualClear);
        if(expected!=got)Mismatch("receiver list timestamp",expected,got);
        Equal("clear decoded animation ring",cleared!=0,actualClear);
        ++counts.lists;if(cleared)++counts.cleared;
    }
    void Draw(double now,float oneWay) {
        operationTime_=now;
        const double delta=hasDraw_?now-previousDraw_:1000./60.;
        hasDraw_=true;previousDraw_=now;
        const auto ref=original::ApplyRemote(reference_,float(delta*.001),now,oneWay);
        tw::Display got{};
        Equal("has stock state",reference_.hasState,subject_.Draw(now,oneWay,got,delta));
        ++counts.draws;
        Equal("locator call",ref.placed,got.locatorValid);
        Equal("buffered locator",ref.buffered,got.buffered);
        if(ref.placed){
            ++counts.placed;
            CompareLanes("position",ref.pos,got.locator.position);
            CompareLanes("quaternion",ref.rot,got.locator.rotation);
        }
        if(ref.buffered){++counts.buffered;Near("owner render clock",ref.sourceMs,got.timeMs,.000005);}
        Equal("FK availability",reference_.hasState,got.vectorsValid);
        Equal("interpolated FK",ref.vectorsInterpolated,got.vectorsInterpolated);
        if(reference_.hasState){
            CompareLanes("FK",ref.vec,got.vectors);
            if(ref.vectorsInterpolated)++counts.interpolatedVectors;else ++counts.rawVectors;
        }
        Equal("native command clock availability",ref.targetValid,got.animationTargetValid);
        float commandTarget{};
        Equal("command hook clock availability",ref.targetValid,subject_.AnimationTarget(commandTarget,now));
        if(ref.targetValid){
            ++counts.clocks;Near("native command clock",ref.animTarget,got.animationTargetMs,.000005);
            Near("command hook clock",ref.animTarget,commandTarget,.000005);
        }
    }
    void CheckExpiredClock() {
        float target{};
        Equal("command hook clock after 61 ms",false,subject_.AnimationTarget(target,previousDraw_+61.));
    }
    void Require(bool value,const char* description) const {if(!value)Mismatch(description,1.,0.);}
    void Report() const {
        std::cout<<"TW movement differential "<<name_<<" draws="<<counts.draws
                 <<" placed="<<counts.placed<<" buffered="<<counts.buffered
                 <<" fkInterpolations="<<counts.interpolatedVectors<<" rawFK="<<counts.rawVectors
                 <<" animClocks="<<counts.clocks<<" accepted="<<counts.states
                 <<" rejected="<<counts.rejected<<" lists="<<counts.lists
                 <<" ringClears="<<counts.cleared<<"\n";
    }
};

struct Event {
    double at{}, sampleMs{};
    uint32_t seq{}, stamp{};
    char kind{};
    bool jump{};
};
inline void RunSynthetic(const char* name,tw::Options options,unsigned rate,float oneWay,bool disruption) {
    Differential fixture(name,options);
    constexpr unsigned n=260;
    constexpr double start=10000.,step=1000./60.;
    std::vector<Event> events;
    for(unsigned i=0;i<n;++i){
        const double sample=i*step;
        uint32_t seq=0xffffffb0u+i;
        if(disruption&&i>=207)seq=100u+i-207;
        const uint32_t coarse=static_cast<uint32_t>(std::floor(sample/15.625)*15.625);
        uint32_t stamp=0xfffffa00u+coarse;
        if(disruption&&i>=145)stamp=67000000u+coarse;
        if(disruption&&i>=198)stamp=150u+coarse;
        const double jitter=double((i*47u+5u)%17u);
        const double stateAt=start+sample+jitter+((i%4)==0?10.:0.);
        const double listAt=start+sample+((i%5)==0?22.:4.);
        const bool burst=disruption&&((i>=78&&i<92)||(i>=152&&i<184));
        const bool jump=disruption&&i>=106;
        if(i%27!=17&&!burst)events.push_back({stateAt,sample,seq,stamp,'S',jump});
        if(i%17!=9&&!burst)events.push_back({listAt,sample,seq,stamp,'A',jump});
        if(i==55){events.push_back({stateAt+33.,sample,seq,stamp,'S',jump});
                  events.push_back({listAt+31.,sample,seq,stamp,'A',jump});}
        if(disruption&&i==203)events.push_back({listAt+38.,sample,seq-9,67000000u+coarse,'A',jump});
    }
    for(unsigned frame=0;;++frame){
        const double at=start-10.+frame*1000./rate;
        if(at>start+n*step+120.)break;
        if(disruption&&at>start+2840.&&at<start+3160.)continue;
        events.push_back({at,0.,0,0,'D'});
    }
    std::stable_sort(events.begin(),events.end(),[](const Event& a,const Event& b){return a.at<b.at;});
    for(const auto& e:events){
        if(e.kind=='S')fixture.State(e.seq,e.at,e.sampleMs,e.jump);
        else if(e.kind=='A')fixture.Animation(e.seq,e.stamp,e.at);
        else fixture.Draw(e.at,oneWay);
    }
    fixture.CheckExpiredClock();
    fixture.Require(fixture.counts.rejected>=1,"duplicate/old state was exercised");
    fixture.Require(fixture.counts.placed>100&&fixture.counts.rawVectors>0,"stock placement / FK exercised");
    if(options.smoothing){
        fixture.Require(fixture.counts.buffered>100&&fixture.counts.interpolatedVectors>50,"buffered placement / FK exercised");
        if(options.rebase)fixture.Require(fixture.counts.clocks>100,"native command clock exercised");
    }
    if(disruption&&options.rebase)fixture.Require(fixture.counts.cleared>=2,"in-place decoder clock resets exercised");
    fixture.Report();
}

inline void RestartBoundary() {
    Differential fixture("state-first, duplicate, rejected -1023, accepted -1024 and new owner");
    fixture.Draw(900.,14);fixture.State(2048,1000.,10.);fixture.Draw(1016.,14);
    fixture.Require(fixture.counts.placed==0&&fixture.counts.rawVectors==1,"first state applies FK without locator");
    fixture.State(2048,1017.,11.);fixture.State(1025,1018.,12.);
    fixture.State(1024,1019.,22.);fixture.Draw(1020.,14);
    fixture.Require(fixture.counts.rejected==2&&fixture.counts.placed==1,"signed sequence restart boundary");
    fixture.Animation(1024,91000,1021.);fixture.State(1025,1031.,39.);
    fixture.Animation(1025,91015,1033.);fixture.Draw(1034.,14);
    fixture.State(1026,1047.,55.);fixture.Animation(1026,91032,1048.);fixture.Draw(1050.,14);
    fixture.Report();
}
}

inline void TestTwelveWeeksMovement() {
    using namespace tw_movement_fixture;
    tw::Options normal{};
    RunSynthetic("60Hz LAN",normal,60,2.75f,false);
    RunSynthetic("144Hz loss wrap source restart",normal,144,78.125f,true);
    auto fixed=normal;fixed.fixedDelayMs=71.;fixed.dequantize=false;
    RunSynthetic("90Hz fixed delay raw coarse clock",fixed,90,115.375f,false);
    auto paced=normal;paced.pacedAnimation=true;
    RunSynthetic("120Hz paced peer",paced,120,115,true);
    auto raw=normal;raw.smoothing=false;
    RunSynthetic("75Hz stock fallback",raw,75,7,false);
    RestartBoundary();
}

// Private input consists only of receiver-relative microseconds, source-relative
// microseconds and list sequence. Supply the two recorded schedules separately.
inline void TestTwelveWeeksMovementCapture(const char* path) {
    using namespace tw_movement_fixture;
    std::ifstream input(path);
    if(!input)throw std::runtime_error("cannot open private receiver timing fixture");
    Differential fixture("recorded receiver timing");
    std::string line;
    unsigned inputLines=0;
    while(std::getline(input,line)){
        if(line.empty()||line.front()=='#')continue;
        std::istringstream row(line);
        char kind{};int64_t localUs{},sourceUs{};uint32_t seq{};
        if(!(row>>kind>>localUs>>sourceUs>>seq)||localUs<0||
           (kind!='R'&&kind!='D'))throw std::runtime_error("invalid private receiver timing fixture");
        const double t=10000.+localUs*.001;
        if(kind=='D')fixture.Draw(t,3);
        else{
            // Method6 records list arrivals only. Use the measured clock for both
            // source streams; the synthetic suite exercises independent delivery.
            const auto stamp=static_cast<uint32_t>(1000000+sourceUs/1000);
            if(seq%2){fixture.State(seq,t,sourceUs*.001);fixture.Animation(seq,stamp,t);}
            else{fixture.Animation(seq,stamp,t);fixture.State(seq,t,sourceUs*.001);}
        }
        ++inputLines;
    }
    fixture.Require(inputLines>100&&fixture.counts.states>30&&fixture.counts.buffered>30&&
                    fixture.counts.interpolatedVectors>10,"recorded receive + display timing coverage");
    fixture.CheckExpiredClock();fixture.Report();
}
