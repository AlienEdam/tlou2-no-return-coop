#pragma once
#include "grapple_rescue_selection.hpp"
#include "guest_hit_owners.hpp"

namespace standalone::grapple_rescue {
using Actor=guest_combat::Actor;
struct Cast {
    std::array<Actor,3> actor{};
    std::array<Id,3> body{};
    bool operator==(const Cast&) const=default;
    Cast Resolved()const{
        auto c=*this;
        for(unsigned i=0;i<body.size();++i)c.body[i]=mem::Resolve(actor[i].handle);
        return c;
    }
    bool Bound(bool localVictim) const{
        if(!body[0]||!body[1]||!body[2]||body[0]==body[1]||body[0]==body[2]||body[1]==body[2])return false;
        if(!SameActor(mem::Seat(0),actor[localVictim?1:0].handle)||!SameActor(mem::Seat(1),actor[localVictim?0:1].handle))return false;
        for(unsigned i=0;i<body.size();++i)if(!actor[i].id||!actor[i].Matches(body[i]))return false;
        return true;
    }
    std::array<Id,3> Ids() const{return {actor[0].id,actor[1].id,actor[2].id};}
    std::array<unsigned,3> Gens() const{return {actor[0].handle.generation,actor[1].handle.generation,actor[2].handle.generation};}
};
// Holds can relocate, so keep only the two stock identity fields.
struct Struggle {
    Id move{};unsigned generation{};
    template<class Action> bool Matches(const Action& current)const{
        return current.instance&&move&&generation&&current.name==move&&current.generation==generation;
    }
};
inline bool SyncDefinition(Id def,const std::array<mem::Handle,4>& slots,mem::Handle helper,mem::Handle infected,const Move& move){
    Id name{},module{},track{},clip{};
    if(!def||!mem::Read(def,name)||name!=move.sync||!mem::Read(def+8,module)||
       module!=Symbol("buddy-melee-struggle-saves")||!SameActor(slots[0],helper)||!SameActor(slots[1],infected)||
       slots[2].slot||slots[2].generation||slots[3].slot||slots[3].generation)return false;
    for(unsigned i=0;i<2;++i)if(!mem::Read(def+0x68+i*8,track)||!mem::Read(track+0x20,clip)||clip!=move.clips[i*2])return false;
    return true;
}
struct NativeSync {Id scope{},through{};Attempt id{};Cast cast{};Family family{Family::Knife};bool reverse{};unsigned entryGeneration{};Id entryMove{};Struggle struggle{};
    // Only a verified witness move carries this identity. Keep the first
    // receipt directly, so repeated moves never build a chain.
    std::shared_ptr<const NativeSync> pauseOrigin{};
    Id Entry() const{return entryMove?entryMove:id.grab.Stock(family).entry;}
};
using RescueReceipt=std::shared_ptr<const NativeSync>;
inline RescueReceipt RescueOrigin(const RescueReceipt& r){return r&&r->pauseOrigin?r->pauseOrigin:r;}
inline std::atomic<RescueReceipt> nativeSync,observerSync;
// The stock saved-player event can arrive after visual handback. This receipt
// only authorizes its exact generated row, never movement or another intro.
inline std::atomic<std::shared_ptr<const NativeSync>> victimSync;
inline bool EndVictimIntro(Id scope,Id move,unsigned generation,Id helper,Id infected,Id removed){
    auto receipt=victimSync.load();
    return receipt&&receipt->scope==scope&&generation&&receipt->entryGeneration==generation&&
        receipt->Entry()==move&&removed==helper&&receipt->cast.actor[0].id==helper&&
        receipt->cast.actor[2].id==infected&&victimSync.compare_exchange_strong(receipt,{});
}

// Only a committed cooperative intro owns a victim. Stock may move the entry
// between its constructor and its event, so compare its generation and move.
inline Id VictimRowParameters(const NativeSync& owner,Id action,Id row,const char** failure=nullptr){
    const auto reject=[&](const char* why)->Id{if(failure)*failure=why;return 0;};
    unsigned generation{},count{};
    Id definition{},move{},module{},list{},rows{},parameters{};std::uint8_t type{};
    if(!owner.entryGeneration)return reject("committed intro generation missing");
    if(!action||!mem::Read(action+0x94,generation))return reject("intro generation unreadable");
    if(generation!=owner.entryGeneration)return reject("intro generation differs");
    if(!mem::Read(action+0xe90,definition)||!definition||!mem::Read(definition,move))return reject("intro definition unreadable");
    if(move!=owner.Entry())return reject("intro move differs");
    if(!mem::Read(definition+8,module)||module!=Symbol("buddy-melee-struggle-saves"))return reject("intro bank differs");
    if(!mem::Read(definition+0xb0,list)||!list||!mem::Read(list,count)||count<6||!mem::Read(list+8,rows)||!rows)
        return reject("authored event table unavailable");
    if(row!=rows+4*0x38)return reject("event is not the saved-player row");
    if(!mem::Read(row+0x10,type)||type!=109)return reject("saved-player event type differs");
    if(!mem::Read(row+0x28,parameters)||!parameters)return reject("saved-player parameters unavailable");
    return parameters;
}
inline const char* IntroCastGate(const NativeSync& owner,Id action,Id scope,bool allowHandback=false){
    if(owner.scope!=scope)return "source room changed";
    if(GetTickCount64()>owner.through)return "source reservation expired";
    const auto cast=owner.cast.Resolved();
    if(!cast.Bound(!owner.reverse))return "source seats or actor lives changed";
    std::array<mem::Handle,4> roles{};
    if(!mem::Read(action+0x1108,roles))return "intro participants unreadable";
    const bool vacant=!roles[0].slot&&!roles[0].generation;
    if(!(allowHandback&&vacant)&&!SameActor(roles[0],cast.actor[0].handle))return "intro helper slot differs";
    if(!SameActor(roles[1],cast.actor[2].handle))return "intro grabber slot differs";
    if(roles[2].slot||roles[2].generation||roles[3].slot||roles[3].generation)return "extra intro participant";
    return nullptr;
}
inline bool CurrentVictimCast(const NativeSync& owner,Id action,Id scope){return !IntroCastGate(owner,action,scope);}
inline const char* VictimSeats(const Cast& cast,bool localVictim);
// The stock row evaluates its actor-name program, then resolves that name
// before preparing the participant list. Only its caller-owned result changes.
inline void BindVictimSymbol(Id& name,Id function,const Id* arguments,Id scope){
    if(name!=Symbol("player")||!arguments)return;
    const auto owner=victimSync.load();
    if(!owner||owner->cast.actor[1].id==name)return;
    std::array<Id,2> source{};
    if(!mem::Read(reinterpret_cast<Id>(arguments+10),source))return;
    const auto parameters=VictimRowParameters(*owner,source[0],source[1]);
    Id program{};
    if(parameters&&function&&mem::Read(parameters+0x18,program)&&program==function&&
       !IntroCastGate(*owner,source[0],scope,true)&&victimSync.load()==owner)
        name=owner->cast.actor[1].id;
}

// Capture the authored target before stock searches for the continuation. Its
// selection can yield and the intro can move or hand off its participants.
struct VictimSource {Id move{},program{};unsigned generation{};};
inline VictimSource AuthoredVictim(const NativeSync& owner,Id action,Id row){
    const Id params=VictimRowParameters(owner,action,row);
    Id selection{},names{},move{},program{};unsigned count{};
    if(!params||IntroCastGate(owner,action,owner.scope,true)||!mem::Read(params,selection)||!selection||!mem::Read(selection+16,count)||count!=1||
       !mem::Read(selection+24,names)||!names||!mem::Read(names,move)||!move||
       !mem::Read(params+24,program)||!program)return {};
    return {move,program,owner.entryGeneration};
}
inline const char* VictimSeats(const Cast& cast,bool localVictim){
    if(!SameActor(mem::Seat(localVictim?0:1),cast.actor[1].handle))return "saved player seat changed";
    if(!SameActor(mem::Seat(localVictim?1:0),cast.actor[0].handle))return "helper seat changed";
    if(!cast.actor[1].Matches(mem::Resolve(cast.actor[1].handle)))return "saved player life changed";
    if(!cast.actor[2].Matches(mem::Resolve(cast.actor[2].handle)))return "grabber life changed";
    if(!cast.actor[0].Matches(mem::Resolve(cast.actor[0].handle)))return "helper life changed";
    return nullptr;
}
inline const char* VictimDescriptor(VictimCheck& c,const Cast& cast,Id expectedMove,void* args){
    c.expected=cast.actor[1].id;c.expectedGen=cast.actor[1].handle.generation;
    const Id descriptor=reinterpret_cast<Id>(args);
    Id def{},module{};std::array<mem::Handle,4> slots{};
    if(!descriptor||!mem::Read(descriptor,def)||!def)return "selected definition unavailable";
    if(!mem::Read(def,c.selected)||c.selected!=expectedMove)return "selected victim move differs";
    if(!mem::Read(def+8,module)||module!=Symbol("buddy-melee-struggle-saves"))return "selected victim bank differs";
    if(!mem::Read(descriptor+8,slots))return "selected participant list unreadable";
    c.performerGen=slots[0].generation;c.targetGen=slots[1].generation;
    if(const auto a=mem::Resolve(slots[0]))mem::Read(a+0xc0,c.performer);
    if(const auto b=mem::Resolve(slots[1]))mem::Read(b+0xc0,c.target);
    if(!SameActor(slots[1],cast.actor[2].handle))return "selected grabber differs";
    if(slots[2].slot||slots[2].generation||slots[3].slot||slots[3].generation)return "extra selected participant";
    if(!SameActor(slots[0],cast.actor[1].handle)){
        c.helperSelected=SameActor(slots[0],cast.actor[0].handle);
        return c.helperSelected?"helper selected for saved player":"selected saved player differs";
    }
    return nullptr;
}
inline VictimCheck VictimCommit(const NativeSync& owner,const VictimSource& source,void* args,Id scope){
    VictimCheck c{};
    if(owner.scope!=scope)c.gate="rescue room changed";
    else if(GetTickCount64()>owner.through)c.gate="rescue reservation expired";
    else if(!source.move||!source.generation||source.generation!=owner.entryGeneration)c.gate="authored victim event unverified";
    else if(!(c.gate=VictimSeats(owner.cast,!owner.reverse)))c.gate=VictimDescriptor(c,owner.cast,source.move,args);
    return c;
}
inline bool VictimCommitMatches(const NativeSync& owner,Id action,Id row,void* args,Id scope){
    return !VictimCommit(owner,AuthoredVictim(owner,action,row),args,scope).gate;
}
}
