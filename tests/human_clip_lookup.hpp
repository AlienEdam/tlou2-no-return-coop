#pragma once
#include "../src/human_clip_probe.hpp"

namespace human_lookup_tests {
namespace hc=standalone::human_clip;
using hc::Id;
// Requested SIDs from the closed human session. A native program supplies the independent
// operand; neither the result pointer nor its authored hierarchy comes from a lookup candidate.
constexpr std::array<Id,12> requested{0x58e0035974fe3f57,0xa2062ef891772715,0x66387df1799c62cd,
    0x8e7cf2cb26353a4e,0x8b3f8e196317ffb0,0x7415bcb2de185cfd,0x23cc521b4dccde64,
    0x10b6d2f2d42aba87,0xb7486be2a3ac4f45,0xa29f32b0f6fa626d,0x261f37834cc3aa7e,0x258441dea03ca406};
inline void Run(){
    const auto image=std::make_unique<std::array<unsigned char,0x1800>>();
    constexpr Id base=0x10000,root=base+0x20,manager=base+0x100,buckets=base+0x400,other=base+0x450;
    constexpr Id node=base+0x600,bank=base+0x700,asset=base+0x900,data=base+0xa00;
    const auto put=[&](Id at,const auto& value){std::memcpy(image->data()+at-base,&value,sizeof(value));};
    const auto read=[&](Id at,auto& value){
        if(at<base||at-base>image->size()-sizeof(value))return false;
        std::memcpy(&value,image->data()+at-base,sizeof(value));return true;
    };
    constexpr auto key=hc::BankKey("anim-npc-m");put(root,manager);put(manager+0x78,buckets);put(manager+0x108,1u);
    put(manager+0x110,other);put(manager+0x1a0,1u);put(node+0x10,key);put(node+0x18,bank);
    Check(hc::ResidentAtMiss(root,key,read)==hc::Residency::Absent,"both ready maps empty");
    put(other,node);put(bank+0x40,10u);
    Check(hc::ResidentAtMiss(root,key,read)==hc::Residency::Absent,"loading package");
    for(unsigned state:{11u,12u}){put(bank+0x40,state);Check(hc::ResidentAtMiss(root,key,read)==hc::Residency::Resident,"stock ready state");}
    auto reads=0;
    const auto changed=[&](Id at,auto& v){const bool ok=read(at,v);if(at==bank+0x40&&++reads==1)put(at,13u);return ok;};
    Check(hc::ResidentAtMiss(root,key,changed)==hc::Residency::Unknown,"asset changed during query");
    put(bank+0x40,11u);put(node,node);put(node+0x10,key+1);
    Check(hc::ResidentAtMiss(root,key,read)==hc::Residency::Unknown,"bounded cyclic table");
    put(node,Id{});put(node+0x10,key);
    std::array<unsigned,10> stockWords{0x20003,2,0x60007,0,static_cast<unsigned>(asset),0,0,std::bit_cast<unsigned>(12.f),0x20004,0};
    const unsigned frames=25;put(asset+0x38,data);put(data+0x22,static_cast<std::uint16_t>(frames));
    unsigned compared{},classified{};
    for(const Id sid:requested)for(unsigned rig:{0x2696d0b4u,0x74ee4562u}){
        const unsigned hierarchy=rig==0x2696d0b4u?19u:27u;
        put(asset+0x18,sid);put(asset+0x50,rig);put(data+4,hierarchy+1);
        const auto native=hc::ReadStock(stockWords,read);
        Check(native.native&&native.count==1&&native.ops[0].asset.address==asset&&native.ops[0].asset.clip==sid&&
              native.ops[0].asset.hierarchy==hierarchy+1&&native.ops[0].frame/(frames-1)==.5f,"independent stock operand and normalized phase");
        hc::Sample s{};s.clip=sid;s.source=rig;s.hierarchy=hierarchy;s.resident=hc::Residency::Resident;
        s.count=1;s.candidates[0].asset=hc::Inspect(asset,read);
        Check(hc::Predicate(s.candidates[0].asset,sid,rig,hierarchy)==hc::Rejection::Hierarchy&&hc::Classify(s)==hc::Cause::Rejected,
              "strict refuses the resident cross-hierarchy asset even when stock used it");
        ++compared;++classified;
        s.count=0;s.stock=native;
        Check(hc::Classify(s)==hc::Cause::Unknown,"built program has no completion receipt");
        s.stock.completed=true;Check(hc::Classify(s)==hc::Cause::StockUsed,"completed independent native path found the requested clip");
        ++compared;++classified;
        s.stock={};s.resident=hc::Residency::Absent;Check(hc::Classify(s)==hc::Cause::NotLoaded,"absent bank classified separately");
        ++compared;++classified;
    }
    hc::Sample ambiguous{};ambiguous.clip=requested[0];ambiguous.source=42;ambiguous.hierarchy=10;ambiguous.resident=hc::Residency::Resident;
    ambiguous.candidates[0].asset={asset,requested[1],42,10,7};ambiguous.count=1;
    Check(hc::Predicate(ambiguous.candidates[0].asset,ambiguous.clip,42,10)==hc::Rejection::Name&&
          hc::Classify(ambiguous)==hc::Cause::Unknown,"a resident bank and an unrelated asset cannot prove the cause");
    Check(++compared==73&&100*classified>=95*compared,"indeterminate controls remain in the denominator");
    hc::Dependencies dep{};hc::RawCandidates raw{};raw.slot=1;raw.clip=requested[0];dep.Missing(raw);
    const unsigned optional[]{0x60008,0,0,0,1,0};dep.Command(optional);
    const unsigned term[]{0x20004,0};Check(!dep.Required(term),"rewritten optional overlay does not produce a required sample");
    const unsigned feet[]{0x80019,0,0,0,0,0,1,2};Check(dep.Required(feet)==1,"required foot input traced to its own producer");
    auto journal=std::make_unique<hc::Journal>();hc::Tokens tokens{};
    const hc::Life heldOut{8,11,12,8165550314681189075ULL,71,82,1,1,0,4};
    journal->Miss(heldOut,91,raw,tokens,[&](hc::Sample& s){s.source=42;s.package="anim-npc-m";s.indexedKiB=512;s.resident=hc::Residency::Absent;});
    auto recycled=heldOut;++recycled.generation;auto native=hc::ReadStock(stockWords,read);
    journal->Witness(tokens,recycled,91,&native);journal->Witness(tokens,recycled,91,nullptr);
    Check(journal->Json().find("\"op04Completed\":true")==std::string::npos,"recycled held-out life cannot complete an old sample");
    journal->Witness(tokens,heldOut,91,&native);journal->Witness(tokens,heldOut,91,nullptr);
    Check(journal->Json().find("\"op04Completed\":true")!=std::string::npos,"same-life native completion retained");
    hc::Tokens second{};raw.clip=requested[1];
    journal->Miss(heldOut,91,raw,second,[&](hc::Sample& s){
        s.package="anim-npc-m";s.indexedKiB=512;s.resident=hc::Residency::Absent;s.count=1;
        s.candidates[0].asset={asset,raw.clip,9,3,7};
    });
    const auto json=journal->Json();
    Check(json.find("\"samples\":2,\"indexedKiB\":512")!=std::string::npos&&json.find("\"uniqueIndexedKiB\":512")!=std::string::npos&&
          json.find("\"sampledRequiredDraws\":1,\"classifiedRequiredDraws\":1")!=std::string::npos,
          "a rejected candidate and absent bank count independently, with one package and one required draw");
    std::cout<<"PASS r359 twelve human clip SIDs, both rigs, held-out life and independent stock operand controls (72/73 classified)\n";
    auto coverage=std::make_unique<hc::Journal>();unsigned filled{};
    for(unsigned draw=0;draw<9;++draw){
        hc::Tokens visits{};
        for(unsigned j=0;j<12;++j){
            raw.clip=1000+draw*12+j;
            coverage->Miss(heldOut,200+draw,raw,visits,[&](hc::Sample&){++filled;});
        }
        Check(visits.count==(draw<8?8u:0u),"wider per-life coverage preserves the eight-sample draw limit");
    }
    Check(filled==64,"64 distinct samples admitted on one life");
}
}
