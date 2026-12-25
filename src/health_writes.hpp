// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <ostream>

// r815 play 5: a boss copy died with no debit and no set. Four other stock
// health methods also write the value. This only reads and remembers.
namespace standalone::health_writes {
using Id=std::uint64_t;
using Address=std::uintptr_t;
enum Method:unsigned {Reset,Raise,Lower,Raw,MethodCount};
inline constexpr std::array<const char*,MethodCount> Names{"reset","raise maximum","lower maximum","raw current"};
struct Entry {Address slot{},rva{};std::size_t bytes{};Id hash{};};
inline constexpr std::array<Entry,MethodCount> Entries{{
    {0x8,0x1fec9c0,0x97,0x91ba5a78f4fd637bULL},
    {0x68,0x1fec890,0x33,0xe1c0d9ab7691b2a8ULL},
    {0x70,0x1fecdd0,0x35,0x6ca83559da167098ULL},
    {0x90,0x1fed080,0x12,0xe765f1600648f2c8ULL},
}};
struct Value {int whole{};float fraction{};};
inline bool Living(const Value& v){
    return v.whole>=0&&v.whole<=1000000&&v.fraction>=0&&v.fraction<1&&(v.whole>0||v.fraction>0);
}
inline bool Empty(const Value& v){return v.whole<=0&&!(v.fraction>0);}
struct Write {
    Id tick{};
    Address component{};
    Method method{};
    Value before{},after{};
    int amount{};
    std::array<Address,8> callers{};
};
struct Death {
    Id tick{},id{},peer{},generation{};
    Address component{};
    bool read{};
    std::array<std::uint32_t,88> words{};
};
struct Journal {
    static constexpr unsigned Limit=64;
    std::mutex lock;
    std::array<Write,Limit> writes{};
    std::array<Death,Limit> deaths{};
    Id writeCount{},deathCount{};
    std::array<std::atomic<unsigned>,MethodCount> calls{};
    std::atomic<bool> hooked{};
    // Only a living value that this call emptied is kept.
    bool Note(const Write& w){
        if(!w.component||!Living(w.before)||!Empty(w.after))return false;
        std::lock_guard guard(lock);writes[writeCount++%Limit]=w;return true;
    }
    // Keeps the first sight of each dead body, whatever killed it.
    template<class Read> bool Dead(Id tick,Id id,Id peer,Id generation,Address actor,Read read){
        if(!id||!generation||!actor)return false;
        const auto known=[&]{
            for(Id i=deathCount>Limit?deathCount-Limit:0;i<deathCount;++i){
                const auto& d=deaths[i%Limit];if(d.id==id&&d.generation==generation)return true;
            }
            return false;
        };
        {std::lock_guard guard(lock);if(known())return false;}
        Death d{tick,id,peer,generation};
        d.read=read(actor+0x610,d.component)&&d.component&&read(d.component,d.words);
        // Another thread may have kept the same body during the read.
        std::lock_guard guard(lock);if(known())return false;
        deaths[deathCount++%Limit]=d;return true;
    }
    void Json(std::ostream& out,Address image){
        struct Copy {decltype(writes) w;decltype(deaths) d;Id wn,dn;};
        auto copy=std::make_unique<Copy>();
        {std::lock_guard guard(lock);*copy={writes,deaths,writeCount,deathCount};}
        out<<"{\"hooked\":"<<hooked.load()<<",\"calls\":{";
        for(unsigned i=0;i<MethodCount;++i)out<<(i?",":"")<<'"'<<Names[i]<<"\":"<<calls[i].load();
        out<<"},\"zeroTotal\":"<<copy->wn<<",\"zeros\":[";
        const Id w0=copy->wn>Limit?copy->wn-Limit:0,d0=copy->dn>Limit?copy->dn-Limit:0;
        for(Id i=w0;i<copy->wn;++i){
            const auto& r=copy->w[i%Limit];
            out<<(i==w0?"":",")<<"{\"tick\":"<<r.tick<<",\"component\":"<<r.component<<",\"method\":\""<<Names[r.method]
               <<"\",\"amount\":"<<r.amount<<",\"before\":"<<r.before.whole<<",\"beforeFraction\":"<<r.before.fraction
               <<",\"after\":"<<r.after.whole<<",\"callers\":[";
            // Addresses inside the game are written as offsets.
            for(unsigned j=0;j<r.callers.size();++j)
                out<<(j?",":"")<<(r.callers[j]>=image&&r.callers[j]-image<0x10000000?r.callers[j]-image:r.callers[j]);
            out<<"]}";
        }
        out<<"],\"deathTotal\":"<<copy->dn<<",\"deaths\":[";
        for(Id i=d0;i<copy->dn;++i){
            const auto& r=copy->d[i%Limit];
            out<<(i==d0?"":",")<<"{\"tick\":"<<r.tick<<",\"id\":"<<r.id<<",\"peer\":"<<r.peer<<",\"generation\":"<<r.generation
               <<",\"component\":"<<r.component<<",\"read\":"<<r.read<<",\"words\":[";
            for(unsigned j=0;j<r.words.size();++j)out<<(j?",":"")<<r.words[j];
            out<<"]}";
        }
        out<<"]}";
    }
};
inline Journal journal;
}
