#pragma once
#include "partner_bench_capture.hpp"
#include "audio_identity.hpp"
#include <mutex>
#include <sstream>

namespace standalone::bench::extra {
using Pose=native_join::Body;
using Token=r15_audio::identity::Body;
using native_join::Hub;
inline bool enabled{};
struct Layout {
    Id bench{};
    Pose original{},approach{},center{},model{};
};
inline Pose At(float x,float y,float z,float heading){
    const float half=heading*0.00872664626f;
    return {{x,y,z,1,0,std::sin(half),0,std::cos(half)}};
}
inline Layout Plan(Hub hub){
    Layout p{};
    if(hub==Hub::Aquarium){
        p.bench=Sid("t2r-hub-aquarium-workbench-1");
        p.original=At(114.177399f,10.013840f,213.218903f,55.35f);
        p.approach=At(119.509352f,10.000096f,220.891877f,-12.02f);
        p.center=At(119.321924f,10.000096f,221.772145f,167.98f);
    }else if(hub==Hub::Theater){
        p.bench=Sid("t2r-hub-theater-workbench-1");
        p.original=At(-702.101990f,-.027237f,-112.083000f,-90);
        p.approach=At(-703.731570f,-.033252f,-113.101706f,179.17f);
        p.center=At(-703.718533f,-.033252f,-114.001612f,-.83f);
    }else return {};
    // The collision body is offset from the art pivot. Keep the base at floor height.
    p.model=p.center;
    const auto& q=p.center.v;
    const float c=1-2*q[5]*q[5],s=2*q[5]*q[7];
    p.model.v[0]-=c*.94024f-s*.50651f;
    p.model.v[2]+=s*.94024f+c*.50651f;
    return p;
}
inline float Distance(const Pose& a,const Pose& b){
    const float x=a.v[0]-b.v[0],y=a.v[1]-b.v[1],z=a.v[2]-b.v[2];
    return std::sqrt(x*x+y*y+z*z);
}
inline bool Same(const Pose& a,const Pose& b){
    float dot=0;for(unsigned i=4;i<8;++i)dot+=a.v[i]*b.v[i];
    return native_join::ValidBody(a)&&native_join::ValidBody(b)&&Distance(a,b)<.015f&&std::abs(dot)>.9999f;
}
inline bool Overlap(const Layout& p,const Pose& body,float radius){
    if(!native_join::ValidBody(body)||!std::isfinite(radius)||radius<=0)return true;
    const auto& q=p.center.v;
    const float dx=body.v[0]-q[0],dz=body.v[2]-q[2],c=1-2*q[5]*q[5],s=2*q[5]*q[7];
    const float x=(std::max)(0.f,std::abs(dx*c-dz*s)-.961f);
    const float z=(std::max)(0.f,std::abs(dx*s+dz*c)-.540f);
    return x*x+z*z<=radius*radius;
}
enum class Action { WaitSpawn,WaitClear,Create,Readback,Move,Restore,Remove,Refuse,Partner,Visit,WaitBind,WaitModel };
enum class Why { Players,Occupied,Clear,Approach,NearOriginal,Left,Disconnect,Disabled,Changed,ReadFailed,Stock,Remote };
inline constexpr const char* Actions[]{"wait-spawn","wait-clear","spawn","placement","move","restore","remove","refused","partner","visit","wait-bind","wait-model"};
inline constexpr const char* Reasons[]{"players","occupied","clear","approach","near-original","left","disconnect","disabled","changed","read-failed","stock","remote"};
struct Journal {
    struct Entry {Id at{},hub{},state{};Action action{};Why why{};bool from{},to{};Pose point{};};
    std::mutex guard;
    std::array<Entry,32> rows{};
    unsigned count{};
    void Add(Entry e){
        std::unique_lock lock(guard,std::try_to_lock);
        if(lock)rows[count++%rows.size()]=e;
    }
    std::string Json(){
        std::lock_guard lock(guard);std::ostringstream s;s.precision(10);s<<"[";
        unsigned start=count>rows.size()?count-static_cast<unsigned>(rows.size()):0;
        for(unsigned i=start;i<count;++i){
            auto& e=rows[i%rows.size()];
            if(i!=start)s<<',';
            s<<"{\"at\":"<<e.at<<",\"hub\":"<<e.hub<<",\"action\":\""<<Actions[unsigned(e.action)]
             <<"\",\"reason\":\""<<Reasons[unsigned(e.why)]<<"\",\"from\":"<<e.from<<",\"to\":"<<e.to
             <<",\"state\":"<<e.state<<",\"xyz\":["<<e.point.v[0]<<','<<e.point.v[1]<<','<<e.point.v[2]<<"]}";
        }
        s<<']';return s.str();
    }
};
inline Journal journal;
struct Scene {
    Id now{},ticket{},hub{};
    mem::Handle local{},partner{};
    Pose player{},copy{},peer{};
    bool active{},ready{},leaving{},busy{};
    Hub room{};
    float radius{};
};
struct Binding {
    Token bench{},tools{},lights{};
    Id toolId{},lightId{};
    enum Part { Spawner, Saved, Interaction, Tools, Lights, Count };
    std::array<Pose,Count> original{};
};
struct Control {
    Layout plan{};
    Id ticket{},hub{},table{},next{},lastState{};
    mem::Handle local{},partner{};
    Token model{};
    Binding group{};
    bool atExtra{},dirty{},retiring{},placed{},blocked{};
    int waiting=-1,target=-1;
    Why reason{};
    void Log(Id now,Action action,Why why,bool from=false,bool to=false,Pose point={},Id state=0)const{
        journal.Add({now,hub,state,action,why,from,to,point});
    }
    void Wait(Action a,Why why,Id now){
        if(waiting!=int(a)){Log(now,a,why);waiting=int(a);}
    }
    bool SameSession(const Scene& s)const{
        return ticket==s.ticket&&hub==s.hub&&local==s.local&&partner==s.partner;
    }
    // A visit must finish under stock before relocating its tools or camera frame.
    template<class Game> void Step(const Scene& s,Game& game){
        if(!enabled&&!table)return;
        if(!table){
            if(!enabled||!s.active||s.leaving||s.room==Hub::Unknown||!s.ticket){*this={};return;}
            if(!SameSession(s)){
                *this={};ticket=s.ticket;hub=s.hub;local=s.local;partner=s.partner;plan=Plan(s.room);
            }
            if(blocked||s.now<next)return;
            if(!s.ready||s.busy){Wait(Action::WaitSpawn,Why::Players,s.now);return;}
            if(Overlap(plan,s.player,s.radius)||Overlap(plan,s.copy,s.radius)||Overlap(plan,s.peer,s.radius)){
                Wait(Action::WaitClear,Why::Occupied,s.now);return;
            }
            next=s.now+250;
            if(!game.Bind(plan,group)){Wait(Action::WaitBind,Why::Stock,s.now);return;}
            table=game.Spawn(plan.model);
            Log(s.now,table?Action::Create:Action::Refuse,table?Why::Clear:Why::ReadFailed,false,true,plan.center);
            if(!table)blocked=true;
            waiting=-1;return;
        }
        if(!retiring&&(!enabled||s.leaving||!s.active||!SameSession(s))){
            reason=!enabled?Why::Disabled:s.leaving?Why::Left:!s.active?Why::Disconnect:Why::Changed;
            retiring=true;next=0;
        }
        if(s.now<next)return;
        next=s.now+100;
        if(!retiring&&!s.ready)return;
        if(!placed&&!retiring){
            Pose read{};
            const auto result=game.Check(table,model,plan.model,read);
            if(result==Outcome::Waiting){Wait(Action::WaitModel,Why::ReadFailed,s.now);return;}
            placed=result==Outcome::Done;
            Log(s.now,placed?Action::Readback:Action::Refuse,placed?Why::Clear:Why::ReadFailed,false,true,read);
            if(!placed){retiring=blocked=true;reason=Why::ReadFailed;}
        }
        if(!retiring&&(!game.Live(group.bench)||!game.Live(model))){
            retiring=blocked=true;reason=Why::Changed;
        }
        if((!retiring||dirty)&&game.Live(group.bench)){
            Id state{};
            if(!game.State(plan.bench,state))return;
            if(state!=lastState){lastState=state;Log(s.now,Action::Visit,Why::Stock,atExtra,atExtra,{},state);}
            if(s.busy||(state!=Sid("wait-for-player")&&state!=Sid("unavailable")))return;
            const float here=Distance(s.player,group.original[Binding::Saved]),there=Distance(s.player,plan.approach);
            const bool want=!retiring&&(atExtra?there<2.5f&&there<=here+.18f:there<=2.f&&there+.18f<here);
            if(want!=atExtra||(dirty&&!want)){
                const auto why=retiring?reason:want?Why::Approach:there>=2.5f?Why::Left:Why::NearOriginal;
                dirty=true;
                if(!game.Move(plan,group,want)){
                    Log(s.now,Action::Refuse,Why::ReadFailed,atExtra,want);
                    retiring=blocked=true;reason=Why::ReadFailed;
                    if(!want||!game.Move(plan,group,false))return;
                    Log(s.now,Action::Restore,reason,atExtra,false,group.original[Binding::Saved]);
                    atExtra=dirty=false;
                }else{
                    Log(s.now,want?Action::Move:Action::Restore,why,atExtra,want,want?plan.approach:group.original[Binding::Saved]);
                    atExtra=dirty=want;
                }
            }
        }
        if(retiring){
            if(dirty&&!game.Gone(group.bench))return;
            next=s.now+300;
            if(!game.Remove(table,model))return;
            Log(s.now,Action::Remove,reason);
            const bool stop=blocked;table=0;placed=atExtra=dirty=retiring=false;blocked=stop;
            if(!stop)*this={};
        }
    }
    bool Separate(bool busy,const Pose& player,Id now){
        if(!enabled||!placed||retiring||!native_join::ValidBody(player))return false;
        const float a=Distance(player,group.original[Binding::Saved]),b=Distance(player,plan.approach);
        const int side=(std::min)(a,b)<1.1f&&std::abs(a-b)>.25f?int(b<a):-1;
        if(side!=target){
            if(side>=0)Log(now,Action::Partner,Why::Remote,atExtra,side==1,player);
            target=side;
        }
        return busy&&side>=0&&(side==1)!=atExtra;
    }
};
inline Control control;
}
