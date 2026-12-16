#pragma once
#include "partner_bench.hpp"
#include "retail_pins.hpp"
#include "lib/join-run/native_memory.hpp"
#include "lib/join-run/menu_document.hpp"

namespace standalone::bench {
namespace mem=native_join::native;
namespace pin=retail::bench;
using native_join::menu::Sid;
// Never invoke a script from the adapter. The map belongs to the current
// physical bench visit. Its value is the process SID, not an inventory item.
struct Watch {
    std::atomic<Id> dictionary{},process{},weapon{},hub{};
    std::atomic<bool> entering{};
    bool Busy()const{return entering.load()||dictionary.load();}
    void Reset(){dictionary=0;process=0;weapon=0;hub=0;entering=false;}
    // CurrentScene can return Menu, Loading or Other while a seat is moving.
    // Keep the original dictionary through a gap, but never send from the gap.
    bool Observe(native_join::Scene scene,native_join::Place place,bool ready,bool outsideRun){
        using namespace native_join;
        if(!Busy())return false;
        if(outsideRun||(scene==Scene::Encounter&&ready&&place.node&&place.sub)){
            Reset();return false;
        }
        if(!ready||scene!=Scene::Hub||IdentifyHub(place.node,place.sub)==Hub::Unknown)return false;
        const auto previous=hub.exchange(place.sub);
        if(previous&&previous!=place.sub){Reset();return false;}
        return true;
    }
    void Begin(Id dict){
        if(dict&&dictionary.exchange(dict)!=dict){
            process=0;weapon=0;Count(counts.visits);
        }
        entering=false;
    }
    void Select(Id dict,Id key,Id prop){
        if(!dict||dict!=dictionary.load()||!key||!prop)return;
        weapon=key;
        if(process.exchange(prop)!=prop)Count(counts.selected);
    }
};
inline Watch owner;
inline bool Creating(Id pc,Id count,Id name,Id dict){
    return count==1131&&(pc==159||pc==464)&&name==Sid("spawn-weapon-process")&&dict==Sid("spawned-weapons-by-id");
}
template<class Has,class Get> bool BenchCall(bool spawn,Has has,Get get){
    if(!has||!get||!has(6))return false;
    Id frame{},fn{},pool{},name{},dict{},magic{},type{};unsigned pc{},count{};
    get(6,&frame);
    return mem::Read(frame,pc)&&pc==(spawn?159u:464u)&&mem::Read(frame+8,fn)&&fn&&
        mem::Read(fn+0x10,type)&&type==Sid("function")&&mem::Read(fn+0x28,magic)&&magic==0xdeadbeef1337f00dULL&&
        mem::Read(fn+0x34,count)&&mem::Read(fn+8,pool)&&pool&&mem::Read(pool+4*8,name)&&
        mem::Read(pool+31*8,dict)&&Creating(pc,count,name,dict);
}
struct Query {Id dictionary{},key{};bool clear{};};
template<class Has,class Get> Query Before(Id descriptor,const Id* argv,unsigned argc,Has has,Get get){
    const auto args=reinterpret_cast<Id>(argv);
    if(descriptor==pin::SpawnBinding&&argc==12&&BenchCall(true,has,get))owner.entering=true;
    if(!args)return {};
    Id dict{};
    if(descriptor==pin::Set&&argc==3&&BenchCall(false,has,get)&&mem::Read(args,dict))owner.Begin(dict);
    if((descriptor!=pin::Get&&descriptor!=pin::Clear)||!owner.dictionary.load(std::memory_order_relaxed))return {};
    if(!argc||!mem::Read(args,dict)||!dict||dict!=owner.dictionary.load())return {};
    if(descriptor==pin::Clear&&argc==1)return {dict,0,true};
    Id key{};
    return descriptor==pin::Get&&argc==2&&mem::Read(args+8,key)?Query{dict,key}:Query{};
}
inline void After(Query q,const Id* result){
    if(q.clear){if(q.dictionary==owner.dictionary.load())owner.Reset();return;}
    Id box{},prop{};std::uint8_t tag{};
    if(result&&mem::Read(reinterpret_cast<Id>(result),box)&&box&&mem::Read(box+12,tag)&&tag==7&&mem::Read(box,prop))
        owner.Select(q.dictionary,q.key,prop);
}
}
