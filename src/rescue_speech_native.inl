// Included once by rescue_search_observer.cpp. No engine calls, allocations,
// page queries or logging I/O in the VM, dialogue or sound callbacks.
#include "rescue_speech.hpp"
#include "audio.hpp"
#include "voice_rows_native.hpp"
#include "retail_pins.hpp"
#include "lib/join-run/native_read_bytes.hpp"

namespace standalone::speech {
namespace site=retail::speech;
struct Registers {U ax,cx,dx,r8,r9,r10,r11,bx,bp,si,di,r12,r13,r14,r15,flags;};
static_assert(sizeof(Registers)==128);
static U image{};
template<class T=U> T Read(U address){
    T value{};
    if(address&&!native_join::native::ReadBytes(address,&value,sizeof value)){++readErrors;return {};}
    return value;
}
static U Name(U body){return body?Read(body+0xc0):0;}
static U Body(U slot,unsigned gen){
    if(!slot||!gen)return 0;
    const U p=Read(slot+8);
    return p&&Read<unsigned>(p+0x94)==gen&&!(Read<unsigned char>(p+12)&1)&&Read(slot+8)==p?p:0;
}
static U SeatBody(unsigned i){
    const U p=image+0x41227b0+16*i;
    return image?Body(Read(p),Read<unsigned>(p+8)):0;
}
static void Actor(Key k,const char* role,U body,U index){
    const U local=SeatBody(0),copy=SeatBody(1);
    Emit(k,role,{{"roleIndex",index},{"actor",Name(body)},{"generation",body?Read<unsigned>(body+0x94):0},
        {"look",body?Read(body+0x180):0},{"body",body},{"physical",body&&local==body},{"copy",body&&copy==body},
        {"localActor",Name(local)},{"copyActor",Name(copy)}});
}
static bool Event(U e){
    if(e==voice_rows::PlayerGrab||e==voice_rows::Struggle||voice_rows::Effort(e))return true;
    constexpr U names[]{voice_rows::Grab,voice_rows::Desperate,voice_rows::Help,voice_rows::HelpAbby,
        voice_rows::FemaleSave,voice_rows::MaleSave,voice_rows::GenericSave,
        Sid("vox-event-friendly-rescues-player"),Sid("vox-event-friendly-rescues-player-abby")};
    for(auto n:names)if(e==n)return true;
    return false;
}
// A stack address can be reused. Consume this worker's entry even on a guard miss.
static thread_local U voxCall{};
static std::atomic<U> missedEntry{};
struct Request {
    U missed{};
    Key key{};
    U event{},source{},manager{},route{},queue{},process{},select{},speaker{},listener{},body{},gen{};
    U conversation{},version{},selected{},linked{},vox{},component{},take{},processBody{},stamp{},selectionCount{};
    bool duringEffort{},accepted{},refused{},direct{},exact{},routed{},resolved{},departed{},inSelection{},started{},ended{};
};
static std::array<Request,64> requests{};
static Request& Begin(Key k,U e,U now){
    k.request=++nextRequest;
    auto& r=requests[k.request%requests.size()];
    if(r.key.request&&!r.ended&&now-r.stamp<30000)++evicted;
    r={};r.key=k;r.event=e;r.stamp=now;recentUntil=now+30000;return r;
}
template<class F> static Request* Unique(U now,F match){
    Request* found{};
    for(auto& r:requests){
        if(!r.key.request||r.key.scope!=context.scope||r.key.hostBoot!=context.hostBoot||
           r.key.guestBoot!=context.guestBoot||r.key.run!=context.run||r.key.encounter!=context.encounter||
           now-r.stamp>30000||!match(r))continue;
        if(found){++ambiguous;return nullptr;}
        found=&r;
    }
    return found;
}
// Three full distress windows allow for a sustained struggle and a lost end.
// Slots are independent. A worker never waits for another callback.
struct Efforts {
    static constexpr U Lifetime=3*LineWindow,Writing=1;
    struct Entry {
        std::atomic<U> process{},processGen{},scope{},slot{},body{},generation{},at{};
    };
    std::array<Entry,32> active{};
    void Start(U scope,U slot,U body,U gen,U process,U processGen,U now){
        if(!scope||!slot||!body||!gen||!process)return;
        Entry* oldest{};
        U stamp=UINT64_MAX,expected{};
        for(auto& e:active){
            const auto p=e.process.load();
            if(p==Writing)continue;
            const auto at=e.at.load();
            const bool moved=e.slot==slot&&(e.body!=body||e.generation!=gen);
            if(p&&at>now)continue;
            if(!p||e.scope!=scope||moved||now-at>=Lifetime){
                oldest=&e;expected=p;break;
            }
            if(at<stamp){oldest=&e;expected=p;stamp=at;}
        }
        if(!oldest||!oldest->process.compare_exchange_strong(expected,Writing))return;
        oldest->scope=scope;oldest->slot=slot;oldest->body=body;oldest->generation=gen;
        oldest->at=now;oldest->processGen=processGen;oldest->process=process;
    }
    void End(U process,U gen){
        if(!process||!gen)return;
        for(auto& e:active)if(e.process==process&&e.processGen==gen){
            auto expected=process;
            e.process.compare_exchange_strong(expected,0);
        }
    }
    bool Busy(const Direct& d,U scope,U now,bool sample=false){
        bool busyNow=false;
        for(auto& e:active){
            auto p=e.process.load();
            if(!p)continue;
            if(p==Writing){if(sample)continue;return true;}
            const auto at=e.at.load();
            if(now>=at&&(e.scope!=scope||now-at>=Lifetime||
               (e.slot==d.entry&&(e.generation!=d.generation||e.body!=d.body)))){
                if(!sample)e.process.compare_exchange_strong(p,0);
            }else if(e.slot==d.entry&&e.generation==d.generation&&e.body==d.body&&(!sample||(p==e.process&&e.scope==scope&&now>=at)))busyNow=true;
        }
        return busyNow;
    }
};
static Efforts efforts;
// Script thread only. Do not erase a newer owner or a consumer that won the race.
static U failed[2]{};
static void ReleaseFailed(bool seat,U id){
    auto& r=requests[id%requests.size()];
    if(r.key.request==id&&!r.departed&&!r.started&&!r.accepted){
        addedLines[seat].End(id);r.ended=true;
    }
}
void DrainFailed(){
    if(!failed[0]&&!failed[1])return;
    Guard guard;
    if(guard.held)for(bool seat:{false,true})if(failed[seat])ReleaseFailed(seat,std::exchange(failed[seat],0));
}
// Queue submission is not a playback verdict. Only a matched negative
// consumer return before start can authorize a second request.
Verdict EffortVerdict(const Direct& d,U scope,U now){
    Guard guard;
    if(!guard.held)return Verdict::Waiting;
    const auto& r=requests[d.watch%requests.size()];
    if(!d.watch||r.key.request!=d.watch||!r.direct||r.key.scope!=scope)return Verdict::Lost;
    if(r.started||r.accepted)return Verdict::Accepted;
    if(!r.refused)return Verdict::Waiting;
    return efforts.Busy(d,scope,now)?Verdict::Refused:Verdict::Retry;
}
bool SelectDirect(Direct& d,const Key& key){
    using namespace voice_rows;
    Speaker speaker{d.body},listener{d.listener};
    auto reason=Bind(speaker);
    if(!reason)reason=Bind(listener);
    if(!reason&&speaker.owner.generation!=d.generation)reason="stale victim";
    if(!reason){
        d.entry=speaker.owner.entry;d.component=speaker.component;
        d.listenerGeneration=listener.owner.generation;
        d.listenerComponent=listener.component;d.listenerVoice=listener.voice;
        d.line=key.stage==5?voice_rows::HelperLine(speaker.voice,listener.voice,key.attempt,Lookup):Rescue(speaker.voice,listener.voice,key.stage,d.seed,Lookup);
        if(!d.line)reason="no playable row";
    }
    if(!reason)return true;
    DecisionGuard guard(key);
    if(guard.held)Emit(key,"silent rescue",{{"voice",speaker.voice},{"listenerVoice",listener.voice},
        {"body",d.body},{"generation",d.generation},{"eventId",d.line.event},{"found",d.line.found},{"takes",d.line.takes}},reason);
    return false;
}
bool SubmitDirect(Direct& d,Key key,bool physical,const char* (*refusal)(const Key&,bool&)){
    d.defer=nullptr;const bool save=key.stage==5;
    using namespace voice_rows;
    Speaker speaker{d.body},listener{d.listener};
    auto reason=Bind(speaker);
    if(!reason)reason=Bind(listener);
    if(!reason&&(!d.line||speaker.component!=d.component||speaker.owner.entry!=d.entry||
       speaker.owner.generation!=d.generation||listener.component!=d.listenerComponent||
       listener.owner.generation!=d.listenerGeneration||speaker.voice!=d.line.voice||listener.voice!=d.listenerVoice))reason="binding changed";
    if(!reason&&!Available()){d.defer="queue unavailable";return false;}
    {
        Guard guard;
        if(!guard.held){d.defer="speech guard busy";return false;}
        const auto now=GetTickCount64();
        if(!save)if(auto id=std::exchange(failed[key.victimHost],0))ReleaseFailed(key.victimHost,id);
        AddedLine separate{};auto& active=save?separate:addedLines[key.victimHost];
        if(!reason&&context.scope!=key.scope)reason="scope changed";
        const bool effort=!save&&!reason&&efforts.Busy(d,key.scope,now);
        if(active.process&&active.generation){
            unsigned gen{};
            if(voice_rows::Read(active.process+0x94,gen)&&gen!=active.generation)active={};
        }
        if(!reason&&active.Busy(speaker.owner.id,now))reason="earlier added line";
        if(save)for(const auto& r:requests)if(!r.direct&&r.key.scope==key.scope&&now-r.stamp<LineWindow&&
            r.speaker==speaker.owner.id&&((r.event==Save&&r.listener==listener.owner.id)||
            r.event==FemaleSave||r.event==MaleSave||r.event==GenericSave))reason="stock save already requested";
        if(!save&&!reason&&(!playerLines.seat[key.victimHost].Note(speaker.owner.id,d.line.event,now,true,false)||
                     !recentLines.seat[key.victimHost].Note(speaker.owner.id,d.line.event,now,true,false)))
            reason="recent rescue line";
        if(reason){
            Emit(key,"silent rescue",{{"eventId",d.line.event},{"take",d.line.take},{"body",d.body}},reason);
            return false;
        }
        auto& r=Begin(key,d.line.event,now);
        r.missed=missedEntry.load();r.direct=true;r.body=d.body;r.gen=d.generation;r.speaker=speaker.owner.id;r.listener=listener.owner.id;
        r.selected=d.line.event;r.component=d.component;r.take=d.line.take;key=r.key;
        active={key.request,r.speaker,now};
        d.watch=key.request;r.duringEffort=effort;
        if(effort)Emit(key,"rescue pending",{},"native effort");
        Emit(key,"rescue row",{{"body",d.body},{"generation",d.generation},{"physical",physical},
            {"speaker",r.speaker},{"listener",r.listener},{"voice",speaker.voice},{"listenerVoice",listener.voice},
            {"eventId",r.selected},{"found",d.line.found},{"takes",d.line.takes},{"take",r.take}});
    }
    bool returned{},busyCheck{};
    const auto why=refusal(key,busyCheck);
    const bool allowed=!why&&(save||quiet.Allowed(key.victimHost,GetTickCount64()));
    const bool issued=allowed&&Issue(speaker,d.line,0,returned);
    DecisionGuard guard(key,allowed,save?why:nullptr);
    if(!issued){
        if(guard.held)ReleaseFailed(key.victimHost,key.request);
        else if(!save)failed[key.victimHost]=key.request;
        if(busyCheck){d.defer=save?why:"standing check busy";return false;}
    }
    if(guard.held&&!allowed)Emit(key,"silent rescue",{},why?why:"route changed before request");
    else if(guard.held)Emit(key,"voice queue",{{"issued",issued},{"returned",returned}},
        !issued?"submit fault":returned?"submitted true":"submitted false");
    return issued;
}
static Key Associated(U e,U speaker,U listener,U now){
    auto k=context;
    Hold* match{};
    for(auto& h:holds){
        if(!h.last||now-h.last>30000||h.key.scope!=k.scope||(h.closed&&e!=Save))continue;
        if(e==Save?(!listener||h.victim!=listener):(e==Running?(!speaker||h.helper!=speaker):(!speaker||h.victim!=speaker)))continue;
        if(match){++ambiguous;match=nullptr;break;}
        match=&h;
    }
    if(match)k=match->key;
    k.stage=Stage(e);if(e!=Save)k.attempt=0;return k;
}
struct Function {U code,constants,kind,size,name,marker;unsigned reserved,count;};
struct Frame {unsigned pc,argc;U function,parent,reg[13];};
static unsigned Form(const Function& fn){
    if(!fn.constants||fn.kind!=Sid("function")||fn.name!=Sid("melee-event-script-func")||
       fn.marker!=0xdeadbeef1337f00dULL)return 0;
    const auto symbol=[&](unsigned i){return Read(fn.constants+8*i);};
    if(fn.count==52&&fn.size==12+4*(52+5)&&symbol(1)==Sid("already-voxed-grab")&&symbol(3)==Grabbed)return 1;
    if(fn.count==63&&fn.size==12+4*(63+9)&&symbol(1)==Sid("melee-time-entered-struggle")){
        if(symbol(5)==Sid("already-shouted-for-help-1")&&symbol(7)==Help)return 2;
        if(symbol(5)==Sid("already-shouted-for-help-2")&&symbol(7)==Desperate)return 3;
        if(symbol(5)==Sid("already-shouted-for-help-3")&&symbol(7)==Help)return 4;
    }
    if(fn.count==76&&fn.size==12+4*(76+11)&&symbol(6)==Sid("buddy-exited-struggle-rescue")&&symbol(9)==Save)return 5;
    return 0;
}
static Key LoopKey(const Frame& f,unsigned stage,U now,bool observe){
    const U who=f.reg[stage==5?1:2],other=f.reg[stage==5?2:1];
    auto* h=Find(0,who,stage==5?0:other,now);
    if(!h||(h->closed&&stage!=5)){
        h=&NewHold(context,stage==5?0:other,who,now);
        Emit(h->key,"stock episode",{{"victim",who},{"other",other},{"actionArg",f.reg[0]}});
    }
    h->last=now;
    auto k=h->key;k.stage=stage;
    if(stage!=5)k.attempt=0;
    if(!observe)return k;
    const auto pc=f.pc;
    const bool elapsed=stage>=2&&stage<=4&&pc==23;
    const bool before=(stage==1&&pc==23)||(stage>=2&&stage<=4&&pc==34);
    const bool after=(stage==1&&pc==49)||(stage>=2&&stage<=4&&pc==60);
    const bool clear=stage==5&&(pc==24||pc==30||pc==36);
    const bool broadcast=stage==5&&pc==57;
    if(!elapsed&&!before&&!after&&!clear&&!broadcast)return k;
    if(elapsed){
        const auto bits=static_cast<unsigned>(f.reg[12]);
        if(bits<h->age&&!h->key.grab&&h->age-bits>0x10000u){
            h=&NewHold(context,other,who,now);k=h->key;k.stage=stage;
        }
        h->age=bits;
        if(now-h->samples[stage-1]<500)return k;
        h->samples[stage-1]=now;
    }
    const U old=h->flags,known=h->known;
    if(before||after||clear){
        const U bit=U{1}<<(clear?(pc-18)/6:stage-1);
        if(before&&f.reg[12]>1)return k;
        h->known|=bit;
        if(after||(before&&f.reg[12]))h->flags|=bit;else h->flags&=~bit;
        if(before&&old==h->flags&&known==h->known&&f.reg[12])return k;
    }
    if(broadcast)h->closed=true;
    Emit(k,elapsed?"elapsed":before?"flag read":after?"flag set returned":clear?"flag remove returned":"rescue broadcast returned",
        {{"pc",pc},{"victim",who},{"other",other},{"attacker",h->attacker},{"elapsedFloatBits",h->age},
         {"knownBefore",known},{"flagsBefore",old},{"knownAfter",h->known},{"flagsAfter",h->flags},{"return",f.reg[12]}});
    return k;
}
void Loop(U addr,U code,unsigned pc){
    if(!ready.load(std::memory_order_relaxed)||!(pc==23||pc==24||pc==30||pc==34||pc==36||pc==49||pc==57||pc==60))return;
    const auto f=Read<Frame>(addr);if(f.argc!=12||f.pc!=pc)return;
    const auto fn=Read<Function>(f.function);if(fn.code!=code)return;
    const auto stage=Form(fn);if(!stage)return;
    Guard lock;if(lock.held)LoopKey(f,stage,GetTickCount64(),true);
}
static U Caller(U sp){const auto a=Read(sp);return a>=image&&a-image<0x3000000?a-image:0;}
static void ScriptRequest(const Registers& x,U sp,U now){
    if(x.dx<2||!x.r8)return;
    const U e=Read(x.r8);if(!Stage(e))return;
    const U speaker=Read(x.r8+8),listener=x.dx>=3?Read(x.r8+16):0;
    const bool added=submitted&&x.dx==7&&x.r8==reinterpret_cast<U>(submitted->args.data());
    auto k=added?submitted->key:Associated(e,speaker,listener,now);
    if(x.dx==7&&x.r8>=416&&x.cx==x.r8-296){
        const auto f=Read<Frame>(x.r8-416);
        if(f.argc==12&&f.function){
            const auto stage=Form(Read<Function>(f.function));
            if((stage==1&&f.pc==41&&e==Grabbed)||(stage==5&&f.pc==73&&e==Save)||
               (stage>=2&&stage<=4&&f.pc==52&&e==(stage==3?Desperate:Help)))k=LoopKey(f,stage,now,false);
        }
    }
    auto& r=Begin(k,e,now);r.source=sp;r.speaker=speaker;r.listener=listener;
    recentLines.Note(speaker,e,now);
    Emit(r.key,added?"co-op script":"stock script",{{"callerRva",Caller(sp)},{"request",e},{"speaker",speaker},{"listener",listener},{"argc",x.dx}});
}
static Request* Conversation(U address,U now,U event){
    if(!address)return nullptr;
    const auto slot=Read(address);const auto gen=Read<unsigned>(address+8);
    if(!slot||!gen)return nullptr;
    return Unique(now,[&](const Request& r){return !r.ended&&r.conversation==slot&&r.version==gen&&
        (event==r.selected||event==r.linked||event==r.event);});
}
static void ProcessRequest(const Registers& x,U sp,U now){
    const U e=x.dx,caller=Caller(sp);
    Request* r{};
    if(caller==0x334059)r=Unique(now,[&](const Request& a){return a.queue==x.si&&a.event==e;});
    else if(caller==0x31a3af)r=Unique(now,[&](const Request& a){return a.route==sp+0x150&&a.event==e;});
    else r=Conversation(x.r9,now,e);
    if(!r&&!Stage(e)&&!Event(e))return;
    if(!r)r=&Begin(Associated(e,0,0,now),e,now);
    r->queue=0;r->process=sp;r->resolved=false;r->departed=false;
    Emit(r->key,caller==0x334059?"dequeued":caller==0x31a3af?"direct":"linked or other caller",
        {{"request",e},{"callerRva",caller},{"queueEntry",caller==0x334059?x.si:0}});
}
// Match exact call frames, including nested remaps. A queued request leaves
// the originating stack and is joined only by the actual queue allocation.
static void Decision(unsigned siteId,const Registers& x,U sp,U now){
    using namespace retail::speech;
    if(siteId==Script){ScriptRequest(x,sp,now);return;}
    if(siteId==AiApproach){
        const U handle=sp+0xd0,slot=Read(handle);const auto generation=Read<unsigned>(handle+8);
        auto body=Body(slot,generation);
        auto& r=Begin(Associated(Running,Name(body),0,now),Running,now);
        r.source=sp;r.speaker=Name(body);
        Emit(r.key,"AI approach call",{{"callerRva",0x710fbd},{"request",x.dx},{"slot",slot},{"generation",generation},
            {"speaker",r.speaker},{"listener",0}});Actor(r.key,"AI helper",body,0);return;
    }
    if(siteId==Manager){
        if(!Stage(x.dx))return;
        auto* r=Unique(now,[&](const Request& a){return a.source==sp+(x.dx==Running?0x68:0xf0)&&a.event==x.dx;});
        const U s=x.r8?Read(x.r9):0,l=x.r8>1?Read(x.r9+8):0;
        if(!r){
            r=&Begin(Associated(x.dx,s,l,now),x.dx,now);
            r->speaker=s;r->listener=l;
        }
        recentLines.Note(s,x.dx,now);
        r->manager=sp;r->source=0;
        Emit(r->key,"manager",{{"callerRva",Caller(sp)},{"request",x.dx},{"speaker",s},{"listener",l},{"roleCount",x.r8}});
        return;
    }
    if(siteId==Process){ProcessRequest(x,sp,now);return;}
    if(siteId==Select){
        auto* r=Unique(now,[&](const Request& a){return (a.process&&a.process==sp+0xb0)||(a.select&&a.select==sp+0x260);});
        if(!r)return;
        r->select=sp;r->departed=true;r->inSelection=true;r->selected=x.r9;
        r->conversation=Read(x.r8);r->version=Read<unsigned>(x.r8+8);
        Emit(r->key,"select",{{"eventId",x.r9},{"conversation",r->conversation},{"generation",r->version},
            {"speakerBody",x.dx},{"ordinal",++r->selectionCount}});return;
    }
    auto* r=Unique(now,[&](const Request& a){
        switch(siteId){
        case NoSpeaker:return a.source==sp+0xe8;
        case ManagerReturn:return a.manager==sp+0x118;
        case Route:return a.manager==sp+0x120&&a.event==x.dx;
        case Pending:case Allocate:case Enqueue:return a.route==sp+0x148&&a.event==x.bx;
        case Role:case SpeakerGate:case ProcessExit:return a.process==sp+0xa8;
        case SelectorGate:case Best:case SelectionExit:return a.select==sp+0x258;
        case Map:case Single:case Merged:return a.select==sp+0x4b8;
        case Row:return a.select==sp+0x5b8;
        case Range:case Value:case Exists:return a.select==sp+0x668;
        default:return false;
        }
    });
    if(!r)return;
    auto k=r->key;
    switch(siteId){
    case NoSpeaker:Emit(k,"refused",{},"script missing speaker");r->source=0;break;
    case ManagerReturn:
        if(!r->routed)Emit(k,"refused",{},"no roles or fact dictionary unavailable");
        r->manager=r->route=0;break;
    case Route:r->route=sp;r->routed=true;Emit(k,"route",{{"request",x.dx},{"facts",x.r8}});break;
    case Pending:Emit(k,"pending check",{{"matches",static_cast<unsigned>(x.ax)},{"speakerBody",x.r13}},
        static_cast<unsigned>(x.ax)?"duplicate refused":nullptr);break;
    case Allocate:Emit(k,"allocation",{{"entry",x.di}},x.di?nullptr:"queue allocation refused");break;
    case Enqueue:r->queue=x.di;Emit(k,"enqueue",{{"entry",x.di},{"facts",Read(x.di+0x28)}});break;
    case Role:
        if(x.di<2){
            if(!x.di){r->body=x.ax;r->gen=x.ax?Read<unsigned>(x.ax+0x94):0;r->resolved=x.ax!=0;}
            Actor(k,x.di?"resolved listener":"resolved speaker",x.ax,x.di);
        }break;
    case SpeakerGate:Emit(k,"speaker gate",{{"eligible",x.ax&255},{"seat",Read<unsigned char>(x.si+0x200)}});break;
    case ProcessExit:
        if(!r->departed)Emit(k,"refused",{},r->resolved?"speaker or seat gate":"speaker unresolved");
        r->process=0;break;
    case SelectorGate:if(x.ax&255)Emit(k,"refused",{{"eventId",x.di}},"selector gate");break;
    case Map:
        if(x.ax){
            const auto count=Read<unsigned>(x.ax+8);const U table=Read(x.ax+16);
            for(unsigned i=0;i<(std::min)(count,16u);++i){
                const U entry=table+i*16,link=Read(entry+8);
                Emit(k,"candidate",{{"parent",x.bx},{"row",static_cast<unsigned>(x.r12)+i},{"eventId",Read(entry)},
                    {"linkRole",link?Read(link+8):0},{"linked",link?Read(link+24):0}});
            }
            if(count>16)drops+=count-16;
        }break;
    case Range:case Value:case Exists:{
        const auto p=sp+(siteId==Exists?0x40:0x30);
        Emit(k,siteId==Range?"range fact":siteId==Value?"symbol fact":"presence fact",
            {{"criteria",x.r14},{"role",Read(x.bx)},{"fact",Read(x.bx+8)},{"value",Read(p)},{"type",Read<unsigned short>(p+12)},
             {"expected",siteId==Exists?0:Read(x.bx+32)},{"negated",Read<unsigned>(x.bx+24)}});
        break;}
    case Row:Emit(k,"criteria result",{{"row",static_cast<unsigned>(x.bx)},{"criteria",Read(x.r15)},{"pass",x.ax&255}});break;
    case Single:case Merged:Emit(k,"selected row",{{"index",static_cast<unsigned>(x.ax)}},
        static_cast<unsigned>(x.ax)==UINT32_MAX?"no matching row":nullptr);break;
    case Best:{
        const auto matched=Read<unsigned char>(x.bp-0x27),mapped=Read<unsigned char>(x.bp-0x28);
        const U link=matched?Read(x.bp-0x50):0;
        if(matched){r->selected=Read(x.bp-0x58);r->linked=link?Read(link+24):0;}
        Emit(k,"remap",{{"parent",x.di},{"mapPresent",mapped},{"matched",matched},{"eventId",r->selected},
            {"linked",r->linked},{"linkRole",link?Read(link+8):0}},mapped&&!matched?"criteria refused":nullptr);
        break;}
    case SelectionExit:{
        const bool nested=Caller(r->select)==0x3183c5;
        Emit(k,"selection return",{{"eventId",x.di},{"result",x.ax&255}});
        r->select=nested?r->select+0x260:0;r->inSelection=nested;break;}
    }
}
static void Presentation(unsigned siteId,const Registers& x,U sp,U now,U call){
    using namespace retail::speech;
    if(siteId==Vox||siteId==Take||siteId==Start){
        const U params=siteId==Start?x.r14:x.dx;
        const U event=siteId==Vox?Read(params):Read(Read(params));
        if(!Event(event))return;
        const U component=siteId==Start?x.di:x.cx;
        const U slot=Read(component+0x50);const auto gen=Read<unsigned>(component+0x58);
        const U body=Body(slot,gen);
        const U take=siteId==Vox?Read(params+8):Read(Read(params+8));
        const U handle=siteId==Start?x.ax:params+(siteId==Vox?0x10:0x18);
        auto* r=Conversation(handle,now,event);
        const char* join="conversation";
        if(!r&&body){
            r=Unique(now,[&](const Request& a){return a.direct&&!a.ended&&a.component==component&&
                a.body==body&&a.gen==gen&&a.selected==event&&a.take==take&&
                (siteId==Vox?!a.vox&&!a.departed:!a.started);});
            join="exact take and body";
        }
        if(!r&&body){
            r=Unique(now,[&](const Request& a){return !a.direct&&!a.ended&&a.body==body&&a.gen==gen&&
                (a.selected==event||a.linked==event)&&(!a.component||a.component==component)&&(!take||!a.take||a.take==take);});
            join="unique event and body";
        }
        if(!r){
            r=&Begin(context,event,now);r->selected=event;r->body=body;r->gen=gen;join="unattributed";
        }
        Direct emitterLine{body,gen};emitterLine.entry=slot;
        const U emitter=Name(body);
        if(siteId==Vox||siteId==Start){
            if(emitter)r->speaker=emitter;
            if(!r->direct||siteId==Start)Observations(event).Note(r->speaker,event,now);
        }
        if(siteId==Start){
            auto& active=addedLines[r->key.victimHost];
            if(active.request==r->key.request)
                active.Start(r->key.request,x.r15,Read<unsigned>(x.r15+0x94),now);
        }
        if(siteId==Vox){voxCall=r->key.request;r->vox=sp;r->exact=take!=0;r->departed=true;}
        if(take)r->take=take;
        r->component=component;
        if(siteId==Start){r->started=true;r->processBody=x.r15;}
        Emit(r->key,siteId==Vox?"VOX request":siteId==Take?"chosen take":"OnVoxStart",
            {{"eventId",event},{"take",take},{"component",component},{"voice",Read(component+0x660)},
             {"emitter",emitter},{"emitterSlot",slot},{"emitterGen",gen},{"look",body?Read(body+0x180):0},
             {"conversation",Read(handle)},{"conversationGen",Read<unsigned>(handle+8)},
             {"process",r->processBody},{"processGen",r->processBody?Read<unsigned>(r->processBody+0x94):0},
             siteId==Vox?Field{"effortActiveAtVox",efforts.Busy(emitterLine,r->key.scope,now,true)}:Field{}},join);
        return;
    }
    if(siteId==Subtitle){
        const auto caller=Caller(sp);
        if(caller!=0x32c8e0&&caller!=0x1e326d3&&caller!=0x1e32dee)return;
        const U p=x.dx,slot=Read(p);const auto gen=Read<unsigned>(p+8);
        const U who=Body(slot,gen),line=Read(p+0x20),text=Read(p+0x60);
        auto* r=Unique(now,[&](const Request& a){return a.take&&
            (a.take==line||a.take==text||(who&&a.body==who&&a.gen==gen&&!a.ended&&a.component));});
        Emit(r?r->key:context,"subtitle show",{{"callerRva",caller},{"speaker",Name(who)},{"slot",slot},
            {"generation",gen},{"line",line},{"textKey",text},{"uniqueId",Read(p+0x38)},{"take",r?r->take:0}},
            !r?"unattributed":r->take==line||r->take==text?"take":"unique emitter only");return;
    }
    if(siteId==Interrupt||siteId==Stop||siteId==End){
        const U component=siteId==End?x.bp:x.cx;
        if(siteId==End)for(auto& active:addedLines)if(active.process&&active.process==x.bx&&
            active.generation==Read<unsigned>(x.bx+0x94))active={};
        auto* r=Unique(now,[&](const Request& a){return !a.ended&&a.component==component&&
            (siteId!=End||a.processBody==x.bx);});
        if(r){
            Emit(r->key,siteId==End?"VOX end":siteId==Interrupt?"interrupt request":"stop request",
                {{"component",component},{"take",r->take},{"process",r->processBody},{"result",siteId==End?static_cast<unsigned>(x.si):0}});
            if(siteId==End){
                r->ended=true;
                addedLines[r->key.victimHost].End(r->key.request);
                if(r->started)Observations(r->selected).Note(r->speaker,r->selected,now);
            }
        }
        return;
    }
    auto* r=Unique(now,[&](const Request& a){
        if(!a.vox||a.key.request!=call)return false;
        if(siteId==VoxReturn)return a.vox==sp+0x138;
        if(siteId==ExactCharacter||siteId==ExactResult)return a.exact&&a.vox==sp+0x138+8+0x218;
        if(siteId==Bank)return a.vox==sp+0x138+8+(a.exact?0x218:0x258)+8+0x48;
        return !a.exact&&a.vox==sp+0x138+8+0x258;
    });
    if(!r)return;
    if(siteId==Bank)Emit(r->key,"bank lookup",{{"bank",Read(x.di)},{"eventId",Read(x.r14)},{"found",x.ax!=0}});
    if(siteId==ExactCharacter)Emit(r->key,"character lookup",{{"eventId",Read(x.r13)},{"voice",Read(x.r12+0x660)},
        {"found",x.ax!=0},{"takes",x.ax?Read<unsigned>(x.ax+24):0}},x.ax?nullptr:"missing bank entry");
    if(siteId==ExactResult&&r->direct&&(x.bx&255))r->accepted=true;
    if(siteId==ExactResult)Emit(r->key,"stock VOX result",{{"code",Read<unsigned>(x.bp-0x80)},{"accepted",x.bx&255}});
    if(siteId==Character)Emit(r->key,"character lookup",{{"eventId",Read(x.r12)},{"voice",Read(x.r13+0x660)},
        {"takes",x.ax?Read<unsigned>(x.ax+24):0}},x.ax?nullptr:"missing bank entry");
    if(siteId==Result)Emit(r->key,"stock VOX result",{{"code",Read<unsigned>(x.bp+0x50)},{"accepted",x.r14&255}});
    if(siteId==VoxReturn){
        r->accepted|=(x.ax&255)!=0;
        if(r->accepted&&r->direct)Observations(r->selected).Note(r->speaker,r->selected,now);
        const bool refused=!r->accepted&&!r->started&&(!r->direct||r->missed==missedEntry.load());
        if(refused){
            r->refused=r->ended=true;
            addedLines[r->key.victimHost].End(r->key.request);
        }
        Emit(r->key,"VOX return",{{"accepted",x.ax&255}},refused?"stock refused":(x.ax&255)?nullptr:"uncertain");r->vox=0;
    }
}

extern "C" void NrSpeechObserve(unsigned id,Registers* regs,U sp){
    const U call=id==site::Vox||id==site::VoxReturn?std::exchange(voxCall,0):voxCall;
    if(!ready.load(std::memory_order_relaxed))return;
    const auto now=GetTickCount64();
    const auto started=id==site::Start?Read(Read(regs->r14)):0;
    if(started)r15_audio::VoiceStarted(regs->di,started,now);
    if(started&&voice_rows::Effort(started)){
        const U component=regs->di;
        const auto generation=Read<unsigned>(component+0x58);
        const auto slot=Read(component+0x50);
        efforts.Start(effortScope.load(),slot,Body(slot,generation),generation,regs->r15,
            Read<unsigned>(regs->r15+0x94),now);
    }
    if(id==site::End)efforts.End(regs->bx,Read<unsigned>(regs->bx+0x94));
    if(id!=site::Script&&id!=site::AiApproach&&id!=site::Manager&&id!=site::Process&&
       id!=site::Start&&id!=site::Vox&&id!=site::Take&&now>recentUntil.load(std::memory_order_relaxed))return;
    if(id==site::Manager&&!Stage(regs->dx))return;
    if(id==site::Process&&!Stage(regs->dx)&&!Event(regs->dx))return;
    Guard lock;
    if(!lock.held){
        if(id==site::Vox||id==site::ExactResult)++missedEntry;
        if(id==site::Script&&regs->dx>=2&&regs->r8){
            const auto event=Read(regs->r8);
            Observations(event).Miss(Read(regs->r8+8),event,now);
        }
        if(id==site::Manager&&regs->r8)recentLines.Miss(Read(regs->r9),regs->dx,now);
        if(id==site::Vox||id==site::Start){
            const U e=id==site::Vox?Read(regs->dx):Read(Read(regs->r14));
            if(LineKind(e)){
                const U component=id==site::Vox?regs->cx:regs->di;
                Observations(e).Miss(Name(Body(Read(component+0x50),Read<unsigned>(component+0x58))),e,now);
            }
        }
        return;
    }
    // Stock's no-roles exit keeps manager cleanup and the caller's arguments intact.
    if(id==site::Manager&&regs->dx==Save&&regs->r8>=2)
        for(const auto& r:requests)if(r.direct&&r.key.stage==5&&r.key.scope==context.scope&&now-r.stamp<LineWindow&&
            r.speaker==Read(regs->r9)&&r.listener==Read(regs->r9+8)){regs->r8=0;Emit(r.key,"duplicate save refused");return;}
    if(id<site::Vox)Decision(id,*regs,sp,now);else Presentation(id,*regs,sp,now,call);
}
extern "C" {
unsigned NrSpeechActive{};
U NrSpeechFilter[3]{};
void NrSpeechScript();
void NrSpeechNoSpeaker();
void NrSpeechAiApproach();
void NrSpeechManager();
void NrSpeechManagerReturn();
void NrSpeechRoute();
void NrSpeechPending();
void NrSpeechAllocate();
void NrSpeechEnqueue();
void NrSpeechProcess();
void NrSpeechRole();
void NrSpeechSpeakerGate();
void NrSpeechProcessExit();
void NrSpeechSelect();
void NrSpeechSelectorGate();
void NrSpeechMap();
void NrSpeechRow();
void NrSpeechRange();
void NrSpeechValue();
void NrSpeechExists();
void NrSpeechSingle();
void NrSpeechMerged();
void NrSpeechBest();
void NrSpeechSelectionExit();
void NrSpeechVox();
void NrSpeechBank();
void NrSpeechCharacter();
void NrSpeechVoxReturn();
void NrSpeechResult();
void NrSpeechTake();
void NrSpeechStart();
void NrSpeechInterrupt();
void NrSpeechStop();
void NrSpeechEnd();
void NrSpeechSubtitle();
void NrSpeechExactCharacter();
void NrSpeechExactResult();
void* NrSpeechStock[retail::speech::Pins.size()]{};
}
constexpr std::array observers{
    &NrSpeechScript,
    &NrSpeechNoSpeaker,
    &NrSpeechAiApproach,
    &NrSpeechManager,
    &NrSpeechManagerReturn,
    &NrSpeechRoute,
    &NrSpeechPending,
    &NrSpeechAllocate,
    &NrSpeechEnqueue,
    &NrSpeechProcess,
    &NrSpeechRole,
    &NrSpeechSpeakerGate,
    &NrSpeechProcessExit,
    &NrSpeechSelect,
    &NrSpeechSelectorGate,
    &NrSpeechMap,
    &NrSpeechRow,
    &NrSpeechRange,
    &NrSpeechValue,
    &NrSpeechExists,
    &NrSpeechSingle,
    &NrSpeechMerged,
    &NrSpeechBest,
    &NrSpeechSelectionExit,
    &NrSpeechVox,
    &NrSpeechBank,
    &NrSpeechCharacter,
    &NrSpeechVoxReturn,
    &NrSpeechResult,
    &NrSpeechTake,
    &NrSpeechStart,
    &NrSpeechInterrupt,
    &NrSpeechStop,
    &NrSpeechEnd,
    &NrSpeechSubtitle,
    &NrSpeechExactCharacter,
    &NrSpeechExactResult,
};


bool Prepare(U base){
    if(!enabled)return true;
    image=base;
    voice_rows::Verify(base);
    static_assert(observers.size()==site::Pins.size());
    for(unsigned i=0;i<observers.size();++i){
        const auto& p=site::Pins[i];
        if(!pin_match::Matches(base,p)){failedSite=i+1;return false;}
    }
    for(unsigned i=0;i<observers.size();++i){
        if(MH_CreateHook(reinterpret_cast<void*>(base+site::Pins[i].rva),
            reinterpret_cast<void*>(observers[i]),&NrSpeechStock[i])!=MH_OK){
            failedSite=i+1;
            for(unsigned j=0;j<i;++j)MH_RemoveHook(reinterpret_cast<void*>(base+site::Pins[j].rva));
            return false;
        }
    }
    NrSpeechFilter[0]=base+site::Pins[site::Single].rva;
    NrSpeechFilter[1]=base+site::Pins[site::Merged].rva;
    NrSpeechFilter[2]=base+site::Pins[site::Row].rva;
    NrSpeechActive=1;
    ready=true;return true;
}
}
