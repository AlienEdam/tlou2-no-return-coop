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
    Id now{},out{},update{};
    bool schedulable{true};
    unsigned returns{};
    Id simulatedFrame{1},previousTick{};
    Id serial{},offerAt{},activeAt{};
    w::Message prior{};
    bool traffic{true},playing{true};
    void Offer(Id at){
        Check(en::channel.Receive({nr_enemy::Kind::Offer,true,Room.host,Room.guest,++serial,Room.run,Room.encounter},at),
              "real peer offer accepted");
        offerAt=at;
    }
    bool Receive(const w::Message& m,Id at){
        if(!en::ReceiveWave(m,link,at))return false;
        prior=m;activeAt=at;return true;
    }
    Driver(){
        current=this;NativeFixture::current=&fixture;
        link=r83_wave_tests::Connect(GetTickCount64());now=link.at;en::worldActive=true;
        en::waveOrders.Link(Room,false,false,en::scopeVersion.load());
        standalone::assault_director::director.Link(en::DirectorScope(link),false);
        en::waveMembers.Link(en::DirectorScope(link),false);
    }
    ~Driver(){en::Clear();current=nullptr;NativeFixture::current=nullptr;en::worldActive=false;}
    static bool Query(Id spawner,Id frame){return en::WaveGate(spawner,frame,current->now,current->update?current->update:current->simulatedFrame);}
    static bool __fastcall Adapter(void*,const Id* args,unsigned count,Id* result,void*){
        auto& d=*current;
        if(auto* a=tr::active)a->row.frame=d.simulatedFrame;
        if(!count){const_cast<Id*>(args)[-1]=d.schedulable?1:2;return true;}
        if(auto* a=tr::active;a&&!a->row.scope)en::UngatedWave(*a,d.link,en::scopeVersion.load(),d.simulatedFrame);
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
        if(at!=previousTick){++simulatedFrame;previousTick=at;}
        now=at;if(refresh)link.at=at;
        en::channel.LinkState(link);
        // Model the live worker separately from the locally refreshed link.
        // A repeated old birth carries activity but cannot advance a slot.
        if(refresh&&link.connected){
            if(traffic&&(!offerAt||at>=offerAt+300))Offer(at);
            if(playing&&prior.birth.slot&&at>=activeAt+300)
                Check(Receive(prior,at),"active repeat accepted");
        }
        const Id args[]{spawner,900,0,0,1};
        return Invoke(Adapter,Query,frames[lane].data(),args,out,inspect);
    }
};
inline void Ceiling(){
    constexpr Id recipe=0x01600d005a642840ULL;
    const auto read=standalone::enemy_animation::readNativeRoot;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    for(unsigned mode=0;mode<9;++mode){
        Driver d;const auto t=d.now;
        standalone::encounter_scaling::ObserveMode(en::scopeVersion.load(),mode==6?2:1);
        const Id table=standalone::enemy_animation::game+0x2b9c020;
        for(auto& actor:d.fixture.actors)std::memcpy(actor->object.data(),&table,sizeof table);
        auto m=Record(0);m.birth.spawner=recipe;
        Check(d.Receive(m,t)&&!d.Try(t,recipe)&&d.returns==1,"first confirmed human");
        const auto start=t+10;
        Check(d.Try(start,recipe),"later slot yields");
        if(mode==0){
            Check(d.Try(start+125,recipe,1)&&d.Try(start+1999,recipe)&&!d.Try(start+2000,recipe,1)&&d.out,
                  "no packet, two callers and one total deadline");
            Check(!en::waveOrders.Wait(Room,start+2001,false,{},nullptr,recipe),"no renewed budget after stock return");
        }else if(mode==1){
            en::worldActive=false;Check(!d.Try(start+300,recipe)&&d.out,"pause bypass");
        }else if(mode==2){
            Check(!d.Try(start+nr_enemy::LinkFreshMs+1,recipe,0,true,false)&&d.out,"stale releases");
        }else if(mode==3){
            d.schedulable=false;Check(!d.Try(start+126,recipe)&&d.out,"extended yield refusal");
        }else if(mode==4){
            auto next=Room;++next.encounter;en::waveOrders.Link(next,false);
            Check(!en::waveOrders.Wait(Room,start+126,false,{},nullptr,recipe)&&
                en::waveOrders.Wait(next,start+3000,false),"canceled scope cannot hold new opening");
            continue;
        }else if(mode==5){
            auto b=Record(1);b.birth.spawner=recipe;
            Check(d.Receive(b,start+1900)&&!d.Try(start+1900,recipe,1)&&d.out,"other lane consumes birth");
            Check(d.Try(start+1999,recipe)&&d.Try(start+2123,recipe)&&
                !en::waveOrders.Wait(Room,start+2124,false,{},nullptr,recipe,Id(d.frames[0].data()),start+2124),
                "overlapping caller has only the ordinary wait left");
        }else if(mode==6){
            Check(!d.Try(start+125,recipe)&&d.out,"uncertain path stays at 125 ms");
        }else if(mode==7){
            d.link.connected=false;en::channel.LinkState(d.link);
            Check(!en::WaveGate(recipe,1,start+126,2),"lost link refuses extra wait");
            continue;
        }else{
            auto closed=Record(1);closed.birth.spawner=recipe;closed.terminal=true;
            Check(d.Receive(closed,start+126)&&!d.Try(start+126,recipe)&&!d.out&&
                en::waveOrders.Status().suppressed==1&&!en::waveOrders.Peek(Room),"terminal member has no actor");
            continue;
        }
        Check(d.returns==2&&d.fixture.calls==2,"two members returned exactly once");
    }
    standalone::enemy_animation::readNativeRoot=read;
    std::cout<<"PASS r626 missing birth ceilings, pause, loss, terminal, cancellation and two lanes\n";
}


inline void Progress(){
    constexpr Id recipe=0x01600d005a642840ULL;
    const auto read=standalone::enemy_animation::readNativeRoot;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    // First two calls return together, overlap on different lanes, run
    // independently, or are separated by an expired wait and a late birth.
    Check(std::count_if(w::Templates.begin(),w::Templates.end(),w::HumanWaveTemplate)==120&&
          w::HumanWaveTemplate(0x0f0d7f473d44e002ULL)&&!w::HumanWaveTemplate(0)&&!w::HumanWaveTemplate(1)&&
          !w::HumanWaveTemplate(Runner)&&!w::HumanWaveTemplate(Stalker)&&!w::HumanWaveTemplate(0x61664ab030180e34ULL),
          "only mapped human recipes qualify");
    for(unsigned mode=0;mode<9;++mode){
        Driver d;const auto t=d.now;
        standalone::encounter_scaling::ObserveMode(en::scopeVersion.load(),1);
        const Id table=standalone::enemy_animation::game+0x2b9c020;
        for(auto& actor:d.fixture.actors)std::memcpy(actor->object.data(),&table,sizeof table);
        auto a=Record(0),b=Record(1);a.birth.spawner=b.birth.spawner=recipe;
        Check(d.Receive(a,t)&&!d.Try(t,recipe),"human recipe established by a signed return");
        const auto start=t+10;
        if(mode==7){
            en::waveOrders.Conflict(Room,recipe);
            Check(d.Try(start,recipe)&&!d.Try(start+125,recipe),"contradictory family uses stock");
            continue;
        }
        if(mode==8){
            constexpr Id unseen=0x0f0d7f473d44e002ULL;
            Check(d.Try(start,unseen)&&d.Try(start+1999,unseen)&&!d.Try(start+2000,unseen),
                  "the requested human recipe is sufficient before the first local return");
            continue;
        }
        Check(d.Try(start,recipe)&&d.Try(start+125,recipe),"later wait extends");
        if(mode==1)Check(d.Try(start+400,recipe,1),"a second VM lane overlaps");
        if(mode==3||mode==4){
            Check(!d.Try(start+2000,recipe)&&d.out&&d.returns==2,"timeout returns once");
            const auto body=en::WaveBody(d.out);
            Check(d.Receive(a,start+2010),"duplicate accepted");
            std::vector<std::unique_ptr<NativeFixture>> stock;
            const unsigned extra=mode==3?15:0;
            for(unsigned n=0;n<extra;++n){
                auto& f=*stock.emplace_back(std::make_unique<NativeFixture>(false));NativeFixture::current=&f;
                const Id id=9000+n;std::memcpy(f.actors[0]->object.data()+0xc0,&id,sizeof id);
                Check(!d.Try(start+2100+n*300,recipe)&&f.calls==1&&en::WaveBody(d.out).id==id,"silent host releases stock");
            }
            Check(d.returns==2+extra&&en::waveOrders.SlotsUsed(Room)==2+extra,"all silent calls counted once");
            if(mode==3)continue;
            Check(d.Receive(b,start+2300),"late host birth");
            const auto work=en::waveOrders.Maintain(Room,start+2340);
            Check(work.job==w::Job::Pair&&work.pending.body==body&&
                en::waveOrders.BindOrdinal(Room,work.choice,body,start+2340,[]{return true;}),"late birth pairs original");
            const auto next=start+3000;
            Check(d.Try(next,recipe)&&d.Try(next+1999,recipe)&&
                  !en::waveOrders.Wait(Room,next+2000,false,{},nullptr,recipe,Id(d.frames[0].data()),next+2000),
                  "a new birth restores the wait even when the earlier stock family was unavailable");
            continue;
        }
        if(mode==5){
            d.schedulable=false;
            Check(!d.Try(start+200,recipe)&&d.out&&d.returns==2,"declined yield immediately runs stock");
            Check(!en::waveOrders.Wait(Room,start+201,false,{},nullptr,recipe,12,12),"failed yield cancels extension");
            continue;
        }
        const auto end=start+1300;
        Check(d.Receive(b,end)&&!d.Try(end,recipe)&&d.returns==2,"host delivers in time");
        const auto next=mode==0?end:end+20;
        const auto lasting=mode==0||mode==1?start+2000:next+2000;
        if(mode==6){
            Check(en::waveOrders.Wait(Room,next,false,{},nullptr,recipe,11,0)&&
                !en::waveOrders.Wait(Room,next+125,false,{},nullptr,recipe,11,0),"unknown script update uses stock");
            continue;
        }
        const unsigned lane=mode==1?1:0;
        Check(d.Try(next,recipe,lane)&&d.Try(lasting-1,recipe,lane),"group or independent last allowed tick");
        NativeFixture last(false);NativeFixture::current=&last;
        const Id id=9011;std::memcpy(last.actors[0]->object.data()+0xc0,&id,sizeof id);
        Check(!d.Try(lasting,recipe,lane)&&d.returns==3&&last.calls==1&&en::WaveBody(d.out).id==id,
              "exact group or renewed deadline returns once");
    }
    {
        Driver d;const auto t=d.now;
        standalone::encounter_scaling::ObserveMode(en::scopeVersion.load(),1);
        std::vector<std::unique_ptr<NativeFixture>> lives;
        // Each next request begins in the same update as the preceding
        // return. Every member has its own ID, birth and constructor.
        const unsigned waits[]{0,900,800,300,125,125};
        unsigned elapsed{},extra{};
        for(unsigned i=0;i<std::size(waits);++i){
            auto& f=*lives.emplace_back(std::make_unique<NativeFixture>(false));NativeFixture::current=&f;
            const Id id=9200+i,table=standalone::enemy_animation::game+0x2b9c020;
            std::memcpy(f.actors[0]->object.data(),&table,sizeof table);
            std::memcpy(f.actors[0]->object.data()+0xc0,&id,sizeof id);
            auto m=Record(0);m.birth.spawner=recipe;m.birth.hostId=500+i;
            m.total=m.birth.slot=static_cast<std::uint16_t>(i+1);m.birth.occurrence=static_cast<std::uint16_t>(i);
            const auto at=t+elapsed;
            if(i){
                Check(d.Try(at,recipe,i%2)&&d.Try(at+waits[i]-1,recipe,i%2),"same update shares remaining budget");
                tr::Row trace{};
                Check(en::waveOrders.Wait(Room,at+waits[i]-1,false,{},&trace,recipe,Id(d.frames[i%2].data()),d.simulatedFrame)&&
                      trace.deadline==(i<=3?t+2000:at+125),"group never purchases another extension");
                extra+=waits[i]-125;
            }
            elapsed+=waits[i];
            Check(d.Receive(m,t+elapsed)&&!d.Try(t+elapsed,recipe,i%2)&&
                  f.calls==1&&en::WaveBody(d.out).id==id,"group returns one actor per birth");
        }
        Check(extra==1625&&d.returns==6&&en::waveOrders.SlotsUsed(Room)==6,"group completes within extra ceiling");
    }
    standalone::enemy_animation::readNativeRoot=read;
    std::cout<<"PASS r626 host progress, same-frame and overlapping groups, silent wave, catch-up and recipe proof\n";
}
inline void Freshness(){
    namespace ad=standalone::assault_director;
    constexpr Id human=0x01600d005a642840ULL,other=0x0f0d7f473d44e002ULL;
    for(unsigned mode=0;mode<10;++mode){
        Driver d;const auto t=d.now;
        standalone::encounter_scaling::ObserveMode(en::scopeVersion.load(),1);
        ad::director.Negotiate(Room);
        auto a=Record(0);a.birth.spawner=human;
        Check(d.Receive(a,t)&&en::waveOrders.Finish(Room,a.birth,{71,72},w::Ledger::Use::Natural),"activity seed");
        d.Offer(t);d.playing=false;
        auto gate=[&](Id ms,Id frame,Id recipe=0x01600d005a642840ULL){
            d.link.at=t+ms;en::channel.LinkState(d.link);
            if(mode!=1&&mode!=4)d.Offer(t+ms);
            return en::WaveGate(recipe,100,t+ms,frame);
        };
        if(mode==0||mode==1||mode==2||mode>=6)Check(gate(1,10),"active first wait");
        if(mode==0||mode==3){
            a.active=false;Check(d.Receive(a,t+50),"inactive repeat accepted");
            Check(gate(60,11)&&!gate(mode==0?126:185,12),"host paused, menu or finished uses ordinary deadline");
        }else if(mode==1){
            Check(gate(750,11)&&!gate(751,12),"worker link alone cannot refresh the peer");
        }else if(mode==2){
            Check(gate(1500,11)&&!gate(1501,12),"offers alone cannot refresh host gameplay");
        }else if(mode==4||mode==5){
            const Id age=mode==4?751:1501;
            Check(gate(age,10)&&!gate(age+125,11),"cold entry uses 125 ms");
        }else if(mode==6||mode==7){
            Check(!gate(300,mode==6?15:11,mode==6?human:other),"reused VM has no old extension");
        }else{
            auto b=Record(1);b.birth.spawner=human;
            Check(d.Receive(b,t+1800)&&en::waveOrders.Finish(Room,b.birth,{81,82},w::Ledger::Use::Natural),"progress without old caller");
            Check(gate(1850,18,mode==8?human:other)&&gate(2050,19,mode==8?human:other),
                  "vanished caller cannot exhaust the next group");
        }
    }
    for(Id recipe:{1084663029213487106ULL,182726973706757668ULL,1084663029213487106ULL,99093486969825344ULL}){
        Driver d;const auto t=d.now;
        standalone::encounter_scaling::ObserveMode(en::scopeVersion.load(),1);
        d.Offer(t);auto a=Record(0);a.birth.spawner=recipe;
        Check(d.Receive(a,t)&&en::waveOrders.Finish(Room,a.birth,{71,72},w::Ledger::Use::Natural),"managed seed");
        auto host=std::make_unique<ad::Director>();auto& guest=ad::director;
        host->Link(Room,true);host->Negotiate(Room);guest.Negotiate(Room);
        const auto map=r83_wave_tests::Jackson;
        Check(guest.Gate(Room,map,ad::Site::First,1,0,t)==ad::Answer::Wait,"guest enters Assault map");
        host->Gate(Room,map,ad::Site::First,1,0,t);
        host->Birth(Room,1,a.birth.hostId,t+1);
        host->Hud(Room,map,{standalone::assault_waves::Kind::Opening,1,1},t+2);
        const auto msg=host->Send(Room,t+310);
        Check(msg&&guest.Receive(*msg,Room)&&guest.Gate(Room,map,ad::Site::First,1,1,t+311)==ad::Answer::Allow&&
              guest.Ordinal(Room)==1&&guest.GuestEnabled(Room),"real negotiated Assault request");
        tr::Dispatch trace(recipe);
        Check(!en::WaveGate(recipe,100,t+312,10)&&trace.attempt.row.managed&&!trace.attempt.row.deadline,
              "managed request cannot enter missing human wait");
    }
    std::cout<<"PASS wave negotiated Hunted, managed Assault, peer and host expiry, cancellation and VM reuse\n";
}
inline void PauseOrder(){
    constexpr Id human=0x01600d005a642840ULL;
    for(Id retry:{124ULL,125ULL,130ULL}){
        Driver d;const auto t=d.now;
        standalone::encounter_scaling::ObserveMode(en::scopeVersion.load(),1);
        standalone::assault_director::director.Negotiate(Room);
        auto a=Record(0);a.birth.spawner=human;
        Check(d.Receive(a,t)&&en::waveOrders.Finish(Room,a.birth,{71,72},w::Ledger::Use::Natural),"reorder seed");
        const auto start=t+10;
        Check(d.Try(start,human),"extended wait before pause");
        a.active=false;Check(d.Receive(a,start+110),"inactive repeat accepted between checks");
        a.active=true;Check(d.Receive(a,start+115),"late active repeat accepted between checks");
        d.Offer(start+retry);
        Check(d.Try(start+retry,human)==(retry<125)&&en::waveOrders.Contiguous(Room)==1,"pause survives late repeat");
        const auto row=tr::journal.Line(tr::journal.Size()-1);
        Check(row.find("\"deadline\":"+std::to_string(start+125)+",")!=std::string::npos,"original start fixes deadline");
        if(retry<125)Check(!d.Try(start+125,human),"short wait ends at original deadline");
        const auto body=en::WaveBody(d.out);
        auto b=Record(1);b.birth.spawner=human;
        Check(body&&d.Receive(b,start+160),"real host progress after pause");
        const auto work=en::waveOrders.Maintain(Room,start+210);
        Check(work.job==w::Job::Pair&&work.pending.body==body&&
              en::waveOrders.BindOrdinal(Room,work.choice,body,start+210,[]{return true;}),"late birth paired");
        Check(d.Try(start+220,human)&&d.Try(start+350,human),"next missing slot can extend again");
    }
    std::cout<<"PASS wave inactive then delayed active at 124, 125 and 130 ms with fresh offers and later progress\n";
}
inline void CallerRefusal(){
    constexpr Id human=0x01600d005a642840ULL;
    for(bool both:{false,true}){
        Driver d;const auto t=d.now;
        standalone::encounter_scaling::ObserveMode(en::scopeVersion.load(),1);
        standalone::assault_director::director.Negotiate(Room);
        auto a=Record(0);a.birth.spawner=human;
        Check(d.Receive(a,t)&&en::waveOrders.Finish(Room,a.birth,{71,72},w::Ledger::Use::Natural),"two caller seed");
        auto last=[](){return tr::journal.Line(tr::journal.Size()-1);};
        auto call=[&](){const auto row=last();const auto pos=row.find("\"call\":");return row.substr(pos,row.find(',',pos)-pos+1);};
        const auto start=t+10;
        Check(d.Try(start,human),"first caller pending");const auto first=call();
        Check(d.Try(start+1,human,1),"second caller pending");const auto second=call();
        Check(first!=second&&!d.Try(start+30,human,0,false)&&d.out&&call()==first&&
              last().find("\"retries\":1,")!=std::string::npos,"failed retry closes its own call");
        Check(d.Try(start+130,human,1),"other caller retains extension");
        if(both){
            Check(!d.Try(start+150,human,1,false)&&call()==second&&
                  !en::waveOrders.Wait(Room,start+151,false,{},nullptr,human,123,d.simulatedFrame),
                  "last refusal leaves no extended wait");
        }else{
            Check(d.Try(start+1999,human,1)&&!d.Try(start+2000,human,1)&&call()==second&&
                  last().find("\"deadline\":"+std::to_string(start+2000)+",")!=std::string::npos&&
                  last().find("\"retries\":3,")!=std::string::npos,"other caller keeps original number and deadline");
        }
    }
    std::cout<<"PASS wave inspection refusal retires only its caller and keeps the other deadline and call number\n";
}
inline void Run(){
    Ceiling();Progress();Freshness();
    const auto read=standalone::enemy_animation::readNativeRoot;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    PauseOrder();CallerRefusal();
    constexpr Id human=0x01600d005a642840ULL;
    {
        Driver d;const auto t=d.now;
        Check(d.Try(t,human)&&d.Try(t+799,human)&&!d.Try(t+800,human)&&d.returns==1,"real VM opening expires at 800");
    }
    {
        Driver d;d.schedulable=false;
        Check(!d.Try(d.now,human)&&d.out&&d.returns==1,"declined yield restores status and calls stock");
        const auto row=tr::journal.Size();
        Check(!d.Try(d.now+1,human,1,false)&&d.out&&d.returns==2,"inspection refusal runs stock once");
        Check(tr::journal.Size()>row&&tr::journal.Line(tr::journal.Size()-1).find("\"end\":\"failed yield\"")!=std::string::npos,
              "inspection refusal is a failed yield");
    }
    {
        Driver d;auto m=Record(0);m.birth.spawner=human;const auto t=d.now;
        Check(d.Try(t,human)&&d.Receive(m,t+8)&&!d.Try(t+9,human)&&d.returns==1,"retry receives signed birth");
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
    for(bool refused:{true,false}){
        Driver d;auto m=Record(0);m.birth.spawner=human;
        Check(en::waveOrders.Receive(m,d.now),"ordinary repair candidate");
        const auto wrong=[](Id* out,Id n,const Id* args,void* ctx)->Id*{
            NativeFixture::Script(out,n,args,ctx);
            return out+1;
        };
        const auto saved=en::originalSpawn.exchange(refused?+wrong:NativeFixture::Script);
        en::Game game{&d.fixture};
        en::MaintainWave(game,d.link,d.now+w::RepairGraceMs,[](w::Scope){return true;});
        en::originalSpawn.store(saved);
        const auto row=tr::journal.Line(tr::journal.Size()-1);
        Check(d.fixture.calls==1&&row.find("\"event\":\"repair\"")!=std::string::npos&&
              row.find(refused?"\"returned\":0":"\"returned\":1")!=std::string::npos&&
              row.find("\"guestId\":"+std::to_string(refused?0:GuestIds[0])+",")!=std::string::npos,
              "only accepted ordinary repair returns an actor");
    }
    std::cout<<"PASS wave repair ignores a populated output on a refused guard and records an accepted actor\n";
    const auto json=tr::journal.Json();
    for(auto text:{"\"end\":\"stale link\"","\"end\":\"timeout\"","\"end\":\"failed yield\"","\"end\":\"birth arrived\"","\"retries\":2","\"event\":\"binding\""})
        Check(json.find(text)!=std::string::npos,"wave gate history retained after room reset");
    {
        tr::Journal<12> calls;
        tr::Attempt a{};a.guest=true;a.row.scope=3;a.row.vm=77;a.row.requested=4;
        a.row.frame=1;calls.Finish(a,true,false,10);
        a.row.frame=5;calls.Finish(a,true,false,60);
        a.row.frame=6;a.row.requested=5;calls.Finish(a,true,false,80);
        a.row.frame=7;a.row.requested=4;calls.Finish(a,false,false,90);
        Check(calls.Size()==4&&calls.Line(1).find("\"call\":2,")!=std::string::npos&&
              calls.Line(1).find("\"firstWait\":60,")!=std::string::npos&&
              calls.Line(3).find("\"call\":4,")!=std::string::npos,"abandoned or replaced VM has a new call number");
        tr::Row repair{};repair.event=tr::Event::Repair;repair.returned=true;calls.Note(repair);
        Check(calls.Line(4).find("\"returned\":1")!=std::string::npos,"repair result saved");
        auto ledger=std::make_unique<w::Ledger>();ledger->Link(Room,false,false,911);
        const auto first=Record(0);const w::LocalBody body{440,880,8,1};
        const auto start=tr::journal.Size();
        Check(ledger->Receive(first,500)&&ledger->Finish(Room,first.birth,body,w::Ledger::Use::Backfill,0,false,nullptr,{5,520})&&
              ledger->Finish(Room,first.birth,body,w::Ledger::Use::Natural,0,false,nullptr,{7,540}),"repair then natural return");
        Check(tr::journal.Size()==start+2&&tr::journal.Line(start).find("\"binding\",\"tick\":520,\"scope\":911")!=std::string::npos&&
              tr::journal.Line(start+1).find("\"adoption\",\"tick\":540,\"scope\":911")!=std::string::npos,
              "adoption is not a second registration");
        tr::Output capped,failed;
        unsigned writes{};
        capped.Drain([&](const auto&){++writes;return true;},static_cast<unsigned>(tr::journal.Line(0).size()));
        failed.Drain([](const auto&){return false;});
        for(auto* stream:{&capped,&failed})stream->Drain([&](const auto&){++writes;return true;});
        Check(writes==1&&capped.full&&capped.saved==1&&failed.failed&&!failed.saved,"hard stop on cap and failure");
        std::cout<<"PASS wave caller reuse, repair adoption, result and bounded append\n";
    }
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
inline void Replay(std::istream& input,std::ostream& output,Id negotiateOnRetry=0){
    const auto read=standalone::enemy_animation::readNativeRoot;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    unsigned total{};
    while(input>>total){
        Driver d;const auto baseTick=d.now+1000;
        auto& director=standalone::assault_director::director;
        auto negotiate=[&]{
            director.Negotiate(en::WaveScope(d.link));
            Check(director.GuestEnabled(Room)&&!director.Ordinal(Room),"negotiated unmanaged guest");
        };
        if(!negotiateOnRetry)negotiate();
        standalone::encounter_scaling::ObserveMode(en::scopeVersion.load(),1);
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
                Check(d.Receive(m,arrival)&&d.Receive(m,arrival),"duplicate signed birth");
            };
            bool sent=false;unsigned elapsed{};
            d.schedulable=mode!=3;
            for(;;){
                if(label==negotiateOnRetry&&elapsed==1)negotiate();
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
