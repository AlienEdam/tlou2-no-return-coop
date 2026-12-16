// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/coop_death_scene.hpp"
#include <cstdio>
#include <stdexcept>
namespace r256_death_tests {
using namespace standalone::coop_death;
inline void Check(bool test,const char* why){if(!test)throw std::runtime_error(why);}
inline void Run(){
    auto sign=[](Bytes b){
        std::array<std::uint8_t,32> tag{};
        for(std::size_t i=0;i<b.size();++i)tag[i%32]=std::uint8_t(tag[i%32]*17+b[i]);
        return tag;
    };
    auto verified=[&](Bytes b,Bytes tag){const auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin());};
    for(auto cause:{Cause::HostOut,Cause::GuestOut,Cause::BothDown}){
        const Key k{1,2,3,4,{5,6},{7,8},cause};
        Channel owner,observer;
        owner.Begin(k,k.VictimHost(),100);observer.Begin(k,!k.VictimHost(),100);
        Check(owner.Active()==Mode::Owner&&observer.Active()==Mode::Observer,"both selected same terminal victim");
        Check(observer.ProtectObserver(100)&&!owner.ProtectObserver(101),"only survivor protected");
        const Shot shot{{{2,3,4},{0,0,0,1}},68};
        owner.Render(shot,107,true);Check(!owner.State().frame.camera,"ordinary pre-death camera excluded");
        owner.OwnerReady();owner.Render(shot,110,false);Check(!owner.State().frame.camera,"secondary cannot source shot");
        owner.Render(shot,111,true);
        Frame values;values.body=true;values.attacker=true;values.victim.pose.position={4,5,6};values.victim.clip=33;
        values.victim.phase=.25f;values.victim.seconds=2.f;values.infected.pose.position={7,8,9};
        values.infected.clip=44;values.infected.phase=.7f;values.infected.seconds=2;values.spawner=7;values.hostEnemy=27;values.guestEnemy=47;values.occurrence=1;
        owner.ObserveBodies(k,values,112);
        Buffer wire{};auto sent=[&](Bytes b){std::copy(b.begin(),b.end(),wire.begin());};
        owner.Send(114,sign,sent);Check(observer.Receive(wire,120,verified),"accepted signed death draw");
        Channel held;held.Begin(k,!k.VictimHost(),100,true);
        Check(held.Receive(wire,120,verified)&&held.State().frame.body,"signed frame not ready");
        unsigned attempts{},retries{},timeouts{},plays{};
        auto trace=[&](bool expired){if(expired)++timeouts;else ++retries;};
        auto present=[&](Id now,bool succeeds){
            auto state=held.State();
            if(!held.Ready(state,now,[&]{++attempts;return succeeds;},trace))return;
            if(state.frame.body)++plays;
        };
        present(120,false);
        Check(!plays&&!held.Render({},120,true)&&!held.Display(120)&&NextResult(held.State(),120)==ResultStep::Wait,
            "refused release exposed ready playback");
        held.Begin(k,!k.VictimHost(),121,true);
        present(135,true);present(150,false);
        Check(plays==2&&attempts==2&&retries==1&&!timeouts&&held.Render({},150,true),"release not verified before playback");
        Channel timeout;timeout.Begin(k,!k.VictimHost(),100,true);
        Check(timeout.Receive(wire,120,verified),"timeout lost incoming frame");
        auto refuse=[](){return false;};
        Check(!timeout.Ready(timeout.State(),100+ReleaseLimitMs-1,refuse,trace)&&
               timeout.Ready(timeout.State(),100+ReleaseLimitMs,refuse,trace)&&timeouts==1&&
               timeout.Render({},100+ReleaseLimitMs,true)&&!timeout.State().awaitingRelease,"unbounded death wait");
        Channel physical;physical.Begin(k,k.VictimHost(),100,true);
        Check(physical.Ready(physical.State(),110,refuse,trace)==(cause!=Cause::BothDown),"wrong victim delayed");
        const auto s=observer.State();Check(s.frame.attacker&&s.frame.victim.clip==33&&s.frame.infected.phase==.7f&&s.frame.shot.fov==68,"body pair and lens transported");
        Check(observer.Render({},122,true)->camera.position==shot.camera.position,"rendered same death camera");
        Check(observer.Receive(wire,125,verified)&&observer.State().received==120,"duplicates did not renew camera");
        auto changed=wire;changed[14]^=1;Check(!observer.Receive(changed,130,verified),"wrong signature rejected");
        Check(!observer.Display(200),"observer cannot finish before victim");
        Channel wrong;auto other=k;other.bodies[1]=117;wrong.Begin(other,!k.VictimHost(),100);
        Check(!wrong.Receive(wire,130,verified),"old life refused");
        Check(!observer.Render({},120+LeaseMs+1,true),"lost camera releases its render lease");
        Check(owner.Display(950),"owner stock fade completed");
        owner.Send(951,sign,sent);Check(observer.Receive(wire,959,verified)&&observer.State().peerDone,"late completion retained");
        observer.Posted(k,959);Check(observer.Display(960)&&!observer.ProtectObserver(961),"observer ends stock flow and releases health");
        observer.Send(961,sign,sent);Check(owner.Receive(wire,970,verified),"owner receives displayed acknowledgement");
        owner.Send(2600,sign,sent);owner.Begin(k,k.VictimHost(),2610);Check(owner.Active()==Mode::Idle,"finished episode cannot restart");
        Channel missing;missing.Begin(k,!k.VictimHost(),100);
        Check(!missing.Display(101)&&!missing.Display(100+WaitForOwnerMs)
              &&NextResult(missing.State(),100+WaitForOwnerMs)==ResultStep::Wait,"silent victim cannot advance observer results");
        Channel floor;floor.Begin(k,k.VictimHost(),100);
        Check(NextResult(floor.State(),1599)==ResultStep::Wait&&NextResult(floor.State(),1600)==ResultStep::Notify,
              "stock victim gets the first opportunity to report death");
        floor.Posted(k,1600);floor.Posted(k,3100);
        Check(NextResult(floor.State(),8099)==ResultStep::Wait&&NextResult(floor.State(),8100)==ResultStep::Finish,
              "one committed victim notification starts the stock results deadline");
        Check(floor.Display(8100),"committed victim reached stock results");
        floor.Send(8101,sign,sent);
        Check(missing.Receive(wire,8110,verified)&&NextResult(missing.State(),8110)==ResultStep::Notify,
              "signed completion starts the observing seat even without a camera sample");
        missing.Posted(k,8110);
        Check(NextResult(missing.State(),8111)==ResultStep::Finish&&missing.Display(8111),"both seats finish one verdict");
        Channel loss;loss.Begin(k,!k.VictimHost(),100);
        Check(!loss.Display(100+CommittedFallbackMs)&&
              NextResult(loss.State(),100+CommittedFallbackMs-1)==ResultStep::Wait&&
              NextResult(loss.State(),100+CommittedFallbackMs)==ResultStep::Notify,
              "lost presentation uses only the already committed verdict after the owner's window");
        loss.Posted(k,100+CommittedFallbackMs);
        Check(loss.Display(101+CommittedFallbackMs),"lost presentation cannot strand a committed pair");
        Check(!missing.Render({},201,true),"missing camera never changes render view");
        auto malformed=Encode(Message{k,Kind::Sample,1,0,values});malformed[74]|=0x80;
        Message ignored;Check(!Decode(malformed,ignored),"invalid frame flags refused");
    }
    std::puts("PASS r416 committed wipe reaches both result flows when the victim stays at one HP");
    std::puts("PASS r530 signed victim frame waits for verified release or bounded timeout without delaying a physical-only death");
    Channel idle;Key empty{};idle.Begin(empty,true,100);Check(idle.Active()==Mode::Idle,"recoverable down has no shared death");
    std::puts("PASS r256 authenticated terminal victim camera, lens and paired death motion on both roles with bounded stock results");
}
}
