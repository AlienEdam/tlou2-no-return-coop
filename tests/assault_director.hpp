#pragma once
#include "../src/assault_director_script.hpp"
#include <fstream>

namespace r202_tests {
namespace ad=standalone::assault_director;
namespace aw=standalone::assault_waves;
using Id=ad::Id;
using Site=ad::Site;
using Answer=ad::Answer;
using Bytes=std::vector<std::uint8_t>;
struct Inputs {
    ad::Scope scope{71,73,1,1};
    Id map{5180291575167387738ULL};
    std::array<Id,3> first{8419395286976064213ULL,8419391988441179580ULL,8419393087952807791ULL};
    std::array<Id,3> second{8419394187464436002ULL,17821508523882670250ULL,8419388689906294947ULL};
    std::array<Id,6> births{8419393087952807791ULL,8419391988441179580ULL,8419395286976064213ULL,
                            8419394187464436002ULL,8419388689906294947ULL,17821508523882670250ULL};
};
inline void Replay(const Inputs& in,std::ostream* report=nullptr){
    auto host=std::make_unique<ad::Director>(),guest=std::make_unique<ad::Director>();
    const auto scope=in.scope;const auto map=in.map;
    host->Link(scope,true);guest->Link(scope,false);host->Negotiate(scope);guest->Negotiate(scope);
    Id now=10000;unsigned slots=0;
    auto gate=[&](ad::Director& who,Site s,unsigned wave){return who.Gate(scope,map,s,wave,slots,++now);};
    auto local=[&](Site s,unsigned wave,Answer expected){Check(gate(*guest,s,wave)==expected,"guest director decision");};
    nr_enemy::Signer signer(encounter_join::Digest{});
    auto sign=[&](auto data){return signer.Mac(data);};
    auto verify=[&](auto data,auto tag){const auto mac=sign(data);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    Bytes latest;ad::Wave state{};
    auto sync=[&](unsigned ordinal){
        now+=300;bool seen=false;
        for(unsigned i=0;i<ad::Limit;++i){
            if(!host->SendPacket(scope,now,sign,[&](auto bytes){
                ad::Wave w{};Check(ad::Decode(bytes.first(ad::PayloadSize),w),"encoded director snapshot");
                Check(guest->ReceivePacket(bytes,scope,true,true,verify),"guest accepted signed host scope");
                if(w.ordinal==ordinal){seen=true;latest.assign(bytes.begin(),bytes.end());state=w;}return true;
            }))break;
        }
        Check(seen,"host repeated requested wave");
    };
    local(Site::First,1,Answer::Wait);gate(*host,Site::First,1);
    for(unsigned i=0;i<3;++i)host->Birth(scope,i+1,in.births[i]);
    host->Hud(scope,map,{aw::Kind::Opening,3,3},++now);sync(1);slots=3;local(Site::First,1,Answer::Allow);
    for(unsigned i=0;i<3;++i)host->Hud(scope,map,{aw::Kind::Population,2-static_cast<int>(i),-1,in.first[i]},++now);
    gate(*host,Site::InRecovery,1);sync(1);local(Site::Poll,1,Answer::Allow);
    local(Site::Next,2,Answer::Wait);gate(*host,Site::Next,2);
    for(unsigned i=0;i<3;++i)host->Birth(scope,i+4,in.births[i+3]);
    host->Hud(scope,map,{aw::Kind::Opening,3,3},++now);sync(2);slots=6;
    local(Site::Next,2,Answer::Allow);
    const ad::Body orphan{999,0x123400,44,0x60000}; // Additional living, unpaired stock member control.
    guest->LocalMember(scope,orphan);guest->LocalMember(scope,orphan);
    std::array<Bytes,3> active;
    for(unsigned i=0;i<3;++i){
        if(i){host->Hud(scope,map,{aw::Kind::Population,3-static_cast<int>(i),-1,in.second[i-1]},++now);sync(2);}
        Check(state.phase==ad::Phase::Active&&state.outstanding.Count()==3-i,"signed wave-2 outstanding members");
        active[i]=latest;
        // PC1 still takes its own damage/death normally. Only its two zero-count exits ask for permission.
        local(Site::Died,2,Answer::Wait);local(Site::Poll,2,Answer::Wait);
        local(Site::Next,3,Answer::Wait);local(Site::EventSuccess,2,Answer::Wait);
        Check(!guest->Due(scope,++now),"no settlement during host combat");
    }
    host->Hud(scope,map,{aw::Kind::Population,0,-1,in.second[2]},++now);sync(2);
    local(Site::Poll,2,Answer::Wait); // Host zero alone is not a transition.
    gate(*host,Site::InRecovery,2);sync(2);
    for(const auto& old:active)Check(guest->ReceivePacket(old,scope,true,true,verify),"reordered older wave state");
    Check(guest->ReceivePacket(latest,scope,true,true,verify),"duplicate identical state");
    local(Site::Died,2,Answer::Allow);local(Site::Poll,2,Answer::Consumed);local(Site::Next,3,Answer::Wait);
    auto pending=guest->Due(scope,++now);Check(pending&&pending->body==orphan&&pending->serial==state.serial,"scoped wave-end cleanup");
    unsigned calls=0;
    auto yes=[]{return true;};auto no=[]{return false;};auto submit=[&]{++calls;return true;};
    Check(!ad::OrderOrphan(*pending,now,true,false,yes,yes,yes,submit).submitted,"live host pair protected");
    Check(!ad::OrderOrphan(*pending,now,true,false,no,no,yes,submit).submitted,"unresolved body protected");
    unsigned reads=0;
    Check(!ad::OrderOrphan(*pending,now,true,false,[&]{return ++reads==1;},no,yes,submit).submitted,"changed generation protected");
    auto result=ad::OrderOrphan(*pending,now,true,false,yes,no,no,submit);
    Check(!result.submitted&&!calls,"local native fight protected");guest->Settled(*pending,result.reason,result.submitted,result.done,now);
    now+=251;pending=guest->Due(scope,now);Check(pending&&!pending->ordered,"unpaired member becomes ready");
    result=ad::OrderOrphan(*pending,now,true,false,yes,no,yes,submit);
    Check(result.submitted&&calls==1,"one native kill order");guest->Settled(*pending,result.reason,result.submitted,result.done,now);
    now+=251;pending=guest->Due(scope,now);Check(pending&&pending->ordered,"one accepted kill order");
    Check(!ad::OrderOrphan(*pending,now,true,false,yes,no,yes,submit).submitted&&calls==1,"confirmed order waits for readback");
    result=ad::OrderOrphan(*pending,now,false,true,yes,no,yes,submit);
    Check(result.done&&calls==1,"native death confirmed without a second order");guest->Settled(*pending,result.reason,result.submitted,result.done,now);
    Check(!guest->Due(scope,now+251),"settlement is idempotent");
    // The r201 recording ends in wave-2 recovery on LAN. All following host events are fixtures.
    gate(*host,Site::Next,3);sync(3);local(Site::Next,3,Answer::Wait);
    for(unsigned i=7;i<=9;++i)host->Birth(scope,i,0x123400u+i);
    host->Hud(scope,map,{aw::Kind::Opening,3,3},++now);sync(3);
    slots=8;local(Site::Next,3,Answer::Wait);slots=9;local(Site::Next,3,Answer::Allow);local(Site::Next,3,Answer::Consumed);
    const auto members=guest->GuestMembers(scope);Check(members&&members->words[0]==0x1c0&&!members->words[1],"wave three admits host slots 7-9");
    local(Site::RecoverySuccess,3,Answer::Wait);local(Site::EventSuccess,3,Answer::Wait);
    gate(*host,Site::InRecovery,3);sync(3);local(Site::Poll,3,Answer::Allow);local(Site::RecoverySuccess,3,Answer::Wait);
    auto bad=latest;bad.back()^=64;Check(!guest->ReceivePacket(bad,scope,true,true,verify),"wrong MAC");
    Check(!guest->ReceivePacket(latest,scope,false,true,verify)&&!guest->ReceivePacket(latest,scope,true,false,verify),"wrong role or capability");
    auto other=scope;++other.run;Check(!guest->ReceivePacket(latest,other,true,true,verify),"different run");
    gate(*host,Site::InSuccess,3);sync(3);local(Site::EventSuccess,3,Answer::Allow);local(Site::RecoverySuccess,3,Answer::Consumed);
    Check(guest->Gate(scope,map+1,Site::Next,4,slots,now)==Answer::Wait,"other map cannot obtain permission");
    auto legacy=std::make_unique<ad::Director>();legacy->Link(scope,false);
    Check(gate(*legacy,Site::First,1)==Answer::Allow&&gate(*legacy,Site::Died,1)==Answer::Allow&&
          gate(*legacy,Site::RecoverySuccess,1)==Answer::Allow&&!legacy->GuestMembers(scope),"legacy stock manager");
    guest->Link(other,false);Check(!guest->ReceivePacket(latest,other,true,true,verify),"stale prior encounter");
    if(report)*report<<"{\"host\":"<<host->Json()<<",\"guest\":"<<guest->Json()<<"}\n";
}
inline void Capabilities(){
    using namespace standalone::r97_melee;
    using C=PlayerCatalogue;
    const Id scope=59,now=1000;
    nr_enemy::Link h{17,18,2,1,now,true,true,true};auto g=h;g.host=false;
    Messages host(Stream::PlayerDodges),guest(Stream::PlayerDodges);
    nr_enemy::Signer signer(encounter_join::Digest{});
    auto sign=[&](auto data){return signer.Mac(data);};
    auto verify=[&](auto data,auto tag){auto mac=sign(data);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    std::vector<Bytes> packets;
    auto send=[&](auto bytes){packets.emplace_back(bytes.begin(),bytes.end());return true;};
    host.Send<C::IncludeAssaultDirector>(h,scope,now,sign,send,true);
    for(const auto& p:packets)guest.Receive(p,g,scope,now,verify);
    Check(!guest.SupportsAssaultDirector(scope),"capability requires a local advertisement");
    packets.clear();guest.Send<C::IncludeBodyPlacement>(g,scope,now,sign,send,true);
    for(const auto& p:packets)host.Receive(p,h,scope,now,verify);
    Check(!host.SupportsAssaultDirector(scope)&&host.SupportsBodyPlacement(scope),"r201 retains capability 14");
    packets.clear();g.at=h.at=now+2001;guest.Send<C::IncludeAssaultDirector>(g,scope,now+2001,sign,send,true);
    for(const auto& p:packets)host.Receive(p,h,scope,now+2001,verify);
    Check(host.SupportsAssaultDirector(scope)&&guest.SupportsAssaultDirector(scope),"two new peers negotiated");
}
inline void Archive(const char* input,const char* output){
    std::ifstream f(input);Inputs in{};
    f>>in.scope.host>>in.scope.guest>>in.scope.run>>in.scope.encounter>>in.map;
    for(auto& id:in.first)f>>id;
    for(auto& id:in.second)f>>id;
    for(auto& id:in.births)f>>id;
    Check(bool(f),"r201 archive identities");std::ofstream report(output);Replay(in,&report);Check(bool(report),"director archive receipt");
}
inline void Scripts(const char* input,const char* output){
    namespace sc=ad::script;
    std::ifstream file(input,std::ios::binary);
    unsigned size{},schema{},count{};file.read(reinterpret_cast<char*>(&size),4);file.read(reinterpret_cast<char*>(&schema),4);
    file.read(reinterpret_cast<char*>(&count),4);Check(file&&size<1000000&&schema<size&&count<size/8,"manager fixture header");
    std::vector<unsigned> offsets(count);file.read(reinterpret_cast<char*>(offsets.data()),count*4);
    std::vector<std::uint8_t> bytes(size);file.read(reinterpret_cast<char*>(bytes.data()),size);Check(bool(file),"manager fixture bytes");
    const auto base=reinterpret_cast<Id>(bytes.data());
    for(auto offset:offsets){Check(offset<=size-8,"DC relocation offset");Id p{};std::memcpy(&p,bytes.data()+offset,8);
        Check(p<size,"DC relocation target");p+=base;std::memcpy(bytes.data()+offset,&p,8);}
    sc::Slots before{},after{};sc::Overlay overlay;
    Check(sc::Locate(base+schema,before)&&overlay.Ensure(base+schema)&&overlay.Ensure(base+schema)&&overlay.activated==1,"actual manager schema binding");
    Check(sc::Locate(base+schema,after),"re-read patched manager slots");
    std::ofstream out(output,std::ios::binary);
    for(unsigned i=0;i<after.size();++i){
        Check(before[i].original!=after[i].original,"action slot installed");
        const auto& f=*reinterpret_cast<const sc::Lambda*>(after[i].original);
        const auto n=static_cast<unsigned>((f.size-12)/4)-f.count;
        out.write(reinterpret_cast<const char*>(&f.count),4);out.write(reinterpret_cast<const char*>(&n),4);
        out.write(reinterpret_cast<const char*>(f.code),8ULL*(f.count+n));
    }
    Check(bool(out),"rewritten manager actions");
}
inline void Run(){Replay(Inputs{});Capabilities();std::cout<<"PASS r202 host-authorized Assault transitions and scoped orphan settlement\n";}
}
