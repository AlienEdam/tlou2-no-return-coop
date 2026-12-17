#pragma once
#include "partner_bench_capture.hpp"
#include "audio_identity.hpp"
#include "player_pose_math.hpp"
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
    if(!native_join::ValidBody(a)||!native_join::ValidBody(b)||a.v[3]!=b.v[3]||Distance(a,b)>.0001f)return false;
    double dot=0,aa=0,bb=0;
    for(unsigned i=4;i<8;++i){
        const double x=a.v[i],y=b.v[i];dot+=x*y;aa+=x*x;bb+=y*y;
    }
    return std::abs(aa-bb)<.00001&&std::abs(dot)>=.99999999*std::sqrt(aa*bb);
}
// Transfer each member in the saved approach basis, retaining its own offset.
inline Pose Shift(Pose point,const Pose& from,const Pose& to){
    using namespace player_math;
    const auto rotation=[](const native_join::Body& p){
        return Quaternion{p.v[4],p.v[5],p.v[6],p.v[7]};
    };
    auto q=rotation(from);
    q=BlendRotation(q,q,0);
    const auto delta=Multiply(rotation(to),{-q[0],-q[1],-q[2],q[3]});
    const auto offset=Rotate(delta,{point.v[0]-from.v[0],point.v[1]-from.v[1],point.v[2]-from.v[2],0});
    const auto result=Multiply(delta,rotation(point));
    for(unsigned i=0;i<3;++i)point.v[i]=to.v[i]+offset[i];
    std::copy(result.begin(),result.end(),point.v.begin()+4);
    return point;
}
inline bool Overlap(const Layout& p,const Pose& body,float radius){
    if(!native_join::ValidBody(body)||!std::isfinite(radius)||radius<=0)return true;
    const auto& q=p.center.v;
    const float dx=body.v[0]-q[0],dz=body.v[2]-q[2],c=1-2*q[5]*q[5],s=2*q[5]*q[7];
    const float x=(std::max)(0.f,std::abs(dx*c-dz*s)-.961f);
    const float z=(std::max)(0.f,std::abs(dx*s+dz*c)-.540f);
    return x*x+z*z<=radius*radius;
}
enum class Action { WaitSpawn,WaitClear,Create,Readback,Move,Restore,Remove,Refuse,Partner,Visit,WaitBind,WaitModel,WaitPeer,Agree,Frame,Relocate };
enum class Why { Players,Occupied,Clear,Approach,NearOriginal,Left,Disconnect,Disabled,Changed,ReadFailed,Stock,Remote,Busy,Travel,Consent,Placement,PeerFailed,Unconfirmed,Replaced,Spawn,NoFloor };
inline constexpr const char* Actions[]{"wait-spawn","wait-clear","spawn","placement","move","restore","remove","refused","partner","visit","wait-bind","wait-model","wait-peer","agreed","restore-frame","relocate"};
inline constexpr const char* Reasons[]{"players","occupied","clear","approach","near-original","left","disconnect","disabled","changed","read-failed","stock","remote","busy","travel","consent","placement","peer-failed","unconfirmed","replaced","spawn-overlap","no-clear-floor"};
inline constexpr const char* Parts[]{"spawner","saved","interaction","tools","lights"};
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
            s<<"{";
            if(e.action==Action::Frame&&e.state<std::size(Parts))s<<"\"frame\":\""<<Parts[e.state]<<"\",";
            s<<"\"at\":"<<e.at<<",\"hub\":"<<e.hub<<",\"action\":\""<<Actions[unsigned(e.action)]
             <<"\",\"reason\":\""<<Reasons[unsigned(e.why)]<<"\",\"from\":"<<e.from<<",\"to\":"<<e.to
             <<",\"state\":"<<e.state<<",\"xyz\":["<<e.point.v[0]<<','<<e.point.v[1]<<','<<e.point.v[2]<<"]}";
        }
        s<<']';return s.str();
    }
};
inline Journal journal;
struct Scene {
    Id now{},ticket{},hub{},session{};
    mem::Handle local{};
    Pose player{},copy{},peer{};
    bool active{},ready{},leaving{},busy{},travel{},localReady{},guest{};
    Hub room{};
    Table remote{};
};
struct Binding {
    Token bench{},tools{},lights{};
    Id toolId{},lightId{};
    enum Part { Spawner, Saved, Interaction, Tools, Lights, Count };
    std::array<Pose,Count> original{};
};
inline constexpr float Clearance=.60f;
inline Id nextVisit{};
struct Control {
    Layout plan{};
    Id ticket{},hub{},session{},table{},next{},lastState{},created{};
    mem::Handle local{};
    Token model{};
    Binding group{};
    Table offer{};
    bool atExtra{},dirty{},retiring{},placed{},agreed{};
    int waiting=-1,target=-1;
    Why reason{};
    void Log(Id now,Action action,Why why,bool from=false,bool to=false,Pose point={},Id state=0)const{
        journal.Add({now,hub,state,action,why,from,to,point});
    }
    void Wait(Action a,Why why,Id now){
        const int key=int(a)*64+int(why);
        if(waiting!=key){Log(now,a,why);waiting=key;}
    }
    bool Drained()const{return !table&&!dirty;}
    void Retire(Why why){
        retiring=true;agreed=false;reason=why;next=0;offer.phase=Desk::Failed;
    }
    bool Paired(const Table& peer)const{
        return peer.visit&&peer.visit==offer.echo&&peer.echo==offer.visit;
    }
    bool Display(const Table& peer,bool busy,Id now,bool& separate){
        separate=false;
        if(!enabled)return true;
        const bool extra=peer.phase==Desk::UsingExtra;
        if(extra&&(!agreed||!Paired(peer)||!peer.Current(now)))return false;
        const int pair=2*int(atExtra)+int(extra);
        if(pair!=target){Log(now,Action::Partner,Why::Remote,atExtra,extra,extra?plan.approach:plan.original);target=pair;}
        separate=busy&&agreed&&Paired(peer)&&peer.Current(now)&&peer.Present()&&extra!=atExtra;
        return true;
    }
    template<class Game> bool Restore(Game& game,Id now,Why why){
        // Each target gets its own identity check, write and readback. Losing
        // a sibling never prevents an attempt on any remaining live target.
        bool complete=true;
        for(unsigned i=0;i<Binding::Count;++i){
            const auto part=static_cast<Binding::Part>(i);
            const auto result=game.RestorePart(plan,group,part);
            if(result!=Outcome::Done){
                Log(now,Action::Frame, result==Outcome::Waiting?Why::ReadFailed:Why::Replaced,
                    atExtra,false,group.original[i],i);
                if(result==Outcome::Waiting)complete=false;
            }
        }
        if(complete){
            Log(now,Action::Restore,why,atExtra,false,group.original[Binding::Saved]);
            atExtra=dirty=false;
            if(!retiring)offer.phase=Desk::Placed;
        }
        return complete;
    }
    template<class Game> void Step(const Scene& s,Game& game){
        const auto now=s.now;
        const bool changed=ticket!=s.ticket||session!=s.session||
            (s.localReady&&(local!=s.local||hub!=s.hub));
        const bool leave=!enabled||s.travel||s.leaving||!s.active||changed;
        if(!table){
            if(!enabled||s.travel||s.leaving||!s.active){*this={};return;}
            if(!s.localReady||!s.ticket||!s.session||s.room==Hub::Unknown)return;
            if(!offer.visit||changed){
                *this={};ticket=s.ticket;session=s.session;hub=s.hub;local=s.local;plan=Plan(s.room);
                offer={++nextVisit,0,0,Desk::Waiting};
            }
            if(offer.phase==Desk::Failed)return;
            const bool readyBefore=offer.phase==Desk::Ready;
            offer.phase=Desk::Waiting;offer.echo=0;
            if(s.busy){Wait(Action::WaitSpawn,Why::Busy,now);return;}
            if(!s.ready){Wait(Action::WaitSpawn,Why::Players,now);return;}
            if(Overlap(plan,s.player,Clearance)||Overlap(plan,s.copy,Clearance)||Overlap(plan,s.peer,Clearance)){
                Wait(Action::WaitClear,Why::Occupied,now);return;
            }
            const bool fresh=s.remote.Current(now);
            // Echo only an affirmative offer. Knowing the other visit's
            // identity while it is busy or blocked does not grant consent.
            const bool consent=fresh&&(s.remote.phase==Desk::Ready||s.remote.Present());
            if(consent)offer.echo=s.remote.visit;
            if(now<next&&(!readyBefore||!Paired(s.remote))){
                if(readyBefore)offer.phase=Desk::Ready;
                else offer.echo=0;
                return;
            }
            if(!game.Bind(plan,group)){offer.echo=0;next=now+250;Wait(Action::WaitBind,Why::Stock,now);return;}
            offer.phase=Desk::Ready;
            if(!consent||!Paired(s.remote)){
                next=now+250;Wait(Action::WaitPeer,Why::Consent,now);return;
            }
            table=game.Spawn(plan.model);created=now;
            Log(now,table?Action::Create:Action::Refuse,table?Why::Clear:Why::ReadFailed,false,true,plan.center);
            if(!table)offer.phase=Desk::Failed;
            next=now+100;waiting=-1;return;
        }
        if(!retiring&&leave)
            Retire(!enabled?Why::Disabled:s.travel?Why::Travel:s.leaving?Why::Left:!s.active?Why::Disconnect:Why::Changed);
        if(!retiring&&s.remote.Current(now)&&
           (s.remote.visit!=offer.echo||(Paired(s.remote)&&s.remote.phase==Desk::Failed)))
            Retire(Why::PeerFailed);
        if(!retiring&&!agreed&&now-created>=5000)Retire(Why::Unconfirmed);
        if(now<next)return;
        next=now+100;
        if(!retiring&&!placed){
            Pose read{};
            const auto result=game.Check(table,model,plan.model,read);
            if(result==Outcome::Waiting){Wait(Action::WaitModel,Why::ReadFailed,now);return;}
            placed=result==Outcome::Done;
            Log(now,placed?Action::Readback:Action::Refuse,placed?Why::Clear:Why::ReadFailed,false,true,read);
            if(!placed)Retire(Why::ReadFailed);
            else offer.phase=Desk::Placed;
        }
        if(!retiring&&(!game.Live(group.bench)||!game.Live(model)))Retire(Why::Changed);
        if(!retiring&&!agreed){
            if(!s.remote.Current(now)||!Paired(s.remote)||!s.remote.Present()){
                Wait(Action::WaitPeer,Why::Placement,now);return;
            }
            agreed=true;Log(now,Action::Agree,Why::Placement);
        }
        // After the signed placement receipts, only a local sample and stock
        // visit state govern switching. A peer position gap is immaterial.
        if(!retiring&&!s.localReady)return;
        if(!retiring||dirty){
            if(game.Live(group.bench)){
                Id state{};
                if(!game.State(plan.bench,state)){Wait(Action::WaitBind,Why::ReadFailed,now);return;}
                if(state!=lastState){lastState=state;Log(now,Action::Visit,Why::Stock,atExtra,atExtra,{},state);}
                if(s.busy||(state!=Sid("wait-for-player")&&state!=Sid("unavailable"))){
                    Wait(Action::WaitBind,Why::Busy,now);return;
                }
            }
            const float here=Distance(s.player,group.original[Binding::Saved]),there=Distance(s.player,plan.approach);
            const bool want=!retiring&&(atExtra?there<2.5f&&there<=here+.18f:there<=2.f&&there+.18f<here);
            if(want&&!atExtra){
                dirty=true;
                if(game.Move(plan,group)){
                    atExtra=true;offer.phase=Desk::UsingExtra;
                    Log(now,Action::Move,Why::Approach,false,true,plan.approach);
                }else{
                    Log(now,Action::Refuse,Why::ReadFailed,false,true);
                    Retire(Why::ReadFailed);
                }
            }
            if(dirty&&(!want||retiring)){
                const auto why=retiring?reason:there>=2.5f?Why::Left:Why::NearOriginal;
                if(!Restore(game,now,why)){
                    if(!retiring)Retire(Why::ReadFailed);
                    return;
                }
            }
        }
        if(retiring){
            next=now+300;
            if(!game.Remove(table,model))return;
            Log(now,Action::Remove,reason);
            table=0;placed=retiring=false;
            if(leave)*this={};
        }
    }
};
inline Control control;
}
