#pragma once
#include <set>
#include <map>

namespace hunted_birth_tests {
namespace w=standalone::wave_spawns;
namespace en=standalone::enemies;
using Id=w::Id;
struct Row {
    w::Birth birth{};w::Signature type{};
    Id stock{},generation{},at{},mismatch{},guest{};bool dead{};
};
struct Scene : host_hit_fixture::Roster {
    std::map<Id,w::Point> points;
    std::set<Id> dead;
    unsigned calls{};
    Id WaveActor(Id)const{return 0;}
    ej::EnemyReading ReadEnemy(Id id)const{
        if(dead.contains(id))return {false,true};
        const auto& p=points.at(id);return {true,false,true,p[0],p[1],p[2],100};
    }
    ej::EnemyReading ReadEnemyLife(Id id)const{return ReadEnemy(id);}
    template<class Gate> ej::DeathAttempt MirrorPeerDeath(Id id,Id,const ej::DeathAction& previous,Gate current){
        return ej::SettlePeerDeath(previous,[&]{return ej::DeathReading{ej::MeleeAtDeath::Free,{id,0,0,0,1,0}};},
            [](const auto&){return false;},[&]{Check(dead.insert(id).second,"one synthetic native kill per verified body");++calls;return true;},current);
    }
};
inline void Frame(ej::EnemyBook& book,Scene& scene,Id now){scene.now=now;book.AfterStandaloneFrame(scene,ej::VmCallSite,1);}
inline std::unique_ptr<NavigationActor> MakeActor(const Row& row,Id id,unsigned generation){
    auto a=std::make_unique<NavigationActor>(row.birth.slot,generation);
    const auto actor=a->Address();
    native::Write(actor,en::base+row.type.npcClass);native::Write(actor+0xc0,id);
    native::Write(actor+0x48,row.type.sourceId);native::Write(actor+0x3da0,Id{1});native::Write(actor+0x3d98,row.type.archetype);
    nr_enemy::pose::NativePose pose{};std::copy_n(row.birth.point.begin(),3,pose.position.begin());
    pose.position[3]=1;pose.rotation={0,0,0,1};native::Write(actor+0x130,pose);
    return a;
}
struct RecoveringIndex {
    Id id{},slot{},actor{};unsigned calls{};
    Id WaveActor(Id requested){
        if(requested!=id)return 0;
        ++calls;native::Write(slot+8,actor);return actor;
    }
};
struct Constructor {
    const Row& row;Id actor;unsigned calls{};
    static Id* __fastcall Spawn(Id* out,Id n,const Id* args,void* context){
        auto& c=*static_cast<Constructor*>(context);
        Check(n==5&&args[0]==c.row.birth.spawner&&args[1]==c.row.birth.location&&!c.calls++,"one signed constructor");
        *out=c.actor;return out;
    }
};
inline void Replay(const std::filesystem::path& input,const std::filesystem::path& output){
    std::ifstream in(input);w::Scope captured{};std::vector<Row> rows;
    in>>captured.host>>captured.guest>>captured.run>>captured.encounter;
    for(Row r;in>>r.birth.slot>>r.birth.spawner>>r.birth.occurrence>>r.birth.location>>r.birth.hostId
        >>r.type.npcClass>>r.type.sourceId>>r.type.archetype>>r.birth.point[0]>>r.birth.point[1]>>r.birth.point[2]
        >>r.stock>>r.generation>>r.at>>r.mismatch>>r.guest>>r.dead;){r.birth.hasPoint=true;rows.push_back(r);}
    Check(in.eof()&&rows.size()==9&&std::count_if(rows.begin(),rows.end(),[](auto& r){return !r.guest;})==5,
          "verified archive supplies nine births, five missing bindings and four controls");
    // A constructor can be admitted only once after positive evidence that a reservation is obsolete.
    const auto& first=rows.front();const auto& birth=first.birth;
    w::Message signedBirth{captured,birth,1,false,true,false,first.type};
    const w::LocalBody original{birth.hostId,512,7,1024};
    for(bool terminal:{false,true}){
        auto ledger=std::make_unique<w::Ledger>();ledger->Link(captured,false,true);
        Check(ledger->RememberEarly(captured,birth.spawner,original,50,&birth.point,&birth.point,1)&&
            ledger->Receive(signedBirth,100,true),"open signed occurrence with an exact stock reservation");
        const auto choice=ledger->Peek(captured);
        Check(ledger->ReserveExact(captured,birth)==original&&ledger->ReleaseExact(captured,choice,original),"release only the reserved body");
        if(terminal){
            auto end=signedBirth;end.terminal=true;
            Check(ledger->Receive(end,105)&&ledger->Receive(signedBirth,106)&&!ledger->BeginConstructor(captured,birth,true),
                "a terminal before repair closes the slot through a repeated live birth");
        }else{
            Check(!ledger->BeginConstructor(captured,birth,false)&&ledger->BeginConstructor(captured,birth,true)&&
                !ledger->BeginConstructor(captured,birth,true),"fresh host gates the one replacement, including reentry");
            ledger->EndConstructor(captured,birth,false);
            Check(!ledger->BeginConstructor(captured,birth,true),"a failed replacement gets no second native attempt");
        }
    }
    en::base=reinterpret_cast<Id>(GetModuleHandleW(nullptr));standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    std::array<Id,12> manager{};Id managerPtr=reinterpret_cast<Id>(manager.data());
    native::game=reinterpret_cast<Id>(&managerPtr)-(0x4250bb0+sizeof(void*));
    std::ofstream report(output);report<<"[";
    bool comma=false;Id previousEnd{};
    for(bool swap:{false,true})for(unsigned factor:{1u,2u}){
        auto room=captured;if(swap)std::swap(room.host,room.guest);
        auto host=std::make_unique<ej::EnemyBook>();Scene h,g;
        en::Clear();en::Configure(false);en::book.HostAuthority(true);
        host->Configure(ej::Role::Host,true,ej::EnemyFollow::Off);host->HostAuthority(true);
        for(auto* book:{host.get(),&en::book}){book->Link(room.run,true);book->EnterStandaloneEncounter();}
        en::waveOrders.Link(room,false,true);
        // GuestWave reads the process clock. Keep each new encounter past every polling tick of the previous fixture.
        const auto start=GetTickCount64();if(start<previousEnd)Sleep(static_cast<DWORD>(previousEnd-start));
        const auto now=GetTickCount64();previousEnd=now+1800;nr_enemy::Link link{room.host,room.guest,room.run,room.encounter,now,true,false,true};
        en::channel.LinkState(link);
        standalone::encounter_scaling::effective.Set({factor,factor,factor,factor,float(factor)},now+10000);
        for(const auto& r:rows){
            const auto& b=r.birth;h.points[b.hostId]=b.point;
            auto k=host->NaturalSpawn(b.spawner).key;
            Check(k.occurrence==b.occurrence&&host->RecordSpawn(k,b.location,b.hostId,ej::WaveSpawnRecipe,false,now-500),"host occurrence from archived table");
        }
        auto exchange=[&](ej::EnemyBook& from,ej::EnemyBook& to,Id time,bool localHost){
            ej::EnemyPage p;
            Check(from.Build(time,true,localHost?room.host:room.guest,localHost?room.guest:room.host,p)&&p.count==9,"all nine roster slots");
            to.Receive(p,time);to.Receive(p,time);
        };
        Frame(*host,h,now-450);exchange(*host,en::book,now-400,true);
        std::vector<std::unique_ptr<NavigationActor>> actors;
        unsigned missing{},replacements{};
        for(const auto& r:rows){
            const auto& b=r.birth;auto& frame=manager[9];frame=1000+b.slot*4;
            unsigned generation=r.generation?static_cast<unsigned>(r.generation):100+b.slot;
            w::Message msg{room,b,static_cast<std::uint16_t>(rows.size()),false,true,false,r.type};
            // Keep the observed stock ID, generation and recorded wait. Only the later recovery is modeled.
            const auto ctorAt=r.mismatch&&r.at?now-(r.mismatch-r.at)-2000:now-3000;
            auto a=MakeActor(r,r.guest?r.guest:r.stock,generation);
            auto body=en::WaveBody(a->Address());
            if(!r.guest){
                Check(r.stock==b.hostId&&r.generation&&r.mismatch>r.at,"archive carries an unresolved exact stock reservation");
                Check(en::waveOrders.RememberEarly(room,b.spawner,body,ctorAt,&b.point,&b.point,frame),"original stock constructor");
                g.points[body.id]=b.point;
            }
            Check(en::waveOrders.Receive(msg,now-1700,true)&&en::waveOrders.Receive(msg,now-1600),"duplicate immutable signed birth");
            auto choice=en::waveOrders.Peek(room,b.slot-1);++frame;
            bool newBody=r.guest!=0;
            if(!r.guest){
                const unsigned scenario=missing++%3;
                a->slot[1]=0;native::Write(a->Address()+0xc0,Id{});
                Check(en::ResolveEarly(g,room,choice,now,true)==en::Resolution::Waiting&&
                    en::waveOrders.ReserveExact(room,b)==body,"an unobserved lifetime stays reserved after grace");
                if(scenario==0){
                    auto moved=MakeActor(r,b.hostId,generation);
                    native::Write(moved->Address()+0x80,body.handle);
                    if(missing==1){
                        RecoveringIndex index{b.hostId,body.handle,moved->Address()};
                        const auto found=en::LookupWaveBody(index,body);
                        Check(index.calls==1&&!found.gone&&found.body.actor==moved->Address()&&found.body.handle==body.handle&&
                            found.body.generation==body.generation,"fresh actor-ID lookup revalidates the moved body under the saved handle");
                    }else a->slot[1]=moved->Address();
                    actors.push_back(std::move(moved));
                    body=en::WaveBody(a->slot[1]);
                }else if(scenario==1){
                    a->slot[1]=a->Address();native::Write(a->Address()+0xc0,b.hostId);
                }else{
                    auto other=MakeActor(r,90000+b.slot,generation+1);
                    native::Write(other->Address()+0x80,body.handle);a->slot[1]=other->Address();actors.push_back(std::move(other));
                    Check(en::ResolveEarly(g,room,choice,now,true)==en::Resolution::Missing&&en::waveOrders.NeedsReplacement(room,b),"verified new generation releases one occurrence");
                    auto fresh=MakeActor(r,70000+b.slot,generation+2);body=en::WaveBody(fresh->Address());actors.push_back(std::move(fresh));
                    ++replacements;newBody=true;
                }
                if(!newBody)Check(en::ResolveEarly(g,room,choice,now,true)==en::Resolution::Bound,"fresh identity resolves the original body");
            }
            if(newBody){
                Constructor ctor{r,body.actor};en::Game game{&ctor};Id out[2]{};
                const std::array<Id,5> args{b.spawner,b.location,0,0,1};
                en::GuestWave(game,&Constructor::Spawn,out,5,args,link,choice,true);
                Check(out[0]==body.actor&&ctor.calls==1,"repair uses existing constructor and signed host position");
                en::GuestWave(game,&Constructor::Spawn,out,5,args,link,choice,true);
                Check(!out[0]&&ctor.calls==1,"second attempted repair cannot duplicate a body");
            }
            g.points[body.id]=b.point;
            const auto view=en::book.TrialView(b.spawner,b.occurrence);
            Check(view.key.id==body.id&&view.peerId==b.hostId,"bound local ID and signed peer agree");
            const auto drawAt=GetTickCount64()+1;
            auto reused=body;++reused.generation;
            Check(!en::waveOrders.VisibleDraw(room,b.spawner,b.occurrence,reused,{frame,drawAt})&&
                !en::waveOrders.VisibleDraw(room,b.spawner,b.occurrence,body,{frame-1,drawAt})&&
                en::waveOrders.VisibleDraw(room,b.spawner,b.occurrence,body,{frame+1,drawAt})&&
                !en::waveOrders.VisibleDraw(room,b.spawner,b.occurrence,body,{frame+2,drawAt+1}),
                "only the first current-generation post-bind render is credited");
            actors.push_back(std::move(a));
        }
        Frame(en::book,g,now+100);exchange(en::book,*host,now+150,false);
        for(const auto& r:rows)if(r.dead)h.dead.insert(r.birth.hostId);
        Frame(*host,h,now+450);exchange(*host,en::book,now+450,true);
        for(unsigned n=1;n<=5;++n)Frame(en::book,g,now+450+205*n);
        exchange(en::book,*host,now+1550,false);
        std::set<Id> ids;unsigned alive{};
        for(const auto& r:rows){
            auto hv=host->Local(r.birth.hostId),gv=en::book.TrialView(r.birth.spawner,r.birth.occurrence);
            if(!gv.key.id||!ids.insert(gv.key.id).second||hv.killed!=r.dead||gv.killed!=r.dead||
               hv.alive==r.dead||gv.alive==r.dead){
                std::cerr<<"slot "<<r.birth.slot<<" swapped "<<swap<<" factor "<<factor<<" expected dead "<<r.dead
                    <<" host alive/killed "<<hv.alive<<'/'<<hv.killed<<" guest alive/killed "<<gv.alive<<'/'<<gv.killed<<" calls "<<g.calls<<'\n';
                Check(false,"two independent native-life fixtures agree per occurrence");
            }
            alive+=gv.alive;
        }
        Check(alive==3&&g.calls==6&&g.dead.size()==6&&h.dead.size()==6&&replacements==1,"six single death credits and three survivors");
        if(comma)report<<',';comma=true;
        report<<"{\"swapped\":"<<swap<<",\"factor\":"<<factor<<",\"bindings\":"<<ids.size()
              <<",\"guestNativeFixtureKills\":"<<g.calls<<",\"survivors\":"<<alive<<",\"rows\":"<<en::waveOrders.Journal()<<'}';
    }
    report<<"]\n";Check(bool(report),"write offline birth replay");
    en::Clear();native::game=0;standalone::encounter_scaling::effective.Set({},0);
    std::puts("PASS r279 archived signed infected births, witnessed recovery, unique bindings and native-life settlement in both roles");
}
}
