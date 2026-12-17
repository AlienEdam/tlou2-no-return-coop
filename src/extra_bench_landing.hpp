#pragma once
#include "extra_bench.hpp"
#include <algorithm>

namespace standalone::bench::extra {
// Pairing has no input here. Keep the last verified physical lifetime through
// missing samples. A first observation in an already loaded hub proves nothing.
struct Landing {
    Id hub{},started{};
    mem::Handle owner{};
    Pose origin{},goal{};
    std::array<Pose,44> candidates{};
    unsigned count{},index{};
    float radius{};
    bool armed{},pending{},entry{};
    int waiting=-1;
    void Collect(const Layout& p,float clearance){
        const auto& q=p.center.v;
        const float c=1-2*q[5]*q[5],s=2*q[5]*q[7];
        const float dx=origin.v[0]-q[0],dz=origin.v[2]-q[2];
        const float x=dx*c-dz*s,z=dx*s+dz*c;
        const auto add=[&](float u,float v){
            auto at=origin;
            at.v[0]=q[0]+c*u+s*v;at.v[1]=q[1];at.v[2]=q[2]-s*u+c*v;
            candidates[count++]=at;
        };
        // Include the perpendicular foot on each face, then sample along it.
        for(float side:{-1.f,1.f}){
            const float edgeX=side*(.961f+clearance+.04f),edgeZ=side*(.540f+clearance+.04f);
            add(edgeX,std::clamp(z,-.54f,.54f));add(std::clamp(x,-.961f,.961f),edgeZ);
            for(int i=-4;i<=4;++i){add(edgeX,.20f*i);add(.30f*i,edgeZ);}
            for(float other:{-1.f,1.f})
                add(side*(.961f+.707107f*(clearance+.04f)),other*(.54f+.707107f*(clearance+.04f)));
        }
        std::sort(candidates.begin(),candidates.begin()+count,[&](const Pose& a,const Pose& b){
            return Distance(a,origin)<Distance(b,origin);
        });
    }
    void Trace(const Scene& s,Action action,Why why){
        journal.Add({s.now,hub,owner.generation,action,why,false,false,origin});
    }
    void Wait(const Scene& s,Why why){
        if(waiting!=int(why)){Trace(s,Action::WaitClear,why);waiting=int(why);}
    }
    bool Changed(const Scene& s)const{
        return owner.slot&&(owner.slot!=s.local.slot||owner.generation!=s.local.generation);
    }
    template<class Game> void Step(const Scene& s,const Layout& p,Game& game){
        if(s.leaving){*this={};entry=true;}
        if(s.travel){armed=false;return;}
        if(!s.localReady){if(armed)Wait(s,Why::Local);return;}
        const bool changed=Changed(s);
        if(entry||changed||!owner.slot||hub!=s.hub){
            const bool arrived=entry||changed;
            *this={};owner=s.local;hub=s.hub;origin=s.player;started=s.now;
            if(!arrived)return;
            Trace(s,Action::Arrival,changed?Why::Body:Why::Room);
            armed=Overlap(p,origin,s.Radius())&&std::abs(origin.v[1]-p.center.v[1])<=.55f;
        }
        if(!armed)return;
        if(s.busy||s.now-started>1500||Distance(s.player,origin)>.15f||!Overlap(p,s.player,s.Radius())){
            armed=false;Trace(s,Action::Refuse,s.busy?Why::Busy:s.now-started>1500?Why::Expired:Why::Changed);return;
        }
        // Rebuild the probe set if the measured shape changes mid-query.
        if(radius!=s.Radius()){
            radius=s.Radius();count=index=0;pending=false;
            if(!s.measured)Trace(s,Action::Fallback,Why::Width);
            Collect(p,radius);
            Trace(s,Action::WaitClear,Why::Spawn);
        }
        if(pending){
            const auto result=game.Poll(goal);
            if(result==Outcome::Waiting){Wait(s,Why::Physics);return;}
            pending=false;
            if(result==Outcome::Done&&!Overlap(p,goal,radius)){
                std::copy_n(s.player.v.begin()+4,4,goal.v.begin()+4);
                armed=false;
                const bool moved=game.Relocate(owner,goal);
                journal.Add({s.now,hub,owner.generation,moved?Action::Relocate:Action::Refuse,
                             moved?Why::Spawn:Why::ReadFailed,false,false,goal});
                return;
            }
        }
        for(unsigned tries=0;tries<4&&index<count;++tries){
            const auto& at=candidates[index++];
            if(game.Project(at,goal)&&!Overlap(p,goal,radius)&&game.Probe(goal)){
                pending=true;Wait(s,Why::Physics);return;
            }
        }
        if(index==count){armed=false;Trace(s,Action::Refuse,Why::NoFloor);}
    }
};
}
