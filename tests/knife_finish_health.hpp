#pragma once

namespace knife_finish_health_tests {
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace melee=standalone::r97_melee;
namespace order=standalone::infected_finisher_order;
using r35_bullet_tests::scope;
using r31_bullet_tests::Image;
using Wire=std::vector<std::uint8_t>;

inline bool Advertised(bool modern){
    melee::Messages guest(melee::Stream::PlayerDodges),host(melee::Stream::PlayerDodges);
    nr_enemy::Link local{scope.hostBoot,scope.guestBoot,scope.run,scope.encounter,4000,true,false,true};
    auto peer=local;peer.host=true;
    const join_flow::Bytes32 key{128,63};
    const auto sign=[&](join_flow::Span bytes){return join_flow::Sha(key,{bytes});};
    const auto verify=[&](join_flow::Span bytes,join_flow::Span mac){
        const auto wanted=sign(bytes);return mac.size()==wanted.size()&&std::equal(mac.begin(),mac.end(),wanted.begin());
    };
    const auto receive=[&](auto bytes){return guest.Receive(bytes,local,12,4000,verify);};
    if(modern)host.Send<melee::PlayerCatalogue::IncludeKnifeFinishHealth>(peer,12,4000,sign,receive,true);
    else host.Send<melee::PlayerCatalogue::IncludeWindupFrames>(peer,12,4000,sign,receive,true);
    Check(guest.SupportsWindupFrames(12)&&!guest.SupportsKnifeFinishHealth(13),"compatibility is scoped to this encounter");
    return guest.SupportsKnifeFinishHealth(12);
}

enum class SourceCase {Normal,Legacy,Ordinary,OtherWeapon,OtherActor,Survived,Dry,Responded,Nested};
struct Source {
    r35_bullet_tests::Fixture actors{true};
    SourceCase variant{};
    int after{};
    bool inside{},capable{};
    static inline thread_local Source* current{};
    static void __fastcall Response(void*,void*,void*,std::uintptr_t,std::uintptr_t){}
    static std::uint8_t __fastcall Stock(void* event,void* target){
        auto& s=*current;
        if(s.variant==SourceCase::Dry)return 73;
        const auto p=reinterpret_cast<std::uintptr_t>(event),v=reinterpret_cast<std::uintptr_t>(target);
        constexpr unsigned at=4000;
        if(s.variant==SourceCase::Nested&&!s.inside){
            s.inside=true;
            return gc::RunContact(s.actors.copies,s.actors.channel,scope,s.actors.player.handle,Image,p,v,at,Stock,false,{},nullptr,true,s.capable);
        }
        if(s.variant==SourceCase::Responded)
            Check(gc::MeasuredResponse(s.actors.copies,s.actors.channel,scope,s.actors.player.handle,Image,v,p,
                  h::Cause::MeasuredMelee,at,Response,nullptr,0,0,0),"a separate NPC response keeps the measured route");
        Check(!gc::CaptureSet(scope,s.actors.player.handle,s.actors.Hp(0),s.after,at),"retail writes the guest HP");
        native::Write(s.actors.Hp(0)+0x40,s.after);
        return 73;
    }
    Wire Hit(SourceCase test,int before){
        variant=test;capable=Advertised(test!=SourceCase::Legacy);
        Check(capable==(test!=SourceCase::Legacy),"authenticated host advertises its health receipt");
        after=test==SourceCase::Survived?before-4:0;
        const auto body=actors.actors[0].Address();
        native::Write(body,Image+(test==SourceCase::OtherActor?0x2b9c020:standalone::r20_off_guard::InfectedTable));
        native::Write(actors.Hp(0)+0x40,before);
        actors.channel.Link(scope,false,4000);
        gc::WeaponAttack data{};
        data.Put(0,Image+gc::HitEvent2);data.Put(8,actors.player.handle);data.Put(0x18,1u);
        data.Put(0x20,test==SourceCase::OtherWeapon?r34_weapon_tests::Bat:h::SwitchbladeWeapon);
        data.Put(0x40,test==SourceCase::Ordinary?12.f:h::SwitchbladeFinishAmount);
        current=this;
        const auto result=gc::RunContact(actors.copies,actors.channel,scope,actors.player.handle,Image,
                       reinterpret_cast<std::uintptr_t>(data.data.data()),body,4000,Stock,false,{},nullptr,true,capable);
        current=nullptr;
        Check(result==73,"physical knife keeps the native dispatch result");
        Wire wire;unsigned count{};
        actors.channel.Flush(4000,[&](h::Bytes bytes){wire.assign(bytes.begin(),bytes.end());++count;});
        if(test==SourceCase::Dry){Check(!count,"unmeasured knife never publishes a hit");return {};}
        const bool raw=test==SourceCase::Normal||test==SourceCase::Nested;
        ej::Digest secret{};secret[5]=65;const auto key=ej::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
        h::Event e{};h::Kind kind{};unsigned age{};
        Check(count==1&&h::Decode(key,wire,kind,e,age)&&kind==h::Kind::Request&&e.target==r35_bullet_tests::Target(0)&&
              e.health==h::HealthChange{float(before),float(after)}&&e.cause==(raw?h::Cause::SwitchbladeFinishHealth:h::Cause::MeasuredMelee)&&
              e.amount==(raw?15000.f:float(before-after)),"one authentic request carries the right raw or measured health");
        return wire;
    }
};

struct Host {
    h::HostResolver resolver;order::Order order;
    h::Observation obs{h::Health::Alive,{19,22,71,72},0,34.f};
    nr_enemy::View row{};gc::Actor actor{};
    bool localPair=true;unsigned writes{},nativeDeaths{},admissions{};
    std::optional<h::Result> AdmitFinisher(const h::Event&,h::Progress&){++admissions;return {};}
    h::Time now=4199;
    h::Observation Inspect(const h::Event&,const h::Progress&){return obs;}
    bool Confirm(const h::Event&,const h::Observation&){return false;}
    bool Issue(const h::Event& e,const h::Observation&,unsigned amount){
        if(!order.AllowsHealthWrite(12,now,row,actor,e,obs.health,[&]{return !localPair;}))return false;
        obs.health=(std::max)(0.f,obs.health-amount);++obs.ownDebits;++writes;return true;
    }
    auto Death(){
        return ej::SettlePeerDeath({},[&](){return ej::DeathReading{localPair?ej::MeleeAtDeath::LocalPair:ej::MeleeAtDeath::Free};},
            [](const ej::DeathAction&){return false;},[&](){++nativeDeaths;return true;},
            [](bool,auto...){return true;});
    }
};

inline void Receive(const Wire& wire,int before){
    ej::Digest secret{};secret[5]=65;const auto key=ej::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
    h::Channel host;host.Pair(secret);host.Link(scope,true,4199);
    Host scene;
    auto altered=wire;altered.back()^=1;host.Receive(altered,4199);
    auto settle=[&](const h::Event& e,h::Progress& p){return scene.resolver.Step(e,p,scene);};
    host.Drain(4199,settle);Check(scene.writes==0,"bad tag cannot alter health");
    host.Receive(wire,4199);host.Receive(wire,4199);host.Drain(4199,settle);
    h::Event e{};h::Kind kind{};unsigned age{};
    host.Flush(4199,[&](h::Bytes b){Check(h::Decode(key,b,kind,e,age),"decoded host receipt");});
    Check(kind==h::Kind::Applied&&e.health.before==before&&scene.writes==1&&scene.obs.health==0&&scene.localPair,
          "host accepts a single health-only hit during its own paired action");
    const auto status=host.ReceiptsJson(h::Cause::MeasuredMelee);
    Check(status.find("\"knifeFinisherHealth\":true")!=std::string::npos&&status.find("\"hostBeforeHp\":34")!=std::string::npos&&
          status.find("\"hostAfterHp\":0")!=std::string::npos,"receiver records actual local health");
    Check(scene.Death().held&&!scene.nativeDeaths,"separate native death remains held");
    host.Link(scope,true,4452);host.Receive(wire,4452);host.Drain(4452,settle);
    Check(scene.writes==1&&scene.Death().held&&!scene.nativeDeaths,"retransmission and the health receipt do not release the fight");
    scene.now+=2672;scene.localPair=false;
    Check(scene.Death().issued&&scene.nativeDeaths==1,"positive death releases after the physical move");

    // An old report can observe a matching completed guest death in its second window.
    // It may not start a new debit even if the actor still has health.
    h::Channel delayed;delayed.Pair(secret);delayed.Link(scope,true,10000);
    auto late=h::Encode<h::HealthDatagram>(key,h::Kind::Request,e,3100);
    delayed.Receive(late,10000);
    Host after;
    auto settleLate=[&](const h::Event& event,h::Progress& p){return after.resolver.Step(event,p,after);};
    delayed.Drain(10000,settleLate);Check(!delayed.applied&&!after.writes,"late packet cannot debit a live runner");
    after.obs.state=h::Health::GuestReportedZero;after.obs.health=0.f;
    delayed.Link(scope,true,10060);delayed.Drain(10060,settleLate);
    Check(!delayed.applied&&!after.writes,"unattributed zero health cannot settle a late knife");
    after.obs.state=h::Health::MirroredGuestKill;
    delayed.Link(scope,true,10120);delayed.Drain(10120,settleLate);
    Check(!delayed.applied&&!after.writes,"missing death provenance still waits");
    after.obs.mirroredGuestShot=0;
    delayed.Link(scope,true,10180);delayed.Drain(10180,settleLate);
    Check(delayed.applied==1&&!after.writes&&!after.admissions,"same mapped guest death settles without another write");
    Host unrelated;h::Progress readback;readback.knifeReadbackOnly=true;unrelated.obs.state=h::Health::Killed;
    Check(unrelated.resolver.Step(e,readback,unrelated)==h::Result::Refused&&!unrelated.writes,"another death cannot confirm the hit");
    unrelated.obs.state=h::Health::MirroredGuestKill;unrelated.obs.mirroredGuestShot=77;
    Check(unrelated.resolver.Step(e,readback,unrelated)==h::Result::Refused&&!unrelated.writes,"a guest gunshot's death cannot confirm the knife");
    Host highHp;highHp.obs.health=16000.f;h::Progress high;
    Check(highHp.resolver.Step(e,high,highHp)==h::Result::Applied&&highHp.obs.health==1000.f&&highHp.writes==1&&!highHp.nativeDeaths,
          "positive host health is reduced by the raw amount without a death instruction");
    auto invalid=e;invalid.health={10,1};Check(!h::Valid(invalid),"positive guest health cannot use a raw finishing marker");
    invalid=e;invalid.amount=14999.f;Check(!h::Valid(invalid),"another raw value cannot use the measured marker");
    invalid=e;invalid.hostContact={h::SwitchbladeWeapon,15000.f};Check(!h::Valid(invalid),"host-origin stream cannot carry the guest report");
}

inline void Run(){
    for(int before:{10,70}){
        auto s=std::make_unique<Source>();
        const auto wire=s->Hit(SourceCase::Normal,before);
        Receive(wire,before);
    }
    for(auto c:{SourceCase::Legacy,SourceCase::Ordinary,SourceCase::OtherWeapon,SourceCase::OtherActor,
                SourceCase::Survived,SourceCase::Dry,SourceCase::Responded,SourceCase::Nested}){
        auto s=std::make_unique<Source>();s->Hit(c,10);
    }
    std::cout<<"PASS r128 signed Brewery switchblade finisher health, deferred native death and legacy controls\n";
}
}
