#pragma once
#include "../src/runner_contact.hpp"

namespace runner_contact_readback_tests {
namespace vr=standalone::victim_roots;
namespace melee=standalone::r97_melee;
namespace swings=standalone::runner_swing;
using Id=melee::Id;

inline void Run(){
    constexpr Id scope=21;
    vr::ContactQueue queue;queue.Select(scope);
    vr::History journal;
    const nr_enemy::Link link{41,82,2,1,1000,true,true,true};
    melee::Move contact{};
    contact.spawner=swings::Spawner;contact.hostId=10;contact.guestId=20;contact.episode=1;contact.serial=3;
    contact.npcAttacks=true;
    contact.name=swings::RecordedContacts[0].followThrough;
    contact.runnerReaction=swings::RecordedContacts[0].reaction;
    contact.phase={swings::RunnerSwings[2].running,swings::RecordedContacts[0].strike,2};
    constexpr char missing[]="matching strike unavailable";
    constexpr char occupied[]="runner is in a local fight or separation could not be verified";
    const char* why=missing;
    unsigned attempts{},normalStages{},expired{},superseded{};
    const auto hold=[&](unsigned,const melee::Move&,const char*& waiting){++attempts;waiting=why;return false;};
    const auto normal=[&](const melee::Move&,Id){++normalStages;};
    const auto expire=[&](const melee::Move& event,const char* waiting){
        ++expired;
        Check(waiting==occupied,"expiry records the most recent callback decision");
        journal.Note(event,"host-contact-expired",link,0,"existing terminal reason",0,{},{},waiting);
    };
    const auto trace=[&](const melee::Move& event,const char* label,const char* waiting){
        if(std::string_view(label)=="runner-contact-superseded"){
            ++superseded;
            Check(waiting==missing,"supersession retains the discarded contact's decision");
            journal.Note(event,label,link,0,nullptr,0,{},{},waiting);
        }
    };
    queue.Receive(0,contact,1000,normal,trace);
    queue.Drain(scope,1001,hold,normal,expire);
    why=occupied;queue.Drain(scope,1790,hold,normal,expire);
    queue.Drain(scope,1801,hold,normal,expire);
    auto pending=contact;++pending.episode;++pending.serial;
    queue.Receive(0,pending,1810,normal,trace);
    why=missing;queue.Drain(scope,1811,hold,normal,expire);
    auto next=pending;++next.episode;++next.serial;next.runnerReaction=0;
    queue.Receive(0,next,1820,normal,trace);
    Check(attempts==3&&expired==1&&superseded==1&&normalStages==1&&!queue.occupied,
          "reporting keeps the deadline and does not play a stale reaction");
    const auto json=journal.Json();
    Check(json.find("\"targetEvidence\":\"matching strike unavailable\"")!=std::string::npos&&
          json.find("\"reason\":\"existing terminal reason\"")!=std::string::npos,
          "the terminal journal preserves its reason and the contact readback");
    std::puts("PASS r162 runner contact wait evidence at expiry and supersession without a late start");
}
}
