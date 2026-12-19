#pragma once
#include <fstream>
#include "../src/lib/method6/enemy/grab_moves.hpp"
#include <filesystem>
#include "../src/grapple_rescue_native.hpp"

namespace rescue_pause_tests {
namespace g=standalone::grapple_rescue;
namespace vr=standalone::victim_roots;
namespace f=r21_enemy_evaluation_fixture;
namespace m=standalone::r97_melee;
using g::Id;
inline std::ifstream Archive(const wchar_t* key){
    wchar_t path[1024]{};
    const auto length=GetEnvironmentVariableW(key,path,1024);
    if(!length||length>=1024)return {};
    return std::ifstream(std::filesystem::path(path));
}
inline unsigned starts{};
inline Id __fastcall Stock(void*){++starts;return f::state->other.address;}
inline Id __fastcall Empty(Id){return 0;}
inline void Boundary(f::State& s){
    const auto scope=f::world::scopeVersion.load();
    const auto prior=vr::stock;
    vr::stock=&Stock;
    auto vt=std::make_unique<std::array<Id,512>>();
    const auto getter=reinterpret_cast<Id>(&Empty);
    (*vt)[standalone::melee_getter::Slot/8]=getter;
    const auto previous=standalone::melee_getter::testGetter.exchange(getter);
    const auto table=reinterpret_cast<Id>(vt->data());
    const auto partnerTable=*reinterpret_cast<const Id*>(s.partner.address);
    for(auto body:{s.host.address,s.partner.address,s.npc.address})f::Store(body,table);
    Check(vr::expected.Prepare()&&m::incomingNpc.Prepare(),"incoming fiber fixtures ready");
    auto frames=Archive(L"NR_RESCUE_LOCAL");
    for(const auto press:{4u,6u}){
        const auto now=GetTickCount64();
        const nr_enemy::Link link{901,902,2,5,now,true,false,true};
        f::world::channel.Reset();f::world::channel.LinkState(link);
        nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,901,902,1,2,5};
        offer.capabilities=nr_enemy::CapAuthority;
        Check(f::world::channel.Receive(offer,now),"guest route");
        g::Cast c;c.body={s.host.address,s.partner.address,s.npc.address};
        for(unsigned i=0;i<3;++i)c.actor[i]=standalone::guest_combat::Identify(c.body[i]);
        Check(c.Bound(false),"physical helper with bound infected");
        const g::Attempt id{{{81,73,s.npc.id,1},press==4?3u:4u,g::Variant::Open,true},press};
        const auto receipt=std::make_shared<const g::NativeSync>(g::NativeSync{scope,now+30000,id,c,g::Family::Fists});
        g::observerSync.store(receipt);
        const Id opening=press==4?3552494578953838332ULL:12536041235314118582ULL;
        struct Request {Id def;std::array<f::mem::Handle,4> roles;std::array<Id,128> rest{};};
        Request request{reinterpret_cast<Id>(&opening),{s.npc.Target(),s.host.Target()}};
        const auto before=request;
        const auto calls=starts;
        auto& pause=g::observerPause;pause.Reset();
        pause.Sample(receipt,now,now+350,false,false,false);
        Check(!vr::PauseLocalStart(&request,"AI"),"accepted without local intro");
        if(frames.is_open()){
            const unsigned first=press==4?20030:21569,last=press==4?20052:21596;
            for(unsigned frame=first;frame<=last;++frame){
                unsigned saved{},render{},measured{};Id tick{},name{};
                frames>>saved>>render>>tick>>measured>>name;
                Check(frames.good()&&saved==press&&frame==render&&name==opening,"PC1 recorded frame and move");
                // Missing local readings between two measured samples are interpolated.
                // After the last one use only the remaining intro handoff allowance.
                pause.Sample(receipt,tick,tick+350,measured!=0,false,false);
                Check(pause.published.load()&&tick<=pause.through.load(),"PC1 still in local playback at selection");
            }
            pause.Reset();
            std::cout<<"PASS r617 P"<<press<<" episode "<<(press==4?200:273)<<" PC1 guest frames "<<first<<"-"<<last
                     <<" local intro before AI opening\n";
        }
        pause.Sample(receipt,now,now+350,true,false,false);
        SetLastError(731);
        Check(!vr::Natural(&request)&&GetLastError()==731&&!vr::FromScript(&request)&&starts==calls&&
              !std::memcmp(&request,&before,sizeof(request)),"local starts return before stock without editing the selection");
        unsigned openings{};
        for(const auto& name:nr_enemy::interaction::GrabMoves){
            request.def=reinterpret_cast<Id>(&name);
            const bool continuing=name==0x5338de5a78a316a6ULL||name==0x68c69550039c704dULL||
                name==0x76883cbce76ce9dbULL||name==0x8925be554133dbf7ULL||
                name==0x90f3c142ace354a7ULL||name==0xbb45674a7b532b23ULL;
            Check(vr::PauseLocalStart(&request,"AI")==!continuing,"only a named opening is refused");
            if(!continuing){
                ++openings;
                Check(!vr::Natural(&request)&&!vr::FromScript(&request)&&starts==calls,"both opening routes");
            }
        }
        Check(openings==16,"all tells, swings, enters and intros");
        for(const auto& name:nr_enemy::interaction::GrabSuccesses){
            request.def=reinterpret_cast<Id>(&name);
            Check(!vr::PauseLocalStart(&request,"script"),"escape remains free");
        }
        request.def=before.def;
        request.roles[0]=s.other.Target();
        Check(!vr::PauseLocalStart(&request,"AI"),"different infected stays free");
        request.roles[0]=s.npc.Target();
        vr::Replay incoming{};
        const auto bypass=[](void* data){Check(!vr::PauseLocalStart(data,"script"),"incoming start bypasses pause");};
        vr::expected.Within(&incoming,bypass,&request);
        const nr_enemy::Key key{};const m::ActorPair actors{};const m::Move move{};
        const m::NpcCheck legacy{link,scope,key,actors,move};
        m::incomingNpc.Within(&legacy,bypass,&request);
        Check(vr::PauseLocalStart(&request,"AI"),"local after remote still vetoed");
        pause.Stop();
        Check(vr::Natural(&request)==s.other.address&&starts==calls+1,"same AI choice can commit once after release");
        pause.Sample(receipt,now+10,now+360,true,false,false);
        Check(!pause.published.load(),"late phase cannot restart");
        pause.Reset();g::observerSync.store({});
        g::HeldObserver held{};
        held.grab=id.grab;held.grab.victimHost=false;held.active={held.grab,id.press};
        held.cast=c;std::swap(held.cast.actor[0],held.cast.actor[1]);std::swap(held.cast.body[0],held.cast.body[1]);
        held.hold.generation=39;
        const auto guard=std::make_shared<const g::NativeSync>(
            g::NativeSync{scope,GetTickCount64()+150,held.active,held.cast,g::Family::Fists,true});
        g::justFreed.store(guard);
        const Id enter=0x16c02bae5d8b3108ULL;
        request.def=reinterpret_cast<Id>(&enter);
        Check(vr::PauseLocalStart(&request,"AI"),"same attacker cannot re-enter on handback");
        request.roles[1]=s.partner.Target();
        Check(!vr::PauseLocalStart(&request,"AI"),"other victim remains free");
        request.roles[1]=s.host.Target();
        auto expired=*guard;expired.through=GetTickCount64()-1;
        g::justFreed.store(std::make_shared<const g::NativeSync>(expired));
        Check(!vr::PauseLocalStart(&request,"AI"),"new grab allowed after handback");
        g::justFreed.store({});request.def=before.def;
        std::puts("PASS r655 exact local re-grab veto expires without reserving another victim");
        const auto original=std::make_shared<const g::NativeSync>(
            g::NativeSync{scope,now+350,held.active,held.cast,g::Family::Fists,true});
        g::observerSync.store(original);pause.Sample(original,now,now+350,true,false,false);
        const auto deadline=pause.through.load();
        alignas(16) std::array<Id,0x5300/8> storage{};
        auto moved=held.cast;const auto initial=held.cast;
        const auto body=moved.body[2]=reinterpret_cast<Id>(storage.data());
        const auto handle=c.actor[2].handle;
        f::Store(body,table);f::Store(body+0x80,handle.slot);f::Store(body+0x94,handle.generation);
        f::Store(body+0xc0,c.actor[2].id);f::Store(handle.slot+8,body);
        s.npc.targetAlias[1]=body;
        Check(g::PublishWitness(held,moved,scope,g::observerSync),"publish moved witness");
        // Select before updating even the script's private cast. No pause
        // store or playback sample has run since the original publication.
        Check(held.cast==initial&&pause.published.load()==original&&pause.through.load()==deadline&&
              vr::PauseLocalStart(&request,"AI")&&vr::PauseLocalStart(&request,"script"),
              "same life stays paused at the publication boundary");
        held.cast=moved;
        pause.Sample(g::observerSync.load(),now+1,now+350,false,false,false);
        Check(pause.through.load()==deadline&&vr::PauseLocalStart(&request,"script"),"same intro deadline after move");
        pause.Interrupt(original);
        Check(!vr::PauseLocalStart(&request,"script"),"retirement wins after the exchange");
        f::Store(handle.slot+8,c.body[2]);s.npc.targetAlias[1]=c.body[2];
        Check(g::FollowWitness(held,initial,scope,g::observerSync),"same life returned");
        pause.Sample(g::observerSync.load(),now+2,now+350,true,false,false);
        Check(!pause.published.load()&&!vr::PauseLocalStart(&request,"AI"),"relocation never rearms a stopped press");
        pause.Reset();g::observerSync.store({});
        const auto priorReturn=g::successors::sharedReturn.exchange(
            std::make_shared<const g::successors::SharedReturn>(g::successors::SharedReturn{receipt,17}));
        const auto priorOwner=g::nativeSync.exchange(receipt);
        g::ownerPause.Reset();
        g::ownerPause.Sample(receipt,now,now+350,true,false,false);
        g::ownerPause.Sample(receipt,now,now+350,false,true,false);
        Check(g::ownerPause.published.load()==receipt&&!vr::PauseLocalStart(&request,"AI")&&
              !g::ownerPause.published.load(),"empty paired controllers before script resample");
        g::ownerPause.Sample(receipt,now+1,now+351,false,true,false);
        Check(!g::ownerPause.published.load(),"late paired sample cannot restore the interrupted press");
        g::ownerPause.Reset();g::nativeSync.store(priorOwner);g::successors::sharedReturn.store(priorReturn);
        f::world::channel.Reset();
    }
    f::Store(s.host.address,Id{});f::Store(s.partner.address,partnerTable);f::Store(s.npc.address,Id{});
    standalone::melee_getter::testGetter.store(previous);vr::stock=prior;
    std::puts("PASS r623 S8 both selection routes see the moved witness before script update and respect retirement");
    std::puts("PASS r623 S7 both selection routes veto 16 grab openings, allow six struggles and nine escapes");
    std::puts("PASS r623 S6 witnessed relocation preserves selection and deadline, never rearms");
    std::puts("PASS r623 S5 shared role loss permits an opening before script resampling");
    std::puts("PASS r617 local AI and script opening veto, two incoming routes, different infected and stock retry");
}
inline void Run(){
    const g::Attempt id{{{81,73,33,1},1,g::Variant::Open,true},2};
    const auto r=std::make_shared<const g::NativeSync>(g::NativeSync{10,30000,id,{},g::Family::Fists});
    g::LocalPause p;
    p.Sample(r,1000,30000,false,false,false);
    p.Sample(r,1050,30000,false,false,false);
    Check(!p.published.load(),"allocation never verified an intro");
    p.Sample(r,1100,30000,true,false,false);
    p.Sample(r,1220,30000,false,false,false);
    Check(p.published.load()==r,"verified intro bridges 120 ms");
    p.Sample(r,1221,30000,false,false,false);
    p.Sample(r,1222,30000,false,true,false);
    Check(!p.published.load(),"expired gap cannot rearm");
    p.Reset();p.Sample(r,1000,30000,true,false,false);
    p.Sample(r,1100,30000,false,true,false);
    Check(p.published.load()==r,"paired successor");
    p.Sample(r,1101,30000,false,false,false);
    Check(!p.published.load(),"no grace after shared playback");
    std::puts("PASS r617 S4 no unverified grace, intro gap boundary, paired successor and immediate end");
    auto file=Archive(L"NR_RESCUE_PHASES");
    if(file.is_open()){
        p.Reset();p.Sample(r,289486312,289486662,true,false,false);
        Check(p.published.load()==r,"P2 active before runner interruption");
        p.Sample(r,289486343,289486693,false,false,true);
        Check(!p.published.load(),"original stalker free at interruption");
        unsigned count{},sequence{},age{};Id tick{};
        while(file>>sequence>>tick>>age){
            p.Sample(r,tick,tick+350-age,true,false,false);
            Check(!p.published.load(),"P2 late phase");++count;
        }
        Check(count==71&&tick==289488781,"all delayed P2 phases");
        std::puts("PASS r617 P2 71 phases after one local interruption, no renewed pause");
    }
    f::NativeBoundary(&Boundary);
    std::ostringstream log;g::pausedStarts.Json(log);
    Check(log.str().find("\"path\":\"AI\"")!=std::string::npos&&log.str().find("\"path\":\"script\"")!=std::string::npos,
          "local veto trace");
}
}
