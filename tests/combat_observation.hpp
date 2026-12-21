// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/combat_observation.hpp"
#include "../src/wound_native_stun.hpp"
#include <chrono>
#include <fstream>

namespace observation_tests {
namespace o=standalone::combat_observation;
namespace lr=standalone::limb_record;
namespace wn=standalone::enemy_wound_native;
namespace gr=standalone::grab_replay;
using Id=o::Id;
using limb_loss_tests::Put;
inline std::array<Id,8> args;
inline unsigned namedCalls{};
inline Id __fastcall Region(Id joint,unsigned flags){return joint+flags;}
inline int __fastcall Index(Id,Id joint,unsigned){return int(joint);}
inline bool __fastcall Describe(Id,Id,Id,Id,Id,std::uint8_t,std::uint8_t){return true;}
inline void __fastcall Named(Id name,Id actor,std::uint8_t mode,Id a,Id b,std::uint8_t secondary,Id extra,std::uint8_t option){
    args={name,Id(actor!=0),mode,a,b,secondary,extra,option};++namedCalls;
    const auto asset=wn::LookupHook(name,33);
    const auto region=wn::RegionHook(98,1);
    Check(wn::IndexHook(12,98,0)==98&&region==99&&wn::DescribeHook(name,0,asset,region,8,1,0),"named input forwarding");
    std::array<Id,10> result{};const auto out=Id(result.data());
    Check(wn::ApplyFrom(out,0,actor,mode,0,secondary,extra,wn::image+wn::FromNamed)==out&&result[3]==2,"unchanged named result");
    SetLastError(891);
}
// In the instrumented executable also compare every ordered read kind and
// width. Positive-control body samples are deliberately outside these windows.
struct Window {
#ifdef NR_LIMB_READ_TEST
    limb_read_tests::Tape trace{};
    Window(){Check(!limb_read_tests::current,"read window nested");limb_read_tests::current=&trace;}
    void End(std::ostream& out){
        limb_read_tests::current=nullptr;
        Check(trace.count<=trace.events.size(),"read buffer full");
        out.write(reinterpret_cast<const char*>(&trace.count),sizeof(trace.count));
        out.write(reinterpret_cast<const char*>(trace.events.data()),trace.count*sizeof(unsigned));
        std::printf("decision reads %u\n",trace.count);
    }
    ~Window(){limb_read_tests::current=nullptr;}
#else
    void End(std::ostream&){}
#endif
};
inline void Limb(std::ostream& proof,bool on){
    auto& call=wn::namedOriginal;
    auto old=std::exchange(call,&Named);
    auto region=std::exchange(wn::regionOriginal,&Region);
    auto index=std::exchange(wn::indexOriginal,&Index);
    auto apply=std::exchange(wn::applyOriginal,&limb_decision_tests::Apply);
    auto lookup=std::exchange(wn::lookupOriginal,&limb_decision_tests::Lookup);
    auto describe=std::exchange(wn::describeOriginal,&Describe);
    limb_loss_tests::Fixture f;
    auto s=f.Shot();s.serial=9;
    const auto now=GetTickCount64();
    lr::scope=33;
    const std::array<lr::ServiceBatch::Actor,1> roster{{{{111,3},f.a,f.who.id,8888,f.who.generation,true}}};
    lr::RememberRoster(33,roster,now-16);
    const auto before=lr::priorParts.total.load();
    lr::Capture contact;contact.Bind(s,f.a);
    Window namedWindow;
    lr::RememberRoster(33,roster,now);
    lr::AfterController({1,now,33,f.ac,f.a,f.who,true},now);
    wn::NamedHook(22,f.a,2,5,6,1,8,1);
    const auto error=GetLastError();namedWindow.End(proof);
    Check(error==891&&namedCalls==1&&!wn::namedCall.Get(),"last error, one named call and restored fiber");
    proof.write(reinterpret_cast<const char*>(args.data()),sizeof(args));
    proof.write(reinterpret_cast<const char*>(&error),sizeof(error));
    Put(Id(f.parts.data())+0x384,0u);
    contact.End();
    const auto ref=lr::shots.total.load();
    Check(lr::priorParts.total.load()==before+on,"previous roster associated only with this life");
    if(on){
        lr::Snapshot prior{},after{};
        const auto i=lr::snapshots.total.load();
        Check(lr::priorParts.cells[(before+1)%lr::Keep].Load(prior,before+1)&&prior.ref==ref&&
            lr::snapshots.cells[i%lr::snapshots.cells.size()].Load(after,i)&&after.ref==ref&&
            prior.state.model.rows[0].primary==1&&!after.state.model.rows[0].primary,"before and after model flags");
        const auto total=lr::priorParts.total.load();
        ++s.life.who.generation;s.life.room=33;s.tick=now;
        lr::AttachPrior(ref,f.a,s);
        Check(lr::priorParts.total==total,"reused life rejected");
    }
    lr::Transition({f.who,GetTickCount64(),125,93,57},f.a);
    lr::Follow(33,roster,GetTickCount64());
    call=old;wn::regionOriginal=region;wn::indexOriginal=index;wn::applyOriginal=apply;
    wn::lookupOriginal=lookup;wn::describeOriginal=describe;
}
inline void Knee(std::ostream& out){
    for(bool host:{false,true})for(unsigned mode=0;mode<3;++mode){
        knee_tests::Hit hit{};hit.key.hostOrigin=host;hit.human=false;
        knee_tests::Replay replay(hit);auto& game=replay.game;
        game.fail=mode==0;if(mode==1)game.reply={1,0};
        for(unsigned elapsed:{0,15,31,125,160}){
            if(mode==1&&elapsed>=31)game.proof={0,0};
            replay.Step(1128+elapsed,elapsed?.1f:0.f);
            const auto& p=replay.result;
            const std::array<Id,15> row{game.layers,game.requests,game.ends,game.fades,game.duration,
                replay.health.writes,std::bit_cast<unsigned>(replay.health.hp),Id(p.state),p.firstTick,p.exit,
                p.knee.confirmed,p.knee.checked,p.nativeRequested,Id(p.nativeDeadline),std::bit_cast<unsigned>(p.phase)};
            out.write(reinterpret_cast<const char*>(row.data()),sizeof(row));
        }
    }
    std::array<Id,300> ctl{};
    const auto at=Id(ctl.data());
    for(unsigned action:{1u,0u}){
        Put(at+0x70,action);Put(at+0x890,512u);
        const auto active=standalone::clicker_reaction::native_stun::Active(at);
        Check(active.has_value()&&*active==(action==1),"controller action");
        out.put(char(*active));
    }
}
inline void Role(std::ostream& proof){
    struct Reading {Id instance{},sampler{},art{},data{};float phase{};};
    for(unsigned mode=0;mode<4;++mode){
        gr::Instance token{};token.actor=7;token.body=8;
        gr::Request r{};r.cue.episode=34;r.cue.move.clips=gr::standingClips;r.binding=62;
        unsigned scans{},issued{},cancelled{};
        const auto ok=gr::StartRole(token,[&](bool& complete){
            complete=true;std::optional<Reading> c;
            if((mode==0&&!scans)||(mode==1&&scans))c=Reading{1,2,3,4,.04f};
            gr::ObserveScan(r,0,token.actor,token.body,scans++,complete,c);
            return c;
        },[&](bool& sent){sent=true;++issued;token.command=mode==3?0:42;return mode!=3;},[&]{++cancelled;return true;});
        const std::array<Id,9> row{ok,scans,issued,cancelled,token.instance,token.sampler,token.command,token.unconfirmed,token.borrowed};
        proof.write(reinterpret_cast<const char*>(row.data()),sizeof(row));
        Check(ok==(mode<2)&&issued==(mode!=0?1u:0u)&&cancelled==(mode>=2?1u:0u),"single role dispatch or borrow");
    }
}
inline void Run(const char* path,bool on){
    o::enabled=on;std::ofstream proof(path,std::ios::binary);
    Limb(proof,on);
    {Window guard;Knee(proof);guard.End(proof);}
    {Window guard;Role(proof);guard.End(proof);}
    Window channelWindow;
    standing_bite_tests::packets=&proof;standing_bite_tests::Run();standing_bite_tests::packets=nullptr;channelWindow.End(proof);
    Check(proof.good()&&(o::sequence.load()>0)==on,"recording switch");
    std::ofstream(std::string(path)+".json")<<o::Json();
    std::puts("PASS r728 named wound, controller, pending role and standing packet decisions");
}
inline void Benchmark(){
    constexpr unsigned count=4096;
    auto actors=std::make_unique<std::array<limb_loss_tests::Fixture,32>>();
    std::array<lr::ServiceBatch::Actor,32> jobs{};
    for(unsigned i=0;i<32;++i){
        auto& f=(*actors)[i];f.who.id+=i;Put(f.a+0xc0,f.who.id);
        jobs[i]={{111,i},f.a,f.who.id,8888,41,true};
    }
    for(bool record:{false,true}){
        o::enabled=record;
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<count;++i){
            lr::RememberRoster(33,jobs,1000+i*16);
            for(unsigned j=0;j<32;++j){
                o::Note(o::Lane(j%o::Count),"load","a b c d e f g h i j k l m n o p",
                    {i,j,1,2,3,4,5,6,7,8,9,10,11,12,13,14});
            }
        }
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
        std::printf("load %u frames %u ns/frame %.2f\n",unsigned(record),count,double(ns)/count);
    }
    const auto data=o::Json();
    Check(data.size()<=o::MaxBytes&&data.find("overflow")==std::string::npos,"bounded JSON");
    auto& ring=o::rings[0];o::Row row{};
    Check(!ring.Copy(1,row)&&ring.Copy(ring.total.load(),row),"wrapped ticket");
    auto& lock=ring.cells[(ring.total.load()+1)%o::Capacity].busy;
    lock.test_and_set();const auto lost=ring.lost.load();
    ring.Add("busy","x",{1});lock.clear();Check(ring.lost==lost+1,"busy writer yields");
    std::printf("PASS r728 bounded observation rings %zu bytes prior %zu bytes JSON %zu bytes\n",
        sizeof(o::rings)+sizeof(o::watched),sizeof(lr::baselines)+sizeof(lr::priorParts),data.size());
}
}
