#pragma once
#include "../src/runner_contact.hpp"

namespace runner_contact_parent_tests {
namespace vr=standalone::victim_roots;
namespace melee=standalone::r97_melee;

inline void Run(){
    constexpr std::uint64_t scope=8,seen=144556375;
    melee::Move contact{};contact.spawner=8410816843716098218ULL;contact.ordinal=2;
    contact.hostId=contact.guestId=8419395286976064213ULL;contact.episode=60;contact.serial=62;contact.npcAttacks=true;
    contact.name=17114127977297210700ULL;contact.runnerReaction=6422703383226224488ULL;
    contact.phase={5181451317246997568ULL,7589767640550976575ULL,2};
    auto strike=contact;strike.serial=61;strike.runnerReaction=0;strike.name=contact.phase.previous;
    strike.phase={contact.phase.root,contact.phase.root,1};
    for(const bool host:{false,true}){
        vr::Pair pair{};pair.peer=contact.hostId;pair.attackerBody=100;pair.defenderBody=host?200:300;
        vr::HostRoot mirror{};mirror.scope=scope;mirror.episode=60;mirror.pair=pair;mirror.stage=1;
        mirror.signedStage=strike;mirror.action={40,strike.name,{},2};
        Check(vr::SameContactParent(mirror,scope,pair,contact),"recorded episode 60 admits the exact signed first strike");
        auto moved=pair;++moved.attackerBody;
        Check(std::string_view(vr::ContactParentRefusal(mirror,scope,moved,contact))=="accepted strike runner binding changed",
              "a changed local runner binding is distinguishable from a missing strike");
        moved=pair;++moved.defenderBody;
        Check(std::string_view(vr::ContactParentRefusal(mirror,scope,moved,contact))=="accepted strike victim binding changed",
              "a changed victim binding preserves the original refusal");
        mirror.pendingEnd=strike;
        Check(!vr::SameContactParent(mirror,scope,pair,contact),"pending END still prevents a contact replay");
        mirror.pendingEnd={};mirror.action={};
        const auto* missing=vr::ContactParentRefusal(mirror,scope,pair,contact);
        Check(missing&&std::string_view(missing)=="accepted native strike allocation or move is missing","a missing native acceptance is reported");
        vr::ContactQueue queue;queue.Select(scope);
        auto normal=[](const melee::Move&,std::uint64_t){};
        queue.Receive(2,contact,seen,normal);
        const char* waiting="runner still playing its strike";unsigned tries{},first{},expired{};
        auto attempt=[&](unsigned,const melee::Move&,const char*& out){++tries;out=waiting;return false;};
        auto trace=[&](const melee::Move& row,const char* event,const char* why){
            Check(row.episode==60&&std::string_view(event)=="runner-contact-first-wait"&&
                  std::string_view(why)=="runner still playing its strike","initial decision stays tied to the signed episode");
            ++first;
        };
        auto expire=[&](const melee::Move&,const char* why){Check(why==missing,"terminal reason comes from the final attempt");++expired;};
        queue.Drain(scope,seen,attempt,normal,expire,trace);
        queue.Receive(2,contact,seen+50,normal);
        waiting=missing;queue.Drain(scope,seen+800,attempt,normal,expire,trace);
        queue.Drain(scope,seen+801,attempt,normal,expire,trace);
        Check(tries==2&&first==1&&expired==1,"one first decision and one terminal outcome without an extra playback attempt");
    }
    std::puts("PASS r166 accepted runner strike parent, first wait and terminal evidence on both observers");
}
}
