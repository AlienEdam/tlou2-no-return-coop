#pragma once
#include "../src/paired_melee_script.hpp"

namespace shared_melee_tests::fight_draw {
namespace gc=standalone::guest_combat;
namespace ml=standalone::r97_melee;
namespace pm=standalone::paired_melee;
namespace dir=standalone::pair_direction;
namespace root=standalone::enemies::host_root;
namespace motion=standalone::host_motion;
using O=motion::Owner;
using U=std::uint64_t;

// The two M001 positions are stress inputs. Timing and missed draws are injected.
constexpr motion::Pose first{{-73.1024933f,.0435575284f,136.962341f}};
constexpr motion::Pose goal{{-73.7689896f,.0490241572f,136.505249f}};
inline const auto later=motion::Blend(first,goal,.5);
inline const auto second=motion::Blend(first,goal,.75);
enum Observer { Visual, Local, Paired };
struct Scene {
    NavigationActor player{0,18},enemy{2,41282};
    root::Map map{enemy.Address(),55,12,901,97,41282,2,92,enemy.handle.slot};
    ml::VisualPhase phase{map.scope,12,nr_runner::Sid("switchblade-light-attack-1-hit-inf"),map.spawner,
        map.peerId,map.id,71,map.actor,player.Address(),map.generation,18,map.occurrence,false};
    standalone::hits::Scope room{12,13,1,2};
    nr_enemy::View row{};
    gc::ProtectedCopies copies;
    dir::Source action{};
    root::State s;
    U now=1000,frame=29393;
    bool defending{};
    inline static Scene* current{};
    const decltype(ml::visual.edge) savedVisual=ml::visual.edge,savedDefense=ml::defense.edge;
    Scene(){
        current=this;
        ml::visual.edge=[](const auto& p,bool opening){
            root::WindowEdge(current->s,p,false,opening,current->now,current->now*1000);
        };
        ml::defense.edge=[](const auto& p,bool opening){
            root::WindowEdge(current->s,p,true,opening,current->now,current->now*1000);
        };
        ml::visual.Reset();ml::defense.Reset();pm::channel.Reset();
        dir::channel.Connect(0,now);dir::channel.Connect(map.scope,now);
        native::Write(player.Address()+0xc0,phase.playerId);native::Write(map.actor+0xc0,map.id);
        row.key={room.run,room.encounter,6,map.spawner,map.id,map.occurrence};
        row.peerId=map.peerId;row.alive=row.peerAlive=row.paired=true;
        copies.Select(room);copies.Remember(room,row,gc::Identify(map.actor));
        s.body={row.key,map.scope,room.hostBoot,room.guestBoot,map.peerId,map.handle,map.generation};
        action.next=2;
    }
    ~Scene(){
        ml::visual.edge=savedVisual;ml::defense.edge=savedDefense;current=nullptr;
        ml::visual.Reset();ml::defense.Reset();pm::channel.Reset();dir::channel.Connect(0,now);
    }
    void Tick(U ms=16){now+=ms;++frame;}
    void Poll(Observer observer,bool live=true){
        if(observer==Visual){
            auto& window=defending?ml::defense:ml::visual;
            if(live)Check(window.Observe(phase,now),"visual observer verified this episode");
            else window.End(map.scope,phase.episode);
        }else if(observer==Local){
            const auto a=defending?map.id:phase.playerId,b=defending?phase.playerId:map.id;
            gc::Fight opened{};
            gc::ObserveAction(copies,room,player.handle,row,live?phase.name:0,a,b,now,&opened);
            if(opened)root::LocalEdge(s,opened);
            Check(bool(copies.CurrentFight(room,player.handle,now,true))==live,"local fight sampling");
        }else{
            pm::Local local{};local.scope=room;local.version=map.scope;
            const auto fight=copies.CurrentFight(room,player.handle,now,true);
            if(fight&&now-fight.at<=pm::ObservationLife){
                local.actor=native::Resolve(fight.victim.handle);local.generation=fight.victim.handle.generation;
                local.pair={fight.key.spawner,fight.victim.id,fight.hostId,fight.move,fight.key.occurrence,!fight.offensive};
                local.at=fight.at;
                pm::ConfirmGuest(local,fight,player.Address(),now);
            }
            pm::channel.Observe(local);
        }
    }
    void Sample(const dir::Observation& sample){
        root::PhysicalEdges(map.scope,action,sample,now,[&](dir::Target t,dir::Binding binding,bool start,const root::PairWriter* nativeWriter){
            const auto& b=s.body;
            if(t.guestId==b.key.id&&t.hostId==b.peer&&t.occurrence==b.key.occurrence&&
               t.spawner==b.key.spawner&&binding.generation==b.generation&&
               (!binding.handle||binding.handle==b.handle)&&(!binding.book||binding.book==b.key.book))
                root::PhysicalEdge(s,start,now*1000,sample.actors,nativeWriter);
        });
        action.Sample(sample,now);
    }
    void Grant(bool approved,bool restart=false){
        if(restart)Sample({dir::Read::Released});
        Sample({dir::Read::Paired,{map.spawner,map.occurrence,map.id,map.peerId},
                {map.handle,map.generation,row.key.book},
                {map.actor,phase.playerActor,phase.playerId,phase.playerGeneration,phase.name,
                 {301,31},{302,32}}});
        dir::Table offered{action.seat,{}};
        dir::channel.Commit(map.scope,approved?offered:dir::Table{},offered,0,0,0,action.actors);
    }
    motion::Pose Write(U us,bool succeeds=true){
        auto chosen=root::Select(s,frame,O::Ordinary,true,us,us);
        Check(chosen.Ready(),"ordinary target available");
        const bool returning=root::PrepareReturn(s,chosen,us);
        const auto serial=s.render.serial;
        const auto valid=[&]{return s.render.serial==serial&&(!returning||s.timed.pair.Fresh(us));};
        auto write=[&](const auto&,const auto& live){return succeeds&&live();};
        const bool wrote=standalone::ordinary_transition::SubmitHostRoot(map,frame,chosen.pose,valid,write);
        Check(wrote==succeeds,"offline movement write outcome");
        if(wrote&&returning)root::WrittenReturn(s,us);
        return chosen.pose;
    }
    void Select(const char* writer){
        root::PairSource source{};
        const auto owner=root::Observed(s.body,map,now,&source);
        Check(owner==O::Signed&&source.writer==writer,"real observer selection and priority");
        Check(!root::Select(s,frame,*owner,false,now*1000,now*1000,false,source).Ready(),
              "living pair retains the infected");
    }
    void Draw(const motion::Pose& p){s.timed.Draw(frame,now*1000,p,s.render.signedBy);}
    void Release(const motion::Pose& expected){
        Poll(Visual,false);Poll(Local,false);
        dir::channel.Commit(map.scope,{},{},0);
        root::PairSource source{};
        Check(!root::Observed(s.body,map,now,&source),"old confirmation cannot survive END");
        const auto us=now*1000;
        Check(s.stream.Push({goal,1,us,0,static_cast<std::uint32_t>(us)}),"fresh target after release");
        Check(Write(us)==expected&&s.timed.handback.started==unsigned(expected!=goal),
              "ordinary position uses only the last fresh draw of the ending fight");
    }
};

inline void Cadences(){
    unsigned fresh{},expired{},replaced{},grants{};
    for(U step:{8,16,20})for(U periods:{3,4,5,10})for(bool visible:{false,true}){
        auto scene=std::make_unique<Scene>();auto& f=*scene;
        const U end=((32+step-1)/step)*step*periods;
        const bool grant=periods==10;
        const U change=grant?end-2*step:((pm::Interval+step-1)/step)*step;
        U v{},l{},p{},last{};
        f.Poll(Visual,false);f.Poll(Local,false);f.Poll(Paired);
        for(U t=step;t<=end;t+=step){
            f.Tick(step);
            if(t-v>=28){v=t;f.Poll(Visual,t<end);}
            if(t-l>=32){l=t;f.Poll(Local,t<end);}
            if(t-p>=pm::Interval){p=t;f.Poll(Paired);}
            if(!v)continue;
            if(t==end){
                Check(last!=0,"fight supplied a visible draw");
                const bool stale=t-last>motion::FreshUs/1000;
                f.Release(stale?goal:visible?later:first);
                if(visible)++replaced;
                else if(stale)++expired;
                else if(grant)++grants;
                else ++fresh;
                break;
            }
            if(grant)f.Grant(t>=change);
            f.Select(grant&&t>=change?root::Directing:p?root::PairedProtection:root::VisualOwner);
            if(t<change||visible){last=t;f.Draw(t<change?first:later);}
            if(step==16&&end==96&&!visible&&t>=48)
                Check(f.s.timed.handback.drawFrame==29396&&f.s.timed.handback.drawUs==1048000,
                      "48 ms draw survives paired confirmation at 64 ms and missed draws at 64 and 80 ms");
        }
    }
    Check(fresh==8&&grants==3&&expired==1&&replaced==12,"all reviewer timelines and later draws");
    std::puts("PASS r796 B3 28/32/50 ms observers, 8 fresh returns, 3 late grants, 1 expired and 12 replacement draws");
}
inline void Orders(){
    std::array order{Visual,Local,Paired};
    unsigned trials{};
    do{
        for(bool defense:{false,true})for(unsigned stop=1;stop<=3;++stop)for(bool redraw:{false,true})
        for(unsigned next:{0u,1u,2u}){
            auto scene=std::make_unique<Scene>();auto& f=*scene;
            f.defending=defense;
            const auto window=defense?root::DefenseOwner:root::VisualOwner;
            // Prime both inputs so even a paired poll in first place can confirm.
            f.Poll(Visual);f.Poll(Local);f.Select(window);f.Draw(first);
            bool paired=false;
            for(unsigned i=0;i<stop;++i){
                f.Tick();f.Poll(order[i]);paired=paired||order[i]==Paired;
                f.Select(paired?root::PairedProtection:window);
                Check(f.s.timed.handback.drawFrame==29393,"confirmations preserve the original display time");
            }
            if(redraw){f.Tick();f.Select(paired?root::PairedProtection:window);f.Draw(later);}
            f.Tick();
            if(next){
                // A new episode of exactly the same move and actors. No ordinary
                // selection between the two. The old observer and END can be late.
                const auto prior=f.phase.episode++;
                f.Poll(Local,false);f.Poll(Visual);f.Select(window);
                Check(!f.s.timed.handback.drawFrame,"new visual episode retires the prior rig immediately");
                f.Poll(Local);f.Poll(Paired);f.Select(root::PairedProtection);
                if(next==2)f.Draw(second);
                (defense?ml::defense:ml::visual).End(f.map.scope,prior);
                f.Tick();f.Select(root::PairedProtection);f.Tick();
            }
            f.Release(next==2?second:next?goal:redraw?later:first);
            ++trials;
        }
    }while(std::next_permutation(order.begin(),order.end()));
    Check(trials==216,"six orders, both directions, all three cuts, before and after a draw, three outcomes");
    std::puts("PASS r796 B3 216 observer orders and release points with unseen and visible next fights");
}
inline void Changes(){
    std::array order{Visual,Local,Paired};
    do{
        auto scene=std::make_unique<Scene>();auto& f=*scene;
        bool seen{},known{},confirmed{};
        for(auto event:order){
            f.Tick();f.Poll(event);
            if(event==Local)known=true;
            if(event==Paired)confirmed=known&&seen;
            if(event==Visual)seen=true;
            if(seen){
                f.Select(confirmed?root::PairedProtection:root::VisualOwner);
                if(event==Visual)f.Draw(first);
            }else Check(!root::Observed(f.s.body,f.map,f.now,nullptr),"an early poll cannot grant ownership");
        }
        f.Tick();f.Poll(Paired);f.Select(root::PairedProtection);
        const auto prior=f.copies.CurrentFight(f.room,f.player.handle,f.now,true);
        f.copies.ForgetFight();f.Poll(Paired);f.Select(root::VisualOwner);
        f.Tick();f.Poll(Local);f.Poll(Paired);f.Select(root::PairedProtection);
        Check(f.copies.CurrentFight(f.room,f.player.handle,f.now,true).episode!=prior.episode,
              "local counter restarted while the visual episode stayed open");
        f.Tick();f.Release(first);
    }while(std::next_permutation(order.begin(),order.end()));

    // Exercise the three actual writers too, including a grant that precedes
    // the visual sample and a confirmation that disappears between draws.
    enum Writer { Window, Confirmation, Grant };
    std::array writers{Window,Confirmation,Grant};
    do{
        for(bool redraw:{false,true})for(unsigned next:{0u,1u,2u}){
            auto scene=std::make_unique<Scene>();auto& f=*scene;
            f.Poll(Local);
            for(unsigned i=0;i<writers.size();++i){
                const auto w=writers[i];
                f.Tick();f.Grant(w==Grant);
                if(i||w!=Grant)f.Poll(Visual);
                if(w==Confirmation)f.Poll(Paired);
                if(w==Window)pm::channel.Observe({});
                f.Select(w==Grant?root::Directing:w==Window?root::VisualOwner:root::PairedProtection);
                if(!i)f.Draw(first);
                Check(f.s.timed.handback.drawFrame==29394,"one draw across approval and confirmation changes");
            }
            if(redraw){f.Tick();f.Grant(true);f.Select(root::Directing);f.Draw(later);}
            f.Tick();
            if(next){
                f.Grant(true,true);f.Select(root::Directing);
                Check(!f.s.timed.handback.drawFrame,"new action invalidates the old draw during a lingering visual");
                if(next==2)f.Draw(second);
                f.Tick();
            }
            f.Release(next==2?second:next?goal:redraw?later:first);
        }
    }while(std::next_permutation(writers.begin(),writers.end()));
    for(bool different:{false,true}){
        auto scene=std::make_unique<Scene>();auto& f=*scene;
        f.Grant(false);f.Poll(Visual);f.Select(root::VisualOwner);f.Draw(first);
        f.Tick();f.Poll(Visual,false);f.Grant(true,different);f.Select(root::Directing);
        f.Tick();f.Release(different?goal:first);
    }
    {
        auto scene=std::make_unique<Scene>();auto& f=*scene;
        f.Poll(Visual);f.Select(root::VisualOwner);f.Draw(first);
        f.Poll(Visual,false);f.action.next=f.phase.episode-1;
        f.Grant(true);f.Select(root::Directing);
        Check(f.action.seat.claim.number==f.phase.episode&&!f.s.timed.handback.drawFrame,
              "equal numbers from unrelated actions are not evidence of one fight");
        f.Tick();f.Release(goal);
    }
    for(unsigned change=0;change<7;++change){
        auto scene=std::make_unique<Scene>();auto& f=*scene;
        f.Grant(true);f.Select(root::Directing);f.Draw(first);
        if(change==0)++f.phase.playerId;
        if(change==1)++f.phase.playerActor;
        if(change==2)++f.phase.playerGeneration;
        if(change==3)++f.map.actor;
        if(change==4)++f.map.generation;
        if(change==5)++f.map.peerId;
        if(change==6)++f.map.occurrence;
        f.Grant(true);f.Select(root::Directing);
        Check(!f.s.timed.handback.drawFrame,"same-frame change of physical identity cannot reuse a number");
    }
    {
        auto scene=std::make_unique<Scene>();auto& f=*scene;
        f.Grant(true);f.Select(root::Directing);f.Draw(first);
        f.Tick();++f.phase.name;f.Grant(true);f.Select(root::Directing);
        f.Tick();f.Release(first); // A continuing allocation may advance to another move.
    }
    {
        auto scene=std::make_unique<Scene>();auto& f=*scene;
        f.Poll(Visual);f.Select(root::VisualOwner);f.Draw(first);
        f.Poll(Visual,false);f.defending=true;f.Poll(Visual);f.Select(root::DefenseOwner);
        f.Tick();f.Release(goal);
    }
    std::puts("PASS r796 B3 cold observer orders, grant permutations, equal numbers, changed participants and late approval");
}
inline void Run(){
    const auto matched=standalone::enemies::matchedTiming.exchange(true);
    Cadences();Orders();Changes();
    standalone::enemies::matchedTiming=matched;
}
}
