#pragma once
#include "stun_watch.hpp"
#include "melee_trace.hpp"
#include "grab_record.hpp"
#include "rescue_turn.hpp"
#include "engaged_interrupt.hpp"
#include "human_melee_hooks.hpp"
#include "clicker_reaction.hpp"
#include "gunshot_trace.hpp"
#include "rescue_helper_trace.hpp"
#include "finisher_presentation.hpp"

namespace standalone::melee_trace {
// These bounded reads use only the live, pinned call's own input or result. A failed copy is missing evidence.
template<class T> inline bool Argument(U address,T& value) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    if(!address)return false;
#ifdef NR_TEST_ARGUMENT_READ
    NR_TEST_ARGUMENT_READ(address,sizeof(T));
#endif
    __try{std::memcpy(&value,reinterpret_cast<const void*>(address),sizeof(T));return true;}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return false;}
}
struct Handle {U slot;D generation,pad;};
inline int BoundHandle(const Handle& h){
    if(!h.slot||!h.generation)return -1;
    U actor{};if(!Argument(h.slot+8,actor))return -1;
    const int who=Subject(actor);if(who<0)return -1;
    const auto& b=bodies[who];
    return b.body.load()==actor&&b.generation.load()==h.generation?who:-1;
}
inline int SearchSubject(U params){
    if(!memory.load()||!params)return -1;
    U process{};if(Argument(params,process)){const int who=Subject(process);if(who>=0)return who;}
    for(const U offset:{0x180ULL,0x13f0ULL}){
        Handle h{};if(Argument(params+offset,h)){const int who=BoundHandle(h);if(who>=0)return who;}
    }
    return -1;
}
inline int SelectedSubject(U descriptor){
    if(!memory.load()||!descriptor)return -1;
    for(U off:{8ULL,24ULL}){
        Handle h{};if(Argument(descriptor+off,h)){const int who=BoundHandle(h);if(who>=0)return who;}
    }
    return -1;
}
inline void (*selectedFacing)(const Call&,U,U,U){};
inline void Chosen(const Call& c,U out){
    if(!c.id||!out)return;
    U definition{},move{};std::array<Handle,2> h{};
    if(Argument(out,definition)&&Argument(definition,move)&&Argument(out+8,h)){
        c.Data(Descriptor,move,definition,h[0].slot,h[1].slot,Pack(h[0].generation,h[1].generation),1);
        if(selectedFacing&&(c.tap==Commit||c.tap==AiCommit||c.tap==AutoCommit||c.tap==ScriptCommit)){
            ErrorState preserve;
            Charge cost(frames.load());
            selectedFacing(c,out,definition,move);
        }
    }
}
inline void SearchInputs(const Call& c,U params){
    if(!c.id||!params)return;
    U desired{},parent{};D mode{};
    if(Argument(params,parent)&&Argument(params+0x4a40,desired)&&Argument(params+0x4a58,mode))
        c.Data(Inputs,desired,parent,mode,params+0x40,params+0x12b0,1);
    D count{};if(!Argument(params+0x4a00,count)||count>4)return;
    for(D index=0;index<count;++index){
        const U row=params+0x40+U{index}*0x1270;Handle handle{};unsigned char role{};
        if(!Argument(row+0x140,handle)||!Argument(row+0x1260,role))continue;
        const auto subject=BoundHandle(handle);
        c.Data(Inputs,role,handle.slot,handle.generation,subject>=0?bodies[subject].id.load():0,row,static_cast<H>(20+index));
    }
}
template<Tap T> inline void* original{};
template<Tap T,class Fn> inline Fn Stock(){return reinterpret_cast<Fn>(original<T>);}
inline void ObserveController(const char* label,U ctl,const void* from,U a,U b,U result){
    ErrorState preserve;
    stun_observation::StockReturn(label,ctl,stun_observation::Caller(Word(from),native_join::native::game),a,b,result);
}
template<Tap T> inline unsigned char __fastcall PhysicalFind(void* params,void* out){
    if constexpr(T==AttackFind)if(observeHelperSearch)observeHelperSearch(params,out,false,false);
    Call c(T,Word(params),Word(out),0,0,_ReturnAddress(),SearchSubject(Word(params)));
    SearchInputs(c,Word(params));
    auto result=Stock<T,decltype(&PhysicalFind<T>)>()(params,out);
    if constexpr(T==AttackFind)if(observeHelperSearch)observeHelperSearch(params,out,true,result!=0);
    if constexpr(T==ManualFind||T==AttackFind){
        ErrorState preserve;
        if(stun_observation::Searching(GetTickCount64()))
            obs::Note(obs::Stock,"physical search","site paramsTag outputTag returned",
                {pins[T].rva,obs::Tag(Word(params)),obs::Tag(Word(out)),result});
    }
    if(result)Chosen(c,Word(out));
    return c.Result(result);
}
inline U __fastcall IntentHook(U ctl,U direction,U stick,U magnitude,U e,U f,U g,U flags,U i,U j,U k,U l){
    U actor{};int who=Subject(ctl);
    if(who<0&&Argument(ctl+0x118,actor))who=Subject(actor);
    Call c(Intent,ctl,direction,stick,magnitude,_ReturnAddress(),who);
    if(c.id){
        Charge cost(frames.load());
        for(const auto& input:std::array<std::pair<U,H>,3>{{{direction,H{1}},{stick,H{2}},{magnitude,H{3}}}}){
            std::array<U,2> vector{};if(Argument(input.first,vector))c.Data(Inputs,vector[0],vector[1],e,f,g,input.second+1);
        }
        unsigned char flag{};if(Argument(flags,flag))c.Data(Inputs,flag,i,j,k,l,5);
    }
    const auto result=Stock<Intent,decltype(&IntentHook)>()(ctl,direction,stick,magnitude,e,f,g,flags,i,j,k,l);
    ErrorState preserve;
    if(stun_observation::Searching(GetTickCount64()))
        obs::Note(obs::Stock,"melee intent","controllerTag returnRva resultLowByte",
            {obs::Tag(ctl),stun_observation::Caller(Word(_ReturnAddress()),native_join::native::game),result&255});
    return c.Result(result);
}
inline void HumanContact(U victim,U event,human_melee_trace::Probe hook,bool accepted=true){
    namespace hm=human_melee_trace;
    if(!hm::enabled.load(std::memory_order_relaxed))return;
    hm::ErrorGuard guard;Handle source{};U body{};D gen{};
    const bool watched=hm::journal.Watched(victim,false);
    hm::CountProbe(hook,hm::Verdict::Entered,watched);
    if(!accepted){hm::CountProbe(hook,hm::Verdict::StockDeclined,watched);return;}
    if(!victim||!event){hm::CountProbe(hook,hm::Verdict::Arguments,watched);return;}
    if(!Argument(event+8,source))hm::CountProbe(hook,hm::Verdict::SourceRead,watched);
    else if(!source.slot||!source.generation)hm::CountProbe(hook,hm::Verdict::SourceHandle,watched);
    else if(!Argument(source.slot+8,body)||!body||!Argument(body+0x94,gen))hm::CountProbe(hook,hm::Verdict::SourceRead,watched);
    else if(gen!=source.generation)hm::CountProbe(hook,hm::Verdict::SourceGeneration,watched);
    else hm::Contact(body,victim,hook,watched);
}
// Observe only a naturally executed stock alignment-channel query on this actor and clip.
inline U* __fastcall HumanChannelHook(U* out,U count,const U* args,void* context){
    namespace hm=human_melee_trace;
    const auto saved=GetLastError();std::array<U,6> a{};std::optional<hm::Record> row;
    bool watched=false;
    if(hm::enabled.load(std::memory_order_relaxed)){
        U entity{};
        if(count&&Argument(Word(args),entity)){
            row=hm::Active(entity,0,true);
            watched=row&&std::any_of(row->roles.begin(),row->roles.end(),[&](const hm::Role& r){return r.id==entity;});
            if(!watched)row.reset();
        }
        const auto countReason=[watched](hm::Verdict v){hm::CountProbe(hm::Probe::Channel,v,watched);};
        countReason(hm::Verdict::Entered);
        const auto reject=[&](hm::Verdict reason){countReason(reason);row.reset();};
        if(count!=a.size())reject(hm::Verdict::Arity);
        else if(!Argument(Word(args),a))reject(hm::Verdict::ArgumentRead);
        else if(a[4]!=0x509903bb65ac341eULL||a[5]!=0x05fed8d7a1d8cf89ULL)reject(hm::Verdict::Channels);
        else if(!row||a[0]!=entity)reject(hm::Verdict::NoAction);
        if(row){
            row->reference=hm::boundFrame(a[2]);row->locator.reset();row->actor=a[0];row->clip=a[1];
            row->phase=std::bit_cast<float>(static_cast<D>(a[3]));
            if(!std::isfinite(row->phase)||row->phase<0||row->phase>1){countReason(hm::Verdict::Phase);row.reset();}
        }
    }
    rescue_turn::Alignment observation;
    const bool observe=rescue_turn::enabled.load(std::memory_order_acquire)&&count==a.size()&&Argument(Word(args),a)&&
        a[4]==0x509903bb65ac341eULL&&a[5]==0x05fed8d7a1d8cf89ULL&&
        rescue_turn::Observe(observation,a[0],a[1],std::bit_cast<float>(static_cast<D>(a[3])),GetTickCount64());
    rescue_turn::Frame frameData{};
    if(observe&&a[2]&&Argument(a[2],frameData))observation.reference=frameData;
    SetLastError(saved);
    auto* result=Stock<ChannelLocator,decltype(&HumanChannelHook)>()(out,count,args,context);
    const auto after=GetLastError();
    if(observe){
        U address{};
        if(result==out&&out&&Argument(Word(out),address)&&address&&Argument(address,frameData))observation.aligned=frameData;
        rescue_turn::channels.Add(observation);
    }
    if(row){
        U frame{};
        if(result==out&&Argument(Word(out),frame))row->locator=hm::boundFrame(frame);
        const auto reason=!row->reference?hm::Verdict::NoReference:!row->locator?hm::Verdict::NoLocator:hm::Verdict::Recorded;
        row->event=hm::Event::Alignment;row->reason="stock ap-ref align channel";
        hm::CountProbe(hm::Probe::Channel,hm::Emit(*row)?reason:hm::Verdict::Unreadable,watched);
    }
    SetLastError(after);return result;
}
using ExactLookup=void*(__fastcall*)(void*,unsigned,U);
using TableLookup=U(__fastcall*)(U,void*,U);
inline ExactLookup exactLookup{};
inline TableLookup tableLookup{};
inline void StockResource(void* out,U clip){
    namespace hm=human_melee_trace;
    if(!hm::activeLookups.load(std::memory_order_relaxed))return;
    hm::ErrorGuard guard;
    auto* pending=const_cast<hm::Lookup*>(hm::lookups.Current());
    if(!pending||!pending->actor||!out||pending->output!=out)return;
    pending->resolved=clip;pending->asset=0;pending->result=0;pending->reason=hm::Verdict::Unreadable;
    U art{},data{},rig{},resource{},hierarchy{},bound{},actual{},again{};
    D expected{},actualHierarchy{};H frameCount{};
    if(!out||!Argument(Word(out)+16,art))return;
    pending->asset=art;
    if(!art){pending->result=1;pending->reason=hm::Verdict::AssetMissing;return;}
    if(!Argument(pending->actor+0x1c0,rig)||!rig||rig!=pending->rig||!Argument(rig+0x28,resource)||!resource||
       !Argument(resource+0x50,hierarchy)||!hierarchy||!Argument(rig+0xd8,bound)||bound!=hierarchy||
       !Argument(hierarchy+4,expected)||!expected||!Argument(art+0x18,actual)||!Argument(art+0x38,data)||!data||
       !Argument(data+4,actualHierarchy)||!Argument(data+0x22,frameCount))return;
    if(!Argument(pending->actor+0x1c0,again)||again!=rig||!Argument(rig+0x28,again)||again!=resource){
        pending->reason=hm::Verdict::AssetRig;return;
    }
    pending->reason=actual!=clip?hm::Verdict::AssetId:frameCount<2?hm::Verdict::AssetFrames:
                    expected!=actualHierarchy?hm::Verdict::AssetHierarchy:hm::Verdict::Recorded;
    // A natural cross-rig lookup can retarget elsewhere; this call alone cannot prove its drawable map.
    pending->result=pending->reason==hm::Verdict::Recorded?2u:pending->reason==hm::Verdict::AssetHierarchy?0u:1u;
}
inline void* __fastcall ExactLookupHook(void* out,unsigned skeleton,U clip){
    auto result=exactLookup(out,skeleton,clip);if(result==out)StockResource(out,clip);return result;
}
inline U __fastcall TableLookupHook(U table,void* out,U clip){
    auto result=tableLookup(table,out,clip);if(result==Word(out))StockResource(out,clip);return result;
}
using RoleLookup=void*(__fastcall*)(U,void*,U);
inline RoleLookup roleLookup{};
inline void* __fastcall RoleLookupHook(U animation,void* out,U requested){
    namespace hm=human_melee_trace;
    const auto incoming=GetLastError();
    auto* p=hm::activeLookups.load(std::memory_order_relaxed)?const_cast<hm::Lookup*>(hm::lookups.Current()):nullptr;
    const bool observed=hm::enabled.load(std::memory_order_relaxed);
    if(observed)hm::CountProbe(hm::Probe::Asset,hm::Verdict::Entered);
    void* prior=p?p->output:nullptr;
    const bool matches=p&&p->actor&&out&&p->clip==requested;
    if(p)p->output=matches?out:nullptr;
    SetLastError(incoming);
    auto* result=roleLookup(animation,out,requested);
    const auto after=GetLastError();
    if(p)p->output=prior;
    U finalAsset{};
    if(matches&&(result!=out||!Argument(Word(out)+16,finalAsset)||finalAsset!=p->asset)){
        p->result=0;p->resolved=0;p->reason=hm::Verdict::Output;
    }
    if(observed)hm::CountProbe(hm::Probe::Asset,!p?hm::Verdict::NoAction:!matches?hm::Verdict::Track:
        p->reason);
    SetLastError(after);return result;
}
inline U __fastcall BeginHook(U row,U out,U actor,U def,U track,U layer,U reference,float blend,U params,U extra){
    const auto incoming=GetLastError();
    namespace hm=human_melee_trace;
    rescue_alignment::helper::Begin(row,actor,def,track,reference,blend);
    U action{},clip{},expected{},name{},cached{};
    const bool on=hm::enabled.load(std::memory_order_relaxed);
    if(on&&row)Argument(row+0x10,action);
    int who=Subject(actor);
    Call c(AnimBegin,row,out,actor,def,_ReturnAddress(),who);
    c.Data(Layer,layer,track,reference,Bits(blend),params); // Preserve the original binary trace layout.
    auto note=on&&action?hm::Active(actor,action):std::nullopt;
    const bool watched=on&&((note&&std::any_of(note->roles.begin(),note->roles.end(),
        [&](const hm::Role& r){return r.actor==actor;}))||hm::journal.Watched(actor,false));
    const auto countBegin=[watched](hm::Verdict v){hm::CountProbe(hm::Probe::Begin,v,watched);};
    unsigned role{};
    if(on){
        countBegin(hm::Verdict::Entered);
        if(!note)countBegin(action?hm::Verdict::NoAction:hm::Verdict::Arguments);
        else{
            role=note->roles[0].actor==actor?0u:1u;
            std::array<Handle,4> cast{};
            D processRole{};
            if(note->roles[role].actor!=actor||!Argument(row+0x20,processRole)||processRole!=role||
               !def||!track||!Argument(def,name)||name!=note->move||
               !Argument(action+0xe90,cached)||cached!=def||!Argument(action+0x1108,cast)||
               cast[0].slot!=note->roles[0].slot||cast[0].generation!=note->roles[0].generation||
               cast[1].slot!=note->roles[1].slot||cast[1].generation!=note->roles[1].generation||
               cast[2].slot||cast[2].generation||cast[3].slot||cast[3].generation||
               !hm::RoleTrack(def,role,[](U at,auto& v){return Argument(at,v);},expected)||track!=expected||
               !Argument(track+0x20,clip)||!clip){
                note.reset();countBegin(hm::Verdict::Track);
            }
        }
    }
    if(note&&reference>=0x10000&&reference<=0x00007fffffffffffULL-0x50&&!(reference&7)){
        const float yaw=paired_facing::WorldInput(reference,[](U at,auto& v){return Argument(at,v);});
        if(std::isfinite(yaw))note->beginReferenceYaw=yaw;
    }
    hm::Lookup lookup{note?actor:0,clip};
    if(note)lookup.rig=note->roles[role].rig;
    const bool scope=note||hm::activeLookups.load(std::memory_order_relaxed);
    const auto* prior=scope?hm::lookups.Current():nullptr;
    if(scope){hm::lookups.Set(&lookup);++hm::activeLookups;if(hm::lookups.Current()!=&lookup){if(note)hm::journal.Lost(hm::BindingLost,hm::ActionEvidence,note->life,note->call);else hm::journal.Lost(hm::BindingLost,hm::ActionEvidence);}}
    SetLastError(incoming);
    const U result=Stock<AnimBegin,decltype(&BeginHook)>()(row,out,actor,def,track,layer,reference,blend,params,extra);
    {
        hm::ErrorGuard guard;
        if(scope){hm::lookups.Set(prior);--hm::activeLookups;}
        if(note){
            note->event=hm::Event::Clip;note->actor=actor;note->result=action;note->clip=clip;
            D ticket{};
            const bool haveOutput=out&&result==out&&Argument(out,ticket);
            note->begin={track,layer,def,ticket,lookup.resolved,role,reference!=0};
            note->roles[role].resource=lookup.result;
            const bool began=haveOutput&&ticket&&ticket!=UINT32_MAX;
            note->reason=began?"stock animation begin returned":"stock animation begin declined";
            countBegin(!hm::Emit(*note)?hm::Verdict::Unreadable:
                !haveOutput?hm::Verdict::Output:began?hm::Verdict::Recorded:hm::Verdict::StockDeclined);
        }
    }
    if(grab_record::journal.mask.load()){
        ErrorState keep;U actual{},symbol{};D ticket{};
        if(row&&Argument(row+0x10,actual)&&track&&Argument(track+0x20,symbol)){
            const bool began=out&&result==out&&Argument(out,ticket)&&ticket&&ticket!=UINT32_MAX;
            for(bool owner:{false,true}){
                const auto w=grab_record::journal.Current(owner);
                for(unsigned i=0;w.record&&i<2;++i)if(w.bodies[i]==actor&&w.clips[i]==symbol){
                    grab_record::Event e{"clip begin",began?"stock started":"stock refused"};
                    e.role=i;e.clip=began;e.actions[i]=grab_record::Read(actual);grab_record::journal.Note(w,e);
                }
            }
        }
    }
    return c.Result(result);
}
inline void PublishedController(U action,U controller,bool player,U caller=0,U result=0){
    namespace hm=human_melee_trace;
    if(!hm::enabled.load(std::memory_order_relaxed))return;
    hm::ErrorGuard guard;
    const auto hook=player?hm::Probe::PlayerBind:hm::Probe::Start;
    hm::CountProbe(hook,hm::Verdict::Entered);
    Handle first{};U actor{};D gen{};
    if(!action||!Argument(action+0x1108,first)||!first.slot||!first.generation||
       !Argument(first.slot+8,actor)||!actor||!Argument(actor+0x94,gen)||gen!=first.generation){
        hm::CountProbe(hook,hm::Verdict::SourceHandle);return;
    }
    auto row=hm::Active(actor,action);
    if(!row){hm::CountProbe(hook,hm::Verdict::NoAction);return;}
    const auto prior=*row;row->result=action;
    const unsigned i=player?row->playerRole:1-row->playerRole;
    if(!hm::snapshot(*row)||!row->resultGeneration||(prior.result&&prior.resultGeneration!=row->resultGeneration)||
       !std::equal(row->roles.begin(),row->roles.end(),prior.roles.begin(),[](const hm::Role& a,const hm::Role& b){
           return a.rig&&a.model&&a.rig==b.rig&&a.model==b.model;
       })){
        if(const auto reason=hm::journal.ended(prior)){
            hm::CountProbe(hook,hm::Verdict::Ended);hm::journal.Closed(prior,reason);
        }else{
            hm::CountProbe(hook,hm::Verdict::Unreadable);
            hm::journal.Lost(hm::BindingLost,hm::ActionEvidence,prior.life,prior.call,0,0,hm::ClassOf(prior));
        }
        return;
    }
    const auto& r=row->roles[i];
    if(!r.slotKnown){
        hm::CountProbe(hook,hm::Verdict::Unreadable);
        hm::journal.Lost(hm::BindingLost,hm::ActionEvidence,prior.life,prior.call,0,0,hm::ClassOf(prior));return;
    }
    if(!r.ordered||!r.controller||(controller&&controller!=r.controller)||r.allocation!=action||
       r.allocationGeneration!=row->resultGeneration||r.move!=row->move){
        hm::CountProbe(hook,r.allocation?hm::Verdict::OtherAction:hm::Verdict::EmptyRole);return;
    }
    row->event=hm::Event::RoleBound;row->actor=r.actor;row->us=hm::micros();
    row->reason=player?"stock player controller published handle":"stock NPC controller start returned";
    hm::journal.Note(*row);hm::CountProbe(hook,hm::Verdict::Recorded);
    if(!player&&wd::Enabled())wd::BeginMelee(*row,controller,caller,result,GetTickCount64());
}
using DefinitionGetter=U(__fastcall*)(U);
inline DefinitionGetter playerBoundDefinition{};
inline U __fastcall PlayerBoundDefinitionHook(U action){
    const U result=playerBoundDefinition(action);
    grab_record::Controller(action,0,"player published",result!=0);
    PublishedController(action,0,true);
    return result;
}
inline U __fastcall StartHook(U ctl,U action,U row){
    Call c(ControllerStart,ctl,action,row,0,_ReturnAddress(),Subject(action));
    const U result=Stock<ControllerStart,decltype(&StartHook)>()(ctl,action,row);
    ObserveController("controller start",ctl,_ReturnAddress(),obs::Tag(action),obs::Tag(row),result&255);
    U body{};
    if(grab_record::journal.mask.load()){
        ErrorState keep;Argument(ctl+8,body);
        grab_record::Controller(action,1,"NPC start",result,body);
    }
    U caller{};
    if(wd::Enabled()){
        ErrorState keep;
        wd::RetireMelee(ctl);
        caller=stun_observation::Caller(Word(_ReturnAddress()),native_join::native::game);
    }
    PublishedController(action,ctl,false,caller,result&255);
    return c.Result(result);
}
inline U __fastcall EndHook(U ctl,unsigned char reason){
    Handle h{};U proc{};int who=Subject(ctl);
    if(who<0&&Argument(ctl+0x18,h)&&h.slot&&h.generation){
        if(Argument(h.slot+8,proc))for(int i=0;i<3;++i)
            if(bodies[i].action.load()==proc&&bodies[i].actionGen.load()==h.generation&&Subject(proc)==i){who=i;break;}
    }
    Call c(ControllerEnd,ctl,reason,0,0,_ReturnAddress(),who);
    const auto saved=GetLastError();
    U body{};
    if(grab_record::journal.mask.load()){
        native_join::native::Handle action{};
        if(ctl&&Argument(ctl+8,body)&&Argument(ctl+0x18,action))
            grab_record::Controller(native_join::native::Resolve(action),1,"NPC end reason",reason,body);
    }
    // A lookup can report a retired generation and return no row. Keep
    // that distinction without repeating its native identity checks.
    bool retired{},addressOnly{};
    auto ending=human_melee_trace::Active(ctl,0,false,&retired,&addressOnly);
    auto* link=wd::Enabled()?wd::MeleeLink(ctl):nullptr;
    if(link&&!wd::MatchingRelease(*link,ctl,h.slot,h.generation,proc,ending?&*ending:nullptr,retired,addressOnly)){
        link->meleeController=0;link=nullptr;
    }
    if(ending){ending->event=human_melee_trace::Event::Release;ending->actor=ctl;ending->reason="stock controller release";}
    SetLastError(saved);
    const U result=Stock<ControllerEnd,decltype(&EndHook)>()(ctl,reason);
    ObserveController("controller end",ctl,_ReturnAddress(),reason,0,result&255);
    history_log::Keep(history_log::Bite,"controller end","controllerTag slotTag allocation caller reason result",
        {obs::Tag(ctl),obs::Tag(h.slot),h.generation,stun_observation::Caller(Word(_ReturnAddress()),native_join::native::game),reason,result&255});
    if(ending){
        human_melee_trace::ErrorGuard guard;
        const bool verified=human_melee_trace::Emit(*ending);
        if(link&&(!verified||!wd::SameMeleeLife(*link,*ending,ctl)||
                  ending->resultGeneration!=link->events[wd::MeleeStart].result.values[7])){
            link->meleeController=0;link=nullptr;
        }
    }
    if(link){ErrorState keep;wd::EndMelee(link,ctl,
        stun_observation::Caller(Word(_ReturnAddress()),native_join::native::game),reason,result&255,GetTickCount64());}
    return c.Result(result);
}
inline void __fastcall RadiusHook(U action,U event,U target,float radius,float height){
    Call c(Radius,action,event,target,Bits(radius,height),_ReturnAddress());
    Stock<Radius,decltype(&RadiusHook)>()(action,event,target,radius,height);
}
inline unsigned char TraceHitSelection(clicker_reaction::Sample* sample,U ctl,U event,U outA,U outB){
    using TakeHitFn=unsigned char(__fastcall*)(U,U,U,U);
    auto* prior=clicker_reaction::observing.Set(sample);
    __try{return Stock<TakeHit,TakeHitFn>()(ctl,event,outA,outB);}
    __finally{clicker_reaction::observing.Set(prior);}
}
// The fields the stock wound list is filtered by. A knee shot found its own wound on
// the shooter's PC and never on the other one, so both sides record what they had.
inline void NoteWoundInput(U body,U event){
    std::uint32_t kind{},count{},ratio{},item{},parts{};
    std::uint64_t flags{},bytes{},source{};
    if(!Argument(event+0x10,kind)||!Argument(event+0x60,flags)||!Argument(event+0x80,bytes)||!Argument(event+0x88,count)||
       !Argument(event+0x8c,ratio)||!Argument(event+0x48,item)||!Argument(event+0x4c,parts)||!Argument(event,source))return;
    obs::Note(obs::Knee,"wound input","bodyTag eventTag sourceTag kind flags bytes80 count88 ratioBits8c word48 word4c",
        {obs::Tag(body),obs::Tag(event),obs::Tag(source),kind,flags,bytes,count,ratio,item,parts});
}
inline unsigned char __fastcall HitHook(U ctl,U event,U outA,U outB){
    const auto* from=_ReturnAddress();
    Call c(TakeHit,ctl,event,outA,outB,from);
    auto* const window=wd::Enter(ctl);
    const auto caller=stun_observation::Caller(Word(from),native_join::native::game);
    bool suppress=false;
    if(engaged::reactionGate){ErrorState preserve;suppress=engaged::reactionGate(ctl,event);}
    // Stock accepts a missing reaction event, clears its scratch selection,
    // releases the controller lock, and returns false without starting an action.
    if(suppress){
        ErrorState preserve;
        auto* observed=clicker_reaction::thrownContact.Get();
        U body{};
        if(observed&&observed->fiber==Word(GetCurrentFiber())&&ctl&&Argument(ctl+8,body)&&body==observed->body)
            observed->suppressed=true;
    }
    if(suppress){
        const auto result=Stock<TakeHit,decltype(&HitHook)>()(ctl,0,outA,outB);
        ObserveController("take hit",ctl,from,0,1,result);
        if(window){ErrorState keep;wd::HitReturn(window,0,ctl,caller,0,false,true,result,GetTickCount64());}
        return c.Result(result);
    }
    auto* w=clicker_reaction::observing.Get();U body{};
    auto* thrown=clicker_reaction::thrownContact.Get();
    const auto* shot=gunshot_trace::active.Get();
    const bool watchFinisher=finisher_presentation::ownsDeath&&finisher_presentation::watchHitReaction;
    const bool haveActor=(w||thrown||shot||watchFinisher)&&ctl&&Argument(ctl+8,body);
    const auto finisher=haveActor&&watchFinisher?finisher_presentation::watchHitReaction(body):finisher_presentation::Entry{};
    const bool tracing=haveActor&&shot&&shot->victim==body;
    clicker_reaction::Sample passive{};
    const bool impact=haveActor&&thrown&&thrown->body==body&&thrown->fiber==Word(GetCurrentFiber());
    // Preserve an active health observation while sampling a diagnostic-only contact.
    if(impact&&(!thrown->diagnosticOnly||!w||w->body!=body||w->fiber!=thrown->fiber))w=thrown;
    const bool needsSample=(tracing||finisher.wire)&&(!w||w->body!=body||w->fiber!=Word(GetCurrentFiber()));
    if(needsSample){passive.body=body;passive.fiber=Word(GetCurrentFiber());w=&passive;}
    const bool scoped=haveActor&&w&&w->fiber==Word(GetCurrentFiber())&&body==w->body;
    if(scoped){w->onset=GetTickCount64();w->controller=ctl;w->descriptor=w->symbol=0;w->committed=false;}
    if(scoped)NoteWoundInput(body,event);
    const auto priorChoices=scoped?w->choices.calls:0;
    const auto answer=(needsSample||impact)?TraceHitSelection(w,ctl,event,outA,outB):Stock<TakeHit,decltype(&HitHook)>()(ctl,event,outA,outB);
    ObserveController("take hit",ctl,from,obs::Tag(event),0,answer);
    const auto saved=GetLastError();
    if(human_melee_trace::enabled.load(std::memory_order_relaxed)){
        namespace hm=human_melee_trace;
        U receiver{};
        if(ctl)Argument(ctl+8,receiver);
        HumanContact(receiver,event,hm::Probe::TakeHit,answer!=0);
    }
    U committed{},symbol{};
    const bool descriptorRead=scoped&&w->controller==ctl&&w->descriptor&&Argument(ctl+0x758,committed);
    if(descriptorRead&&committed==w->descriptor&&Argument(committed,symbol)&&symbol==w->symbol)w->committed=true;
    if(scoped&&w->controller==ctl&&wd::Enabled()){
        // Stage the enclosing answer independently of the selected row.
        // The ledger publishes this evidence only for the matching contact.
        auto& choices=w->choices;
        choices.answered=true;choices.returned=answer;choices.actualTag=obs::Tag(committed);
        choices.descriptorRead=descriptorRead;choices.hitCaller=caller;choices.eventTag=obs::Tag(event);
    }
    if(window){
        const auto now=GetTickCount64();
        wd::HitReturn(window,haveActor?body:0,ctl,caller,committed,descriptorRead,false,answer,now);
        // Selection can happen under the controller lock. Only use the
        // completed enclosing call, never the stock list or its row addresses.
        if(scoped&&w->controller==ctl&&body==window->boundBody&&w->choices.calls>priorChoices){
            const auto& choices=w->choices;
            const auto& last=choices.rows[(std::min)(size_t(choices.calls),choices.rows.size())-1];
            wd::ChooserReturn(window,ctl,last,now);
        }
    }
    if(scoped)obs::Note(obs::Control,"wound commit","bodyTag controllerTag eventTag selectedTag actualTag symbol actualSymbol committed answer trace",
        {obs::Tag(body),obs::Tag(ctl),obs::Tag(event),obs::Tag(w->descriptor),obs::Tag(committed),w->symbol,symbol,w->committed,answer,tracing?shot->token:0});
    if(impact&&thrown->diagnosticOnly&&scoped&&w!=thrown){*thrown=*w;thrown->diagnosticOnly=true;}
    if(finisher.wire&&scoped&&w->committed)finisher_presentation::ledger.Reaction(finisher);
    if(tracing){
        gunshot_trace::journal.Note(shot->token,w->committed?"reaction committed":"reaction without a committed clip",w->symbol);
        if(w->committed)gunshot_trace::journal.Selected(shot->token,ctl,w->descriptor,w->symbol,GetTickCount64());
    }
    SetLastError(saved);
    return c.Result(answer);
}
inline unsigned __fastcall SelectHook(U ctl,U rows,unsigned count,U hit){
    Call c(Reaction,ctl,rows,count,hit,_ReturnAddress());
    const auto selected=Stock<Reaction,decltype(&SelectHook)>()(ctl,rows,count,hit);
    ObserveController("reaction",ctl,_ReturnAddress(),obs::Tag(hit),count,selected);
    auto* w=clicker_reaction::observing.Get();
    if(w&&w->fiber==Word(GetCurrentFiber())&&w->controller==ctl&&w->onset){
        w->index=selected;w->candidates=count;
        U body{},descriptor{},symbol{};
        if(selected!=0xffff&&selected<count&&count<=65535&&rows&&Argument(ctl+8,body)&&body==w->body&&
           Argument(rows+128ULL*selected+8,descriptor)&&descriptor&&Argument(descriptor,symbol)){
            w->descriptor=descriptor;w->symbol=symbol;w->selectedQpc=Now();
        }else descriptor=symbol=0;
        w->choices.Add(count,selected,symbol,descriptor,stun_observation::Caller(Word(_ReturnAddress()),native_join::native::game));
    }
    if(w&&w->controller==ctl&&w->onset)obs::Note(obs::Control,"wound selection","bodyTag controllerTag hitTag rowsTag count index descriptorTag clip hasImpact xBits yBits zBits",
        {obs::Tag(w->body),obs::Tag(ctl),obs::Tag(hit),obs::Tag(rows),count,selected,obs::Tag(w->descriptor),w->symbol,
         w->hasImpact,w->impactLocal[0],w->impactLocal[1],w->impactLocal[2]});
    return c.Result(selected);
}
inline U* __fastcall MashHook(U* out,U count,const U* args,void* context){
    const int physical=bodies[0].body.load()&&bodies[0].scope.load()==currentScope.load()?0:-1;
    Call c(Mash,Word(out),count,Word(args),Word(context),_ReturnAddress(),physical);
    auto result=Stock<Mash,decltype(&MashHook)>()(out,count,args,context);
    U answer{};if(c.id&&result==out&&Argument(Word(result),answer))c.Data(Detail,answer,0,0,0,0,1);
    return c.Result(result);
}
}
