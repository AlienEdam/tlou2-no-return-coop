#pragma once

namespace paired_action_relocation_tests {
namespace pd=standalone::player_dodge;
namespace melee=standalone::r97_melee;
using pd::Id;
inline void Identity(){
    const pd::Action old{100,220,{4,1,6},15},live{101,220,{4,1,6},15};
    const melee::NativePair tracks{{220,11,15,0},{220,12,15,1}};
    pd::Owner seed{};
    seed.last=old;seed.root={99,210,{4,0,6},14};
    auto& m=seed.move;m.episode=8;m.serial=9;m.name=220;m.witnessedPair=true;m.performers=tracks;
    m.phase={210,210,1};m.partnerRelative=standalone::paired_body::Anchor{{},1,64,65};
    seed.started=100;seed.observedStageAt=200;seed.finisherHeld=true;
    auto next=seed;
    Check(pd::RebindOwnerAction(next,live,tracks)&&next.last==live&&next.root==seed.root&&
          next.move.partnerRelative==seed.move.partnerRelative&&next.move.phase==seed.move.phase&&
          next.move.serial==9&&next.move.episode==8&&next.started==100&&next.observedStageAt==200&&next.finisherHeld,
          "a relocated successor keeps the opening, stage, measurement and timers");
    const auto reject=[&](pd::Owner before,pd::Action candidate,std::optional<melee::NativePair> observed){
        const auto original=before;
        Check(!pd::RebindOwnerAction(before,candidate,observed)&&before.last==original.last&&before.root==original.root,
              "incomplete or changed identity cannot inherit an allocation");
    };
    reject(seed,old,tracks);reject(seed,live,{});auto a=live;
    ++a.generation;reject(seed,a,tracks);a=live;++a.name;reject(seed,a,tracks);
    a=live;++a.lineage.step;reject(seed,a,tracks);a=live;++a.lineage.context;reject(seed,a,tracks);
    a=live;++a.lineage.id;reject(seed,a,tracks);a=live;a.instance=0;reject(seed,a,tracks);
    auto other=tracks;++other.infected.clip;reject(seed,live,other);
    other=tracks;++other.player.clip;reject(seed,live,other);
    other=tracks;++other.infected.generation;reject(seed,live,other);
    next=seed;next.move.performers=other;reject(next,live,other);
    other=tracks;std::swap(other.infected.role,other.player.role);next.move.performers=other;reject(next,live,other);
    next=seed;next.move.ended=true;reject(next,live,tracks);
    next=seed;next.last.lineage={};a=live;a.lineage={};reject(next,a,tracks);
    next=seed;next.move.witnessedPair=false;reject(next,live,tracks);
}
inline void Publication(){
    using tw_root_commit_tests::Require;
    constexpr Id scope=943117;
    const auto saved=pd::owner;const bool watching=pd::observing;
    pd::ClearOwner();
    Id now=GetTickCount64();
    nr_enemy::Link link{71,73,3,9,now,true,false,true};
    auto remote=link;remote.host=true;
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto mac=sign(bytes);return std::equal(tag.begin(),tag.end(),mac.begin(),mac.end());};
    const auto ack=[&](auto bytes){return tx.Receive(bytes,link,scope,now,verify);};
    const auto send=[&](auto bytes){return rx.Receive(bytes,remote,scope,now,verify);};
    rx.Send<melee::PlayerCatalogue::IncludeNativePairs>(remote,scope,now,sign,ack,true);
    tx.Send<melee::PlayerCatalogue::IncludeNativePairs>(link,scope,now,sign,send,true);
    Require(tx.SupportsNativePairs(scope),"negotiated two tracks");
    const auto name=nr_runner::Sid("meatshield-knee-grab-left");
    // Replay verified controller observations at the publication boundary.
    const pd::Action opening{100,name,{27,1,117},58209};
    const melee::NativePair tracks{{name,6646874297085394806ULL,58209,0},{name,13590768080128445087ULL,58209,1}};
    pd::Move m{};m.name=name;m.witnessedPair=true;m.performers=tracks;
    m.spawner=5454861603677196160ULL;m.ordinal=2;m.hostId=m.guestId=14514633795161380031ULL;
    m.episode=tx.Publish(scope,now,m,&m.serial);
    Require(m.episode&&m.serial,"opening was accepted");
    pd::owner={scope,now,m,{},opening,opening};
    const auto start=now;
    tx.Send(link,scope,now,sign,send);rx.Send(remote,scope,now,sign,ack);
    pd::Move got{};
    Require(rx.Take(scope,now,got)&&got.name==name&&!got.ended&&got.performers==m.performers,"first signed start");
    const auto episode=got.episode,serial=got.serial;
    for(unsigned i=1;i<=9;++i){
        now+=90;link.at=remote.at=now;
        auto live=opening;live.instance+=i;
        Require(pd::RebindOwnerAction(pd::owner,live,tracks)&&pd::owner.last==live&&pd::owner.root==live&&
                pd::owner.move.episode==episode&&pd::owner.move.serial==serial&&pd::owner.started==start,
                "one opening survives a moved action");
    }
    Require(pd::EndOwner(link,now,tx),"real exit");
    tx.Send(link,scope,now,sign,send);
    Require(rx.Take(scope,now,got)&&got.ended&&got.episode==episode&&got.serial==serial+1&&
            got.playedMs==now-start&&!rx.Take(scope,now,got),"one matching END keeps the original elapsed time");
    pd::owner=saved;pd::observing=watching;
}
inline void Run(){
    Identity();Publication();
    std::puts("PASS r737 paired action relocation keeps one opening and one real exit");
}
}
