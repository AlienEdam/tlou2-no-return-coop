#pragma once
#include "../src/assault_director_script.hpp"
#include "../src/assault_members.hpp"
#include <filesystem>
#include <fstream>

namespace r227_tests {
namespace roster=standalone::wave_roster;
namespace wt=standalone::wave_test;
using roster::Id;
using roster::Sid;
inline void Residency(){
    constexpr Id recipe=124;const auto type=wt::Type(Sid("npc-infected-bloater"));
    auto test=[&](std::size_t t,Id missing){
        auto present=[&](Id id){return id!=missing;};
        return roster::Resident(t,recipe,present,present,present);
    };
    using P=roster::Proof;
    Check(test(type,0)==P::Ready&&test(type,recipe)==P::MissingSpawner&&
        test(type,Sid("t2r-lvl-wave-manager-enemy-npcs"))==P::MissingEnemySet&&
        test(type,Sid("t2r-infected-all-rogue"))==P::MissingInfectedSet&&
        test(type,Sid("t2r-infected-enemies-multispawners"))==P::MissingLevel&&
        test(type,Sid("npc-infected-bloater"))==P::MissingBloaterSet&&test(3,Sid("npc-infected-bloater"))==P::Ready,
        "each local residency proof required independently");
    wt::Selection guest{};guest.effective[3]=2;const auto schema=Sid("npc-infected-shambler");
    guest.pending=schema;Check(!guest.AdmitRow(schema,recipe,P::Ready,0),"unsigned guest recipe refused");
    guest.pending=schema;Check(!guest.AdmitRow(schema,recipe,P::MissingLevel,2),"signed but unloaded guest recipe refused");
    guest.pending=schema;Check(guest.AdmitRow(schema,recipe,P::Ready,1)==1,"guest quota bounded by signed births");
    using namespace standalone;
    const wave_spawns::Scope room{1,2,3,4};assault_members::Registry reg;reg.Link(room,false);
    assault_director::Wave w{room,91,1,1,assault_director::Phase::Active};w.sealed=true;
    for(unsigned i=1;i<=3;++i){
        wave_spawns::Birth b{};b.slot=static_cast<unsigned short>(i);b.spawner=i==1?42:recipe;b.hostId=91+i;
        reg.Born(room,b,false,1);w.members.Set(i);w.outstanding.Set(i);
    }
    reg.Wave(w);Check(reg.TestRecipeCount(w,recipe)==2&&reg.Next(room,1,w,false,recipe).slot==2,"matching signed slot and count");
    w.outstanding.Set(2,false);Check(reg.TestRecipeCount(w,recipe)==1&&reg.Next(room,1,w,false,recipe).slot==3,"settled host member excluded");
    w.scope.run++;Check(!reg.TestRecipeCount(w,recipe),"other encounter cannot authorize birth");
}
inline void Emit(const std::filesystem::path& dir){
    namespace script=standalone::assault_director::script;
    constexpr unsigned n=script::RetailRosterInstructions;
    std::ifstream input(dir/"roster-retail.bin",std::ios::binary|std::ios::ate);
    Check(bool(input),"archived VM input");const auto bytes=static_cast<std::size_t>(input.tellg());
    Check(bytes==sizeof(Id)*(n+script::RetailRosterSymbols),"retail roster fixture length");
    std::vector<Id> words(bytes/8);input.seekg(0);input.read(reinterpret_cast<char*>(words.data()),bytes);
    script::Program program;script::Lambda fn{};fn.count=n;
    auto emit=[&](){return script::ExtendRoster(fn,std::span(words).first(n),std::span(words).subspan(n),program);};
    Check(bool(input)&&emit(),"pinned roster emitter");
    std::ofstream out(dir/"roster-retail-rewritten.bin",std::ios::binary);
    out.write(reinterpret_cast<const char*>(&program.fn.count),4);
    out.write(reinterpret_cast<const char*>(program.body.data()),program.body.size()*8);Check(bool(out),"VM output");
    words[0]^=1;Check(!emit(),"unknown VM form rejected");
}
inline void Archived(const std::filesystem::path& dir,const std::filesystem::path& definitions){
    std::ifstream file(definitions,std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(file),{}};
    auto read=[&](Id at,auto& value){
        if(at>data.size()||sizeof(value)>data.size()-at)return false;
        std::memcpy(&value,data.data()+at,sizeof(value));return true;
    };
    std::ifstream cases(dir/"roster-cases.tsv");std::ofstream rows(dir/"compiled-roster-rows.tsv");
    std::string label;Id groups{},opening{},later{},schema{},recipe{};unsigned count{};
    while(cases>>label>>groups>>opening>>later>>schema>>recipe){
        ++count;const auto type=wt::Type(schema);Check(type<5,"archived schema");
        for(bool direct:{false,true}){
            wt::Selection s{};s.effective[type]=2;s.plan.Collect(direct?later:opening,groups,s.effective,true,read);
            Check(!s.plan.incomplete&&!s.plan.rows.empty()&&s.plan.rows.front().donor!=direct,"archived source priority");
            for(const auto& c:s.plan.rows){
                rows<<label<<' '<<direct<<' '<<c.schema<<' '<<c.donor<<' '<<c.count;
                for(unsigned i=0;i<c.count;++i)rows<<' '<<c.tags[i];
                rows<<'\n';
            }
            roster::VmMember copy;Check(s.NextRow(copy)&&copy.row.schema==schema,"copied authored row");
            Check(s.AdmitRow(schema,recipe,roster::Proof::Ready)==2&&!s.NextRow(copy)&&
                  bool(s.fromPool[type])!=direct&&s.recipes[type]==recipe,"selected count applied only once");
        }
        roster::Plan old;wt::Counts counts{};counts[type]=1;old.Collect(opening,groups,counts,false,read);
        Check(old.rows.empty(),"mixed-version peer stays in wave one");
        old.Collect(later,UINTPTR_MAX,counts,true,read);
        Check(old.incomplete&&!old.rows.empty()&&!old.rows.front().donor,"bad pool retains valid opening");
        old.Collect(UINTPTR_MAX,groups,counts,true,read);
        Check(old.incomplete&&old.rows.empty(),"bad opening fails closed");
    }
    Check(count==2&&bool(rows),"both genuine heavy infected roster fixtures");
    Emit(dir);
}
inline void Run(){
    Residency();
    char dir[MAX_PATH]{},defs[MAX_PATH]{};
    if(GetEnvironmentVariableA("NR_R227_ROSTER",dir,MAX_PATH)){
        Check(GetEnvironmentVariableA("NR_R227_DEFS",defs,MAX_PATH)>0,"retail definitions path");
        Archived(dir,defs);
    }
    std::cout<<"PASS r227 wave-one priority, encounter roster donors, local residency and signed host births\n";
}
}
