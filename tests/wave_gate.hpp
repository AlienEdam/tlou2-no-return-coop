#pragma once
namespace wave_gate_fixture {
using namespace r40_wave_tests;
namespace tr=standalone::wave_trace;
using Id=std::uint64_t;
bool Invoke(look::Vm,look::Waiting,Id*,const Id*,Id&,bool);
struct Driver {
    inline static Driver* current{};
    NativeFixture fixture{false};
    nr_enemy::Link link{};
    std::array<Id,64> frames[2]{};
    Id now{},out{};
    bool schedulable{true};
    unsigned returns{};
    Driver(){
        current=this;NativeFixture::current=&fixture;
        link=r83_wave_tests::Connect(GetTickCount64());now=link.at;en::worldActive=true;
    }
    ~Driver(){en::Clear();current=nullptr;NativeFixture::current=nullptr;en::worldActive=false;}
    static bool Query(Id spawner,Id frame){return en::WaveGate(spawner,frame,current->now);}
    static bool __fastcall Adapter(void*,const Id* args,unsigned count,Id* result,void*){
        auto& d=*current;
        if(!count){const_cast<Id*>(args)[-1]=d.schedulable?1:2;return true;}
        std::array<Id,5> stock{};std::copy_n(args,5,stock.begin());
        en::Game game{&d.fixture};
        auto* ret=en::GuestWave(game,NativeFixture::Script,result,count,stock,d.link,en::DirectorChoice(Room),false);
        if(ret&&*ret)++d.returns;
        if(auto* a=tr::active){
            a->guest=true;a->row.returned=ret&&*ret;
            if(a->row.returned){const auto body=en::WaveBody(*ret);a->row.guestId=body.id;a->row.generation=body.generation;}
        }
        return true;
    }
    bool Try(Id at,Id spawner,unsigned lane=0,bool inspect=true,bool refresh=true){
        now=at;if(refresh)link.at=at;
        en::channel.LinkState(link);
        const Id args[]{spawner,900,0,0,1};
        return Invoke(Adapter,Query,frames[lane].data(),args,out,inspect);
    }
};
inline void Run(){
    const auto read=standalone::enemy_animation::readNativeRoot;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    constexpr Id human=0x01600d005a642840ULL;
    {
        Driver d;const auto t=d.now;
        Check(d.Try(t,human)&&d.Try(t+799,human)&&!d.Try(t+800,human)&&d.returns==1,"real VM opening expires at 800");
    }
    {
        Driver d;d.schedulable=false;
        Check(!d.Try(d.now,human)&&d.out&&d.returns==1,"declined yield restores status and calls stock");
        Check(!d.Try(d.now+1,human,1,false)&&d.out&&d.returns==2,"inspection refusal runs stock once");
    }
    {
        Driver d;auto m=Record(0);m.birth.spawner=human;const auto t=d.now;
        Check(d.Try(t,human)&&en::ReceiveWave(m,d.link,t+8)&&!d.Try(t+9,human)&&d.returns==1,"retry receives signed birth");
        Check(en::waveOrders.Contiguous(Room)==1&&!en::waveOrders.Peek(Room),"one returned member");
        Check(d.Try(t+10,human)&&d.Try(t+134,human,1)&&!d.Try(t+135,human)&&d.returns==2,"shared later deadline");
    }
    {
        Driver d;const auto t=d.now;
        Check(d.Try(t,human)&&!d.Try(t+nr_enemy::LinkFreshMs+1,human,0,true,false)&&d.out,"stale route releases original");
        en::worldActive=false;
        Check(!d.Try(t+2000,human)&&d.returns==2,"paused guest runs stock");
    }
    {
        Driver d;const auto t=d.now;
        Check(d.Try(t,human),"opening can yield before cancellation");
        auto newRoom=Room;++newRoom.run;
        en::waveOrders.Link(newRoom,false);
        Check(!en::waveOrders.Receive(Record(0),t+2)&&en::waveOrders.Wait(newRoom,t+900,false),
              "canceled room leaves no wait or usable old birth");
    }
    standalone::enemy_animation::readNativeRoot=read;
    const auto json=tr::journal.Json();
    for(auto text:{"\"end\":\"stale link\"","\"end\":\"timeout\"","\"end\":\"failed yield\"","\"end\":\"birth arrived\"","\"retries\":2","\"event\":\"binding\""})
        Check(json.find(text)!=std::string::npos,"wave gate history retained after room reset");
    tr::Journal<4> small;tr::Row r{};r.event=tr::Event::Draw;r.scope=1;r.guestId=33;r.generation=7;
    for(unsigned i=0;i<3000;++i)small.Note(r,true);
    ++r.generation;small.Note(r,true);++r.scope;small.Note(r,true);
    r.event=tr::Event::General;small.Note(r,true);r.event=tr::Event::Addressed;small.Note(r,true);
    const auto saved=small.Json();
    Check(saved.find("\"dropped\":1,")!=std::string::npos&&saved.find("\"event\":\"general\"")!=std::string::npos,
          "first job per life, distinct packet kinds and bounded overflow");
    std::cout<<"PASS r626 wave gate retries, stock returns, run change, first jobs and drops\n";
}
// Each group is one simulated wave. Keep each returned body alive through
// the last call, even when the signed order arrives after stock returned.
inline void Replay(std::istream& input,std::ostream& output){
    const auto read=standalone::enemy_animation::readNativeRoot;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    unsigned total{};
    while(input>>total){
        Driver d;const auto baseTick=d.now+1000;
        std::vector<std::unique_ptr<NativeFixture>> lives;
        std::vector<Id> ids;
        Check(total&&total<=w::Capacity,"bounded replay wave");
        for(unsigned i=0;i<total;++i){
            Id label{},spawner{},id{},hostId{},offset{};unsigned occurrence{},family{},mode{};int delay{};
            w::Point stock{},signedPoint{};
            input>>label>>spawner>>occurrence>>id>>hostId>>offset>>delay>>family>>mode;
            for(auto& x:stock)input>>x;
            for(auto& x:signedPoint)input>>x;
            Check(input.good()&&std::find(ids.begin(),ids.end(),id)==ids.end(),"unique replay life");
            ids.push_back(id);
            const auto t=baseTick+offset;
            auto& f=*lives.emplace_back(std::make_unique<NativeFixture>(false));NativeFixture::current=&f;
            std::copy(stock.begin(),stock.end(),f.chosen.position.begin());
            const Id table=standalone::enemy_animation::game+(family==2?0x2b9c020:0x2b9e658);
            std::memcpy(f.actors[0]->object.data(),&table,sizeof table);
            std::memcpy(f.actors[0]->object.data()+0xc0,&id,sizeof id);
            w::Message m{Room,{spawner,901+i,hostId,static_cast<std::uint16_t>(i+1),static_cast<std::uint16_t>(occurrence),
                               mode==1?w::Point{}:signedPoint,mode!=1},static_cast<std::uint16_t>(i+1),false,true};
            if(family==1)standalone::infected_archetype::registry.Observe(en::scopeVersion.load(),spawner,
                spawner==Runner?encounter_start::Sid("infected-runner"):encounter_start::Sid("infected-stalker"));
            const auto arrival=static_cast<Id>(static_cast<std::int64_t>(t)+delay);
            auto deliver=[&]{
                Check(en::ReceiveWave(m,d.link,arrival)&&en::ReceiveWave(m,d.link,arrival),"duplicate signed birth");
            };
            bool sent=false;unsigned elapsed{};
            d.schedulable=mode!=3;
            for(;;){
                if(t+elapsed>=arrival&&!sent){deliver();sent=true;}
                if(!d.Try(t+elapsed,spawner,0,mode!=2))break;
                Check(++elapsed<=2000,"total release ceiling");
            }
            const auto body=en::WaveBody(d.out);
            Check(d.returns==i+1&&f.calls==1&&body.id==id&&en::SameWaveBody(body),"one valid living return");
            w::Point actual{};std::memcpy(actual.data(),f.actors[0]->object.data()+0x130,sizeof actual);
            if(!sent){
                deliver();
                const auto work=en::waveOrders.Maintain(Room,arrival+40);
                Check(work.job==w::Job::Pair&&work.pending.body==body,"late repair schedules original actor");
                const auto key=en::WaveKey(Room,m.birth);
                Check(en::waveOrders.BindOrdinal(Room,work.choice,body,arrival+40,[&]{
                    return en::book.RecordSpawn(key,m.birth.location,body.id,ej::WaveSpawnRecipe,false,arrival+40,true);
                }),"one late registration");
            }
            Check(en::book.Local(id).key&&en::waveOrders.SlotsUsed(Room)==i+1&&!en::waveOrders.Peek(Room),
                  "no missing member after reconciliation");
            Check(!en::waveOrders.Finish(Room,m.birth,body,w::Ledger::Use::Natural),"duplicate return refused");
            output<<label<<' '<<elapsed<<' '<<sent<<' '<<i+1<<' '<<actual[0]<<' '<<actual[1]<<' '<<actual[2]<<'\n';
        }
        const auto counters=en::waveOrders.Status();
        Check(d.returns==total&&counters.received==total&&!counters.backfills&&counters.early==counters.pairedEarly,
              "complete wave with exact count");
    }
    standalone::enemy_animation::readNativeRoot=read;
    std::cout<<"PASS r626 real VM, ordered births, constructor coordinates, late pairing and completion\n";
}
}
