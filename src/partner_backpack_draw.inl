// The ProcessBackpack bookkeeping flag is set after draw visibility has already changed.
// Keep the native order, channel and camera intact for every unrelated prop.
using ModelFn=void(__fastcall*)(Ptr,int,bool);
inline ModelFn stockModelHide{};
inline thread_local bool passingHide{};
inline bool PrivateModelDraw(Ptr prop);
inline bool PassiveStow(std::uint64_t force,Ptr caller,Ptr base){
    return !force||(force==1&&(caller==base+0xafb838||caller==base+0xb00b62));
}
inline void __fastcall NativeModelHide(Ptr prop,int view,bool secondary){
    if(!passingHide&&!secondary&&(view==-1||view==0)&&HeldRemote(0,prop)&&PrivateModelDraw(prop)){++beforeModelHide;return;}
    const bool prev=passingHide;passingHide=true;
    __try{stockModelHide(prop,view,secondary);}__finally{passingHide=prev;}
}
struct DrawParts {
    Ptr controller{},rows{};std::uint32_t count{};std::uint8_t primary{},secondary{},available{};
};
inline bool Parts(Ptr object,DrawParts& out){
    Ptr again{};
    return object&&mem::Read(object+0x1b0,out.controller)&&out.controller&&
        mem::Read(out.controller+8,out.rows)&&out.rows&&mem::Read(out.controller+0x14,out.count)&&
        out.count>0&&out.count<=512&&mem::Read(out.controller+0x48,out.primary)&&
        mem::Read(out.controller+0x49,out.secondary)&&mem::Read(out.controller+0x4a,out.available)&&
        mem::Read(object+0x1b0,again)&&again==out.controller;
}
inline bool PrivateDraws(const Binding& viewer,const Binding& peer,const DrawParts& body,const DrawParts& bag){
    if(!PrivatePartner(viewer,peer)||!body.controller||!bag.controller||body.controller==bag.controller||body.rows==bag.rows)return false;
    for(const auto object:{viewer.actor,viewer.prop}){
        if(!object)continue;
        Ptr draw{},rows{};
        if(!mem::Read(object+0x1b0,draw)||draw==body.controller||draw==bag.controller)return false;
        if(draw&&(!mem::Read(draw+8,rows)||rows==body.rows||rows==bag.rows))return false;
    }
    return true;
}
inline bool PrivateModelDraw(Ptr prop){
    const auto peer=Bound(mem::Seat(1));DrawParts drawn{},body{};
    return peer.prop==prop&&Parts(peer.prop,drawn)&&Parts(peer.actor,body)&&
        PrivateDraws(ControllerOrProp(mem::Seat(0)),peer,body,drawn);
}
enum class DrawState {Unavailable,Hidden,Visible};
inline DrawState SubmittedPart(const DrawParts& draw,std::uint64_t name=0){
    if(!draw.rows||!draw.count)return DrawState::Unavailable;
    bool found=false;
    for(unsigned i=0;i<draw.count;++i){
        const Ptr row=draw.rows+std::size_t(i)*0x390;
        std::uint64_t id{};std::uint8_t primary{},secondary{};
        if(!mem::Read(row+0x28,id)||!mem::Read(row+0x384,primary)||!mem::Read(row+0x386,secondary))return DrawState::Unavailable;
        if(!id||(name&&id!=name))continue;
        found=true;
        if((draw.primary&draw.secondary&draw.available&primary&secondary&1u)!=0)return DrawState::Visible;
    }
    return found?DrawState::Hidden:DrawState::Unavailable;
}
inline std::uint64_t WornPart(Ptr actor){
    std::uint64_t result{};
    __try{
        using GetName=std::uint64_t*(__fastcall*)(Ptr,std::uint64_t*);
        if(reinterpret_cast<GetName>(mem::game+0xda7100)(actor,&result)!=&result)return 0;
    }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return 0;}
    return result;
}
inline void SetModel(Ptr prop,bool show,int view){
    reinterpret_cast<ModelFn>(mem::game+(show?0x1159e30:0x11590d0))(prop,view,false);
}
inline void HideWorn(Ptr draw,std::uint64_t part){
    using Set=void(__fastcall*)(Ptr,std::uint64_t,int,bool);
    reinterpret_cast<Set>(mem::game+0x1482a30)(draw,part,0,false);
}
// A streamed model may have been hidden while its asynchronous create event completed.
// Repair just the ordinary viewport after the native owner commit. Respect other channels.
template<class Current> bool PresentParts(const Binding& target,Current current){
    if(!current())return false;
    DrawParts prop{},actor{};
    if(!Parts(target.prop,prop)||!Parts(target.actor,actor)||!PrivateDraws(ControllerOrProp(mem::Seat(0)),target,actor,prop)){
        ++unavailableDraw;return false;
    }
    if(!(actor.primary&actor.secondary&actor.available&prop.secondary&prop.available&1u))return false;
    const auto status=SubmittedPart(prop);
    if(status==DrawState::Hidden&&!(prop.primary&1u)&&current()){
        __try{SetModel(target.prop,true,0);}__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
        ++repairedDraw;
        if(!Parts(target.prop,prop)||SubmittedPart(prop)!=DrawState::Visible)return false;
    }else if(status!=DrawState::Visible)return false;
    ++confirmedDraw;
    if(!current())return false;
    const auto name=WornPart(target.actor);
    if(!name)return true; // Some third-party looks have no separate worn model.
    const auto wear=SubmittedPart(actor,name);
    if(wear==DrawState::Visible&&current()){
        __try{HideWorn(actor.controller,name);}__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
        ++repairedWorn;
        if(!Parts(target.actor,actor)||SubmittedPart(actor,name)!=DrawState::Hidden)return false;
    }else if(wear==DrawState::Unavailable)return true;
    if(current())++confirmedWorn;
    return true;
}
