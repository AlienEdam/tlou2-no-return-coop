#pragma once
#include "../src/enemy_shot_params.hpp"

namespace r68_shots {
namespace es=standalone::enemy_shots;
using Pair=r15_awareness_fixture::EngagementPair;
using es::Id;
using Handle=native_join::native::Handle;
constexpr Id Revolver=0x5970d8cb67aebceeULL,Pistol=0xcb677fda51f70fa2ULL;
constexpr std::array<unsigned,6> subwayWaits{156,234,0,94,16,609};
inline es::Shot Observed(bool guestVictim,unsigned ordinal){
    es::Parameters native;
    const Handle source{810,4},victim{guestVictim?830u:820u,guestVictim?8u:7u};
    native.Put(0x40,source);native.Put(0x50,victim);native.Put(0x100,victim);
    native.Put(0x10,std::uint8_t{1});native.Put(0,es::Vec{13.f+static_cast<float>(ordinal),2,10});
    native.Put(0x30,std::uint8_t{1});native.Put(0x20,es::Vec{1,0,0});
    native.Put(0x60,std::array<std::uint32_t,2>{100,200});native.Put(0x68,std::array<float,7>{1,0,1,0,0,0,0});
    native.Put(0x88,std::uint32_t{3});
    es::Shot shot;const std::array<std::uintptr_t,2> seats{0x2000,0x3000};
    const auto resolve=[&](Handle h)->std::uintptr_t{return h==source?0x1000:h==victim?seats[guestVictim?1:0]:0;};
    Check(es::ReadShot(native,guestVictim?Pistol:Revolver,0x1000,4,seats,resolve,
            [](auto)->std::optional<es::Vec>{return es::Vec{10,0,10};},shot),"capture actual shot fields with a verified source");
    Check(shot.player==(guestVictim?es::Player::Guest:es::Player::Host)&&shot.hasAnchor==guestVictim,"target is encoded in host order");
    Check(!es::ReadShot(native,Pistol,0x1000,8,seats,resolve,[](auto)->std::optional<es::Vec>{return {};},shot),"refuse a stale shooter generation");
    return shot;
}
inline void OwnMeleeShots(){
    const Handle self{10,4},shooter{20,7},other{30,1},reused{20,8},none{};
    using Roles=std::array<Handle,2>;
    Check(es::OwnMelee(Roles{self,shooter},self,shooter)&&es::OwnMelee(Roles{shooter,self},self,shooter),
          "the enemy in this player's melee cannot shoot out of it");
    Check(!es::OwnMelee(Roles{self,other},self,shooter)&&!es::OwnMelee(Roles{self,none},self,shooter)&&
          !es::OwnMelee(Roles{self,shooter},self,reused)&&!es::OwnMelee(Roles{other,shooter},self,shooter)&&
          !es::OwnMelee(Roles{none,none},self,none),"every other shot still lands");
    std::puts("PASS r832 no late shot from the enemy in this player's own melee");
}
inline void Units(){
    OwnMeleeShots();
    auto s=Observed(true,0);float moved{};
    const auto aim=es::Aim(s,es::Vec{11.08f,0,10},moved);
    Check(std::abs(moved-1.08f)<.0001f&&std::abs(aim[0]-14.08f)<.0001f&&aim[1]==2,
          "translate the original off-centre aim and retain its miss offset");
    Check(es::Aim(s,es::Vec{14,0,10},moved)==s.aim&&!moved,"four-metre displacement retains host point");
    auto h=Observed(false,0);Check(es::Aim(h,es::Vec{11.08f,0,10},moved)==h.aim&&!moved,"a shot at P1 keeps the host point");
    auto p=std::make_unique<Pair>();p->Prime();
    const auto host=Pair::Link(true,Pair::H+2),guest=Pair::Link(false,Pair::G+2);
    const auto proof=p->p1.authority.HostShot(host,Pair::HostScope,p->host,Pair::H+2);
    Check(proof.origin&&proof.ticket&&p->p2.authority.GuestShot(guest,Pair::GuestScope,p->guest.target,proof,Pair::G+2)==p->guest,
          "fresh shot challenge belongs to both native bindings");
    Check(p->p2.authority.GuestShotOwner(guest,Pair::GuestScope,p->guest,proof.origin,Pair::G+2)&&
          !p->p2.authority.GuestShotOwner(guest,Pair::GuestScope,p->guest,proof.origin+1,Pair::G+2),
          "a queued discharge retains its original host actor");
    auto newer=p->guest;++newer.npc.generation;
    p->p2.authority.Guest(guest,Pair::GuestScope,Pair::GuestSlot,newer,Pair::G+3);
    Check(!p->p2.authority.GuestShot(guest,Pair::GuestScope,p->guest.target,proof,Pair::G+3),"earlier local generation cannot receive a later arrival");
    Check(!p->p2.authority.GuestShotOwner(guest,Pair::GuestScope,p->guest,proof.origin,Pair::G+3),
          "a queued shot cannot fire after its local actor is replaced");
    es::Parameters restored;restored.Put(0x50,Handle{1234,77});restored.Put(0x100,Handle{2345,88});
    es::Restore(restored,s,aim,{600,9},{700,10});
    Check(restored.Get<Handle>(0x40)==Handle{600,9}&&restored.Get<Handle>(0x50)==Handle{700,10}&&
          restored.Get<Handle>(0x100)==Handle{700,10}&&!restored.Get<std::uint8_t>(0x30)&&restored.Get<es::Vec>(0)==aim,
          "stock gun sees its own actor handles and a single world aim");
    s.player=es::Player::World;s.trackTarget=false;s.hasAnchor=false;s.anchor={};es::Restore(restored,s,s.aim,{600,9},{});
    Check(!restored.Get<Handle>(0x50).slot&&!restored.Get<Handle>(0x100).slot,"world shot clears both old local targets");
    bool eligible=true;unsigned fired{};
    Check(!es::Issue(restored,[&]{return eligible;},[&](const auto&){eligible=false;return true;},[&]{++fired;})&&!fired,
        "replacement after parameter assignment cannot discharge");
    Check(!es::Issue(restored,[]{return true;},[](const auto&){return false;},[&]{++fired;})&&!fired,
        "refused stock parameter assignment cannot discharge");
    Check(es::LocalPlayerContact(true,true,0x11a0af3,0,Pistol)&&!es::LocalPlayerContact(false,true,0x11a0af3,0,Pistol)&&
        !es::LocalPlayerContact(true,false,0x11a0af3,0,Pistol)&&!es::LocalPlayerContact(true,true,0x11a0af3,1,Pistol)&&
        !es::LocalPlayerContact(true,true,0x11a0af4,0,Pistol),"physical collisions and partner HUD keep ownership for genuine paired gunfire only");
    namespace pf=standalone::player_feedback;
    for(const float incoming:{20.f,7.f,7.f,7.f,20.f}){
        float amount=incoming;
        const auto read=[&](float& out){out=amount;return true;};
        const auto write=[&](float value){amount=value;return true;};
        const auto mirror=pf::EnterAmount(pf::Owner::Partner,nullptr,read,write);
        Check(amount==1.f,"the partner mirror presents one point for the recorded bullet");
        const auto physical=pf::EnterAmount(pf::Owner::Physical,&mirror,read,write);
        Check(amount==incoming,"physical damage sees the original stock amount even during a mirror contact");
        pf::ExitAmount(physical,write);Check(amount==1.f,"nested physical hit returns to the original mirror caller");
        pf::ExitAmount(mirror,write);Check(amount==incoming,"stock damage input is restored for the next victim");
    }
    s.aim[2]=NAN;Check(!s.Valid(),"nonfinite native aim cannot enter the channel");
    std::cout<<"PASS r68 enemy gunfire target, role, correction, local weapon records and replacement actors\n";
}
enum class ServiceSchedule { Blocked, Unserviced, Eligible, Retired, OlderFollower, ExpiryDuringService };
inline void ServiceEvidence(ServiceSchedule schedule,unsigned lastSerial){
    using enum ServiceSchedule;
    const bool pump=schedule==Blocked||schedule==OlderFollower;
    const bool eligible=schedule==Eligible||schedule==OlderFollower,retire=schedule==Retired;
    auto pair=std::make_unique<Pair>();
    const es::Target target{11288121080509118904ULL,6128708888206916346ULL,6128708888206916346ULL,1};
    pair->host.target=pair->guest.target=target;
    pair->host.npc.id=target.hostId;pair->guest.npc.id=target.guestId;pair->Prime();
    auto journal=std::make_unique<es::Journal>();
    es::Channel tx,rx(*journal);
    const auto h=Pair::H+2,g=Pair::G+2;
    constexpr Id senderAge=7;
    const auto host=Pair::Link(true,h),guest=Pair::Link(false,g);
    const auto sign=[&](auto bytes){return pair->signer.Mac(bytes);};
    const auto verify=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    const auto ticket=[&](const auto& binding){return pair->p1.authority.HostShot(host,Pair::HostScope,binding,h);};
    const auto lookup=[&](const auto& target,auto proof){return pair->p2.authority.GuestShot(guest,Pair::GuestScope,target,proof,g);};
    auto shot=Observed(true,0);shot.weapon=18116839947850705236ULL;
    for(Id serial=1;serial<=lastSerial;++serial){
        Check(tx.Publish(host,Pair::HostScope,h,pair->host,shot,ticket(pair->host))==serial,"numbered fixture shot");
        const auto age=senderAge+(schedule==OlderFollower&&serial==7?10:0);
        tx.Send(host,Pair::HostScope,h+age,sign,[&](auto bytes){rx.Receive(bytes,guest,Pair::GuestScope,g,verify,lookup);},ticket);
        rx.Send(guest,Pair::GuestScope,g,sign,[&](auto bytes){tx.Receive(bytes,host,Pair::HostScope,h+senderAge,verify,lookup);},ticket);
        if(serial<=5)Check(rx.Consume(guest,Pair::GuestScope,serial,g),"five earlier controls drained");
    }
    const Id deadline=g+es::LifeMs-senderAge;
    if(pump)for(Id t=g+1;t<deadline;t+=37){
        const auto head=rx.Front(Pair::Link(false,t),Pair::GuestScope,t);
        Check(head&&head->serial==6,"head holds back every later serial until its deadline");
        const auto failed=es::ReplayBinding(head->binding,Pair::GuestScope,head->shot.weapon+1,*head,Pair::GuestScope);
        Check(failed==es::Gate::ExpectedWeapon,"the held weapon fails the native replay predicate");rx.Failed(*head,failed);
    }
    unsigned emissions{};
    if(eligible||retire){
        const auto now=deadline-1;const auto route=Pair::Link(false,now);
        auto head=rx.Front(route,Pair::GuestScope,now);Check(head&&head->serial==6,"eligible head has one millisecond left");
        if(retire){
            auto next=pair->guest;++next.npc.generation;
            pair->p2.authority.Guest(route,Pair::GuestScope,Pair::GuestSlot,next,now);
            Check(!pair->p2.authority.GuestShotOwner(route,Pair::GuestScope,head->binding,head->proof.origin,now),"recycled generation loses authority");
            rx.Failed(*head,es::Gate::Authority);
            Check(rx.Consume(route,Pair::GuestScope,head->serial,now,"binding-retired"),"retired once");
        }else{
            Check(es::ReplayBinding(head->binding,Pair::GuestScope,shot.weapon,*head,Pair::GuestScope)==es::Gate::None,"held weapon now matches");
            Check(rx.Consume(route,Pair::GuestScope,head->serial,now,nullptr),"consume before stock entry");
            const bool issued=es::Issue(es::Parameters{},[]{return true;},[](const auto&){return true;},[&]{++emissions;});
            Check(issued,"eligible head reaches the stock call fixture");
            journal->Finish(head->service.token,now-head->at,"guest-emitted",emissions);
        }
    }
    std::optional<es::Event> inFlight;
    if(schedule==ExpiryDuringService)inFlight=rx.Front(Pair::Link(false,deadline-1),Pair::GuestScope,deadline-1);
    Check(!rx.Front(Pair::Link(false,deadline),Pair::GuestScope,deadline)&&emissions==unsigned(eligible),"overdue head cannot discharge");
    if(inFlight)rx.Failed(*inFlight,es::ReplayBinding(inFlight->binding,Pair::GuestScope,shot.weapon+1,*inFlight,Pair::GuestScope));
    const auto doc=journal->Json();const std::string field="\"shotService\":";
    auto pos=doc.find(field);Check(pos!=std::string::npos,"service table is present");
    const char* name="blocked";
    if(schedule==Unserviced)name="unserviced";
    else if(schedule==Eligible)name="eligible";
    else if(schedule==Retired)name="retired";
    else if(schedule==OlderFollower)name="older-follower";
    else if(schedule==ExpiryDuringService)name="expiry-during-service";
    else if(lastSerial==11)name="five-followers";
    const auto start=pos+field.size();
    std::cout<<"SHOT_SERVICE_REPLAY "<<name<<' '<<doc.substr(start,doc.size()-start-1)<<'\n';
    for(unsigned serial=6;serial<=lastSerial;++serial){
        pos=doc.find("\"shot\":"+std::to_string(serial)+",",pos);
        Check(pos!=std::string::npos,"each authenticated serial retains one ordered summary");
        auto row=doc.substr(pos,doc.find('}',pos)-pos);
        const auto has=[&](const std::string& value){return row.find(value)!=std::string::npos;};
        const bool older=schedule==OlderFollower&&serial==7;
        Check(has(older?"\"senderAgeMs\":17,":"\"senderAgeMs\":7,")&&has("\"acceptedTick\":"+std::to_string(g)+",")&&
              has("\"headAtAcceptance\":6,")&&has("\"queuePlace\":"+std::to_string(serial-5)+","),"acceptance, sender age and place");
        if(serial==6&&(eligible||retire)){
            Check(has(eligible?"\"terminalReason\":\"guest-emitted\"":"\"terminalReason\":\"binding-retired\"")&&has("\"terminalAgeMs\":1499,")&&
                  has(eligible?"\"nativeCalls\":1":"\"nativeCalls\":0"),"eligible and retired heads have independent terminal results");
        }else{
            Check(has("\"terminalReason\":\"shot-expired\"")&&has(older?"\"terminalAgeMs\":1510,":"\"terminalAgeMs\":1500,")&&has("\"nativeCalls\":0"),"archived expiry order and zero emissions");
            if(serial==6&&pump){
                Check(has("\"serviceAttempts\":41,")&&has("\"firstFailedPredicate\":\"held versus expected weapon\"")&&
                    has("\"firstServiceTick\":"+std::to_string(g+1)+",")&&has("\"lastServiceTick\":"+std::to_string(g+1481)+","),
                    "serviced head reports first and last visit and its first rejecting predicate");
            }else if(serial==6&&schedule==ExpiryDuringService){
                Check(has("\"serviceAttempts\":1,")&&has("\"firstFailedPredicate\":\"held versus expected weapon\""),
                      "the exact token retains a service result returned after concurrent expiry");
            }else{
                Check(has("\"firstServiceTick\":null")&&has("\"lastServiceTick\":null")&&
                      has(serial==6?"\"serviceState\":\"no-service\"":"\"serviceState\":\"never-front\""),"unvisited head and followers are distinct");
                if(serial!=6)Check(has("\"blockedByHead\":6,")&&has(pump||inFlight?"\"blockingPredicate\":\"held versus expected weapon\"":"\"blockingPredicate\":null"),
                    "each expired follower identifies its actual head and observed predicate");
            }
        }
        ++pos;
    }
}
inline void ServiceTests(){
    using enum ServiceSchedule;
    ServiceEvidence(Blocked,10);ServiceEvidence(Unserviced,10);ServiceEvidence(Blocked,11);
    ServiceEvidence(Eligible,6);ServiceEvidence(Retired,6);
    ServiceEvidence(OlderFollower,7);ServiceEvidence(ExpiryDuringService,10);
    auto bounded=std::make_unique<es::ServiceHistory>();
    es::ShotService s{};
    for(Id i=1;i<=257;++i){
        bounded->Accept(s,{1,2,3,4,5,6,7,8},i,9,1);
        bounded->Finish(s.token,12,"guest-emitted",1);
    }
    bounded->Failed(1,es::Gate::Gun);
    std::ostringstream out;bounded->Write(out);
    Check(out.str().find("\"dropped\":1,")!=std::string::npos&&out.str().find("\"shot\":1,")==std::string::npos&&
          out.str().find("\"firstFailureTotals\":{}")!=std::string::npos&&out.str().find("\"guest-emitted\":257")!=std::string::npos,
          "wrap counts lost rows, preserves terminal totals and cannot relabel a recycled token");
    std::cout<<"PASS r348 per-shot evidence separates blocked or unserviced heads, five followers, emission and retirement\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view mode){
    const bool basement=mode=="police-basement";
    Check(basement||mode=="subway","known paired Hunted scene");
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"start two-process gunfire fixture");
    namespace net=encounter_join;net::Udp udp(net::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=net::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto pair=std::make_unique<Pair>();auto& binding=guest?pair->guest:pair->host;
    binding.target.hostId=basement?62539:23938;binding.target.guestId=binding.target.hostId+1000000;
    binding.npc.id=guest?binding.target.guestId:binding.target.hostId;
    const auto scope=guest?Pair::GuestScope:Pair::HostScope;
    Id now=guest?Pair::G:Pair::H;
    Id heartbeat=now;
    auto bridge=[&]{
        heartbeat=now;
        if(guest){
            pair->Read(now);Check(udp.Send(peer,pair->Send(false,now)),"send scope challenge");
            pair->Deliver(r50_awareness_tests::Receive(udp,peer),false,now);
        }else{
            pair->Observe(now,true);pair->Deliver(r50_awareness_tests::Receive(udp,peer),true,now);
            Check(udp.Send(peer,pair->Send(true,now)),"answer with host actor");
        }
    };
    bridge();es::Channel channel;es::Journal history;
    const auto link=[&]{return Pair::Link(!guest,heartbeat);};
    const auto sign=[&](auto bytes){return pair->signer.Mac(bytes);};
    const auto verify=[&](auto bytes,auto supplied){const auto hash=sign(bytes);return std::equal(hash.begin(),hash.end(),supplied.begin(),supplied.end());};
    const auto ticket=[&](const auto& b){return pair->p1.authority.HostShot(link(),scope,b,now);};
    const auto local=[&](const auto& t,auto proof){return pair->p2.authority.GuestShot(link(),scope,t,proof,now);};
    unsigned emits{},duplicates{};std::vector<float> shifts;
    for(unsigned index=0;index<(basement?1u:6u);++index){
        now+=200;bridge();
        const auto wait=basement?297u:subwayWaits[index];
        const Id start=now;
        std::vector<std::uint8_t> wire,firstAck;
        if(!guest){
            const auto s=Observed(basement,index);const auto id=channel.Publish(link(),scope,now,binding,s,ticket(binding));
            Check(id==index+1,"each stock shot has its own identity");
            history.Add({link(),binding.target,id,s.weapon,0,s.player,"host-emitted",0,true,1});
            channel.Send(link(),scope,now,sign,[&](auto data){wire.assign(data.begin(),data.end());},ticket);
            Check(wire.size()==es::Header+es::Body+es::Mac&&udp.Send(peer,wire),"send portable gunfire observation");
            firstAck=r50_awareness_tests::Receive(udp,peer);
        }else{
            wire=r50_awareness_tests::Receive(udp,peer);
            auto damaged=wire;damaged.back()^=1;channel.Receive(damaged,link(),scope,now,verify,local);
            auto wrong=link();++wrong.encounter;channel.Receive(wire,wrong,scope,now,verify,local);
            Check(!channel.Front(link(),scope,now),"wrong encounter or signature cannot generate a projectile");
            channel.Receive(wire,link(),scope,now,verify,local);
            channel.Send(link(),scope,now,sign,[&](auto data){Check(udp.Send(peer,data),"return a guest receipt");},ticket);
        }
        const auto play=[&]{
            const auto e=channel.Front(link(),scope,now);
            Check(e&&e->serial==index+1&&e->binding==binding,"the signed shot resolves the same local enemy at discharge");
            const auto& s=e->shot;float shift{};
            const auto a=es::Aim(s,es::Vec{11.08f,0,10},shift);
            const auto seat=standalone::enemy_awareness::LocalSeat(false,static_cast<unsigned>(s.player));
            const Handle victim=seat==0?Handle{920,14}:Handle{930,19};
            es::Parameters params;es::Restore(params,s,a,{910,2},victim);
            Check(params.Get<Handle>(0x50)==victim&&s.weapon==(basement?Pistol:Revolver)&&seat==(basement?0u:1u),
                "the guest firearm receives the physical guest or the partner copy");
            Check(channel.Consume(link(),scope,e->serial,now),"consume before the stock callback");
            bool assigned=false;es::Parameters gun;
            const bool issued=es::Issue(params,[&]{return e->binding==binding&&pair->p2.authority.GuestShotOwner(link(),scope,binding,e->proof.origin,now);},[&](const auto& value){gun=value;assigned=true;return true;},[&]{
                Check(assigned&&gun.Get<Handle>(0x50)==victim&&gun.Get<es::Vec>(0)==a,"checked stock record precedes the modeled emission");
                ++emits;
            });
            Check(issued,"stock firearm issued once");shifts.push_back(shift);history.Add({link(),binding.target,e->serial,s.weapon,0,s.player,"guest-emitted",shift,true,1});
        };
        if(guest&&wait<65){now=start+wait;play();}
        now=start+65;
        if(!guest){
            channel.Send(link(),scope,now,sign,[&](auto data){Check(udp.Send(peer,data),"retry a lost receipt");},ticket);
            auto again=r50_awareness_tests::Receive(udp,peer);
            channel.Receive(again,link(),scope,now,verify,local);channel.Receive(firstAck,link(),scope,now,verify,local);
            bool sent=false;channel.Send(link(),scope,now,sign,[&](auto){sent=true;},ticket);
            Check(!sent,"one accepted receipt retires a shot");
        }else{
            auto retry=r50_awareness_tests::Receive(udp,peer);channel.Receive(retry,link(),scope,now,verify,local);
            channel.Send(link(),scope,now,sign,[&](auto data){Check(udp.Send(peer,data),"acknowledge the duplicate");},ticket);
        }
        if(wait>nr_enemy::LinkFreshMs){
            Check(!link().Fresh(start+wait),"the original session heartbeat expires before the longest recorded delay");
            now=start+350;bridge();
        }
        if(guest&&wait>=65){now=start+wait;play();}
        now=start+(std::max)(65u,wait)+1;
        if(guest){
            channel.Receive(wire,link(),scope,now,verify,local);
            if(!channel.Front(link(),scope,now)&&!channel.Consume(link(),scope,index+1,now))++duplicates;
        }
    }
    std::cout<<"{\"emits\":"<<emits<<",\"duplicatesBlocked\":"<<duplicates<<",\"history\":"<<history.Json()<<"}\n";WSACleanup();
}
}
