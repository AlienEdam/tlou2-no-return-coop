// SPDX-License-Identifier: GPL-3.0-only
#include <iostream>
#include <stdexcept>
#include <atomic>
#include <optional>
#include <string_view>
#include "coop_death_scene.hpp"
#include "coop_revive_damage.hpp"
#ifdef PLAYBACK
#include <memory>
#include <paired_down.hpp>
#include <lib/method6/enemy/grab_moves.hpp>
namespace injuries=standalone::injuries;
std::uint64_t fixtureStruggle{};
namespace victim_roots=standalone::victim_roots;
namespace partner_grab_prompt {constexpr std::uint64_t GrabType=968119338704262950ULL;}
namespace EnvironmentDelivery {constexpr bool current=false;}
#include <victim_camera.hpp>
namespace victim_camera=standalone::victim_camera;
#include <bystander_pair.hpp>
#include <grab_route.hpp>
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
bool failSecond{},noAlignment{};
U readyAt{};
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
using Vote=rv::Vote;
Vote cutAfter{},lastHost{},lastGuest{};
bool silent{},cut{},dropped{},loseReceipt{};
unsigned votes{},packets{};
U firstHelp{},fullHold{};
unsigned wireHash{};
void Disconnect(){
    silent=true;dropped=true;
    patient.Disconnect(clockMs);owner::room.link.connected=false;
}
void Send(rv::Channel& from,rv::Channel& to){
    from.Send(clockMs,Sign,[&](rv::Bytes bytes){
        if(silent)return;
        rv::Packet packet{};
        Check(rv::Decode(bytes.first(rv::WireSize),packet),"packet decode");
        ++packets;
        for(auto byte:bytes)wireHash=wireHash*31u+byte;
        if(packet.helpTarget&&!firstHelp)firstHelp=clockMs;
        if(packet.helpTarget&&packet.heldMs==5000&&!fullHold)fullHold=clockMs;
        if(loseReceipt&&packet.vote==Vote::Receipt)return;
        Check(to.Receive(bytes,clockMs,[](rv::Bytes data,rv::Bytes tag){
            const auto mac=Sign(data);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
        }),"packet refused");
        if(packet.vote!=Vote::None){
            (packet.host?lastHost:lastGuest)=packet.vote;
            votes|=1u<<static_cast<unsigned>(packet.vote);
            if(packet.vote==cutAfter)cut=true;
        }
    });
    // Deliver the selected vote first, then drop the link before the other
    // side can transmit the next vote. ReceiptSent is set on return from Send.
    if(cut){cut=false;Disconnect();}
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
void Knock(bool missingCard=false){
    owner::Frame();
    owner::missingCard=missingCard;
    Check(patient.Inspect(clockMs).armed&&Write(0),"initial zero declined");
    owner::missingCard=false;
    owner::health=1;Step(0);
    Check(patient.Inspect(clockMs).localDown,"missing patient");
#ifdef PLAYBACK
    const auto witness=victim_camera::journal.Read();
    Check(victim_camera::journal.enabled&&witness.window.episode==patient.Inspect(clockMs).localEpisode&&
          !witness.rows.empty()&&witness.rows.front().kind==victim_camera::Kind::Protected,
          "default trace missed the protected physical patient");
#endif
}
void Rescue(unsigned count){
    helper::interact=true;Run(5550);helper::interact=false;Run(450);
    Check(!patient.Inspect(clockMs).localDown&&owner::hp::restores==count&&kills==0,"restore count");
}
void Record(unsigned age){
    auto v=patient.Inspect(clockMs);
    std::cout<<age<<','<<unsigned(lastHost)<<','<<unsigned(lastGuest)<<','<<votes<<','<<v.detached<<','
             <<coop_death::From(v).Valid()<<','<<v.localDown<<','<<v.patientOffer<<','<<v.bleedRemainingMs<<','
             <<v.markerRemainingMs<<','<<(v.localDown&&!v.bleedRemainingMs&&!v.restorePending)<<','
             <<v.terminal<<','<<kills<<','<<owner::hp::terminalCalls.load()<<','<<v.beingHelped<<','
             <<v.restorePending<<','<<owner::hp::restores.load();
    if(!v.localDown&&!v.terminal){std::cout<<",-1,-1,-1\n";return;}
    std::cout<<','<<Write(0)<<','<<Write(8);
    owner::missingCard=true;std::cout<<','<<Write(0)<<'\n';owner::missingCard=false;
}
#ifdef PLAYBACK
void CheckEnds(gr::End reason){
    unsigned local{},remote{};
    for(const auto& slot:gr::history){
        const auto row=slot.load();
        if(row.event!=gr::Event::End||!row.episode)continue;
        Check(row.reason==reason,"wrong presentation end reason");
        ++(row.local?local:remote);
    }
    Check(local==1&&remote==1,"missing or duplicate end row");
}
#endif
// One continuous mapped hold. No second attempt after release. Compare
// every frame, including the first offer and the normal busy send cadence.
void SetupHold(std::string_view mode,unsigned tier){
    const U injury=clockMs;
    firstHelp=fullHold=packets=wireHash=0;
    duration=mode=="hold-zero"?0.f:2.6f;
    failSecond=mode=="hold-partial";
    noAlignment=mode=="hold-alignment";
    if(mode=="hold-retry")readyAt=injury+250;
    if(failSecond)readyAt=injury+100; // Fail on the first helper input frame.
    Knock(mode=="hold-binding");
    std::cout<<"age,down,offer,reachable,patientUI,helperUI,input,awaiting,accepted,progress,bleed,"
                "marker,packets,wireHash,firstHelp,fullHold,restores,kills\n";
    for(unsigned age=0;age<=6000;age+=25){
        helper::interact=age>=100&&age<5300;
        if(age)Step(25);
        const auto a=patient.Inspect(clockMs),b=peer.Inspect(clockMs);
        namespace p=owner::coop_revive_play;
        namespace h=helper::coop_revive_play;
        std::cout<<age<<','<<a.localDown<<','<<a.patientOffer<<','<<b.canOffer<<','
                 <<(p::presented==clockMs&&p::offer)<<','<<(h::presented==clockMs&&h::offer)<<','
                 <<(h::presented==clockMs&&h::sampledHold)<<','<<b.awaitingReply<<','<<a.beingHelped<<','
                 <<a.progressMs<<','<<a.bleedRemainingMs<<','<<a.markerRemainingMs<<','<<packets<<','
                 <<wireHash<<','<<(firstHelp?firstHelp-injury:0)<<','<<(fullHold?fullHold-injury:0)
                 <<','<<owner::hp::restores.load()<<','<<kills<<'\n';
    }
#ifdef PLAYBACK
    namespace g=owner::grab_replay;
    Check(!helper::plays&&!g::live&&owner::plays==(failSecond?1u:0u),"unexpected setup playback");
    Check((mode=="hold-binding")==(!g::lookups),"wrong binding path");
    if(noAlignment)Check(g::alignments!=0,"missing alignment query");
    if(failSecond)Check(owner::fades==3,"partial cleanup");
    if(mode=="hold-retry")Check(g::lookups==5,"retry survived accepted rescue");
#endif
    Check(!kills&&owner::hp::restores==tier+1&&!peer.Inspect(clockMs).remoteDown,"single hold lost");
}
int main(int argc,char** argv){
    Check(argc==5,"seat tier clip scenario");
    owner::room.link.host=std::string_view(argv[1])=="host";
    helper::room.link.host=!owner::room.link.host;
    const unsigned tier=std::stoul(argv[2]),clip=std::stoul(argv[3]);
    const auto window=rv::BleedWindow(tier);
    const std::string_view mode=argv[4];
    helper::Frame();Run(850);
    for(unsigned i=0;i<tier;++i){Knock();Run(400);Rescue(i+1);}
    const bool early=mode=="start"||mode=="middle";
    const bool loss=mode=="helper-loss"||mode=="limit-loss";
    const bool attacker=mode=="owner"||mode=="helper";
    const bool noStart=mode=="disabled"||mode=="setup"||mode=="partial";
    unsigned extension=0;
    duration=mode=="setup"?0.f:float(clip)/1000.f;
    failSecond=mode=="partial";
    if(mode=="delay")readyAt=clockMs+125;
    if(mode=="offer")cutAfter=Vote::Offer;
    if(mode=="accept")cutAfter=Vote::Accept;
    if(mode=="commit")cutAfter=Vote::Commit;
    if(mode=="receipt")cutAfter=Vote::Receipt;
#ifdef PLAYBACK
    gr::enabled=mode!="disabled";gr::peerScope=1;
    if(!noStart)extension=clip;
    const bool retry=mode=="foreign"||mode=="released";
    const bool borrowed=mode=="borrowed";
    const bool refusal=mode=="scan"||mode=="allocate";
    const bool handoff=mode=="end-first"||mode=="cue-first";
    const bool earlyRefusal=mode=="duration"||mode=="unaligned";
    const bool conflict=earlyRefusal||mode=="fight"||mode=="seat"||mode=="handle"||mode=="controller"||mode=="restore";
    const bool lossAfter=mode=="lost";
    if(mode=="wall"||mode=="open"||mode=="drain"||retry||borrowed||refusal||conflict||lossAfter||handoff){
        const bool host=owner::room.link.host;
        fixtureStruggle=mode=="wall"?8541143475342338523ULL:5996787383996192422ULL;
        {
            injuries::Damage hit({"physical hit",871,host?31u:45u,host?45u:31u,7,3});
            Knock();
        }
        const auto before=patient.Inspect(clockMs);
        Check(before.patientOffer&&!owner::plays&&!helper::plays,"struggle took rescue");
        if(mode=="drain"){
            Run(gr::AcquireMs);fixtureStruggle=0;Step(16);
            Check(!owner::plays&&!helper::plays&&patient.Inspect(clockMs).bleedRemainingMs==window-gr::AcquireMs-16,
                "late finisher after ordinary drain");
        }else{
            namespace observed=helper::grab_replay;
            const auto injury=clockMs;
            Check(owner::coop_revive_play::presented==injury,"ordinary down presentation skipped while waiting");
            gr::sourceSequence=58;
            if(conflict||borrowed||refusal||lossAfter||handoff){
                helper::conflictMode=mode;
                observed::by::SetOrdinary(helper::room.link.host,mode=="restore");
                Check(bool(observed::by::Enemy(20)),"missing navigation owner before injury");
                if(mode=="end-first")observed::by::OrdinaryEnd();
            }
            if(refusal)owner::refusalMode=mode;
            if(borrowed){
                // The observer's ordinary playback arrived first. Its tracks
                // remain visible during the simulated bystander blend-out.
                // A readable fade cannot become a protected role.
                observed::live=3;
                observed::tw_state::frames.oneWayMs=10;
            }
            if(retry)noAlignment=true;
            fixtureStruggle=0;Step(15);
            if(refusal){
                Check(!owner::plays&&!helper::plays&&patient.Inspect(clockMs).patientOffer,"unsubmitted setup stole rescue");
                owner::refusalMode={};Step(16);
            }
            if(retry){
                Check(!owner::plays&&!helper::plays&&patient.Inspect(clockMs).patientOffer,"alignment did not defer");
                owner::foreignOpponent=mode=="foreign";owner::released=mode=="released";
                noAlignment=false;Step(110);
                if(owner::foreignOpponent){
                    owner::foreignOpponent=false;Run(50);
                    Check(!owner::plays&&!helper::plays&&patient.Inspect(clockMs).bleedRemainingMs==window-175,
                          "conflicting action replayed or extended the clock");
                    Rescue(tier+1);return 0;
                }
            }
            constexpr std::array<unsigned,2> once{1,1},never{};
            Check(owner::starts==once&&owner::firstPhase>0,"missing or restarted successor");
            Check(owner::coop_revive_play::presented<clockMs,"ordinary presentation ran during protected playback");
            if(lossAfter){
                Check(helper::starts==once,"observer start");
                observed::live=2;Step(16);
                Check(!observed::driver.play.mask&&helper::fades==2,"lost track retained survivor");
                Run(150);Check(helper::starts==once,"lost track restarted");Rescue(tier+1);return 0;
            }
            if(handoff){
                if(mode=="cue-first")observed::by::OrdinaryEnd();
                Check(observed::stops==once&&!observed::struggle&&!observed::by::Enemy(20),"struggle contributed after handoff");
                Check(helper::starts==once&&observed::live==3,"struggle END stopped the bite");
            }
            if(mode=="seat")Check(helper::mem::seatChecks>0,"seat fault did not reach observer controller check");
            if(conflict||borrowed){
                Check(helper::starts==never&&!observed::driver.play.mask,"unsafe observer start");
                if(earlyRefusal){
                    Check(observed::lookups&&((mode=="unaligned")==bool(observed::alignments)),"wrong observer refusal");
                    Check(!observed::by::Enemy(20)&&!observed::by::returns&&gr::receiver.Retired(1,58),"refused cue retained a writer before END");
                    observed::by::OrdinaryEnd();
                    Check(!observed::by::Enemy(20),"late END revived the writer");
                }
                if(borrowed||mode=="restore")Check(observed::by::drops==1&&!observed::by::drawing.load(),"ordinary root retained");
                helper::conflictMode={};observed::live=0;Run(175);
                Check(helper::starts==never,"declined cue restarted");Rescue(tier+1);return 0;
            }
            if(refusal)Check(!observed::by::drawing.load()&&observed::by::returns==0,"stream-only entrance survived");
            if(helper::starts!=once||owner::firstPhase!=helper::firstPhase)std::cerr<<gr::Status()<<" phases "<<owner::firstPhase<<" "<<helper::firstPhase<<"\n";
            Check(helper::starts==once&&owner::firstPhase==helper::firstPhase,"observer phase or start count");
            Check(Write(0)&&patient.Inspect(clockMs).localEpisode==before.localEpisode,"late zero changed patient");
            Run(clip-static_cast<unsigned>(clockMs-injury));
            Check(owner::starts==once&&helper::starts==(borrowed?never:once),"role started twice");
            const auto v=patient.Inspect(clockMs);
            Check(owner::coop_revive_play::presented==clockMs,"ordinary presentation did not resume");
            Check(v.patientOffer&&v.bleedRemainingMs==window&&owner::fades==3&&helper::fades==(borrowed?0u:3u),
                "successor did not hand back on fixed deadline");
        }
        Check(gr::Status().find("waiting for successor")!=std::string::npos,"missing wait trace");
        Rescue(tier+1);return 0;
    }
#endif
    if(mode.starts_with("hold-")){SetupHold(mode,tier);return 0;}
    const U injury=clockMs;
    const auto advanceTo=[&](unsigned age){
        Check(injury+age>=clockMs,"time reversed");
        Run(static_cast<unsigned>(injury+age-clockMs));
    };
    Knock();
    if(mode=="delay")Run(125);
#ifdef PLAYBACK
    if(extension){
        Check(owner::plays==3&&helper::plays==3,"verified pair did not play on both VMs");
        Check(!patient.Inspect(clockMs).patientOffer,"offered before clip end");
        if(mode=="delay")Check(owner::firstPhase>0.f&&owner::firstPhase==helper::firstPhase,"setup latency restarted clip");
        const auto& request=owner::grab_replay::driver.play.request;
        Check(!patient.StartVisual(request,clockMs,clip),"duplicate start extended deadline");
    }else Check(helper::plays==0&&owner::plays==(failSecond?1u:0u),"unverified play");
#endif
    std::cout<<"age,hostVote,guestVote,votes,detached,committed,down,offer,bleed,marker,exhausted,terminal,"
                "kill,confirmed,help,restoring,restores,zero,positive,missingCardZero\n";
    if(mode=="fixed-cut"){
        // Same wall-clock cut as the review. The unextended control can
        // already have a committed verdict while the longer clock cannot.
        loseReceipt=true;
        advanceTo(10050);
        clockMs+=25;Disconnect();Step(0);
        for(unsigned at=10075;at<=26000;at+=25){
            Record(at);
            if(at<26000)Step(25);
        }
        Check(kills==1&&owner::hp::terminalCalls==1,"fixed-cut release count");
        return 0;
    }
    if(early){
        advanceTo(mode=="start"?125:clip/2);
        Disconnect();Step(0);
#ifdef PLAYBACK
        Check(owner::fades==3,"disconnect retained local roles");
#endif
    }else if(loss||attacker){
        const unsigned when=mode=="limit-loss"?clip:clip==12000?10500:1250;
        if(extension){
            advanceTo(when-25);
            helper::missingPartner=mode=="helper-loss";
            owner::missingPartner=mode=="limit-loss";
            owner::badAttacker=mode=="owner";helper::badAttacker=mode=="helper";
            Step(25);Step(0);
            owner::missingPartner=helper::missingPartner=owner::badAttacker=helper::badAttacker=false;
#ifdef PLAYBACK
            // Native cleanup must re-identify a lost actor before dispatch.
            if(attacker)Step(0);
            Check(owner::fades==3&&helper::fades==3,"loss retained roles");
            if(mode=="helper-loss")CheckEnds(gr::End::Disconnect);
            if(attacker)CheckEnds(gr::End::Replaced);
#endif
        }
        if(loss){Disconnect();Step(0);}
    }
    const unsigned first=early?clip/2+25:noStart?500:mode=="delay"?125:0;
    advanceTo(extension+first);
    Check(!votes,"premature verdict");
    const auto open=patient.Inspect(clockMs);
    Check(open.localDown&&open.bleedRemainingMs==window-first,"incorrect remaining time");
    if(!dropped)Check(open.patientOffer,"no rescue at clip boundary");
#ifdef PLAYBACK
    if(extension)Check(owner::fades==3&&helper::fades==3,"clip exceeded its bound");
#endif
    Record(extension+first);
    if(mode=="rescue"){
        Run(400);Check(peer.Inspect(clockMs).canOffer,"helper cannot reach");
        helper::interact=true;
        for(unsigned ms=425;ms<=6000;ms+=25){
            Step(25);Record(extension+ms);
            if(!patient.Inspect(clockMs).localDown)break;
        }
        helper::interact=false;Run(450);
        Check(!peer.Inspect(clockMs).remoteDown&&owner::hp::restores==tier+1&&!kills,"rescue count");
        return 0;
    }
    // No help. Compare late writes, all vote transitions and the first
    // terminal frame. Expiry is measured from injury on both builds.
    advanceTo(extension+window-500);
    unsigned terminalAt{};
    for(unsigned ms=window-475;ms<=window+4000;ms+=25){
        if(ms==window-25&&mode=="before")Disconnect();
        if(ms==window&&(mode=="silent"||mode=="sparse"))silent=true;
        if(mode=="sparse"&&ms>=window&&ms<window+125)continue;
        Step(static_cast<unsigned>(injury+extension+ms-clockMs));
        const auto state=patient.Inspect(clockMs);
        Check(state.terminal||state.localDown,"lost patient");
        if(ms<window)Check(!votes&&state.bleedRemainingMs==window-ms,"early expiry");
        else Check(!state.bleedRemainingMs&&!state.patientOffer,"late expiry");
        if(state.terminal&&!terminalAt)terminalAt=ms;
        Record(extension+ms);
        if(terminalAt&&ms>=terminalAt+500)break;
    }
    Check(terminalAt&&kills==1&&owner::hp::terminalCalls==1,"terminal release count");
    if(cutAfter!=Vote::None)Check(dropped&&(votes&(1u<<unsigned(cutAfter))),"disconnect missed requested vote");
    if(mode=="reply")Check(votes==30,"missing verdict stage");
    if(mode=="silent"||early||loss||mode=="before"||mode=="sparse")
        Check(terminalAt==window+3500+(mode=="sparse"?125:0),"fallback deadline");
}
