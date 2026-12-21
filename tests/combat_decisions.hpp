#pragma once
#include "limb_read_probe.hpp"
#include "../src/grapple_rescue_native.hpp"
#include "../src/stunned_runner_prompt.hpp"
#include "../src/trace_checkpoint.hpp"
#include <fstream>

namespace combat_decision_tests {
using namespace standalone;
namespace damage=rescue_damage;
namespace fit=rescue_fit;
namespace gr=grapple_rescue;
namespace si=stun_inputs;
namespace mem=native_join::native;
using U=std::uint64_t;
inline void Require(bool ok){if(!ok)throw std::runtime_error("combat recorder invariant");}
template<class T> inline void Store(U address,T value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof(value));}
struct Body {
    std::array<U,208> body{},moved{};
    std::array<U,2> slot{};
    std::array<U,12> pool{},replacement{};
    U address=U(body.data());
    guest_combat::Actor actor{};
    explicit Body(U id=101,unsigned gen=37):actor{{U(slot.data()),gen,0},id}{
        slot[1]=address;
        Store(address+0x80,actor.handle.slot);Store(address+0x94,gen);Store(address+0xc0,id);
        Store(address+0x610,U(pool.data()));pool[0]=mem::game+guest_combat::HealthVtable;
        Store(U(pool.data())+0x4c,100);Hp(70);
    }
    void Hp(int n){Store(U(pool.data())+0x40,n);}
    void Move(){
        moved=body;slot[1]=U(moved.data());replacement=pool;
        Store(slot[1]+0x610,U(replacement.data()));
    }
};
inline void HP(bool host){
    const auto priorHost=guest_combat::activeHost.exchange(host);
    const auto priorGuest=guest_combat::activeGuest.exchange(!host);
    const auto scope=enemies::scopeVersion.load();
    const U press=host?31:42;
    const U now=GetTickCount64();
    Body b;
    damage::Watch w{scope,12,press,now,123,124,{8,1,101,101},b.actor,{{99,9,0},202},host,!host,true};
    const U before=damage::first.next.load();
    damage::Arm(w);
    SetLastError(781);
    {
        guest_combat::NativeZeroWriter outer(b.pool.data(),reinterpret_cast<void*>(3344),"health debit",70.f);
        outer.Admit(b.pool.data());
        if(host){
            guest_combat::NativeZeroWriter inner(b.pool.data(),reinterpret_cast<void*>(4567),"health set",1.f);
            b.Hp(1);
        }else b.Hp(1);
    }
    Require(GetLastError()==781&&damage::first.next==before+1);
    const auto& first=damage::first.cells[(before+1)%64].value.row;
    Require(first.watch.press==press&&first.before==70&&first.after==1&&first.watch.enemy.handle.generation==37);
    Require(first.requested==(host?1.f:70.f)&&first.caller==(host?4567u:3344u));
    const auto n=damage::changes.next.load();
    b.Move();Store(b.slot[1]+0x94,38u);Store(U(b.replacement.data())+0x40,30);
    damage::Sample(scope,now+1);Require(damage::changes.next==n);
    Store(b.slot[1]+0x94,37u);
    damage::Sample(scope,now+2);
    Require(damage::changes.next==n+1&&damage::first.next==before+1);
    const auto& gap=damage::changes.cells[(n+1)%128].value.row;
    Require(gap.pool==U(b.replacement.data())&&gap.before==1&&gap.after==30&&!gap.caller);
    Store(U(b.replacement.data())+0x40,29);
    damage::Sample(scope+1,now+3);damage::Sample(scope,now+6001);
    Require(damage::changes.next==n+1);
    damage::slots.Visit([](auto& slots){slots={};});
    guest_combat::activeHost=priorHost;guest_combat::activeGuest=priorGuest;
}
inline void Storage(){
    namespace fs=std::filesystem;
    const auto dir=fs::temp_directory_path()/("combat-evidence-"+std::to_string(GetCurrentProcessId()));
    Require(fs::create_directory(dir));
    const auto named=dir/"launch.json",alias=dir/"status.json",file=dir/"mapping.bin";
    status_writer::Publication status;
    Require(status_writer::Write(alias,"{}"));
    auto reader=CreateFileW(alias.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Require(reader!=INVALID_HANDLE_VALUE&&status.Save(named,alias,"[1]",1)&&status.namedWrites==1&&!status.aliasWrites);
    CloseHandle(reader);
    Require(status.Save(named,alias,"[2]",2)&&status.aliasWrites==1&&fs::equivalent(named,alias));
    for(unsigned i=3;i<126;++i)Require(status.Save(named,alias,"["+std::to_string(i)+"]",i));
    std::string line;std::ifstream(alias)>>line;
    Require(line=="[125]"&&status.namedWrites==125&&status.lastAlias==125);
    status.recovery=dir/"recovery.json";
    reader=CreateFileW(named.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Require(reader!=INVALID_HANDLE_VALUE&&status.Save(named,named,"[126]",126)&&status.lastRecovery==126);
    CloseHandle(reader);
    std::ifstream(status.recovery)>>line;Require(line=="[126]");
    auto h=CreateFileW(file.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,CREATE_NEW,0,nullptr);
    Require(h!=INVALID_HANDLE_VALUE);
    auto mapping=CreateFileMappingW(h,nullptr,PAGE_READWRITE,0,sizeof(melee_trace::Store),nullptr);
    Require(mapping!=nullptr);
    auto* view=static_cast<melee_trace::Store*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,0));
    Require(view!=nullptr);CloseHandle(mapping);CloseHandle(h);
    fs::last_write_time(file,fs::file_time_type::clock::now()-std::chrono::hours(1));
    const auto start=fs::last_write_time(file);
    melee_trace::Checkpoint cp;
    for(unsigned i=1;i<=125;++i){
        melee_trace::Set(view->h.rings[0].write,i);
        cp.Save(file,view,i*1000ull,false);
    }
    cp.Save(file,view,125001,true);
    Require(cp.records==125&&cp.flushed==33&&cp.lastSuccess==125001&&fs::last_write_time(file)>start);
    UnmapViewOfFile(view);
    melee_trace::Header header{};
    std::ifstream(file,std::ios::binary).read(reinterpret_cast<char*>(&header),sizeof(header));
    Require(header.rings[0].write==125);
    for(auto path:{alias,named,file,status.recovery}){fs::remove(path);path+=L".tmp";fs::remove(path);}
    fs::remove(dir);
}
inline std::string Replay(bool on){
    limb_read_tests::CombatMode other(on);
    if(limb_read_tests::together)standalone::limb_record::enabled=on;
    interactions::enabled=on;
    std::ostringstream raw;
    const auto emit=[&](auto value){raw.write(reinterpret_cast<const char*>(&value),sizeof(value));};
    for(bool host:{true,false}){
        const nr_enemy::Link link{301,302,1,2,1,host,true,true};
        const gr::Grab grab{{81,101,102,3},16,gr::Variant::Wall,host};
        for(unsigned n=0;n<rescue_condition::Lines.size();++n){
            gr::Attempt id{grab,n+1ull};
            gr::Live live{grab};
            const auto line=rescue_condition::Lines[n];
            gr::Refusal why{};
            gr::StartContext context{live,link,7,UINT64_MAX,gr::Family::Fists};
            const auto trial=gr::AfterStockDecline(context,id,line,why,[]()->const char*{return nullptr;});
            rescue_reference::Row r{};r.seed.wall=true;r.seed.press=id.press;r.seed.host=host;r.seed.victimHost=host;
            r.ticket=id.press;r.move=grab.Stock(gr::Family::Fists).entry;
            rescue_condition::Observation obs{};obs.rootMatched=true;obs.line=line;obs.failedPredicate=true;
            obs.worker=(n%2)==1;obs.distance=std::bit_cast<unsigned>(1.25f);
            fit::Predicate(r,obs);
            fit::Outcome(7,n,id,host,n,false,gr::Name(why));
            gr::Message msg{id,gr::Step::Ordinary};msg.sequence=n+1ull;msg.decision=gr::ClipDecision{0,why};
            const auto packet=gr::Encode(link,msg,16);
            raw.write(reinterpret_cast<const char*>(packet.data()),packet.size());emit(trial);
            for(bool active:{false,true})for(unsigned options:{0u,16u}){
                si::Search search{7,1000,n+10ull,91,{{88,37,0},host?101ull:102ull},options,true};
                search.pass.range={search.target,2.1f,1.6f,true};si::Found(search);
                const auto add=clicker_strike_choice::NeedsHostStun(options,active,0,enemy_stun::Stun::Active);
                si::Labels(7,n+10ull,91,search.target,active,add,active);
                si::Input p{{301,302,1,2},7,1001,n+10ull,91,host,active?si::Button::Grab:si::Button::Strike};
                si::Press(p);
                emit(add);emit(gr::SelectStock(true,[&](gr::Family){return trial;}).has_value());
                for(bool outside:{false,true}){
                    guest_combat::paired_hit::Decision decision{};decision.outside=outside;
                    const float loss=decision.Loss(70.f,75.f);emit(loss);
                }
            }
        }
    }
    return raw.str();
}
inline void Matches(){
    si::Input p{{99,100,1,2},8,5000,12,91,true,si::Button::Strike};
    clicker_reaction::Row r{};
    r.host=true;r.key={p.room,{89,3,101,102},16,false};r.peerAt=1000;r.local.generation=37;
    r.peer.thrownImpact=true;r.peer.nativeStun=2;r.peer.window={512,250};r.peerEndAt=4000;
    p.search={8,4999,12,91,{{88,37,0},102},16,true};
    Require(std::string_view(si::Match(p,r))=="finder");
    ++p.search.target.handle.generation;Require(std::string_view(si::Match(p,r))=="other recent stun");
    ++p.room.run;Require(!si::Match(p,r));
    p.search.handle=false;p.search.pass.range={p.search.target,2,1,true};
    Require(std::string_view(si::Reason(p.search,p.button))=="outside stock range");
    p.search.pass.early=stun_finder::EarlyExit::TargetLookup;
    Require(std::string_view(si::Reason(p.search,p.button))=="controller target lookup returned empty");
    p.search.tick=5001;Require(!si::Recent(p,p.search));
}
inline void Run(){
    const bool old=interactions::enabled;
    interactions::enabled=true;
    Matches();HP(true);HP(false);Storage();
    const auto count=si::inputs.next.load(),fitCount=fit::ratings.next.load();
    const auto off=Replay(false);
    Require(si::inputs.next==count&&fit::ratings.next==fitCount);
    const auto on=Replay(true);
    Require(!on.empty()&&on==off&&si::inputs.next==count+128&&fit::ratings.next==fitCount+32);
    std::ostringstream out;fit::Json(out);
    for(auto name:rescue_condition::Names)Require(out.str().find(std::string("\"condition\":\"")+name+"\"")!=std::string::npos);
    interactions::enabled=old;
    std::cout<<"PASS r712 rescue health, wall predicates, stunned input and file checkpoints, equal decision bytes "<<on.size()<<'\n';
}
}
