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

// The recorded Assault's signed spawner, marker, two local names, ordinal,
// generations and guest constructor position. The fixture owns the handles.
struct Human {
    Id recipe,marker,host,guest;
    std::uint16_t ordinal;
    unsigned source,copy;
    w::Point point;
};
constexpr Human humans[]{
    {11823241821195613641ULL,13743984128855838389ULL,16186211340833108564ULL,16186211340833108564ULL,0,216941,304105,{163.987f,60.1253f,-53.268f}},
    {16962444589733406085ULL,13743985228367466600ULL,11443676769073360472ULL,11443676769073360472ULL,0,216962,304123,{162.997f,60.1253f,-53.4109f}},
    {4690767843380649781ULL,18279791703073500909ULL,9509632273678390376ULL,9509632273678390376ULL,0,216976,304146,{151.328f,60.1111f,-58.6242f}},
    {16971942565552677402ULL,18276957162096540626ULL,16359505522381368895ULL,16359505522381368895ULL,0,216993,304165,{163.591f,62.2186f,-58.0868f}},
    {11823241821195613641ULL,13743986327879094811ULL,16186212440344736775ULL,16186212440344736775ULL,1,217010,304183,{161.96f,60.0038f,-53.2867f}},
    {16962444589733406085ULL,13743984128855838389ULL,11443677868584988683ULL,11443677868584988683ULL,1,217025,304203,{163.987f,60.1253f,-53.268f}},
    {4690767843380649781ULL,13743984128855838389ULL,9509633373190018587ULL,9509633373190018587ULL,1,217040,304221,{163.987f,60.1253f,-53.268f}},
    {16971942565552677402ULL,13743984128855838389ULL,16359504422869740684ULL,16359504422869740684ULL,1,217056,304241,{163.987f,60.1253f,-53.268f}},
    {11823241821195613641ULL,18279785106003731643ULL,16186213539856364986ULL,16186213539856364986ULL,2,251024,357999,{151.307f,60.0567f,-56.8969f}},
    {11778449600010712832ULL,18276956062584912415ULL,2596247515799497637ULL,2596247515799497637ULL,0,251036,358018,{164.462f,62.1048f,-57.3101f}},
    {15269001867420087196ULL,18276956062584912415ULL,15860358230679358441ULL,15860358230679358441ULL,0,251049,358043,{164.462f,62.1048f,-57.3101f}},
    {17494147369889528894ULL,18276958261608168837ULL,17688236123152714139ULL,17688236123152714139ULL,0,251062,358066,{163.642f,62.0751f,-56.6305f}},
    {11823241821195613641ULL,18279784006492103432ULL,16186214639367993197ULL,16186214639367993197ULL,3,251076,358089,{151.283f,60.0846f,-57.7905f}},
    {11778449600010712832ULL,18279791703073500909ULL,2596246416287869426ULL,2596246416287869426ULL,1,251089,358111,{151.328f,60.1111f,-58.6242f}},
    {15269001867420087196ULL,18279784006492103432ULL,15860357131167730230ULL,15860357131167730230ULL,1,251103,358131,{151.283f,60.0846f,-57.7905f}},
    {17494147369889528894ULL,18279784006492103432ULL,17688235023641085928ULL,17688235023641085928ULL,1,251120,358158,{151.283f,60.0846f,-57.7905f}},
    {17422511048883612609ULL,13745797223530379878ULL,3412223749839920732ULL,3412223749839920732ULL,0,288743,414983,{134.073f,65.0315f,-50.0312f}},
    {11778449600010712832ULL,13743001165460406980ULL,2596245316776241215ULL,2596245316776241215ULL,2,288759,415002,{135.51f,61.9023f,-51.5045f}},
    {6314395211500904067ULL,13745808218646661988ULL,6747930915576436910ULL,6747930915576436910ULL,0,288778,415022,{135.51f,61.9023f,-52.9892f}},
    {2717987323232962061ULL,13745795024507123456ULL,6797860804317020144ULL,6797860804317020144ULL,0,288794,415039,{135.715f,65.0315f,-51.7316f}},
    {17422511048883612609ULL,13745796124018751667ULL,3412224849351548943ULL,3412224849351548943ULL,1,288818,415060,{134.06f,65.0315f,-51.7316f}},
    {11778449600010712832ULL,13745798323042008089ULL,2596244217264613004ULL,2596244217264613004ULL,3,288833,415079,{135.715f,65.0315f,-50.0312f}},
    {6314395211500904067ULL,13745795024507123456ULL,6747932015088065121ULL,6747932015088065121ULL,1,288855,415103,{135.715f,65.0315f,-51.7316f}},
    {2717987323232962061ULL,13745795024507123456ULL,6797861903828648355ULL,6797861903828648355ULL,1,288870,415120,{135.715f,65.0315f,-51.7316f}},
};
inline void AssaultWithNames(bool credited){
    namespace bt=boss_infected_tests;
    namespace bi=standalone::boss_infected;
    namespace outcome=standalone::encounter_outcome;
    const auto readRoot=standalone::enemy_animation::readNativeRoot;
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    Driver d;const auto start=d.now;
    auto arena=bt::RattlerRoom();arena.run=Room.run;arena.host=Room.host;arena.guest=Room.guest;
    arena.scope=en::scopeVersion.load();
    auto host=std::make_unique<bi::Book>();
    host->Configure(ej::Role::Host,true,ej::EnemyFollow::On);
    host->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
    host->Link(Room.run,true);host->EnterStandaloneEncounter();
    auto& events=outcome::journal;
    events.Begin(90000+unsigned(credited),Room.run,bi::Rattler,{start,Room.run},true);
    standalone::encounter_scaling::ObserveMode(arena.scope,1);
    for(unsigned i=0;i<3;++i){
        const auto& a=bt::extras[i];const auto& b=bt::extras[2-i];
        auto source=bt::Draw(a.id,a.host,bt::Clicker,false),copy=bt::Draw(b.id,b.guest,bt::Clicker,false);
        source.body.handle=100+i;copy.body.handle=200+i;
        arena.hosting=true;bt::Enroll(*host,arena,source,start);
        arena.hosting=false;bt::Enroll(en::book,arena,copy,start);
        Check(source.named&&copy.named&&source.spawner==a.key&&copy.spawner==b.key,"same names in reverse arrival order");
    }
    Check(!en::waveOrders.SlotsUsed(Room)&&!en::GuestCredit(d.link),"extras consume no slots or credit");
    std::vector<std::unique_ptr<NativeFixture>> lives;
    unsigned n{};
    for(const auto& human:humans){
        ++n;
        auto& f=*lives.emplace_back(std::make_unique<NativeFixture>(false));NativeFixture::current=&f;
        auto* object=f.actors[0]->object.data();
        const Id table=standalone::enemy_animation::game+0x2b9c020;
        std::memcpy(object,&table,8);std::memcpy(object+0xc0,&human.guest,8);
        const auto at=start+500+n*50;
        const auto key=host->OrderedKey(Room.run,Room.encounter,human.recipe,human.ordinal);
        Check(host->RecordSpawn(key,human.marker,human.host,ej::WaveSpawnRecipe,false,at,false,0,true,human.source),
              "ordinary host wave member");
        w::Message message{Room,{human.recipe,human.marker,human.host,static_cast<std::uint16_t>(n),
            human.ordinal,human.point,true},static_cast<std::uint16_t>(n),false,true};
        w::Message decoded{};
        Check(w::Decode(w::Encode(message),decoded)&&d.Receive(decoded,at)&&d.Receive(decoded,at),"signed slot and retry");
        Check(!d.Try(at,human.recipe)&&d.out&&f.calls==1&&f.received[0]==human.recipe&&f.received[1]==human.marker,
              "single human constructor with original marker");
        w::Point actual{};std::memcpy(actual.data(),object+0x130,sizeof actual);
        const auto v=en::book.Local(human.guest);
        Check(actual==human.point&&v.key.spawner==human.recipe&&v.key.occurrence==human.ordinal&&
              !v.enrolledHandle&&en::waveOrders.SlotsUsed(Room)==n,"unchanged human point and ordinal");
    }
    struct Poll : bt::Scene {
        bool host{};
        ej::MeleeBody MeleeBinding(Id id,std::uintptr_t)const{
            for(unsigned i=0;i<3;++i)if(bt::extras[i].id==id)
                return {host?100u+i:202u-i,host?bt::extras[i].host:bt::extras[i].guest};
            for(const auto& h:humans)if(id==(host?h.host:h.guest))return {id,host?h.source:h.copy};
            return {};
        }
        void Step(Id tick){now=tick;roster->AfterStandaloneFrame(*this,ej::VmCallSite,1);}
    };
    Poll source,copy;source.host=true;source.roster=host.get();copy.roster=&en::book;
    auto send=[&](Poll& from,Poll& to,Id at){
        ej::EnemyPage page{},wire{};
        Check(from.roster->Build(at,true,from.host?Room.host:Room.guest,from.host?Room.guest:Room.host,page)&&
              page.total==27&&ej::DecodeEnemies(ej::EncodeEnemies(page),wire)&&page==wire,"27 rows on existing wire");
        to.roster->Receive(wire,at+1);
    };
    for(unsigned i=0;i<12;++i){
        const auto at=start+2500+250*i;
        source.Step(at);copy.Step(at);send(source,copy,at+10);send(copy,source,at+10);
    }
    for(const auto& a:bt::extras){
        const auto h=host->Local(a.id),g=en::book.Local(a.id);
        Check(h.peerAlive&&g.peerAlive&&h.paired&&g.paired&&g.alive&&h.alive&&h.peerId==a.id&&g.peerId==a.id&&
              h.enrolledGeneration==a.host&&g.enrolledGeneration==a.guest,"both seats paired by name");
    }
    for(const auto& h:humans)Check(host->Local(h.host).peerId==h.guest&&en::book.Local(h.guest).peerId==h.host,
                                   "all recorded humans paired");
    Check(d.returns==24&&en::waveOrders.Status().received==24&&!en::waveOrders.Status().backfills&&
          !en::waveOrders.Peek(Room)&&!en::GuestCredit(d.link),"exactly 24 signed arrivals without credit");
    if(credited){
        const auto token=events.Active();
        events.Note(token,outcome::Event::Complete,{start+6000,Room.run});
        events.Note(token,outcome::Event::Credited,{start+6046,Room.run},tr::Of(Room));
        Check(en::RetireUnsignedWave(d.link)&&en::GuestCredit(d.link)==start+6046,"original credit time retires unsigned call");
        en::Game game{&d.fixture};Id out[2]{};
        Check(en::GuestWave(game,NativeFixture::Script,out,5,{humans[0].recipe,900,0,0,1},d.link,{},false)==out&&
              !out[0]&&d.returns==24&&!d.fixture.calls,"unsigned tail cannot construct after credit");
    }
    events.Suspend();standalone::enemy_animation::readNativeRoot=readRoot;
    std::cout<<"PASS Rattler 24 original human births plus 3 named pairs, retries and markers, credit "<<credited<<'\n';
}

inline void Run(){
    AssaultWithNames(false);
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
