// Included in player_feedback after the hit and action scopes are defined.
namespace personal {
namespace cam=partner_melee_camera;
using namespace ::standalone::impact;
constexpr Id Local=cam::seats::PlayerId,Remote=cam::seats::PartnerId;
constexpr Id ShakeObject=0x3d59400,PadObject=0x93407f0,ShakeReturn=0x409e85,ImpactReturn=0xaea8f5;
struct Script:screen::Script {
    unsigned count{};
    bool Load(const cam::Frame& frame){
        if(!frame.function||!frame.nextPc||!mem::Read(frame.function,fn)||!fn.code||!fn.constants||
           fn.marker!=0xdeadbeef1337f00dULL||fn.kind!=nr_runner::Sid("function")||
           !fn.count||fn.count>65536||frame.nextPc>fn.count||fn.size<12+4ull*fn.count||
           (fn.size-12)%4||(fn.size-12)/4-fn.count>256)return false;
        constants=unsigned((fn.size-12)/4-fn.count);count=fn.count;
        return fn.code<=UINTPTR_MAX-8ull*count&&fn.constants<=UINTPTR_MAX-8ull*constants;
    }
    bool KnownCallback()const{
        // An unrecognized branch can jump over the local player predicate.
        // Only the complete archived program and constant table authorize suppression.
        struct Program {unsigned ops,symbols;Id fingerprint;};
        static constexpr Program programs[]{
            {63,10,0x34fbf42c3f7487b1ULL},
            {628,61,0x6a8baa63a70f88d0ULL},
            {628,61,0x7a86be34c3e97caeULL},
            {628,62,0xc788d46f30a780d1ULL},
            {3034,113,0xacb77eae3caeed11ULL},
        };
        if(count+constants>3147)return false;
        Id fingerprint=0xcbf29ce484222325ULL;
        const auto append=[&](Id address,unsigned bytes){
            std::array<std::uint8_t,512> data;
            while(bytes){
                const unsigned n=(std::min)(bytes,512u);
                if(!mem::ReadBytes(address,data.data(),n))return false;
                for(unsigned i=0;i<n;++i)fingerprint=(fingerprint^data[i])*0x100000001b3ULL;
                address+=n;bytes-=n;
            }
            return true;
        };
        if(!append(fn.code,count*8)||!append(fn.constants,constants*8))return false;
        for(const auto& program:programs)
            if(program.ops==count&&program.symbols==constants&&program.fingerprint==fingerprint)return true;
        return false;
    }
    bool Helper(unsigned n,unsigned symbols,Id expected)const{
        std::array<std::uint8_t,84*8> data{};
        return count==n&&constants==symbols&&(n+symbols)*8<=data.size()&&
            mem::ReadBytes(fn.code,data.data(),n*8)&&mem::ReadBytes(fn.constants,data.data()+n*8,symbols*8)&&
            pin_match::Hash({data.data(),(n+symbols)*8})==expected;
    }
};
struct Proof {
    Row row{};
    Players players{};
    cam::Frame origin{};
    Id frame{},hit{},binding{};
    bool pad{},bound{};
};
inline r21_enemy_evaluation::FiberValues<Proof> active;
inline bool Live(const Players& p){
    const auto now=GetTickCount64();const auto link=enemies::channel.TryContext(now);
    return Active()&&p.scope&&p.scope==enemies::scopeVersion.load()&&link.Fresh(now)&&
        link.Same(p.link)&&link.host==p.link.host&&p.local&&p.remote&&p.local!=p.remote&&
        p.physical.handle==mem::Seat(0)&&p.partner.handle==mem::Seat(1)&&
        p.physical.Matches(p.local)&&p.partner.Matches(p.remote)&&
        animation::OwnedEncounterPartner(p.partner.handle,p.remote,link.run);
}
inline Players Capture(){
    Players p{};if(!Active())return p;
    p.scope=enemies::scopeVersion.load();p.link=enemies::channel.TryContext(GetTickCount64());
    p.local=mem::Player(0);p.remote=mem::Player(1);
    p.physical=guest_combat::Identify(p.local);p.partner=guest_combat::Identify(p.remote);
    return Live(p)?p:Players{};
}
inline bool Registered(Cast& c){
    cam::Handles handles{};
    if(!c.action||!mem::Read(c.action+0x94,c.generation)||!c.generation||
       !mem::Read(c.action+0xe90,c.definition)||!c.definition||!mem::Read(c.definition,c.move)||
       !mem::Read(c.action+0x1108,handles))return false;
    for(unsigned i=0;i<4;++i){
        const auto& h=handles[i];if(!h.slot&&!h.generation)continue;
        const auto actor=mem::Resolve(h);
        if(!actor||!mem::Read(actor+0xc0,c.ids[i])||!c.ids[i]||mem::Resolve(h)!=actor)return false;
        c.slots[i]=h.slot;c.generations[i]=h.generation;
    }
    unsigned generation{};cam::Handles check{};
    return mem::Read(c.action+0x94,generation)&&generation==c.generation&&
        mem::Read(c.action+0x1108,check)&&check==handles;
}
inline bool ReadCast(const Proof& p,Cast& c){
    cam::Frame f{};
    if(!p.frame||!mem::Read(p.frame,f)||f.function!=p.origin.function||f.argc!=p.origin.argc||
       f.nextPc!=p.origin.nextPc||f.registers!=p.origin.registers)return false;
    const auto& a=f.registers;
    if(f.argc==12){
        c.action=a[10];c.row=a[11];
        if(!cam::CurrentEvent(f)||!Registered(c)||c.definition!=a[0]||c.ids[0]!=a[1]||c.ids[1]!=a[2]||
           (a[3]==Local&&c.ids[2]!=Local))return false;
    }else{
        Id callback{};
        if(!a[0]||!mem::Read(a[0]+0xc0,callback)||callback!=f.function)return false;
        if(const auto* hit=activeHit.Current()){
            const auto& original=hit->players;
            if(original.scope!=p.players.scope||original.local!=p.players.local||original.remote!=p.players.remote||
               original.physical.handle!=p.players.physical.handle||original.partner.handle!=p.players.partner.handle)return false;
        }
        const auto* t=activeAction.Current();
        if(t&&t->action){
            c.action=t->action;
            if(!Registered(c)||c.definition!=a[0])return false;
        }else{
            c.definition=a[0];if(!mem::Read(c.definition,c.move))return false;
        }
        // A free strike can acquire its victim only at contact. Do not
        // substitute a different registered body for either saved argument.
        for(unsigned i=0;i<2;++i){
            if(c.ids[i]&&c.ids[i]!=a[i+1])return false;
            c.ids[i]=a[i+1];
        }
    }
    for(unsigned i=0;i<2;++i){
        const auto h=mem::Seat(i);const auto body=mem::Resolve(h);
        const auto& actor=i?p.players.partner:p.players.physical;
        if(!body||h!=actor.handle||actor.id!=(i?Remote:Local)||!actor.Matches(body))return false;
        c.seats[i]=h.slot;c.lives[i]=h.generation;
        for(unsigned j=0;j<2;++j)if(c.ids[j]==actor.id){
            if(c.slots[j]&&(c.slots[j]!=h.slot||c.generations[j]!=h.generation))return false;
            c.slots[j]=h.slot;c.generations[j]=h.generation;
        }
    }
    return Live(p.players);
}
inline Role Origin(Proof& p,const Id* args,unsigned count,const Id* result){
    const Id argv=reinterpret_cast<Id>(args);
    if(!args||!result||argv<cam::ArgOffset||count!=(p.pad?2u:7u))return Role::Unknown;
    p.frame=argv-cam::ArgOffset;auto& f=p.origin;Script s{};
    if(!mem::Read(p.frame,f)||!s.Load(f)||f.argc>12||f.registers[f.argc]!=p.binding||
       reinterpret_cast<Id>(result)!=p.frame+offsetof(cam::Frame,registers)+8*f.argc)return Role::Unknown;
    // Require a personal melee channel as well as the role test. An
    // environmental effect can be authored inside the very same callback.
    if(!PersonalCue(p.pad,p.row.cue))return Role::Unknown;
    Id command=nr_runner::Sid("start-rumble");bool native=true;
    if(!p.pad){
        Id channel{};
        if(!mem::Read(argv,channel)||channel!=(f.argc==4?nr_runner::Sid("script-user-func-shake"):
           nr_runner::Sid("melee-camera-shake")))return Role::Unknown;
        command=nr_runner::Sid("camera-animation-enable");
        if(f.argc==4){
            if(f.nextPc!=20||!s.Helper(21,4,0xc8261dc99d332d10ULL)||f.registers[0]!=p.row.cue)return Role::Unknown;
            p.frame=f.parent;
            if(!p.frame||!mem::Read(p.frame,f)||!s.Load(f))return Role::Unknown;
            native=false;count=4;command=nr_runner::Sid("camera-shake");
            if(f.argc==4){
                if(f.nextPc!=69||!s.Helper(71,13,0x07db8e975e25981cULL))return Role::Unknown;
                p.frame=f.parent;
                if(!p.frame||!mem::Read(p.frame,f)||!s.Load(f))return Role::Unknown;
                command=nr_runner::Sid("camera-shake-melee");
            }
        }
    }
    if((f.argc!=6&&f.argc!=12)||s.fn.name!=(f.argc==6?nr_runner::Sid("melee-hit-func"):
       nr_runner::Sid("melee-event-script-func")))return Role::Unknown;
    p.row.function=f.function;p.row.pc=f.nextPc;
    return s.KnownCallback()?Guard(s,f.argc,f.nextPc-1,command,count,native):Role::Unknown;
}
template<auto Stock>
bool Dispatch(void* object,const Id* args,unsigned count,Id* result,void* context,Id caller){
    const auto binding=reinterpret_cast<Id>(object);
    if((binding!=mem::game+ShakeObject&&binding!=mem::game+PadObject)||!screen::ready.load())
        return Stock(object,args,count,result,context,caller);
    const auto error=GetLastError();Proof p{};p.binding=binding;p.pad=binding==mem::game+PadObject;
    auto& r=p.row;r=Begin(Site::Script,caller);r.request=++ring.requests;
    if(const auto* outer=active.Current())r.parent=outer->row.request;
    if(const auto* hit=activeHit.Current())p.hit=r.hit=hit->id;
    Id entry{};r.target=binding;r.context=reinterpret_cast<Id>(context);
    if(args&&count>(p.pad?0u:1u))mem::Read(reinterpret_cast<Id>(args)+(p.pad?0:8),r.cue);
    if(context==object&&caller==cam::CallFfReturn&&Active()&&mem::Read(binding+8,entry)&&
       entry==mem::game+(p.pad?0x1b777b0:0x409cf0)){
        r.role=Origin(p,args,count,result);
        if(r.role!=Role::Unknown){
            r.cast={};p.players=Capture();p.bound=p.players.scope&&ReadCast(p,r.cast);
            r.subject=r.role==Role::Either?(r.cast.ids[0]==Local||r.cast.ids[1]==Local?Local:
                r.cast.ids[0]==Remote||r.cast.ids[1]==Remote?Remote:0):p.origin.registers[unsigned(r.role)];
            r.reason=p.bound?Decide(r.role,r.cast,r.cast,Local,Remote,false,true):Reason::Unverified;
        }
    }
    Save(r,r.subject==Remote,false);
    struct Call {void* object;const Id* args;unsigned count;Id* result;void* context;Id caller;bool answer;};
    Call c{object,args,count,result,context,caller,false};SetLastError(error);
    active.Within(&p,[](void* raw){
        auto& v=*static_cast<Call*>(raw);v.answer=Stock(v.object,v.args,v.count,v.result,v.context,v.caller);
    },&c);return c.answer;
}
inline Reason ResolveCue(Row& r,bool pad){
    const auto* h=activeHit.Current();if(h)r.hit=h->id;
    if(!pad&&r.caller==ImpactReturn&&h){
        r.role=Role::Defender;r.subject=h->owner==Owner::Physical?Local:Remote;
        if(h->owner==Owner::Physical)return Reason::Local;
        mem::Handle source{};
        if(!h->event||!mem::Read(h->event+8,source))return Reason::Unverified;
        const auto body=mem::Resolve(source);const auto actor=guest_combat::Identify(body);
        if(!body||!actor.Matches(body)||actor.handle.slot!=source.slot||actor.handle.generation!=source.generation||!Live(h->players)||h->body!=h->players.remote)return Reason::Changed;
        r.cast.ids[0]=actor.id;r.cast.ids[1]=Remote;r.cast.slots[0]=source.slot;r.cast.slots[1]=h->players.partner.handle.slot;
        r.cast.generations[0]=source.generation;r.cast.generations[1]=h->players.partner.handle.generation;
        if(const auto* t=activeAction.Current();t&&t->action){
            Cast cast{};cast.action=t->action;if(!Registered(cast))return Reason::Changed;
            for(auto id:cast.ids)if(id==Local)return Reason::Local;
        }
        return body==h->players.local||actor.id==Local?Reason::Local:Reason::Partner;
    }
    const auto* p=active.Current();
    if(!p||p->pad!=pad||(!pad&&r.caller!=ShakeReturn))return Reason::Unrelated;
    r.parent=p->row.request;r.cast=p->row.cast;r.role=p->row.role;r.subject=p->row.subject;
    r.function=p->row.function;r.pc=p->row.pc;
    if(!p->bound||!r.cue||p->row.cue!=r.cue)return Reason::Unverified;
    if(p->hit!=r.hit)return Reason::Nested;
    if(h&&h->owner==Owner::Physical)return Reason::Local;
    Cast current{};if(!ReadCast(*p,current))return Reason::Changed;
    return Decide(r.role,p->row.cast,current,Local,Remote,p->hit!=r.hit,true);
}
using PadFn=void(__fastcall*)(unsigned,Id,Id);
inline PadFn stockPad{};
inline void __fastcall Pad(unsigned pad,Id cue,Id settings){
    const auto error=GetLastError();auto r=Begin(Site::Pad,0x1b7785e);
    r.index=pad;r.cue=cue;r.anchor=settings;r.request=++ring.requests;r.reason=ResolveCue(r,true);
    r.skipped=r.reason==Reason::Partner;SetLastError(error);
    if(!r.skipped)stockPad(pad,cue,settings);
    Save(r,r.subject==Remote,true);
}
}
