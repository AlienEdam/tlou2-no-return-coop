#pragma once
#include "rescue_sync_route.hpp"
#include "partner_grab_prompt.hpp"
#include "../src/rescue_event_native.hpp"

namespace rescue_event_tests {
using namespace rescue_condition_tests;
using rescue_route_tests::Require;
namespace native=standalone::rescue_event_native;
namespace pins=standalone::retail::rescue_capture;

struct RecordedCall {unsigned pc{},count{};std::array<W,6> args{};W result{};};
struct Replay {
    std::vector<RecordedCall> calls;
    unsigned used{};bool victimDead{},correctedStruggle{};
};
inline rc::Value Recorded(void* data,const rescue_condition_tests::Script&,unsigned pc,W name,const Args& args,unsigned count,W){
    if(name==g::Symbol("new-boxed-value")||name==g::Symbol("do-melee-log"))return 0;
    auto& r=*static_cast<Replay*>(data);
    if(r.correctedStruggle&&r.used==r.calls.size())return {};
    Require(r.used<r.calls.size(),"unrecorded stock dependency");
    const auto& call=r.calls[r.used++];
    Require(call.pc==pc&&count==call.count,"unexpected stock operand order");
    for(unsigned i=0;i<count;++i){
        // The look-at call's scalar inputs consume the low word of the VM register.
        const W mask=pc==132&&i>=2?UINT32_MAX:UINT64_MAX;
        Require((call.args[i]&mask)==(args[i]&mask),"recorded operand differs from stock call");
    }
    if(r.correctedStruggle&&name==g::Symbol("character-in-struggle?"))return W{1};
    return r.victimDead&&pc==56?W{1}:call.result;
}
template<class T> T StockField(const Blob& b,W offset);
inline void ReplayArchive(const Blob& blob,const Blob& dependencies,std::istream& in,bool numberedCohort=true){
    rescue_condition_tests::Script character(dependencies,0x28980),weapon(dependencies,0x433e8);
    W ticket{},press{},move{},victim{},gen{},answer{};unsigned expected{},count{},rows{},angles{},struggles{};
    const auto prior=g::stockDebugFailure;g::stockDebugFailure=&Debug;
    while(in>>ticket>>press>>move>>victim>>gen>>expected>>answer>>count){
        unsigned rootOffset=0x18368;
        if(numberedCohort){
            Require(ticket==4+rows&&move==g::Symbol("buddy-m-fists-struggle-save-open-inf"),"archive cohort identity");
        }else{
            rootOffset=0;
            for(unsigned i=0;i<StockField<unsigned>(blob,20);++i){
                const W entry=40+24ull*i;
                if(StockField<W>(blob,entry)!=move)continue;
                const auto definition=StockField<W>(blob,entry+16);
                const auto list=StockField<W>(blob,definition+0x80);
                Require(StockField<unsigned>(blob,list)==1,"expected one authored rescue predicate");
                const auto items=StockField<W>(blob,list+8);
                const auto offset=StockField<W>(blob,items);
                Require(offset&&offset<blob.size()&&blob.size()-offset>=80,"invalid rescue predicate header");
                rootOffset=static_cast<unsigned>(offset);break;
            }
            Require(rootOffset!=0,"unknown archived rescue entry");
        }
        Require(press&&count&&count<=32,"invalid rescue press operands");
        rescue_condition_tests::Script root(blob,rootOffset);
        Args args{};for(auto& arg:args)in>>arg;
        std::array<W,2> recordedWord{};
        if(!numberedCohort){
            std::string tail;std::getline(in,tail);
            std::istringstream fields(tail);
            if(!(fields>>std::ws).eof()){
                Require(bool(fields>>recordedWord[0]>>recordedWord[1])&&recordedWord[0]&&
                        (fields>>std::ws).eof(),"invalid archived definition field");
            }
        }
        Replay replay{};
        for(unsigned i=0;i<count;++i){
            RecordedCall call{};in>>call.pc>>call.count;
            Require(call.count<=call.args.size(),"archive operand count");
            for(unsigned j=0;j<call.count;++j)in>>call.args[j];
            in>>call.result;replay.calls.push_back(call);
        }
        Require(in.good(),"incomplete archived operands");
        Context c{root,character,weapon,0};c.external=&Recorded;c.data=&replay;c.recordedWord=recordedWord;current=&c;
        rc::Frame f{};f.fn=root.Id();f.definition=args[0];f.obs.actors[0].actor=args[1];f.obs.actors[1].actor=args[2];
        f.obs.struggle.victim=victim;f.obs.struggle.generation=gen;
        if(!numberedCohort){
            f.reference.seed.ids={args[1],victim,args[2]};f.reference.seed.host=true;
            f.reference.seed.sample=[](standalone::rescue_reference::Row&){};
        }
        auto* ptr=&f;rc::frames.Set(&ptr);
        const auto result=Execute(c,root,args);rc::frames.Set(nullptr);current=nullptr;
        if(!numberedCohort){
            rc::FinishReference(f);const auto& r=f.reference;
            if(expected==1353)Require(r.pc==401&&r.first.argument==args[2]&&r.first.result==0&&r.mode==2&&
                !r.second.reached&&!r.apReached&&!r.cacheReached&&!r.type,"wall failure before AP query");
            if(!expected)Require(r.pc==387&&!r.first.reached&&!r.apReached&&r.reference==1,"open locator control");
        }
        Require(result==answer&&bool(result)==!expected&&c.stockLine==expected&&c.failures==unsigned(expected!=0)&&replay.used==count,"archived stock refusal mismatch");
        Require(f.obs.rootMatched&&f.obs.line==expected&&f.obs.struggle.asked==(!expected||expected>=1351),"archive recorder attributed wrong condition");
        if(expected==1351){
            if(!numberedCohort){
                replay.correctedStruggle=true;
                for(unsigned later:{1353u,1379u,1381u,1383u,0u}){
                    replay.used=0;c.fail=later;c.stockLine=0;c.failures=0;current=&c;
                    const auto observed=Execute(c,root,args);current=nullptr;
                    Require(bool(observed)==!later&&c.stockLine==later&&replay.used==count,"corrected victim replay downstream condition");
                }
                replay.correctedStruggle=false;c.fail=0;
            }
            replay.used=0;replay.victimDead=true;c.stockLine=0;c.failures=0;current=&c;
            const auto dead=Execute(c,root,args);current=nullptr;
            Require(!dead&&c.stockLine==1324&&c.failures==1&&replay.used==1,"dead victim refused before geometry");
        }
        angles+=expected==1326;struggles+=expected==1351;++rows;
    }
    g::stockDebugFailure=prior;
    Require(in.eof()&&rows&&(!numberedCohort||(rows==16&&angles==10&&struggles==6)),"full rescue cohort required");
}

// External world services for the isolated retail event getter and row scanner.
struct World {
    std::array<W,0x100/8> body{},moved{},infected{};
    std::array<W,2> slot{};
    std::array<W,0xeb0/8> actorVtable{},action{};
    std::array<W,0xc0/8> definition{};std::array<W,0xd0/8> trackVtable{};
    std::array<W,2> track{},list{};
    std::array<std::uint8_t,3*0x38> events{};
    bool resolved=true,typed=true,hasAction=true,hasTrack=true,hasDef=true,eligible=true,endDuring=false;
    unsigned lookups{},eventKind{218};bool argumentsValid{},resolvePartner{},helperHasAction{};
};
inline World* world{};
inline W Ptr(const void* v){return reinterpret_cast<W>(v);}
inline W Nop(){return 0;}
inline void InitArguments(const W** reader,W count,const W* args,void*){
    *reader=args;
    world->argumentsValid=args&&count==3&&args[0]==g::Symbol("player")&&args[1]==world->eventKind&&!args[2];
}
inline W ResolveArg(const W** reader,unsigned,unsigned){
    ++world->lookups;
    return world->resolved&&(*reader)[0]==g::Symbol("player")?(world->resolvePartner?reinterpret_cast<W>(world->moved.data()):world->slot[1]):0;
}
inline W Convert(W body){return world->typed?body:0;}
inline unsigned Kind(const W** reader,unsigned){return static_cast<unsigned>((*reader)[1]);}
inline void Filter(const W** reader,W* value,unsigned){*value=(*reader)[2];}
inline W GetAction(W body){return world->hasAction&&(world->helperHasAction||!world->resolvePartner||body!=Ptr(world->moved.data()))?Ptr(world->action.data()):0;}
inline W Track(W){return world->hasTrack?Ptr(world->track.data()):0;}
inline W Definition(W){return world->hasDef?Ptr(world->definition.data()):0;}
inline float FirstClock(W){return .25f;}
inline float SecondClock(W){return .5f;}
inline float ThirdClock(W){return 1.f;}
inline bool Eligible(W,int,W,float){
    if(world->endDuring)++reinterpret_cast<unsigned char*>(world->action.data())[0x94];
    SetLastError(713);return world->eligible;
}
inline void PutRole(World& s,W id,unsigned gen){
    s.body[0]=Ptr(s.actorVtable.data());s.body[0xc0/8]=id;
    std::memcpy(reinterpret_cast<char*>(s.body.data())+0x94,&gen,sizeof(gen));
    s.slot[1]=Ptr(s.body.data());s.body[0x80/8]=Ptr(s.slot.data());
}
using Getter=W*(__fastcall*)(W*,W,const W*,void*);
struct Probe {Getter getter;};
inline rc::Value Event(void* raw,const rescue_condition_tests::Script&,unsigned,W name,const Args& args,unsigned n,W){
    if(name!=g::Symbol("character-melee-event-active?"))return {};
    auto& p=*static_cast<Probe*>(raw);
    W out=UINT64_MAX;Require(p.getter(&out,n,args.data(),nullptr)==&out,"stock event output slot");
    return out;
}
template<class T> T StockField(const Blob& b,W offset){
    Require(offset<=b.size()&&sizeof(T)<=b.size()-offset,"infected move field outside archived data");
    T value{};std::memcpy(&value,b.data()+offset,sizeof(value));return value;
}
struct StockRow {
    std::array<std::uint8_t,0x38> row{};
    std::array<std::uint8_t,8> timing{},excludedControl{};
};
inline StockRow OpenStruggleRow(const Blob& b){
    const auto count=StockField<unsigned>(b,20);
    for(unsigned i=0;i<count;++i){
        const W entry=40+24ull*i;
        if(StockField<W>(b,entry)!=g::Symbol("npc-infected-standing-struggle"))continue;
        const auto def=StockField<W>(b,entry+16),list=StockField<W>(b,def+0xb0),rows=StockField<W>(b,list+8);
        Require(StockField<unsigned>(b,list)==85,"standing grab event count");
        StockRow out{};
        const auto row=rows+15*0x38;
        out.row=StockField<decltype(out.row)>(b,row);
        out.timing=StockField<decltype(out.timing)>(b,StockField<W>(b,row+8));
        out.excludedControl=StockField<decltype(out.timing)>(b,StockField<W>(b,rows+8));
        Require(out.row[0x10]==218&&out.timing[4]==0&&out.excludedControl[4]==3,"authored event and clock control");
        return out;
    }
    throw std::runtime_error("archived standing grab definition missing");
}
inline void Native(const Blob& dependencies,const StockRow& authored){
    namespace mem=native_join::native;
    rescue_route_tests::Image image;
    for(auto p:pins::EventPrograms)image.Copy(static_cast<unsigned>(p.rva),p.size);
    // The archived getter, row scan and time check all execute. The clocks and
    // the final gameplay eligibility service are controlled by the fixture.
    image.Copy(0xe8fdb0,84);image.Copy(0xe8fd50,81);image.Copy(0xe2faa0,40);image.Copy(0x2affe7c,4);
    const W zero=0;
    for(unsigned a:{0x3889238u,0x38011f4u,0x939a5a0u,0x2b086f4u})image.Copy(a,8);
    image.Copy(0x2b039a0,16);image.Put(0x41227b0,&zero,8);
    for(unsigned a:{0x1c45570u,0xedc8a0u,pins::EventTargets[8],pins::EventTargets[9],pins::EventTargets[10]})image.Jump(a,reinterpret_cast<const void*>(&Nop));
    image.Bytes(0x286c610,{0xc3}); // cookie check preserves the stock return register
    image.Jump(0x1c454d0,reinterpret_cast<const void*>(&InitArguments));
    image.Jump(pins::EventTargets[0],reinterpret_cast<const void*>(&ResolveArg));
    image.Jump(pins::EventTargets[1],reinterpret_cast<const void*>(&Convert));
    image.Jump(0x1c475a0,reinterpret_cast<const void*>(&Kind));
    image.Jump(0x1c473b0,reinterpret_cast<const void*>(&Filter));
    image.Jump(pins::EventTargets[3],reinterpret_cast<const void*>(&Track));
    image.Jump(pins::EventTargets[5],reinterpret_cast<const void*>(&Definition));
    image.Jump(pins::EventTargets[7],reinterpret_cast<const void*>(&Eligible));
    const auto init=MH_Initialize();Require(init==MH_OK||init==MH_ERROR_ALREADY_INITIALIZED,"event fixture hook init");
    Require(native::Prepare(Ptr(image.base)),"event native call pins");
    Require(MH_EnableHook(image.base+pins::EventPrograms[1].rva)==MH_OK,"enable owner event getter");
    for(const auto& p:pins::EventCalls)Require(MH_EnableHook(image.base+p.rva)==MH_OK,"enable scoped event fixture");
    FlushInstructionCache(GetCurrentProcess(),nullptr,0);
    rescue_condition_tests::Script child(dependencies,0x14bd0),character(dependencies,0x28980),weapon(dependencies,0x433e8);
    const auto game=mem::game;mem::game=Ptr(image.base);
    const bool trace=sc::rescue;sc::rescue=true;
    const std::array expected{"stock event active","victim symbol unresolved","resolved process is not a character",
        "character has no current melee action","action track unavailable","current definition unavailable",
        "event absent from current action","outside stock event window","stock eligibility declined",
        "action changed or unreadable during search","stock event active","different victim identity","physical identity unreadable",
        "stock event active","stock eligibility declined","different victim identity",
        "stock event active","stock eligibility declined","different victim identity",
        "stock event active","stock eligibility declined","different victim identity","stock event active",
        "stock event active on grabbed owner","character has no current melee action","stock eligibility declined",
        "stock event active on grabbed owner"};
    for(unsigned i=0;i<expected.size();++i){
        World state{};world=&state;
        const bool reverse=i>=19;const bool wall=(i>=16&&i<19)||i==26;if(wall)state.eventKind=215;
        state.actorVtable[0xe90/8]=Ptr(reinterpret_cast<const void*>(&GetAction));
        state.trackVtable[0xa8/8]=Ptr(reinterpret_cast<const void*>(&FirstClock));
        state.trackVtable[0xb8/8]=Ptr(reinterpret_cast<const void*>(&SecondClock));
        state.trackVtable[0x98/8]=Ptr(reinterpret_cast<const void*>(&ThirdClock));
        state.trackVtable[0xc8/8]=Ptr(reinterpret_cast<const void*>(&ThirdClock));
        state.track[0]=Ptr(state.trackVtable.data());
        state.definition[0]=g::Symbol("npc-infected-standing-struggle");state.definition[0xb0/8]=Ptr(state.list.data());
        state.list={3,Ptr(state.events.data())};
        std::memcpy(state.events.data()+0x38,authored.row.data(),authored.row.size());
        state.events[0x38+0x10]=i==6?215:static_cast<std::uint8_t>(state.eventKind);
        for(unsigned j=0;j<3;++j){
            const auto* descriptor=i==7&&j==1?authored.excludedControl.data():authored.timing.data();
            const W relocated=Ptr(descriptor);
            std::memcpy(state.events.data()+j*0x38+8,&relocated,sizeof(relocated));
        }
        state.action[0xe90/8]=Ptr(state.definition.data());
        *reinterpret_cast<unsigned*>(reinterpret_cast<char*>(state.action.data())+0x94)=7;
        PutRole(state,g::Symbol(reverse?"player-2":"player"),13);
        mem::Handle physical{Ptr(state.slot.data()),i==12?14u:13u,0};image.Put(0x41227b0,&physical,sizeof(physical));
        state.resolved=i!=1;state.typed=i!=2;state.hasAction=i!=3;state.hasTrack=i!=4;
        state.hasDef=i!=5;state.eligible=i!=8;state.endDuring=i==9;
        if(i==10){state.moved=state.body;state.slot[1]=Ptr(state.moved.data());}
        Probe probe{reinterpret_cast<Getter>(image.base+pins::EventPrograms[1].rva)};
        Args a{};a[0]=g::Symbol("player");a[1]=wall?2:1;
        Context c{child,character,weapon,0};c.external=&Event;c.data=&probe;
        rc::Frame f{};f.root=818;f.obs.rootMatched=true;f.awaitStruggle=true;
        auto& s=f.obs.struggle;s.asked=true;s.actor=a[0];s.mask=a[1];s.victim=a[0];s.generation=i==11?14:13;
        std::array<W,2> partnerSlot{};
        if(i>=13){
            state.resolvePartner=true;state.moved=state.body;state.moved[0xc0/8]=22;
            const unsigned gen=44;std::memcpy(reinterpret_cast<char*>(state.moved.data())+0x94,&gen,sizeof(gen));
            partnerSlot[1]=Ptr(state.moved.data());state.moved[0x80/8]=Ptr(partnerSlot.data());
            const mem::Handle partner{Ptr(partnerSlot.data()),gen,0};
            image.Put(0x41227b0+sizeof(physical),&partner,sizeof(partner));
            f.obs.actors[0].boundActor=22;s.helperGeneration=i==15||i==18?45:44;
            state.eligible=i!=14&&i!=17&&i!=20;
            if(reverse){
                state.moved[0xc0/8]=g::Symbol("player");
                f.obs.actors[0].boundActor=g::Symbol("player");
                s.victim=g::Symbol("player-2");s.helperGeneration=i==21?45:44;
                s.partnerVictim=true;state.helperHasAction=i==21;state.resolvePartner=i!=22;
                image.Put(0x41227b0,&partner,sizeof(partner));
                image.Put(0x41227b0+sizeof(partner),&physical,sizeof(physical));
            }
        }
        if(i>=23){
            state.hasAction=i==25;state.eligible=false;
            f.ownerOffer={8,i==24?0ull:7ull,state.eventKind,{},[](const standalone::rescue_event::OwnerOffer& proof){return proof.sequence==7;}};
        }
        auto* ptr=&f;rc::frames.Set(&ptr);++rc::NrRescueFrameCount;
        const auto out=Execute(c,child,a,f.root);--rc::NrRescueFrameCount;rc::frames.Set(nullptr);
        if(std::string_view(s.Reason())!=expected[i]||out!=static_cast<W>(i==0||(i>=9&&i<=13)||i==16||i==19||i==22||i==23||i==26)||!s.returned||bool(*s.returned)!=bool(out)||!state.argumentsValid||state.lookups!=1){
            std::ostringstream detail;s.Json(detail);throw std::runtime_error("stock event fixture "+std::to_string(i)+" "+detail.str());
        }
        if(i==0||i==7||i==8||i==10)Require(s.firstRow==1&&s.firstTimingFlags==unsigned(i==7?3:0)&&
            s.firstWindow==unsigned(i!=7)&&s.timed==1&&s.inWindow==unsigned(i!=7)&&
            s.eligibleCalls==unsigned(i!=7)&&s.eligibleYes==unsigned(i!=7&&i!=8),"matching row evidence only");
        if(reverse)Require(s.usedPartnerVictim==(i==19||i==20||i>=23),"only the signed reverse helper alias can select the partner");
        if(i>=13&&!reverse)Require(s.usedPhysicalVictim==(i!=15&&i!=18),"only the verified current helper alias is corrected");
        if(i==10)Require(s.character==Ptr(state.moved.data()),"relocated same-generation physical body was not followed");
        // Re-run the real getter with no armed VM call. The prior sample must stay intact.
        const auto before=s.queries;W after{};const W leafArgs[]{a[0],state.eventKind,0};Require(probe.getter(&after,3,leafArgs,nullptr)==&after,"unobserved stock output slot");
        Require(s.queries==before&&after==(state.helperHasAction?Ptr(state.events.data()+0x38):state.resolvePartner?0:*s.returned)&&state.lookups==2,"disabled event observer altered stock");
    }
    std::puts("PASS signed rescue resolves the physical victim and keeps stock event eligibility");
    Require(MH_RemoveHook(image.base+pins::EventPrograms[1].rva)==MH_OK,"remove owner event getter");
    for(const auto& p:pins::EventCalls)Require(MH_RemoveHook(image.base+p.rva)==MH_OK,"remove scoped event fixture");
    if(init==MH_OK)MH_Uninitialize();
    world=nullptr;mem::game=game;sc::rescue=trace;
}
struct SaveFactFixture {bool active{};unsigned writes{},removals{};};
inline rc::Value FactService(void* data,const rescue_condition_tests::Script&,unsigned,W name,const Args& args,unsigned count,W){
    auto& state=*static_cast<SaveFactFixture*>(data);
    if(name==g::Symbol("melee-fact-set-bool")||name==g::Symbol("melee-fact-remove")){
        Require(args[0]==g::Symbol("player")&&args[1]==g::Symbol("buddy-struggle-save-active"),"stock save fact target");
        if(name==g::Symbol("melee-fact-set-bool")){
            Require(count==3&&args[2]==1,"stock save setter value");state.active=true;++state.writes;
        }else{
            Require(count==2,"stock save removal arguments");state.active=false;++state.removals;
        }
    }
    return W{};
}
inline W* __fastcall FactTraceStock(W* out,W,unsigned,const W*){SetLastError(711);*out=1;return out;}
inline void StockSaveFact(const Blob& bank){
    W definition{};
    const W entry=g::Symbol("buddy-m-fists-struggle-save-open-inf");
    for(unsigned i=0;i<StockField<unsigned>(bank,20);++i){
        const W item=40+24ull*i;
        if(StockField<W>(bank,item)==entry)definition=StockField<W>(bank,item+16);
    }
    Require(definition&&StockField<W>(bank,definition)==entry,"archived fists save definition");
    const auto events=StockField<W>(bank,definition+0xb0),rows=StockField<W>(bank,events+8);
    const auto row=rows+12*0x38;
    Require(StockField<unsigned>(bank,events)>12&&StockField<unsigned char>(bank,row+0x10)==60,"stock fists save event");
    const auto setter=StockField<W>(bank,row),cleanup=StockField<W>(bank,definition+0x98);
    Require(setter==0x19018&&cleanup==0xa890,"archived save callback identities");
    rescue_condition_tests::Script event(bank,static_cast<unsigned>(setter)),removed(bank,static_cast<unsigned>(cleanup));
    Context c{event,event,event,0};SaveFactFixture fact{};c.external=&FactService;c.data=&fact;
    Args args{};args[1]=701;args[2]=702;
    Execute(c,event,args);
    Require(fact.active&&fact.writes==1,"stock save entry sets active fact");
    for(W other:{W{0},args[2]}){
        args[0]=other;Execute(c,removed,args);
        Require(fact.active&&!fact.removals,"removing the other participant preserves the helper fact");
    }
    args[0]=args[1];Execute(c,removed,args);
    Require(!fact.active&&fact.removals==1,"stock helper removal clears the active save");
    namespace prompt=standalone::partner_grab_prompt;
    std::array<W,0x1140/8> action{};W move=entry;action[0xe90/8]=Ptr(&move);
    const unsigned generation=51;std::memcpy(reinterpret_cast<char*>(action.data())+0x94,&generation,4);
    args[10]=args[6]=Ptr(action.data());args[11]=Ptr(bank.data()+row);W out{};
    const auto priorScript=std::exchange(prompt::stockRemoval,&FactTraceStock);
    const W prior=prompt::saveCount;
    for(bool set:{true,false}){
        auto& program=set?event:removed;
        auto* result=set?prompt::SaveEvent(&out,program.Id(),12,args.data()):
            prompt::TraceSaveCallback(&out,program.Id(),7,args.data(),&FactTraceStock);
        Require(result==&out&&out==1&&GetLastError()==711,"fact observer preserves stock return");
        const auto& r=prompt::saveCallbacks[(prompt::saveCount-1)%prompt::saveCallbacks.size()];
        Require(r.setter==set&&r.action==args[6]&&r.move==entry&&r.generation==generation&&r.began&&r.ended>=r.began&&
            (set||(r.removed==args[0]&&r.helper==args[1])),"fact callback action identity and timing");
    }
    prompt::stockRemoval=priorScript;
    prompt::TraceSaveCallback(&out,event.Id(),7,args.data(),&FactTraceStock);
    Require(prompt::saveCount==prior+2,"unrelated VM programs stay outside the save callback history");
    std::puts("PASS authored fists save event sets the fact and stock helper removal clears it");
}
inline void Run(){
    wchar_t path[32768]{};if(!GetEnvironmentVariableW(L"NR_RESCUE_PRESS_OPERANDS",path,32768))return;
    const auto root=Read(L"NR_RESCUE_STOCK"),dependencies=Read(L"NR_R352_RESCUE_CHECKS");
    std::ifstream in{std::filesystem::path(path)};Require(in.good(),"archived rescue input unavailable");
    const bool prior=sc::rescue;sc::rescue=true;ReplayArchive(root,dependencies,in);sc::rescue=prior;
    std::puts("PASS r370 all 16 archived host rescue predicates reproduce their recorded operands, line and result");
    if(GetEnvironmentVariableW(L"NR_RESCUE_SESSION_OPERANDS",path,32768)){
        std::ifstream session{std::filesystem::path(path)};Require(session.good(),"session rescue operands unavailable");
        sc::rescue=true;ReplayArchive(root,dependencies,session,false);sc::rescue=prior;
        std::puts("PASS recorded session rescue searches reproduced their worker operands, refusal line and result");
    }
    partner_grab_prompt_tests::Run();
    StockSaveFact(root);
    Native(dependencies,OpenStruggleRow(Read(L"NR_RESCUE_INFECTED_STOCK")));
    std::puts("PASS r370 stock struggle event getter and row scan identify each native refusal and preserve the return");
}
}
