#pragma once
#include "../src/command_wire.hpp"
#include "../src/lib/run-join/encounter-join/join_net.hpp"
#include "../src/enemy_command_trace.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <map>
#include <set>
#include <stdexcept>

namespace command_delivery_tests {
namespace delivery=standalone::command_delivery;
namespace wire=standalone::command_wire;
using Record=standalone::r97_commands::Record;
using Id=std::uint64_t;
inline void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
template<class Take,class Send>
void Single(delivery::Pending& queue,Id lease,Record& scratch,Take&& take,Send&& send){
    if(queue.Publish(lease,scratch,take,send))queue.Retry(send);
}
inline void SocketControl(){
    WSADATA startup{};
    Check(WSAStartup(MAKEWORD(2,2),&startup)==0,"start isolated loopback socket test");
    struct Cleanup {~Cleanup(){WSACleanup();}} cleanup;
    encounter_join::Address local{};
    local.value.sin_family=AF_INET;local.value.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    encounter_join::Udp sender(local),receiver(local);
    const auto wake=receiver.ReadEvent();
    Check(wake!=nullptr,"register room socket readiness events");
    const std::array<std::uint8_t,8> packet{1,2,3,4,5,6,7,8};
    Check(!sender.Send(local,packet)&&WSAGetLastError()==WSAEDESTADDRREQ,"identify an unpaired destination");
    local.value.sin_port=htons(receiver.Port());
    Check(sender.Send(local,packet),"send a complete loopback room datagram");
    bool matched=false;
    const auto until=GetTickCount64()+2000;
    while(!matched&&GetTickCount64()<until){
        if(WaitForSingleObject(wake,100)!=WAIT_OBJECT_0)continue;
        bool writable{};
        receiver.DrainFast([&](auto bytes,const sockaddr_in& from){
            matched=bytes.size()==packet.size()&&std::equal(bytes.begin(),bytes.end(),packet.begin())&&
                    ntohs(from.sin_port)==sender.Port();
            return matched;
        },&writable);
    }
    Check(matched,"write-ready registration preserves the real UDP read wake and datagram");
}
inline void Units(){
    SocketControl();
    delivery::Pending queue;
    Record scratch{};
    unsigned capture{},sent{};
    bool available=false;
    const auto take=[&](Record& r){
        r.sequence=++capture;r.captureUs=capture*1000;r.payload.assign(10,static_cast<std::uint8_t>(capture));
        return true;
    };
    const auto send=[&](const Record& r){
        if(!available)return delivery::Result::SocketFailure;
        Check(r.sequence==++sent&&r.captureUs==sent*1000&&r.payload[0]==static_cast<std::uint8_t>(sent),
              "pending captures keep their sequence, clock, payload and order");
        return delivery::Result::Sent;
    };
    constexpr unsigned outageCaptures=4096;
    for(unsigned i=0;i<outageCaptures;++i)Single(queue,1,scratch,take,send);
    Check(capture==outageCaptures&&queue.Size()==capture,"a long outage preserves every sequenced publication");
    available=true;
    while(queue.Size())Single(queue,1,scratch,[](Record&){return false;},send);
    Check(sent==capture,"all due captures leave after socket recovery");
    available=false;Single(queue,1,scratch,take,send);
    available=true;Single(queue,2,scratch,[](Record&){return false;},send);
    Check(!queue.Size()&&sent+1==capture,"a revoked publisher never sends to the next occupant");
    std::vector<unsigned> priorityOrder;
    unsigned credits{};
    const auto limited=[&](const Record& r){
        if(!credits)return delivery::Result::SocketFailure;
        --credits;priorityOrder.push_back(r.sequence);return delivery::Result::Sent;
    };
    Single(queue,3,scratch,take,limited); // save the failed frame
    credits=1;Single(queue,3,scratch,take,limited);
    Check(priorityOrder.size()==1&&priorityOrder.back()==capture&&queue.Size()==1,
          "one available datagram always serves the current capture first");
    credits=1;Single(queue,3,scratch,[](Record&){return false;},limited);
    Check(priorityOrder.size()==2&&priorityOrder.back()==capture-1&&!queue.Size(),
          "a writable service submits the exact unconsumed older frame");
    std::array<delivery::Pending,2> twoPublishers;
    bool firstPass=true;credits=0;priorityOrder.clear();
    const auto source=[&](unsigned slot,Record& r){
        if(slot!=(firstPass?0u:1u))return false;
        r.sequence=slot+1;return true;
    };
    const auto emit=[&](unsigned,bool,const Record& r){return limited(r);};
    const auto lease=[](unsigned slot){return slot+1;};
    delivery::Service(twoPublishers,scratch,lease,source,emit);
    firstPass=false;credits=1;
    delivery::Service(twoPublishers,scratch,lease,source,emit);
    Check(priorityOrder==std::vector<unsigned>{2}&&twoPublishers[0].Size()==1,
          "a retry on the first slot cannot delay a due capture on the second");
    credits=1;delivery::Service(twoPublishers,scratch,lease,[](unsigned,Record&){return false;},emit);
    Check(priorityOrder==std::vector<unsigned>{2,1}&&!twoPublishers[0].Size(),"both publishers drain after recovery");
    standalone::enemy_command_trace::Batch batch;
    standalone::enemy_command_trace::Stamp failure{};
    failure.stage=standalone::enemy_command_trace::Stage::SendFailed;failure.socketAttempted=true;failure.socketError=10035;
    batch.rows.push_back(failure);std::ostringstream out;batch.Write(out);
    Check(out.str().find(",1,10035]")!=std::string::npos,"journal distinguishes a socket failure and preserves the OS error");
}
inline void Replay(const char* input,const char* output,unsigned allowance){
    Units();
    std::ifstream tape(input);std::ofstream result(output);
    Check(tape.good()&&result.good()&&allowance>0,"open ordinary sender tape");
    using Link=nr_enemy::Link;
    struct Stream {delivery::Pending queue;Id epoch{};};
    std::map<unsigned,Stream> streams;
    std::map<std::pair<unsigned,unsigned>,std::pair<Id,Id>> published;
    std::set<std::pair<unsigned,unsigned>> submitted;
    Record scratch{};Link link{};link.host=true;link.run=1;link.encounter=1;
    constexpr std::array<std::uint8_t,32> fixtureKey{0x49,0x30};
    const auto sign=[&](std::span<const std::uint8_t> bytes){return encounter_join::Hmac(fixtureKey,bytes);};
    const auto initialRetired=delivery::retired.load();
    unsigned accepted{},rejected{},largest{},room{},lastRoom{};
    Id now{},spawner{};unsigned index{},ordinal{},seq{},cap{},size{},success{};char op{};
    while(tape>>op>>now>>room>>index>>spawner>>ordinal>>seq>>cap>>size>>success){
        if(room!=lastRoom){
            for(auto& [id,s]:streams)s.queue.Bind(0);
            streams.clear();lastRoom=room;link.hostBoot=2ULL*room;link.joinBoot=link.hostBoot+1;
        }
        auto& stream=streams[index];
        if(op=='R'){stream.queue.Bind(0);++stream.epoch;continue;}
        if(op=='W'){
            // Conditional OS write-ready service. The ordinary wire path and
            // signature checks run below for every capture, including recoveries.
            Check(success&&size==0,"writable event has no source capture");
        }else Check(op=='P'&&size>wire::Header+wire::MacBytes,"valid captured packet size");
        Record frame{};
        if(op=='P'){
            frame.spawner=spawner;frame.ordinal=static_cast<std::uint16_t>(ordinal);
            frame.sequence=seq;frame.captureUs=cap;frame.payload.resize(size-wire::Header-wire::MacBytes);
            for(unsigned i=0;i<frame.payload.size();++i)frame.payload[i]=static_cast<std::uint8_t>(seq+cap+i);
            const auto hash=standalone::r97_commands::Fingerprint(frame.payload);
            Check(published.emplace(std::pair{room,seq},std::pair{now,hash}).second,"unique host sequence");
            bool reached{};
            auto direct=[&](auto bytes){reached=true;Check(bytes.size()==size,"wire length is preserved");return bool(success);};
            const auto old=wire::TryEmit(frame,link,sign,direct);
            Check(reached&&old==(success?delivery::Result::Sent:delivery::Result::SocketFailure),"original gate reaches the socket for every signed capture");
            if(success)++accepted;else ++rejected;
        }
        unsigned credit=success?allowance:0;
        auto visit=[&](unsigned id,Stream& active){
            auto take=[&](Record& r){if(op!='P'||id!=index)return false;r=std::move(frame);return true;};
            auto send=[&](const Record& r){
                auto transmit=[&](auto bytes){
                    if(!credit)return false;
                    --credit;
                    const auto key=std::pair{room,r.sequence};
                    const auto& origin=published.at(key);
                    const auto end=bytes.size()-wire::MacBytes;
                    auto mac=sign(bytes.first(end));
                    Check(std::equal(mac.begin(),mac.end(),bytes.begin()+end)&&
                          wire::Get<unsigned>(bytes,40)==r.sequence&&wire::Get<unsigned>(bytes,44)==r.captureUs&&
                          standalone::r97_commands::Fingerprint(bytes.subspan(wire::Header,end-wire::Header))==origin.second&&
                          submitted.insert(key).second,"socket accepts each intact authenticated frame once");
                    result<<room<<' '<<id<<' '<<r.sequence<<' '<<r.captureUs<<' '<<bytes.size()<<' '<<origin.first<<' '<<now<<'\n';
                    return true;
                };
                return wire::TryEmit(r,link,sign,transmit);
            };
            Single(active.queue,active.epoch+1,scratch,take,send);
            largest=(std::max)(largest,static_cast<unsigned>(active.queue.Size()));
        };
        // Give the actor with an observed send opportunity first use of the socket.
        if(op=='P')visit(index,stream);
        for(auto& [id,other]:streams)if((op=='W'||id!=index)&&other.queue.Size())visit(id,other);
    }
    std::size_t stillPending{};
    for(const auto& [id,s]:streams)stillPending+=s.queue.Size();
    const auto retired=delivery::retired.load()-initialRetired;
    Check(tape.eof()&&result.good()&&published.size()==submitted.size()+stillPending+retired,
          "every source capture is either submitted, still pending, or its publishing lease ended");

    std::cout<<"PASS sender original-success "<<accepted<<" original-failure "<<rejected<<" submitted "<<submitted.size()
             <<" pending-high-water "<<largest<<" lease-ended "<<retired<<" still-pending "<<stillPending<<'\n';
}
}
