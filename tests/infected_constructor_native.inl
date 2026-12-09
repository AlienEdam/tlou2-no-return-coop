// Compiled only in the offline constructor harness. The native asset service
// selects a measured guest resource by leaf; the constructor never receives the
// host skeleton. Production Begin, preview, final, Finish and pair verification run.
#include "infected_body_archive.hpp"
#include <stdexcept>
#include "../src/wave_spawns.hpp"
namespace body_archive {
namespace a=nr_appearance;
namespace an=nr_appearance::native;
namespace look=standalone::r97_look;
namespace {
template<class T> void Put(Id p,unsigned offset,T value){std::memcpy(reinterpret_cast<void*>(p+offset),&value,sizeof value);}
template<std::size_t N> using Bytes=std::array<std::byte,N>;
template<class T> Id Ptr(T& a){return reinterpret_cast<Id>(&a);}
void Need(bool b,const char* what){if(!b)throw std::runtime_error(what);}
struct Skin {
    Bytes<0x240> instance{},resource{},hierarchy{},names{};
    void Load(unsigned skeleton){
        Put(Ptr(instance),0x28,Ptr(resource));Put(Ptr(resource),0x34,skeleton);Put(Ptr(resource),0x48,2u);
        Put(Ptr(resource),0x50,Ptr(hierarchy));Put(Ptr(resource),0x68,Ptr(names));
        Put(Ptr(hierarchy),4,7u);Put(Ptr(hierarchy),0x16,std::uint8_t{1});Put(Ptr(hierarchy),0x2c,0x80u);
        Put(Ptr(hierarchy),0x90,std::uint16_t{2});Put(Ptr(hierarchy),0x92,std::uint16_t{2});
        Put(Ptr(hierarchy),0x3c,0x100u);Put(Ptr(hierarchy),0x114,0x60u);
        Put(Ptr(hierarchy),0x164,-1);Put(Ptr(hierarchy),0x174,0);
        Put(Ptr(names),0,Id{1});Put(Ptr(names),16,Id{2});
    }
};
Skin constructed;
struct Environment {
    Id base{},actor{},leaf{},defaultLeaf{};Control control{};unsigned substituted{};
    Bytes<0x140> task{},definition{},spawner{},options{};std::array<Id,2> handle{},asset{};
    Id oldGame=an::game;
    an::Runner runner=an::originalRunner;an::Spawn spawn=an::originalSpawn;
    an::Definition def=an::characterDefinition;an::SelectTask scene=an::selectTask;
    an::Resolve resolve=an::resolveLook;an::AssetsReady assets=an::assetsReady;bool ready=an::ready;
    static inline Environment* current{};
    static const Asset* AssetFor(Id leaf){
        const auto it=std::find_if(std::begin(Assets),std::end(Assets),[&](const Asset& a){return a.look==leaf;});
        return it==std::end(Assets)?nullptr:it;
    }
    explicit Environment(const Life& row,void* receiver,Control test):actor(reinterpret_cast<Id>(receiver)),leaf(row.hostLeaf),
        defaultLeaf(row.stockLeaf?row.stockLeaf:Assets[0].look),control(test){
        base=reinterpret_cast<Id>(VirtualAlloc(nullptr,0x4170000,MEM_RESERVE,PAGE_NOACCESS));
        Need(base!=0,"reserve offline scene globals");
        for(unsigned page:{0x4162000u,0x4169000u,0x416e000u})
            Need(VirtualAlloc(reinterpret_cast<void*>(base+page),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"commit offline scene globals");
        Put(base,0x4162d50,std::uint8_t{1});Put(base,0x4169f98,std::uint8_t{1});Put(base,0x4169f9c,91u);
        Put(Ptr(task),0x120,Ptr(definition));Put(Ptr(task),8,Id{33});Put(Ptr(definition),8,Id{22});
        Put(Ptr(definition),0x18,Id{11});Put(Ptr(definition),0x6c,1u);
        Put(Ptr(spawner),0x38,row.spawner);Put(Ptr(options),0x18,row.archetype);
        handle[1]=actor;Put(actor,0,base+an::RunnerVtable);Put(actor,0x80,Ptr(handle));
        Put(actor,0x94,row.generation);Put(actor,0xc0,row.guest);Put(actor,0xc,std::uint8_t{});
        current=this;an::game=base;an::ready=true;
        an::selectTask=+[](void*,bool,bool)->void*{return current->task.data();};
        an::resolveLook=+[](void* out,Id id)->void*{
            current->asset={an::LookType,id};
            *static_cast<Id*>(out)=AssetFor(id)?Ptr(current->asset[1]):0;return out;
        };
        an::assetsReady=+[](void*,void*,bool,void*,void*,void*,bool){return current->control!=Control::MissingAsset;};
        an::characterDefinition=+[](void* out,Id id,Id,unsigned)->void*{
            const auto* asset=AssetFor(id);*static_cast<unsigned*>(out)=asset?asset->skeleton:0;return out;
        };
        an::originalRunner=+[](void* actor,void* output,void* info,Id requested){
            an::Recipe* recipe{};an::Read(reinterpret_cast<Id>(info)+0xc0,recipe);
            const auto* local=AssetFor(requested);Need(local!=nullptr,"guest catalog resolved visible leaf");
            auto& header=*static_cast<a::LookHeader*>(output);
            header={requested,recipe?recipe->leaf:0,recipe?recipe->seed:0,recipe?recipe->collection:0,recipe?recipe->tint:0,
                    local->skeleton,local->skeleton};
            if(recipe)++current->substituted;
            constructed.Load(local->skeleton);Put(reinterpret_cast<Id>(actor),0x180,requested);Put(reinterpret_cast<Id>(actor),0x1c0,Ptr(constructed.instance));
        };
        an::originalSpawn=+[](void*,const void*,const void*,bool,Id,Id,Id,void*)->Id{
            Bytes<0xf8> info{};a::LookHeader output{};
            for(auto caller:{an::PreviewCaller,an::FinalCaller})an::RunnerCall(reinterpret_cast<void*>(current->actor),&output,
                info.data(),current->defaultLeaf,caller);
            return current->actor;
        };
    }
    ~Environment(){
        current=nullptr;an::game=oldGame;an::originalRunner=runner;an::originalSpawn=spawn;an::selectTask=scene;
        an::resolveLook=resolve;an::characterDefinition=def;an::assetsReady=assets;an::ready=ready;VirtualFree(reinterpret_cast<void*>(base),0,MEM_RELEASE);
    }
};
}
Result Construct(const Life& row,Control control,void* actor,standalone::wave_spawns::Ledger* ledger){
    namespace wave=standalone::wave_spawns;
    const wave::Scope room{row.hostBoot,row.guestBoot,row.run,row.encounter};
    wave::Choice choice{};
    if(ledger){
        ledger->Link(room,false);
        // Local slot five has a signed birth but no retained host appearance recipe.
        if(row.hostBoot==16486890102704775519ULL&&row.slot==6){
            const wave::Birth previous{13960413823063973792ULL,0,4325489038275473349ULL,5,0};
            Need(ledger->Receive({room,previous,5,false,true},594158000)&&
                 ledger->Finish(room,previous,{previous.hostId,1,1,1},wave::Ledger::Use::Natural),"replay intervening signed slot");
        }
        if(row.early)Need(!ledger->Peek(room)&&ledger->Wait(room,row.constructor,row.slot,row.spawner,true,15000),
                          "stock VM yields on the archived early constructor");
        const wave::Birth observed{row.spawner,0,row.host,static_cast<std::uint16_t>(row.slot),static_cast<std::uint16_t>(row.ordinal)};
        const wave::Message signedBirth{room,observed,observed.slot,false,true};
        wave::Message decoded{};
        Need(wave::Decode(wave::Encode(signedBirth),decoded)&&ledger->Receive(decoded,row.binding),"admit recorded birth in signed occurrence order");
        choice=ledger->Peek(room);
        Need(choice&&choice.birth==observed,"next constructor belongs to this signed birth");
    }
    Environment env(row,actor,control);
    static Id version=0x35300;
    look::Admission admission{++version,row.hostBoot,row.guestBoot,row.run,row.encounter,true,false};
    auto closed=admission;closed.active=false;look::Link(closed);admission.version=++version;look::Link(admission);
    look::Key key{row.run,row.encounter,1,row.spawner,static_cast<std::uint16_t>(row.ordinal),admission};
    if(ledger){key.spawner=choice.birth.spawner;key.ordinal=choice.birth.occurrence;}
    Need(look::Wait(key,true),"signed birth waits for its independent host offer");
    Skin source;Bytes<0x240> sourceBody{};source.Load(row.hostRig);Put(Ptr(sourceBody),0x1c0,Ptr(source.instance));
    a::Scene scene{};Need(an::ReadScene(scene),"read fixture scene independently");
    a::Message offer{};offer.key={{row.hostBoot,row.guestBoot,row.run,row.encounter,scene},row.spawner,key.ordinal};
    offer.serial=17;offer.appearance={row.archetype,row.host,{row.hostLeaf,0,71,11,0,row.hostRig,row.hostRig},an::Rig(Ptr(sourceBody)),a::BodyInfected};
    // Time is on the receiver's own clock, while constructor order is replayed by the wave gate fixture.
    if(control==Control::Reordered)++offer.key.occurrence;
    if(control!=Control::Withheld)Need(look::Receive(a::Encode(offer),GetTickCount64()),"deliver immutable, independently keyed recipe");
    if(control==Control::Duplicate)Need(!look::Receive(a::Encode(offer),GetTickCount64()),"duplicate recipe not re-admitted");
    if(control==Control::ChangedScope){++admission.version;++admission.guestBoot;look::Link(admission);++version;}
    if(ledger){
        Need(!look::Wait(key,true)&&!ledger->Wait(room,row.binding,row.slot,row.spawner,false,60000),"complete signed birth and recipe release the VM");
        Need(ledger->BeginConstructor(room,choice.birth,true,{row.slot,row.binding}),"claim signed occurrence before choosing a visual body");
    }
    look::Spawn allocation;look::Begin(allocation,key,nullptr,ledger?choice.birth.hostId:row.host);
    const auto call=+[](Id* out,Id,const Id*,void*)->Id*{
        auto* e=Environment::current;*out=an::SpawnCall(e->spawner.data(),e->options.data(),nullptr,false,0,0,0,nullptr,0x6297c9);return out;
    };
    Id out{};Need(look::Call(&allocation,call,&out,0,nullptr,nullptr)==&out&&out==env.actor,"production synchronous constructor");
    const auto before=an::variants[an::Matched].load();
    an::Snapshot actual{};Need(an::Actor(out,actual),"read ID, generation and handle of constructor return");
    if(ledger){
        Need(ledger->FinishAndRecord(room,choice.birth,{actual.id,out,actual.generation,actual.handle},wave::Ledger::Use::Natural,
              []{return true;},row.spawner,false,nullptr,{}, {row.slot,row.binding}),"publish measured constructor return to signed wave ledger");
        ledger->EndConstructor(room,choice.birth,false);
    }
    look::Commit(allocation,true,actual.id,true);
    struct Pair {const Life& life;Id actor;Control control;};
    Pair pair{row,env.actor,control};
    if(control==Control::Recycled)Put(env.actor,0x94,row.generation+1);
    look::VerifyPairs(&pair,+[](void* p,Id hb,Id gb,unsigned run,unsigned encounter,Id spawner,unsigned ordinal){
        const auto& q=*static_cast<Pair*>(p);const auto& r=q.life;
        if(hb!=r.hostBoot||gb!=r.guestBoot||run!=r.run||encounter!=r.encounter||spawner!=r.spawner||ordinal!=r.ordinal)return look::PairBody{};
        return look::PairBody{r.host,r.guest,q.actor,r.generation+unsigned(q.control==Control::Recycled)};
    });
    Id leaf{};an::Read(env.actor+0x180,leaf);
    return {leaf,an::Rig(env.actor).skeleton,env.substituted>=1,env.substituted==2,an::variants[an::Matched]>before};
}
}
