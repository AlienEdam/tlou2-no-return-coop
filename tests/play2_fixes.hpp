#pragma once
#include "../src/fall_guard.hpp"
#include "../src/spawn_distance.hpp"
#include "../src/dog_release.hpp"
#include "../src/stuck_arrow.hpp"
#include "../src/knowledge_watch.hpp"
#include "../src/health_writes.hpp"
#include "../src/downed_watch.hpp"
#include "../src/game_input.hpp"
#include "../src/run_progress.hpp"
#include "../src/fault_memory.hpp"
#include <cstring>
#include <memory>
#include <sstream>
#include <vector>
#include "../src/boss_infected.hpp"
#include "../src/hunted_adapter.hpp"
#include <map>
#include <set>

// Cases recorded in r815 play 2 on December 24.
namespace play2_tests {
using Id=std::uint64_t;
inline void Falls(){
    namespace fg=standalone::fall_guard;
    constexpr std::uintptr_t base=0x140000000,actor=0x5000,table=0x9000;
    std::map<std::uintptr_t,std::uintptr_t> words{{actor,table},{table+fg::UpdateSlot,base+fg::Update}};
    float timer{};unsigned writes{};
    const auto read=[&](std::uintptr_t at,auto& out){
        if constexpr(sizeof(out)==4){if(at!=actor+fg::Timer)return false;out=timer;return true;}
        else {const auto i=words.find(at);if(i==words.end())return false;out=i->second;return true;}
    };
    const auto write=[&](std::uintptr_t at,float v){Check(at==actor+fg::Timer,"only the airborne count is written");timer=v;++writes;return true;};
    // 123 s was the longest the host outlived its guest copy.
    bool recovered=false;
    for(unsigned frame=0;frame<123*30;++frame){
        timer+=1.f/30;recovered|=timer>fg::Recover;
        Check(timer<fg::Kill,"a guest copy never reaches the stock fall kill");
        fg::Keep(base,actor,read,write);
    }
    Check(recovered&&writes,"stock may still put the copy back on its mesh");
    timer=1.9f;writes=0;
    Check(!fg::Keep(base,actor,read,write)&&!writes,"an ordinary drop is untouched");
    timer=2.9f;words[table+fg::UpdateSlot]=base+fg::Update+16;
    Check(!fg::Keep(base,actor,read,write)&&!writes,"another class has no such count");
    words[table+fg::UpdateSlot]=base+fg::Update;timer=NAN;
    Check(!fg::Keep(base,actor,read,write)&&!writes&&!fg::Keep(base,0,read,write),"unreadable body");
}
// Play 3: an arrow took four 10 HP debits after each revive and Tommy stayed locked.
inline void Arrows(){
    standalone::stuck_arrow::Clear c;bool lodged=true,readable=true,works=true;unsigned calls=0;
    const auto tick=[&](bool down,Id now){return c.Tick(down,now,[&]()->std::optional<bool>{if(!readable)return {};return lodged;},
        [&]{++calls;if(works)lodged=false;return works;});};
    Check(!tick(false,1000)&&lodged&&!calls,"a standing player pulls the arrow out as usual");
    Check(tick(true,1016)&&!lodged&&calls==1,"going down removes it");
    Check(!tick(true,1032)&&calls==1,"nothing left to remove");
    lodged=true;Check(tick(true,1300)&&calls==2,"another arrow while down");
    lodged=true;Check(!tick(false,1600)&&lodged,"after the revive stock rules apply again");
    works=false;Check(!tick(true,2000)&&c.refused==1&&!tick(true,2016)&&c.refused==1,"a refusal is not repeated every frame");
    works=true;Check(tick(true,2250)&&!lodged,"it is tried again");
    lodged=true;readable=false;Check(!tick(true,3000)&&lodged&&calls==4,"an unreadable state changes nothing");
}
// Play 4: a body-part ID replaced the table of slot 18 of 24 and the next move crashed.
inline void HealthWrites(){
    namespace hw=standalone::health_writes;
    auto j=std::make_unique<hw::Journal>();
    // Play 5: a boss at 430 HP emptied without a debit or a set.
    hw::Write w{};w.tick=5;w.component=0x9000;w.method=hw::Raw;w.before={430,.5f};w.after={0,0};w.callers[0]=0x140001234;
    Check(j->Note(w),"a living body emptied by an unwatched method is kept");
    auto x=w;x.after={1,0};Check(!j->Note(x),"a body with health left is not a death");
    x=w;x.after={0,.5f};Check(!j->Note(x),"a fraction of health is still alive");
    x=w;x.before={0,0};Check(!j->Note(x),"an empty body cannot be emptied again");
    x=w;x.before={430,7.f};Check(!j->Note(x),"an unreadable value is not trusted");
    std::array<std::uint32_t,88> words{};words[16]=430;bool readable=true;
    const auto read=[&](std::uintptr_t at,auto& out){
        if constexpr(sizeof out==8){if(at!=0x5000+0x610)return false;out=0x9000;return true;}
        else {if(at!=0x9000||!readable)return false;out=words;return true;}
    };
    Check(j->Dead(10,7,8,2,0x5000,read)&&!j->Dead(11,7,8,2,0x5000,read),"each dead body is kept once");
    Check(j->deaths[0].read&&j->deaths[0].words[16]==430,"a dead body keeps its health words");
    readable=false;Check(j->Dead(12,7,8,3,0x5000,read)&&!j->deaths[1].read,"a reused ID is a new body and an unread one says so");
    const auto racing=[&](std::uintptr_t at,auto& out){
        if constexpr(sizeof out==8)j->Dead(13,70,8,4,0x5000,read);
        return read(at,out);
    };
    Check(!j->Dead(13,70,8,4,0x5000,racing)&&j->deathCount==3,"two first sights of one body keep one record");
    std::ostringstream text;j->Json(text,0x140000000);
    Check(text.str().find("\"method\":\"raw current\"")!=std::string::npos&&text.str().find("\"callers\":[4660,0")!=std::string::npos,
        "the writer and its caller are written as an offset");
    for(Id i=0;i<200;++i){w.tick=100+i;j->Note(w);}
    Check(j->writeCount==201&&j->writes[200%64].tick==299,"later deaths replace the oldest");
}
// r831 play 3: the recorders showed no mouse at all, because the game reads it
// on another thread.
inline void GameInput(){
    namespace gi=standalone::game_input;
    gi::Take(gi::camera);gi::Take(gi::downed);gi::held=0;gi::keyPackets=0;
    RAWINPUT mouse{};mouse.header.dwType=RIM_TYPEMOUSE;mouse.data.mouse.lLastX=7;mouse.data.mouse.lLastY=-3;
    gi::Count(mouse);gi::Count(mouse);
    const auto a=gi::Take(gi::camera),b=gi::Take(gi::downed);
    Check(a.x==14&&a.y==-6&&a.moves==2&&b.x==14&&b.y==-6,"each recorder gets the whole movement");
    Check(!gi::Take(gi::camera).moves,"a movement is counted once");
    mouse.data.mouse.usFlags=MOUSE_MOVE_ABSOLUTE;gi::Count(mouse);
    Check(!gi::Take(gi::camera).moves,"a screen position is not a movement");
    RAWINPUT key{};key.header.dwType=RIM_TYPEKEYBOARD;
    const auto press=[&](USHORT k,bool down){key.data.keyboard.VKey=k;key.data.keyboard.Flags=USHORT(down?RI_KEY_MAKE:RI_KEY_BREAK);gi::Count(key);};
    press('W',true);press('W',true);press('D',true);Check(gi::held==9,"held movement keys");
    press('W',false);press('Q',true);Check(gi::held==8&&gi::keyPackets==5,"a release clears only its own key");
    Check(gi::Prepare(0,false)&&!gi::counting,"no recorder, no hook");
}
inline void RunGear(){
    namespace rp=standalone::run_progress;
    std::vector<std::pair<Id,int>> bag{{11,3},{12,0},{13,40}};
    const auto count=[&](int& n){n=int(bag.size());return true;};
    const auto at=[&](int i,Id& item){item=bag[i].first;return true;};
    const auto amount=[&](Id item,int& n){for(auto& b:bag)if(b.first==item){n=b.second;return true;}return false;};
    auto g=rp::ReadGear(count,at,amount);
    Check(g.count==3&&g.item[2]==13&&g.amount[2]==40&&!g.cut,"every item with its amount");
    Check(rp::ReadGear([](int&){return false;},at,amount).count==-1,"an unread bag is not an empty one");
    Check(rp::ReadGear([](int& n){n=-5;return true;},at,amount).count==-1,"an impossible count is refused");
    Check(rp::ReadGear(count,at,[](Id item,int& n){n=1;return item!=12;}).count==-1,"half a bag is not reported as whole");
    bag.assign(200,{7,1});const auto big=rp::ReadGear(count,at,amount);
    Check(big.cut&&big.count==rp::Gear::Most,"a long list is cut and says so");
    auto j=std::make_unique<rp::Journal>();rp::Row r{};r.gear=g;j->Add(r);r.gear={};j->Add(r);
    std::ostringstream text;j->Json(text);
    Check(text.str().find("\"itemCount\":3,\"itemsCut\":false,\"items\":[[\"11\",3],[\"12\",0],[\"13\",40]]}")!=std::string::npos&&
          text.str().find("\"itemCount\":-1,\"itemsCut\":false,\"items\":[]}")!=std::string::npos,"the items are written out");
}
inline void Downed(){
    GameInput();RunGear();
    namespace dw=standalone::downed_watch;
    auto j=std::make_unique<dw::Journal>();
    Check(!j->Due(1000,true,92,1),"nothing is read with the option off");
    j->enabled=true;unsigned during{},later{};
    // The recorded down lasted 25.5 s and the old recorder kept 1.5 s of it.
    for(Id t=1000;t<=60000;t+=16){
        const bool down=t<26500;
        if(j->Due(t,down,down?92:0,1)){dw::Row r{};r.tick=t;r.down=down;j->Put(r);(down?during:later)++;}
    }
    Check(during>=220&&later>=40&&later<=52,"the whole down and five seconds after it are read");
    Check(j->rows[j->count-1].episode==92,"the time after a down keeps its episode");
    // Revived but still on the ground: keep reading until up, for at most a minute.
    for(const Id up:{Id{20000},Id{900000}}){
        auto k=std::make_unique<dw::Journal>();k->enabled=true;Id last{};
        for(Id t=1000;t<=120000;t+=16){
            const bool down=t<5000;
            if(k->Due(t,down,down?93:0,1)){dw::Row r{};r.tick=t;r.down=down;r.posture=down||t<up?dw::Flat:3;k->Put(r);last=t;}
        }
        Check(up==20000?last>=24800&&last<=25100:last>=69500&&last<=70100,"a stuck player is read until it is up, or for a minute");
    }
    constexpr Id camera=11,move=22,image=0x140000000,manager=0x10000,set=0x20000,row=0x30000;
    std::map<std::uintptr_t,std::vector<std::uint8_t>> memory;
    const auto put=[&](std::uintptr_t at,const auto& v){auto& b=memory[at];b.resize(sizeof v);std::memcpy(b.data(),&v,sizeof v);};
    const auto read=[&](std::uintptr_t at,auto& out){
        const auto i=memory.find(at);if(i==memory.end()||i->second.size()!=sizeof out)return false;
        std::memcpy(&out,i->second.data(),sizeof out);return true;
    };
    const auto pad=manager+dw::First+dw::Player*dw::Stride;
    std::array<Id,dw::Names> names{};names[0]=camera;names[1]=move;
    put(image+dw::Controllers,manager);put(pad+dw::Sets[0],set);put(set+0x20,int{2});
    put(set,row);put(row,int{1});put(row+4,int{0});put(row+0x1b8,int{2});put(row+8,names);
    std::array<Id,dw::Names> block{};block[0]=camera;
    put(set+8,row+0x1000);put(row+0x1000,int{2});put(row+0x1004,int{1});put(row+0x11b8,int{1});put(row+0x1008,block);
    const auto limits=dw::ReadLimits(image,camera,move,read);
    Check(limits.count[0]==2&&limits.count[1]==-1,"an unreadable set is not an empty one");
    Check(limits.rows[0][0]==dw::Limit{1,0,2,true,true}&&limits.rows[0][1]==dw::Limit{2,1,1,true,false},
        "a separate block on the camera is told apart from our own allowed list");
    put(set+0x20,int{9});Check(dw::ReadLimits(image,camera,move,read).count[0]==-1,"an impossible count is refused");
    // The game's own posture state, and who changed it.
    namespace pt=standalone::posture_trace;
    constexpr Id control=0x50000,handle=0x60000,heap=0x70000,process=heap+0x40;
    put(control+0xe0,int{0});put(control+0xe4,int{2});
    Check(pt::ReadState(control,read)==pt::State{0,2,{}},"no prone process");
    put(control+0x118,handle);put(control+0x120,std::uint32_t{0x40});put(control+0x124,std::uint32_t{77});
    put(handle+8,heap);put(process+0x78,std::uint32_t{76});
    Check(!pt::ReadState(control,read).prone.alive,"an ended prone process is not read");
    put(process+0x78,std::uint32_t{77});put(process+0x223,std::uint8_t{1});put(process+0x2b0,int{2});put(process+0x2b8,int{0});
    const auto stance=pt::ReadState(control,read);
    Check(stance.prone==pt::Process{true,process,1,2,0},"the live prone process is read");
    Check(pt::ReadState(0,read)==pt::State{}&&pt::ReadState(0x99000,read)==pt::State{},"an unreadable controller is empty");
    auto journal=std::make_unique<pt::Journal>();
    pt::Event e{};e.kind=pt::Kind::Stand;e.subject=control;e.first=e.last=10;e.before=e.after=stance;e.from[0]=0xc9e153;
    journal->Put(e);e.first=e.last=20;journal->Put(e);
    Check(journal->count==1&&journal->rows[0].times==2&&journal->rows[0].first==10&&journal->rows[0].last==20,"repeats are counted, not stored");
    e.from[0]=0xcdd22a;journal->Put(e);e.after.wanted=2;journal->Put(e);
    Check(journal->count==3,"another caller or result is a new line");
    for(unsigned n=0;n<1500;++n){e.argument=int(n)+1;journal->Put(e);}
    std::ostringstream lines;journal->Json(lines,true);
    Check(journal->count==1503&&lines.str().starts_with("{\"installed\":1,\"total\":1503")&&
          lines.str().find("\"kind\":\"stand\",\"argument\":1500")!=std::string::npos&&
          lines.str().find("\"wanted\":[0,2],\"before\":[1,1,2,0]")!=std::string::npos,"the newest lines are written");
    std::cout<<"PASS r843 posture changes name their caller\n";
    dw::Row r{};r.limits=limits;r.stance=stance;r.mayStand={0,1,1};j->Put(r);std::ostringstream text;j->Json(text);
    Check(text.str().find("\"wanted\":[2,0],\"prone\":[1,1,2,0],\"mayStand\":[0,1,1]}")!=std::string::npos,"the reasons are written");
    Check(text.str().find("[2,1,1,1,0]")!=std::string::npos,"the block is written out");
    Check(text.str().find("\"game\":[0,0,0,0,0]")!=std::string::npos,"the game's own input is written beside the pointer");
}
inline void FaultMemory(){
    namespace fm=standalone::fault_memory;
    auto w=std::make_unique<fm::Window>();
    // A page that cannot be read costs only its own part.
    constexpr Id at=0x20000100;
    fm::Copy(*w,at,[](std::uint64_t from,void* out,std::size_t n){
        if(from<0x20000000)return false;std::memset(out,0x5a,n);return true;});
    Check(w->bytes==fm::Around+0x100&&w->data[fm::Around]==0x5a&&w->data[0]==0,"the readable part beside a missing page is kept");
    unsigned asked{};const auto never=[&](std::uint64_t,void*,std::size_t){++asked;return true;};
    fm::Copy(*w,0,never);fm::Copy(*w,0x1f,never);fm::Copy(*w,0xf382caeb26b77af0ULL,never);
    Check(!asked&&!w->bytes,"numbers that are not addresses are never followed");
    auto body=std::make_unique<std::array<unsigned char,0x2000>>();body->fill(0x7c);
    EXCEPTION_RECORD record{};CONTEXT context{};EXCEPTION_POINTERS info{&record,&context};
    record.ExceptionCode=EXCEPTION_ACCESS_VIOLATION;context.Rip=0x140001234;
    context.Rcx=reinterpret_cast<std::uint64_t>(body->data()+0x1000);
    fm::Observe(&info);Check(!fm::store.count,"nothing is kept before the game image is known");
    fm::Arm(0x140000000,0x10000);
    context.Rip=0x150000000;fm::Observe(&info);Check(!fm::store.count,"faults outside the game are left alone");
    context.Rip=0x140001234;record.ExceptionCode=EXCEPTION_BREAKPOINT;fm::Observe(&info);
    Check(!fm::store.count,"only access faults are kept");
    record.ExceptionCode=EXCEPTION_ACCESS_VIOLATION;SetLastError(77);fm::Observe(&info);
    const auto& f=fm::store.faults[0];
    Check(fm::store.count==1&&GetLastError()==77&&f.pc==0x1234&&f.windows[1].bytes==2*fm::Around&&f.windows[1].data[fm::Around]==0x7c,
        "a game fault keeps the memory around its registers");
    for(unsigned i=0;i<9;++i){context.Rip=0x140002000+i;fm::Observe(&info);}
    Check(fm::store.count==10&&fm::store.faults[9%fm::Faults].pc==0x2008,"the newest fault is always kept");
    fm::Arm(0,0);
}
inline void Slots(){
    namespace kw=standalone::knowledge_watch;
    constexpr Id image=0x140000000,actor=0x10000,part=0x20000,store=0x40000,bits=0x30000;
    for(const auto& kind:kw::Kinds){const Id good=image+kind.entity;
    std::vector<Id> slots(24*kw::Stride/8);for(unsigned i=0;i<24;++i)slots[i*kw::Stride/8]=good;
    standalone::knowledge_slot::Pool pool{store,0,bits,24,0,1,0,24,kw::Stride};
    bool readable=true;
    const auto read=[&](Id at,auto& out)->bool{
        const auto put=[&](const void* from){std::memcpy(&out,from,sizeof out);return true;};
        const Id component=part,table=image+kind.component,used=7;
        if(at==actor+kw::Component&&sizeof out==8)return put(&component);
        if(at==part&&sizeof out==8)return put(&table);
        if(at==part+kw::Pool&&sizeof out<=sizeof pool)return put(&pool);
        if(at==bits&&sizeof out==8)return put(&used);
        if(!readable||at<store||at+sizeof out>store+slots.size()*8)return false;
        return put(reinterpret_cast<const char*>(slots.data())+(at-store));
    };
    const auto own=std::make_unique<kw::Watch>();auto& w=*own;const kw::Key who{99,237903};
    Check(!w.Check(image,actor,who,1000,read)&&w.checks==1&&!w.damaged,"sound slots");
    Check(!w.Check(image,actor,who,1016,read)&&w.checks==1,"not every frame");
    const auto sound=slots;for(auto& word:slots)word=0;
    Check(!w.Check(image,actor,who,1060,read)&&!w.damaged&&w.moving==1,"a move still being copied is not damage");slots=sound;
    slots[18*kw::Stride/8]=0xf382caeb26b77af0ULL;const auto hurt=slots;
    readable=false;Check(!w.Check(image,actor,who,1120,read)&&!w.damaged,"an unreadable pass decides nothing");readable=true;
    Check(w.Check(image,actor,who,1200,read)&&w.damaged==1&&w.kept==1,"the damage is kept");
    const auto& d=w.rows[0];
    Check(d.slot==18&&d.bad==1&&d.capacity==24&&d.lastGood==1000&&d.tick==1200&&d.occupied==7&&d.copied&&
          d.bytes[0]==0xf382caeb26b77af0ULL,"what, where and since when");
    Check(!w.Check(image,actor,who,1300,read)&&w.damaged==1&&slots==hurt,"once per enemy and nothing is written");
    std::ostringstream text;w.Write(text);
    Check(text.str().find("\"slot\":18")!=std::string::npos&&text.str().find("f382caeb26b77af0")!=std::string::npos,"status shows it");
    pool.stride=0x700;Check(!w.Check(image,actor,{100,1},2000,read)&&w.damaged==1,"another layout is left alone");
    }
}
inline void Spawns(){
    namespace sd=standalone::spawn_distance;
    using P=standalone::evidence::Point;
    // Six safe markers were 2-6 m from the partner and six about 36 m from both.
    const P p1{0,0,0,true},p2{33,0,0,true};
    std::vector<std::pair<Id,P>> markers;
    for(unsigned i=0;i<6;++i)markers.push_back({100+i,{33.f+2+.8f*i,0,0,true}});
    for(unsigned i=0;i<6;++i)markers.push_back({200+i,{16.f+i,0,36,true}});
    int vm{};
    const auto pick=[&](sd::Choice& c,Id stock,Id now,Id scope=1){
        if(!c.Begin(&vm,scope,p1,p2))return Id{};
        for(const auto& [id,at]:markers)c.Add(&vm,id,at);
        return c.Pick(&vm,stock,now);
    };
    sd::Choice c;std::set<Id> used;
    for(unsigned i=0;i<6;++i){
        const auto stock=markers[i].first;const auto got=pick(c,stock,1000+i*200);
        Check(got>=200&&got<206&&used.insert(got).second,"six enemies take six different clear markers");
    }
    sd::Choice mixed;used.clear();
    for(Id stock:{100,200,101,201,102,202}){
        const auto got=pick(mixed,stock,1000);
        Check(used.insert(got?got:stock).second,"kept and moved enemies never share while one is free");
    }
    sd::Choice kept;Check(!pick(kept,203,1),"a clear stock marker stays");
    Check(!pick(kept,999,1),"an unlisted fallback stays with stock");
    const auto all=markers;markers.resize(6);
    Check(!pick(kept,100,1),"no clear marker keeps the stock choice");
    markers.assign(all.begin()+6,all.end());
    Check(!pick(kept,200,1)&&!pick(kept,200,1),"a list already clear is never reordered");
    markers=all;
    Check(!kept.Begin(&vm,1,p1,{})&&!kept.Pick(&vm,100,1),"no partner sample changes nothing");
    Check(kept.Begin(&vm,1,p1,p2),"open");int other{};
    for(const auto& [id,at]:markers)kept.Add(&other,id,at);
    Check(!kept.Pick(&vm,100,1),"another script cannot supply markers");
    Check(kept.Begin(&vm,1,p1,p2),"open");
    for(unsigned i=0;i<=sd::Capacity;++i)kept.Add(&vm,300+i,{0,0,90,true});
    Check(!kept.Pick(&vm,300,1),"an overlong list stays with stock");
}
inline void BossDogs(){
    namespace bi=standalone::boss_infected;
    namespace dog=standalone::dog;
    constexpr Id grab=3019055930503887968ULL,first=1345268851896123768ULL;
    constexpr unsigned rig=2282749020u;
    const auto key=bi::NamedKey(bi::Resort,grab,bi::DogType,bi::DogClass,rig);
    Check(key&&dog::Named(key)&&dog::Recipe(key)&&key==dog::NamedKey(bi::Resort,grab)&&
          key!=bi::NamedKey(bi::Resort,first,bi::DogType,bi::DogClass,rig),"each Captain dog has one key on both PCs");
    Check(!bi::NamedKey(bi::Theater,grab,bi::DogType,bi::DogClass,rig)&&!bi::NamedKey(bi::Resort,grab,bi::DogType,bi::DogClass)&&
          !bi::NamedKey(bi::Resort,grab,Id{5},bi::DogClass,rig)&&!bi::NamedKey(bi::Resort,0,bi::DogType,bi::DogClass,rig),
          "only a verified dog of this fight");
    const auto human=bi::NamedKey(bi::Resort,bi::Captain,Id{5},0x2badd30,7);
    Check(human&&!dog::Recipe(human)&&!dog::Recipe(0)&&!dog::Recipe(dog::NamedTag),"humans keep their own key");
    Check(!standalone::wave_spawns::WaveTemplate(key),"a named dog is not a wave recipe");
    bi::Census census;
    census.Activate({7,1,2,bi::Resort,6,1,true});
    Check(census.Accepts(7,bi::DogFamily)&&census.Accepts(7,2)&&!census.Accepts(7,1)&&!census.Accepts(7,0),"Captain room families");
    census.Draw(7,{grab,30,1361331},10,bi::DogFamily);
    bi::Row row{};Check(census.Take({7,1,2,bi::Resort,6,1,true},20,row)&&row.body.id==grab,"a drawn dog reaches the script pass");
    bi::Census theater;theater.Activate({7,1,2,bi::Theater,6,1,true});
    Check(!theater.Accepts(7,bi::DogFamily),"other fights have no dogs");
}
struct FakeActor {Id id{};bool operator==(const FakeActor&)const=default;};
inline void DogHold(){
    namespace dr=standalone::dog_release;using dr::Look;
    const dr::Reading first{Look::Holding,{0x100,1}},second{Look::Holding,{0x100,2}},free{Look::Free};
    dr::Queue<FakeActor> q;unsigned aborts{};dr::Reading now=first;bool standing=true;
    const auto run=[&](Id scope,Id at){q.Service(scope,at,[&](const FakeActor&){return now;},[&]{return standing;},
        [&](const FakeActor&){++aborts;return true;});};
    q.Note(1,1000,{5},first);run(1,1016);run(1,1032);
    Check(aborts==1&&q.released==1&&q.noted==1,"one hit frees one hold once");
    // Review 1 B2: every delay up to the limit, on a free dog and on a replaced hold.
    for(Id delay=8;delay<=250;delay+=8){
        q.Note(1,2000,{5},free);now=first;run(1,2000+delay);
        q.Note(1,2000,{5},first);now=second;run(1,2000+delay);now=first;run(1,2000+delay);
    }
    Check(aborts==1,"a hit never cancels a grab that began after it");
    q.Note(1,3000,{5},first);now={Look::Unreadable};run(1,3016);now=first;run(1,3032);
    Check(aborts==2,"a missed controller read is retried");
    q.Note(1,4000,{5},first);now={Look::Unreadable};run(1,4016);now=first;run(1,4300);
    q.Note(1,4500,{5},{Look::Unreadable});run(1,4516);
    q.Note(1,5000,{5},{Look::Other});run(1,5016);
    standing=false;q.Note(1,6000,{5},first);run(1,6016);standing=true;run(1,6032);
    q.Note(1,7000,{5},first);run(2,7016);run(1,7032);
    Check(aborts==2,"late hits, other pairs, a downed player and an old encounter keep their action");
    // A killing shot is offered again on every pass until the hold ends.
    for(Id at=8000;at<8100;at+=16)q.Note(1,at,{5},first);
    run(1,8100);now=free;run(1,8116);
    Check(aborts==3,"a waiting killing shot ends the hold once");
}
inline void CommandSize(){
    using standalone::assault_director::script::scaling_vm::Code;
    std::vector<Id> body,pool;Code c{body,pool};
    c.Event(1,34,{30,31,32,37,36,26,27});
    Check(body.size()==10,"the Hunted commit fits the hook that takes private commands");
    bool refused{};
    try{c.Event(1,34,{30,31,32,33,34,35,36,37});}catch(const std::runtime_error&){refused=true;}
    Check(refused&&body.size()==10,"a command too long for the hook is refused when it is built");
}
inline void Countdown(){
    namespace hp=standalone::hunted_prep;
    const hp::Room room{33,44,55,1,1};
    const auto frame=[](hp::ScriptClock& vm,hp::Channel& c,bool begin,float time,int bag,Id now){
        const auto r=vm.Poll(c,begin,30,20,0,time,bag,now);
        if(r!=hp::Update&&r!=hp::Complete)return 0u;
        std::array<Id,6> values{};for(unsigned i=0;i<6;++i)values[i]=vm.Value(i);
        const auto s=vm.Commit(c,values,{});Check(s==hp::Update||s==hp::Complete,"commit");
        return values[5]?2u:1u;
    };
    unsigned writes{},shown{};
    {
        hp::Channel c;c.Route(room,true,true,true);hp::ScriptClock vm;
        for(unsigned i=0;i<=30*32;++i){
            const auto r=frame(vm,c,!i,10+i/32.f,0,1000+i*31);writes+=r!=0;shown+=r==2;
        }
    }
    Check(writes>=30&&!shown,"thirty timer updates never restart the stock display");
    hp::Channel c;c.Route(room,true,true,true);hp::ScriptClock vm;std::vector<unsigned> at;
    for(unsigned i=0;i<=20*32;++i)
        if(frame(vm,c,!i,10+i/32.f,i>=5*32&&i<9*32,1000+i*31)==2)at.push_back(i/32);
    Check(at==std::vector<unsigned>{5,9},"the display changes once when a backpack pauses it and once when it resumes");
}
inline void Run(){
    Falls();Arrows();HealthWrites();Downed();FaultMemory();Slots();Spawns();BossDogs();DogHold();CommandSize();Countdown();
    std::puts("PASS r817 guest falls, clear spawn markers, Captain dogs, dog hold release and one Hunted display");
}
}
