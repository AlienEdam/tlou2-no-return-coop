// SPDX-License-Identifier: GPL-3.0-only
#include <iostream>
#include <stdexcept>
#include <atomic>
#include <optional>
#include <string_view>
#include "coop_death_scene.hpp"
#include "coop_revive_damage.hpp"
#ifdef PLAYBACK
#include <paired_down.hpp>
namespace gr=standalone::grab_replay;
#endif
namespace rv=standalone::coop_revive;
namespace health_api=standalone::coop_revive_health;
namespace coop_death=standalone::coop_death;
namespace standalone::actors {bool departing=false;}
using U=std::uint64_t;
U clockMs=20000;
bool stockDeadNow{};
unsigned kills{};
float duration=3;
namespace nr_enemy {
using Native=void(*)();
bool GuardedNative(Native,U* out,int,void*,void*){++kills;stockDeadNow=true;out[0]=1;return true;}
}
namespace nr_runner {constexpr U Sid(std::string_view){return 1234;}}
struct Handle {U slot{};unsigned generation{};bool operator==(const Handle&)const=default;};
U (*resolving)(Handle){};
U attackerId{};
namespace native {
using ::Handle;
struct Resolution {};
U Resolve(Handle h){return resolving(h);}
U ResolveObserved(Handle h,Resolution&){return Resolve(h);}
bool Read(U address,U& value){
    for(U body:{10,20,30}){
        if(address==body+0x80){value=body;return true;}
        if(address==body+0xc0){value=body==10?21:body==20?attackerId:32;return true;}
    }
    return false;
}
}
#include "actor.inl"
};
constexpr Actor player{{10,7},21},partner{{30,9},32};
#ifdef PLAYBACK
struct Controller : standalone::paired_down::Action {U definition{};bool operator==(const Controller&)const=default;};
#endif
namespace owner {
constexpr bool Observer=false;
#include "grab_timing_seat.inl"
}
namespace helper {
constexpr bool Observer=true;
#include "grab_timing_seat.inl"
}

auto& patient=owner::coop_revive::channel;
auto& peer=helper::coop_revive::channel;
void Check(bool ok,const char* what){
    if(!ok){std::cerr<<clockMs<<" "<<what<<"\n";std::exit(1);}
}
auto Sign(rv::Bytes bytes){
    std::array<std::uint8_t,32> mac{};
    for(size_t i=0;i<bytes.size();++i)mac[i%32]=static_cast<std::uint8_t>(mac[i%32]*17+bytes[i]);
    return mac;
}
bool silent{};
void Send(rv::Channel& from,rv::Channel& to){
    from.Send(clockMs,Sign,[&](rv::Bytes bytes){
        if(silent)return;
        Check(to.Receive(bytes,clockMs,[](rv::Bytes data,rv::Bytes tag){
            const auto mac=Sign(data);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
        }),"packet refused");
    });
}
void Step(unsigned ms){
    clockMs+=ms;
    owner::Frame();Send(patient,peer);
    helper::Frame();Send(peer,patient);
}
void Run(unsigned ms){
    while(ms){const auto delta=(std::min)(25u,ms);Step(delta);ms-=delta;}
}
bool Write(int amount){
    resolving=&owner::mem::Resolve;attackerId=owner::npc.id;
    const bool held=owner::hp::Set(reinterpret_cast<void*>(110),amount,clockMs);
    if(held)Check(amount==1,"held write did not floor");
    return held;
}
void Knock(){
    owner::Frame();
    Check(patient.Inspect(clockMs).armed&&Write(0),"initial zero declined");
    owner::health=1;Step(0);
    Check(patient.Inspect(clockMs).localDown,"missing patient");
}
void Rescue(unsigned count){
    helper::interact=true;Run(5550);helper::interact=false;Run(450);
    Check(!patient.Inspect(clockMs).localDown&&owner::hp::restores==count&&kills==0,"restore count");
}
void Record(unsigned age){
    auto v=patient.Inspect(clockMs);
    std::cout<<age<<','<<v.localDown<<','<<v.patientOffer<<','<<v.bleedRemainingMs<<','
             <<v.markerRemainingMs<<','<<(v.localDown&&!v.bleedRemainingMs&&!v.restorePending)<<','
             <<v.terminal<<','<<kills<<','<<owner::hp::terminalCalls.load()<<','<<v.beingHelped<<','
             <<v.restorePending<<','<<owner::hp::restores.load();
    if(!v.localDown&&!v.terminal){std::cout<<",-1,-1,-1\n";return;}
    std::cout<<','<<Write(0)<<','<<Write(8);
    owner::missingCard=true;std::cout<<','<<Write(0)<<'\n';owner::missingCard=false;
}
int main(int argc,char** argv){
    Check(argc==3,"arguments");
    owner::room.link.host=std::string_view(argv[1])=="host";
    helper::room.link.host=!owner::room.link.host;
    std::string_view mode=argv[2];
    const bool unassisted=mode.ends_with("-expiry");
    if(unassisted)mode.remove_suffix(7);
    const bool shortTier=mode!="bound"&&mode!="setup";
    const bool connected=mode=="owner"||mode=="helper"||mode=="timeout";
    helper::Frame();Run(850);
    if(shortTier)for(unsigned i=1;i<=2;++i){Knock();Run(400);Rescue(i);}
    duration=mode=="setup"?0.f:shortTier?12.f:3.f;
    const unsigned limit=mode=="setup"?450:mode=="bound"?3180:mode=="timeout"?12180:10500;
    std::cout<<"age,down,offer,bleed,marker,exhausted,terminal,kill,confirmed,help,restoring,restores,zero,positive,missingCardZero\n";
#ifdef PLAYBACK
    gr::enabled=true;gr::peerScope=1;
#else
    if(connected)Run(limit);
#endif
    Knock();
#ifdef PLAYBACK
    Check(!patient.Inspect(clockMs).patientOffer,"missing presentation hold");
    if(duration)Check(owner::plays==3&&helper::plays==3,"both VMs must play both roles");
#endif
    if(connected){
#ifdef PLAYBACK
        Run(limit-5);
        owner::badAttacker=mode=="owner";helper::badAttacker=mode=="helper";
        Step(5);owner::badAttacker=helper::badAttacker=false;
        Step(0);Step(0);
        Check(owner::fades==3&&helper::fades==3,"interruption missed cleanup");
        if(mode!="timeout")Check(gr::Status().find("cast changed")!=std::string::npos,"attacker refusal missing");
#endif
        Check(patient.Inspect(clockMs).bleedRemainingMs==10000&&patient.Inspect(clockMs).patientOffer,"full tier unavailable");
        Record(0);Run(400);Record(400);
        Check(peer.Inspect(clockMs).canOffer,"helper cannot offer");
        if(unassisted){
            // Keep both capabilities live for the entire new rescue window.
            // Drop verdict traffic at its expiry, as in the ordinary control.
            for(unsigned age=425;age<=14000;age+=25){
                if(age==10000)silent=true;
                Step(25);
                Check(patient.Inspect(clockMs).terminal==(age>=13500)&&kills==unsigned(age>=13500),
                      "unassisted release boundary");
                Record(age);
            }
            return 0;
        }
        Rescue(3);Check(!peer.Inspect(clockMs).remoteDown,"stale marker");Record(6400);return 0;
    }
    unsigned age=limit;
    if(!shortTier){
        Run(limit-5);clockMs+=5;owner::missingPartner=true;
        // Service the independent packet clock before the VM inspects and binds.
        Send(patient,peer);Step(0);
        Check(!owner::hp::Snapshot().partner.component,"partner component survived refusal");
        Check(patient.Inspect(clockMs).bleedRemainingMs==20000-limit,"limit won over binding loss");
        Record(age);age+=5;clockMs+=5;
    }else{
        Run(9975);silent=true;
        Step(mode=="sparse"?150:25);
        Run(mode=="sparse"?375:500);
        if(mode=="helper-loss"){
            helper::missingPartner=true;helper::Frame();
            silent=false;Send(peer,patient);silent=true;
            Check(!helper::hp::Snapshot().partner.component&&!patient.Inspect(clockMs).bleedRemainingMs,
                  "signed binding loss did not exhaust");
        }
        if(mode=="silent"){Run(500);age+=500;}
    }
    if(mode!="silent"){
        patient.Disconnect(clockMs);owner::room.link.connected=false;
    }
    silent=true;Step(0);
    const unsigned terminal=shortTier?(mode=="sparse"?13625:13500):23500;
    for(;;){
        const auto v=patient.Inspect(clockMs);
        Check(v.terminal==(age>=terminal)&&kills==unsigned(age>=terminal),"terminal release boundary");
        Record(age);
        if(age>=terminal+500)break;
        const unsigned step=(std::min)(25u,(age<terminal-3500?terminal-3500:age<terminal?terminal:terminal+500)-age);
        age+=step;Step(step);
    }
    return 0;
}
