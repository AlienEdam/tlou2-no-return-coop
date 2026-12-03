// r44 offline checks of the replay core (anim_replay_core.hpp): validation, payload codec, interpolation.
// Arguments: optional r43 census sample files (NoReturnAnimCensus-*.bin); every translated sample must pass validation and
// survive encode -> decode bit-exactly, and the payload sizes are reported. No game process. Exit code 1 on any failure.
#include "world-sync/native-enemy-candidate-v15/anim_replay_core.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace nr_replay;using namespace nr_census;
static unsigned checks=0,failures=0;
static void Check(bool ok,const char* what){++checks;if(!ok){++failures;std::printf("FAIL: %s\n",what);}}
static void Put64(std::vector<std::uint32_t>& v,std::uint64_t x){v.push_back(static_cast<std::uint32_t>(x));v.push_back(static_cast<std::uint32_t>(x>>32));}
static void Header(std::vector<std::uint32_t>& v,std::uint32_t slots){v.push_back(MakeCmd(OpHeader,2));v.push_back(slots);}
static void Term(std::vector<std::uint32_t>& v){v.push_back(MakeCmd(OpTerm,2));v.push_back(0);}
static void Clip(std::vector<std::uint32_t>& v,std::uint32_t skel,std::uint64_t id,std::uint32_t slot,float phase){v.push_back(MakeCmd(OpClip,6));v.push_back(skel);Put64(v,id);v.push_back(slot);v.push_back(U(phase));}
static void Blend(std::vector<std::uint32_t>& v,std::uint32_t a,std::uint32_t b,std::uint32_t d,std::uint32_t mode,float w){v.push_back(MakeCmd(OpBlend,6));v.push_back(a);v.push_back(b);v.push_back(d);v.push_back(mode);v.push_back(U(w));}
static std::vector<std::uint32_t> Typical(float phase=10.0f,float weight=0.25f,std::uint64_t second=0x2222){
    std::vector<std::uint32_t> v;Header(v,4);Clip(v,0x55,0x1111,0,phase);Clip(v,0x55,second,1,phase*2);Blend(v,0,1,0,1,weight);
    Clip(v,0x55,0x3333,2,1.0f);Blend(v,0,2,0,1,1.0f);Blend(v,0,2,0,1,0.0f);
    v.push_back(MakeCmd(Op0F,3));v.push_back(0);v.push_back(1);v.push_back(MakeCmd(OpMirror,2));v.push_back(3);Term(v);return v;
}
static bool RoundTrip(const std::vector<std::uint32_t>& list,std::size_t* bytes=nullptr,std::size_t* bytesTable=nullptr){
    Table t{};if(!BuildTable(list.data(),static_cast<std::uint32_t>(list.size()),t))return false;
    std::vector<std::uint8_t> withTable,without;
    if(!Encode(list.data(),static_cast<std::uint32_t>(list.size()),t,true,withTable)||!Encode(list.data(),static_cast<std::uint32_t>(list.size()),t,false,without))return false;
    Table rxTable{};std::vector<std::uint32_t> out(nr_replay::MaxDwords);std::uint32_t n{};
    if(Decode(without.data(),without.size(),rxTable,out.data(),n)!=2)return false;              // table not known yet
    if(Decode(withTable.data(),withTable.size(),rxTable,out.data(),n)!=0||n!=list.size())return false;
    for(std::uint32_t i=0;i<n;++i)if(out[i]!=list[i])return false;
    if(Decode(without.data(),without.size(),rxTable,out.data(),n)!=0||n!=list.size())return false; // table now stored
    for(std::uint32_t i=0;i<n;++i)if(out[i]!=list[i])return false;
    if(bytes)*bytes=without.size();if(bytesTable)*bytesTable=withTable.size();return true;
}
int main(int argc,char** argv){
    // ---- validation
    auto v=Typical();Check(ListValid(v.data(),static_cast<std::uint32_t>(v.size())),"typical list valid");
    {auto x=v;x[1]=0;Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"zero slot count");}
    {auto x=v;x[1]=65;Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"slot count over 64");}
    {auto x=v;x[6]=4;Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"clip slot >= count");}
    {auto x=v;x[15]=9;Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"blend source >= count");}
    {std::vector<std::uint32_t> x;Header(x,2);Clip(x,1,2,1,0);Term(x);Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"nothing writes slot 0");}
    {std::vector<std::uint32_t> x;Header(x,2);Header(x,2);Clip(x,1,2,0,0);Term(x);Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"two headers");}
    {std::vector<std::uint32_t> x;Header(x,2);Clip(x,1,2,0,0);Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"no terminator");}
    {std::vector<std::uint32_t> x;Header(x,2);Term(x);Clip(x,1,2,0,0);Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"terminator not last");}
    {std::vector<std::uint32_t> x;Header(x,2);Clip(x,1,2,0,0);x.push_back(MakeCmd(OpPlugin,10));for(int i=0;i<9;++i)x.push_back(0);Term(x);
     Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"plugins never accepted");}
    {std::vector<std::uint32_t> x;Header(x,2);Clip(x,1,2,0,0);x.push_back(MakeCmd(Op0F,3));x.push_back(0);x.push_back(7);Term(x);
     Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"0x0F operand >= count");}
    {std::vector<std::uint32_t> x;Header(x,2);Clip(x,1,2,0,0);x.push_back(MakeCmd(OpEmpty,3));x.push_back(0);x.push_back(0);Term(x);
     Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"wrong size for its opcode");}
    {std::vector<std::uint32_t> x;Header(x,2);Clip(x,1,2,0,0);x.push_back(MakeCmd(0x0E,2));x.push_back(0);Term(x);
     Check(!ListValid(x.data(),static_cast<std::uint32_t>(x.size())),"unknown opcode");}
    // ---- feathers become blends
    {std::vector<std::uint32_t> x;Header(x,3);Clip(x,1,2,0,0);Clip(x,1,3,1,0);x.push_back(MakeCmd(OpFeather,12));x.push_back(0);x.push_back(1);x.push_back(0);
     x.push_back(6);x.push_back(U(0.5f));for(int i=0;i<6;++i)x.push_back(99);Term(x);auto n=static_cast<std::uint32_t>(x.size());
     const auto changed=DowngradeFeathers(x.data(),n);
     Check(changed==1&&n==x.size()-6&&x[14]==MakeCmd(OpBlend,6)&&x[18]==1u&&F(x[19])==0.5f&&ListValid(x.data(),n),"feather -> blend, d4 = 1, weight kept");}
    // ---- codec
    Check(RoundTrip(v),"typical round trip");
    {auto x=Typical();x[9]=0x77;Check(RoundTrip(x),"clip with its own skeleton id");} // second clip's d1
    {std::vector<std::uint32_t> x;Header(x,3);Clip(x,9,1,0,0);Clip(x,9,2,1,0);Blend(x,0,1,0,6,0.3f);x.push_back(MakeCmd(OpFlip,2));x.push_back(2);x.push_back(MakeCmd(OpEmpty,2));x.push_back(2);Term(x);
     Check(RoundTrip(x),"blend mode 6, flip, empty");}
    {Table t{};BuildTable(v.data(),static_cast<std::uint32_t>(v.size()),t);std::vector<std::uint8_t> p;Encode(v.data(),static_cast<std::uint32_t>(v.size()),t,true,p);
     Table rx{};std::vector<std::uint32_t> out(nr_replay::MaxDwords);std::uint32_t n{};auto bad=p;bad[10]^=1;
     Check(Decode(bad.data(),bad.size(),rx,out.data(),n)!=0,"corrupted table rejected");
     auto cut=p;cut.pop_back();Check(Decode(cut.data(),cut.size(),rx,out.data(),n)==1,"truncated payload rejected");
     auto extra=p;extra.push_back(0);Check(Decode(extra.data(),extra.size(),rx,out.data(),n)==1,"trailing bytes rejected");
     Table other{};other.hash=1;other.count=t.count;std::vector<std::uint8_t> q;Encode(v.data(),static_cast<std::uint32_t>(v.size()),t,false,q);
     Check(Decode(q.data(),q.size(),other,out.data(),n)==2,"wrong stored table = missing");}
    {std::vector<std::uint32_t> x;Header(x,2);Clip(x,1,2,0,0);x.push_back(MakeCmd(0x0E,2));x.push_back(0);Term(x);Table t{};BuildTable(x.data(),static_cast<std::uint32_t>(x.size()),t);
     std::vector<std::uint8_t> p;Check(!Encode(x.data(),static_cast<std::uint32_t>(x.size()),t,true,p),"invalid list not encoded");}
    // ---- interpolation
    {auto a=Typical(10.0f,0.25f),b=Typical(12.0f,0.75f),c=Typical(12.0f,0.75f,0x4444);std::vector<std::uint32_t> out(a.size());
     const auto n=static_cast<std::uint32_t>(a.size());
     Check(SameShape(a.data(),n,b.data(),n),"phase / weight changes keep the shape");Check(!SameShape(a.data(),n,c.data(),n),"another clip changes the shape");
     Lerp(a.data(),b.data(),n,0.5f,out.data());Check(F(out[7])==11.0f&&F(out[13])==22.0f&&F(out[19])==0.5f,"lerp phases and weight at 0.5");
     Check(ListValid(out.data(),n),"lerped list valid");
     auto w=Typical(29.0f),z=Typical(0.5f);Lerp(w.data(),z.data(),n,0.4f,out.data());Check(F(out[7])==29.0f,"wrapped phase holds before 0.5");
     Lerp(w.data(),z.data(),n,0.6f,out.data());Check(F(out[7])==0.5f,"wrapped phase switches at 0.5");
     Extrapolate(a.data(),b.data(),n,33333,16666,out.data());Check(std::fabs(F(out[7])-13.0f)<0.01f,"extrapolate at the a -> b rate");
     Extrapolate(a.data(),b.data(),n,33333,1000000,out.data());Check(std::fabs(F(out[7])-(12.0f+2.0f*3.0f))<0.01f,"extrapolation capped at 100 ms");}
    // ---- the r43 census samples
    unsigned files=0,samples=0,translated=0,valid=0,trips=0,feathers=0;std::size_t bytes=0,bytesTable=0,maxBytes=0,maxTable=0;
    for(int a=1;a<argc;++a){std::ifstream f(argv[a],std::ios::binary);if(!f)continue;++files;
        std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());std::size_t at=0;
        while(at+72<=d.size()){std::uint32_t size{},count{};std::memcpy(&size,&d[at+4],4);std::memcpy(&count,&d[at+40],4);
            if(std::memcmp(&d[at],"NRC1",4)||size<72||at+size>d.size()||72+count*4ull!=size)break;++samples;
            if(d[at+35]){++translated;std::vector<std::uint32_t> list(count);std::memcpy(list.data(),&d[at+72],count*4ull);
                auto n=static_cast<std::uint32_t>(list.size());feathers+=DowngradeFeathers(list.data(),n);list.resize(n);
                if(ListValid(list.data(),n)){++valid;std::size_t b1{},b2{};if(RoundTrip(list,&b1,&b2)){++trips;bytes+=b1;bytesTable+=b2;maxBytes=(std::max)(maxBytes,b1);maxTable=(std::max)(maxTable,b2);}}}
            at+=size;}}
    if(files){Check(samples&&translated==valid,"every translated census sample is a valid replay list");Check(valid==trips,"every census sample round-trips exactly");}
    std::printf("{\"suite\":\"r44-replay\",\"passed\":%s,\"checks\":%u,\"failures\":%u,\"censusFiles\":%u,\"samples\":%u,\"translated\":%u,\"valid\":%u,\"roundTrips\":%u,"
                "\"featherDowngrades\":%u,\"avgPayload\":%zu,\"avgPayloadWithTable\":%zu,\"maxPayload\":%zu,\"maxPayloadWithTable\":%zu}\n",
        failures?"false":"true",checks,failures,files,samples,translated,valid,trips,feathers,trips?bytes/trips:0,trips?bytesTable/trips:0,maxBytes,maxTable);
    return failures?1:0;
}
