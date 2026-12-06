// Included after the existing player hit context. Retail's personal melee camera
// filters are separate VM commands from the hit that updates HP and the body.
namespace screen {
namespace camera=partner_melee_camera;
inline constexpr Id Punch=nr_runner::Sid("*zgame-player-damage-punch*"),
    PunchNoDof=nr_runner::Sid("*zgame-player-damage-punch-no-dof*"),
    Struggle=nr_runner::Sid("*zgame-player-damage-struggle*"),
    Spike=nr_runner::Sid("*zgame-player-damage-struggle-spike*");
inline constexpr Id Override=nr_runner::Sid("override-render-settings");
inline constexpr std::uintptr_t Object=0x411f2d0,Primitive=0xd52eb0,PushReturn=0xd53016;
inline bool Personal(Id cue){return cue==Punch||cue==PunchNoDof||cue==Struggle||cue==Spike;}
using Fn=camera::Function;
struct Op {std::uint8_t code{},dest{},arg{},b{};unsigned upper{};};
static_assert(sizeof(Op)==8);
struct Script {
    Fn fn{};
    unsigned constants{};
    bool At(unsigned pc,Op& op)const{
        return pc<fn.count&&mem::Read(fn.code+sizeof(Op)*pc,op)&&!op.upper;
    }
    bool Is(unsigned pc,unsigned code,unsigned dest,unsigned arg,unsigned b=0)const{
        Op op{};return At(pc,op)&&op.code==code&&op.dest==dest&&op.arg==arg&&op.b==b;
    }
    bool Symbol(unsigned pc,unsigned code,unsigned dest,Id name)const{
        Op op{};Id value{};
        return At(pc,op)&&op.code==code&&op.dest==dest&&!op.b&&op.arg<constants&&
            mem::Read(fn.constants+sizeof(Id)*op.arg,value)&&value==name;
    }
};
struct Proof {
    Id cue{},scope{};
    nr_enemy::Link link{};
    Owner owner{Owner::Unknown};
    std::array<guest_combat::Actor,2> actors{};
    std::array<mem::Handle,2> seats{};
};
inline r21_enemy_evaluation::FiberValues<Proof> active;
inline std::atomic<bool> ready{};
inline bool Current(const Proof& proof){
    if(!Active()||!r97_melee::SameRoute(proof.link,proof.scope,GetTickCount64()))return false;
    for(unsigned i=0;i<2;++i){
        const auto body=mem::Resolve(proof.seats[i]);const auto& actor=proof.actors[i];
        if(!body||proof.seats[i]!=mem::Seat(i)||proof.seats[i].generation!=actor.handle.generation||
           !actor.Matches(body))return false;
    }
    return true;
}
// The caller preserves the input roles in r1/r2. Match the stock instructions
// that feed the command, including which player's "hold-screen-effects-time"
// the authored struggle uses when a flash can belong to either participant.
inline unsigned Role(const Script& script,const camera::Frame& frame,unsigned call,Id cue){
    const bool event=frame.argc==12;
    const unsigned work=event?12u:6u;
    if(call<25||!script.Is(call,28,work,work,9)||
       !script.Symbol(call-19,21,work,Override)||!script.Symbol(call-18,74,work+1,cue))return 0;
    // Native VM moves its first three arguments into these saved registers.
    for(unsigned i=0;i!=3;++i)if(!script.Is(i,67,i,49+i))return 0;
    const auto witness=[&](unsigned distance,Id predicate,Id fact)->unsigned{
        if(call<distance)return 0;
        const unsigned start=call-distance;Op operand{};
        if(!script.Symbol(start,21,work,predicate)||!script.At(start+1,operand)||operand.code!=67||
           operand.dest!=work+1||(operand.arg!=1&&operand.arg!=2)||operand.b)return 0;
        if(fact&&!script.Symbol(start+2,74,work+2,fact))return 0;
        if(!fact&&(!script.Is(start+2,67,49,work+1)||!script.Is(start+3,28,work,work,1)))return 0;
        return operand.arg;
    };
    if(!event){
        if(cue!=Punch&&cue!=PunchNoDof)return 0;
        const unsigned first=cue==Punch?47u:73u;
        return witness(first,nr_runner::Sid("is-player?"),0)==2||
            witness(first+6,nr_runner::Sid("is-player?"),0)==2?2u:0u;
    }
    if(cue==Spike){
        const auto who=witness(25,nr_runner::Sid("melee-fact-set-time"),nr_runner::Sid("hold-screen-effects-time"));
        if(who)return who;
    }
    if(cue!=Spike&&cue!=Struggle)return 0;
    // The timed hold comparison uses r13 as its callee and r14 for the subject.
    const unsigned distance=cue==Struggle?27u:49u;
    if(call<distance)return 0;
    const unsigned at=call-distance;
    return script.Symbol(at,21,13,nr_runner::Sid("melee-fact-get-float"))&&
        script.Is(at+1,67,14,2)&&script.Symbol(at+2,74,15,nr_runner::Sid("wait-time-screen-effects"))?2u:0u;
}
inline unsigned AuthoredRole(const camera::Frame& frame,const Id* args,const Id* result,Id object,Id cue){
    if((frame.argc!=6&&frame.argc!=12)||!frame.nextPc)return 0;
    const auto work=frame.argc;
    const auto argv=reinterpret_cast<Id>(args);
    if(argv<camera::ArgOffset||reinterpret_cast<Id>(result)!=argv-camera::ArgOffset+offsetof(camera::Frame,registers)+sizeof(Id)*work||
       frame.registers[work]!=object)return 0;
    Script script{};
    if(!mem::Read(frame.function,script.fn))return 0;
    const auto& f=script.fn;
    if(!f.code||!f.constants||f.marker!=0xdeadbeef1337f00dULL||f.kind!=nr_runner::Sid("function")||
       f.name!=(work==6?nr_runner::Sid("melee-hit-func"):nr_runner::Sid("melee-event-script-func"))||
       !f.count||f.count>65536||frame.nextPc>f.count||f.size<12+4ull*f.count||
       (f.size-12)%4||(f.size-12)/4-f.count>256)return 0;
    script.constants=static_cast<unsigned>((f.size-12)/4-f.count);
    if(f.code>UINTPTR_MAX-8ull*f.count||f.constants>UINTPTR_MAX-8ull*script.constants)return 0;
    return Role(script,frame,frame.nextPc-1,cue);
}
inline bool Bind(const camera::Frame& frame,unsigned role,Proof& proof){
    if(role!=1&&role!=2)return false;
    const Id id=frame.registers[role];
    if(id!=camera::seats::PlayerId&&id!=camera::seats::PartnerId)return false;
    const unsigned seat=id==camera::seats::PlayerId?0u:1u;
    proof.seats={mem::Seat(0),mem::Seat(1)};
    for(unsigned i=0;i<2;++i)proof.actors[i]=guest_combat::Identify(mem::Resolve(proof.seats[i]));
    if(proof.actors[0].id!=camera::seats::PlayerId||proof.actors[1].id!=camera::seats::PartnerId||
       !r26_melee_camera::IsRemoteRequester(mem::Resolve(proof.seats[1])))return false;
    if(frame.argc==12){
        mem::Handle participant{};
        const auto action=frame.registers[10];
        if(!camera::CurrentEvent(frame)||!mem::Read(action+0x1108+(role-1)*sizeof(participant),participant)||
           participant.generation!=proof.seats[seat].generation||mem::Resolve(participant)!=mem::Resolve(proof.seats[seat]))return false;
    }else{
        std::uintptr_t hit{};
        if(!frame.registers[0]||!mem::Read(frame.registers[0]+0xc0,hit)||hit!=frame.function)return false;
    }
    proof.scope=enemies::scopeVersion.load();proof.link=enemies::CurrentLink();
    proof.owner=seat==0?Owner::Physical:Owner::Partner;
    return Current(proof);
}
template<auto Stock>
bool Dispatch(void* object,const Id* args,unsigned count,Id* result,void* context,Id caller){
    const auto binding=reinterpret_cast<Id>(object);
    if(binding!=mem::game+Object||!ready.load(std::memory_order_relaxed))
        return Stock(object,args,count,result,context,caller);
    const auto error=GetLastError();Proof proof{};camera::Frame frame{};Id entry{};
    const auto argv=reinterpret_cast<Id>(args);
    const bool candidate=context==object&&caller==camera::CallFfReturn&&count==9&&args&&result&&
        mem::Read(argv,proof.cue)&&Personal(proof.cue)&&Active()&&
        mem::Read(binding+8,entry)&&entry==mem::game+Primitive&&argv>=camera::ArgOffset&&mem::Read(argv-camera::ArgOffset,frame);
    const auto role=candidate?AuthoredRole(frame,args,result,binding,proof.cue):0;
    const bool matched=role&&Bind(frame,role,proof);
    struct Call {void* object;const Id* args;unsigned count;Id* result;void* context;Id caller;bool answer;};
    Call call{object,args,count,result,context,caller,false};SetLastError(error);
    active.Within(matched?&proof:nullptr,[](void* raw){
        auto& c=*static_cast<Call*>(raw);c.answer=Stock(c.object,c.args,c.count,c.result,c.context,c.caller);
    },&call);
    return call.answer;
}
inline Owner Authored(Id caller,Id cue){
    if(caller!=mem::game+PushReturn||!Personal(cue)||!active.Any())return Owner::Unknown;
    const auto* proof=active.Current();
    if(!proof||proof->cue!=cue||!Current(*proof))return Owner::Unknown;
    Record r{};r.link=proof->link;r.kind=Kind::Post;r.owner=proof->owner;r.skipped=r.owner==Owner::Partner;
    r.cue=cue;r.authored=true;journal.Add(r);return r.owner;
}
}
