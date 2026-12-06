// Included inside enemy_wound_native. Retail's named path starts with the same
// character classification gate as the attack selector. A verified corpse may
// use the completed, typed wound renderer directly, with a descriptor rebuilt
// exclusively from the observing actor's loaded resources.
struct alignas(8) Descriptor {
    Ptr asset{},region{},binding{};
    Id table{};
    std::array<std::byte,0xc0> program{};
    float distance{};
    std::uint8_t first{},second{};
    std::array<std::byte,2> reserved{};
};
static_assert(sizeof(Descriptor)==0xe8&&offsetof(Descriptor,program)==0x20&&offsetof(Descriptor,distance)==0xe0);
inline Decision LocalModel(Ptr actor,Ptr expected,const Fields& f){
    using Best=Ptr(__fastcall*)(Id,unsigned,Id*);
    using Model=Ptr(__fastcall*)(Ptr,Ptr);
    using Data=Ptr(__fastcall*)(Ptr);
    unsigned flags{};Ptr model{};
    if(!ident::Read(actor+0x1a38,flags)||!ident::Read(actor+0x180,model)||!model)return Decision::Pending;
    alignas(16) std::array<std::byte,0x120> handle{};
    __try{
        Id localTable{};
        const auto best=reinterpret_cast<Best>(image+0x13b9570)(f.effect,flags,&localTable);
        if(best==expected&&localTable==f.table)return Decision::Presented;
        const Ptr ref=reinterpret_cast<Model>(image+0x152f620)(reinterpret_cast<Ptr>(handle.data()),model);
        const Ptr data=ref?reinterpret_cast<Data>(image+0x152e100)(ref):0;
        Ptr tables{};int count{};
        if(!data||!ident::Read(data+0xa0,tables)||!ident::Read(data+0xa8,count)||!tables)return Decision::Pending;
        if(count<0||count>512)return Decision::Refused;
        for(int i=0;i<count;++i){
            Ptr row{};unsigned kind{};Id sid{};
            if(!ident::Read(tables+8ull*static_cast<unsigned>(i),row)||!row||!ident::Read(row+8,kind))return Decision::Pending;
            if(!kind&&ident::Read(row+0x18,sid)&&sid==f.table)return Decision::Presented;
        }
        return Decision::Refused;
    }__except(NR_FREEZE_FILTER(153,EXCEPTION_EXECUTE_HANDLER)){++nativeFaults;return Decision::Refused;}
}
inline Decision MakeDescriptor(Ptr actor,Ptr asset,const Fields& f,Descriptor& out){
    using Region=Ptr(__fastcall*)(Id,unsigned);
    using Index=int(__fastcall*)(Ptr,Id,unsigned);
    Ptr localJoint{},collision{};
    if(!ident::Read(asset+0x10,localJoint)||!ident::Read(actor+0x258,collision))return Decision::Pending;
    if(!collision&&!ident::Read(actor+0x898,collision))return Decision::Pending;
    alignas(16) std::array<std::byte,0xc0> previous{};
    __try{
        out.asset=asset;out.table=f.table;
        out.region=reinterpret_cast<Region>(image+0x3bb830)(localJoint,0);
        if(!out.region)return Decision::Pending;
        if(f.boundJoint){
            Ptr entries{};unsigned count{};
            if(!collision||!ident::Read(collision+0x60,entries)||!entries||!ident::Read(collision+0x14,count))return Decision::Pending;
            if(!count||count>4096)return Decision::Refused;
            const auto slot=reinterpret_cast<Index>(image+0x1e04c00)(collision,f.joint,0);
            if(slot<0||static_cast<unsigned>(slot)>=count)return Decision::Refused;
            out.binding=entries+0x110ull*static_cast<unsigned>(slot);
        }
        out.first=(f.selectionFlags>>2)&1;out.second=(f.selectionFlags>>3)&1;out.distance=f.distance;
        const auto describe=[&](){return describeOriginal(f.effect,reinterpret_cast<Ptr>(previous.data()),asset,
                    out.region,reinterpret_cast<Ptr>(out.program.data()),f.selectionFlags&1,(f.selectionFlags>>1)&1);};
        Levels proposed{};
        if(describe()&&ident::Read(reinterpret_cast<Ptr>(out.program.data()),proposed)&&RegionPlan(proposed)==f.plan)return Decision::Presented;
        // Some owner contacts selected a region on a previously injured model.
        if(!ident::Read(actor+0x1a40,previous))return Decision::Pending;
        out.program.fill(std::byte{});
        return describe()&&ident::Read(reinterpret_cast<Ptr>(out.program.data()),proposed)&&RegionPlan(proposed)==f.plan?
            Decision::Presented:Decision::Refused;
    }__except(NR_FREEZE_FILTER(153,EXCEPTION_EXECUTE_HANDLER)){++nativeFaults;return Decision::Refused;}
}
struct AppearanceReceipt {
    ident::Body actor{};
    Ptr model{},asset{};
    Id epoch{},at{};
    Fields fields{};
    Levels after{};
    bool Covers(ident::Body body,Ptr currentModel,Ptr currentAsset,Id currentEpoch,Id now,const Fields& f,const Levels& current)const{
        return f.changedRegions&&at&&now>=at&&now-at<=6000&&actor==body&&model==currentModel&&asset==currentAsset&&
            epoch==currentEpoch&&fields==f&&after==current;
    }
};
inline thread_local AppearanceReceipt lastAppearance{};
inline bool FromCorpse(Peer& replay,Descriptor& descriptor){
    alignas(16) std::array<std::byte,0x50> neutral{},objectOutputs{};
    __try{
        ShowSelected(replay,reinterpret_cast<Ptr>(neutral.data()),reinterpret_cast<Ptr>(&descriptor),replay.actor,
            reinterpret_cast<Ptr>(objectOutputs.data()));
        return true;
    }__except(NR_FREEZE_FILTER(153,EXCEPTION_EXECUTE_HANDLER)){++nativeFaults;return false;}
}
