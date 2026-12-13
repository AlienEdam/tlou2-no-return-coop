// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "host_motion.hpp"

namespace standalone::infected_locomotion {
using namespace host_motion;
using Vector = std::array<double,3>;
inline double Length(const Vector& v) {
    return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
}

// Twelve Weeks netsmooth.c: last host velocity, linear deceleration over
// 100 ms, then a fixed endpoint. Derive velocity only from a coherent track.
struct RootGap {
    static constexpr Time Horizon = 100000;
    static constexpr double MaxSpeed = 10.;
    static double Travel(Time elapsed) {
        const double t = double((std::min)(elapsed,Horizon));
        return t * (1. - .5*t/Horizon)*1.e-6;
    }
    Vector velocity{};
    Time sequence{}, lastSequence{};
    bool moving{};
    template<class Sample>
    void Measure(unsigned available, Sample sample) {
        const Source& end=sample(0);
        sequence=end.sequence;
        moving=false;
        Vector direction{};
        for(unsigned n=1;n<available;++n){
            const Source& prior=sample(n);
            const Source& next=sample(n-1);
            const auto span=end.captured-prior.captured;
            const auto step=next.captured-prior.captured;
            if(span>200000 || !step) return;
            Vector leg{};
            double facing{};
            for(unsigned k=0;k<3;++k) leg[k]=double(next.pose.position[k])-prior.pose.position[k];
            for(unsigned k=0;k<4;++k) facing+=double(end.pose.rotation[k])*prior.pose.rotation[k];
            const double distance=Length(leg);
            // A stop, teleport, turn in place or reversal invalidates this window.
            if(distance<.15*step*1.e-6 || distance>=4. || std::abs(facing)<.985) return;
            if(n==1){
                for(unsigned k=0;k<3;++k) direction[k]=leg[k]/distance;
            }else{
                double along{};
                for(unsigned k=0;k<3;++k) along+=leg[k]*direction[k];
                if(along<.9*distance) return;
            }
            if(span<60000 || n<2) continue;
            for(unsigned k=0;k<3;++k)
                velocity[k]=(double(end.pose.position[k])-prior.pose.position[k])*1.e6/span;
            const double scale=(std::min)(1.,MaxSpeed/Length(velocity));
            for(auto& v:velocity) v*=scale;
            moving=true;
            return;
        }
    }

    Pose lastPose{}, heldRotation{};
    Vector error{}, lastVelocity{};
    double weight{}, clockLead{};
    Time lastTime{}, lastElapsed{};
    std::uint32_t lastCapture{}, lastEndpointClock{}, lastRawClock{};
    bool predicted{};

    void Present(Choice& c, Time present, bool project, Time elapsed) {
        const Time dt=present>lastTime?present-lastTime:0;
        const bool continuous=lastTime && present>=lastTime && dt<300000;
        if(!continuous){weight=clockLead=0.;predicted=false;}
        const auto endpointClock=c.capture;
        if(project){
            const double travel=Travel(elapsed);
            for(unsigned k=0;k<3;++k)
                c.pose.position[k]+=static_cast<float>(velocity[k]*travel);
            c.capture+=static_cast<std::uint32_t>(std::llround(travel*1.e6));
            c.phase=elapsed>=Horizon?Phase::Held:Phase::Extrapolated;
        }
        const bool returning=predicted && (!project || lastSequence!=c.upper.sequence);
        if(returning){
            // Carry the preceding draw forward only as far as the velocity
            // would have travelled before its stop. Absorb the return error.
            const double carry=Travel(lastElapsed+dt)-Travel(lastElapsed);
            for(unsigned k=0;k<3;++k)
                error[k]=lastPose.position[k]+lastVelocity[k]*carry-c.pose.position[k];
            heldRotation=lastPose;
            weight=Length(error)<=1.5?1.:0.;

        }else if(weight){
            Time decayTime=dt;
            if(project && predicted){
                const Time progress=(std::min)(elapsed,Horizon);
                decayTime=progress-(std::min)(lastElapsed,progress);
            }
            weight*=std::exp(-double(decayTime)/Horizon);
        }
        if(weight>1.e-5){
            Vector jump{};
            for(unsigned k=0;k<3;++k) jump[k]=c.pose.position[k]+weight*error[k]-lastPose.position[k];
            if(Length(jump)>4.) weight=0.;
            if(weight){
                c.pose.rotation=Blend(c.pose,heldRotation,weight).rotation;
                for(unsigned k=0;k<3;++k) c.pose.position[k]+=static_cast<float>(weight*error[k]);
            }
        }else weight=0.;
        // Return borrowed animation time as the host timeline advances. Wall
        // time can run much faster than the first shallow returning bracket.
        // Spending the lead on wall time would freeze or rewind that bracket.
        const auto rawClock=c.capture;
        const auto reference=returning?lastEndpointClock:lastRawClock;
        if(returning) clockLead=(std::max)(0,static_cast<std::int32_t>(lastCapture-reference));
        if(clockLead>=.5){
            const auto advance=(std::max)(0,static_cast<std::int32_t>(rawClock-reference));
            clockLead*=std::exp(-double(advance)/Horizon);
            const auto available=Horizon/2-(rawClock-endpointClock);
            clockLead=(std::min)(clockLead,double(available));
            c.capture+=static_cast<std::uint32_t>(std::llround(clockLead));
            if(static_cast<std::int32_t>(c.capture-lastCapture)<0) c.capture=lastCapture;
        }else clockLead=0.;
        lastEndpointClock=endpointClock;
        lastRawClock=rawClock;
        lastPose=c.pose;
        lastTime=present;
        lastCapture=c.capture;
        predicted=project;
        lastElapsed=elapsed;
        if(project){lastVelocity=velocity;lastSequence=c.upper.sequence;}
    }
};
}
