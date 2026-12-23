#pragma once
#include "../src/dog_presentation.hpp"
#include "../src/wave_templates.hpp"
namespace dog_tests {
using Id=std::uint64_t;
namespace d=standalone::dog;
namespace ob=standalone::ordinary_binding;
namespace hm=standalone::host_motion;
struct Case {
    Id id;unsigned wave,slot,host,guest,unsupported,notice,issued,dead;
};
constexpr std::array<Case,4> cases{{
    {16159076842714224190ULL,1,6,452176,671232,663,262047937,262047953,262047984},
    {16159077942225852401ULL,1,12,452245,671333,390,262030593,0,262030515},
    {16159074643690967768ULL,3,30,548269,779586,754,262338687,262338765,262338781},
    {16159075743202595979ULL,3,36,548362,779691,23,262290875,262290921,262290937}
}};
void Native(Id,unsigned,unsigned,unsigned);
inline void Admission(){
    namespace w=standalone::wave_spawns;
    for(auto sid:{d::Armored,d::Plain})Check(w::WaveTemplate(sid)&&!w::HumanWaveTemplate(sid),"neither dog enters the human wait");
    unsigned rejected{};
    for(unsigned i=0;i<cases.size();++i){
        const auto& c=cases[i];
        unsigned rig{};
        for(unsigned n=0;n<c.unsupported;++n)
            rejected+=ob::Admit(0,[]{return true;},[]{return ob::Probe{ob::Read::Other};},rig)==ob::Decision::Unsupported;
        const auto accept=[] {return ob::Probe{ob::Read::Dog,42};};
        Check(ob::Admit(0,[]{return true;},accept,rig)==ob::Decision::First&&rig==42,"dog ordinary admission");
        Check(ob::Admit(43,[]{return true;},accept,rig)==ob::Decision::RigChanged,"dog rig replacement");
        Check(ob::Admit(42,[]{return true;},[]{return ob::Probe{ob::Read::MissingRig};},rig)==ob::Decision::HoldRig,"dog missing rig");
        Native(c.id,i,c.host,c.guest);
    }
    Check(rejected==1830,"all archived family refusals");
    nr_enemy::View v{};v.slot=111;v.key={5,1,22,d::Plain,75,0};v.peerId=90;v.alive=v.paired=v.peerAlive=true;
    d::Probe p{};auto& l=p.life;
    l.key=v.key;l.peer=v.peerId;l.room={1,2,5,1,22};l.scope=22;l.actor=5;l.handle=6;l.look=7;l.generation=8;
    l.table=17;l.type=18;l.component=19;l.visible=42;l.rig={42,7,72};p.readable=p.typed=p.healthy=p.stable=true;
    const auto t=d::Publish(v,p);
    Check(t&&d::Get(t).token==t,"synthetic plain dog");
    for(unsigned i=0;i<13;++i){
        auto test=p;auto view=v;
        switch(i){
        case 0:test.known=true;break;case 1:test.typed=false;break;case 2:test.player=true;break;
        case 3:test.healthy=false;break;case 4:test.stable=false;break;case 5:view.friendly=true;break;
        case 6:view.peerKilled=true;break;case 7:view.paired=false;break;case 8:test.life.visible=0;break;
        case 9:test.life.key.spawner=view.key.spawner=d::Plain+1;break;case 10:test.readable=false;break;
        case 11:++test.life.peer;break;case 12:view.guestDeathReported=true;break;
        }
        Check(test.Result(view)!=d::Verified,"a partial identity never qualifies as a dog");
    }
    ++l.generation;
    Check(!d::Publish(v,p)&&!d::Get(t).token,"same ID, new generation withdraws permission");
}
inline void Ownership(){
    hm::History roots;
    hm::Pose first{},last{};last.position[0]=10;
    d::Pairing p{};
    Check(!p.Select(roots,1,200,120,180).Ready(),"frame alone");
    Check(roots.Push({first,4,100,0,100})&&roots.Push({last,5,200,0,200})&&!roots.Push({first,4,202,0,180}),"ordered dog roots");
    Check(!p.Select(roots,1,200,0,0).Ready()&&!p.Select(roots,1,200,120,0).Ready()&&
          !p.Select(roots,1,200,99,170).Ready()&&!p.Select(roots,1,200,201,170).Ready(),"no one-sided extrapolation");
    Check(p.Select(roots,1,200,150,160).pose.position[0]==5&&!p.Select(roots,1,200+hm::FreshUs+1,150,160).Ready(),"matched and stale draw");
    p.fallbackFrame=1;
    Check(!p.Select(roots,1,200,150,160).Ready(),"a fallback writer excludes animation placement");
    auto state=std::make_unique<standalone::enemies::host_root::State>();
    state->body.dog={0,1};
    for(auto owner:{hm::Owner::Signed,hm::Owner::Reaction,hm::Owner::Attached,hm::Owner::Physics,hm::Owner::Unknown,hm::Owner::Dead}){
        state->stream=roots;state->canine={};state->canine.submitted=1;
        const auto select=[&](hm::Owner who,Id now,unsigned capture,Id arrival){
            return standalone::enemies::host_root::Select(*state,2,who,true,now,now,false,nullptr,capture,arrival);
        };
        Check(!select(owner,210,150,160).Ready()&&!state->canine.Owns(1)&&!select(hm::Owner::Ordinary,220,150,160).Ready(),
              "protected owner revokes both streams");
        Check(state->stream.Push({first,8,230,0,230})&&!select(hm::Owner::Ordinary,240,230,160).Ready()&&
              select(hm::Owner::Ordinary,240,230,235).Ready(),"a new root also needs a new frame");
    }
}
struct Scene : host_hit_fixture::Roster {
    std::array<unsigned,4> requests{},hp{80,80,80,80};
    std::array<bool,4> dead{};
    unsigned Index(Id id)const{
        for(unsigned i=0;i<cases.size();++i)if(cases[i].id==id)return i;
        throw std::runtime_error("unexpected dog ID");
    }
    ej::EnemyReading ReadEnemy(Id id)const{
        const auto i=Index(id);
        auto r=reading;r.alive=!dead[i];r.killed=dead[i];r.health=float(hp[i]);return r;
    }
    ej::EnemyReading ReadEnemyLife(Id id)const{return ReadEnemy(id);}
    bool Die(Id id){++requests[Index(id)];return true;}
};
inline void Deaths(){
    auto h=std::make_unique<ej::EnemyBook>(),g=std::make_unique<ej::EnemyBook>();
    Scene host,guest;
    const auto poll=[](ej::EnemyBook& b,Scene& s,Id now){s.now=now;b.AfterStandaloneFrame(s,ej::VmCallSite,1);};
    const auto start=[&](ej::EnemyBook& b,Scene& s,ej::Role role){
        b.Configure(role,true,ej::EnemyFollow::Off);b.HostAuthority(true);b.Link(5,true);b.EnterStandaloneEncounter();
        for(const auto& c:cases)b.Spawned(d::Armored,c.slot,c.id,262000000);
        poll(b,s,262000100);
    };
    start(*h,host,ej::Role::Host);start(*g,guest,ej::Role::Join);
    const auto send=[&](Id time){
        ej::EnemyPage page{};
        Check(h->Build(time,true,6554525659656740903ULL,7963553238260275870ULL,page)&&page.count==4,"four recorded births");
        // Dirty lives are transmitted first. A death can reorder the page.
        std::array<bool,4> seen{};
        for(unsigned j=0;j<page.count;++j){
            const auto& e=page.entries[j];
            const auto i=e.occurrence;
            Check(i<cases.size()&&!seen[i]&&e.spawner==d::Armored&&e.id==cases[i].id&&e.location==cases[i].slot,
                "dog ordinal and spawn slot");
            seen[i]=true;
        }
        g->Receive(page,time);g->Receive(page,time);
    };
    send(262000200);poll(*g,guest,262000400);
    for(unsigned i:{1u,0u,3u,2u}){
        const auto& c=cases[i];
        if(i==1){guest.hp[i]=0;guest.dead[i]=true;poll(*g,guest,c.dead);} // guest shot 5
        if(i==2){guest.hp[i]=host.hp[i]=42;poll(*g,guest,262334906);} // host bullet 21
        host.hp[i]=0;host.dead[i]=true;poll(*h,host,c.notice);send(c.notice);
        if(c.issued){
            poll(*g,guest,c.issued);
            guest.hp[i]=0;guest.dead[i]=true;poll(*g,guest,c.dead);
        }
        poll(*g,guest,c.notice+1000);
        Check(g->Local(c.id).killed&&guest.requests[i]==unsigned(c.issued!=0),"delayed death and repeated page settle once");
    }
    Check(guest.requests==std::array<unsigned,4>{1,0,1,1},"three guest requests and one local-first death");
}
inline void Run(){
    Admission();Ownership();Deaths();
    std::cout<<"PASS r779 four armored dog command jobs, paired root ownership, fallback and death settlement\n";
}
}
