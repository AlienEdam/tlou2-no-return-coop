// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "infected_locomotion.hpp"
#include "host_motion_timing_api.hpp"
#include <optional>

namespace standalone::host_timing {
using host_motion::Pose;
using host_motion::Choice;
using host_motion::Source;
using host_motion::History;
using host_motion::FreshUs;
using host_motion::Blend;
using Stamp=std::int64_t;

inline Stamp Near(Stamp anchor,std::uint32_t wire){
    return anchor+static_cast<std::int32_t>(wire-static_cast<std::uint32_t>(anchor));
}

// A clock belongs to one bound life. Both timelines carry the host's wrapped
// capture stamps. The receiver estimates the epoch only from packets already seen.
struct Clock {
    Stamp latest{},offset{},play{};
    Time received{},rendered{},lastProgress{},delay=42000;
    double spacing=30000.;
    Stamp animationFirst{},animationLast{};
    std::array<std::uint32_t,8> clips{};
    unsigned nextClip{},clipCount{};
    Time clipBinding{},clipStream{};
    void ClearClips(){nextClip=clipCount=0;animationFirst=animationLast=0;}
    void Clip(Time binding,Time stream,std::uint32_t wire){
        if(!latest)return;
        if(clipBinding!=binding||clipStream!=stream){ClearClips();clipBinding=binding;clipStream=stream;}
        const auto stamp=Near(latest,wire);
        if(clipCount&&stamp<animationLast)return;
        clips[nextClip++%clips.size()]=wire;clipCount=(std::min)(clipCount+1,static_cast<unsigned>(clips.size()));
        animationLast=stamp;animationFirst=Near(latest,clips[(nextClip-clipCount)%clips.size()]);
    }
    void Packet(const Source& s){
        const bool resumed=latest&&s.captured!=static_cast<std::uint32_t>(latest)&&s.received-lastProgress>FreshUs;
        const bool restarted=!latest||s.received-received>FreshUs||resumed;
        if(restarted)*this={};
        const auto stamp=latest?Near(latest,s.captured):static_cast<Stamp>((Time{1}<<32)+s.captured);
        const auto offsetSample=static_cast<Stamp>(s.received)-stamp;
        if(!latest)offset=offsetSample;
        else{
            const auto dt=s.received-received;
            if(dt)spacing+=.08*(std::clamp(double(dt),8000.,90000.)-spacing);
            // Learn a shorter transit time immediately. Route drift in the other
            // direction and changes to the playout margin are deliberately slow.
            offset=(std::min)(offsetSample,offset+static_cast<Stamp>(dt/1000));
            const auto goal=static_cast<Stamp>(std::clamp(1.35*spacing+6000.,35000.,55000.));
            const auto step=static_cast<Stamp>(dt/100);
            delay=static_cast<Time>(static_cast<Stamp>(delay)+std::clamp(goal-static_cast<Stamp>(delay),-step,step));
        }
        if(stamp!=latest)lastProgress=s.received;
        latest=stamp;received=s.received;
    }
    bool HaveClips()const{return clipCount&&animationLast>=latest-static_cast<Stamp>(FreshUs);}
    Stamp Advance(Time now,Stamp first){
        Stamp upper=latest;
        if(HaveClips()&&animationLast>=first){
            upper=(std::min)(latest,animationLast);
            first=(std::min)(upper,(std::max)(first,animationFirst));
        }
        const auto target=static_cast<Stamp>(now)-offset-static_cast<Stamp>(delay);
        if(!play)play=std::clamp(target,first,upper);
        else if(now>rendered){
            const auto dt=static_cast<Stamp>(now-rendered);
            const auto error=target-(play+dt);
            const auto slew=std::clamp(error/8,-dt/10,dt/10);
            const auto next=std::clamp(play+dt+slew,first,upper);
            play=(std::max)(play,next);
        }
        rendered=(std::max)(rendered,now);return play;
    }
    Time DelayAt(Time now,std::uint32_t wire)const{
        const auto lag=static_cast<Stamp>(now)-offset-Near(latest,wire);
        return latest&&lag>0?static_cast<Time>(lag):0;
    }
};

inline float Distance(const Pose& a,const Pose& b){return std::sqrt(nr_enemy::Distance2(a,b));}
inline double Angle(const Pose& a,const Pose& b){
    double dot=0;for(unsigned i=0;i<4;++i)dot+=double(a.rotation[i])*b.rotation[i];
    return 2.*std::acos((std::min)(1.,std::abs(dot)));
}

struct Handback {
    static constexpr Time EaseUs=80000,Duration=100000;
    static constexpr double Speed=6.,Turn=8.; // metres/s and radians/s
    Time drawFrame{},drawUs{},start{},last{};
    // A return too far for the short ease. Each frame covers its share of what is
    // left between the last displayed pose and the host's current one, so it ends
    // in a fixed time and never leaves the line between them.
    static constexpr float GlideReach=4.f;
    static constexpr double GlideSpeed=4.,GlideTurn=6.; // averages, metres/s and radians/s
    static Time GlideTime(float metres,double radians){
        return static_cast<Time>((std::max)(.1,(std::max)(double(metres)/GlideSpeed,radians/GlideTurn))*1.e6);
    }
    Pose drawn{},origin{};
    // The selection time of the displayed pose. Selection continues for an enemy
    // out of view, so its latest time can be well past the pose last seen.
    Time glide{},shown{};
    bool pending{},active{},directed{};
    unsigned started{},finished{},cut{},large{},missing{};
    bool CanResume(Time frame,Time now,const Pose& target)const{
        return drawFrame&&drawFrame+1==frame&&now>=drawUs&&now-drawUs<=FreshUs&&
            Distance(drawn,target)<=Speed*.085&&Angle(drawn,target)<=Turn*.085;
    }
    void Stop(){if(active)++cut;directed=active=pending=false;glide=0;}
    void Forget(){Stop();drawFrame=drawUs=0;}
    void Draw(Time frame,Time now,const Pose& p){
        if(frame>=drawFrame&&nr_enemy::Valid(p)){drawFrame=frame;drawUs=now;drawn=p;shown=(std::min)(last,now);}
    }
    bool Apply(Time frame,Time now,const Pose& target,Pose& result,bool mayGlide=false){
        if(pending){
            pending=false;
            if(!drawFrame||drawFrame+1!=frame||now<drawUs||now-drawUs>FreshUs){
                ++missing;return false;
            }
            if(Distance(drawn,target)>Speed*.085||Angle(drawn,target)>Turn*.085){
                ++large;
                const auto metres=Distance(drawn,target);
                if(!mayGlide||metres>GlideReach)return false;
                glide=GlideTime(metres,Angle(drawn,target));
            }
            start=last=shown=now;origin=drawn;result=drawn;active=true;++started;return true;
        }
        if(!active){result=target;return true;}
        if(drawFrame+1!=frame&&((!directed&&!glide)||!drawFrame||frame<=drawFrame||now<drawUs||now-drawUs>FreshUs)){
            Stop();++missing;return false;
        }
        // Ease from the last protected draw. Chasing a delayed target at full
        // speed can pull backwards for a frame just as the host passes that point.
        const auto elapsed=now>start?now-start:0;
        if(glide){
            const auto left=[&](Time at){
                const double v=(std::min)(1.,double(at>start?at-start:0)/double(glide));return 1.-v*v*(3.-2.*v);
            };
            const double u=(std::min)(1.,double(elapsed)/double(glide)),before=left(shown);
            // Turning from the displayed facing keeps a host that spins past the
            // opposite direction from flipping the enemy to the other side.
            result=Blend(drawn,target,before>0.?1.-left(now)/before:1.);
            last=now;
            if(u==1.){result=target;glide=0;directed=active=false;++finished;}
            return true;
        }
        const double t=(std::min)(1.,double(elapsed)/EaseUs);
        const auto goal=t<1.?Blend(origin,target,t*t*(3.-2.*t)):target;
        auto step=now>last?now-last:0;
        if(drawFrame+1!=frame)step=(std::min)(step,(now-drawUs)/(frame-drawFrame));
        const auto dt=double(step)*1.e-6;
        const auto distance=Distance(drawn,goal);const auto radians=Angle(drawn,goal);
        if(!directed&&elapsed>=Duration&&(distance>Speed*dt+.0001||radians>Turn*dt+.0001)){
            Stop();++large;return false;
        }
        const auto fraction=[](double delta,double budget){return delta>budget?budget/delta:1.;};
        const double pos=fraction(distance,Speed*dt),turn=fraction(radians,Turn*dt);
        // Spherical interpolation gives a strict angular velocity bound.
        result=Blend(drawn,goal,pos);
        const auto a=drawn.rotation;auto b=goal.rotation;
        double dot{};for(unsigned i=0;i<4;++i)dot+=double(a[i])*b[i];
        if(dot<0.)for(auto& q:b)q=-q;
        const double half=.5*radians;
        if(half>.00001&&turn<1.){
            const double left=std::sin((1.-turn)*half)/std::sin(half),right=std::sin(turn*half)/std::sin(half);
            for(unsigned i=0;i<4;++i)result.rotation[i]=static_cast<float>(left*a[i]+right*b[i]);
        }else result.rotation=turn==1.?goal.rotation:Blend(drawn,goal,turn).rotation;
        last=now;
        if(t==1.&&pos==1.&&turn==1.){directed=active=false;++finished;}
        return true;
    }
};

// A roster retirement can precede the last post-pose callback. Preserve its
// final blend disposition in status before recycling the per-life counters.
struct Retired {
    std::atomic<Time> started{},finished{},cut{},large{},missing{};
    void Add(const Handback& h){
        started+=h.started;finished+=h.finished;cut+=h.cut;large+=h.large;missing+=h.missing;
    }
};
inline Retired retired;
// Both native readers can see the same controller slot. Record its identity
// separately from the diagnostic name of the setter or rig callback.
struct PairWriter {
    enum Kind { Controller, Visual, Defense, Directed, Partner, Grab, Signed, Joint } kind{};
    Time slot{},generation{},instance{};
    bool operator==(const PairWriter&)const=default;
};
struct PairDraw {
    Pose pose{};
    Time frame{},us{};
    const char* writer{};
    PairWriter owner{},source{};
};
struct PairReturn {
    PairWriter owner{},selected{};
    PairDraw displayed{},seed{};
    std::optional<Time> released{};
    bool held{},physicalExit{};
    void Start(PairWriter next){
        if(held&&owner==next)return;
        *this={};held=true;owner=selected=next;
    }
    void Draw(Time frame,Time us,const Pose& pose,const char* writer){
        if(held&&frame>=displayed.frame&&us>=displayed.us&&nr_enemy::Valid(pose))
            displayed={pose,frame,us,writer,owner,selected};
    }
    void Release(Time now,PairWriter ending){
        if(!held)return;
        held=false;released=now;
        if(ending==owner&&displayed.owner==ending)seed=displayed;
        displayed={};
    }
    bool Fresh(Time now)const{
        return seed.frame&&released&&now>=*released&&now>=seed.us&&now-seed.us<=FreshUs;
    }
};
struct Playback {
    infected_locomotion::Stream locomotion;
    Clock clock;
    Handback handback;
    PairReturn pair;
    bool protectedOwner{},canConfirm{};
    Time pairEpoch{};
    void BeginPair(PairWriter writer){
        if(!pair.held||pair.owner!=writer)handback.Forget();
        pair.Start(writer);
    }
    void ReleasePair(Time us,PairWriter ending){
        if(!pair.held)return;
        pair.Release(us,ending);protectedOwner=canConfirm=false;
        handback.Forget();
    }
    void DiscardPair(){
        pair={};protectedOwner=canConfirm=false;
        handback.Forget();
    }
    void CheckChannel(Time epoch){
        if(pairEpoch==epoch)return;
        pairEpoch=epoch;
        if(pair.held||pair.released)DiscardPair();
        if(handback.directed)handback.Stop();
        if(atSelection.directed){atSelection.Stop();canConfirm=false;}
    }
    void Resume(){
        if(!protectedOwner||pair.held||pair.released)return;
        handback.pending=true;protectedOwner=false;
    }
    void Draw(Time frame,Time us,const Pose& pose,const char* writer){
        pair.Draw(frame,us,pose,writer);
        handback.Draw(frame,us,pose);
    }
    Handback atSelection;
    Time selectionUs{};
    void Reset(){locomotion.Clear();clock={};DiscardPair();}
    void OwnerTookOver(bool returning){
        locomotion.Clear();
        handback.Stop();canConfirm=false;
        if(!protectedOwner)clock.ClearClips();
        protectedOwner=returning;
    }
    Choice Select(History& history,Time frame,Time present,Time now,bool boundedReturn=false){
        canConfirm=false;selectionUs=now;
        Resume();
        const auto* latest=history.Latest();
        if(!latest||host_motion::Age(*latest,now)>FreshUs){
            handback.Forget();return history.Draw(present,now);
        }
        const auto t=clock.Advance(present,Near(clock.latest,history.First()->captured));
        auto selected=history.AtCapture(static_cast<std::uint32_t>(t),now);
        Pose result{};atSelection=handback;
        if(!handback.Apply(frame,now,selected.pose,result)){
            if(boundedReturn){protectedOwner=true;return {};}
            selected=history.Draw(latest->received,now);
            // Resume from the corrected moment. Do not step back to the buffer.
            clock.play=clock.latest;
        }else {selected.pose=result;canConfirm=true;}
        return selected;
    }
    Choice SelectLocomotion(History& history,Time frame,Time present,Time now){
        canConfirm=false;
        const auto* latest=history.Latest();
        if(!locomotion.Active()&&latest&&host_motion::Age(*latest,now)<=FreshUs)
            locomotion.Push(*latest);
        auto selected=locomotion.Draw(present,now);
        if(!selected.Ready())return selected;
        Resume();
        Pose blended{};
        // Infected only. A human can fire during a long return and would seem to
        // shoot from the wrong place, so humans keep the immediate correction.
        if(handback.Apply(frame,now,selected.pose,blended,true))selected.pose=blended;
        return selected;
    }
    // Snapshot composition can resolve only the earlier endpoint, or restore
    // a real held pose. Let the matrix/presenter target that actual host moment.
    bool Confirm(History& history,Choice& choice,Time frame,std::uint32_t stamp){
        if(!canConfirm||!choice.Ready()||stamp==choice.capture||!history.Latest())return false;
        auto actual=history.AtCapture(stamp,selectionUs);
        if(!actual.Ready()||actual.capture!=stamp)return false;
        // A successful root submission can start a return after Select saved
        // its snapshot. Only the timestamp is still negotiable in that frame.
        if(handback.directed&&handback.active&&handback.started!=atSelection.started){
            choice.capture=stamp;return true;
        }
        auto corrected=atSelection;Pose result{};
        if(!corrected.Apply(frame,selectionUs,actual.pose,result))return false;
        handback=corrected;actual.pose=result;choice=actual;return true;
    }
};
}
