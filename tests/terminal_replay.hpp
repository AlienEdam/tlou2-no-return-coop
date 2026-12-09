#pragma once
#include "../src/finisher_victim_hold.hpp"
#include "../src/partner_velocity.hpp"
#include "../src/prototype_decisions.hpp"

namespace terminal_replay_tests {
using namespace standalone;
namespace h=hits;
constexpr std::uint64_t head=16544083329787210959ULL,weapon=6758344061047049178ULL;
inline const std::array<float,4> point{-109.760735f,5.596128f,187.743896f,5.628921f};
inline const std::array<float,4> ray{-.342171f,.022699f,.939364f,.003635f};
struct ShotHost {
    h::Observation live{h::Health::Alive,{7,147159,123,456},97,42};
    h::BulletApplication bulletApplication{};
    unsigned dispatches{},ordinary{},credits{};
    h::ShotRoute selected{};
    std::unique_ptr<guest_combat::WeaponAttack> attack=std::make_unique<guest_combat::WeaponAttack>();
    h::Observation Inspect(const h::Event&,const h::Progress&){return live;}
    bool Confirm(const h::Event&,const h::Observation&){return true;}
    static std::uint8_t __fastcall Stock(void* event,void* victim){
        auto& host=*static_cast<ShotHost*>(victim);
        Check(host.attack->data.data()==event&&host.live.health==42&&!host.ordinary,"lethal stock call enters on positive HP");
        ++host.dispatches;return 1;
    }
    bool Issue(const h::Event& e,const h::Observation&,unsigned,h::ShotRoute route){
        selected=route;
        const auto dispatched=h::TerminalIssue(route,false,[&]{
            if(!lethal_contacts::ClaimShot(live.slot,{e.scope,e.target,live.victim},e.serial,[&]{++credits;return true;}))return false;
            const lethal_blow::Frame frame{};
            lethal_blow::Fill(*attack,0x10000,{10,11},e.blow,frame,frame);
            std::uint8_t result{};
            Check(lethal_blow::Fire(Stock,*attack,reinterpret_cast<std::uintptr_t>(this),result)&&result==1,"observed one native dispatcher call");
            bulletApplication.entered=bulletApplication.terminalDispatched=bulletApplication.terminalReturned=true;
            return true;
        });
        if(dispatched&&!*dispatched)return false;
        if(!dispatched){
            ++ordinary;++credits;
            auto& b=bulletApplication;b.entered=b.guestSource=b.stockEvent=true;b.stockWeapon=e.bullet.weapon;b.stockAmount=e.amount;
            b.nativeAttack.debitReturned=b.nativeAttack.responseEntered=b.nativeAttack.responseReturned=true;
            b.responsePoint=e.bullet.world->point;b.responseRay=e.bullet.WorldRay();b.responseKind=1;
        }
        ++live.ownDebits;live.health=0;live.state=h::Health::Killed;return true;
    }
};
inline void Shot(unsigned example,h::Blow contact){
    const h::Scope scope{3662587920895660019ULL,14999159210625252403ULL,2,1};
    const h::Target target{8410816843716098218ULL,3,8419394187464436002ULL,8419394187464436002ULL};
    h::Event e{scope,4,target,840,h::Cause::Bullet};e.health={42,0};
    e.bullet={weapon,{},{ray[0],ray[1],ray[2]},h::BulletWorld{point,ray[3],1,0}};
    h::Digest key{};const auto packet=h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,e,15);
    h::Kind kind{};h::Event read{};unsigned age{};
    if(contact.weapon){
        auto wire=h::EncodeBlow(key,packet,contact);
        Check(h::Decode(key,wire,kind,read,age),"authenticated joint-bearing terminal impact decoded");
        wire.back()^=1;h::Event invalid{};
        Check(!h::Decode(key,wire,kind,invalid,age),"tampered terminal contact excluded");
    }else Check(h::Decode(key,packet,kind,read,age),"legacy measured impact decoded");
    ShotHost game;game.live.slot+=example;h::HostResolver resolver;h::Progress progress{};
    Check(resolver.Step(read,progress,game)==h::Result::Applied,"one confirmed terminal settlement");
    resolver.Step(read,progress,game);
    Check(game.credits==1&&game.dispatches+game.ordinary==1,"repeated service kept the same kill and credit");
    if(example<2){
        Check(game.dispatches==1&&!game.ordinary&&game.attack->Get<std::uint64_t>(0x50)==(example?55:head)&&
              game.attack->Get<std::uint8_t>(0x9b4)==(example?0:1)&&game.attack->Get<std::uint64_t>(0x20)==weapon&&
              game.attack->Get<std::array<float,4>>(0x110)==point&&game.attack->Get<std::array<float,4>>(0x120)==ray,
              "retail dispatcher receives the archived joint, cause, weapon, contact and ray before a generic debit");
        Check(!lethal_contacts::Claim(game.live.slot,{scope,target,game.live.victim}),"later roster death cannot enter the dispatcher twice");
    }else Check(!game.dispatches&&game.ordinary==1&&game.selected==(example==2?h::ShotRoute::MissingPart:h::ShotRoute::MissingContact),
                "named incomplete-contact fallbacks reach the ordinary stock route once");
}
inline void Reverse(){
    h::Blow blow{8122814453186765533ULL,head,point,ray,h::BlowCause::Headshot,h::BlowDetail::Complete};
    guest_combat::WeaponAttack output{},golden{};
    lethal_blow::Frame to{},from{};
    for(unsigned i=0;i<to.size();++i){to[i]=static_cast<unsigned char>(i+1);from[i]=static_cast<unsigned char>(200-i);}
    // Independently construct the complete r340 stock buffer, including all untouched bytes.
    auto field=[&](size_t offset,const auto& value){std::memcpy(golden.data.data()+offset,&value,sizeof(value));};
    field(0,std::uintptr_t{0x10000+guest_combat::HitEvent});field(8,std::uintptr_t{321});field(0x10,123u);
    field(0x20,blow.weapon);field(0x40,1000000.f);field(0x44,1u);field(0x48,1u);field(0x50,head);
    field(0x110,point);field(0x120,ray);field(0x150,1000000.f);field(0x8e0,to);field(0x950,from);
    field(0x9a0,1u);field(0x9a8,blow.weapon);field(0x9b4,std::uint8_t{1});
    lethal_blow::Fill(output,0x10000,{321,123},blow,to,from);
    Check(output.data==golden.data,"host-to-guest terminal attack is byte-identical to the r340 layout");
}
inline void Victim(){
    using R=finisher_victim::Release;
    constexpr std::uint64_t entry=464510093,corpse=464510125,end=464512343,clip=15237286554238442876ULL;
    finisher_victim::Clock clock{entry,117,121,0.f,2.6f};
    unsigned frames=0,deadFrames=0;
    Check(clock.Check(end+5000,true,true,false,false)==R::Keep&&clock.At(end+5000)==1.f,"terminal frame remains under the live signed lease until END");
    for(auto now=entry;now<end;now+=16){
        Check(clock.Check(now,true,true,false,false)==R::Keep,"signed victim survives native death");
        const auto d=clock.Demand(clip,12,now);bool missing=false;
        const auto drawn=clicker_pose::DrawRole(d,51,[](auto,auto id){return clicker_pose::ResolvedClip{id==clip?0xa123ULL:0,157};},
            [](auto demand){return demand.action==117&&demand.stage==121;},
            [&](const auto& words,auto){
                Check(words[0]==0x20003&&words[2]==0x60007&&words[3]==51&&words[4]==0xa123&&words[8]==0x20004,
                      "signed victim asset is in every submitted render list");
                return std::uintptr_t{1};
            },missing);
        Check(drawn&&!missing,"full-weight signed victim program");++frames;deadFrames+=now>=corpse;
    }
    Check(frames==141&&deadFrames==139&&clock.Check(end,true,true,false,true)==R::End&&
          clock.Check(corpse,false,true,false,false)==R::Lease&&clock.Check(corpse,true,false,false,false)==R::Body&&
          clock.Check(corpse,true,true,true,false)==R::Physical&&!finisher_victim::enabled.load(),
          "END, body, lease and physical takeover release, default preserves stock");
}
inline void Velocity(){
    using namespace partner_velocity;
    auto file=std::make_unique<Extended>();auto* log=&file->velocity;Identity id{11,22,1,1,23,155461,624098776960ULL};
    Row r=Start(id,Event::WriterBefore);r.fields=partner_velocity::Velocity;r.velocity=Bits({1,2,3});
    r.site=0x1d379f4;r.callerModule=1;r.caller=0x1234;r.frame=18;r.invocation=15;
    for(unsigned i=0;i<260;++i)Put(*log,r);
    r.event=static_cast<W>(Event::WriterAfter);r.velocity=Bits({std::numeric_limits<float>::quiet_NaN(),1,1});Put(*log,r);
    const auto first=log->latched.load();Check(first==261&&log->rolled==5,"first nonfinite and rollover recorded");
    r=Start(id,Event::Probe);r.fields=Ray|partner_velocity::Velocity|Interval;r.ray=Bits({-9717402624.f,3.0541675f,3493376000.f});
    r.velocity=Bits({-804014784512.f,0,289040826368.f});r.squared=std::bit_cast<unsigned>(1.0663158963429809e20f);
    auto foreign=GetModuleHandleW(L"kernel32.dll");
    auto address=GetProcAddress(foreign,"GetTickCount64");MEMORY_BASIC_INFORMATION region{};
    Check(address&&VirtualQuery(reinterpret_cast<const void*>(address),&region,sizeof(region))!=0,"fixture caller belongs to an image");
    Caller(r,reinterpret_cast<W>(address));
    Check(r.callerModule==reinterpret_cast<W>(region.AllocationBase)&&r.callerModule+r.caller==reinterpret_cast<W>(address),
          "external caller retains its module base and relative offset");
    r.interval=std::bit_cast<unsigned>(.012086f);++r.actor.generation;Put(*log,r);--r.actor.generation;Put(*log,r);Put(*log,r);
    Check(log->latched==first&&log->consumer==262&&log->rows.next==262,"only the original generation's consumer follows the latch");
    constexpr auto name=L"NR_PARTNER_VELOCITY_FIXTURE";
    if(const DWORD needed=GetEnvironmentVariableW(name,nullptr,0)){
        std::wstring target(needed,L'\0');
        const auto count=GetEnvironmentVariableW(name,target.data(),needed);
        Check(count&&count<needed,"read the private capture fixture destination");target.resize(count);
        file->original.prefix.magic=freeze::Magic;file->original.prefix.version=freeze::Format;
        file->original.prefix.pid=100;file->original.prefix.birth=200;
        std::ofstream archive(std::filesystem::path(target),std::ios::binary);
        archive.write(reinterpret_cast<const char*>(file.get()),sizeof(*file));
        Check(static_cast<bool>(archive),"write the exact mapped capture structure for the independent decoder");
    }
    auto second=std::make_unique<Journal>();Put(*second,r);
    Check(second->consumer==1&&second->latched==1,"measured run-3 probe limit latches without a prior nonfinite input");
}
inline void Decisions(){
    namespace pd=prototype_decisions;
    pd::RunnerCounts counts;
    const pd::Runner runner{10,8410816843716098218ULL,8,101,201,16};
    auto other=runner;++other.occurrence;
    counts.Note(runner,pd::Binding::Capability);counts.Note(runner,pd::Binding::Capability);
    counts.Note(other,pd::Binding::Handle);
    const auto summary=counts.Json();
    Check(summary.find("\"missing authority capability\":2")!=std::string::npos&&
          summary.find("\"live handle changed\":1")!=std::string::npos,"two runners retain their distinct gate refusals");
    signed_stage::History history;nr_enemy::Link link{};link.hostBoot=1;link.joinBoot=2;link.run=link.encounter=1;
    r97_melee::Move move{};move.serial=4;move.episode=2;move.name=r97_melee::InfectedReactionNames.front();
    const auto initial=history.Flinches();history.Put(link,move,1,1,{},"preserved","attacker body changed");
    Check(history.Flinches()==initial,"default off produces no mode totals");
    pd::traceFlinch=true;pd::bundle=7;history.Put(link,move,1,2,{},"waited","reach");
    history.Put(link,move,1,3,{},"preserved","attacker body changed");history.Put(link,move,1,4,{},"preserved","attacker body changed");
    pd::bundle=0;++move.serial;history.Put(link,move,1,5,{},"started","confirmed by native readback");
    const auto modes=history.Flinches();pd::traceFlinch=false;
    Check(modes.find("\"local\",\"decisions\":{\"started\":1}")!=std::string::npos&&
          modes.find("\"puppet\",\"decisions\":{\"attacker body changed\":1}")!=std::string::npos,
          "one final flinch decision recorded per wire with its actual bundle");
    std::puts("PASS r342 per-runner setter predicates and final flinch reasons retain independent mode totals");
}
inline void Run(){
    h::Blow contact{weapon,head,point,ray,h::BlowCause::Headshot,h::BlowDetail::Complete};
    Shot(0,contact);contact.cause=h::BlowCause::Gun;contact.joint=55;Shot(1,contact);
    contact.detail=h::BlowDetail::MissingPart;contact.joint=0;contact.point={};contact.ray={};Shot(2,contact);Shot(3,{});
    Decisions();Reverse();std::puts("PASS r342 authenticated run-4 terminal headshot body shot incomplete contact and reverse attack bytes");
    Victim();std::puts("PASS r342 signed run-2 victim program survives the corpse until player END and yields on lease loss");
    Velocity();std::puts("PASS r342 crash ring retains preceding partner stores and same-generation consumed probe");
}
}
