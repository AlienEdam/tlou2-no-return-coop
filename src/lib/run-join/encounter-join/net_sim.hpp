#pragma once
// Diagnostics kit (2026-11-20): fake network conditions for two-PC tests on the home network. The Join module's UDP receive
// (join_net.hpp Udp::Receive) holds each datagram for NetDelayMs plus 0..NetJitterMs (uniform, so datagrams can arrive out of
// order) and drops NetLossPct percent, so a LAN test behaves like an internet link. Receive side only: each PC delays what it
// receives, so set the same values on both PCs for both directions. Everything the Join module receives is delayed (session,
// board, enemy book, enemy state stream, AnimCmdList replay, hub beats); the player movement of NoReturnOnline.asi has its
// own socket and is not. Off (the socket is read directly) unless one of the three is set in [NoReturnEncounterJoin].
// Network thread only (Pump): no locks; the queue is allocated once.
#include <winsock2.h>
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace nr_netsim {

inline std::atomic<unsigned> delayMs{},jitterMs{},lossPct{};
inline std::atomic<std::uint64_t> held{},delivered{},dropped{},overflow{},maxQueued{},latestDueUs{};
inline bool On(){return delayMs.load(std::memory_order_relaxed)||jitterMs.load(std::memory_order_relaxed)||lossPct.load(std::memory_order_relaxed);}
inline void Configure(unsigned delay,unsigned jitter,unsigned loss){
    delayMs.store((std::min)(delay,2000u));jitterMs.store((std::min)(jitter,1000u));lossPct.store((std::min)(loss,90u));
}
inline std::uint64_t NowUs(){
    LARGE_INTEGER f{},c{};QueryPerformanceFrequency(&f);QueryPerformanceCounter(&c);
    const auto q=static_cast<std::uint64_t>(c.QuadPart),r=static_cast<std::uint64_t>(f.QuadPart);
    return q/r*1000000ULL+q%r*1000000ULL/r;
}

class Queue {
public:
    static constexpr std::size_t Capacity=1024,MaxBytes=1280;
private:
    struct Item {std::uint64_t dueUs{},readAt{};sockaddr_in from{};int size{};std::uint16_t stored{};std::array<std::uint8_t,MaxBytes> data{};};
    std::vector<Item> items_;std::uint64_t rng_{0x9e3779b97f4a7c15ULL};
    std::uint32_t Next(){rng_^=rng_<<13;rng_^=rng_>>7;rng_^=rng_<<17;return static_cast<std::uint32_t>(rng_>>32);}
public:
    std::size_t Size()const{return items_.size();}
    std::uint64_t OldestRead()const{
        std::uint64_t oldest{};
        for(const auto& item:items_)if(item.readAt&&(!oldest||item.readAt<oldest))oldest=item.readAt;
        return oldest;
    }
    void Seed(std::uint64_t seed){rng_=seed?seed:0x9e3779b97f4a7c15ULL;}
    // read(from, buffer) is the real socket read (-1: nothing waiting, else the size it reports). Everything waiting is taken
    // into the queue first; then the earliest datagram that is due is handed out (copied into `buffer`), or -1.
    template<class Read> int Receive(sockaddr_in& from,std::span<std::uint8_t> buffer,Read&& read,std::uint64_t nowUs=0,std::uint64_t* readAt=nullptr){
        if(items_.capacity()<Capacity)items_.reserve(Capacity);
        const auto now=nowUs?nowUs:NowUs();
        for(int k=0;k<512;++k){
            sockaddr_in f{};const int n=read(f,buffer);if(n<0)break;
            if(n==0||static_cast<std::size_t>(n)>buffer.size()||static_cast<std::size_t>(n)>MaxBytes)continue;
            const unsigned loss=lossPct.load(std::memory_order_relaxed);
            if(loss&&Next()%100u<loss){++dropped;continue;}
            if(items_.size()>=Capacity){++overflow;continue;}
            Item it{};it.from=f;it.size=n;it.stored=static_cast<std::uint16_t>((std::min)({static_cast<std::size_t>(n),buffer.size(),MaxBytes}));
            if(readAt)it.readAt=*readAt;
            std::memcpy(it.data.data(),buffer.data(),it.stored);
            const std::uint64_t jitter=jitterMs.load(std::memory_order_relaxed)*1000ULL;
            it.dueUs=now+delayMs.load(std::memory_order_relaxed)*1000ULL+(jitter?Next()%(jitter+1):0);
            latestDueUs.store(it.dueUs,std::memory_order_relaxed);
            items_.push_back(it);++held;
            auto peak=maxQueued.load(std::memory_order_relaxed);
            while(items_.size()>peak&&!maxQueued.compare_exchange_weak(peak,items_.size(),std::memory_order_relaxed)){}
        }
        std::size_t best=items_.size();
        for(std::size_t i=0;i<items_.size();++i)if(items_[i].dueUs<=now&&(best==items_.size()||items_[i].dueUs<items_[best].dueUs))best=i;
        if(best==items_.size())return -1;
        const auto& it=items_[best];from=it.from;std::memcpy(buffer.data(),it.data.data(),(std::min)(static_cast<std::size_t>(it.stored),buffer.size()));
        if(readAt)*readAt=it.readAt;
        const int size=it.size;items_[best]=items_.back();items_.pop_back();++delivered;return size;
    }
};
inline Queue queue;

inline std::string Json(){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load(std::memory_order_relaxed));};
    return "{\"on\":"+std::string(On()?"true":"false")+",\"delayMs\":"+std::to_string(delayMs.load())+",\"jitterMs\":"+std::to_string(jitterMs.load())
        +",\"lossPct\":"+std::to_string(lossPct.load())+",\"held\":"+n(held)+",\"delivered\":"+n(delivered)+",\"dropped\":"+n(dropped)
        +",\"overflow\":"+n(overflow)+",\"maxQueued\":"+n(maxQueued)+"}";
}

} // namespace nr_netsim
