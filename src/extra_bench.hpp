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
    Pose original{},approach{},center{},model{},locator{};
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
    // Both rooms run the same tools animation in locator 1's basis.
    // Match the spawned tabletop, not the player's inward-facing stand point.
    p.locator=p.center;
    p.locator.v[0]-=c*.955167f-s*.451103f;
    p.locator.v[1]-=.004982f;
    p.locator.v[2]+=s*.955167f+c*.451103f;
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
enum class Action { WaitSpawn,WaitClear,Create,Readback,Move,Restore,Remove,Refuse,Partner,Visit,WaitBind,WaitModel,Frame,Relocate,Arrival,Unload,Pending,Fallback };
enum class Why { Local,Occupied,Clear,Approach,NearOriginal,Left,Disabled,Changed,ReadFailed,Stock,Remote,Busy,Travel,Replaced,Spawn,NoFloor,Width,Physics,Package,Body,Room,NoTable,Ambiguous,Expired,Disconnect };
inline constexpr const char* Actions[]{"wait-spawn","wait-clear","spawn","placement","move","restore","remove","refused","partner","visit","wait-bind","wait-model","restore-frame","relocate","arrival","unload","restore-pending","fallback"};
inline constexpr const char* Reasons[]{"local-body","occupied","clear","approach","near-original","left","disabled","changed","read-failed","stock","remote","busy","travel","replaced","spawn-overlap","no-clear-floor","capsule-width","physics-query","package","body-changed","room-entry","no-table","ambiguous","expired","disconnect"};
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
inline constexpr float Clearance=.60f;
struct Scene {
    Id now{},hub{};
    mem::Handle local{};
    Pose player{};
    bool leaving{},busy{},travel{},localReady{},connected{};
    float measured{};
    float Radius()const{return measured>0&&std::isfinite(measured)?measured:Clearance;}
    Hub room{};
};
// Borrow only an idle stock light group. Remember its actual frame so the
// interaction cannot snapshot the partner's lighting as a new home.
struct Lighting {
    Token bench{},parent{};
    Pose home{},goal{};
    bool shifted{},requested{},extra{},releasing{};
    Id next{};
    // The bench owns the event. Only the original parent owns the saved pose.
    template<class Stock> bool Release(const Stock& stock,Id now){
        if(!bench)return true;
        if(!stock.Live(bench)){
            if(!stock.Gone(bench))return false;
            *this={};return true;
        }
        if(parent&&!stock.Live(parent)){
            if(!stock.Gone(parent))return false;
            parent={};shifted=false;
        }
        if(requested){
            Id on{};
            if(!stock.LampIdle(*this)||!stock.LampState(*this,on)||on>1)return false;
            if(on||!releasing){
                if(releasing&&now<next)return false;
                if(!stock.LampEvent(*this,false))return false;
                releasing=true;next=now+500;
                return false;
            }
            requested=false;
        }
        if(shifted&&!stock.RestoreLampPose(*this))return false;
        *this={};next=now+250;return true;
    }
};
// On exit only the bench's off request survives. Each hideout has its own
// bench, so a visit to the other one cannot consume the request.
struct LampReturns {
    struct Pending {Token bench{};Id retry{};};
    Pending theater{},aquarium{};
    Pending& For(Id hub){return hub==native_join::TheaterTask?theater:aquarium;}
    template<class Stock> bool Update(Id previous,Id current,const Scene& s,Lighting& light,const Stock& stock){
        if(!current){
            if(light.requested&&(previous==native_join::TheaterTask||previous==native_join::AquariumTask))
                For(previous)={light.bench,light.releasing?light.next:0};
            light={};
            return false;
        }
        if(current!=native_join::TheaterTask&&current!=native_join::AquariumTask)return false;
        auto& pending=For(current);
        if(!pending.bench)return true;
        if(!s.localReady||s.hub!=current||s.leaving||s.travel||s.busy)return false;
        Lighting off{};
        off.bench=pending.bench;off.requested=true;
        off.releasing=pending.retry!=0;off.next=pending.retry;
        if(!off.Release(stock,s.now)){
            pending.retry=off.next;
            return false;
        }
        pending={};
        return true;
    }
};
struct Binding {
    Token bench{},tools{},lights{},kit{};
    Id toolId{},lightId{};
    enum Part { Spawner, Saved, Interaction, Tools, Lights, Count };
    std::array<Pose,Count> original{};
};
// An unload ends frame ownership. Keep only one outstanding kit until
// absence is confirmed, even if its spawn has not resolved to a body yet.
struct Retirement {
    Id hub{},id{},retry{};
    Token kit{};
    Layout plan{};
    Binding pending{};
};
struct Control {
    Retirement retired{};
    Layout plan{};
    Id hub{},table{},next{},lastState{},created{};
    Token model{},kit{};
    Id kitId{};
    Binding group{};
    bool atExtra{},dirty{},placed{},restoring{},requireApproach{},connected{},fallback{};
    bool cleanupRoomReady{};
    Id waitingHub{};
    Why pendingWhy{};
    int waiting=-1,target=-1;
    void Log(Id now,Action action,Why why,bool from=false,bool to=false,Pose point={},Id state=0)const{
        journal.Add({now,hub,state,action,why,from,to,point});
    }
    void Wait(Action a,Why why,Id now){
        const int key=int(a)*64+int(why);
        if(waiting!=key){Log(now,a,why);waiting=key;}
    }
    // The existing bench page gives us both world poses. Require agreement
    // between the player and the weapon before allowing a separate display.
    template<class Game> bool Display(Id room,const Pose& body,const Pose& weapon,bool busy,Id now,bool& separate,Game& game){
        separate=false;
        if(!enabled)return true;
        if(!hub||hub!=room)return false;
        const float a=Distance(body,plan.approach),b=Distance(body,plan.original);
        const float x=Distance(weapon,plan.center),y=Distance(weapon,plan.original);
        const bool extra=a+.1f<b&&a<1.6f&&x<2.f;
        const bool original=b+.1f<a&&b<1.6f&&y<2.2f&&y<x;
        Pose read{};
        // A leftover kit still blocks spawning. Only a freshly verified
        // original interaction may display while that kit is outstanding.
        if(retired.id&&(!cleanupRoomReady||retired.pending.bench||!original||
           !game.OriginalReady(plan,retired.id)))return false;
        const bool show=original||(extra&&placed&&game.Check(table,model,plan.model,read)==Outcome::Done);
        const int pair=4*int(show)+2*int(atExtra)+int(extra);
        if(pair!=target){
            Log(now,Action::Partner,show?Why::Remote:extra?Why::NoTable:Why::Ambiguous,atExtra,extra,weapon);
            target=pair;
        }
        separate=show&&busy&&!restoring&&atExtra!=extra;
        return show;
    }
    // The dictionary covers menu ownership. Stock state also covers the
    // interval before it opens and the exit animation after it clears.
    template<class Game> bool Idle(Game& game,const Scene& s){
        if(s.busy){Wait(Action::WaitBind,Why::Busy,s.now);return false;}
        if(!game.Live(group.bench)){
            if(dirty&&game.Gone(group.bench))return true; // surviving siblings only
            Wait(Action::WaitBind,Why::ReadFailed,s.now);return false;
        }
        Id state{};
        if(!game.State(plan.bench,state)){Wait(Action::WaitBind,Why::ReadFailed,s.now);return false;}
        if(state!=lastState){lastState=state;Log(s.now,Action::Visit,Why::Stock,atExtra,atExtra,{},state);}
        if(state!=Sid("wait-for-player")&&state!=Sid("unavailable")){
            Wait(Action::WaitBind,Why::Busy,s.now);return false;
        }
        waiting=-1;return true;
    }
    template<class Game> bool Restore(Game& game,const Scene& s,Why why){
        if(!restoring){
            restoring=true;pendingWhy=why;
            Log(s.now,Action::Pending,why,atExtra,false);
        }
        if(!Idle(game,s))return false;
        const auto now=s.now;
        // Never return the interaction to the original desk with the kit
        // still selected. Other frames can be restored independently.
        bool complete=true;
        for(auto part:{Binding::Tools,Binding::Spawner,Binding::Saved,Binding::Interaction,Binding::Lights}){
            const unsigned i=part;
            const auto result=game.RestorePart(plan,group,part);
            if(result!=Outcome::Done){
                Log(now,Action::Frame, result==Outcome::Waiting?Why::ReadFailed:Why::Replaced,
                    atExtra,false,group.original[i],i);
                if(result==Outcome::Waiting){
                    if(part==Binding::Tools)return false;
                    complete=false;
                }
            }
        }
        // Frame setters may run stock script synchronously.
        if(complete&&!game.StockSelected(group))return false;
        if(complete){
            Log(now,Action::Restore,pendingWhy,atExtra,false,group.original[Binding::Saved]);
            atExtra=dirty=false;
            restoring=false;
        }
        return complete;
    }
    template<class Game> bool Retire(const Scene& s,Game& game){
        if(!retired.id)return true;
        if(s.busy||s.now<retired.retry)return false;
        retired.retry=s.now+300;
        if(retired.pending.bench){
            if(!game.Gone(retired.pending.bench)){
                // Only a verified return to the very same bench permits
                // finishing a switch interrupted by room departure.
                if(!enabled||s.leaving||s.travel||!s.localReady||s.hub!=retired.hub||
                   !game.Live(retired.pending.bench))return false;
                Control old;
                old.hub=retired.hub;old.plan=retired.plan;old.group=retired.pending;
                old.atExtra=old.dirty=true;
                if(!old.Restore(game,s,Why::Left))return false;
            }
            retired.pending={};
        }
        if(!game.RetireKit(retired.plan,retired.id,retired.kit))return false;
        retired={};return true;
    }
    template<class Game> void Step(const Scene& s,Game& game){
        const auto now=s.now;
        if(!enabled||s.leaving||(s.localReady&&hub&&s.hub!=hub)){
            // Capture may already have cleared the menu watch on exit.
            // Never write to the old room, even on a pending retry.
            const auto why=enabled?Why::Left:Why::Disabled;
            if(kitId)retired={hub,kitId,0,kit,plan,dirty?group:Binding{}};
            Retire(s,game);
            if(table&&model&&game.Live(model)&&game.Remove(table,model))Log(now,Action::Remove,why);
            if(hub)Log(now,Action::Unload,why,atExtra,false,{},dirty);
            const auto pending=retired;
            *this={};retired=pending;return;
        }
        if(!Retire(s,game)){
            cleanupRoomReady=s.localReady&&!s.travel&&s.hub&&s.room!=Hub::Unknown;
            if(cleanupRoomReady&&!hub){hub=s.hub;plan=Plan(s.room);}
            return;
        }
        const bool disconnected=connected&&!s.connected;
        connected=s.connected;
        if(!hub){
            if(!s.localReady){
                if(s.hub&&s.room!=Hub::Unknown&&waitingHub!=s.hub){
                    waitingHub=s.hub;
                    journal.Add({now,s.hub,0,Action::WaitSpawn,Why::Local});
                }
                return;
            }
            hub=s.hub;plan=Plan(s.room);
        }
        if(!plan.bench)return;
        // A falling connection edge is independent of stale peer samples.
        // Process it before throttling, even during a body or travel gap.
        if((s.travel||disconnected)&&dirty)requireApproach=true;
        if(s.travel||disconnected||restoring){
            if(dirty)Restore(game,s,disconnected?Why::Disconnect:s.travel?Why::Travel:pendingWhy);
            return;
        }
        if(!s.localReady){Wait(Action::WaitSpawn,Why::Local,now);return;}
        if(now<next)return;
        next=now+100;
        if(!table){
            if(!s.measured&&!fallback)Log(now,Action::Fallback,Why::Width);
            fallback=!s.measured;
            if(Overlap(plan,s.player,s.Radius())){Wait(Action::WaitClear,Why::Occupied,now);return;}
            if(!game.Ready()){Wait(Action::WaitSpawn,Why::Package,now);return;}
            table=game.Spawn(plan.model);created=now;
            Log(now,table?Action::Create:Action::Refuse,table?Why::Clear:Why::ReadFailed,false,true,plan.center);
            waiting=-1;return;
        }
        if(!placed||!game.Live(model)){
            Pose read{};
            const auto result=game.Check(table,model,plan.model,read);
            placed=result==Outcome::Done;
            if(!placed){
                if(dirty&&!Restore(game,s,Why::Changed))return;
                Wait(Action::WaitModel,Why::ReadFailed,now);
                if(result==Outcome::Refused&&(model||now-created>=2000)&&game.Remove(table,model)){table=0;model={};}
                return;
            }
            Log(now,Action::Readback,Why::Clear,false,true,read);
        }
        // Each desk keeps its tools. Only the script's selected ID changes.
        if(!s.busy&&!dirty&&!game.Furnish(plan,kitId,kit)){
            Wait(Action::WaitBind,Why::Stock,now);return;
        }
        const float here=Distance(s.player,plan.original),there=Distance(s.player,plan.approach);
        const bool want=atExtra?there<2.5f&&there<=here+.18f:there<=2.f&&there+.18f<here;
        if(!want)requireApproach=false;
        if(requireApproach||(!want&&!dirty))return;
        if(!want){Restore(game,s,there>=2.5f?Why::Left:Why::NearOriginal);return;}
        if(dirty&&(!game.Live(group.bench)||!game.Live(kit))){Restore(game,s,Why::Changed);return;}
        if(atExtra)return;
        if(s.busy){Wait(Action::WaitBind,Why::Busy,now);return;}
        if(!game.Bind(plan,group,kitId)){Wait(Action::WaitBind,Why::Stock,now);return;}
        group.kit=kit;
        if(!Idle(game,s))return;
        dirty=true;
        if(game.Move(plan,group)){
            atExtra=true;Log(now,Action::Move,Why::Approach,false,true,plan.locator);
        }else{
            Log(now,Action::Refuse,Why::ReadFailed,false,true);
            Restore(game,s,Why::ReadFailed);
        }
    }
};
inline Control control;
}
