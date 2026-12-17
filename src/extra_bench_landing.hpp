#pragma once
#include "extra_bench.hpp"
#include <algorithm>

namespace standalone::bench::extra {
// Only the first local sample of a seat/connection can arm a correction.
// A player approaching the desk later must never be pulled away from it.
struct Landing {
    Id session{},hub{},ticket{};
    mem::Handle owner{};
    Pose origin{},goal{};
    std::array<Pose,44> candidates{};
    unsigned count{},index{};
    bool armed{},pending{},done{};
    void Collect(const Layout& p,float radius){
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
            const float edgeX=side*(.961f+radius+.04f),edgeZ=side*(.540f+radius+.04f);
            add(edgeX,std::clamp(z,-.54f,.54f));add(std::clamp(x,-.961f,.961f),edgeZ);
            for(int i=-4;i<=4;++i){add(edgeX,.20f*i);add(.30f*i,edgeZ);}
            for(float other:{-1.f,1.f})
                add(side*(.961f+.707107f*(radius+.04f)),other*(.54f+.707107f*(radius+.04f)));
        }
        std::sort(candidates.begin(),candidates.begin()+count,[&](const Pose& a,const Pose& b){
            return Distance(a,origin)<Distance(b,origin);
        });
    }
    template<class Game> bool Step(const Scene& s,const Layout& p,Game& game){
        if(!s.localReady)return false;
        if(session!=s.session||hub!=s.hub||ticket!=s.ticket||owner!=s.local){
            *this={};session=s.session;hub=s.hub;ticket=s.ticket;owner=s.local;origin=s.player;
        }
        if(done)return false;
        if(s.busy||std::abs(s.player.v[1]-p.center.v[1])>.55f||Distance(s.player,origin)>.15f||
           !Overlap(p,s.player,Clearance)){done=true;return false;}
        if(!s.ready||!s.remote.Current(s.now)||s.remote.phase==Desk::Failed)return true;
        // If both owners arrived inside, let the host clear the footprint
        // first. The guest then checks the new host position and its copy.
        if(s.guest&&Overlap(p,s.peer,Clearance))return true;
        if(!armed){
            const float width=game.Width(owner);
            if(!width)return true;
            if(!Overlap(p,s.player,width)){done=true;return false;}
            Collect(p,(std::max)(width,Clearance));armed=true;
            journal.Add({s.now,hub,0,Action::WaitClear,Why::Spawn,false,false,origin});
        }
        const auto free=[&](const Pose& point){
            return !Overlap(p,point,Clearance)&&Distance(point,s.peer)>1.2f&&Distance(point,s.copy)>1.2f;
        };
        if(pending){
            const auto result=game.Poll(goal);
            if(result==Outcome::Waiting)return true;
            pending=false;
            if(result==Outcome::Done&&free(goal)){
                // Use the current facing even if the player turned during the physics query.
                std::copy_n(s.player.v.begin()+4,4,goal.v.begin()+4);
                done=true;
                const bool moved=game.Relocate(owner,goal);
                journal.Add({s.now,hub,0,moved?Action::Relocate:Action::Refuse,
                             moved?Why::Spawn:Why::ReadFailed,false,false,goal});
                return true;
            }
        }
        // Bound work per idle callback. A navigation miss is not a landing.
        for(unsigned tries=0;tries<4&&index<count;++tries){
            const auto& at=candidates[index++];
            if(game.Project(at,goal)&&free(goal)&&game.Probe(goal)){pending=true;return true;}
        }
        if(index==count){
            done=true;journal.Add({s.now,hub,0,Action::Refuse,Why::NoFloor,false,false,origin});
        }
        return true;
    }
};
}
