// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "result_trace.hpp"
#include "impact_feedback.hpp"
#include <windows.h>
#include <bit>
#include <memory>

namespace standalone::camera_history {
using impact::Id;
using impact::Row;
using impact::Site;
enum class Kind:unsigned {Impact,Wire,Poll,Handback,Setter,Look,Block,Steer,Mouse,Shown,Slot,Assist,Rescue};
inline constexpr std::array names{"impact","wire","poll","handback","setter","look","block","steer","mouse","shown","slot","assist","rescue"};
struct Details {
    Id source{},line{},descriptor{},blend{},start{},returned{},controllerLife{},table{},pending{},sourceLine{},sourceFunction{};
    Id director{},managerLife{},slot{},revision{},overrideView{},pad{},input{},flags{},arrival{};
    std::array<float,3> forward{},local{},partner{};
    std::array<float,4> axes{};
    std::array<unsigned,4> blendWords{};
};
struct Event {
    Row row{};
    Details extra{};
    Id order{},lost{},at{};
    Kind kind{};
    bool trigger{},contact{},release{};
};
// Bounded MPSC. A stalled producer leaves a hole the consumer cannot step
// over. No game worker waits, copies a window, formats text or opens a file.
template<unsigned N> class Queue {
    // Construct a record only on admission. Avoid a 16K array of nonzero
    // initializers in the plugin image and work on the loader thread.
    static_assert(std::is_trivially_destructible_v<Event>);
    struct Cell {
        std::atomic<bool> ready{};
        union {Event value;};
        Cell()noexcept{}
    };
    std::array<Cell,N> cells_{};
public:
    std::atomic<Id> head{},tail{},drops{},active{};
    std::atomic<bool> closed{};
    bool Push(Event& e,Id now){
        ++active;
        struct Leave {std::atomic<Id>& v;~Leave(){--v;}} leave{active};
        if(closed.load())return false;
        auto pos=head.load();
        for(unsigned retry=0;retry<8;++retry){
            if(pos-tail.load()>=N)break;
            if(!head.compare_exchange_weak(pos,pos+1))continue;
            e.order=pos+1;e.lost=drops.load();e.at=now;
            auto& cell=cells_[pos%N];std::construct_at(&cell.value,e);
            cell.ready.store(true,std::memory_order_release);return true;
        }
        ++drops;return false;
    }
    const Event* Get(Id n)const{
        const auto& cell=cells_[n%N];
        return cell.ready.load(std::memory_order_acquire)?&cell.value:nullptr;
    }
    void Commit(Id until){
        for(auto i=tail.load();i<until;++i)cells_[i%N].ready.store(false,std::memory_order_release);
        tail.store(until);
    }
};
inline constexpr unsigned capacity=16384;
inline Queue<capacity> queue;
inline void (*shown)(Id,unsigned,bool){};
inline bool enabled{};
inline std::atomic<Id> bytes{},written{},errors{},capped{},discarded{},finished{},lastFrame{};
inline bool On(){return enabled&&impact::ring.enabled;}
#ifdef NR_LIMB_READ_TEST
inline void (*beforePublish)(const Event&){};
#endif
inline void Publish(Event& e){
    if(!On()||result_trace::Closing())return;
    const auto saved=GetLastError();
    if(!e.row.tick)e.row.tick=GetTickCount64();
    if(!e.row.thread)e.row.thread=GetCurrentThreadId();
    if(!e.row.frame&&e.kind!=Kind::Rescue)e.row.frame=lastFrame.load();
    if(!e.row.render)e.row.render=impact::ring.renders.load();
#ifdef NR_LIMB_READ_TEST
    if(beforePublish)beforePublish(e);
#endif
    queue.Push(e,GetTickCount64());
    SetLastError(saved);
}
inline void Capture(const Row& r,bool trigger,bool contact,bool release,const Details& d={}){
    if(!On())return;
    if(r.frame)lastFrame.store(r.frame);
    Event e{};e.row=r;e.extra=d;e.trigger=trigger;e.contact=contact;e.release=release;
    Publish(e);
}
// The receiver already owns these fields. In particular do not call the
// generic impact stamp (which resolves native handles) inside its decision.
template<class Move,class Link>
inline void Stage(Kind k,Id scope,const Link& link,const Move& m,Id now,Id arrival){
    if(!On()||!m.episode)return;
    Event e{};e.kind=k;e.trigger=true;e.release=m.ended||k==Kind::Handback;
    auto& r=e.row;r.site=e.release?Site::Release:Site::Binding;r.scope=scope;r.run=link.run;r.room=link.encounter;r.host=link.host;
    r.tick=now;r.episode=m.episode;r.wire=m.serial;r.cast.move=m.name;r.seat=2;r.direction=1;
    r.target=link.host?m.hostId:m.guestId;r.context=m.spawner;r.pc=m.ordinal;
    e.extra.arrival=arrival;Publish(e);
}
inline void Close(){queue.closed=true;}
}
