#pragma once
#include "arcade_arrivals.hpp"
#include "boss_infected_roster.hpp"

namespace standalone::arcade {
using Book=boss_infected::Book;
inline Witness HostLife(const Book& book,Room room,const Member& m,Id now){
    if(!room||!m.source||!m.id||m.occurrence>=Max||room.run>UINT32_MAX||room.encounter>UINT32_MAX)
        return Witness::Terminal;
    const auto key=book.OrderedKey(static_cast<unsigned>(room.run),static_cast<unsigned>(room.encounter),
                                   m.source,static_cast<std::uint16_t>(m.occurrence));
    const auto seen=book.ScriptHost(key,m.id,room.host,room.guest,now);
    using enum Book::ScriptWitness;
    return seen==Living?Witness::Live:seen==Closed?Witness::Terminal:Witness::Missing;
}
// Called under spawnCalls only from the pinned post-append action. Draws
// may confirm this same body later but can never allocate an occurrence.
inline const char* Register(Book& book,const boss_infected::Room& room,Branch branch,Member m,
                            const boss_infected::Row& row,Id now){
    const auto i=Source(m.source);
    if(!i||!room.scope||!room.host||!room.guest||room.host==room.guest||!room.attempt||
       room.node!=boss_rooms::Boss||room.sub!=boss_rooms::Arcade||!now||
       Expected(branch,m.wave,m.index)!=m.source||m.occurrence!=unsigned(m.wave==2&&!m.index)||
       m.id!=ScriptId(m.source,static_cast<std::uint16_t>(m.occurrence))||row.body.id!=m.id)
        return "wrong room or return";
    if(!row.body.handle||!row.body.generation||row.ambiguous||!row.signature||
       row.signature.npcClass!=0x2b9e658||infected_archetype::FromActor(row.signature.archetype)!=boss_rooms::arcade[i].kind)
        return "body or descriptor";
    if(!row.faction||!row.playerFaction||row.faction==row.playerFaction)return "unverified hostile";
    if(wave_spawns::WaveTemplate(m.source)||book.Local(m.id).key)return "existing life";
    const auto key=book.PeekNaturalSpawn(m.source);
    if(!key.run||key.run!=room.run||key.encounter!=room.encounter||key.occurrence!=m.occurrence)
        return "occurrence changed";
    if(!room.hosting&&HostLife(book,{room.host,room.guest,room.run,room.encounter},m,now)!=Witness::Live)
        return "host witness lost";
    if(!book.RecordSpawn(key,0,m.id,0,false,now,true,0,true,row.body.generation,false,0,row.body.handle))
        return "roster full or changed";
    infected_archetype::registry.Observe(room.scope,m.source,row.signature.archetype);
    return nullptr;
}
}
