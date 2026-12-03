#pragma once
#include "tests_r88_runner_duration.hpp"
#include "tests_r89_idle_runner.hpp"
#include "src/runner_contact.hpp"

namespace r93_contact_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
namespace swings=standalone::runner_swing;
using vr::Id;
using vr::Action;
using r88_swing_tests::Endpoint;
using r88_swing_tests::Deliver;

inline void Advertise(Endpoint& from,Endpoint& to,const ml::Move& contact,unsigned level){
    auto sign=[](auto data){return encounter_join::Hmac(encounter_join::Digest{},data);};
    std::vector<std::uint8_t> originalCapability;
    auto deliver=[&](auto bytes){
        std::vector<std::uint8_t> packet(bytes.begin(),bytes.end());
        if(packet[6]==3){
            originalCapability=packet;
            if(level==3){
                auto corrupt=packet;corrupt.back()^=1;to.Receive(corrupt);
                Check(!to.wire.SupportsRunnerContacts(to.scope),"an unauthenticated capability cannot enable contacts");
            }
        }
        if(packet[6]==4||packet[6]==5){
            const bool supported=to.wire.SupportsRunnerContacts(to.scope,&contact);
            auto corrupt=packet;corrupt.back()^=1;to.Receive(corrupt);
            Check(to.wire.SupportsRunnerContacts(to.scope,&contact)==supported,"an unauthenticated extension changes no capabilities");
        }
        to.Receive(packet);return true;
    };
    from.wire.Send(from.Link(),from.scope,from.now,sign,deliver,true,true,level>=4,level>=5);
    Check(!originalCapability.empty(),"legacy peers continue to see their original advertisement");
    to.Receive(originalCapability);
    Check(to.wire.SupportsRunnerContacts(to.scope),"the peer negotiated signed runner contacts");
}

inline void Case(bool ownerIsHost,const swings::ContactBranches& branch){
    Endpoint owner{ownerIsHost,9,13000},peer{!ownerIsHost,14,86000};
    vr::Pair pair{};pair.enemy={6,4,3,swings::Spawner,ownerIsHost?119133u:144197u,0};
    pair.peer=ownerIsHost?144197:119133;pair.attackerBody=80;pair.defenderBody=90;
    auto other=pair;std::swap(other.enemy.id,other.peer);other.attackerBody=100;other.defenderBody=120;
    auto windup=r88_swing_tests::OpeningMove();
    windup.hostId=119133;windup.guestId=144197;
    windup.name=swings::RunningSwingEntry;
    for(const auto& s:swings::RunnerSwings)if(s.strike==branch.strike)windup.name=s.running;
    windup=Deliver(owner,peer,windup,false);
    auto before=windup;before.phase={windup.name,windup.name,1};before.name=swings::RunnerStrikeFor(windup.name);
    before=Deliver(owner,peer,before,false);
    if(before.name!=branch.strike){
        auto next=before;next.phase={windup.name,before.name,2};next.name=branch.strike;
        before=Deliver(owner,peer,next,false);
    }
    const Action strike{60,before.name,{21,before.phase.index,2},7};
    const vr::Lineage children{21,before.phase.index+1,2};
    const Action reaction{52,branch.reaction,children,6},follow{54,branch.followThrough,children,4};
    vr::RunnerContact seen;
    Check(!seen.Observe(owner.scope,pair,strike,children,reaction,owner.now),"the victim reaction alone never implies a hit");
    auto foreign=follow;foreign.name=swings::Landings.front().follow==branch.followThrough?
        swings::Landings.back().follow:swings::Landings.front().follow;
    Check(!seen.Observe(owner.scope,pair,strike,children,foreign,owner.now)&&!seen.follow.instance,
          "a different authored follow-through cannot satisfy this strike");
    auto differentStep=children;++differentStep.id;
    Check(!seen.Observe(owner.scope,pair,strike,differentStep,follow,owner.now)&&!seen.follow.instance,
          "a different native move sequence cannot confirm the flinch");
    Check(seen.Observe(owner.scope,pair,strike,children,follow,owner.now),"a second child of the very same stock strike completed the contact");
    ml::Move event{};Check(seen.Advance(owner.scope,pair,before,strike,event),"a physical fork advances only its attacker's sequence");
    Check(!owner.wire.Publish(owner.scope,owner.now,event),"an older peer cannot stall the main move stream on a contact it cannot read");
    Advertise(peer,owner,event,3);
    const bool original=swings::Recorded(branch.strike,branch.followThrough,branch.reaction,swings::OriginalContacts);
    Check(owner.wire.SupportsRunnerContacts(owner.scope,&event)==original,"r95 peers can play precisely the original combinations");
    if(!original){
        Check(!owner.wire.Publish(owner.scope,owner.now,event),"an additional contact cannot enter a legacy peer's stream");
        auto end=event;end.ended=true;end.playedMs=121;
        Check(!owner.wire.Publish(owner.scope,owner.now,end),"a terminal cannot leak an unsupported contact");
        auto later=event;later.runnerReaction=0;later.phase={windup.name,event.name,event.phase.index+1};later.name=0xfdeb2005dd285053ULL;
        if(swings::Part(branch.followThrough,swings::OriginalContacts)==swings::ContactPart::Other)
            Check(!owner.wire.Publish(owner.scope,owner.now,later),"an unfamiliar preceding action cannot enter a legacy peer's stream");
    }
    peer.now+=2000;
    Advertise(peer,owner,event,4);
    const bool inR97=swings::Recorded(branch.strike,branch.followThrough,branch.reaction);
    Check(owner.wire.SupportsRunnerContacts(owner.scope,&event)==inR97,"r96 and r97 accept exactly their 19 original triples");
    if(!inR97){
        Check(!owner.wire.Publish(owner.scope,owner.now,event),"the new contact never blocks the r97 queue");
        auto end=event;end.ended=true;end.playedMs=99;
        Check(!owner.wire.Publish(owner.scope,owner.now,end),"the unsupported ending never blocks an older queue");
    }
    peer.now+=2000;
    Advertise(peer,owner,event,5);
    Check(owner.wire.SupportsRunnerContacts(owner.scope,&event),"receiving an older advertisement after the extension preserves support");
    auto wrong=event;wrong.runnerReaction=branch.strike;
    Check(!owner.wire.Publish(owner.scope,owner.now,wrong),"the signed flinch must belong to this strike and follow-through");
    wrong=event;wrong.phase={};Check(!ml::ValidVictimPhase(wrong),"a contact packet cannot be an opening");
    wrong=event;wrong.spawner^=1;Check(!ml::ValidVictimPhase(wrong),"a runner contact cannot name another enemy family");
    wrong=event;wrong.partnerTarget=true;Check(!ml::ValidVictimPhase(wrong),"a mirror's proposed hit cannot become a physical contact");
    Check(owner.wire.Publish(owner.scope,owner.now,event)!=0,"negotiated peer accepts the full contact");
    const auto packets=owner.Send(false);Check(packets.size()==1&&packets[0].size()==152,"both signed children travel together");
    auto damaged=packets[0];damaged[116]^=1;peer.Receive(damaged);
    ml::Move empty{};Check(!peer.wire.Take(peer.scope,peer.now,empty),"modified contact record cannot authorize playback");
    peer.Receive(packets[0]);peer.Receive(packets[0]);event=peer.TakeOne();
    for(const auto& ack:peer.Send(false))owner.Receive(ack);
    Check(event.name==branch.followThrough&&event.runnerReaction==branch.reaction&&event.phase.previous==branch.strike,"signed source fork was preserved");
    const Action anchor{860,branch.strike,{19,4,8},3};
    const vr::Lineage localChildren{19,5,8};
    const Action localFlinch{700,branch.reaction,localChildren,5},localFollow{980,branch.followThrough,localChildren,9};
    auto startMirror=[&]{vr::HostRoot mirror{};mirror.scope=peer.scope;mirror.episode=event.episode;
        mirror.pair=other;mirror.stage=before.phase.index;mirror.signedStage=before;mirror.action=anchor;mirror.requestedName=windup.name;return mirror;};
    unsigned unexpectedStarts{};
    const auto never=[&](Id,const Action&,const Action&)->vr::ContactStart{++unexpectedStarts;return {};};
    vr::RunnerContact natural;
    Check(!natural.Observe(peer.scope,other,anchor,localChildren,localFollow,peer.now)&&
           natural.Observe(peer.scope,other,anchor,localChildren,localFlinch,peer.now),"observer may already have both local branches");
    auto recycled=anchor;++recycled.generation;
    Check(!natural.Confirms(peer.scope,other,event,recycled,peer.now),"a recycled strike of the same name is unrelated");
    auto stale=natural;
    Check(!stale.Observe(peer.scope,other,anchor,localChildren,Action{701,branch.reaction,localChildren,6},peer.now)&&!stale.Complete(),
          "competing local reactions cannot confirm a unique source action");
    vr::ContactPlayback adopted;auto mirror=startMirror();
    Check(adopted.Step(peer.scope,other,event,mirror,natural,peer.now,never)&&mirror.action==localFollow&&
          !adopted.reactionCopied&&!adopted.followCopied,"adopt both actual native children without another stock start");
    Check(!adopted.Step(peer.scope,other,event,mirror,natural,peer.now,never),"duplicate contact cannot replay after adoption");
    if(branch.strike==0xdfa2ba6576015fd1ULL&&branch.reaction==0x592208b2b6e612ceULL){
        auto replacement=anchor;replacement.instance+=40;++replacement.generation;
        for(bool firstOnOriginal:{false,true}){
            auto live=startMirror();
            vr::RunnerContact witnessed;
            const auto& first=firstOnOriginal?anchor:replacement;
            const auto& second=firstOnOriginal?replacement:anchor;
            Check(!witnessed.Observe(peer.scope,other,first,localChildren,localFlinch,peer.now),"one native flinch is one branch");
            Check(witnessed.Observe(peer.scope,other,second,localChildren,localFollow,peer.now+16),
                  "the same runner sequence produced both branches across an allocation change");
            vr::ContactPlayback alreadyPlayed;
            Check(alreadyPlayed.Step(peer.scope,other,event,live,witnessed,peer.now+47,never)&&live.action==localFollow&&
                  !alreadyPlayed.followCopied&&!alreadyPlayed.reactionCopied,"the signed branches need zero extra starts");
            Check(!alreadyPlayed.Step(peer.scope,other,event,live,witnessed,peer.now+110,never),"a refreshed contact cannot replay");
        }
        vr::RunnerContact after;
        after.Observe(peer.scope,other,replacement,localChildren,localFollow,peer.now);
        after.Observe(peer.scope,other,replacement,localChildren,localFlinch,peer.now+16);
        Check(after.Confirms(peer.scope,other,event,anchor,peer.now+47),"the observer can recognize an already completed native contact");
        auto live=startMirror();vr::ContactPlayback waiting;
        const auto defer=[](Id,const Action&,const Action&)->vr::ContactStart{return {};};
        Check(!waiting.Step(peer.scope,other,event,live,{},peer.now,defer),"a receipt may precede both native siblings");
        live.action=replacement;
        Check(waiting.Step(peer.scope,other,event,live,after,peer.now+47,never),"the pending receipt adopts both witnessed native siblings");
        auto otherPair=other;++otherPair.defenderBody;
        Check(!after.Confirms(peer.scope,otherPair,event,anchor,peer.now+47)&&
              !after.Confirms(peer.scope,other,event,anchor,peer.now+801),"the pair and retained time window still apply");
        for(int condition=0;condition<6;++condition){
            auto invalid=anchor;
            switch(condition){
                case 0: invalid.instance=replacement.instance;invalid.generation=replacement.generation+1;break;
                case 1: ++invalid.lineage.step;break;
                case 2: ++invalid.lineage.context;break;
                case 3: ++invalid.lineage.id;break;
                case 4: invalid.generation=0;break;
                case 5: invalid.lineage={};break;
            }
            Check(!after.Confirms(peer.scope,other,event,invalid,peer.now+47),"recycled, unrelated or unidentified parents stay separate");
        }
        auto laterFlinch=localFlinch;laterFlinch.name=0x592206b2b6e60f68ULL;
        auto different=event;different.runnerReaction=laterFlinch.name;
        Check(!after.Confirms(peer.scope,other,different,anchor,peer.now+47),"a different natural flinch cannot confirm the signed variant");
        auto journal=std::make_unique<vr::History>();
        for(bool published:{false,true})journal->Note(event,"sample",owner.Link(),0,nullptr,0,{},{},nullptr,published);
        auto decisions=journal->Json(vr::HistoryKind::Ordinary);
        Check(decisions.find("\"contactQueued\":true")!=std::string::npos&&decisions.find("\"contactQueued\":false")!=std::string::npos,
              "both original publication outcomes reach the ordinary runner journal");
        std::cout<<"PASS r148 Shipyard native contact across strike allocations, zero replay starts, "
                 <<(ownerIsHost?"guest":"host")<<" observer\n";
    }
    vr::ContactPlayback copy;mirror=startMirror();std::vector<Id> calls;
    const auto start=[&](Id name,const Action& prior,const Action& previousReaction){
        Check(prior==anchor,"each child starts from the common strike");
        if(name==branch.followThrough)Check(previousReaction==localFlinch,"the contact cannot run ahead of the victim reaction");
        calls.push_back(name);return vr::ContactStart{name==branch.reaction?localFlinch:localFollow,true,false};
    };
    auto unrelated=other;++unrelated.enemy.book;
    Check(!copy.Step(peer.scope,unrelated,event,mirror,{},peer.now,never),"a different runner binding cannot receive either branch");
    Check(!copy.Step(peer.scope,other,event,mirror,{},peer.now,start)&&calls==std::vector<Id>{branch.reaction},
          "a new player flinch gives the runner its own game update");
    Check(copy.Step(peer.scope,other,event,mirror,{},peer.now+1,start)&&calls==std::vector<Id>{branch.reaction,branch.followThrough},
          "the next update can still start the runner follow-through from the same strike");
    Check(!copy.Step(peer.scope,other,event,mirror,{},peer.now,never),"signed retry cannot add an action or another contact");

    vr::ContactPlayback mixed;mirror=startMirror();calls.clear();
    bool runnerIdle{};
    const Action idleHit{990,branch.followThrough,{55,0,3},8};
    const auto brewery=[&](Id name,const Action& parent,const Action& alreadyStarted){
        Check(parent==anchor,"both actions retain the signed parent");
        if(name==branch.reaction){calls.push_back(name);return vr::ContactStart{localFlinch,true,false};}
        Check(runnerIdle&&alreadyStarted==localFlinch,"the follow-through independently reads its current state");
        calls.push_back(name);return vr::ContactStart{idleHit,true,true};
    };
    Check(!mixed.Step(peer.scope,other,event,mirror,{},peer.now,brewery)&&calls.size()==1,"Brewery first starts the player flinch from the strike");
    runnerIdle=true;
    auto closed=mirror;closed.closed=true;
    Check(!mixed.Step(peer.scope,other,event,closed,{},peer.now+1,never),"an episode that ended between the leaves stays closed");
    Check(mixed.Step(peer.scope,other,event,mirror,{},peer.now+2,brewery)&&mirror.action==idleHit&&mirror.originalSwingEnded&&calls.size()==2,
          "Brewery can start the runner follow-through from idle without repeating the flinch");
    vr::ContactPlayback partial;mirror=startMirror();calls.clear();
    Check(!partial.Step(peer.scope,other,event,mirror,{},peer.now,start),"a single copied flinch holds the contact open");
    vr::RunnerContact naturalFollow;
    naturalFollow.Observe(peer.scope,other,anchor,localChildren,localFollow,peer.now+1);
    Check(partial.Step(peer.scope,other,event,mirror,naturalFollow,peer.now+1,never)&&!partial.followCopied&&calls.size()==1,
          "a follow-through selected by the game between callbacks is adopted once");
    vr::CopiedContact presentation{peer.scope,other,anchor,localFlinch,localFollow};
    Check(presentation.OwnsDamage(peer.scope,other,localFollow,localFlinch)&&
          !presentation.OwnsDamage(peer.scope,unrelated,localFollow,localFlinch)&&
          !presentation.OwnsDamage(peer.scope+1,other,localFollow,localFlinch)&&
          !presentation.OwnsDamage(peer.scope,other,anchor,{}),"only the copied contact action owns duplicate damage");
    auto next=event;next.phase={windup.name,event.name,event.phase.index+1};next.name=0xfdeb2005dd285053ULL;next.runnerReaction=0;
    Check(ml::ValidVictimPhase(next),"an ordinary combo can continue from the runner follow-through");
    auto end=event;end.ended=true;end.playedMs=990;
    const auto receivedEnd=Deliver(owner,peer,end,false);
    Check(receivedEnd.runnerReaction==branch.reaction&&receivedEnd.playedMs==990,"a measured ending preserves the same signed fork");
    ++owner.scope;++owner.encounter;
    Check(!owner.wire.SupportsRunnerContacts(owner.scope)&&!owner.wire.Publish(owner.scope,owner.now,event),"encounter changes reset the capability");
    Check(!unexpectedStarts,"duplicate contacts and unrelated actors cannot start a stock action");
}

inline void Queue(){
    vr::ContactQueue queue;queue.Select(5);
    ml::Move m{};m.hostId=10;m.guestId=20;m.spawner=swings::Spawner;m.episode=1;m.npcAttacks=true;
    m.name=swings::RecordedContacts[0].followThrough;m.runnerReaction=swings::RecordedContacts[0].reaction;
    m.phase={swings::RunnerSwings[2].running,swings::RecordedContacts[0].strike,2};m.serial=3;
    unsigned attempts{},played{},expired{};bool ready{};
    const auto tryContact=[&](unsigned,const ml::Move&,const char*&){++attempts;return ready;};
    const auto normal=[&](const ml::Move&,Id){++played;};
    const auto drop=[&](const ml::Move&,const char*){++expired;};
    auto end=m;end.serial=4;end.ended=true;
    queue.Receive(0,m,200,normal);queue.Receive(0,m,200,normal);queue.Receive(0,end,210,normal);
    auto independent=m;independent.runnerReaction=0;queue.Receive(1,independent,212,normal);
    queue.Drain(5,230,tryContact,normal,drop);
    Check(attempts==1&&played==1&&expired==0,"an early contact holds its own ending while other runners progress");
    ready=true;queue.Drain(5,740,tryContact,normal,drop);
    Check(!queue.occupied&&attempts==2&&played==2&&!expired,"delayed native contact precedes the ending");
    ready=false;queue.Receive(0,m,1000,normal);queue.Drain(5,1801,tryContact,normal,drop);
    Check(expired==1&&!queue.occupied,"unavailable participants expire without a late start");
    queue.Receive(0,m,1900,normal);queue.Select(6);
    Check(!queue.occupied,"a new session discards both unresolved actions");
    std::vector<std::pair<Id,std::string>> notices;
    const auto trace=[&](const ml::Move& contact,const char* label,const char*){notices.emplace_back(contact.episode,label);};
    queue.Receive(0,m,2100,normal,trace);
    queue.Receive(0,m,2101,normal,trace);
    queue.Drain(6,2102,[](unsigned,const ml::Move&,const char*&){return true;},normal,drop);
    auto refresh=m;++refresh.serial;
    queue.Receive(0,refresh,2110,normal,trace);
    auto newer=m;++newer.episode;newer.serial=refresh.serial+1;
    queue.Receive(0,newer,2120,normal,trace);
    auto last=newer;++last.episode;++last.serial;
    queue.Receive(0,last,2130,normal,trace);
    Check(notices==std::vector<std::pair<Id,std::string>>{{m.episode,"runner-contact-received"},
          {newer.episode,"runner-contact-received"},{newer.episode,"runner-contact-superseded"},{last.episode,"runner-contact-received"}},
          "each admitted contact is recorded once and replacing a pending contact names its own episode");
    queue.Select(7);queue.Receive(0,m,1,normal,trace);
    Check(notices.size()==5&&notices.back()==notices.front(),"a new encounter can reuse the original episode");
}
inline void SchoolPartnerAttack(){
    constexpr Id opening=0x09fb8fc5557ba51bULL,strike=0xb95b3c9ad7f94698ULL;
    constexpr Id flinch=0xae8998c235d2da8bULL,follow=0x1f3a601e8cd977e7ULL,blade=0x31b8e41b0ded63f9ULL;
    r89_idle_runner::Fight fight{116829,140823,opening};
    const auto scope=fight.guest.scope;
    const auto& pair=fight.pair;
    auto& chain=fight.chain;
    auto& mirror=fight.mirror;
    const auto signedPhase=[&](Id name,Id reaction,unsigned elapsed){
        fight.host.now+=elapsed;fight.guest.now+=elapsed;
        const auto& before=fight.sent;
        auto next=before;next.phase={opening,before.name,before.phase.index+1};
        next.name=name;next.runnerReaction=reaction;
        fight.sent=Deliver(fight.host,fight.guest,next,false);
        return fight.sent;
    };
    const auto first=signedPhase(strike,0,469);
    Check(chain.TrackHostPhase(scope,pair,first,mirror,fight.guest.now),"guest received the host runner's upward swing");
    const auto windup=fight.live;
    const Action knife{411,blade,{54,1,3},32};
    const standalone::melee_query::Reading onRunner{blade,pair.defender.id,pair.attacker.id,true},free{0,0,0,true};
    constexpr Id physical=79;
    Check(vr::PartnerAttackingRunner(knife,onRunner,free,pair.attacker.id,pair.defender.id,physical),"guest reads the partner striking this runner");
    for(auto other:{standalone::melee_query::Reading{blade,physical,pair.attacker.id,true},
                    standalone::melee_query::Reading{blade,pair.attacker.id,pair.defender.id,true},
                    standalone::melee_query::Reading{blade,pair.defender.id,pair.attacker.id+1,true},
                    standalone::melee_query::Reading{strike,pair.defender.id,pair.attacker.id,true},
                    standalone::melee_query::Reading{}}){
        Check(!vr::PartnerAttackingRunner(knife,other,free,pair.attacker.id,pair.defender.id,physical),"other actor, move or unreadable query is excluded");
    }
    Check(!vr::PartnerAttackingRunner(knife,onRunner,{strike,physical,pair.attacker.id,true},pair.attacker.id,pair.defender.id,physical),
          "physical guest's own melee stays separate");
    Check(chain.RememberPartnerAttack(scope,pair,mirror,first,knife)&&
          chain.Receive(scope,pair,first,knife)==vr::PhaseArrival::Outside,"record the partner blade without starting the runner strike");
    auto example=first;example.name=follow;example.runnerReaction=flinch;example.phase={opening,strike,2};
    Advertise(fight.guest,fight.host,example,5);
    const auto contact=signedPhase(follow,flinch,234);
    const auto contactAt=fight.guest.now;
    const auto combo=signedPhase(r89_idle_runner::UpEnter,0,235);
    Check(!vr::SameContactParent(mirror,scope,pair,contact),"guest never played the host's first strike");
    auto unobserved=chain;unobserved.partnerAttackAtStrike={};
    auto changed=knife;++changed.generation;
    auto other=pair;++other.peer;
    auto terminal=contact;terminal.ended=true;
    auto invalid=contact;invalid.runnerReaction=blade;
    Check(!unobserved.LeaveContactToPartner(scope,pair,mirror,contact,knife,contactAt)&&
          !chain.LeaveContactToPartner(scope,pair,mirror,contact,changed,contactAt)&&
          !chain.LeaveContactToPartner(scope,pair,mirror,contact,{},contactAt)&&
          !chain.LeaveContactToPartner(scope,other,mirror,contact,knife,contactAt)&&
          !chain.LeaveContactToPartner(scope+1,pair,mirror,contact,knife,contactAt)&&
          !chain.LeaveContactToPartner(scope,pair,mirror,terminal,knife,contactAt)&&
          !chain.LeaveContactToPartner(scope,pair,mirror,invalid,knife,contactAt),"both observations and signed contact must match");
    // Exercise the same contact queue used by the guest script. Keep the prior behavior
    // as a control: expiring the unplayed contact leaves a missing signed predecessor.
    auto baseline=chain;
    vr::ContactQueue before;before.Select(scope);
    unsigned lost{},expired{};
    const auto oldNormal=[&](const ml::Move& move,Id seen){
        if(!baseline.TrackHostPhase(scope,pair,move,mirror,seen)&&!baseline.IdleCandidate(scope,pair,move,mirror))++lost;
    };
    before.Receive(0,contact,contactAt,oldNormal);before.Receive(0,combo,fight.guest.now,oldNormal);
    before.Drain(scope,contactAt+801,[&](unsigned,const ml::Move&,const char*&){return false;},oldNormal,[&](const ml::Move&,const char*){++expired;});
    Check(lost==1&&expired==1,"prior path also lost the subsequent upward combo");
    vr::ContactQueue after;after.Select(scope);
    unsigned skipped{},comboStarts{};
    const auto resume=[&](const ml::Move& move,Id seen){
        Check(move==combo&&chain.TrackHostPhase(scope,pair,move,mirror,seen),"the later host combo has a verified predecessor");
        fight.Fresh(move);++comboStarts;
    };
    after.Receive(0,contact,contactAt,resume);
    after.Drain(scope,contactAt,[&](unsigned,const ml::Move& move,const char*&){
        Check(chain.LeaveContactToPartner(scope,pair,mirror,move,knife,contactAt),"keep the witnessed partner melee on the guest");
        ++skipped;return true;
    },resume,[](const ml::Move&,const char*){Check(false,"unexpected contact expiry");});
    Check(skipped==1&&!mirror.stage&&mirror.action==windup&&!chain.PendingFirstStrike(scope,mirror,contactAt)&&
          chain.AlreadySkipped(scope,pair,contact)&&!chain.AlreadySkipped(scope,pair,invalid)&&
          chain.PassedFirstStrike(scope,pair,first)&&!chain.PassedFirstStrike(scope,other,first)&&
          !chain.Permits(scope,pair,first.name,windup,{windup.lineage.id,windup.lineage.step+1,windup.lineage.context}),
          "an unplayed contact has no native confirmation, copied damage or late first strike");
    after.Receive(0,combo,fight.guest.now,resume);
    Check(comboStarts==1&&mirror.stage==3&&mirror.originalSwingEnded&&!fight.cancellations,"resume once from genuine idle");
    Check(chain.AlreadySkipped(scope,pair,contact)&&!chain.ReserveIdle(scope,pair,combo,mirror),"late duplicate cannot restart either action");
    fight.Natural(r89_idle_runner::UpHit,797,false);
    Check(mirror.stage==4&&mirror.action.name==r89_idle_runner::UpHit,"guest naturally continues the upward combo");
    chain.Close();
    Check(!chain.AlreadySkipped(scope,pair,contact),"a closed encounter releases the interrupted hit");
    std::cout<<"PASS r102 School runner resumes its combo after the partner blade hit, with signed phase and ownership controls\n";
}
inline void Run(){
    for(bool host:{false,true})for(const auto& branch:swings::RecordedContacts)Case(host,branch);
    // The two additional signed contacts came from Subway and Brewery.
    Case(true,{0x48726a7cd24c41cbULL,0xab0dbe977b723c5cULL,0x9214a7b25ba05f8eULL});
    Case(false,{0x7cd5306369fc0f4fULL,0xbfdf9d903b714d37ULL,0xd3fd43e4db39f9dfULL});
    for(const auto& landing:swings::Landings)for(Id flinch:swings::StandingFlinches)
        Check(swings::SupportedContact(landing.strike,landing.follow,flinch),"the authored pair accepts an actual standing flinch");
    Check(!swings::SupportedContact(0,0,swings::StandingFlinches.front())&&
          !swings::SupportedContact(swings::Landings[0].strike,swings::Landings[1].follow,swings::StandingFlinches.front()),
          "unrelated children cannot create a hit");
    Queue();SchoolPartnerAttack();
    std::cout<<"PASS r96 recorded player flinches and runner follow-throughs, both victim roles and mixed peer capabilities\n";
    std::cout<<"PASS r98 Subway and Brewery contacts, independent flinch and follow-through updates\n";
}
}
