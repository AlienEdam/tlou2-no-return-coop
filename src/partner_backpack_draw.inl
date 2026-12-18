// The ProcessBackpack bookkeeping flag is set after draw visibility has already changed.
// Keep the native order, channel and camera intact for every unrelated prop.
using ModelFn=void(__fastcall*)(Ptr,int,bool);
inline ModelFn stockModelHide{};
inline thread_local bool passingHide{};
inline bool PrivateModelDraw(Ptr prop);
inline bool PassiveStow(std::uint8_t force,Ptr caller,Ptr base){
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
inline void SetWorn(Ptr draw,std::uint64_t part,bool wear){
    using Set=void(__fastcall*)(Ptr,std::uint64_t,int,bool);
    reinterpret_cast<Set>(mem::game+(wear?retail::backpack::showWornPart:0x1482a30))(draw,part,0,false);
}
struct Children {
    Ptr collection{},rows{};unsigned count{};
    bool operator==(const Children&)const=default;
};
inline bool ChildrenOf(Ptr actor,Children& c){
    return mem::Read(actor+0x2c00,c.collection)&&c.collection&&mem::Read(c.collection+0xa0,c.count)&&c.count<=512&&
        mem::Read(c.collection+0xa8,c.rows)&&(!c.count||c.rows);
}
inline Ptr ChildAt(const Children& c,unsigned index){
    Handle h{};
    return index<c.count&&mem::Read(c.rows+0x28ull*index+8,h)?mem::Resolve(h):0;
}
inline bool PrivateChild(const Binding& viewer,const Binding& target,const Children& owner,const Children& local,
                         Ptr child,const DrawParts& draw,const DrawParts& body,const DrawParts& prop){
    if(!PrivatePartner(viewer,target)||!owner.collection||owner.collection==local.collection||(owner.rows&&owner.rows==local.rows)||
       !child||child==viewer.actor||child==viewer.prop||child==target.actor||child==target.prop||
       draw.controller==body.controller||draw.rows==body.rows||!PrivateDraws(viewer,target,draw,prop))return false;
    for(unsigned i=0;i<local.count;++i){
        const auto other=ChildAt(local,i);
        if(!other)continue;
        Ptr model{},rows{};
        if(other==child||!mem::Read(other+0x1b0,model)||model==draw.controller||
           (model&&(!mem::Read(model+8,rows)||rows==draw.rows)))return false;
    }
    return true;
}
inline bool StockChild(Ptr actor,const Children& children,unsigned which,unsigned& index,std::uint64_t& name){
    using Name=std::uint64_t*(__fastcall*)(Ptr,std::uint64_t*,unsigned);
    using Find=int(__fastcall*)(Ptr,std::uint64_t);
    __try{
        if(reinterpret_cast<Name>(mem::game+retail::backpack::wornChildName)(actor,&name,which)!=&name)return false;
        const auto row=name?reinterpret_cast<Find>(mem::game+retail::backpack::wornChildLookup)(children.collection,name):-1;
        index=row<0?UINT_MAX:static_cast<unsigned>(row);
        return index==UINT_MAX||index<children.count;
    }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool SetChild(Ptr controller,bool wear){
    __try{
        if(wear){
            using Show=void(__fastcall*)(Ptr,int,bool,std::uint64_t);
            reinterpret_cast<Show>(mem::game+retail::backpack::showWornChild)(controller,0,false,UINT64_MAX);
        }else reinterpret_cast<ModelFn>(mem::game+retail::backpack::hideWornChild)(controller,0,false);
        return true;
    }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
// Test the primary mask actually owned by the stock worn-child functions.
// A camera or a secondary channel may legitimately suppress the whole model.
inline bool PrimaryRowsMatch(const DrawParts& draw,bool wear,std::uint64_t name=0){
    bool found=false;
    for(unsigned i=0;i<draw.count;++i){
        const auto row=draw.rows+0x390ull*i;
        std::uint64_t id{};std::uint8_t mask{};
        if(name){
            if(!mem::Read(row+0x28,id))return false;
            if(id!=name)continue;
        }
        found=true;
        if(!mem::Read(row+0x384,mask)||bool(mask&1)!=wear)return false;
    }
    return found;
}
// Only require accessories actually observed on this copy during the swap.
struct WornParts {std::uint64_t body{},child[2]{};};
template<class Current,class Find,class Set> bool PresentChildren(const Binding& viewer,const Binding& target,
        const DrawParts& body,const DrawParts& prop,bool wear,Current current,Find find,Set set,WornParts& known){
    Children owner{},local{};
    if(!ChildrenOf(target.actor,owner)||!ChildrenOf(viewer.actor,local)||owner.collection==local.collection)return false;
    bool confirmed[2]{};
    for(unsigned which=0;owner.count&&which<2;++which){
        unsigned index{};std::uint64_t name{};
        if(!current()||!find(target.actor,owner,which,index,name))return false;
        if(!name)break;
        if(known.child[which]&&name!=known.child[which])return false;
        const auto child=ChildAt(owner,index);
        if(!child)continue; // This outfit can omit or stream a selected accessory.
        known.child[which]=name;
        DrawParts draw{};
        if(!Parts(child,draw))return false;
        if(!PrimaryRowsMatch(draw,wear)){
            Children now{},other{};DrawParts fresh{};
            if(!PrivateChild(viewer,target,owner,local,child,draw,body,prop)||!current()||
               !ChildrenOf(target.actor,now)||owner!=now||!ChildrenOf(viewer.actor,other)||other!=local||
               ChildAt(now,index)!=child||!Parts(child,fresh)||fresh.controller!=draw.controller||fresh.rows!=draw.rows||
               !set(draw.controller,wear)||!Parts(child,draw)||!PrimaryRowsMatch(draw,wear))return false;
            ++repairedWorn;
        }
        if(wear&&SubmittedPart(draw)!=DrawState::Visible)return false;
        confirmed[which]=true;
    }
    return (!known.child[0]||confirmed[0])&&(!known.child[1]||confirmed[1])&&current();
}
template<class Current> bool PresentWorn(const Binding& viewer,const Binding& target,DrawParts actor,const DrawParts& prop,
                                         bool wear,Current current,WornParts& known,
                                         decltype(&WornPart) wornName=WornPart,decltype(&SetWorn) set=SetWorn){
    if(!current()||!PrivateDraws(viewer,target,actor,prop))return false;
    const auto name=wornName(target.actor);
    if(known.body&&name!=known.body)return false;
    if(wear&&!name&&!known.child[0]&&!known.child[1])return false;
    if(name&&!PrimaryRowsMatch(actor,wear,name)){
        if(SubmittedPart(actor,name)==DrawState::Unavailable||!current())return false;
        known.body=name;
        __try{set(actor.controller,name,wear);}__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
        if(!Parts(target.actor,actor)||!PrimaryRowsMatch(actor,wear,name))return false;
        ++repairedWorn;
    }
    if(wear&&name){
        const auto state=SubmittedPart(actor,name);
        if(state!=DrawState::Unavailable)known.body=name;
        if(state!=DrawState::Visible)return false;
    }
    if(!PresentChildren(viewer,target,actor,prop,wear,current,StockChild,SetChild,known))return false;
    ++confirmedWorn;return true;
}
// Inspect every worn surface selected by this outfit in the submitted view.
inline DrawState SubmittedWorn(const Binding& target,std::uint64_t(*wornName)(Ptr),WornParts* known=nullptr){
    DrawParts body{};if(!Parts(target.actor,body))return DrawState::Unavailable;
    bool hidden=false;
    if(const auto name=wornName(target.actor)){
        const auto state=SubmittedPart(body,name);
        if(known&&state!=DrawState::Unavailable)known->body=name;
        if(state==DrawState::Visible)return state;
        hidden=state==DrawState::Hidden;
    }
    Children children{};if(!ChildrenOf(target.actor,children))return DrawState::Unavailable;
    for(unsigned which=0;children.count&&which<2;++which){
        unsigned index{};std::uint64_t name{};
        if(!StockChild(target.actor,children,which,index,name))return DrawState::Unavailable;
        if(!name)break;
        const auto child=ChildAt(children,index);
        if(!child)continue;
        DrawParts part{};if(!Parts(child,part))return DrawState::Unavailable;
        const auto state=SubmittedPart(part);
        if(known&&state!=DrawState::Unavailable)known->child[which]=name;
        if(state!=DrawState::Hidden)return state;
        hidden=true;
    }
    return hidden?DrawState::Hidden:DrawState::Unavailable;
}
inline bool VisibleOpenSwap(const Binding& target,std::uint64_t(*wornName)(Ptr)=WornPart,WornParts* known=nullptr){
    DrawParts prop{};return Parts(target.prop,prop)&&SubmittedPart(prop)==DrawState::Visible&&
        SubmittedWorn(target,wornName,known)==DrawState::Hidden;
}
// If stock leave changed only its control flags, suppress the private loose draw
// before restoring the worn surfaces. Only view zero on the primary channel belongs to us.
template<class Current> bool HideLooseDraw(const Binding& viewer,const Binding& target,
        DrawParts& body,DrawParts& loose,Current current){
    if(!current()||!Parts(target.prop,loose)||!Parts(target.actor,body)||!PrivateDraws(viewer,target,body,loose))return false;
    if(loose.primary&1u){
        if(!stockModelHide||!current())return false;
        __try{stockModelHide(target.prop,0,false);}__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
    return current()&&Parts(target.prop,loose)&&!(loose.primary&1u);
}
template<class Current> bool RestoreWornDraw(const Binding& viewer,const Binding& target,
        decltype(&WornPart) wornName,Current current,WornParts& known,decltype(&SetWorn) set=SetWorn){
    DrawParts loose{},body{};
    return HideLooseDraw(viewer,target,body,loose,current)&&
        PresentWorn(viewer,target,body,loose,true,current,known,wornName,set)&&
        current()&&Parts(target.prop,loose)&&!(loose.primary&1u);
}
// A streamed model may have been hidden while its asynchronous create event completed.
// Repair just the ordinary viewport after the native owner commit. Respect other channels.
template<class Current> bool PresentParts(const Binding& target,Current current,WornParts& known,decltype(&WornPart) wornName){
    if(!current())return false;
    DrawParts prop{},actor{};
    if(!Parts(target.prop,prop)||!Parts(target.actor,actor)||!PrivateDraws(ControllerOrProp(mem::Seat(0)),target,actor,prop)){
        ++unavailableDraw;return false;
    }
    if(!(actor.primary&actor.secondary&actor.available&prop.secondary&prop.available&1u))return false;
    const auto status=SubmittedPart(prop);
    if(status==DrawState::Hidden&&!(prop.primary&1u)&&current()){
        // Both updates belong to one presentation. Hide the worn surfaces first on a repair.
        if(!PresentWorn(ControllerOrProp(mem::Seat(0)),target,actor,prop,false,current,known,wornName))return false;
        __try{SetModel(target.prop,true,0);}__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
        ++repairedDraw;
        if(!Parts(target.prop,prop)||SubmittedPart(prop)!=DrawState::Visible)return false;
        ++confirmedDraw;return current();
    }
    if(status!=DrawState::Visible)return false;
    ++confirmedDraw;return PresentWorn(ControllerOrProp(mem::Seat(0)),target,actor,prop,false,current,known,wornName);
}
