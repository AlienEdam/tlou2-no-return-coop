#pragma once
#include "knowledge_slot.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <iomanip>
#include <ostream>

// r815 play 4 crashed while stock moved a stalker whose 19th knowledge slot
// held a body-part ID where its dispatch table belongs. This only reads. It
// keeps the damaged bytes and the last time the slot was good, so the next
// crash dump or status file can show what wrote there.
namespace standalone::knowledge_watch {
using Id=std::uint64_t;
using Address=knowledge_slot::Address;
inline constexpr Address Component=0x3038,Pool=0x228;
// Each stock component class and the slot class its own +0x130 method builds.
struct Kind {Address component{},entity{};};
inline constexpr std::array<Kind,3> Kinds{{{0x2b7bbd0,0x2bdc410},{0x2b92458,0x2bdc410},{0x2b9ff70,0x2bdca10}}};
inline Address EntityFor(Address image,Address table){
    for(const auto& k:Kinds)if(table==image+k.component)return image+k.entity;
    return 0;
}
inline constexpr Id Every=50;
inline constexpr unsigned Stride=0x780,Limit=64;
struct Key {Id id{},generation{};bool operator==(const Key&)const=default;};
struct Damage {
    Key who{};
    Id tick{},lastGood{};
    Address actor{},slotAt{};
    Id occupied{};
    unsigned slot{},bad{},capacity{};
    bool copied{};
    std::array<Id,Stride/8> bytes{};
};
struct Watch {
    struct Seen {Key who{};Id at{},good{};bool reported{};};
    std::array<Seen,64> seen{};
    std::array<Damage,8> rows{};
    std::atomic<unsigned> kept{};
    std::atomic<Id> checks{},damaged{},unknown{},moving{};
    std::atomic_flag busy{};
    // Read returns false on any unreadable address. Such a pass decides nothing.
    template<class Read> bool Check(Address image,Address actor,Key who,Id now,Read read){
        if(!image||!actor||!who.id||busy.test_and_set(std::memory_order_acquire))return false;
        struct Release {std::atomic_flag& f;~Release(){f.clear(std::memory_order_release);}} release{busy};
        Seen* row=nullptr;Seen* oldest=&seen[0];
        for(auto& s:seen){if(s.who==who){row=&s;break;}if(s.at<oldest->at)oldest=&s;}
        if(!row){*oldest=Seen{who};row=oldest;}
        if(row->reported||(row->at&&now-row->at<Every))return false;
        row->at=now;
        Address component{},table{},again{};knowledge_slot::Pool h{};
        if(!read(actor+Component,component)||!component||!read(component,table))return false;
        const auto wanted=EntityFor(image,table);
        if(!wanted){++unknown;return false;}
        if(!read(component+Pool,h)||!h.storage||h.storage%8||!h.occupied||h.stride!=Stride||!h.capacity||h.capacity>Limit)return false;
        Damage d{};d.who=who;d.tick=now;d.lastGood=row->good;d.actor=actor;d.capacity=static_cast<unsigned>(h.capacity);
        for(unsigned i=0;i<d.capacity;++i){
            const auto at=h.storage+Address{i}*Stride;
            if(!read(at,table))return false;
            if(table!=wanted&&!d.bad++){d.slot=i;d.slotAt=at;}
        }
        ++checks;
        // A memory move during this pass would make a sound slot look wrong.
        if(!read(actor+Component,again)||again!=component||!read(component+Pool,again)||again!=h.storage)return false;
        if(!d.bad){row->good=now;return false;}
        // Stock points the pool at its new home before it copies the slots there.
        if(d.bad==d.capacity){++moving;return false;}
        if(!read(d.slotAt,table)||table==wanted)return false;
        row->reported=true;++damaged;
        read(h.occupied,d.occupied);d.copied=read(d.slotAt,d.bytes);
        const auto n=kept.load(std::memory_order_relaxed);
        if(n<rows.size()){rows[n]=d;kept.store(n+1,std::memory_order_release);}
        return true;
    }
    void Write(std::ostream& out)const{
        out<<"{\"checks\":"<<checks<<",\"unknownKind\":"<<unknown<<",\"moving\":"<<moving<<",\"damaged\":"<<damaged<<",\"rows\":[";
        const unsigned n=kept.load(std::memory_order_acquire);
        for(unsigned i=0;i<n;++i){
            const auto& d=rows[i];
            out<<(i?",":"")<<"{\"tick\":"<<d.tick<<",\"lastGood\":"<<d.lastGood<<",\"id\":\""<<d.who.id<<"\",\"generation\":"<<d.who.generation
               <<",\"actor\":"<<d.actor<<",\"slot\":"<<d.slot<<",\"slotAt\":"<<d.slotAt<<",\"bad\":"<<d.bad<<",\"capacity\":"<<d.capacity
               <<",\"occupied\":\""<<d.occupied<<"\",\"words\":[";
            if(d.copied)for(unsigned w=0;w<d.bytes.size();++w)out<<(w?",":"")<<'"'<<std::hex<<d.bytes[w]<<std::dec<<'"';
            out<<"]}";
        }
        out<<"]}";
    }
};
inline Watch watch;
}
