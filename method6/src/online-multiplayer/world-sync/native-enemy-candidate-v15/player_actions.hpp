#pragma once
// Method6 r25: passive player-action recorder (both PCs). It only reads game memory and writes two local files;
// it never changes the game, starts nothing and sends nothing over the network.
// Goal: learn how the game starts backpack, workbench, board and other non-locomotion animations on a player, so a
// later build can replay them as events instead of skeleton frames.
// Sources:
//  - the r10 state-layer request hooks (0x1602980 fade, 0x16048d0 transition, 0x1604a20 resolved), already installed:
//    a request on a layer of either player's character is counted by (player, kind, caller, layer SID, state SID);
//    requests from callers other than locomotion (LocoCaller) also go to a timeline with the character's frame position.
//  - each player's layer registry (actor+0x1b8), refreshed from the status thread every 250 ms; a layer that appears,
//    disappears or changes its enabled byte is a timeline entry, so are character changes (load, respawn).
// Player 0 = this PC's own character (PlayerSlots), 1 = the other player's character on this PC.
// Hook side: one try-lock, never waits; a busy lock only counts a skip. Files are written by the status thread:
// new timeline entries appended to NoReturnPlayerActions.jsonl (capped), counts to NoReturnPlayerActions.json.
#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "combat_observer.hpp"
#include "command_probe.hpp"
#include "../../action-follow/async_files.hpp"

namespace nr_enemy::segmented::players {
inline constexpr unsigned Players=2,LayersPer=16,StatCapacity=512,RingCapacity=4096,FileCap=20000;
inline constexpr std::uint64_t RefreshMs=250;
inline constexpr std::uintptr_t FrameOffset=0x100,ActorIdOffset=0xc0;
enum Kind : std::uint8_t {KindTransition=2,KindResolved=3,KindFade=4,KindLayer=8,KindLayerGone=9,KindCharacter=10,KindPlaying=11};
inline constexpr unsigned ParamBytes=0x120;
struct Event {std::uint64_t at{},layer{},sid{};std::uint32_t caller{};std::uint8_t player{},kind{},cls{},enabled{};std::array<float,3> pos{};
    bool hasParams{};std::array<std::uint8_t,ParamBytes> params{};}; // r29: request details (pointer-like qwords zeroed)
struct Stat {std::uint64_t layer{},sid{},count{},first{},last{};std::uint32_t caller{};std::uint8_t player{},kind{};};
struct Registered {std::uint64_t sid{};std::uintptr_t layer{};std::uint8_t cls{},enabled{};};

inline std::string Hex(std::uint64_t v){char b[24]{};std::snprintf(b,sizeof b,"\"0x%llx\"",static_cast<unsigned long long>(v));return b;}
inline std::string Num(float f){if(!std::isfinite(f))return "null";char b[32]{};std::snprintf(b,sizeof b,"%.3f",static_cast<double>(f));return b;} // r26: valid JSON
inline std::string Line(const Event& e){
    std::string o="{\"t\":"+std::to_string(e.at)+",\"p\":"+std::to_string(e.player)+",\"k\":"+std::to_string(e.kind)+",\"layer\":"+Hex(e.layer)+",\"sid\":"+Hex(e.sid);
    if(e.kind<=KindFade)o+=",\"caller\":"+Hex(e.caller);
    else if(e.kind!=KindCharacter)o+=",\"class\":"+std::to_string(e.cls)+",\"enabled\":"+std::to_string(e.enabled);
    if(e.kind==KindPlaying){std::uint64_t s[4]{};float f[8]{};std::memcpy(s,e.params.data(),32);std::memcpy(f,e.params.data()+32,32);
        o+=",\"playing\":[";for(unsigned i=0;i<4&&i<e.cls;++i){if(i)o+=',';o+="{\"sid\":"+Hex(s[i])+",\"fade\":"+Num(f[i])+",\"phase\":"+Num(f[4+i])+"}";}
        return o+"],\"after\":"+std::to_string(e.caller)+",\"pos\":["+Num(e.pos[0])+","+Num(e.pos[1])+","+Num(e.pos[2])+"]}\n";}
    if(e.hasParams){static constexpr char digits[]="0123456789abcdef";std::string h(ParamBytes*2,'0');
        for(unsigned i=0;i<ParamBytes;++i){h[2*i]=digits[e.params[i]>>4];h[2*i+1]=digits[e.params[i]&15];}o+=",\"params\":\""+h+"\"";}
    return o+",\"pos\":["+Num(e.pos[0])+","+Num(e.pos[1])+","+Num(e.pos[2])+"]}\n";
}

class Book {
public:
    std::atomic<std::uint64_t> requests{},timeline{},locoOnly{},busy{},statOverflow{},ringDropped{},refreshes{},readFailed{},
        layerChanges{},characterChanges{},written{},fileDropped{},writeFailed{};
    // Hook side. Returns the player (0/1) owning this layer and its registry SID, or -1.
    int Find(std::uintptr_t layer,std::uint64_t& sid)const{
        if(!layer)return -1;
        for(unsigned i=0;i<Players*LayersPer;++i)if(layer_[i].load(std::memory_order_relaxed)==layer){sid=layerSid_[i].load(std::memory_order_relaxed);return static_cast<int>(i/LayersPer);}
        return -1;
    }
    std::uintptr_t Actor(unsigned player)const{return player<Players?actor_[player].load(std::memory_order_acquire):0;}
    std::uintptr_t LayerAt(unsigned player,unsigned i)const{return player<Players&&i<LayersPer?layer_[player*LayersPer+i].load(std::memory_order_relaxed):0;} // r34
    // Hook side: never waits.
    // r29: params = the request's 0x120-byte parameter block (nullptr when none); pointer-like qwords are zeroed.
    static void Scrub(std::array<std::uint8_t,ParamBytes>& p){
        for(unsigned i=0;i+8<=ParamBytes;i+=8){std::uint64_t v{};std::memcpy(&v,p.data()+i,8);if(v>=0x10000000ULL&&v<=0x7fffffffffffULL&&!(v&7)){v=0;std::memcpy(p.data()+i,&v,8);}}
    }
    // r30: requests whose playing animation is read back later (layer pointer, request time, state SID).
    struct Follow {std::uintptr_t layer{};std::uint64_t at{},layerSid{},sid{};std::uint8_t player{},stage{};};
    std::array<Follow,16> follows_{};unsigned followNext_{};
    void FollowUp(std::uint64_t now,const std::array<float,3>* pos){ // status thread
        for(auto& f:follows_){if(!f.layer||f.stage>=2)continue;const std::uint64_t due=f.stage?600:250;if(now<f.at||now-f.at<due)continue;
            probe::Top t{};const bool ok=probe::ReadTop(f.layer,t,probe::SehRead);++f.stage;if(!ok)continue;
            Event e{};e.at=now;e.player=f.player;e.kind=KindPlaying;e.layer=f.layerSid;e.sid=f.sid;e.cls=static_cast<std::uint8_t>(t.count<4?t.count:4);e.caller=static_cast<std::uint32_t>(now-f.at);
            e.hasParams=true;std::memcpy(e.params.data(),t.sid.data(),32);std::memcpy(e.params.data()+32,t.fade.data(),16);std::memcpy(e.params.data()+48,t.phase.data(),16);
            if(pos)e.pos=pos[f.player<Players?f.player:0];
            AcquireSRWLockExclusive(&lock_);Push(e);ReleaseSRWLockExclusive(&lock_);++playingReads;}
    }
    std::atomic<std::uint64_t> playingReads{};
    void Request(unsigned player,std::uint8_t kind,std::uint32_t caller,std::uint64_t layerSid,std::uint64_t sid,std::uint64_t now,const std::array<float,3>& pos,bool loco,const std::uint8_t* params=nullptr,std::uintptr_t layerPtr=0){
        if(player>=Players)return;
        if(!TryAcquireSRWLockExclusive(&lock_)){++busy;return;}
        ++requests;Count(static_cast<std::uint8_t>(player),kind,caller,layerSid,sid,now);
        if(loco)++locoOnly;else {Event e{};e.at=now;e.player=static_cast<std::uint8_t>(player);e.kind=kind;e.caller=caller;e.layer=layerSid;e.sid=sid;e.pos=pos;
            if(params){e.hasParams=true;std::memcpy(e.params.data(),params,ParamBytes);Scrub(e.params);}Push(e);++timeline;
            if(layerPtr){follows_[followNext_++%follows_.size()]={layerPtr,now,layerSid,sid,static_cast<std::uint8_t>(player),0};}}
        ReleaseSRWLockExclusive(&lock_);
    }
    // Refresh side: publishes the player's layers for Find and logs registry differences.
    void Layers(unsigned player,std::uintptr_t actor,std::uint64_t actorId,const Registered* r,unsigned n,std::uint64_t now,const std::array<float,3>& pos){
        if(player>=Players)return;n=(std::min)(n,LayersPer);
        std::array<Event,2*LayersPer+1> found{};unsigned m{};
        auto& prev=prev_[player];auto& prevN=prevN_[player];
        if(actorId!=prevId_[player]){prevId_[player]=actorId;Event e{};e.at=now;e.player=static_cast<std::uint8_t>(player);e.kind=KindCharacter;e.sid=actorId;e.pos=pos;found[m++]=e;++characterChanges;}
        for(unsigned i=0;i<n;++i){bool same=false;
            for(unsigned j=0;j<prevN;++j)if(prev[j].sid==r[i].sid&&prev[j].cls==r[i].cls){same=prev[j].enabled==r[i].enabled;break;}
            if(!same){Event e{};e.at=now;e.player=static_cast<std::uint8_t>(player);e.kind=KindLayer;e.layer=r[i].sid;e.cls=r[i].cls;e.enabled=r[i].enabled;e.pos=pos;found[m++]=e;}}
        for(unsigned j=0;j<prevN;++j){bool kept=false;for(unsigned i=0;i<n;++i)if(prev[j].sid==r[i].sid&&prev[j].cls==r[i].cls)kept=true;
            if(!kept){Event e{};e.at=now;e.player=static_cast<std::uint8_t>(player);e.kind=KindLayerGone;e.layer=prev[j].sid;e.cls=prev[j].cls;e.pos=pos;found[m++]=e;}}
        for(unsigned i=0;i<LayersPer;++i){const auto k=player*LayersPer+i;
            layerSid_[k].store(i<n?r[i].sid:0,std::memory_order_relaxed);layer_[k].store(i<n?r[i].layer:0,std::memory_order_relaxed);}
        actor_[player].store(actor,std::memory_order_release);
        for(unsigned i=0;i<n;++i)prev[i]=r[i];prevN=n;
        if(!m)return;
        AcquireSRWLockExclusive(&lock_);for(unsigned i=0;i<m;++i){Push(found[i]);++layerChanges;}ReleaseSRWLockExclusive(&lock_);
    }
    void Forget(unsigned player){
        if(player>=Players)return;
        for(unsigned i=0;i<LayersPer;++i){layer_[player*LayersPer+i].store(0,std::memory_order_relaxed);}actor_[player].store(0,std::memory_order_release);
    }
    // Status thread: takes the pending timeline entries in order.
    void Drain(std::vector<Event>& out){
        out.clear();AcquireSRWLockExclusive(&lock_);
        out.reserve(count_);for(unsigned i=0;i<count_;++i)out.push_back(ring_[(head_+i)%RingCapacity]);head_=(head_+count_)%RingCapacity;count_=0;
        ReleaseSRWLockExclusive(&lock_);
    }
    std::string Json(){
        std::vector<Stat> sorted;AcquireSRWLockExclusive(&lock_);sorted.assign(stats_.begin(),stats_.begin()+used_);ReleaseSRWLockExclusive(&lock_);
        std::sort(sorted.begin(),sorted.end(),[](const Stat& a,const Stat& b){return a.count>b.count;});
        const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        std::string o="{\"recorder\":\"method6-r25-player-actions\",\"players\":\"0 = this PC's character, 1 = the other player's character\",\"requests\":"+n(requests)
            +",\"timeline\":"+n(timeline)+",\"locoOnly\":"+n(locoOnly)+",\"busy\":"+n(busy)+",\"statOverflow\":"+n(statOverflow)+",\"ringDropped\":"+n(ringDropped)
            +",\"refreshes\":"+n(refreshes)+",\"readFailed\":"+n(readFailed)+",\"layerChanges\":"+n(layerChanges)+",\"characterChanges\":"+n(characterChanges)
            +",\"written\":"+n(written)+",\"fileDropped\":"+n(fileDropped)+",\"writeFailed\":"+n(writeFailed)+",\"table\":[";
        for(std::size_t i=0;i<sorted.size();++i){const auto& s=sorted[i];if(i)o+=',';
            o+="{\"p\":"+std::to_string(s.player)+",\"k\":"+std::to_string(s.kind)+",\"layer\":"+Hex(s.layer)+",\"sid\":"+Hex(s.sid)+",\"caller\":"+Hex(s.caller)
                +",\"count\":"+std::to_string(s.count)+",\"first\":"+std::to_string(s.first)+",\"last\":"+std::to_string(s.last)+"}";}
        return o+"]}";
    }
    unsigned Pending()const{return count_;}
    unsigned Stats()const{return used_;}
private:
    void Count(std::uint8_t player,std::uint8_t kind,std::uint32_t caller,std::uint64_t layer,std::uint64_t sid,std::uint64_t now){
        for(unsigned i=0;i<used_;++i){auto& s=stats_[i];if(s.player==player&&s.kind==kind&&s.caller==caller&&s.layer==layer&&s.sid==sid){++s.count;s.last=now;return;}}
        if(used_<StatCapacity){stats_[used_++]={layer,sid,1,now,now,caller,player,kind};return;}
        ++statOverflow;
    }
    void Push(const Event& e){
        if(count_>=RingCapacity){++ringDropped;return;}
        ring_[(head_+count_)%RingCapacity]=e;++count_;
    }
    SRWLOCK lock_=SRWLOCK_INIT;
    std::array<std::atomic<std::uintptr_t>,Players*LayersPer> layer_{};std::array<std::atomic<std::uint64_t>,Players*LayersPer> layerSid_{};
    std::array<std::atomic<std::uintptr_t>,Players> actor_{};
    std::array<std::array<Registered,LayersPer>,Players> prev_{};std::array<unsigned,Players> prevN_{};std::array<std::uint64_t,Players> prevId_{};
    std::array<Stat,StatCapacity> stats_{};unsigned used_{};
    std::array<Event,RingCapacity> ring_{};unsigned head_{},count_{};
};

namespace cc=nr_combat_capture;
// r26: position is at BoundFrame +0x30 (r25 read +0x00, the binding marker, and logged nan).
inline std::array<float,3> Position(std::uintptr_t actor){std::array<float,3> p{};if(actor)cc::Read(actor+FrameOffset+0x30,p);return p;}
class Recorder {
public:
    Book book;
    // Status thread, every loop pass; reads both players' layer registries every 250 ms.
    void Refresh(std::uintptr_t game,std::uint64_t now){
        if(!game||(at_&&now>=at_&&now-at_<RefreshMs))return;at_=now;++book.refreshes;
        for(unsigned p=0;p<Players;++p){
            std::uintptr_t handle{},actor{},container{},records{};std::uint64_t id{};std::uint32_t count{};
            if(!cc::Read(game+cc::PlayerSlots+p*16,handle)||!handle||!cc::Read(handle+8,actor)||!actor||!cc::Read(actor+ActorIdOffset,id)){book.Forget(p);continue;}
            std::array<Registered,LayersPer> r{};unsigned n{};
            if(cc::Read(actor+probe::Container,container)&&container&&cc::Read(container+probe::RegistryCount,count)&&cc::Read(container+probe::Registry,records)&&records){
                for(std::uint32_t i=0;i<(std::min)(count,LayersPer);++i){
                    const auto rec=records+i*probe::RegistryStride;Registered x{};std::uint32_t cls{};
                    if(!cc::Read(rec,x.sid)||!cc::Read(rec+8,x.layer)||!x.layer||!cc::Read(rec+0x14,x.enabled)||!cc::Read(x.layer+8,cls))continue;
                    x.cls=static_cast<std::uint8_t>(cls);r[n++]=x;}
            }else ++book.readFailed;
            book.Layers(p,actor,id,r.data(),n,now,Position(actor));
        }
        std::array<std::array<float,3>,Players> pos{};for(unsigned p=0;p<Players;++p)pos[p]=Position(book.Actor(p));book.FollowUp(now,pos.data()); // r30
    }
    // Status thread: the counts file every 5 s (r26; r25 wrote it every second).
    bool SummaryDue(std::uint64_t now){if(summaryAt_&&now>=summaryAt_&&now-summaryAt_<5000)return false;summaryAt_=now;return true;}
    // Status thread: appends the new timeline entries (first write of this process replaces an older file).
    void Flush(const std::wstring& folder){
        book.Drain(batch_);if(batch_.empty())return;
        std::string text;for(const auto& e:batch_){if(book.written.load()+lines_>=FileCap){++book.fileDropped;continue;}text+=Line(e);++lines_;}
        if(text.empty())return;
        // r27: background writer; the first batch of this process replaces an older file.
        const auto path=folder+L"\\NoReturnPlayerActions.jsonl";
        if(!created_){nr::Files().Replace(path,std::move(text));created_=true;}else nr::Files().Append(path,std::move(text));
        book.written+=lines_;lines_=0;
    }
private:
    std::uint64_t at_{},summaryAt_{};bool created_{};unsigned lines_{};std::vector<Event> batch_;
};
inline Recorder recorder;
}
