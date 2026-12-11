#pragma once
#include "world_loot.hpp"
#include "world_resources_wire.hpp"

namespace standalone::world_resources::loot {
constexpr unsigned Magic=0x314c574e; // NWL1
using Fields=std::array<Id,26>;
using Wire=std::array<std::uint8_t,sizeof(Fields)+encounter_join::MacBytes>;
struct Envelope {
    Type type{};Room room{};Pair pair{};bool host{};Id sequence{};Entry entry{};Id receipts{};
};
inline Id Words(unsigned lo,unsigned hi){return Id(lo)|(Id(hi)<<32);}
inline Wire Encode(const encounter_join::Signer& signer,const Envelope& m){
    const auto& e=m.entry;const auto& a=e.key.anchor;const auto& c=e.contents;
    Fields f{Words(Magic,unsigned(m.type)),m.pair.host,m.pair.guest,m.room.seed,m.room.node,m.room.sub,m.room.start,
        m.host,m.sequence,a.level,a.spawner,a.item,unsigned(a.kind),e.key.occurrence,Words(a.position[0],a.position[1]),
        a.position[2],c.item,c.art,c.bundle,Words(std::bit_cast<unsigned>(c.amount),std::bit_cast<unsigned>(c.ammo))};
    for(unsigned i=0;i<4;++i)f[20+i]=Words(std::bit_cast<unsigned>(e.pose.v[2*i]),std::bit_cast<unsigned>(e.pose.v[2*i+1]));
    f[24]=e.generation;f[25]=m.receipts;
    Wire bytes{};std::memcpy(bytes.data(),f.data(),sizeof(f));
    const auto mac=signer.ExtensionMac(std::span(bytes).first(sizeof(f)));
    std::copy(mac.begin(),mac.end(),bytes.begin()+sizeof(f));return bytes;
}
inline bool Marker(std::span<const std::uint8_t> bytes){
    return bytes.size()>=4&&std::memcmp(bytes.data(),"NWL1",4)==0;
}
inline bool Decode(const encounter_join::Signer& signer,std::span<const std::uint8_t> bytes,Envelope& out){
    if(bytes.size()!=sizeof(Wire)||!Marker(bytes))return false;
    const auto mac=signer.ExtensionMac(bytes.first(sizeof(Fields)));
    unsigned diff{};for(unsigned i=0;i<mac.size();++i)diff|=mac[i]^bytes[sizeof(Fields)+i];
    if(diff)return false;
    Fields f;std::memcpy(f.data(),bytes.data(),sizeof(f));
    if(f[6]>UINT32_MAX||f[7]>1||f[12]>UINT32_MAX||f[13]>UINT32_MAX||f[15]>UINT32_MAX||f[24]>UINT32_MAX)return false;
    Envelope m{Type(f[0]>>32),{f[3],f[4],f[5],unsigned(f[6])},{f[1],f[2]},f[7]!=0,f[8]};
    if(!m.pair)return false;
    auto& e=m.entry;
    if(m.type==Type::Offer||m.type==Type::PersonalOffer||m.type==Type::Poll){
        if(std::any_of(f.begin()+9,f.end(),[](Id v){return v!=0;}))return false;
        if(m.type!=Type::Poll?(m.room!=Room{}||m.sequence):(!m.room||!m.room.start||m.host))return false;
    }else{
        e.type=m.type;e.key={{f[9],f[10],f[11],{unsigned(f[14]),unsigned(f[14]>>32),unsigned(f[15])},Kind(f[12])},unsigned(f[13])};
        e.contents={f[16],f[17],f[18],std::bit_cast<int>(unsigned(f[19])),std::bit_cast<int>(unsigned(f[19]>>32))};
        for(unsigned i=0;i<8;++i)e.pose.v[i]=std::bit_cast<float>(unsigned(f[20+i/2]>>(32*(i%2))));
        e.generation=unsigned(f[24]);
        m.receipts=f[25];
        if(!m.room||!m.room.start)return false;
        if(m.type==Type::NeedGeneration){
            if(m.host||m.sequence||!ReadProducer(e.key)||
               std::any_of(f.begin()+16,f.end(),[](Id v){return v!=0;}))return false;
        }else if(!m.host||!m.sequence||!e.Valid())return false;
    }
    out=m;return true;
}
inline bool Receive(const encounter_join::Signer& signer,std::span<const std::uint8_t> data){
    if(!Marker(data))return false;
    Envelope m;
    if(!Decode(signer,data,m))return true;
    std::lock_guard lock(mutex);
    if(!catalog.Linked()||m.pair!=book.Peers()||m.host==book.Host())return true;
    if(m.type==Type::Offer)catalog.Offer();
    else if(m.type==Type::PersonalOffer)catalog.PersonalOffer();
    else if(book.Online()&&m.room==book.World()){
        if(m.type==Type::Poll)catalog.Ack(m.sequence);
        else if(m.type==Type::NeedGeneration){if(catalog.Enabled())requestedSources.insert(m.entry.key);}
        else if(catalog.Accept(m.sequence,m.entry)){
            catalog.RequireReceipts(m.receipts);
            if(m.type==Type::Generation)missingSources.erase(m.entry.key);
        }
    }
    return true;
}
template<class Send> void SendDue(const encounter_join::Signer& signer,Id now,Id& previous,Send send){
    if(previous&&now-previous<100)return;
    std::vector<Envelope> out;
    {
        std::lock_guard lock(mutex);
        if(!catalog.Linked())return;
        const auto pair=book.Peers();const auto room=book.World();const bool host=book.Host();
        out.push_back({Type::Offer,{},pair,host});
        out.push_back({Type::PersonalOffer,{},pair,host});
        if(book.Online()&&catalog.Enabled()){
            const auto& rows=catalog.Rows();
            if(!host){
                out.push_back({Type::Poll,room,pair,false,rows.size()});
                auto request=missingSources.upper_bound(lastSourceRequest);
                const auto count=std::min<std::size_t>(8,missingSources.size());
                for(std::size_t i=0;i<count;++i){
                    if(request==missingSources.end())request=missingSources.begin();
                    lastSourceRequest=*request++;
                    out.push_back({Type::NeedGeneration,room,pair,false,0,{Type::NeedGeneration,lastSourceRequest}});
                }
            }
            else for(auto i=catalog.Acked();i<std::min(rows.size(),catalog.Acked()+8);++i)
                out.push_back({rows[i].type,room,pair,true,i+1,rows[i],book.History().size()});
        }
    }
    previous=now;
    for(const auto& m:out)send(Encode(signer,m));
}
}
