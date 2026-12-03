#pragma once
// Native-shaped fixture memory for any captured graph (the trial's fixture is
// fixed to the fresh Abby world). Same manager/namespace/handle/process layout
// as ../start-boundary-probe/graph_tests.hpp, plus box metadata and aliasing.
#include <algorithm>
#include <unordered_map>
#include "world_target.hpp"

namespace world_import_fixture {
using namespace boundary_graph;
struct Memory {
    std::unordered_map<std::uint64_t,std::uint8_t> bytes;
    std::unordered_map<std::uint64_t,Collection> collections;
    std::uint64_t next=0x200000,head{};
    static constexpr std::uint64_t Root=0x123456789abcdefULL;
    std::uint64_t Allocate(std::size_t size) {
        const auto at=next;next+=(size+255)&~255ULL;
        for(std::size_t i=0;i<size;++i)bytes[at+i]=0;
        return at;
    }
    bool ReadBytes(std::uint64_t at,void* output,std::size_t size) const {
        auto* dst=static_cast<std::uint8_t*>(output);
        for(std::size_t i=0;i<size;++i) {
            const auto found=bytes.find(at+i);if(found==bytes.end())return false;
            dst[i]=found->second;
        }
        return true;
    }
    template<class T> void Put(std::uint64_t at,const T& value) {
        const auto* src=reinterpret_cast<const std::uint8_t*>(&value);
        for(std::size_t i=0;i<sizeof(T);++i)bytes[at+i]=src[i];
    }
    void Link(std::uint64_t name,std::uint64_t entry,std::uint32_t generation) {
        const auto node=Allocate(64);
        Put(node,head);Put(node+0x10,name);Put(node+0x18,entry);Put(node+0x20,generation);
        head=node;Put(0x103000,head);
    }
    void Add(std::uint64_t name,bool dict,const void* data,std::size_t count) {
        if(collections.contains(name))return;
        const auto process=Allocate(512),entry=Allocate(16);
        const auto size=count*(dict?24:16),storage=Allocate(std::max<std::size_t>(1,size));
        const auto* src=static_cast<const std::uint8_t*>(data);
        for(std::size_t i=0;i<size;++i)bytes[storage+i]=src[i];
        const std::uint32_t generation=17;
        Put(process+0x40,std::uint64_t{0x104000});Put(process+0x94,generation);Put(process+0x110,storage);
        if(dict){Put(process+0x118,static_cast<std::uint64_t>(count));Put(process+0x120,static_cast<std::uint64_t>(count));}
        else {Put(process+0x118,static_cast<std::uint32_t>(count));Put(process+0x11c,static_cast<std::uint32_t>(count));}
        Put(entry+8,process);Link(name,entry,generation);
        Collection c;c.process=process;c.data=storage;c.count=c.capacity=count;c.entry=entry;c.node=head;c.generation=generation;
        collections[name]=c;
    }
    // metadata!=0 gives every box distinct nonzero metadata/tail bytes, as live
    // captures have; the importer must carry them through unchanged.
    // alias: route entry alias.second resolves to entry alias.first's dictionary.
    explicit Memory(const Graph& world,std::uint32_t metadata=0,std::pair<std::size_t,std::size_t> alias={0,0}) {
        Put(0x4250c48,std::uint64_t{0x100000});Put(0x100048,std::uint64_t{0x101000});Put(0x1000d8,std::uint32_t{1});
        Put(0x101000,std::uint64_t{0x102000});Put(0x101008,std::uint64_t{0});
        Put(0x102000,std::array<std::uint64_t,3>{});Put(0x102018,std::uint64_t{0x103000});Put(0x1020a8,std::uint32_t{1});
        Put(0x103000,std::uint64_t{0});Put(0x103008,std::uint64_t{0});
        Put(0x9373428,std::uint32_t{0});Put(0x9373e98,std::uint32_t{1});Put(0x104028,std::uint64_t{3});
        std::array<Box,MaxRoute> route{};
        for(std::size_t i=0;i<world.count;++i) {
            const auto& n=world.encounters[i];route[i].payload=n.name;route[i].tag=7;
            if(alias.first!=alias.second && i==alias.second) {
                const auto& source=collections.at(world.encounters[alias.first].name);
                Link(n.name,source.entry,source.generation);collections[n.name]=source;collections[n.name].node=head;
                continue;
            }
            auto values=n.values;
            for(std::size_t f=0;metadata && f<n.fields;++f) {
                values[f].box.metadata=metadata+static_cast<std::uint32_t>(i*MaxFields+f);
                values[f].box.tail=static_cast<std::uint16_t>(0x5a00+f);
            }
            Add(n.name,true,values.data(),n.fields);
            for(std::size_t f=0;f<n.fields;++f)if(n.values[f].key==Sid("skulls")) {
                std::array<Box,MaxModifiers> mods{};
                for(std::size_t m=0;m<n.modifierCount;++m){mods[m].payload=n.modifiers[m];mods[m].tag=7;}
                Add(n.values[f].box.payload,false,mods.data(),n.modifierCount);
            }
        }
        Add(Root,false,route.data(),world.count);
    }
    const Collection* ByProcess(std::uint64_t process) const {
        for(const auto& pair:collections)if(pair.second.process==process)return &pair.second;
        return nullptr;
    }
};
}
