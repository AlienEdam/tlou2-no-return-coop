// SPDX-License-Identifier: GPL-3.0-only
// Included in player_fire_twelve_weeks.hpp. Only the local sender needs this
// association. No pointer, snapshot or process generation goes on the wire.
inline constexpr Ptr ParametersOffset=0xdb0;
using RecordBytes=std::array<std::uint8_t,0x160>;
struct Choice {
    Gun holder{};
    Id number{};
    unsigned generation{};
    bool trails{};
    explicit operator bool()const{return number!=0;}
    bool Current(Id now)const{
        unsigned actual{};
        return number&&holder.who==holder.pair.local&&SamePlace(holder,now)&&SameHolder(holder)&&
            actor::Read(holder.gun+0x94,actual)&&actual==generation;
    }
};
inline Choice Choose(const Gun& g){
    bool trails{};unsigned generation{};
    if(!g.who||g.who!=g.pair.local||!shot::channel.PairsShots(g.context,&trails)||
       !actor::Read(g.gun+0x94,generation)||!generation)return {};
    static std::atomic<Id> next{};
    return {g,next.fetch_add(1,std::memory_order_relaxed)+1,generation,trails};
}
inline bool Armed(Ptr gun){
    std::uint8_t pending{};
    return actor::Read(gun+0xd9c,pending)&&pending==1;
}
inline Choice Chosen(const Scope& s){
    return {s.holder,s.event.objectId,s.generation,s.tagTrails};
}
inline void BindChoice(Scope& s,const Choice& c){
    s.event.objectId=c.number;s.generation=c.generation;s.tagTrails=c.trails;
}

// The weapon has one mutable parameter slot. Follow an explicit stock copy
// into another record, never a similar aim, a time window or an arrival order.
// Moving the association frees the slot for the next (even identical) shot.
struct ShotRecords {
    struct Row {
        Ptr record{},input{};
        Choice choice{};
        RecordBytes bytes{},original{};
    };
    std::array<Row,64> rows{};
    std::mutex mutex;
    unsigned cursor{};
    void Forget(Ptr record,Id only=0){
        std::lock_guard lock(mutex);
        for(auto& r:rows)if(r.record==record&&(!only||r.choice.number==only))r={};
    }
    void Save(Ptr record,const Choice& c,Ptr input=0){
        Row next{record,input,c};
        if(!c||actor::Handle(record+0x40)!=c.holder.who||!actor::Read(record,next.bytes)||
           (input&&!actor::Read(input,next.original)))return;
        std::lock_guard lock(mutex);
        Row* empty{};
        for(auto& r:rows){
            if(r.record==record){r=next;return;}
            if(!r.record&&!empty)empty=&r;
        }
        (empty?*empty:rows[cursor++%rows.size()])=next;
    }
    void Restore(const Row& row){
        std::lock_guard lock(mutex);
        for(const auto& r:rows)if(r.record==row.record)return;
        for(auto& r:rows)if(!r.record){r=row;return;}
    }
    Row Find(Ptr record,Id now,bool take=false){
        Row found;
        {
            std::lock_guard lock(mutex);
            for(auto& r:rows)if(r.record==record){
                found=r;if(take)r={};break;
            }
        }
        if(!found.choice)return {};
        RecordBytes bytes{};
        const auto& g=found.choice.holder;
        if(found.choice.Current(now)&&actor::Handle(record+0x40)==g.who&&
           actor::Read(record,bytes)&&found.bytes==bytes&&
           (record!=g.gun+ParametersOffset||Armed(g.gun)))return found;
        if(!take)Forget(record,found.choice.number);
        return {};
    }
};
inline ShotRecords records;
inline void BeginDischarge(Scope& s,Ptr args=0){
    const auto& g=s.holder;
    if(s.wire||!g.who||g.who!=g.pair.local||s.event.kind!=shot::Kind::Fire||s.event.objectId)return;
    s.parameters=args;
    if(args&&Armed(g.gun)){
        // A descriptor can precede Fire when the stock copy chose this very
        // record first. A prior queued Fire (input cleared) is never adopted.
        const auto row=records.Find(g.gun+ParametersOffset,GetTickCount64());
        RecordBytes current{};
        if(row.input&&(row.record==args||(row.input==args&&actor::Read(args,current)&&row.original==current))&&
           row.choice.holder.gun==g.gun&&
           actor::Handle(args+0x40)==g.who){
            BindChoice(s,row.choice);records.Save(row.record,row.choice);return;
        }
    }
    BindChoice(s,Choose(g));
}
inline Id DischargeId(const shot::Context& ctx,actor::Body owner,Ptr gun,Ptr body,bool extended=false){
    const auto now=GetTickCount64();
    Choice c;
    if(const auto* s=scopes.Current()){
        if(s->wire||!s->event.objectId)return 0;
        c=Chosen(*s);
    }else{
        if(!shot::channel.PairsShots(ctx))return 0;
        if(!gun){
            const auto held=equipment::Selected({owner.entry,owner.generation},body);
            if(!held.valid||held.switching)return 0;
            gun=held.object;
        }
        if(!gun)return 0;
        c=records.Find(gun+ParametersOffset,now).choice;
    }
    const auto& g=c.holder;
    if(!c||(extended&&!c.trails)||(gun&&g.gun!=gun)||g.actor!=body||g.who!=owner||
       g.context.binding!=ctx.binding||g.context.peerIncarnation!=ctx.peerIncarnation||
       !g.context.Same(ctx)||!c.Current(now))return 0;
    return c.number;
}

using ShotCopyFn=Ptr(__fastcall*)(Ptr,const void*);
using CommitFn=void(__fastcall*)(Ptr,Ptr,bool);
inline ShotCopyFn stockCopy{};
inline CommitFn stockCommit{};
inline void Copied(Ptr dest,Ptr source,Id now){
    if(dest==source||!shot::channel.Enabled())return;
    records.Forget(dest);
    const auto pair=shot::channel.Bodies(now);
    if(!pair||actor::Handle(dest+0x40)!=pair.local)return;
    if(const auto* s=scopes.Current();s&&!s->wire&&!s->committing&&s->parameters==source&&dest==s->holder.gun+ParametersOffset){
        if(s->event.objectId)records.Save(dest,Chosen(*s));
        return;
    }
    const auto moved=records.Find(source,now,true);
    if(moved.choice){
        records.Save(dest,moved.choice,moved.input);
        return;
    }
    // Only a copy into the physical player's selected weapon can originate
    // an early choice. Other stock parameter copies have no such authority.
    const auto body=actor::Resolve(pair.local);
    const auto held=equipment::Selected({pair.local.entry,pair.local.generation},body);
    if(!held.valid||held.switching||!held.object||dest!=held.object+ParametersOffset)return;
    Gun g{shot::channel.Current(now),pair,pair.local,body,held.object,held.id};
    if(SameHolder(g))records.Save(dest,Choose(g),source);
}
inline Ptr __fastcall CopyHook(Ptr dest,const void* source){
    const auto result=stockCopy(dest,source);
    const auto error=GetLastError();
    if(result==dest&&dest)Copied(dest,reinterpret_cast<Ptr>(source),GetTickCount64());
    SetLastError(error);return result;
}

struct CommitCall {Ptr gun{},body{};bool immediate{};};
inline void __fastcall CommitStock(void* data){
    const auto& call=*static_cast<CommitCall*>(data);
    stockCommit(call.gun,call.body,call.immediate);
}
// Stock clears pending before constructing either effect. Detach the exact
// record at entry so a nested fire can reuse the slot while this one runs.
inline void __fastcall CommitHook(Ptr gun,Ptr body,bool immediate){
    const auto error=GetLastError();
    const auto* active=scopes.Current();
    const auto now=GetTickCount64();
    if(!shot::channel.Enabled()||!body||actor::Resolve(shot::channel.Bodies(now).local)!=body){
        SetLastError(error);stockCommit(gun,body,immediate);return;
    }
    const auto row=records.Find(gun+ParametersOffset,now,true);
    const bool inlineFire=active&&!active->wire&&!active->committing&&active->holder.gun==gun&&active->holder.actor==body;
    if(inlineFire&&(!row.choice||row.choice.number==active->event.objectId)){
        active->committing=true;
        SetLastError(error);stockCommit(gun,body,immediate);
        active->committing=false;return;
    }
    Scope deferred;
    if(row.choice&&row.choice.holder.gun==gun&&row.choice.holder.actor==body){
        deferred.holder=row.choice.holder;deferred.event.kind=shot::Kind::Fire;
        deferred.committing=true;BindChoice(deferred,row.choice);
    }
    CommitCall call{gun,body,immediate};
    SetLastError(error);scopes.Within(&deferred,CommitStock,&call);
    // A refused dispatch can leave the original record armed. Never restore
    // over a replacement, including an identical shot copied by nested work.
    const auto after=GetLastError();
    RecordBytes remaining{};
    if(deferred.event.objectId&&Armed(gun)&&row.choice.Current(GetTickCount64())&&
       actor::Read(row.record,remaining)&&remaining==row.bytes){
        records.Restore(row);
    }
    SetLastError(after);
}
