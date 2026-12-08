#pragma once
#include "../src/action_group_observer.hpp"
#include "../src/partner_navigation.hpp"
#include "../src/scheduler_waits.hpp"
#include <map>
#include <vector>

namespace holdout_stability_tests {
namespace ag=standalone::action_group;
namespace nav=standalone::navigation;
namespace sw=standalone::scheduler_waits;
using Word=std::uint64_t;
inline unsigned enables{},disables{},nonpositive{};
inline std::array<Word,4> received{};
inline Word Enable(Word manager,unsigned group,Word third,Word fourth) {
    received={manager,group,third,fourth}; ++enables;
    auto* entry=reinterpret_cast<int*>(manager+0x88);
    entry[0]=static_cast<int>(group); entry[1]=1;
    *reinterpret_cast<int*>(manager+0x4888)=1;
    return 231;
}
inline Word Disable(Word manager,unsigned group,Word third,Word fourth) {
    received={manager,group,third,fourth}; ++disables;
    auto& depth=*reinterpret_cast<int*>(manager+0x4888);
    auto& count=*reinterpret_cast<int*>(manager+0x8c);
    if (depth && count<=0) ++nonpositive;
    else if (depth && --count==0) --depth;
    return 49;
}
inline void Input() {
    using nav::mem::Handle;
    alignas(16) std::array<unsigned char,0x4900> manager{};
    alignas(16) std::array<std::array<unsigned char,0x100>,3> bodies{};
    std::array<std::array<Word,2>,3> slots{}, components{};
    std::array<Handle,2> seats{};
    const auto previousGame=nav::mem::game;
    const auto previousCurrent=nav::current,previousOld=nav::previous;
    nav::mem::game=reinterpret_cast<Word>(seats.data())-0x41227b0;
    const Word root=reinterpret_cast<Word>(manager.data());
    for (unsigned i=0;i<3;++i) {
        const unsigned gen=i==0?38151u:42750u;
        const Word body=reinterpret_cast<Word>(bodies[i].data());
        const Word slot=reinterpret_cast<Word>(&slots[i==2?1:i]);
        slots[i][1]=body;
        components[i][1]=body;
        std::memcpy(bodies[i].data()+0x80,&slot,8);
        std::memcpy(bodies[i].data()+0x94,&gen,4);
        if (i<2) seats[i]={slot,gen,0};
    }
    auto log=std::make_unique<ag::Journal>();
    auto* oldLog=ag::journal.exchange(log.get());
    nav::EndConstruction(components[1][1],seats[1]);
    auto call=[&](bool enable,unsigned actor) {
        return ag::Dispatch(enable,enable?Enable:Disable,root,root,2,17,23,reinterpret_cast<Word>(&components[actor]));
    };
    enables=disables=nonpositive=0;
    Check(call(true,0)==231 && received==std::array<Word,4>{root,2,17,23},"physical input enables stock group two");
    const auto active=manager;
    Check(!call(false,1) && !disables && manager==active,"partner cannot remove the owner's enabled input group");
    Check(call(false,0)==49 && disables==1,"physical stock disable returns its native result");
    const auto absent=manager;
    slots[1][1]=components[2][1];
    Check(!call(true,2) && manager==absent,"relocated replica cannot enable the owner's absent group");
    Check(log->partnerEnables==1 && log->partnerDisables==1 && log->physicalEnables==1 && log->physicalDisables==1,
          "premise and physical controls count actual dispatches");
    ag::journal.store(nullptr);
    *reinterpret_cast<int*>(manager.data()+0x4888)=1;  // r317 selected group 2 and read a nonpositive count.
    Check(!call(false,1) && !nonpositive && disables==1,"old partner body remains fenced without the recorder");
    Check(call(false,0)==49 && nonpositive==1,"physical stock refusal remains observable");
    const unsigned stale=42751;
    std::memcpy(bodies[1].data()+0x94,&stale,4);
    Check(call(true,1)==231 && enables==2,"a reused body with a different generation follows stock");
    ag::journal.store(oldLog); nav::current=previousCurrent; nav::previous=previousOld; nav::mem::game=previousGame;
    std::puts("PASS r318 only the recorded partner lifetime skips its two physical input group calls");
}
inline Word compactManager{};
inline void RetailCompaction(Word manager) {
    compactManager=manager;
    standalone::process_activity::Note(standalone::process_activity::Event::LifetimeForgotten,0,0,0x123456,42750);
}
inline void Activity() {
    namespace pa=standalone::process_activity;
    auto log=std::make_unique<pa::Journal>();
    auto* old=pa::mapped.exchange(log.get());
    const auto enter=pa::compactEntered.load(),exit=pa::compactExited.load();
    const auto op=pa::Note(pa::Event::RetireEntered,0,0x2222,0x123456,42750);
    pa::ObserveCompaction(&RetailCompaction,0x12345678);
    pa::Note(pa::Event::RetireReturned,op,0x2222,0x123456,42750);
    const auto s=pa::Latest();
    Check(compactManager==0x12345678 && s.count==3 && s.rows[0][4]==s.rows[2][4] &&
          s.rows[0][7]==0x123456 && s.rows[0][8]==42750 && s.rows[0][12]==0 &&
          s.rows[1][10]==enter+1 && s.rows[1][11]==exit && s.rows[1][12]==1 &&
          s.rows[2][11]==exit+1 && s.rows[2][12]==0,"native compaction and actor lifetime chronology");
    pa::mapped.store(old);
    std::puts("PASS r318 process operations retain lifetime and timing against the stock compaction call");
}
inline void Scheduler() {
    const Word image=0x140000000, scheduler=0x30000000, table=scheduler+0x5e00;
    const Word job=0x444000, counter=0x555000, node=0x666000, array=0x777000;
    std::map<Word,std::vector<unsigned char>> memory;
    auto put=[&](Word at,const auto& v) {
        const auto* bytes=reinterpret_cast<const unsigned char*>(&v);
        memory[at]={bytes,bytes+sizeof(v)};
    };
    auto read=[&](Word at,auto& v) {
        auto it=memory.find(at);
        if(it==memory.end() || it->second.size()<sizeof(v)) return false;
        std::memcpy(&v,it->second.data(),sizeof(v)); return true;
    };
    put(image+0x4249f80,scheduler);
    std::array<Word,4> head{node,0,job,1};
    std::array<Word,22> row{};
    row[0]=image+0x2b17b0; row[1]=17; row[2]=counter; row[3]=counter; row[5]=3; row[7]=1; row[21]=0x888000;
    std::array<Word,7> metadata{image+0x2afcd40,307,image+0x2afcd90,12345,0,0,7};
    put(table+0x20,head); put(job,row); put(counter,metadata);
    put(node,std::array<Word,2>{array,0}); put(array,std::array<Word,6>{0,0,0,counter,2,1});
    auto capture=[&]{return sw::Capture(image,6060,1000,read);};
    const auto s=capture();
    Check(s.header && s.stable && s.count==2 && !s.truncated && !s.unreadable,"both native wait lists readable");
    Check(s.waits[0].stable && s.waits[0].callback==row[0] && s.waits[0].fiberSlot==0x888000 &&
          s.waits[0].depends[0].fields[6]==7 && s.waits[0].target[0]==3 && s.waits[0].finishes.address==counter &&
          s.waits[1].array && s.waits[1].depends[0].address==counter && s.waits[1].target[0]==2,
          "retail job and array inputs retain identity, actual count and independent wake targets");
    head[3]=50; put(table+0x20,head); memory.erase(counter); put(node,std::array<Word,2>{array,node});
    const auto partial=capture();
    Check(partial.truncated && partial.changing && partial.unreadable && !partial.waits[0].depends[0].read,
          "bounded and missing evidence cannot become zero work");
    memory.clear(); Check(!capture().header,"omitted scheduler page stays unmeasured");
    std::puts("PASS r318 stale frames capture bounded retail job and array dependencies with native counter values");
}
}
