// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "limb_record.hpp"
#include <sstream>

namespace standalone::limb_record {
inline constexpr unsigned MaxBytes=8u*1024*1024;
inline constexpr std::array stages{"chosen","encoded","sent","send failed","received","decoded","refused",
    "stock draw","peer draw","build unavailable","clip unavailable"};
inline constexpr std::array kinds{"signed","Gore_Spawn","selector return","application","mirrored selection suppressed",
    "signed wound","named notice suppressed","sent","received","presented","refused","acknowledged","named helper return"};
inline constexpr std::array points{"before","after","visual before","visual after","follow","selector before","selector after"};
inline constexpr std::array checks{"","unmatched","registration","cursor","route","controller","death","movement","admission",
    "participant","permit","hierarchy","clock owner","clock busy","clock time","receive busy","rig","queue epoch",
    "scratch","life","revoked","no hold","cache busy","no cache","cache stream","cache body","cache epoch",
    "clock order","timeline","expired","held submit","held resolve","required layer","host program","empty queue"};
inline const char* Reason(const Row& r){
    if(r.stage==Stage::SendFailed)return "transport";
    if(r.stage==Stage::Sent)return "";
    if(!r.reason)return "";
    if(r.stage==Stage::Missing)return r.reason==1?"lookup miss":"candidate rejected";
    if(r.stage==Stage::Encoded||r.stage==Stage::Decoded)return "native marker";
    if(r.stage==Stage::Rejected){
        constexpr std::array names{"","binding","ownership","sequence","payload","completion","decoder","envelope",
            "different skeleton","unreadable skeleton","missing clip table"};
        return r.reason<names.size()?names[r.reason]:"other";
    }
    return r.reason<checks.size()?checks[r.reason]:"other";
}
inline void Number(std::ostream& out,float f){if(std::isfinite(f)&&f>=0)out<<f;else out<<"null";}
inline void StateJson(std::ostream& out,const State& s){
    out<<",\"hp\":";Number(out,s.hp);
    out<<",\"rig\":"<<s.rig<<",\"model\":\""<<s.look<<"\",\"motionSet\":\""<<s.set
       <<"\",\"context\":\""<<s.context<<"\",\"motionFrame\":"<<s.motionFrame<<",\"legless\":"<<s.legless<<",\"grades\":";
    if(!s.graded)out<<"null";
    else{
        out<<'[';for(unsigned i=0;i<s.grades.size();++i)out<<(i?",":"")<<s.grades[i];out<<']';
    }
    const auto& m=s.model;
    out<<",\"truncated\":"<<m.truncated<<",\"partCount\":"<<m.parts<<",\"parts\":";
    if(!(m.known&1))out<<"null";
    else{
        out<<'[';
        for(unsigned i=0;i<m.parts&&i<m.rows.size();++i){
            const auto& p=m.rows[i];
            const auto visible=p.name?(m.views[0]&m.views[1]&m.views[2]&p.primary&p.secondary&1):0;
            out<<(i?",":"")<<"[\""<<p.name<<"\","<<visible<<','<<unsigned(p.primary)<<','<<unsigned(p.secondary)<<']';
        }
        out<<']';
    }
    const auto ids=[&](unsigned bit,unsigned count,const auto& values){
        if(!(m.known&bit)){out<<"null";return;}
        out<<'[';for(unsigned i=0;i<count&&i<values.size();++i)out<<(i?",":"")<<'"'<<values[i]<<'"';out<<']';
    };
    out<<",\"socketCount\":"<<m.sockets<<",\"sockets\":";ids(2,m.sockets,m.joints);
    out<<",\"childCount\":"<<m.children<<",\"attachments\":";ids(4,m.children,m.attached);
}
inline std::string Json(){
    std::ostringstream out;
    out<<"{\"schema\":1,\"enabled\":"<<(enabled.load()?"true":"false")<<",\"motionObserver\":"<<(producerInstalled?"true":"false")
       <<",\"windowMs\":"<<Window<<",\"limits\":["<<Keep<<','<<snapshots.cells.size()<<','<<events.cells.size()<<','
       <<transit.cells.size()<<','<<frames.cells.size()<<','<<List{}.clips.size()<<"],\"totals\":["<<shots.total.load()<<','
       <<snapshots.total.load()<<','<<events.total.load()<<','<<transit.total.load()<<','<<frames.total.load()
       <<"],\"dropped\":"<<dropped.load()<<",\"expired\":"<<expired.load()<<",\"partialLists\":"<<partial.load()
       <<R"(,"residency":["unknown","absent","loaded"],"leglessPackage":"anim-inf-legless","partFields":["name","visible","primary","secondary"],"shots":[)";
    bool comma=false;
    const auto next=[&]{if(comma)out<<',';comma=true;};
    shots.Each([&](Id i,const Shot& s){
        const auto& l=s.life;
        bool selector=false,closed=false,suppressed=false,named=false;
        Id serial=s.serial,joint=s.joint;
        events.Each([&](Id,const Event& e){
            if(e.ref!=i)return;
            if(e.kind==Kind::Signed){serial=e.serial;if(e.joint)joint=e.joint;}
            selector|=e.kind==Kind::Selector;
            suppressed|=e.kind==Kind::NamedSuppressed;
            named|=e.kind==Kind::NamedReturn;
        });
        snapshots.Each([&](Id,const Snapshot& b){if(b.ref==i&&b.point==Point::After)closed=true;});
        next();out<<"{\"ref\":"<<i<<",\"at\":"<<s.tick<<",\"frame\":"<<s.frame<<",\"host\":"<<l.host
           <<",\"shooterHost\":"<<s.shooterHost<<",\"run\":"<<l.run<<",\"encounter\":"<<l.encounter
           <<",\"spawner\":\""<<l.spawner<<"\",\"occurrence\":"<<l.ordinal<<",\"hostId\":\""<<l.hostId
           <<"\",\"guestId\":\""<<l.guestId<<"\",\"generation\":"<<l.who.generation<<",\"family\":"<<l.family
           <<",\"trace\":"<<s.trace<<",\"shot\":"<<serial<<",\"weapon\":\""<<s.weapon<<"\",\"joint\":\""<<joint
           <<"\",\"rootRange\":";Number(out,s.range);
        out<<",\"selector\":\""<<(selector?"entered":closed?"not seen during hit":"unknown")
           <<"\",\"detachNotice\":\""<<(suppressed?"suppressed":named?"named helper returned, delivery unknown":"unknown")<<"\"}";
    });
    out<<"],\"previousRoster\":[";comma=false;
    priorParts.Each([&](Id,const Snapshot& b){
        next();out<<"{\"ref\":"<<b.ref<<",\"at\":"<<b.tick<<",\"frame\":"<<b.frame;
        StateJson(out,b.state);out<<'}';
    });
    out<<"],\"bodies\":[";comma=false;
    snapshots.Each([&](Id,const Snapshot& b){
        next();out<<"{\"ref\":"<<b.ref<<",\"at\":"<<b.tick<<",\"frame\":"<<b.frame<<",\"stage\":\""<<points[unsigned(b.point)]<<'"';
        StateJson(out,b.state);out<<'}';
    });
    out<<"],\"events\":[";comma=false;
    events.Each([&](Id,const Event& e){
        next();out<<"{\"ref\":"<<e.ref<<",\"at\":"<<e.tick<<",\"frame\":"<<e.frame<<",\"stage\":\""<<kinds[unsigned(e.kind)]
           <<"\",\"shot\":"<<e.serial<<",\"joint\":\""<<e.joint<<"\",\"effect\":\""<<e.effect<<"\",\"table\":\""<<e.table
           <<"\",\"before\":";Number(out,e.before);out<<",\"after\":";Number(out,e.after);
        out<<",\"range\":";Number(out,e.distance);
        out<<",\"severity\":"<<e.result<<",\"component\":"<<e.component<<",\"ordinal\":"<<e.ordinal<<",\"changed\":"<<e.changed<<'}';
    });
    out<<R"(],"deliveryFields":["at","frame","stage","run","encounter","hostId","guestId","shooterHost","generation","shot","child","part","ordinal","weapon","joint","before","after"],"delivery":[)";
    comma=false;
    transit.Each([&](Id,const Transit& t){
        next();out<<'['<<t.tick<<','<<t.frame<<",\""<<kinds[unsigned(t.kind)]<<"\","<<t.run<<','<<t.encounter<<",\""
           <<t.host<<"\",\""<<t.guest<<"\","<<t.shooterHost<<','<<t.generation<<','<<t.serial<<','<<t.child<<','<<t.part
           <<','<<t.ordinal<<",\""<<t.weapon<<"\",\""<<t.joint<<"\",";Number(out,t.before);out<<',';Number(out,t.after);out<<']';
    });
    out<<R"(],"frameFields":["ref","at","frame","stage","sequence","captureUs","owner","reason","rig","hierarchy","motionSet","motionFrame","legless","skipped","clips"],"clipFields":["id","source","phaseBits","slot","package","residency"],"owners":["unknown","local","peer"],"frames":[)";
    comma=false;std::array<bool,nr_clip_packages::PackageCount> packages{};
    frames.Each([&](Id,const Row& r){
        next();const auto& l=r.list;
        out<<'['<<r.ref<<','<<r.tick<<','<<r.frame<<",\""<<stages[unsigned(r.stage)]<<"\","<<r.sequence<<','<<r.capture<<','
           <<r.owner<<",\""<<Reason(r)<<"\","<<l.rig<<','<<l.hierarchy<<",\""<<r.set<<"\","<<r.motionFrame<<','<<r.legless<<','<<l.skipped<<",[";
        for(unsigned i=0;i<l.count;++i){
            const auto& c=l.clips[i];
            out<<(i?",":"")<<"[\""<<c.id<<"\","<<c.source<<','<<c.phase<<','<<c.slot<<',';
            if(c.package<packages.size()){packages[c.package]=true;out<<c.package;}else out<<"null";
            out<<','<<c.loaded<<']';
        }
        out<<"]]";
    });
    out<<R"(],"poseFields":["ref","at","frame","alive","visible","pelvisY","neckY","owner"],"poses":[)";
    comma=false;
    poses.Each([&](Id,const Display& e){
        next();out<<'['<<e.ref<<','<<e.tick<<','<<e.frame<<','<<e.alive<<','<<e.visible<<',';
        if(e.measured)out<<e.pelvis<<','<<e.neck;else out<<"null,null";
        out<<",\""<<e.owner.data()<<"\"]";
    });
    out<<"],\"poseTotal\":"<<poses.total.load()<<",\"packages\":{";comma=false;
    for(unsigned i=0;i<packages.size();++i)if(packages[i]){next();out<<'"'<<i<<"\":\""<<nr_clip_packages::Names[i]<<'"';}
    out<<"}}";
    if(out.tellp()>MaxBytes)return R"({"schema":1,"overflow":true})";
    return out.str();
}
} // namespace standalone::limb_record
