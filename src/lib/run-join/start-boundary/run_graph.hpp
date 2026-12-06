#pragma once
// Bounded read-only view of the requested fresh structure. No engine calls,
// allocation, container mutation, touch writes or global active-structure fallback.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace boundary_graph {
constexpr std::size_t MaxRoute=160, MaxFields=16, MaxModifiers=16;
constexpr std::uint64_t Sid(const char* text) {
    std::uint64_t hash=0xcbf29ce484222325ULL;
    while(*text) {hash^=static_cast<unsigned char>(*text++);hash*=0x100000001b3ULL;}
    return hash;
}
constexpr bool Pointer(std::uint64_t p) {return p>=0x10000 && p<0x00007ffffff00000ULL;}
struct Box {
    std::uint64_t payload{};
    std::uint32_t metadata{};
    std::uint16_t tag{},tail{};
    bool operator==(const Box&) const=default;
};
struct Property {
    std::uint64_t key{};
    Box box{};
    bool operator==(const Property&) const=default;
};
static_assert(sizeof(Box)==16 && sizeof(Property)==24);
struct Collection {
    std::uint64_t process{},data{},count{},capacity{},entry{},node{};
    std::uint32_t generation{};
    std::array<std::uint8_t,16> handle{};
};
struct Encounter {
    std::uint64_t name{};
    std::uint32_t fields{},modifierCount{};
    std::array<Property,MaxFields> values{};
    std::array<std::uint64_t,MaxModifiers> modifiers{};
    bool operator==(const Encounter&) const=default;
};
struct Graph {
    std::uint64_t requestedStructure{};
    std::uint32_t count{};
    std::array<Encounter,MaxRoute> encounters{};
    bool operator==(const Graph&) const=default;
};
enum class Error : unsigned {None, Manager, Scope, Name, Handle, Type, Bounds, Changed, Route, Fields, Modifiers};

template<class Reader,class T> bool Read(Reader& reader,std::uint64_t at,T& output) {
    return reader(at,&output,sizeof(output));
}
template<class Reader>
bool Find(Reader& read,std::uint64_t table,std::uint32_t capacity,std::uint64_t key,std::uint64_t& result) {
    if(!Pointer(table) || !capacity || capacity>1048576)return false;
    const auto bucket=table+(static_cast<std::uint32_t>(key)%capacity)*8;
    std::uint64_t first{},sentinel{};
    if(!Read(read,bucket,first) || !Read(read,table+capacity*8ULL,sentinel))return false;
    std::array<std::uint64_t,256> seen{};
    auto node=first;
    for(std::size_t i=0;i<seen.size() && node && node!=sentinel;++i) {
        if(!Pointer(node))return false;
        for(std::size_t j=0;j<i;++j)if(seen[j]==node)return false;
        seen[i]=node;
        std::array<std::uint64_t,3> row{},again{};
        if(!Read(read,node,row))return false;
        if(row[2]==key) {
            std::uint64_t current{};
            if(!Read(read,node,again) || again!=row || !Read(read,bucket,current) || current!=first)return false;
            result=node;return true;
        }
        node=row[0];
    }
    return false;
}

template<class Reader>
Error Resolve(Reader& read,std::uint64_t game,std::uint64_t name,bool dictionary,Collection& c) {
    std::uint64_t manager{},outer{},scope{},inner{},process{};
    std::uint32_t outerCap{},innerCap{},generation{},index{};
    if(!Read(read,game+0x4250c48,manager) || !Pointer(manager)
        || !Read(read,manager+0x48,outer) || !Read(read,manager+0xd8,outerCap))return Error::Manager;
    if(!Find(read,outer,outerCap,0,scope) || !Read(read,scope+0x18,inner)
        || !Read(read,scope+0xa8,innerCap))return Error::Scope;
    if(!Find(read,inner,innerCap,name,c.node))return Error::Name;
    if(!Read(read,c.node+0x18,c.handle))return Error::Handle;
    std::memcpy(&c.entry,c.handle.data(),8);std::memcpy(&c.generation,c.handle.data()+8,4);
    std::uint8_t flags{};
    if(!Pointer(c.entry) || !c.generation || !Read(read,c.entry+8,process) || !Pointer(process)
        || !Read(read,process+0x94,generation) || generation!=c.generation
        || !Read(read,process+0xc,flags) || (flags&1))return Error::Handle;
    std::uint64_t descriptor{},bits{};
    if(!Read(read,process+0x40,descriptor) || !Pointer(descriptor)
        || !Read(read,game+(dictionary?0x9373e98:0x9373428),index) || index>=4096
        || !Read(read,descriptor+0x28+(index/64)*8ULL,bits) || !(bits&(1ULL<<(index%64))))return Error::Type;
    c.process=process;
    std::array<std::uint64_t,3> header{};
    if(!read(process+0x110,header.data(),dictionary?24:16))return Error::Bounds;
    c.data=header[0];
    c.count=dictionary?header[2]:static_cast<std::uint32_t>(header[1]);
    c.capacity=dictionary?header[1]:header[1]>>32;
    if(c.count>MaxRoute || c.count>c.capacity || (c.count && !Pointer(c.data)))return Error::Bounds;
    std::uint64_t m{},o{},in{};std::uint32_t oc{},ic{};
    if(!Read(read,game+0x4250c48,m) || m!=manager || !Read(read,manager+0x48,o) || o!=outer
        || !Read(read,manager+0xd8,oc) || oc!=outerCap || !Read(read,scope+0x18,in) || in!=inner
        || !Read(read,scope+0xa8,ic) || ic!=innerCap)return Error::Changed;
    return Error::None;
}

template<class Reader>
bool Stable(Reader& read,const Collection& c,bool dictionary) {
    std::array<std::uint64_t,3> header{};std::array<std::uint8_t,16> handle{};
    std::uint64_t process{};std::uint32_t generation{};std::uint8_t flags{};
    if(!read(c.process+0x110,header.data(),dictionary?24:16) || !Read(read,c.node+0x18,handle)
        || !Read(read,c.entry+8,process) || !Read(read,c.process+0x94,generation)
        || !Read(read,c.process+0xc,flags))return false;
    return header[0]==c.data && (dictionary?header[2]:static_cast<std::uint32_t>(header[1]))==c.count
        && (dictionary?header[1]:header[1]>>32)==c.capacity && handle==c.handle
        && process==c.process && generation==c.generation && !(flags&1);
}
constexpr std::array<std::uint64_t,12> Keys={Sid("id"),Sid("mode"),Sid("faction-rng"),Sid("encounter-master-seed"),
    Sid("layout"),Sid("faction-enum"),Sid("task"),Sid("encounter-rng"),Sid("subtask"),Sid("skulls"),Sid("buddy"),Sid("upgrade-manual")};
constexpr std::array<unsigned,12> Tags={7,2,3,3,3,2,7,3,7,7,7,7};

template<class Reader>
Error Capture(Reader& read,std::uint64_t game,std::uint64_t requestedStructure,Graph& out) {
    // Caller owns preallocated storage; no large frame-thread stack temporary.
    out.requestedStructure=requestedStructure;out.count=0;
    Collection route;
    auto error=Resolve(read,game,requestedStructure,false,route);
    if(error!=Error::None)return error;
    if(!route.count)return Error::Route;
    std::array<Box,MaxRoute> refs{},again{};
    const auto routeBytes=static_cast<std::size_t>(route.count)*sizeof(Box);
    if(!read(route.data,refs.data(),routeBytes))return Error::Route;
    for(std::size_t i=0;i<route.count;++i) {
        if(refs[i].tag!=7 || !refs[i].payload)return Error::Route;
        for(std::size_t j=0;j<i;++j)if(refs[j].payload==refs[i].payload)return Error::Route;
        auto& n=out.encounters[i];n={};n.name=refs[i].payload;
        Collection dict;
        error=Resolve(read,game,n.name,true,dict);if(error!=Error::None)return error;
        if(dict.count>MaxFields)return Error::Fields;
        const auto bytes=static_cast<std::size_t>(dict.count)*sizeof(Property);
        std::array<Property,MaxFields> second{};
        if(!read(dict.data,n.values.data(),bytes))return Error::Fields;
        n.fields=static_cast<std::uint32_t>(dict.count);
        unsigned present{};
        for(std::size_t f=0;f<n.fields;++f) {
            const auto& p=n.values[f];unsigned slot{};
            for(;slot<Keys.size() && Keys[slot]!=p.key;++slot){}
            if(slot==Keys.size() || (present&(1U<<slot)) || p.box.tag!=Tags[slot])return Error::Fields;
            present|=1U<<slot;
            if(p.box.tag==7 && !p.box.payload && slot!=11)return Error::Fields;
            if(p.box.tag==3 && p.box.payload>0xffffffffULL)return Error::Fields;
            if(p.box.tag==2 && p.box.payload>0xffffffffULL
                && p.box.payload!=static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(p.box.payload))))return Error::Fields;
            if(slot==9) {
                Collection mods;
                error=Resolve(read,game,p.box.payload,false,mods);if(error!=Error::None)return error;
                if(mods.count>MaxModifiers)return Error::Modifiers;
                std::array<Box,MaxModifiers> values{},valuesAgain{};
                const auto size=static_cast<std::size_t>(mods.count)*sizeof(Box);
                if(size && (!read(mods.data,values.data(),size) || !read(mods.data,valuesAgain.data(),size)))return Error::Modifiers;
                if(values!=valuesAgain || !Stable(read,mods,false))return Error::Changed;
                n.modifierCount=static_cast<std::uint32_t>(mods.count);
                for(std::size_t m=0;m<mods.count;++m) {
                    if(values[m].tag!=7 || !values[m].payload)return Error::Modifiers;
                    n.modifiers[m]=values[m].payload;
                }
            }
        }
        if((present&0x1ff)!=0x1ff)return Error::Fields;
        if(!read(dict.data,second.data(),bytes) || n.values!=second || !Stable(read,dict,true))return Error::Changed;
    }
    if(!read(route.data,again.data(),routeBytes) || refs!=again || !Stable(read,route,false))return Error::Changed;
    out.count=static_cast<std::uint32_t>(route.count);return Error::None;
}
// Portable comparison ignores local names, property order, raw metadata and
// native hero-specific rewards. It includes every researched world scalar.
inline bool SameWorld(const Graph& a,const Graph& b) {
    if(!a.count || a.count!=b.count)return false;
    for(std::size_t i=0;i<a.count;++i) {
        const auto& x=a.encounters[i];const auto& y=b.encounters[i];
        if(x.modifierCount!=y.modifierCount || x.modifiers!=y.modifiers)return false;
        for(std::size_t key=0;key<Keys.size();++key) {
            if(key==9 || key==11)continue;
            const Box *left=nullptr,*right=nullptr;
            for(std::size_t f=0;f<x.fields;++f)if(x.values[f].key==Keys[key])left=&x.values[f].box;
            for(std::size_t f=0;f<y.fields;++f)if(y.values[f].key==Keys[key])right=&y.values[f].box;
            if((left==nullptr)!=(right==nullptr))return false;
            if(left && (left->tag!=right->tag || (left->tag==2?static_cast<std::uint32_t>(left->payload)!=static_cast<std::uint32_t>(right->payload):left->payload!=right->payload)))return false;
        }
    }
    return true;
}
}
