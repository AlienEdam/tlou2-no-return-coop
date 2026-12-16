#pragma once
#include "../src/coop_revive.hpp"
#include "../src/coop_death_scene.hpp"
#include "../src/paired_melee.hpp"
#include "../src/lib/join-run/flow.hpp"
#include "../src/lib/enemy/wire.hpp"
#include <memory>
#include <stdexcept>

namespace r249_revive_transport_tests {
namespace rv=standalone::coop_revive;
using rv::Id;
inline void Check(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}
struct Seat {
    rv::Channel channel;
    rv::Room room;
    rv::LocalBody physical;
    rv::LocalBody copy{711,613,13};
    rv::Buffer last{};
    float metres=1.5f;
    bool held{},gameplay=true,matched=true;
    Id offset{};
    explicit Seat(bool host):room{{91,182,7,3,0,true,host,true},host?21u:34u,{37,49}},
                             physical{host?53u:97u,host?69u:108u,3},offset(host?20000:450000){
        channel.SetCapable(true);
    }
    Id Time(Id at)const{return at+offset;}
    void Frame(Id at){
        const auto now=Time(at);auto actual=room;actual.link.at=now;
        if(!matched)actual.bodies={};
        channel.Set(actual,now,matched?physical:rv::LocalBody{},matched?copy:rv::LocalBody{});
        if(gameplay)channel.Tick(now,metres,held);
    }
    rv::View See(Id at){return channel.Inspect(Time(at));}
};
template<class Sign> struct Pair {
    explicit Pair(const Sign& s):sign(s){}
    const Sign& sign;
    Seat host{true},guest{false};
    Id at{};
    bool hg=true,gh=true;
    unsigned dropCommit{},dropReceipt{};
    bool Read(Seat& dst,rv::Bytes b){
        return dst.channel.Receive(b,dst.Time(at),[&](auto data,auto expected){
            const auto mac=sign(data);
            return std::equal(mac.begin(),mac.end(),expected.begin());
        });
    }
    rv::Buffer Signed(const rv::Packet& p)const{
        auto b=rv::Encode(p);
        const auto mac=sign(rv::Bytes(b).first(rv::Payload));std::copy(mac.begin(),mac.end(),b.begin()+rv::Payload);return b;
    }
    void Transfer(Seat& src,Seat& dst,bool deliver){
        src.channel.Send(src.Time(at),sign,[&](auto bytes){
            rv::Packet p;Check(rv::Decode(bytes,p),"every emitted revive heartbeat has canonical bounded fields");
            std::copy(bytes.begin(),bytes.end(),src.last.begin());
            if(!deliver)return false;
            if(p.vote==rv::Vote::Commit&&dropCommit){--dropCommit;return false;}
            if(p.vote==rv::Vote::Receipt&&dropReceipt){--dropReceipt;return false;}
            Read(dst,bytes);
            return true;
        });
    }
    void Step(unsigned elapsed){
        at+=elapsed;host.Frame(at);guest.Frame(at);
        Transfer(host,guest,hg);Transfer(guest,host,gh);
    }
    void Run(unsigned duration){
        for(unsigned t=0;t<duration;t+=25)Step(std::min(25u,duration-t));
    }
    void Ready(){
        Run(500);Check(host.See(at).armed&&guest.See(at).armed,"both signed feature-ready current-game peers arm");
    }
    void Knock(Seat& patient){
        auto v=patient.See(at);Check(v.armed,"patient eligible for first down");
        Check(patient.channel.Down(patient.Time(at),v.binding),"owned lethal opens one down episode");
        Check(!patient.channel.Down(patient.Time(at),v.binding),"reentrant down doesn't restart time or replace token");
    }
};
template<class Sign> void Rescue(const Sign& sign,bool hostVictim){
    Pair<Sign> p(sign);p.Ready();
    auto& v=hostVictim?p.host:p.guest;auto& h=hostVictim?p.guest:p.host;
    p.Knock(v);p.Run(350);
    const auto first=v.See(p.at);
    Check(first.localDown&&h.See(p.at).remoteDown&&!h.See(p.at).localDown,"both seats identify the patient");
    Check(!first.terminal&&!h.See(p.at).terminal,"one recoverable player does not fail either run");
    h.metres=v.metres=2.5f;h.held=true;p.Run(350);
    Check(!h.See(p.at).helping&&!v.See(p.at).beingHelped,"2.5 metres cannot start a rescue");
    h.metres=v.metres=2.1f;p.Run(600);h.metres=v.metres=2.98f;p.Run(600);
    Check(v.See(p.at).beingHelped&&v.See(p.at).progressMs>=850,"hold starts in 3-D start range and continues to three metres");
    h.held=false;p.Run(250);
    Check(!v.See(p.at).beingHelped&&!v.See(p.at).progressMs,"releasing mapped Interact loses all progress");
    h.metres=v.metres=1.75f;h.held=true;p.Run(650);
    h.channel.InterruptHelp(h.Time(p.at),h.See(p.at).binding);p.Run(500);
    Check(v.See(p.at).beingHelped&&v.See(p.at).progressMs<500,"rescuer damage restarts from zero on continuing valid input");
    h.held=false;p.Run(125);h.held=true;p.Run(700);
    v.metres=3.1f;p.Run(200);v.metres=1.7f;p.Run(350);
    Check(v.See(p.at).beingHelped&&v.See(p.at).progressMs<350,"patient validates keep range and accepts a fresh gesture on re-entry");
    h.held=false;p.Run(200);h.held=true;p.Run(4900);
    Check(v.See(p.at).beingHelped&&!v.See(p.at).restorePending,"a 4.9-second fresh hold is still incomplete");
    p.Run(650);
    auto result=v.See(p.at);
    Check(result.restorePending&&result.localDown&&!result.terminal&&result.progressMs==rv::HoldMs,
          "a complete hold requests exactly one health restore while native death stays gated");
    Check(!v.channel.ConfirmRestore(v.Time(p.at),result.localEpisode+1,result.binding),"wrong restore episode rejected");
    Check(!v.channel.ConfirmRestore(v.Time(p.at),result.localEpisode,result.binding+1),"wrong restore body rejected");
    unsigned writes{};
    Check(!v.channel.ApplyRestore(v.Time(p.at),result.localEpisode,result.binding,[&]{++writes;return false;})&&v.See(p.at).restorePending,
          "a failed native restore readback leaves the same owner pending");
    Check(v.channel.ApplyRestore(v.Time(p.at),result.localEpisode,result.binding,[&]{++writes;return true;}),"verified native forty-percent restore releases patient");
    Check(!v.channel.ApplyRestore(v.Time(p.at),result.localEpisode,result.binding,[&]{++writes;return true;})&&writes==2,
          "a successful health write is never repeated by another caller");
    Check(!v.channel.ConfirmRestore(v.Time(p.at),result.localEpisode,result.binding),"duplicate native restore refused");
    h.held=false;p.Run(300);
    Check(!h.See(p.at).remoteDown&&h.See(p.at).remoteRescuedEpisode==first.localEpisode&&
          v.See(p.at).localRescuedEpisode==first.localEpisode,"signed owner completion reaches the other PC");
    p.Knock(v);Check(v.See(p.at).bleedRemainingMs==15000,"second down has 15 seconds");
    p.Run(200);h.held=true;p.Run(5550);
    auto next=v.See(p.at);Check(next.restorePending&&next.localEpisode>first.localEpisode,"second rescue has a new occurrence");
    Check(v.channel.ConfirmRestore(v.Time(p.at),next.localEpisode,next.binding),"second restore committed");
    h.held=false;p.Run(300);p.Knock(v);
    Check(v.See(p.at).bleedRemainingMs==10000&&rv::BleedWindow(90)==10000,"later rescues keep the 10 second floor");
}
template<class Sign> void Terminal(const Sign& sign,bool hostVictim,bool coDown){
    Pair<Sign> p(sign);p.Ready();
    auto& v=hostVictim?p.host:p.guest;auto& h=hostVictim?p.guest:p.host;
    p.Knock(v);
    if(coDown)p.Knock(h);
    else{
        const auto down=v.See(p.at);
        Check(down.ProtectsFromHits(down.binding,true),"patient is protected through the rescue window");
        p.Run(rv::InitialBleedMs-1);
        Check(v.See(p.at).bleedRemainingMs==1&&!h.See(p.at).terminal,"single patient can survive until the last millisecond");
        p.Step(1);
        Check(!v.See(p.at).terminal,"full bleed-out asks host for a verdict");
    }
    p.dropCommit=2;p.dropReceipt=1;p.Run(1550);
    Check(p.host.See(p.at).terminal&&p.guest.See(p.at).terminal,"both games receive coordinated terminal decision despite lost commits/receipt");
    Check(!p.host.See(p.at).localDown&&!p.guest.See(p.at).localDown,"actual terminal outcome releases native death on both");
    for(const auto* seat:{&p.host,&p.guest}){
        const auto result=seat->channel.PublishedResult();
        Check(result&&result->view.terminal&&result->view.deathRoom.bodies==seat->room.bodies&&
              result->local==seat->physical&&result->partner==seat->copy,"signed verdict lost one of its native identities");
    }
    const auto old=p.host.last;p.host.room.link.run++;p.guest.room.link.run++;p.Run(600);
    Check(!p.host.channel.PublishedResult()&&!p.guest.channel.PublishedResult(),"published verdict outlived its run");
    Check(p.host.See(p.at).armed&&p.guest.See(p.at).armed&&!p.guest.See(p.at).terminal,"new board cannot inherit a wipe");
    Check(!p.Read(p.guest,old),"previous board's signed verdict cannot fail a new run");
}
template<class Sign> void ReceiptRebind(const Sign& sign){
    namespace death=standalone::coop_death;
    Pair<Sign> p(sign);p.Ready();p.Knock(p.host);
    for(unsigned i=0;i<rv::InitialBleedMs+4000&&!p.host.See(p.at).terminal;i+=25)p.Step(25);
    rv::Packet receipt{};
    const auto before=p.guest.See(p.at);
    const auto key=death::From(p.host.See(p.at));
    Check(key.Valid()&&key.VictimHost()&&!before.terminal&&!before.localEpisode&&
          rv::Decode(p.guest.last,receipt)&&receipt.vote==rv::Vote::Receipt,"missed guest receipt window");
    p.guest.matched=false;p.Step(25);
    p.guest.matched=true;++p.guest.room.bodies[1];p.Step(25);
    const auto after=p.guest.See(p.at);
    Check(after.terminal&&death::From(after)==key&&!after.localEpisode&&!after.localDown,"standing observer lost result on resume");
    const auto release=p.guest.channel.PublishedResult();
    Check(release&&!death::From(release->view).Valid()&&!release->partner,"old incarnation can release damage");
    for(auto* seat:{&p.host,&p.guest}){
        death::Channel presenter;
        const auto now=seat->Time(p.at);
        const auto result=seat->See(p.at);
        presenter.Begin(death::From(result),result.deathRoom.link.host,now);
        Check(presenter.Active()==(seat==&p.host?death::Mode::Owner:death::Mode::Observer),"wrong presenter");
        const bool owner=seat==&p.host;
        const auto post=now+(owner?death::OwnerNotifyMs:death::CommittedFallbackMs);
        const auto finish=post+(owner?death::WaitForOwnerMs:1);
        Check(death::NextResult(presenter.State(),post)==death::ResultStep::Notify,"missing result");
        presenter.Posted(key,post);presenter.Begin(key,result.deathRoom.link.host,post);
        Check(death::NextResult(presenter.State(),finish)==death::ResultStep::Finish&&presenter.Display(finish)&&
              death::NextResult(presenter.State(),finish)==death::ResultStep::Wait,"duplicate result");
        presenter.Retire();presenter.Begin(key,result.deathRoom.link.host,finish);
        Check(presenter.Active()==death::Mode::Idle,"result replayed");
    }
    ++p.guest.copy.generation;++p.guest.room.bodies[0];p.Step(25);
    Check(!death::From(p.guest.See(p.at)).Valid()&&!p.guest.See(p.at).localEpisode,"replacement inherited verdict");
    ++p.host.room.link.encounter;p.Step(25);
    Check(!p.host.See(p.at).terminal&&!death::From(p.host.See(p.at)).Valid(),"new card inherited agreement");
    std::puts("PASS r527 guest rebind after receipt preserves one result per seat without authorizing replacement damage");
}
template<class Sign> void TerminalAuthorityAtRest(const Sign& sign){
    Pair<Sign> p(sign);p.Ready();p.Knock(p.host);p.Run(300);
    // The guest controller/pose bridge becomes unavailable after a legitimate
    // owner down. The signed pair and recipient incarnation still exist.
    p.guest.channel.SetCapable(false);p.guest.metres=-1.f;p.Run(750);
    Check(!p.guest.See(p.at).armed&&!p.host.See(p.at).armed,"loss of gameplay capabilities disarms new downs");
    p.Run(p.host.See(p.at).bleedRemainingMs);
    Check(!p.host.See(p.at).bleedRemainingMs,"the owner bleeds out independently of the helper's controller");
    p.Run(1100);
    Check(p.host.See(p.at).terminal&&p.guest.See(p.at).terminal,
          "existing signed terminal consensus is delivered even when fresh gameplay can no longer arm");
}
template<class Sign> void LateHelp(const Sign& sign,bool cancel,bool failedRestore){
    Pair<Sign> p(sign);p.Ready();p.Knock(p.guest);p.Run(rv::InitialBleedMs-1050);
    p.host.held=true;p.Run(1800);
    Check(p.guest.See(p.at).bleedRemainingMs>800&&p.guest.See(p.at).beingHelped&&!p.guest.See(p.at).terminal,
          "valid help preserves the patient's remaining blood beyond the original deadline");
    if(cancel){
        p.host.held=false;p.Run(200);
        Check(p.guest.See(p.at).localDown&&!p.guest.See(p.at).terminal&&p.guest.See(p.at).bleedRemainingMs>500,
              "interrupted rescue resumes the remaining bleed window");
        p.Run(1500);
    }
    else{
        p.Run(3500);
        const auto v=p.guest.See(p.at);Check(v.restorePending,"late five-second rescue can finish");
        if(!failedRestore){
            Check(p.guest.channel.ConfirmRestore(p.guest.Time(p.at),v.localEpisode,v.binding),"late native restore accepted");
            p.Run(500);Check(!p.host.See(p.at).terminal&&!p.guest.See(p.at).terminal,"late revive keeps both runs alive");return;
        }
        p.Run(2800);
    }
    Check(p.host.See(p.at).terminal&&p.guest.See(p.at).terminal,"released late hold or failed native recovery reaches ordinary game-over");
}
template<class Sign> void CapabilityAndReplay(const Sign& sign){
    Pair<Sign> p(sign);p.gh=false;p.Run(1000);
    Check(!p.host.See(p.at).armed&&!p.guest.See(p.at).armed&&!p.host.channel.Down(p.host.Time(p.at)),
          "one-way or r248 peer never enables lethal interception");
    p.gh=true;p.guest.channel.SetCapable(false);p.Run(600);
    Check(!p.host.See(p.at).armed&&!p.guest.See(p.at).armed,"missing native protection on either seat disables bilateral down");
    p.guest.channel.SetCapable(true);p.Ready();
    const auto saved=p.host.last;rv::Packet current;Check(rv::Decode(saved,current),"host signed current heartbeat");
    auto bad=saved;bad[rv::Payload+6]^=0x10;Check(!p.Read(p.guest,bad),"bad HMAC rejected");
    Check(!p.Read(p.host,saved),"looped-back same role refused");
    auto wrong=current;wrong.bodies[0]++;Check(!p.Read(p.guest,p.Signed(wrong)),"wrong character incarnation refused even with a valid signature");
    wrong=current;wrong.run++;Check(!p.Read(p.guest,p.Signed(wrong)),"wrong board refused");
    wrong=current;wrong.encounter++;Check(!p.Read(p.guest,p.Signed(wrong)),"wrong encounter refused");
    wrong=current;wrong.heldMs=5001;Check(!p.Read(p.guest,p.Signed(wrong)),"out of range revive progress refused");
    wrong=current;wrong.hostBoot++;Check(!p.Read(p.guest,p.Signed(wrong)),"other host boot refused");
    Check(p.Read(p.guest,saved)&&p.Read(p.guest,saved),"duplicates are harmless");
    p.hg=false;p.gh=false;p.Run(1500);
    Check(p.Read(p.guest,saved)&&!p.guest.See(p.at).armed&&!p.guest.See(p.at).negotiated,
          "replaying a valid old datagram cannot renew bilateral capability or standing replica protection");
    p.hg=p.gh=true;p.Ready();p.Knock(p.host);p.Run(200);
    const auto oldScope=p.host.See(p.at).binding;
    p.host.matched=false;p.Run(300);
    Check(p.host.See(p.at).localDown&&!p.host.See(p.at).terminal,"short body observation gap retains the original down");
    p.host.matched=true;p.Run(350);Check(p.host.See(p.at).binding==oldScope&&p.guest.See(p.at).remoteDown,"same bodies resume");
    p.host.room.bodies[1]++;p.guest.room.bodies[1]++;p.Run(750);
    Check(p.host.See(p.at).localDown&&p.guest.See(p.at).remoteDown&&p.host.See(p.at).binding!=oldScope,
          "a changed helper body cannot silently stand up the same injured local owner");
    Check(!p.host.See(p.at).ProtectsFromHits(oldScope,true),"old VM callback cannot hurt the new binding");
    Check(!p.Read(p.guest,saved),"old body pair cannot survive rebinding");
    p.hg=p.gh=false;p.Run(4000);
    Check(p.host.See(p.at).localDown&&!p.host.See(p.at).terminal&&!p.guest.See(p.at).terminal,
          "partition retains a down during its recoverable bleed window");
    p.Run(rv::InitialBleedMs+500);
    Check(p.host.See(p.at).terminal&&!p.guest.See(p.at).terminal,"lost peer cannot strand a dying owner or fail the standing peer on a stale report");
}
template<class Sign> void StockExit(const Sign& sign){
    Pair<Sign> p(sign);p.Ready();p.Knock(p.guest);p.Run(325);
    p.host.held=true;p.Run(1100);
    Check(p.guest.See(p.at).beingHelped,"stock end test starts with an active recoverable down");
    auto& active=p.guest.channel;
    const auto pending=p.guest.See(p.at);
    const auto stale=p.host.last;
    active.CloseEncounter(99,3);
    Check(p.guest.See(p.at).binding==pending.binding&&p.guest.See(p.at).beingHelped,"unrelated stock objective ignored");
    active.CloseEncounter(7,3);
    const auto closed=p.guest.See(p.at);
    Check(!closed.binding&&!closed.localDown&&!closed.negotiated&&!closed.restorePending&&!closed.terminal,
          "stock outcome synchronously drops the down gate without requesting a native kill");
    Check(!active.Down(p.guest.Time(p.at),pending.binding)&&!closed.ProtectsFromHits(pending.binding,true)&&
          !active.ConfirmRestore(p.guest.Time(p.at),pending.localEpisode,pending.binding),"stale native callbacks cannot re-enter closed combat");
    active.CloseEncounter(7,3);active.CloseEncounter(4,1);active.Clear();
    p.guest.room.generation++;p.Run(375);
    p.guest.matched=false;p.Run(275);p.guest.matched=true;p.Run(1000);
    Check(!p.guest.See(p.at).binding&&!p.guest.See(p.at).terminal&&!p.Read(p.guest,stale),
          "repeated room, generation change, rebind, stale stock exit and partner packets cannot reopen the same card");
    p.host.channel.CloseEncounter(7,3);p.host.room.link.encounter++;p.guest.room.link.encounter++;
    p.Run(800);Check(p.guest.See(p.at).armed&&p.host.See(p.at).armed,"new signed encounter can arm after a genuine normal exit");
    Pair<Sign> cold(sign);
    cold.host.channel.CloseEncounter(7,3);cold.Run(500);
    Check(!cold.host.See(cold.at).binding&&!cold.host.See(cold.at).terminal,"cold stock result cannot be armed by late presence");
    cold.host.room.link.run++;cold.guest.room.link.run++;cold.Run(700);
    Check(cold.host.See(cold.at).armed&&cold.guest.See(cold.at).armed,"next board after a cold close arms normally");
}
template<class Sign> void StallAndGestures(const Sign& sign){
    Pair<Sign> p(sign);p.Ready();p.Knock(p.guest);p.Run(300);
    p.host.held=true;p.Run(1600);
    Check(p.guest.See(p.at).progressMs>1200,"uninterrupted help verified");
    p.hg=false;p.host.held=false;p.Run(75);p.host.held=true;p.Run(125);p.hg=true;p.Run(300);
    Check(p.guest.See(p.at).beingHelped&&p.guest.See(p.at).progressMs<500,"new rescue gesture discards progress even when release packet was lost");
    p.host.gameplay=false;p.Run(1000);
    Check(!p.guest.See(p.at).beingHelped&&!p.guest.See(p.at).progressMs,"a running network worker cannot keep an unsampled button pressed");
    p.host.gameplay=true;p.host.held=false;p.Run(350);p.host.held=true;p.Run(600);
    Check(p.guest.See(p.at).beingHelped,"new physical press resumes after game stall");
    const auto beforeGap=p.guest.See(p.at).rescueAttempt;
    p.guest.gameplay=false;p.Run(4000);p.guest.gameplay=true;p.Run(125);
    const auto afterGap=p.guest.See(p.at);
    Check(!afterGap.restorePending&&afterGap.progressMs<=125&&(!afterGap.beingHelped||afterGap.rescueAttempt!=beforeGap),
          "victim never completes a five-second rescue by integrating an unsampled frame gap");
}
template<class Sign> void NativeDisconnect(const Sign& sign,bool rescueAfterRejoin,bool replaceBody){
    Pair<Sign> p(sign);auto book=std::make_unique<encounter_join::EnemyBook>();
    book->Link(7,true);book->EnterStandaloneEncounter();
    Check(book->TrialEpoch()==1,"native standalone roster opens epoch one");
    p.host.room.link.encounter=p.guest.room.link.encounter=book->TrialEpoch();p.Ready();p.Knock(p.host);p.Run(250);
    const auto injured=p.host.See(p.at);
    native_join::Flow flow;
    Check(flow.AcceptHost(true,true,p.at),"native host setup");flow.Observe(native_join::Scene::Hub,true,true);
    Check(flow.ActorAllowed(),"native redux has both actors");
    p.hg=p.gh=false;book->Link(7,false);Check(book->TrialEpoch()==1,"peer heartbeat interruption retains native encounter epoch");
    p.host.room.link.connected=p.guest.room.link.connected=false;p.Run(5000);
    Check(flow.Tick(p.at,true).unpair&&!flow.ActorAllowed(),"native timeout clears actor permission and pairing");
    p.host.channel.Disconnect(p.host.Time(p.at));p.guest.channel.Disconnect(p.guest.Time(p.at));
    book->Link(0,false);Check(!book->TrialEpoch(),"fresh session clears native encounter epoch");
    nr_enemy::Channel stockWire;stockWire.Reset();
    stockWire.LinkState({992,0,0,book->TrialEpoch(),p.host.Time(p.at),false,true,true});
    p.host.room.link=stockWire.Context(p.host.Time(p.at));p.host.room.generation++;
    p.guest.room.link={0,994,0,0,p.guest.Time(p.at),false,false,true};p.guest.room.generation++;
    p.host.matched=p.guest.matched=false;p.Run(250);
    auto orphan=p.host.See(p.at);
    Check(orphan.detached&&orphan.binding==injured.binding&&orphan.localDown&&!orphan.armed&&orphan.run==7&&orphan.encounter==1&&
          !p.guest.See(p.at).localDown&&!p.guest.See(p.at).terminal,
          "real unpair/clear/new boots retain a physical owner only, in its exact original encounter");
    if(!rescueAfterRejoin){
        p.Run(rv::InitialBleedMs+500);orphan=p.host.See(p.at);
        Check(orphan.terminal&&orphan.detached&&orphan.binding==injured.binding&&!p.guest.See(p.at).terminal,
              "actual native unlink and zero epoch cannot strand an owner at the health floor");
        p.host.channel.CloseEncounter(orphan.run,orphan.encounter);
        Check(!p.host.See(p.at).terminal&&!p.host.See(p.at).binding,"local stock exit revokes detached handback under zero current wire epoch");
        return;
    }
    p.hg=p.gh=p.host.matched=p.guest.matched=true;
    p.host.room.link={992,994,7,1,0,true,true,true};p.guest.room.link={992,994,7,1,0,true,false,true};
    p.host.room.bodies=p.guest.room.bodies={85,90};
    if(replaceBody)++p.host.physical.generation;
    p.host.channel.SetCapable(true);p.guest.channel.SetCapable(true);p.Run(800);
    auto rejoined=p.host.See(p.at);
    Check(!rejoined.detached&&rejoined.binding!=injured.binding&&p.guest.See(p.at).armed,"renewed pairing must negotiate a new authority");
    if(replaceBody){
        Check(rejoined.armed&&!rejoined.localDown&&!p.guest.See(p.at).remoteDown,
              "a genuinely replaced local physical actor cannot inherit another actor's down");
        return;
    }
    Check(rejoined.localDown&&p.guest.See(p.at).remoteDown&&rejoined.localEpisode==injured.localEpisode&&
          rejoined.bleedRemainingMs<rv::InitialBleedMs-5000,"actual same patient retains its episode and original deadline across new signed presence");
    p.guest.held=true;p.Run(5750);auto restored=p.host.See(p.at);
    Check(restored.restorePending&&p.host.channel.ConfirmRestore(p.host.Time(p.at),restored.localEpisode,restored.binding),
          "freshly negotiated helper can rescue the still-identical physical patient");
}
template<class Sign> void NativeHitAfterHitch(const Sign& sign,bool hostVictim,bool bothVmStalled){
    Pair<Sign> p(sign);
    // Use the production standing coordinator's 80-ms cadence while each
    // network worker continues to exchange authenticated packets between scans.
    for(unsigned n=0;n<48;++n){
        p.host.gameplay=p.guest.gameplay=n%4==3;p.Step(20);
    }
    auto& patient=hostVictim?p.host:p.guest;
    auto& observer=hostVictim?p.guest:p.host;
    const auto before=patient.See(p.at);Check(before.armed&&observer.See(p.at).armed,"standing pair armed before native hitch");
    patient.gameplay=false;observer.gameplay=!bothVmStalled;
    p.Run(80);p.Run(422);
    const auto now=patient.Time(p.at);
    Check(patient.See(p.at).armed&&patient.channel.Down(now,before.binding),
          hostVictim?"host native lethal at 502 ms must enter recoverable down":"guest native lethal at 502 ms must enter recoverable down");
    p.host.gameplay=p.guest.gameplay=true;p.Run(300);
    Check(patient.See(p.at).localDown&&observer.See(p.at).remoteDown&&!observer.See(p.at).terminal,
          "the same signed owner down reaches the observer after the native hitch");
}
template<class Sign> void StaleHitAfterHitch(const Sign& sign,bool hostVictim){
    Pair<Sign> p(sign);p.Ready();
    auto& patient=hostVictim?p.host:p.guest;
    const auto binding=patient.See(p.at).binding;
    patient.gameplay=false;p.Run(700);
    Check(!patient.See(p.at).armed&&!patient.channel.Down(patient.Time(p.at),binding),"too-old gameplay sample must still fail a direct native lethal");
    patient.gameplay=true;p.Run(350);
    patient.gameplay=false;p.Run(502);
    patient.channel.SetCapable(false);
    Check(!patient.channel.Down(patient.Time(p.at),binding),"actual loss of the native hook cannot use hitch tolerance");
    patient.channel.SetCapable(true);patient.matched=false;p.Step(1);
    Check(!patient.channel.Down(patient.Time(p.at),binding),"missing or changed signed bodies cannot use hitch tolerance");
    patient.matched=patient.gameplay=true;p.Run(500);
    Check(!patient.channel.Down(patient.Time(p.at),binding+1),"different physical owner cannot use hitch tolerance");
}
template<class Sign> void InterruptedHoldAfterHitch(const Sign& sign,bool hostHelper){
    Pair<Sign> p(sign);p.Ready();
    auto& helper=hostHelper?p.host:p.guest;auto& patient=hostHelper?p.guest:p.host;
    p.Knock(patient);p.Run(250);helper.held=true;p.Run(1500);
    Check(patient.See(p.at).beingHelped&&patient.See(p.at).progressMs>1000,"help in progress before measured gameplay hitch");
    const auto interrupted=patient.See(p.at).rescueAttempt;
    helper.gameplay=false;p.Run(422);
    helper.gameplay=true;p.Run(250);
    const auto fresh=patient.See(p.at);
    Check(fresh.beingHelped&&fresh.rescueAttempt!=interrupted&&fresh.progressMs<=250&&!fresh.restorePending,
          "422-ms helper input gap loses accumulated progress before a newly sampled hold can retry");
}
template<class Sign> void PausedBleed(const Sign& sign,bool hostVictim){
    Pair<Sign> p(sign);p.Ready();
    auto& patient=hostVictim?p.host:p.guest;auto& helper=hostVictim?p.guest:p.host;
    p.Knock(patient);p.Run(rv::InitialBleedMs-1600);helper.held=true;p.Run(375);
    const auto during=patient.See(p.at);
    Check(during.beingHelped&&during.bleedRemainingMs>1300,"live rescue starts with the actual remaining window");
    p.Run(2100);auto held=patient.See(p.at);
    Check(held.bleedRemainingMs==during.bleedRemainingMs&&held.progressMs>=during.progressMs+2000,
          "a 2.1-second authenticated rescue advances hold progress and preserves the exact same bleed milliseconds");
    helper.held=false;p.Run(150);
    const auto stopped=patient.See(p.at);
    Check(!stopped.beingHelped&&stopped.bleedRemainingMs>1050&&!stopped.terminal,
          "release beyond the original deadline leaves a recoverable patient");
    p.Run(500);
    Check(patient.See(p.at).bleedRemainingMs+500==stopped.bleedRemainingMs,"unassisted bleed resumes at exactly one millisecond per millisecond");
    helper.held=true;p.Run(5450);held=patient.See(p.at);
    Check(held.restorePending&&patient.channel.ConfirmRestore(patient.Time(p.at),held.localEpisode,held.binding),
          "a new nearby five-second hold can finish inside the remaining window");
    p.Run(200);Check(!patient.See(p.at).terminal&&!helper.See(p.at).remoteDown,"late cancel and retry keeps both runs alive");
}
template<class Sign> void BleedNeedsFreshProof(const Sign& sign,bool hostVictim){
    Pair<Sign> p(sign);p.Ready();
    auto& patient=hostVictim?p.host:p.guest;auto& helper=hostVictim?p.guest:p.host;
    p.Knock(patient);p.Run(250);helper.held=true;p.Run(1000);
    // The network worker receives after this fixture's VM pass. Consume the
    // last genuine sample before measuring the interval with duplicates only.
    const auto before=patient.channel.Tick(patient.Time(p.at),patient.metres,false);
    Check(before.beingHelped,"certified rescue before UDP outage");
    const auto replay=helper.last;
    (hostVictim?p.gh:p.hg)=false;
    for(unsigned i=0;i<10;++i){p.Step(25);Check(p.Read(patient,replay),"old authenticated rescue packet is a harmless duplicate");}
    const auto gap=patient.See(p.at);
    Check(gap.bleedRemainingMs+250==before.bleedRemainingMs,"duplicate UDP packets and missing fresh samples never pause bleed");
    (hostVictim?p.gh:p.hg)=true;p.Run(250);
    const auto resumed=patient.See(p.at);
    Check(resumed.bleedRemainingMs<=gap.bleedRemainingMs,"new packets cannot credit the UDP outage retroactively");
    helper.gameplay=false;p.Run(650);
    const auto stalled=patient.See(p.at);
    Check(!stalled.beingHelped&&stalled.bleedRemainingMs+525<=resumed.bleedRemainingMs,
          "retransmitted help from a stalled helper's network worker cannot pause a patient's clock");
    helper.gameplay=true;helper.held=false;p.Run(200);helper.held=true;p.Run(750);
    const auto wound=patient.See(p.at);
    Check(wound.beingHelped&&wound.ProtectsFromHits(wound.binding,true),"a patient remains protected during a confirmed rescue");
    patient.channel.Disconnect(patient.Time(p.at));patient.matched=false;
    const auto detached=patient.See(p.at);p.Run(550);
    Check(patient.See(p.at).bleedRemainingMs+550==detached.bleedRemainingMs,"detached owner loses exactly elapsed wall time");
    const auto last=patient.See(p.at);
    Check(last.ProtectsFromHits(detached.binding,true)&&!last.ProtectsFromHits(detached.binding,false),"a detached patient retains only its original owner protection");
    p.Run(last.bleedRemainingMs);
    Check(!patient.See(p.at).bleedRemainingMs,"old assistance cannot outlast the actual deadline");
}
template<class Sign> void BleedRangeAndSamples(const Sign& sign,bool hostVictim){
    Pair<Sign> p(sign);p.Ready();
    auto& patient=hostVictim?p.host:p.guest;auto& helper=hostVictim?p.guest:p.host;
    p.Knock(patient);p.Run(325);patient.metres=2.6f;helper.held=true;
    const auto distant=patient.See(p.at).bleedRemainingMs;p.Run(825);
    Check(!patient.See(p.at).beingHelped&&patient.See(p.at).bleedRemainingMs+825==distant,
          "a helper who sees the victim nearby cannot backdate time while the victim saw an out-of-range start");
    const auto entry=patient.See(p.at).bleedRemainingMs;patient.metres=1.5f;p.Step(25);
    Check(patient.See(p.at).beingHelped&&patient.See(p.at).bleedRemainingMs+25==entry,
          "the first verified in-range frame earns no time retroactively");
    p.Run(675);const auto leaving=patient.channel.Tick(patient.Time(p.at),patient.metres,false).bleedRemainingMs;
    patient.metres=3.1f;p.Run(275);
    Check(!patient.See(p.at).beingHelped&&patient.See(p.at).bleedRemainingMs+275==leaving,
          "out-of-range and cancel frames on the owner's side earn no pause");
    helper.held=false;patient.metres=1.5f;p.Run(150);
    const auto tapping=patient.See(p.at).bleedRemainingMs;
    for(unsigned i=0;i<8;++i){helper.held=true;p.Step(25);helper.held=false;p.Step(25);}
    Check(patient.See(p.at).bleedRemainingMs+400==tapping,"repeated presses cannot combine time from separate rescue gestures");
    helper.held=true;p.Run(750);
    const auto paused=patient.channel.Tick(patient.Time(p.at),patient.metres,false);Check(paused.beingHelped,"fresh continuous hold after taps");
    patient.gameplay=false;p.Run(650);
    const auto stalled=patient.See(p.at);
    Check(!stalled.beingHelped&&stalled.bleedRemainingMs+650==paused.bleedRemainingMs,
          "incoming fresh helper packets cannot pause bleed while the patient's VM stops sampling distance");
    patient.gameplay=true;p.Run(150);
    Check(patient.See(p.at).bleedRemainingMs<=stalled.bleedRemainingMs,"next patient frame cannot refund its stall");
}
template<class Sign> void FullBleedWhilePartnerStands(const Sign& sign,bool hostVictim){
    Pair<Sign> p(sign);p.Ready();
    auto& patient=hostVictim?p.host:p.guest;auto& survivor=hostVictim?p.guest:p.host;
    p.Knock(patient);p.Run(rv::InitialBleedMs-1);
    const auto last=patient.See(p.at),standing=survivor.See(p.at);
    Check(last.localDown&&last.bleedRemainingMs==1&&!last.terminal&&standing.remoteDown&&standing.armed&&
          !standing.localDown&&!standing.helping&&!standing.terminal,
          "at exactly 19,999 ms one player can still rescue the other and both games remain live");
    p.Step(1);
    const auto elapsed=patient.See(p.at);
    Check(!elapsed.bleedRemainingMs&&elapsed.localDown&&!elapsed.restorePending&&!elapsed.terminal&&!survivor.See(p.at).localDown,
          "the full 20-second natural bleed-out requests a host verdict while the partner remains standing");
    p.Run(1000);
    Check(patient.See(p.at).terminal&&survivor.See(p.at).terminal&&!survivor.See(p.at).localEpisode,
          "a fully bled-out owner ends both connected games even though the healthy partner was never hit");
}
template<class Sign> void SeparateMeleeAndRevive(const Sign& sign){
    namespace melee=standalone::paired_melee;
    Pair<Sign> p(sign);p.Ready();
    melee::Sample pose{};
    pose.scope=melee::From(p.host.room.link);pose.pair={921,987,111,0x99d38b85ddd14d84ULL,0,false};
    pose.serial=1;pose.count=1;pose.joints[0]={23,{0.f,0.f,0.f,1.f}};
    const auto victim=melee::Encode(pose,sign);
    Check(melee::Marker(victim)&&!rv::Marker(victim),"an authenticated paired victim pose must reach the inherited melee route");
    for(auto* seat:{&p.host,&p.guest})
        Check(rv::Marker(seat->last)&&!melee::Marker(seat->last),"the native revive heartbeat must have an exclusive marker in both directions");
}
template<class Sign> void Run(const Sign& sign){
    static_assert(rv::WireSize<256&&rv::BleedWindow(0)==20000&&rv::BleedWindow(1)==15000&&rv::BleedWindow(2)==10000);
    Rescue(sign,true);Rescue(sign,false);
    std::puts("PASS r393 both patients use 20/15/10-second down windows");
    Terminal(sign,true,false);Terminal(sign,false,false);Terminal(sign,true,true);TerminalAuthorityAtRest(sign);ReceiptRebind(sign);
    LateHelp(sign,false,false);LateHelp(sign,true,false);LateHelp(sign,false,true);
    CapabilityAndReplay(sign);StockExit(sign);StallAndGestures(sign);
    NativeDisconnect(sign,false,false);NativeDisconnect(sign,true,false);NativeDisconnect(sign,true,true);
    for(bool host:{true,false}){
        NativeHitAfterHitch(sign,host,false);NativeHitAfterHitch(sign,host,true);
        StaleHitAfterHitch(sign,host);InterruptedHoldAfterHitch(sign,host);
        PausedBleed(sign,host);BleedNeedsFreshProof(sign,host);BleedRangeAndSamples(sign,host);
        FullBleedWhilePartnerStands(sign,host);
    }
    SeparateMeleeAndRevive(sign);
    std::puts("PASS r249 both patients pause bleed-out during a verified rescue and resume after interruption");
    std::puts("PASS r249 either player's full 20-second bleed-out ends both runs with the other player standing");
}
}
