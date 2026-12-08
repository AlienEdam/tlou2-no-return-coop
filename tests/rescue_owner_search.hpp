#pragma once
#include "../src/player_dodge_native.hpp"
#include "../src/grapple_rescue_input.hpp"

namespace rescue_owner_search_tests {
namespace g=standalone::grapple_rescue;
namespace pd=standalone::player_dodge;
namespace f=r21_enemy_evaluation_fixture;
using g::Id;
using Handle=g::mem::Handle;
using f::Store;

constexpr Id HelperId=2390881404679526655ULL,VictimId=5008278420455340480ULL;
constexpr Id EnemyId=14514635994184636453ULL,Spawner=5454861603677196160ULL,Entry=16868930705577167174ULL;
enum class Case {EmptyHelper,Healthy,EmptyEnemy,StaleHelper,BadInput,AlreadyReady,RefreshOff,OtherCursor};
using ResolveRow=Id(__fastcall*)(Id);
struct Observed {
    Case test{};
    Id helperRow{},enemyRow{},helperBody{},enemyBody{},preparedHelper{},preparedEnemy{};
    unsigned preparations{},selections{};
};
inline thread_local Observed* observing{};
inline ResolveRow retailResolve{};

inline void __fastcall Prepare(void* list,std::uint32_t mode){
    auto& o=*observing;
    Check(reinterpret_cast<Id>(list)==(std::min)(o.helperRow,o.enemyRow)&&mode==0xffffffffu,"original retail list and mode");
    ++o.preparations;
    if(o.test==Case::EmptyHelper)Store(o.helperRow+0x140,Handle{});
    if(o.test==Case::EmptyEnemy)Store(o.enemyRow+0x140,Handle{});
    if(o.test==Case::StaleHelper)Store(o.helperRow+0x148,1u);
    alignas(16) std::array<std::byte,0x150> source{};
    Handle copied{};
    Check(g::mem::Read(o.helperRow+0x140,copied),"copied fixture row");
    Store(reinterpret_cast<Id>(source.data())+0x140,copied);
    pd::Copied(o.helperRow,reinterpret_cast<Id>(source.data()));
    Store(o.helperRow+0x1266,std::uint8_t{1});
    Store(o.enemyRow+0x1266,std::uint8_t{1});
    o.preparedHelper=retailResolve(o.helperRow);
    o.preparedEnemy=retailResolve(o.enemyRow);
}
inline Id* __fastcall FitPass(Id* out,Id,unsigned,const Id*){*out=1;return out;}
inline std::uint8_t __fastcall Find(void*,void* output){
    auto& o=*observing;
    ++o.selections;
    Check(retailResolve(o.helperRow)==o.helperBody&&retailResolve(o.enemyRow)==o.enemyBody,
          "both actors at the stock selector match the independent retail resolver");
    if(o.test==Case::Healthy){
        const Id def=*static_cast<const Id*>(output);
        std::array<Id,16> args{def,HelperId,EnemyId};
        Id answer{};
        g::EvaluateFit(&answer,0x18368,16,args.data());
        Check(answer==1,"stock fit fixture returned its answer");
    }
    SetLastError(746);
    return o.test==Case::Healthy?1:0;
}

inline bool Search(const g::Attempt& press,Case test){
    const bool host=press.grab.victimHost;
    // Generations come from each PC's own r327 status. On a reversed owner, the local player is the victim.
    f::Body helper{HelperId,host?33373u:47104u},victim{VictimId,host?29256u:42220u},enemy{EnemyId,host?42539u:54864u};
    const auto table=g::mem::game+0x41227b0;
    const std::array savedSeats{g::mem::Seat(0),g::mem::Seat(1)};
    Store(table,victim.Seat());Store(table+sizeof(Handle),helper.Seat());
    g::Cast cast;
    cast.body={helper.address,victim.address,enemy.address};
    for(unsigned i=0;i<3;++i)cast.actor[i]=standalone::guest_combat::Identify(cast.body[i]);

    alignas(16) std::array<std::byte,0x4b00> block{};
    const auto params=reinterpret_cast<Id>(block.data())+0x40,list=params+0x40;
    const bool reversed=test==Case::Healthy;
    Observed o{test,list+(reversed?0x1270:0),list+(reversed?0:0x1270),helper.address,enemy.address};
    Store(list+0x49c0,2u);Store(list+0x49d0,std::uint8_t(test!=Case::RefreshOff));
    Store(params+0x4a40,Entry);Store(params+0x4a58,0xffffffffu);
    Store(o.helperRow+0x1260,std::uint8_t{1});Store(o.enemyRow+0x1260,std::uint8_t{2});
    Store(o.helperRow+0x140,test==Case::BadInput?victim.Target():helper.Target());Store(o.enemyRow+0x140,enemy.Target());
    if(test==Case::AlreadyReady){
        Store(o.helperRow+0x1266,std::uint8_t{1});Store(o.enemyRow+0x1266,std::uint8_t{1});
    }
    const std::array<Id,8> args{HelperId,EnemyId,Entry,helper.address+0x100,1,0,0,0};
    auto other=args;
    Store(params-0x38,standalone::melee_arguments::Cursor{test==Case::OtherCursor?other.data():args.data(),8,8});
    g::Selection s{};
    s.attempt=press;s.family=g::Family::Fists;s.actors=cast.Ids();s.args=args.data();s.fiber=GetCurrentFiber();
    for(unsigned i=0;i<3;++i)s.handles[i]=cast.actor[i].handle;
    s.binding=&cast;s.current=[](const void* p){return static_cast<const g::Cast*>(p)->Bound(true);};
    const auto prior=std::exchange(g::selecting,&s);
    observing=&o;
    const auto empties=g::ownerPreparedHelperEmpties.load();
    std::array<Id,20> definition{};
    std::array<Id,5> track{};Id predicate=0x18368;
    std::array<Id,2> predicates{1,reinterpret_cast<Id>(&predicate)};
    definition[0]=Entry;definition[1]=g::Symbol("buddy-melee-struggle-saves");
    definition[0x68/8]=reinterpret_cast<Id>(track.data());definition[0x80/8]=reinterpret_cast<Id>(predicates.data());
    track[4]=g::Symbol("buddy-m-fist-saves-abby-inf-open-struggle-intro--buddy-m");
    struct Result {Id definition;std::array<Handle,4> roles;};
    Result output{reinterpret_cast<Id>(definition.data()),{helper.Target(),enemy.Target(),{}, {}}};
    const bool found=pd::FindPlayerMove(reinterpret_cast<void*>(params),&output)!=0;
    const auto stockError=GetLastError();
    observing=nullptr;g::selecting=prior;
    Store(table,savedSeats[0]);Store(table+sizeof(Handle),savedSeats[1]);

    const bool prepared=test==Case::EmptyHelper||test==Case::EmptyEnemy||test==Case::StaleHelper||test==Case::Healthy;
    const bool admitted=test==Case::Healthy||test==Case::AlreadyReady||test==Case::RefreshOff||test==Case::OtherCursor;
    Check(o.preparations==unsigned(prepared)&&o.selections==unsigned(admitted),"unsafe rows never reach Find and valid rows proceed once");
    Check(bool(s.witness.preparationRefusal)==!admitted&&!s.committing,"each stopped search names the refusal before commit");
    Check(found==(test==Case::Healthy)&&s.selected==(found?&output:nullptr),"valid stock fit selects the original output once");
    Check(!admitted||stockError==746,"stock return preserves the native last error");
    Check(g::ownerPreparedHelperEmpties==empties+unsigned(test==Case::EmptyHelper),"premise counts only a matching helper becoming empty");
    if(test==Case::EmptyHelper){
        Check(s.witness.before[0].matches&&s.witness.before[0].generation==helper.gen&&
              s.witness.before[1].matches&&s.witness.before[1].generation==enemy.gen,"archived input role identities");
        Check(o.preparedHelper==0&&o.preparedEnemy==enemy.address&&s.witness.prepared&&
              (*s.witness.prepared)[0].prepared&&(*s.witness.prepared)[0].emptyHandle&&(*s.witness.prepared)[1].matches&&
              s.witness.helperCopy&&s.witness.helperCopy->handleRead&&s.witness.helperCopy->emptyHandle&&
              std::string_view(s.witness.preparationRefusal)=="stock preparation cleared the rescue helper handle",
              "retail resolver and owner evidence agree on the archived empty helper");
    }
    return found;
}

template<class Poll>
void Replay(Id scope,const g::Cast& helperCast,Poll poll,unsigned& insertions){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R225_RETAIL",path,MAX_PATH))return;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Check(file!=INVALID_HANDLE_VALUE,"archived retail resolver image");
    HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE,0,0,nullptr);
    Check(map!=nullptr,"archived retail resolver mapping");
    auto view=MapViewOfFile(map,FILE_MAP_READ,0,0,0);Check(view!=nullptr,"retail image view");
    const auto base=reinterpret_cast<Id>(view);
    std::uint8_t opcode{};std::int32_t disp{};
    Check(g::mem::Read(base+0xe41c32,opcode)&&opcode==0xe8&&g::mem::Read(base+0xe41c33,disp)&&
          0xe41c37+disp==0xe51920,"retail call immediately before the WER read");
    retailResolve=reinterpret_cast<ResolveRow>(base+0xe51920);
    const auto oldPrepare=std::exchange(standalone::r24_melee_owner::originalPrepare,&Prepare);
    const auto oldFind=std::exchange(pd::originalPlayerFind,&Find);
    const auto oldEvaluate=std::exchange(g::evaluate,&FitPass);
    const auto previousSerial=g::nextPress;
    nr_enemy::Signer auth{ej::Digest{}};
    const auto sign=[&](g::Bytes b){return auth.Mac(b);};
    const auto verify=[&](g::Bytes b,g::Bytes tag){auto mac=auth.Mac(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    for(bool host:{false,true}){
        g::ResetInput(scope);g::inputEnabled=true;g::nextPress=0;
        const g::Grab grab{{Spawner,EnemyId,EnemyId,0},1,g::Variant::Open,host};
        g::Candidate offer{scope,GetTickCount64(),grab,helperCast};
        auto& h=offer.placement[0].world;auto& e=offer.placement[2].world;
        h.position={-415.203f,14.702f,-166.984f,1};h.rotation={0,-.427956f,0,.9038f};
        e.position={-415.995f,14.702f,-166.382f,1};e.rotation={0,-.131331f,0,.991339f};
        offer.reach=g::MeasureReach(h,e);offer.decision=g::ClipDecision{g::FamilyBit(g::Family::Fists)};
        g::offered.store(std::make_shared<const g::Candidate>(offer));
        const auto before=insertions;poll(false);poll(true);
        const auto tap=g::choice.current;
        Check(tap.grab==grab&&tap.press==1&&g::choice.deferred&&insertions==before,"LAN press 1 reserved before the ordinary queue");
        const auto now=GetTickCount64();
        nr_enemy::Link owner{11,22,2,1,now,true,host,true},helper=owner;helper.host=!host;
        g::Channel remote;
        g::channel.SendFrames(helper,scope,now,sign,[&](g::Bytes packet){remote.Receive(packet,owner,scope,now,verify,true,true);});
        const auto received=remote.Latest(scope,1);
        Check(received.id==tap&&received.step==g::Step::Request&&received.decision==offer.decision,"physical queue request reached its signed owner route");
        g::OwnerChoice decision;
        const auto attempt=[&]{return Search(received.id,Case::EmptyHelper);};
        const auto result=decision.Decide(received.id,grab,true,false,attempt);
        Check(result==g::Step::Ordinary&&decision.Decide(received.id,grab,true,false,[]{Check(false,"duplicate owner search");return true;})==result,
              "one owner disposition for the reserved press");
        remote.Publish(scope,now,tap,result,{},false,g::Family::Knife,g::ClipDecision{0,g::Refusal::Binding});
        g::Channel receiver;
        remote.SendFrames(owner,scope,now,sign,[&](g::Bytes packet){receiver.Receive(packet,helper,scope,now,verify,true,true);});
        const auto reply=receiver.Reply(scope,tap);
        Check(reply.decision&&reply.decision->refusal==g::Refusal::Binding&&g::choice.Reply(reply.id,reply.step),"refusal reaches the original helper");
        poll(false);poll(false);
        Check(insertions==before+1&&!g::choice.deferred,"one restored physical command on the helper");
        for(auto control:{Case::Healthy,Case::EmptyEnemy,Case::StaleHelper,Case::BadInput,Case::AlreadyReady,Case::RefreshOff,Case::OtherCursor})
            Search(tap,control);
    }
    g::nextPress=previousSerial;g::evaluate=oldEvaluate;pd::originalPlayerFind=oldFind;standalone::r24_melee_owner::originalPrepare=oldPrepare;
    retailResolve=nullptr;UnmapViewOfFile(view);CloseHandle(map);CloseHandle(file);
    std::puts("PASS r328 owner rescue search refuses the archived empty helper and restores one command on either seat");
}
}
