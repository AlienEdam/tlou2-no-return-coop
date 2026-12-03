#pragma once
#include "tests_runner_contacts.hpp"
#include "src/player_hit_feedback.hpp"

namespace runner_local_hits_tests {
namespace en=standalone::enemies;
namespace ml=standalone::r97_melee;
namespace feedback=standalone::player_feedback;
using Route=en::RunnerContactRoute;
using Packet=r88_swing_tests::Packet;
using Id=std::uint64_t;
constexpr Id Spawner=standalone::runner_swing::Spawner;

inline std::vector<Packet> Advertise(ml::Messages& sender,const nr_enemy::Link& link,Id scope,bool optIn){
    std::vector<Packet> rows;
    auto sign=[](auto bytes){return encounter_join::Hmac(encounter_join::Digest{},bytes);};
    auto emit=[&](auto bytes){rows.emplace_back(bytes.begin(),bytes.end());return true;};
    sender.Send(link,scope,link.at,sign,emit,true,true,true,true,optIn);
    return rows;
}
inline void Accept(ml::Messages& receiver,const nr_enemy::Link& link,Id scope,const Packet& packet){
    auto verify=[](auto data,auto mac){
        const auto digest=encounter_join::Hmac(encounter_join::Digest{},data);
        return std::equal(mac.begin(),mac.end(),digest.begin());
    };
    Check(receiver.Receive(packet,link,scope,link.at,verify),"recognize signed victim capability envelope");
}
inline bool HasOffer(const std::vector<Packet>& packets){
    return std::any_of(packets.begin(),packets.end(),[](const auto& p){return p.at(6)==6;});
}
inline void Negotiation(const nr_enemy::Link& host,const nr_enemy::Link& guest){
    ml::Messages p1{true},p2{true},oldPeer{true};
    const auto initial=Advertise(p2,guest,17,true);
    Check(!HasOffer(initial)&&initial.size()==4,"guest advertises existing capabilities until the host offers local hits");
    const auto offers=Advertise(p1,host,21,true);
    Check(HasOffer(offers)&&offers.size()==5,"regular host advertises local runner damage with all four previous capabilities");
    for(const auto& packet:offers){
        auto broken=packet;broken.back()^=1;Accept(p2,guest,17,broken);
        if(packet.at(6)!=6)Accept(p2,guest,17,packet);
    }
    auto other=guest;++other.encounter;Accept(p2,other,17,offers.back());
    Accept(p2,host,17,offers.back());
    Check(!p2.SupportsLocalRunnerHits(17)&&!p1.SupportsLocalRunnerHits(21),"wrong room, role and signature cannot select local damage");
    Accept(p2,guest,17,offers.back());
    Check(p2.SupportsLocalRunnerHits(17)&&!p1.SupportsLocalRunnerHits(21),"guest can settle a physical hit before its first confirmation arrives");
    const auto reply=Advertise(p2,guest,17,true);
    Check(HasOffer(reply),"offer triggers immediate confirmation even after an earlier advertisement");
    auto later=guest;later.at+=2100;
    Check(HasOffer(Advertise(p2,later,17,true)),"lost confirmation is retried");
    for(const auto& packet:reply){Accept(p1,host,21,packet);Accept(p1,host,21,packet);}
    Check(p1.SupportsLocalRunnerHits(21),"host selects visual response after the guest confirms");
    const auto legacy=Advertise(oldPeer,guest,23,false);
    ml::Messages freshHost{true};
    for(const auto& packet:legacy)Accept(freshHost,host,28,packet);
    Check(!HasOffer(legacy)&&!freshHost.SupportsLocalRunnerHits(28),"legacy guest keeps host injury proposals");
    (void)Advertise(p2,later,18,true);
    Check(!p2.SupportsLocalRunnerHits(17)&&!p2.SupportsLocalRunnerHits(18),"encounter rollover clears both selections");
}
inline nr_enemy::View View(bool host){
    nr_enemy::View v{};
    v.key={6,4,3,Spawner,host?119133u:144197u,0};
    v.peerId=host?144197:119133;v.paired=v.alive=v.peerAlive=true;
    return v;
}
inline void Gameplay(const nr_enemy::Link& link,Id scope,const Packet& advertisement){
    en::scopeVersion=scope;
    Accept(ml::victimRoots,link,scope,advertisement);
    const auto view=View(link.host);
    auto route=[&](const nr_enemy::View& v,bool nativeContact,bool bound,bool duplicate){
        return en::RunnerPlayerContact(link,v,scope,link.at,nativeContact,[&]{return bound;},[&]{return duplicate;});
    };
    const auto stock=link.host?Route::Partner:Route::Physical;
    Check(route(view,true,true,false)==stock,"the actual target's own game receives its ordinary collision");
    Check(route(view,true,true,true)==(link.host?Route::Copied:stock),"suppress a repeated presentation only on the observer");
    Check(route(view,true,false,false)==Route::Legacy&&route(view,false,true,false)==Route::Legacy,"unbound victim, active grab and excluded event use their established paths");
    auto wrong=view;wrong.peerId=0;
    Check(route(wrong,true,true,false)==Route::Legacy,"unpaired actor cannot claim damage");
    wrong=view;++wrong.key.spawner;
    Check(route(wrong,true,true,false)==Route::Legacy,"other infected and human archetypes keep their own routing");
    wrong=view;wrong.peerAlive=false;
    Check(route(wrong,true,true,false)==Route::Legacy,"dead peer actor cannot claim a new contact");
    const auto unexpected=[]()->bool{throw std::runtime_error("unexpected bound or copied callback");};
    Check(en::RunnerPlayerContact(link,view,scope,link.at+nr_enemy::LinkFreshMs+1,true,unexpected,unexpected)==Route::Legacy,"stale link is rejected before game access");
    native_join::practiceProfile=true;
    Check(route(view,true,true,false)==Route::Legacy,"practice profile retains its contact transport");
    native_join::practiceProfile=false;
    nr_enemy::Hit hit{};hit.serial=7;hit.spawner=Spawner;hit.received=link.at-50;hit.amount=10;
    hit.attack.hostId=119133;hit.attack.guestId=144197;hit.attack.cause=nr_enemy::HitCause::Ordinary;
    const auto discard=[&](const nr_enemy::Hit& h){return en::LocalRunnerProposal(h,link,view,link.at);};
    Check(discard(hit)==!link.host,"consume a pending host injury only on the negotiated guest");
    if(!link.host){
        auto other=hit;++other.attack.hostId;Check(!discard(other),"a recycled enemy cannot cancel an injury");
        other=hit;++other.occurrence;Check(!discard(other),"a different wave occurrence cannot consume the proposal");
        other=hit;other.attack={};Check(!discard(other),"missing body identities retain legacy checks");
        other=hit;other.attack.cause=nr_enemy::HitCause::Other;Check(discard(other),"a residual ordinary collision for the same runner cannot debit twice");
        other.ranged=true;Check(!discard(other),"ranged hits retain their route");
        other=hit;other.grab=true;other.attack.cause=nr_enemy::HitCause::Grab;Check(!discard(other),"paired grab retains its route");
        other=hit;other.age=nr_enemy::HitLifeMs;Check(!discard(other),"expired proposals retain the expiry check");
    }
    // Stock collision is the test input. P1 can see a contact on its replica while
    // P2's dodge produces no physical hit callback, or P2 can take a real hit.
    for(const bool stockCollision:{false,true}){
        int hp=100,stockCalls=0;float eventAmount=10;
        if(stockCollision||link.host){
            const auto who=stock==Route::Partner?feedback::Owner::Partner:feedback::Owner::Physical;
            auto read=[&](float& value){value=eventAmount;return true;};
            auto write=[&](float value){eventAmount=value;return true;};
            const auto amount=feedback::EnterAmount(who,nullptr,read,write);
            ++stockCalls;
            if(who==feedback::Owner::Physical)hp-=static_cast<int>(eventAmount/2);
            else Check(eventAmount==1,"the observer's stock amount is bounded");
            feedback::ExitAmount(amount,write);
        }
        if(!link.host)for(unsigned retry=0;retry<2;++retry)Check(discard(hit),"retries do not cause another physical hit");
        Check(eventAmount==10&&hp==(link.host||!stockCollision?100:95)&&stockCalls==int(link.host||stockCollision),
              "stock receives its amount once or no physical callback when the dodge avoids contact");
    }
}
inline void Retention(const nr_enemy::Link& guest){
    feedback::Journal journal;
    feedback::Record r{};r.kind=feedback::Kind::Hit;r.owner=feedback::Owner::Physical;r.link=guest;
    r.attackerHost=119133;r.attackerGuest=144197;r.spawner=Spawner;r.amountKnown=true;r.began=401;r.finished=404;
    r.hit=8;r.original=r.presented=10;r.hpBefore=100;r.hpAfter=95;journal.Add(r);
    for(unsigned i=0;i<51;++i){r.hit=9+i;r.original=r.presented=.2f;r.hpBefore=r.hpAfter=95;journal.Add(r);}
    r.hit=72;r.hpAfter=94;journal.Add(r);
    const auto json=journal.Json();
    const auto start=json.find("\"runnerHitsTotal\":2,\"runnerHitHistory\":[");
    Check(start!=std::string::npos,"retain both large hits and sub-unit hits that actually changed HP");
    const auto rows=json.substr(start);
    Check(rows.find("\"hit\":8,")!=std::string::npos&&rows.find("\"hit\":72,")!=std::string::npos&&
          rows.find("\"hit\":9,")==std::string::npos&&rows.find("\"beginTick\":401,\"endTick\":404")!=std::string::npos,
          "small no-loss contacts cannot evict measured health responses");
}
inline void PendingProposal(){
    namespace ej=encounter_join;
    enemy_root_fixture::WaveGame observed;
    en::book.Configure(ej::Role::Join,true,ej::EnemyFollow::Off);
    en::book.Link(13,true);en::book.EnterStandaloneEncounter();
    en::book.Spawned(Spawner,55,144197,observed.now);
    ej::EnemyPage page{};page.sender=111;page.receiver=222;page.role=ej::Role::Host;
    page.seq=13;page.epoch=1;page.count=1;page.total=1;
    auto& npc=page.entries[0];npc.spawner=Spawner;npc.location=77;npc.id=119133;npc.flags=ej::EnemyAlive;npc.health=90;
    for(int i=0;i<12;++i){
        ++page.serial;observed.now+=ej::EnemyPollMs+1;
        en::book.Receive(page,observed.now);en::book.AfterStandaloneFrame(observed,ej::VmCallSite,1);
    }
    const auto view=en::book.TrialView(Spawner,0);
    Check(view.alive&&view.peerAlive&&view.paired&&view.key.id==144197&&view.peerId==119133,"stock and network enemy pages refer to the two recorded bodies");
    const Id version=++en::scopeVersion;
    nr_enemy::Link guest{111,222,13,1,observed.now,true,false,true},host=guest;host.host=true;
    ml::Messages offerer{true};
    nr_enemy::Hit hit{};hit.serial=77;hit.received=guest.at;hit.spawner=Spawner;hit.amount=10;
    hit.attack.hostId=view.peerId;hit.attack.guestId=view.key.id;hit.attack.cause=nr_enemy::HitCause::Ordinary;
    en::Game game{};const auto initial=en::runnerProposalsDiscarded.load(),applied=en::playerHitsApplied.load();
    Check(!en::ApplyPlayerHit(game,hit,guest,guest.at),"before negotiation an unowned runner uses the original eligibility rule");
    Accept(ml::victimRoots,guest,version,Advertise(offerer,host,1,true).back());
    for(unsigned i=0;i<2;++i)Check(en::ApplyPlayerHit(game,hit,guest,guest.at),"retire a delayed signed injury before acquiring a pose lease");
    ++hit.attack.guestId;
    Check(!en::ApplyPlayerHit(game,hit,guest,guest.at),"a different body cannot consume this injury");
    Check(en::runnerProposalsDiscarded.load()==initial+2&&en::playerHitsApplied.load()==applied&&!game.Faulted(),
          "no synthetic health write or native game access for repeated host proposals");
}
inline void Run(){
    const nr_enemy::Link host{111,222,6,4,91800,true,true,true},guest{111,222,6,4,12000,true,false,true};
    Negotiation(host,guest);
    ml::Messages p1{true},p2{true};
    const auto offer=Advertise(p1,host,1,true).back();
    Accept(p2,guest,1,offer);const auto confirmation=Advertise(p2,guest,1,true).back();
    Gameplay(guest,en::scopeVersion.load()+1,offer);
    Gameplay(host,en::scopeVersion.load()+1,confirmation);
    PendingProposal();
    Retention(guest);
}
}
