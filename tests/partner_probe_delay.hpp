#pragma once
#include "../src/tw_player_state.hpp"
#ifndef NR_DELAY_PARENT
#include "../src/partner_velocity.hpp"
#endif
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <thread>

namespace partner_probe_delay_tests {
namespace wire=standalone::tw_state;
namespace motion=standalone::tw_movement;
struct Sample { unsigned seq{};double at{};motion::Locator pose{}; };
struct Arrival { double at{};std::size_t index{};bool animation{}; };
struct Result {
    std::uint64_t draws{},hash=14695981039346656037ull,reordered{},bursts{};
    double maxSpeed{};
    void Hash(std::uint32_t value){hash^=value;hash*=1099511628211ull;}
};
inline void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline wire::Frame Living(const Sample& s){
    wire::Frame f{};f.seq=s.seq;f.lifeStartSeq=1;f.ownerAlive=true;f.locator=s.pose;
    return f;
}
inline auto Queue(const std::vector<Sample>& samples,unsigned delay){
    std::vector<Arrival> arrivals;
    for(std::size_t i=0;i<samples.size();++i){
        for(bool animation:{false,true}){
            const unsigned phase=static_cast<unsigned>(i%16);
            const int jitter=delay==11?static_cast<int>((i+animation)%3)-1:
                static_cast<int>((i*17+13*animation)%37)-18;
            double at=1000.+samples[i].at+delay+jitter;
            // Hold six consecutive samples and deliver the batch on one receive tick.
            if(delay!=11&&phase<6)
                at=(std::max)(at,1000.+samples[(std::min)(i+5-phase,samples.size()-1)].at+delay+36.);
            arrivals.push_back({at,i,animation});
        }
    }
    std::stable_sort(arrivals.begin(),arrivals.end(),[](const Arrival& a,const Arrival& b){return a.at<b.at;});
    return arrivals;
}
inline bool Clock(std::uint32_t seq,wire::Span bytes,double at){
    return motion::peer.Animation(seq,static_cast<std::uint32_t>(native_join::Get(bytes.data()+4,4)),at)!=0;
}
inline Result Replay(const std::vector<Sample>& samples,unsigned delay){
    wire::Channel channel;
    const wire::Identity owner{{31,41,1},55,7};
    constexpr std::uint64_t ticket=71;
    channel.Bind(ticket,owner.place,owner.look);channel.oneWayMs=static_cast<double>(delay);
    const auto arrivals=Queue(samples,delay);
    std::size_t next=0;Result result;
    motion::Locator previous{};double previousAt{};
    constexpr double frameMs=1000./60.;
    for(unsigned frame=0;;++frame){
        const double at=1000.+frame*frameMs;
        if(at>arrivals.back().at+160.)break;
        while(next<arrivals.size()&&arrivals[next].at<=at){
            const auto arrival=arrivals[next];
            const auto& s=samples[arrival.index];
            if(next&&arrivals[next-1].at==arrival.at&&arrivals[next-1].index!=arrival.index)++result.bursts;
            const auto us=static_cast<std::uint64_t>(1000000.+s.at*1000.);
            const auto kind=arrival.animation?wire::Kind::Animation:wire::Kind::State;
            join_flow::Datagram payload;
            if(arrival.animation){
                payload.resize(12);
                native_join::Put(payload.data(),s.seq,4);
                native_join::Put(payload.data()+4,static_cast<std::uint32_t>(us/1000),4);
                native_join::Put(payload.data()+9,1,2);
            }else payload=wire::Encode(Living(s));
            if(!channel.Receive({kind,owner,s.seq,us},payload,ticket,static_cast<std::uint64_t>(arrival.at),arrival.at))
                ++result.reordered;
            ++next;
        }
        wire::Remote current;motion::Display draw;
        const auto dispatch=[at](double){return at;};
        channel.PumpWith(ticket,owner.place,owner.look,Clock,dispatch,&current);
        if(!channel.DrawPrepared(ticket,owner.place,owner.look,at,frameMs,current,draw)||!draw.locatorValid)continue;
        Require(motion::detail::StockSane(draw.locator),"finite receiver draw");
        if(result.draws){
            double square=0.;
            for(unsigned j=0;j<3;++j){
                const double delta=static_cast<double>(draw.locator.position[j])-previous.position[j];
                square+=delta*delta;
            }
            result.maxSpeed=(std::max)(result.maxSpeed,std::sqrt(square)*1000./(at-previousAt));
        }
        previous=draw.locator;previousAt=at;++result.draws;
        result.Hash(frame);result.Hash(draw.sourceSeq);result.Hash(draw.upperSeq);
        result.Hash(std::bit_cast<std::uint32_t>(draw.fraction));
        for(float v:draw.locator.position)result.Hash(std::bit_cast<std::uint32_t>(v));
        for(float v:draw.locator.rotation)result.Hash(std::bit_cast<std::uint32_t>(v));
    }
    Require(result.draws&&next==arrivals.size(),"drain delayed receiver");
    channel.Disconnect();return result;
}
inline void Boundaries(){
    wire::Channel c;wire::Identity owner{{1,2,1},3,1};
    constexpr std::uint64_t ticket=5;
    c.Bind(ticket,owner.place,owner.look);
    const auto push=[&](wire::Identity from,unsigned seq,unsigned life,float x,bool alive=true){
        auto f=Living({seq,0.,{{x,0,0},{0,0,0,1}}});f.lifeStartSeq=life;f.ownerAlive=alive;
        return c.Receive({wire::Kind::State,from,seq,seq*16000ull},wire::Encode(f),ticket,seq*16,seq*16.);
    };
    wire::Remote remote;motion::Display draw;
    const auto pump=[&](unsigned seq){
        return c.DrawWith(ticket,owner.place,owner.look,seq*16.+1.,16.,remote,draw,Clock);
    };
    Require(push(owner,1,1,0)&&push(owner,2,1,0)&&pump(2),"establish first remote life");
    Require(push(owner,3,1,80)&&pump(3)&&remote.teleports==1,"signed spatial relocation recorded once");
    c.Bind(0,{},0);c.Bind(ticket,owner.place,owner.look);
    Require(!push(owner,2,1,0),"relocation fences outstanding old sequence");
    const auto retired=owner;++owner.stream;
    Require(push(owner,1,1,80)&&push(owner,2,1,80)&&pump(4)&&draw.locator.position[0]==80,"rebound copy starts at its new root");
    Require(!push(retired,20,1,0),"old binding in burst refused");
    Require(push(owner,4,1,80,false)&&!pump(5)&&!draw.locatorValid,"withdrawn life cannot draw");
    Require(push(owner,6,6,9)&&!push(owner,5,1,80)&&push(owner,7,6,9)&&pump(7)&&draw.locator.position[0]==9,"respawn has no previous-life velocity");
    const auto previous=owner;++owner.place.start;++owner.stream;c.Bind(ticket,owner.place,owner.look);
    Require(!push(previous,8,6,80)&&push(owner,1,1,3)&&push(owner,2,1,3)&&pump(9)&&draw.locator.position[0]==3,"encounter boundary discards the old burst");
    c.Disconnect();
    Require(!push(owner,3,1,999)&&!pump(10),"disconnect rejects pending burst");
}
inline constexpr std::array<motion::V3,4> observed{{
    {-60309962752.f,0.f,-625042718720.f},{-592504160256.f,0.f,-158664736768.f},
    {97393049600.f,0.f,-532559560704.f},{10149539840.f,0.f,530056216576.f}
}};
#ifndef NR_DELAY_PARENT
namespace velocity=standalone::partner_velocity;
inline std::array<float,4> returned{};
inline float* __fastcall Stock(std::uint64_t,float* out){
    std::copy(returned.begin(),returned.end(),out);SetLastError(791);return out;
}
inline bool Partner(std::uint64_t actor){return actor==2;}
inline void Consumer(){
    const auto caller=velocity::game+velocity::ProbeVelocityReturn;
    const auto before=velocity::overspeed.calls.load(),nonfinite=velocity::nonfinite.calls.load();
    const auto originalFrame=velocity::nativeFrame.load();
    const auto frame=velocity::overspeed.framePlusOne.load()+10;
    const auto oldFrames=velocity::overspeed.frames.load();
    std::array<float,4> out{};
    for(std::size_t i=0;i<observed.size();++i){
        velocity::nativeFrame=frame+i;
        const auto& raw=observed[i];returned={raw[0],raw[1],raw[2],0};
        for(unsigned probe=0;probe<2;++probe){
            Require(velocity::ReadForProbe(Stock,Partner,2,out.data(),caller)==out.data()&&GetLastError()==791,"stock getter ABI");
            Require(velocity::Classify({out[0],out[1],out[2]})==velocity::GuardReason::Valid,"measured probe velocity bounded");
        }
        velocity::ReadForProbe(Stock,Partner,1,out.data(),caller);Require(out==returned,"physical getter preserved");
        velocity::ReadForProbe(Stock,Partner,2,out.data(),caller+1);Require(out==returned,"other native readers preserved");
    }
    Require(velocity::overspeed.calls==before+8&&velocity::overspeed.frames==oldFrames+4,"distinct corrected frames and total calls");
    const auto oldNonfiniteFrames=velocity::nonfinite.frames.load();
    for(float bad:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}){
        returned={bad,1,2,0};velocity::ReadForProbe(Stock,Partner,2,out.data(),caller);
        Require(out==std::array<float,4>{}&&GetLastError()==791,"nonfinite probe has zero lookahead");
    }
    Require(velocity::nonfinite.frames==oldNonfiniteFrames+1,"two nonfinite calls counted on one frame");
    returned={1,2,3,std::numeric_limits<float>::infinity()};
    velocity::ReadForProbe(Stock,Partner,2,out.data(),caller);
    Require(out==returned,"the three-component query preserves the spare SIMD lane");
    returned={6,0,8,0};velocity::ReadForProbe(Stock,Partner,2,out.data(),caller);
    Require(out==returned&&velocity::nonfinite.calls==nonfinite+2,"limit and ordinary bytes preserved");
    auto journal=std::make_unique<velocity::Journal>();
    const velocity::Identity id{1,2,3,4,5,6,7};
    auto writer=velocity::Start(id,velocity::Event::WriterAfter,21);
    writer.site=0x1d379f4;writer.callerModule=1;writer.caller=23;writer.fields|=velocity::Previous|velocity::Velocity;
    writer.previous=velocity::Bits({1,0,0});writer.velocity=velocity::Bits(observed[0]);
    velocity::Put(*journal,writer);
    auto consumer=velocity::Start(id,velocity::Event::Probe,22);
    consumer.fields|=velocity::Velocity;consumer.velocity=velocity::Bits({2,0,0});
    velocity::Put(*journal,consumer);
    Require(!journal->latched,"a finite controller excursion with a healthy probe cannot freeze the recorder");
    writer.site=0x1d37a55;velocity::Put(*journal,writer);
    auto guard=velocity::Start(id,velocity::Event::Guard,23);guard.fields|=velocity::Velocity|velocity::Readback;
    guard.velocity=writer.velocity;guard.readback=velocity::Bits({1,0,0});
    velocity::Put(*journal,guard);velocity::Put(*journal,guard);
    velocity::Put(*journal,consumer); // Same actor, different actual velocity.
    consumer.velocity=guard.readback;
    auto foreign=consumer;++foreign.actor.generation;velocity::Put(*journal,foreign);
    std::thread other([&]{velocity::Put(*journal,consumer);});other.join();
    velocity::Put(*journal,consumer);
    Require(journal->latched==4&&journal->consumer==5&&journal->rows.next==5&&
        velocity::Retained(*journal,3).site==writer.site,"retain intervening stores and the same worker's effective ray input");
    velocity::nativeFrame=originalFrame;
}
#endif
inline double ProbeReplay(const std::string& name,const std::string& lane){
    if(lane!="sourceY"&&lane!="peerOwner")return 0.;
    constexpr std::array<const char*,4> cases{"42436","27612","86560","98100"};
    const auto index=std::find(cases.begin(),cases.end(),name)-cases.begin();
    if(index==static_cast<std::ptrdiff_t>(cases.size()))return 0.;
    const auto& v=observed[static_cast<std::size_t>(index)];
    std::array<float,4> output{v[0],v[1],v[2],0};
#ifndef NR_DELAY_PARENT
    returned=output;
    velocity::ReadForProbe(Stock,Partner,2,output.data(),velocity::game+velocity::ProbeVelocityReturn);
    Require(velocity::Classify({output[0],output[1],output[2]})==velocity::GuardReason::Valid,"dump consumer stays within limit after delayed draws");
#endif
    return std::hypot(static_cast<double>(output[0]),static_cast<double>(output[1]),static_cast<double>(output[2]));
}
inline void Run(const std::filesystem::path& input,std::ostream* receipt=nullptr){
    std::ifstream f(input);Require(f.good(),"partner delay fixture missing");
    std::map<std::pair<std::string,std::string>,std::vector<Sample>> groups;
    for(std::string line;std::getline(f,line);){
        if(line.empty()||line[0]=='#')continue;
        std::istringstream row(line);std::string name,lane;Sample s;
        row>>name>>lane>>s.seq>>s.at;
        for(auto& v:s.pose.position)row>>v;
        for(auto& v:s.pose.rotation)row>>v;
        Require(bool(row)&&motion::detail::StockSane(s.pose),"recorded motion sample");
        groups[{name,lane}].push_back(s);
    }
    Require(!groups.empty(),"recorded input groups");
    std::uint64_t reordered=0,bursts=0;
    for(const auto& [key,rows]:groups){
        for(auto delay:{11u,30u,65u,120u}){
            const auto result=Replay(rows,delay);
            reordered+=result.reordered;bursts+=result.bursts;
            const auto consumer=ProbeReplay(key.first,key.second);
            if(receipt)*receipt<<key.first<<' '<<key.second<<' '<<delay<<' '<<result.draws<<' '
                <<result.hash<<' '<<result.reordered<<' '<<result.bursts<<' '<<std::setprecision(12)<<result.maxSpeed<<' '<<consumer<<'\n';
        }
    }
    Require(reordered&&bursts,"delay scheduler exercised reorder and batch delivery");
    Boundaries();
#ifndef NR_DELAY_PARENT
    Consumer();
#endif
}
inline void Units(){
    Run(std::filesystem::path(__FILE__).parent_path()/"fixtures"/"partner-delay.tsv");
    std::puts("PASS r372 partner receiver delay, burst, reorder, relocation, respawn, encounter and disconnect");
    std::puts("PASS r372 captured ground-probe velocities bounded on the displayed partner with per-reason counts");
}
}

