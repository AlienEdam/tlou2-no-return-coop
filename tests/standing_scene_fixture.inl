// SPDX-License-Identifier: GPL-3.0-only
// Platform inputs for the per-seat offline VM. Like the native previous-pool
// reader, the earliest conclusive clearance result is on the following frame.
// Supply the same simulated layer to the decision's labeled read.
inline auto ScanRole(const Request& r,unsigned role,U,U body,unsigned,bool* complete,bool=false){
    return tracks::Sample(body,r.cue.move.clips[role],complete);
}
struct StandingScene {
    static U LayerId(const Request& r,unsigned role,U,U body){return LayerId(body,r.cue.move.clips[role]);}
    bool Rig(U body,U clip,float seconds,const Request&,unsigned,U)const{return Rig(body,clip,seconds);}
    static U LayerId(U,U clip){return (live&(1u<<Role(clip)))?Role(clip)+1:0;}
    U sent{},drawAt{},invisible{},noFloor{},blocked{},wrongRig{},slope{},delay{};
    static auto Read(const Actor& actor,U body,bool isVictim,const char*& failed){
        failed=isVictim?"victim action unreadable":"attacker action unreadable";
        return tracks::Current(actor,body,isVictim);
    }
    bool Rig(U,U,float)const{return !wrongRig;}
    FitResult Clearance(void*,const Request&,const std::array<U,2>&,const auto& points){
        if(!sent){sent=GetTickCount64();return FitResult::Wait;}
        if(GetTickCount64()<=sent+delay)return FitResult::Wait;
        for(unsigned i=0;i<2;++i)for(unsigned j=1;j<5;++j){
            const auto& p=points[i][j].position;
            if(noFloor==i+1||blocked==i+1||std::abs(p[1]-.001f*float(slope)*p[0])>.16f)return FitResult::Refuse;
        }
        return FitResult::Clear;
    }
    U since{},through{};
    std::array<U,2> resident{};
    unsigned mapped{};
    void Watch(const Request&,const auto&,const auto&,U until){since=GetTickCount64();through=until;}
    void Close(){sent=since=through=0;}
    bool Visible(unsigned i,const Request& r,const Instance& token)const{
#if __has_include("standing_draw.hpp")
        namespace draw=standing_draw_checks;
        const auto frame=GetTickCount64();
        if(frame<drawAt||frame>through||invisible==i+1||!token.sampler||!token.instance)return false;
        draw::Image program;
        const U name=resident[i]?resident[i]:r.cue.move.clips[i];
        const auto phase=(std::min)(1.f,float(r.cue.elapsed)/2034.f);
        program.Emit(token.body,name,(mapped&(1u<<i))!=0,phase);
        return draw::Draw(program,i,r.local?0:1,{token.body,token.slot,token.actor,r.cue.episode,r.scope,token.generation},
                          token.asset,token.phase,frame,since);
#else
        (void)i;(void)r;(void)token;
        return false;
#endif
    }
};
