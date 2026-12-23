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
struct Counter {
    aw::Room room{{17,21,5,1},81,false};
    ad::Director guest;
    ad::Wave wave{};
    aw::Boxes boxes{{{0,0,2,0},{0,0,1,0},{UINT64_MAX,0,2,0}}};
    Id token{},tick{};
    Answer Gate(Site site,ad::Release* r=nullptr){
        return guest.Gate(room.scope,room.map,site,wave.ordinal,128,++tick,token,false,r);
    }
    int Show(aw::Kind kind,int n=0,bool fresh=true){
        return guest.Display(room,token,{kind,n,kind==aw::Kind::Opening?n:-1},&boxes,fresh);
    }
    void Update(ad::Phase phase,Id serial){
        wave.phase=phase;wave.serial=serial;wave.outstanding={};
        Check(guest.Receive(wave,room.scope),"accepted host state");
    }
    void Begin(unsigned ordinal=1,unsigned slot=7){
        guest.Link({},false);guest.Link(room.scope,false,true);
        token=guest.Token(room.scope);
        for(unsigned i=1;i<=ordinal;++i){
            wave={room.scope,room.map,79,i,ad::Phase::Active};
            wave.sealed=true;wave.members.Set(slot);wave.outstanding=wave.members;
            const auto site=i==1?Site::First:Site::Next;
            Check(Gate(site)==Answer::Wait&&guest.Receive(wave,room.scope)&&Gate(site)==Answer::Allow,"requested sealed wave");
            if(i<ordinal){Update(ad::Phase::Recovery,82);Check(Gate(Site::Poll)==Answer::Allow,"earlier wave");}
        }
    }
};
inline void SavedCounters(){
    struct Case {unsigned serial,ordinal,slot;Id victim,zero;std::array<int,12> raw;};
    constexpr std::array cases{
        Case{117,1,7,8419394187464436002ULL,595382968,{8,8,7,5,5,4,3,1,1,0}},
        Case{133,2,15,14514634894673008242ULL,595442812,{10,10,9,8,7,6,5,4,3,2,1,0}},
        Case{113,3,26,7311875653395606828ULL,262462046,{11,10,9,8,7,6,5,4,3,2,1,0}}
    };
    auto fixture=std::make_unique<Counter>();auto& f=*fixture;
    for(const auto& c:cases)for(bool gateFirst:{false,true})for(auto exit:{Site::Poll,Site::Died}){
        f.Begin(c.ordinal,c.slot);
        const int n=c.serial==117?10:12;
        f.Show(aw::Kind::Start);f.Show(aw::Kind::Ordinal,static_cast<int>(c.ordinal));f.Show(aw::Kind::Opening,n);
        for(int i=0;i<n-1;++i)Check(!f.Show(aw::Kind::Population,c.raw[i]),"stock positive forwarded");
        f.tick=c.zero-1;
        ad::Release release{};
        auto died=[&]{Check(f.Gate(Site::Died,&release)==Answer::Wait&&!release.ordinal,"death held");};
        if(gateFirst)died();
        const aw::Event event{aw::Kind::Population,c.raw[n-1],-1,c.victim};
        const auto held=f.guest.Display(f.room,f.token,event,&f.boxes,true);
        Check(held==1,"saved serial 117, 133 or 113 keeps one");
        if(!gateFirst)died();
        if(c.serial!=113){
            // Signed arrivals are supplied for the older two-PC recordings.
            f.tick+=c.serial==133?2813:100;
            Check(f.Gate(Site::Poll,&release)==Answer::Wait&&!release.ordinal,"credit cannot release the count");
            f.Update(ad::Phase::Active,80);
            Check(f.Gate(Site::Poll,&release)==Answer::Wait&&!release.ordinal,"empty active wave cannot release");
        }
        f.Update(c.serial==113?ad::Phase::Complete:ad::Phase::Recovery,82);
        f.tick=c.zero+(c.serial==113?250:c.serial==133?3980:590)-1;
        Check(f.Gate(exit,&release)==Answer::Allow&&release.ordinal==c.ordinal&&f.guest.Claim(release,f.room),"release at allowed exit");
        unsigned calls{};
        aw::SendZero([&](Id* out,Id,const Id* args,void*){
            ++calls;ad::Release nested{};
            Check(!reinterpret_cast<const encounter_start::Box*>(args[2])->payload&&
                  f.Gate(Site::Died,&nested)==Answer::Consumed&&!nested.ordinal&&!f.guest.Claim(release,f.room),
                  "reentrant duplicate has no update");
            return out;
        },&f,release.boxes);
        Check(calls==1&&f.Gate(Site::Poll,&release)==Answer::Consumed&&!release.ordinal,"exactly one release");
    }
}
inline void CounterLifetime(){
    auto fixture=std::make_unique<Counter>();auto& f=*fixture;
    for(unsigned which=0;which<12;++which){
        f.Begin();f.Show(aw::Kind::Opening,4);
        Check(f.Show(aw::Kind::Population)==4,"held before cancellation");
        ad::Release r{};
        switch(which){
        case 0:f.Show(aw::Kind::Opening,2);break;
        case 1:f.Show(aw::Kind::Population,1);break;
        case 2:f.Show(aw::Kind::End);break;
        case 3:f.guest.EndCount();break;
        case 4:f.Show(aw::Kind::Start);break;
        case 5:f.Show(aw::Kind::Ordinal,2);break;
        case 6:f.guest.Link(f.room.scope,false,true,false);f.guest.Link(f.room.scope,false,true);break;
        case 7:Check(!f.Show(aw::Kind::Population,0,false),"stale passthrough");break;
        case 8:f.Update(ad::Phase::Recovery,82);Check(!f.Show(aw::Kind::Population),"stock already sent zero");break;
        default:break;
        }
        f.Update(ad::Phase::Recovery,82);
        Check(f.Gate(Site::Poll,&r)==Answer::Allow,"cancellation never changes gate");
        if(which<9){Check(!r.ordinal,"superseded update cleared");continue;}
        Check(r.ordinal==1,"matching release taken");
        auto other=f.room;other.scope.guest++;
        Check(!f.guest.Claim(r,other),"revalidate both boots");
        if(which==9){f.guest.Link(other.scope,false,true);f.Begin();}
        if(which==10)f.Show(aw::Kind::Population);
        if(which==11){
            f.wave.ordinal=2;Check(f.guest.Receive(f.wave,f.room.scope)&&f.Gate(Site::Next)==Answer::Allow,"next request");
        }
        Check(!f.guest.Claim(r,f.room),"replaced room, later stock zero or next wave invalidates dispatch");
    }
    f.Begin();
    Check(!f.Show(aw::Kind::Population),"no invented positive");
    f.Show(aw::Kind::Opening,3);
    const aw::Event zero{aw::Kind::Population,0,-1};
    for(unsigned i=0;i<6;++i){
        auto room=f.room;
        if(!i)++room.scope.host;
        if(i==1)++room.scope.guest;
        if(i==2)++room.scope.run;
        if(i==3)++room.scope.encounter;
        if(i==4)++room.map;
        if(i==5)room.host=true;
        Check(!f.guest.Display(room,f.token,zero,&f.boxes,true),"different room or seat");
    }
    Check(!f.guest.Display(f.room,f.token-1,zero,&f.boxes,true),"stale manager");
    f.guest.Link({},false);f.guest.Link(f.room.scope,false);
    f.token=f.guest.Token(f.room.scope);
    Check(f.Gate(Site::First)==Answer::Allow&&!f.Show(aw::Kind::Opening,7)&&!f.Show(aw::Kind::Population),"legacy peer");
}
inline void CounterOrders(){
    auto fixture=std::make_unique<Counter>();auto& f=*fixture;
    std::array<unsigned,8> order{0,1,2,3,4,5,6,7};
    unsigned permutations{};
    do{
        f.Begin();f.Show(aw::Kind::Opening,3);
        const auto active=f.wave;
        bool recovered=false,empty=false,pending=false,left=false;
        int last=3;
        for(auto op:order){
            if(!op){
                auto emptyWave=active;emptyWave.outstanding={};emptyWave.serial=80;
                Check(f.guest.Receive(emptyWave,f.room.scope),"active with no outstanding members");empty=true;
            }else if(op==1){
                f.Update(ad::Phase::Recovery,82);recovered=true;
            }else if(op==2){
                Check(f.guest.Receive(active,f.room.scope),"delayed active packet");
            }else if(op==3||op==4){
                pending=!recovered&&last>0&&(!empty||pending);
                Check(f.Show(aw::Kind::Population)==(pending?last:0),"death or repeated read follows latest host state");
                if(!pending)last=0;
            }else if(op==5){
                Check(!f.Show(aw::Kind::Population,1),"new positive is stock");last=1;pending=false;
            }else{
                ad::Release r{};
                const auto expected=left?Answer::Consumed:recovered?Answer::Allow:Answer::Wait;
                Check(f.Gate(op==6?Site::Died:Site::Poll,&r)==expected,"stock transition answer unchanged");
                const bool send=pending&&expected==Answer::Allow;
                Check((r.ordinal!=0)==send&&f.guest.Claim(r,f.room)==send,"release iff first allowed pending exit");
                if(expected==Answer::Allow){pending=false;left=true;}
            }
        }
        ++permutations;
    }while(std::next_permutation(order.begin(),order.end()));
    Check(permutations==40320,"all eight-event permutations");
}
inline void Run(){
    Replay(Inputs{});Capabilities();std::cout<<"PASS r202 host-authorized Assault transitions and scoped orphan settlement\n";
    const bool previous=standalone::trace_options::wave;
    for(bool trace:{false,true}){
        standalone::trace_options::wave=trace;SavedCounters();CounterLifetime();CounterOrders();
    }
    standalone::trace_options::wave=previous;
    std::cout<<"PASS r776 Assault serials 117, 133, 113 and 40320 orders each with wave tracing off and on\n";
}
}
