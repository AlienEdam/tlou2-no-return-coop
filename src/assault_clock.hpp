#pragma once
#include "world-sync/native-enemy-candidate-v15/pose_wire.hpp"
#include "world-sync/native-enemy-candidate-v15/types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <mutex>
#include <sstream>

namespace standalone::assault_clock {
using Id=std::uint64_t;
using Link=nr_enemy::Link;
enum class Script:std::uint8_t { Hud,Manager };
constexpr Id Hud=0xea2985643833eceaULL,Manager=0x1dc41a2ec130ab87ULL;
constexpr Id Countdown=0x9f177261fb39347cULL,Repeat=0x663a27ca51b2da68ULL;
constexpr std::array<std::array<Id,3>,2> Variables{{
    {Countdown,0xa61278cfa41fc751ULL,0x254979ebfebab098ULL},
    {0x3f2dab8d17ed29acULL,Repeat,0}
}};
constexpr unsigned Index(Script s){return static_cast<unsigned>(s);}
constexpr unsigned Count(Script s){return s==Script::Hud?3:2;}
constexpr Id SampleFreshMs=500,OwnerLeaseMs=1000,SendEveryMs=40;
constexpr unsigned Header=4+1+1+2+8+8+4+4+8+8+8;
struct Instance {Id address{};std::uint32_t generation{};bool operator==(const Instance&)const=default;};
struct Value {float seconds{};std::uint16_t restart{};bool paused{};};
struct Frame {
    Script script{};Id state{};Instance owner{};
    float gameDelta{};bool ticking{};
    std::array<Value,3> values{};
};
struct Packet {
    Script script{};Id host{},guest{},map{},state{},serial{};
    std::uint32_t run{},encounter{};
    std::uint16_t age{};bool ticking{};
    std::array<Value,3> values{};
};
inline bool Marker(std::span<const std::uint8_t> b){return b.size()>=4&&!std::memcmp(b.data(),"NAC1",4);}
inline nr_enemy::pose::Out Encode(const Packet& p){
    nr_enemy::pose::Out w;w.Put(0x3143414e,4);w.Put(Index(p.script),1);w.Put(p.ticking,1);w.Put(p.age,2);
    w.Put(p.host,8);w.Put(p.guest,8);w.Put(p.run,4);w.Put(p.encounter,4);w.Put(p.map,8);w.Put(p.state,8);w.Put(p.serial,8);
    for(unsigned i=0;i<Count(p.script);++i){const auto& v=p.values[i];w.F32(v.seconds);w.Put(v.restart,2);w.Put(v.paused,1);}
    return w;
}
inline bool Decode(std::span<const std::uint8_t> bytes,Packet& p){
    if(!Marker(bytes)||bytes.size()<Header)return false;
    nr_enemy::pose::In r{bytes};r.Get(4);const auto script=r.Get(1),tick=r.Get(1);
    if(script>1||tick>1)return false;
    p.script=static_cast<Script>(script);p.ticking=tick!=0;
    if(bytes.size()!=Header+7*Count(p.script))return false;
    p.age=static_cast<std::uint16_t>(r.Get(2));p.host=r.Get(8);p.guest=r.Get(8);
    p.run=static_cast<std::uint32_t>(r.Get(4));p.encounter=static_cast<std::uint32_t>(r.Get(4));
    p.map=r.Get(8);p.state=r.Get(8);p.serial=r.Get(8);
    if(p.age>=SampleFreshMs||!p.host||!p.guest||p.host==p.guest||!p.run||!p.encounter||!p.map||!p.state||!p.serial)return false;
    for(unsigned i=0;i<Count(p.script);++i){
        auto& v=p.values[i];v.seconds=r.F32();v.restart=static_cast<std::uint16_t>(r.Get(2));const auto paused=r.Get(1);
        if(!std::isfinite(v.seconds)||paused>1)return false;
        v.paused=paused!=0;
    }
    return r.ok;
}
enum class Decision { Apply,Close,Stopped,Stale,State,Serial,NearZero,Large,Multiple,Changed };
inline Decision Compare(float local,const Value& from,std::uint16_t restart,bool ticking,Id age,float& target){
    if(age>=SampleFreshMs)return Decision::Stale;
    if(local<=0)return Decision::Stopped;
    if(from.restart!=restart)return Decision::Serial;
    target=from.seconds-(ticking&&!from.paused?static_cast<float>(age)/1000.f:0.f);
    const auto drift=std::fabs(target-local);
    if(drift<=.10f)return Decision::Close;
    if(local<=.25f||target<=.25f)return Decision::NearZero;
    return drift<4.f?Decision::Apply:Decision::Large;
}
struct Observation {
    Id host{},guest{},map{},state{},seq{},field{},at{},hostSampleAge{};
    std::uint32_t run{},encounter{};
    std::uint16_t restart{};
    float local{},published{},target{};bool counting{};
};
struct InstanceClock {
    Instance owner{};Id at{},otherAt{},sentAt{},state{};
    std::array<Value,3> values{};
    bool ticking{};
};
struct Received {Packet sample{};Id at{};};
struct Publication {
    Id host{},guest{},map{},state{},field{},first{},last{};
    std::uint32_t run{},encounter{};std::uint16_t restart{};
};
class Channel {
    std::mutex lock_;Link route_{};Id version_{},map_{};
    std::array<InstanceClock,2> locals_{};
    std::array<Received,2> incoming_{};
    std::array<Id,2> next_{},accepted_{};
    Id writes_{},packets_{},publicationCount_{};
    std::array<Publication,64> publications_{};
    std::array<std::array<Id,3>,2> latest_{};
    void Published(const Packet& p){
        const auto script=Index(p.script);
        for(unsigned i=0;i<Count(p.script);++i){
            const auto& value=p.values[i];auto& slot=latest_[script][i];
            if(value.seconds<=0){slot=0;continue;}
            if(slot&&publicationCount_-slot<publications_.size()){
                auto& row=publications_[(slot-1)%publications_.size()];
                if(row.host==p.host&&row.guest==p.guest&&row.run==p.run&&row.encounter==p.encounter&&row.map==p.map&&
                   row.state==p.state&&row.restart==value.restart&&row.last+1==p.serial){row.last=p.serial;continue;}
            }
            slot=++publicationCount_;
            publications_[(slot-1)%publications_.size()]={p.host,p.guest,p.map,p.state,Variables[script][i],p.serial,p.serial,p.run,p.encounter,value.restart};
        }
    }
    std::array<Id,10> decisions_{};
    std::array<Observation,64> journal_{};
    bool Select(const Link& link,Id version,Id now){
        if(!version||version<version_||!link.Fresh(now)||!link.run||!link.encounter)return false;
        if(version!=version_){version_=version;route_=link;map_=0;locals_={};incoming_={};next_={};accepted_={};latest_={};}
        return route_.Same(link)&&route_.host==link.host;
    }
    static bool Multiple(const InstanceClock& s,Id now){return s.otherAt&&now>=s.otherAt&&now-s.otherAt<OwnerLeaseMs;}
    static Id Age(Id now,Id at){return now>=at?now-at:UINT64_MAX;}
public:
    template<class Write>
    void Tick(const Link& link,Id version,Id map,Id now,const Frame& frame,Write write){
        if(!map||!now||!frame.owner.address||!frame.owner.generation||!frame.state||Index(frame.script)>1||
           !std::isfinite(frame.gameDelta)||frame.gameDelta<0)return;
        const auto count=Count(frame.script);
        for(unsigned i=0;i<count;++i)if(!std::isfinite(frame.values[i].seconds))return;
        std::lock_guard guard(lock_);
        if(!Select(link,version,now))return;
        if(map_!=map){map_=map;locals_={};incoming_={};}
        const auto index=Index(frame.script);auto& track=locals_[index];const auto& remote=incoming_[index];
        const bool moved=track.owner!=frame.owner;
        if(moved&&track.owner.address&&track.owner.address!=frame.owner.address&&Age(now,track.at)<=OwnerLeaseMs){
            track.otherAt=now;++decisions_[static_cast<unsigned>(Decision::Multiple)];return;
        }
        if(moved){track={};track.owner=frame.owner;}
        const bool multiple=Multiple(track,now);
        const auto sinceReceipt=Age(now,remote.at);
        const Id sampleAge=remote.at&&sinceReceipt<SampleFreshMs?sinceReceipt+remote.sample.age:SampleFreshMs;
        for(unsigned i=0;i<count;++i){
            const auto& local=frame.values[i];auto& known=track.values[i];
            const auto expected=(std::max)(0.f,known.seconds-(frame.ticking&&!local.paused?frame.gameDelta:0.f));
            if(moved)known.restart=local.seconds>0?1:0;
            else if(local.seconds>0&&std::fabs(local.seconds-expected)>.002f)++known.restart;
            known.seconds=local.seconds;known.paused=local.paused;
            if(link.host||!remote.at)continue;
            float target{};
            auto decision=multiple?Decision::Multiple:remote.sample.state!=frame.state?Decision::State:
                Compare(local.seconds,remote.sample.values[i],known.restart,remote.sample.ticking,sampleAge,target);
            if(decision==Decision::Apply){
                if(write(i,local.seconds,target)){
                    known.seconds=target;
                    journal_[writes_++%journal_.size()]={link.hostBoot,link.joinBoot,map,frame.state,remote.sample.serial,
                        Variables[index][i],now,sampleAge,link.run,link.encounter,known.restart,local.seconds,remote.sample.values[i].seconds,target,remote.sample.ticking&&!remote.sample.values[i].paused};
                }else decision=Decision::Changed;
            }
            ++decisions_[static_cast<unsigned>(decision)];
        }
        track.at=now;track.state=frame.state;track.ticking=frame.ticking;
    }
    template<class Sign,class Send> void SendSamples(const Link& link,Id version,Id now,Sign sign,Send send){
        if(!link.host)return;
        std::array<Packet,2> batch{};unsigned n{};
        {
            std::lock_guard guard(lock_);
            if(!Select(link,version,now)||!map_)return;
            for(unsigned i=0;i<locals_.size();++i){
                auto& s=locals_[i];const auto age=Age(now,s.at);
                if(!s.at||age>=SampleFreshMs||Multiple(s,now)||(s.sentAt&&Age(now,s.sentAt)<SendEveryMs))continue;
                if(std::none_of(s.values.begin(),s.values.begin()+Count(static_cast<Script>(i)),[](const Value& v){return v.seconds>0;}))continue;
                s.sentAt=now;++packets_;
                batch[n++]={static_cast<Script>(i),link.hostBoot,link.joinBoot,map_,s.state,++next_[i],link.run,link.encounter,
                            static_cast<std::uint16_t>(age),s.ticking,s.values};
                Published(batch[n-1]);
            }
        }
        for(unsigned i=0;i<n;++i){
            auto out=Encode(batch[i]);const auto mac=sign(std::span<const std::uint8_t>(out.bytes));
            out.bytes.insert(out.bytes.end(),mac.begin(),mac.end());send(std::span<const std::uint8_t>(out.bytes));
        }
    }
    template<class Verify> bool Receive(std::span<const std::uint8_t> bytes,const Link& link,Id version,Id now,Verify verify){
        if(link.host||!link.Fresh(now)||bytes.size()<Header+32||bytes.size()>Header+21+32)return false;
        const auto body=bytes.first(bytes.size()-32);Packet p;
        if(!verify(body,bytes.last(32))||!Decode(body,p)||p.host!=link.hostBoot||p.guest!=link.joinBoot||p.run!=link.run||p.encounter!=link.encounter)return false;
        std::lock_guard guard(lock_);if(!Select(link,version,now)||p.map!=map_)return false;
        const auto index=Index(p.script);if(p.serial<=accepted_[index])return false;
        accepted_[index]=p.serial;incoming_[index]={p,now};return true;
    }
    std::string Json(){
        std::array<Observation,64> events{};std::array<Id,10> decisions{};std::array<Publication,64> published{};Id writes{},sent{},count{};
        {std::lock_guard guard(lock_);events=journal_;decisions=decisions_;writes=writes_;sent=packets_;published=publications_;count=publicationCount_;}
        std::ostringstream out;out<<"{\"sent\":"<<sent<<",\"writes\":"<<writes<<",\"stateSkips\":"<<decisions[static_cast<unsigned>(Decision::State)]
            <<",\"serialSkips\":"<<decisions[static_cast<unsigned>(Decision::Serial)]<<",\"nearZeroSkips\":"<<decisions[static_cast<unsigned>(Decision::NearZero)]
            <<",\"staleSkips\":"<<decisions[static_cast<unsigned>(Decision::Stale)]<<",\"multipleSkips\":"<<decisions[static_cast<unsigned>(Decision::Multiple)]
            <<",\"events\":[";
        const auto start=writes>events.size()?writes-events.size():0;
        for(Id i=start;i<writes;++i){
            const auto& e=events[i%events.size()];if(i!=start)out<<',';
            out<<"{\"order\":"<<i+1<<",\"hostBoot\":"<<e.host<<",\"guestBoot\":"<<e.guest<<",\"run\":"<<e.run<<",\"encounter\":"<<e.encounter
               <<",\"map\":"<<e.map<<",\"state\":"<<e.state<<",\"field\":"<<e.field<<",\"sample\":"<<e.seq<<",\"restart\":"<<e.restart
               <<",\"ageMs\":"<<e.hostSampleAge<<",\"local\":"<<e.local<<",\"host\":"<<e.published<<",\"applied\":"<<e.target<<",\"counting\":"<<(e.counting?"true":"false")<<"}";
        }
        out<<"],\"published\":[";
        const auto first=count>published.size()?count-published.size():0;
        for(Id i=first;i<count;++i){
            const auto& p=published[i%published.size()];if(i!=first)out<<',';
            out<<"{\"hostBoot\":"<<p.host<<",\"guestBoot\":"<<p.guest<<",\"run\":"<<p.run<<",\"encounter\":"<<p.encounter
               <<",\"map\":"<<p.map<<",\"state\":"<<p.state<<",\"field\":"<<p.field<<",\"first\":"<<p.first<<",\"last\":"<<p.last
               <<",\"restart\":"<<p.restart<<"}";
        }
        out<<"]}";return out.str();
    }
};
inline Channel clocks;
}
