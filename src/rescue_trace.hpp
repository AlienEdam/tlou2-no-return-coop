// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "player_draw_evidence.hpp"
#include "standing_draw.hpp"

namespace standalone::rescue_trace {
using Id=std::uint64_t;
inline bool enabled{};
struct Life {
    Id body{},slot{},actor{},episode{},scope{};
    unsigned generation{};
    bool operator==(const Life&)const=default;
};
struct Layer {Id clip{};float phase{},weight{};bool uncertain{};};
struct Bite {
    Life life{};
    standing_draw::Asset fit{};
    Id until{};
    bool operator==(const Bite&)const=default;
};
inline std::atomic<Bite> bite[2]{};
struct Program {
    standing_draw::Asset fit{};
    Id begin{},fingerprint{};
    unsigned count{};
    template<class Read>
    bool Current(Id body,Id rig,Read read)const{
        thread_local std::array<std::uint32_t,1280> words;
        if(!fit||!begin||!count||count>words.size()||!read.Bytes(begin,words.data(),count*4ull))return false;
        const auto view=standing_draw::Words(words).first(count);
        return standing_draw::Fingerprint(view)==fingerprint&&standing_draw::Current(view,fit,body,rig,read);
    }
};
struct Graph {Life life{};Id frame{},serial{},rig{};Layer layer{};Id attempt{};Program program{};};
inline std::atomic<Life> watch[2]{};
inline std::atomic<Graph> graph[2]{},visibleLayer[2]{};
inline bool watchStanding{};
inline std::atomic<Id> attempts[2]{};
// A failed second build can leave both engine serials pointing at the first.
inline Id BeginProgram(unsigned seat){
    return (enabled||watchStanding)?attempts[seat].fetch_add(1)+1:0;
}
inline bool Completed(const Graph& g,unsigned seat,Life life,Id frame,Id rig,Id built,Id finished){
    return g.life==life&&g.frame==frame&&rig&&g.rig==rig&&g.serial&&g.serial==built&&g.serial==finished&&
        g.attempt&&g.attempt==attempts[seat].load();
}
struct Hit {
    Id hit{},scope{},attacker{},spawner{};
    unsigned occurrence{};
    int before{},after{};
    bool skipped{};
};
struct Pose {Id episode{},scope{},frame{},actor{};unsigned seat{};Layer layer{};bool visible{},complete{};};
template<class T,unsigned N> struct Recent {
    struct Item {Id sequence{};T value{};};
    std::atomic<Id> end{};
    std::array<std::atomic<Item>,N> rows{};
    void Add(T value){
        if(!enabled)return;
        const auto i=end.fetch_add(1);rows[i%N].store({i+1,value});
    }
    template<class Print> void Json(std::ostringstream& out,Print print)const{
        const auto n=end.load();bool comma=false;out<<'[';
        for(auto i=n>N?n-N:0;i<n;++i){
            const auto row=rows[i%N].load();if(row.sequence!=i+1)continue;
            if(comma)out<<',';
            comma=true;out<<"{\"seq\":"<<row.sequence;print(row.value);out<<'}';
        }
        out<<']';
    }
};
inline Recent<Hit,24> hits;
inline Recent<Pose,96> poses;
inline void Draw(unsigned seat,Life life,Id frame,bool seen,bool completed,const Layer& layer,const Program& program={}){
    if((!enabled&&!watchStanding)||!life.episode||seat>1||watch[seat].load()!=life)return;
    const bool known=completed&&layer.clip&&!layer.uncertain&&std::isfinite(layer.phase)&&
        std::isfinite(layer.weight)&&layer.weight>0.f;
    if(watchStanding&&known&&seen&&program.fit&&layer.clip==program.fit.name)
        visibleLayer[seat].store({life,frame,0,0,layer,0,program});
    poses.Add({life.episode,life.scope,frame,life.actor,seat,known?layer:Layer{},seen,completed});
}
template<class Read>
inline bool Confirmed(const Graph& g,unsigned seat,Id now,Read read){
    const auto active=bite[seat].load();
    return active.life==g.life&&now<=active.until&&active.fit==g.program.fit&&
        g.layer.clip==active.fit.name&&g.program.Current(g.life.body,g.rig,read)&&
        active==bite[seat].load()&&g.attempt==attempts[seat].load();
}
inline bool Visible(const Graph& seen,Life life,Id since,const standing_draw::Asset& fit,float phase){
    return seen.frame>since&&seen.life==life&&fit&&seen.program.fit==fit&&
           seen.layer.clip==fit.name&&std::abs(seen.layer.phase-phase)<.10f;
}
inline std::string Status(){
    std::ostringstream out;
    out<<"{\"hits\":";
    hits.Json(out,[&](const Hit& h){
        out<<",\"hit\":"<<h.hit<<",\"scope\":"<<h.scope<<",\"attacker\":"<<h.attacker
           <<",\"spawner\":"<<h.spawner<<",\"occurrence\":"<<h.occurrence<<",\"hpBefore\":"<<h.before
           <<",\"hpAfter\":"<<h.after<<",\"skipped\":"<<h.skipped;
    });
    out<<",\"poses\":";
    poses.Json(out,[&](const Pose& p){
        out<<",\"episode\":"<<p.episode<<",\"scope\":"<<p.scope<<",\"seat\":"<<p.seat<<",\"frame\":"<<p.frame
           <<",\"actor\":"<<p.actor<<",\"visible\":"<<p.visible<<",\"complete\":"<<p.complete
           <<",\"clip\":"<<p.layer.clip<<",\"phase\":"<<p.layer.phase<<",\"weight\":"<<p.layer.weight;
    });
    return out.str()+"}";
}
// Retain the strongest known contributor. Masked/snapshot ancestry is
// explicitly uncertain and cannot be promoted to proof of visible output.
template<class Resolve> Layer Contributing(std::span<const std::uint32_t> words,Resolve resolve){
    bool complete{};
    auto layer=player_draw::RecordedOutput(words,[&](Id asset,float phase){
        const Id clip=resolve(asset);return Layer{clip,phase,clip?1.f:0.f,!clip};
    },[](Id,bool save,Layer current){return save?current:Layer{0,0,0,true};},
    complete,Layer{0,0,0,true},Layer{},[](unsigned op,unsigned mode,float w,bool same,Layer a,Layer b){
        if(same)return a;
        if(op==8&&mode==1){a.weight*=1.f-w;b.weight*=w;}
        auto best=a.weight>=b.weight?a:b;
        best.uncertain=op!=8||mode!=1||(a.uncertain&&w<1)||(b.uncertain&&w>0);
        return best;
    });
    return complete?layer:Layer{0,0,0,true};
}

// The ordinary player graph and the standing contribution are separate.
// Preserve the normal treatment of all other producers in the blend.
template<class Read,class Face>
Layer CommandLayer(standing_draw::Words words,Id begin,Id body,Id rig,Id resource,unsigned hierarchy,
                   const standing_draw::Asset* fit,Program& proof,Read read,Face face){
    proof={};
    standing_draw::Match match;
    const auto layer=Contributing(words,[&](Id art)->Id{
        if(fit&&art==fit->art){
            return hierarchy==fit->bodyHierarchy&&!face(fit->name)&&
                   match.Test(*fit,body,rig,resource,art,read)?fit->name:0;
        }
        Id data{},name{};unsigned authored{};
        if(!hierarchy||!read(art+0x38,data)||!data||!read(data+4,authored)||authored!=hierarchy||
           !read(art+0x18,name)||!name||face(name)||(fit&&name==fit->name))return 0;
        return name;
    });
    if(fit&&*fit&&layer.clip==fit->name&&!layer.uncertain&&layer.weight>0.f)
        proof={*fit,begin,standing_draw::Fingerprint(words),static_cast<unsigned>(words.size())};
    return layer;
}
}
