#pragma once
#include "../src/lib/join-run/lobby_difficulty.hpp"
#include "../src/lib/run-join/run-settings/settings_core.hpp"
#include "../src/lib/run-join/world-import/board_import.hpp"
#include "../src/lib/run-join/start-boundary/boundary_core.hpp"
#include "../src/lib/run-join/world-import/fixture_memory.hpp"

// Each process owns its menu, run globals and native-shaped encounter dictionaries.
// Only the serialized offer and signed board pages travel between the processes.
namespace endpoint_run {
namespace menu=native_join::lobby_difficulty;
using Memory=world_import_fixture::Memory;
using Id=std::uint64_t;
inline constexpr std::array<std::uintptr_t,6> PendingFields{0x40c8,0x4824,0x4828,0x482c,0x4834,0x4830};
inline constexpr std::array<std::uintptr_t,6> ActiveFields{0x40c4,0x4810,0x4814,0x4818,0x4820,0x481c};
inline constexpr Id Manager=0x600000,RunTemplate=12345;
inline constexpr std::uint32_t FixtureSeed=210,GuestSeed=913;

inline std::unique_ptr<Memory> Generated(bool guest){
    using namespace world_import;
    auto graph=std::make_unique<Graph>();graph->requestedStructure=Memory::Root;graph->count=2;
    for(unsigned i=0;i<graph->count;++i){
        auto& row=graph->encounters[i];row.name=(guest?0xc300000000000000ULL:0xc100000000000000ULL)+i;
        for(unsigned k=0;k<9;++k){
            Id value=1+i+k;
            if(guest&&(k==4||k==7))value+=14; // independently generated layout and encounter RNG
            row.values[row.fields++]={Keys[k],{value,0,static_cast<std::uint16_t>(Tags[k]),0}};
        }
        row.values[row.fields++]={Keys[Manual],{(guest?0xd300000000000000ULL:0xd100000000000000ULL)+i,0,7,0}};
        std::sort(row.values.begin(),row.values.begin()+row.fields,[](const Property& a,const Property& b){return a.key<b.key;});
    }
    return std::make_unique<Memory>(*graph,31);
}

struct Game {
    std::unique_ptr<Memory> memory;
    std::unique_ptr<world_import::Target> local=std::make_unique<world_import::Target>();
    const bool guest;
    const int originalPreset;
    menu::Pending pending;
    menu::Values original{},staged{},committed{};
    ej::BoardState state{};
    std::string canonical;
    unsigned writes{};
    bool created{},confirmed{};
    Game(bool isGuest,int saved,std::uint32_t character,Id look,Id hubTask)
        :memory(Generated(isGuest)),guest(isGuest),originalPreset(saved){
        for(const auto offset:PendingFields)memory->Put(Manager+offset,saved);
        for(const auto offset:ActiveFields)memory->Put(Manager+offset,saved);
        memory->Put(0x4250bb0,Manager);memory->Put(0x4169f98,std::uint8_t{1});memory->Put(0x4162d50,std::uint8_t{0});
        memory->Put(0x4082fbb,std::uint8_t{0});memory->Put(0x4162d10,look);memory->Put(0x4162d0c,character);
        memory->Put(0x4169f9c,isGuest?GuestSeed:FixtureSeed);memory->Put(0x4162d70,std::uint32_t{0});
        memory->Put(0x4162d20,native_join::HubNode);memory->Put(0x4162d28,hubTask);
        memory->Put(0x4162d30,Id{});memory->Put(0x4162d38,Id{});
        original=Fields(PendingFields);
    }
    menu::Values Fields(const std::array<std::uintptr_t,6>& offsets)const{
        menu::Values values{};
        for(unsigned i=0;i<values.size();++i)
            Check(memory->ReadBytes(Manager+offsets[i],&values[i],sizeof(values[i])),"retail menu values can be read");
        return values;
    }
    world_runtime::Context Context()const{
        auto read=[&](Id at,auto& v){return memory->ReadBytes(at,&v,sizeof(v));};
        return world_runtime::CaptureContext(read,0);
    }
    world_import::Settings Boundary()const{
        world_import::Settings live{};
        Check(world_runtime::Eligibility(Context(),start_boundary::ManagerRva,start_boundary::ManagerRva,
              world_runtime::CallerRva,RunTemplate,live)==world_runtime::Gate::Eligible,"fresh native run-info context yields its own effective difficulty");
        return live;
    }
    void CommitMenu(){
        committed=Fields(PendingFields);
        for(unsigned i=0;i<committed.size();++i)memory->Put(Manager+ActiveFields[i],committed[i]);
    }
    void Inspect(const world_import::Settings& live){
        auto graph=std::make_unique<boundary_graph::Graph>();run_settings::Board readback;
        auto read=[&](Id at,void* out,std::size_t size){return memory->ReadBytes(at,out,size);};
        run_settings::Inspect(read,0,Memory::Root,live,*graph,*local,readback);
        Check(readback.portable&&readback.encounters==2&&ej::DigestFromHex(readback.sha256,state.digest),
              "actual local dictionaries and effective difficulty produce the portable board digest");
        state.known=true;state.encounters=readback.encounters;canonical=std::move(readback.text);
        for(unsigned i=0;i<graph->count;++i){
            const auto manual=world_import::BoardValue(graph->encounters[i],boundary_graph::Keys[world_import::Manual]);
            Check(manual.payload==(guest?0xd300000000000000ULL:0xd100000000000000ULL)+i,
                  "import preserves the local character's reward dictionary");
        }
    }
    // ApplyRules operates on the same active preset and axes the native run-info
    // callback reads. Both cases use the normal run type with no custom modifiers.
    bool Preset(std::int32_t& v)const{return memory->ReadBytes(Manager+ActiveFields[0],&v,sizeof(v));}
    bool SetPreset(std::int32_t v){for(const auto offset:ActiveFields)memory->Put(Manager+offset,v);return true;}
    bool Axes(std::array<std::int32_t,5>& v)const{const auto values=Fields(ActiveFields);std::copy_n(values.begin()+1,5,v.begin());return true;}
    bool SetAxes(const std::array<std::int32_t,5>& v){for(unsigned i=0;i<v.size();++i)memory->Put(Manager+ActiveFields[i+1],v[i]);return true;}
    bool Read(Id at,void* out,std::size_t n)const{return memory->ReadBytes(at,out,n);}
    bool Write(Id at,const void* value,std::size_t n){const auto* bytes=static_cast<const std::uint8_t*>(value);for(std::size_t i=0;i<n;++i)memory->Put(at+i,bytes[i]);return true;}
    bool ChoiceCount(std::uint32_t& n){n=0;return true;}
    bool ChoiceRead(std::uint32_t,std::uint64_t&,std::uint32_t&){return false;}
    bool ChoiceWrite(std::uint32_t,std::uint32_t){return false;}
    ej::HostRules CreateHost(){
        Check(!guest&&!created,"only the real host offers rules");
        CommitMenu();const auto before=Context();
        world_import::Settings empty{};bool forced{};
        const auto seed=run_settings::Seed(run_settings::Role::Host,before,false,empty,FixtureSeed,forced);
        Check(!forced&&seed==FixtureSeed,"stock host retains its chosen seed");memory->Put(0x4169f9c,seed);
        const auto live=Boundary();Inspect(live);
        std::array<std::uint8_t,ej::CustomRegionBytes> region{};ej::HostRules offer{};
        Check(ej::BuildRules(live.seed,live.mode,live.runTemplate,before.preset,before.axes,region,{},0,offer),
              "host signs rules from its own active run settings");
        memory->Put(0x4162d30,live.runTemplate);memory->Put(0x4162d38,Memory::Root);memory->Put(0x4162d50,std::uint8_t{1});
        created=true;return offer;
    }
    void StageGuest(int mode,const ej::HostRules& offer,const world_import::Target& host){
        Check(guest&&!created&&Fields(PendingFields)==original&&Fields(ActiveFields)==original,
              "guest's saved preset and all five axes survive character selection");
        Check(menu::FromHost(mode,&offer,&host.settings,staged),"the verified offer agrees with the transferred board");
        auto rd=[&](std::uintptr_t address,std::int32_t& v){return memory->ReadBytes(address,&v,sizeof(v));};
        auto wr=[&](std::uintptr_t address,std::int32_t v){memory->Put(address,v);return true;};
        Check(pending.Install(Manager,staged,rd,wr)&&Fields(ActiveFields)==original,"the production join helper stages only pending values");
    }
    void CreateGuest(const ej::HostRules& offer,const world_import::Target& host){
        Check(guest&&!created&&pending.manager==Manager,"only the staged join can create the guest run");
        CommitMenu();
        Check(committed==staged&&std::all_of(committed.begin(),committed.end(),[&](int v){return v==offer.preset;}),
              "stock creation consumed the offered preset and every pending axis before the seed callback");
        const auto before=Context();bool forced{};
        const auto seed=run_settings::Seed(run_settings::Role::Join,before,false,host.settings,GuestSeed,forced);
        Check(forced&&seed!=GuestSeed&&seed==offer.seed,"the real join seed gate replaces the independently generated guest seed");
        memory->Put(0x4169f9c,seed);
        const auto result=ej::ApplyRules(offer,before.mode,*this);Check(result.Applied()&&!result.preset,"seed-time rules read back the committed menu difficulty");
        const auto live=Boundary();
        Check(live==host.settings,"the installed effective preset, axes, seed and template match on both sides");
        Inspect(live);Check(*local!=host,"guest has a different native-generated board before import");
        auto work=std::make_unique<world_import::BoardWork>();
        auto read=[&](Id at,void* out,std::size_t n){return memory->ReadBytes(at,out,n);};
        auto set=[&](Id process,Id key,const boundary_graph::Box& next,bool existed){
            const auto* collection=memory->ByProcess(process);
            if(!collection||!existed||!next.tag)return false;
            for(Id i=0;i<collection->count;++i){
                const Id at=collection->data+i*sizeof(boundary_graph::Property);boundary_graph::Property field{};
                if(!memory->ReadBytes(at,&field,sizeof(field)))return false;
                if(field.key==key){field.box=next;memory->Put(at,field);return true;}
            }
            return false;
        };
        const auto beforeSeedInfo=Context();
        auto create=[](std::span<const Id>,Id&){return false;};auto guard=[&]{return Context()==beforeSeedInfo;};
        const auto applied=world_import::ImportBoard(read,set,create,guard,0,Memory::Root,live,host,*work);
        Check(applied.state==world_import::BoardResult::Applied&&applied.writes>0,"native import writes differing encounter fields and verifies them");
        writes=applied.writes;Inspect(live);Check(*local==host&&state.known,"guest publishes the canonical digest of its independently re-read local board");
        memory->Put(0x4162d30,live.runTemplate);memory->Put(0x4162d38,Memory::Root);memory->Put(0x4162d50,std::uint8_t{1});
        created=true;confirmed=true;
    }
    ej::BoardState FreshBoard(){
        if(!created)return {};
        const auto c=Context();
        Check(c.readable&&c.noReturn==1&&c.active==1&&c.installedTemplate==RunTemplate&&c.installedStructure==Memory::Root,
              "a fresh board is available only from an active, installed local run");
        std::array<std::uint32_t,5> axes{};
        for(unsigned i=0;i<axes.size();++i)axes[i]=static_cast<std::uint32_t>(c.axes[i]);
        Inspect(world_import::Effective(c.mode,c.seed,c.installedTemplate,static_cast<std::uint32_t>(c.preset),axes));return state;
    }
    std::string Evidence()const{
        std::ostringstream out;
        out<<"savedPreset="<<originalPreset<<" committed=";
        for(unsigned i=0;i<committed.size();++i)out<<(i?",":"")<<committed[i];
        out<<" runPreset="<<local->settings.difficulty<<" seed="<<local->settings.seed<<" boardWrites="<<writes
           <<" boardDigest="<<world_import::Sha256Hex(canonical);
        return out.str();
    }
};
} // namespace endpoint_run
