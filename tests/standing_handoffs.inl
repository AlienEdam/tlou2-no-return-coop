// SPDX-License-Identifier: GPL-3.0-only
// Inside standing_preparation_tests. Simulate the platform inputs and run
// the actual command, cursor and playback code.
namespace handoff {
using namespace standalone::grab_replay;
namespace obs=standalone::obs;
enum class Path { StockFirst, Fallback, TakeOver };
enum class First { Bound, Late, Torn, Missing };
struct Input {
    Path path{};
    First first{};
    unsigned role{};
    bool alias{},ownState{},ordered{},borrowOther{};
};
struct Actor {
    struct Handle {Id slot;unsigned generation;} handle;
    Id id;
    bool Matches(Id object)const{return object==id+100;}
};
struct Registry {
    RoleFits assets{};
    std::array<Id,2> registered{},layer{};
    Id LayerId(const Request& r,unsigned i,Id,Id)const{
        return registered[i]==r.cue.move.clips[i]?layer[i]:0;
    }
    void Watch(const Request&,const auto&,const auto&,Id){}
};
struct Script {
    Registry& registry;
    const Input& input;
    unsigned starts[2]{},fades[2]{};
    bool PlayLayer(Id actor,Id clip,void*,float,float,auto current,Id* command){
        const unsigned i=unsigned(actor-10);
        sim::Check(i<2&&clip==standingClips[i]&&current()&&!starts[i]++,"duplicate or misnamed play");
        *command=50+i;
        if(i!=input.role||input.first!=First::Missing)registry.layer[i]=3300;
        return true;
    }
    bool Fade(Id actor,Id clip,float){
        const unsigned i=unsigned(actor-10);
        sim::Check(i<2&&clip==standingClips[i]&&!fades[i]++,"duplicate or misnamed fade");
        registry.layer[i]=0;return true;
    }
};
struct Vm {
    Input input;
    Image& image;
    std::array<Actor,2> actors{{{{21,3},10},{{22,4},11}}};
    std::array<Id,2> bodies{110,111};
    Registry scene{};
    Script script{scene,input};
    Request fill{},stock{};
    RoleFits fit{};
    Id clockMs{};
    bool unreadable{},stockActive{},changed{};
    End stopped{};
    int reference{};
    Vm(Input in,Image& memory,const Request& plan,unsigned delay):input(in),image(memory),fill(plan),clockMs(delay){
        fill.cue.elapsed=delay;fill.cue.length=2034;
        fill.bite.seconds={61.f/30.f,61.f/30.f};
        stock=fill;stock.cue.standing=false;stock.cast.successor=true;
        stockActive=in.path==Path::StockFirst;
        for(unsigned i=0;i<2;++i){
            const Id clip=standingClips[i],name=in.alias&&i==in.role?clip+1:clip;
            const bool ordered=in.ordered&&i==0;
            fit[i]=st::Resolve(clip,[&](Id){
                st::Clip c{};c.complete=true;c.controller=600+i;c.skeleton=10000+i;
                c.art=4000;c.data=4200;c.frames=62;c.fps=30.f;c.found=name;
                c.bodyHierarchy=17;c.clipHierarchy=ordered?18:17;return c;
            },[&](const auto&,unsigned& source,unsigned& target){
                source=19;target=22;return ordered?hc::Decision::Mapped:hc::Decision::Same;
            }).Bound();
            scene.registered[i]=in.ownState?name:clip;
            if(in.borrowOther&&i!=in.role)scene.layer[i]=3300;
        }
        stock.localFit=fit;
    }
    Id GetTickCount64()const{return clockMs;}
    Vm& Channel(){return *this;}
    Request Waiting(Id)const{return {};}
    const char* WaitRefusal(const Request&,End&)const{return nullptr;}
    bool LiveActors(const Request&)const{return true;}
    bool Compatible(const Request&)const{return true;}
    bool Same(unsigned,const Request&)const{return true;}
    bool StillHeld(const Request&,Actor)const{return true;}
    bool OrdinarySource()const{return false;}
    bool Visible(unsigned i,const Request&,const Instance& token)const{return token.asset==fit[i]&&token.sampler==7000;}
    void Unwatch(){scene.assets={};}
    End Check(const Request&,bool,bool)const{return End::None;}
    Request Visual(Id,End&,End=End::None,const WaitCheck& ={})const{return stockActive?stock:Request{};}
    Request Fallback(Id,const Request* =nullptr)const{return fill;}
    bool StartVisual(const Request&,Id,unsigned)const{return true;}
    void LocalBite(const Request&,Id,const auto&,End){sim::Check(false,"unexpected local bite interception");}
    End StopVisual(const Request&,Id,End why){stopped=why;stockActive=false;return why;}
    bool Prepare(const Request&,std::array<float,2>& seconds,Id)const{seconds=fill.bite.seconds;return true;}
    FitResult Fit(const Request&,std::array<float,2>& seconds,Id){
        scene.assets=fit;seconds=fill.bite.seconds;return FitResult::Clear;
    }
    std::optional<pc::Cursor> ScanRole(const Request& r,unsigned i,Id,Id,unsigned pass,bool* complete,
                                       bool=false,st::Asset asset={})const{
        if(pass==1&&i==input.role&&(input.first==First::Late||input.first==First::Torn)){
            if(complete)*complete=input.first==First::Late;
            return {};
        }
        image.Set(600+0x20,scene.layer[i]?1u:0u);
        image.Set(3200,scene.layer[i]);
        if(scene.layer[i]){
            image.Set(scene.layer[i]+0x108,scene.registered[i]);
            image.Set(scene.layer[i]+0x130,Id{5000});
        }
        image.Set(4000+0x18,fit[i].name);
        image.Set(4000+0x38,Id{changed&&i==input.role?4300u:4200u});
        image.Set(7000+0x78,float(clockMs)/2034.f);
        return pc::SampleWith(100,r.cue.move.clips[i],[&](Id at,auto& value){
            if(at>image.bytes.size()-sizeof value)return false;
            std::memcpy(&value,image.bytes.data()+at,sizeof value);return true;
        },complete,{},false,nullptr,asset);
    }
    std::optional<float> Phase(unsigned i,const Request& r,Instance& token){
        return SampleStanding(i,r,token,clockMs);
    }
    Cleanup Fade(unsigned i,const Request&,Instance& token){
        if(token.borrowed)return Cleanup::Borrowed;
        if(scene.layer[i]&&token.instance==scene.layer[i])script.Fade(token.actor,token.clip,0.f);
        return Cleanup::Gone;
    }
    #include "../src/standing_commands.inl"
};

// Stock can read only the requested name before a fit. A command waiting
// for a clock requires a registered layer under that exact name. Compute
// the end independently from the fixture's frame rate and polling interval.
struct Expected {
    bool direct{},pinned{},active{};
    unsigned end{};
    explicit Expected(const Input& in){
        direct=in.path==Path::StockFirst&&in.first==First::Bound&&!in.alias;
        const bool needsPin=in.first!=First::Bound||(in.alias&&in.path==Path::StockFirst);
        pinned=needsPin&&in.first!=First::Missing&&!(in.ownState&&in.alias);
        active=!needsPin||pinned;
        end=((61*1000+30*16-1)/(30*16))*16;
    }
};
inline void Replay(Image& image,const Request& plan,Input in,unsigned delay,unsigned fault=0){
    const Expected want(in);
    Vm vm(in,image,plan,delay);
    Driver driver{};
    auto& p=driver.play;
    const auto tick=[&](unsigned at){
        vm.clockMs=at;vm.fill.cue.elapsed=vm.stock.cue.elapsed=at;
        return driver.Tick(vm,vm,at,0);
    };
    const bool running=tick(delay);
    sim::Check(running==want.active,"wrong first scan, retention or rejection");
    if(!running){
        sim::Check(vm.script.fades[in.role]==1&&!p.mask,"unregistered layer retained or cancellation missed");
        return;
    }
    auto& token=p.issued[in.role];
    sim::Check(p.mask==3&&p.deadline==2034&&token.instance==3300&&token.started==delay&&
               token.command==50+in.role&&token.unconfirmed==want.pinned&&
               token.retained==(in.path==Path::StockFirst&&!want.direct),"command receipt or deadline lost");
    const auto keys=[&]{
        for(unsigned i=0;i<2;++i){
            const auto& z=p.issued[i];
            const bool borrowed=in.borrowOther&&i!=in.role;
            sim::Check(z.asset&&z.asset==vm.fit[i]&&z.clip==standingClips[i]&&z.actor==10+i&&
                       z.slot==21+i&&z.generation==3+i&&z.body==110+i&&z.borrowed==borrowed&&
                       vm.script.starts[i]==unsigned(!borrowed),"incomplete fitted pair or replaced borrowed role");
        }
    };
    keys();
    if(fault==1)vm.changed=true;
    if(fault==2)vm.scene.layer[in.role]=3500;
    if(in.path==Path::TakeOver)vm.stockActive=true;
    if(fault==2){
        sim::Check(!tick(delay+16)&&vm.stopped==End::Replaced&&!vm.script.fades[in.role],"claimed a replacement");
        return;
    }
    if(fault==3){
        vm.scene.layer[in.role]=0;
        sim::Check(tick(delay+16)&&p.request.cue.standing&&vm.scene.assets==vm.fit&&p.confirmBy==450,
                   "missed takeover lost its watch or changed the deadline");
        vm.scene.layer[in.role]=3300;
    }
    sim::Check(tick(delay+(fault==3?32:16)),"early stop before confirmation");
    if(fault==1){
        sim::Check(token.unconfirmed&&!(p.confirmed&(1u<<in.role))&&tick(448)&&!tick(464)&&
                   vm.stopped==End::Missing,"changed data confirmed or confirmation timer moved");
        return;
    }
    sim::Check(!token.unconfirmed&&token.sampler==7000&&token.instance==3300&&
               (p.request.cue.standing?p.confirmed==3:want.direct||in.path==Path::TakeOver),
               "pair failed to bind the verified samplers");
    keys();
    sim::Check(tick(464)&&tick(want.end-16)&&!tick(want.end)&&vm.stopped==End::Bound,"wrong end frame");
    for(unsigned i=0;i<2;++i){
        const unsigned owned=unsigned(!in.borrowOther||i==in.role);
        sim::Check(vm.script.starts[i]==owned&&vm.script.fades[i]==owned,"borrowed fade or repeated command");
    }
}
inline unsigned Cross(Image& image,const Request& plan){
    unsigned n{};
    for(auto path:{Path::StockFirst,Path::Fallback,Path::TakeOver})
    for(unsigned role:{0u,1u})for(bool alias:{false,true})for(bool own:{false,true})
    for(auto first:{First::Bound,First::Late,First::Torn,First::Missing}){
        Replay(image,plan,{path,first,role,alias,own,true,false},16);
        ++n;
    }
    return n;
}
inline unsigned Review(Image& image,const Request& plan){
    unsigned n{};
    for(unsigned role:{0u,1u})for(bool ordered:{false,true})for(unsigned at:{16u,160u}){
        if(role&&at==160)continue;
        Input in{Path::StockFirst,First::Bound,role,true,false,ordered,false};
        Replay(image,plan,in,at);++n;
        in.borrowOther=true;
        Replay(image,plan,in,at);
        Replay(image,plan,in,at,1);
        Replay(image,plan,in,at,2);
        in.path=Path::TakeOver;in.first=First::Late;
        Replay(image,plan,in,at,3);
    }
    return n;
}
}
