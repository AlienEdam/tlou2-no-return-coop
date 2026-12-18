#pragma once
#include "anim.hpp"
#include <charconv>
#include "../src/lib/method6/enemy/face_catalog.hpp"
#include "../src/partner_layer_packages.hpp"

namespace partner_look_tests {
using namespace r259_anim_tests;
namespace motion=standalone::tw_movement;
inline void Bench(){
    namespace p=standalone::partner_packages;
    struct Backend {
        unsigned wants{};
        int LoadedNamed(const char*)const{return 0;}
        int WantNamed(const char* name){Need(std::string_view(name)=="anim-abby-workbench","wrong bench bank");++wants;return 1;}
    } backend;
    p::Monitor monitor;
    monitor.Bind(1,42,9);
    const auto token=monitor.Token(42,9);
    constexpr unsigned rig=0x4f0cc758u;
    for(const auto clip:{0x75ea4d317928bc99ULL,0x108d82ea5a21c76dULL,0xf1d3f8fdaf568f83ULL}){
        Need(!p::ExactPackage(clip,rig+1).name,"wrong source cannot request a bench bank");
        monitor.LookupResult(token,clip,rig,rig,false,1,p::ExactPackage);
    }
    monitor.Poll(token,10,backend,false);
    Need(!backend.wants,"package switch off");
    monitor.Poll(token,120,backend,true);
    monitor.Poll(token,240,backend,true);
    Need(backend.wants==1&&monitor.Snapshot().bankCount==1,"one stock request across idle and exit");
    unsigned banks=0;
    for(std::string_view name:nr_clip_packages::Names)if(name.find("-workbench")!=name.npos){
        Need(p::Allowed(name),"every catalogued playable bench bank");++banks;
    }
    for(auto name:{"anim-stranger-workbench","anim-ellie-workbenchfoo","anim-dina-npc-workbench","anim-joel-workbench-face"})
        Need(!p::Allowed(name),"reject unrelated banks");
    std::cout<<"PASS r607 one stock entry, idle and exit bank request, "<<banks<<" bench banks admitted\n";
}
inline void Buffered(bool encounter,bool latestValid,bool rebase){
    auto channel=std::make_unique<wire::Channel>();
    const wire::Identity owner{{31,41,encounter?1u:0u},0xf5b62291cabe518aULL,7};
    channel->Bind(71,owner.place,owner.look);
    motion::Options options{};options.rebase=rebase;options.fixedDelayMs=150.;motion::peer.Configure(options);
    for(unsigned seq=1;seq<=3;++seq){
        wire::Frame f{};f.ownerAlive=true;f.lifeStartSeq=1;
        if(seq<3||latestValid){
            f.spineValid=true;
            for(unsigned i=0;i<5;++i){
                const auto turn=Turn(float(5*seq));std::copy(turn.begin(),turn.end(),f.spine.begin()+4*i);
            }
            f.head={0x4f0cc758,0xc1cca4f4,{Turn(15),Turn(float(20*seq)),Turn(2)}};
        }
        const auto at=1000+seq*16;
        Need(channel->Receive({wire::Kind::State,owner,seq,at*1000ULL},wire::Encode(f,true),71,at,at),"hideout state");
        channel->PumpWith(71,owner.place,owner.look,[](auto,auto,auto){return true;},[](double t){return t;});
        motion::peer.Animation(seq,at,at+.01);
    }
    // Initial clock rebasing clears the pre-anchor movement sample.
    const unsigned selected=rebase?2u:1u;
    wire::Remote current{};motion::Display draw{};
    Need(channel->DrawPrepared(71,owner.place,owner.look,1049.,16.,current,draw)&&draw.buffered&&
         draw.sourceSeq==selected&&draw.upperSeq==selected&&!draw.vectorsInterpolated,"clock displays first recorded endpoint");
    if(encounter){
        Need(draw.vectorsValid==latestValid&&!current.headSample.stream,"encounter keeps TW fallback");
        if(latestValid)Need(draw.vectors[1]==Turn(15)[1],"ordinary newest spine unchanged");
    }else{
        Need(draw.vectorsValid&&draw.vectors[1]==Turn(5.f*selected)[1]&&current.head.rotation[1]==Turn(20.f*selected)&&
             current.headSample.lower==selected,"stock head and spine belong to the displayed frame even without newest vectors");
    }
    motion::peer.Configure({});channel->Disconnect();
}
// Parse the numeric status rows, including the closing delimiter of each lane.
using Row=std::vector<std::uint64_t>;
inline std::vector<Row> Rows(const std::string& status,std::string_view lane,unsigned width){
    const auto turns=status.find("\"hideoutTurns\":{");
    const auto start=status.find("\""+std::string(lane)+"\":{",turns);
    const auto first=status.find("\"rows\":[",start);
    Need(turns!=status.npos&&start!=status.npos&&first<status.find('}',start),"missing head history lane");
    const char* p=status.data()+first+8;
    const char* end=status.data()+status.size();
    std::vector<Row> rows;
    while(p<end&&*p=='['){
        ++p;
        auto& row=rows.emplace_back();
        for(unsigned i=0;i<width;++i){
            std::uint64_t value{};
            const auto parsed=std::from_chars(p,end,value);
            Need(parsed.ec==std::errc{}&&parsed.ptr<end&&*parsed.ptr==(i+1==width?']':','),"head history field");
            row.push_back(value);p=parsed.ptr+1;
        }
        if(p==end||*p!=',')break;
        ++p;
    }
    Need(p<end&&*p==']',"head history terminator");
    return rows;
}
struct Buffer {
    std::unique_ptr<wire::Channel> channel=std::make_unique<wire::Channel>();
    wire::Identity owner;
    join_flow::Bytes32 key{};
    bool guest;
    Buffer(std::uint64_t look,unsigned stream,bool client):owner{{31,41,0},look,stream},guest(client){
        key[0]=17;
        channel->Bind(71,owner.place,owner.look);
        motion::Options options{};options.rebase=false;options.dequantize=false;options.fixedDelayMs=24.;
        motion::peer.Configure(options);
    }
    ~Buffer(){channel->Disconnect();motion::peer.Configure({});}
    void Push(unsigned seq,const wire::Frame& frame){
        const auto at=1000+seq*16;
        const auto packet=wire::Wrap({wire::Kind::State,owner,seq,at*1000ULL},guest,key,wire::Encode(frame,true));
        wire::Header h{};join_flow::Span payload;
        Need(wire::Open(packet,!guest,key,h,payload),"signed look packet");
        player::SentHead({owner.look,owner.stream,frame.lifeStartSeq,seq,seq,0},frame.head,frame.target);
        Need(channel->Receive(h,payload,71,at,at),"accept signed look packet");
        Need(channel->PumpWith(71,owner.place,owner.look,[](auto,auto,auto){return true;},[](double t){return t;}),"pump look packet");
        motion::peer.Animation(seq,at,at);
    }
    wire::Remote Apply(Rig& copy,double at,double delta){
        motion::Display draw{};wire::Remote current{};
        Need(channel->DrawPrepared(71,owner.place,owner.look,at,delta,current,draw)&&draw.buffered&&
             draw.locatorValid&&current.headSample.stream==owner.stream,"real buffered head selection");
        player::ApplyFrame(Addr(copy.actor),draw.vectorsValid?draw.vectors.data():nullptr,0,&current.head,false,current.headSample);
        return current;
    }
};
inline void Cadence(std::uintptr_t base){
    Buffer path(133,9000,true);
    Rig copy(20,0x4f0cc758,0xc1cca4f4,base);
    wire::Frame f{};f.ownerAlive=f.spineValid=true;f.lifeStartSeq=1;
    for(unsigned i=0;i<5;++i)Store(Addr(f.spine)+16*i,Turn(0));
    for(unsigned seq=1;seq<=801;++seq){
        f.head={0x4f0cc758,0xc1cca4f4,{Turn(5),Turn(float(seq%40)),Turn(2)}};
        path.Push(seq,f);
        if(seq<3)continue;
        const auto current=path.Apply(copy,1000.+seq*16.,16);
        Need(current.headSample.lower==seq-2&&current.headSample.upper==seq-1,"offset viewer brackets");
        player::PostFrame(Addr(copy.actor));
    }
    const auto status=player::HeadPoseStatus();
    const auto sent=Rows(status,"sent",26),accepted=Rows(status,"received",26),shown=Rows(status,"display",72);
    unsigned complete=0;
    for(const auto& s:sent)if(s[2]==9000){
        const auto match=[&](const Row& r){return r[2]==9000&&r[4]==s[4]&&std::equal(s.begin()+8,s.begin()+22,r.begin()+8);};
        const auto draw=[&](const Row& r){return r[2]==9000&&r[4]+1==s[4]&&r[5]==s[4]&&r[7]==6&&
            std::equal(s.begin()+8,s.begin()+22,r.begin()+44)&&std::equal(r.begin()+8,r.begin()+22,r.begin()+58);};
        Need(s[4]==8*(complete+1)&&std::count_if(accepted.begin(),accepted.end(),match)==1&&
             std::count_if(shown.begin(),shown.end(),draw)==1,"continuous shifted trace comparison");
        ++complete;
    }
    Need(complete==100,"every eighth turn is comparable");
    std::puts("PASS r607 100 of 100 sampled turns matched with a one-sequence offset and interpolation");
}
inline void Holds(std::uintptr_t base){
    Buffer path(133,9001,false);
    Rig copy(20,0x4f0cc758,0xc1cca4f4,base);
    wire::Frame f{};f.ownerAlive=f.spineValid=true;f.lifeStartSeq=1;
    for(unsigned i=0;i<5;++i)Store(Addr(f.spine)+16*i,Turn(0));
    f.head={0x4f0cc758,0xc1cca4f4,{Turn(5),Turn(37),Turn(2)}};
    for(unsigned i=7;i<=9;++i)path.Push(i,f);
    const auto first=path.Apply(copy,1152,16);
    Need(first.headSample.lower==8&&head::Valid(first.head),"start held turn");
    player::PostFrame(Addr(copy.actor));
    f.head={};
    path.Push(10,f);
    const auto missing=path.Apply(copy,1176,24);
    Need(missing.headSample.lower==9&&missing.headSample.upper==10&&!head::Valid(missing.head),"missing buffered head");
    copy.Set(6,Turn(-15));
    player::PostFrame(Addr(copy.actor));
    Need(copy.Get(6)==first.head.rotation[1],"previous turn actually written");
    Sleep(120);
    copy.Set(6,Turn(-12));player::PostFrame(Addr(copy.actor));
    Need(copy.Get(6)==Turn(-12),"expired hold leaves stock rows alone");
    const auto draws=Rows(player::HeadPoseStatus(),"display",72);
    Need(draws.size()>=3,"missing hold or expiry evidence");
    const auto& held=draws[draws.size()-2];
    const auto& expired=draws.back();
    Need(held[2]==9001&&held[4]==9&&held[5]==10&&held[7]==6&&held[25]==8&&held[26]==9&&
         held[28]&&held[29]&&held[15]==std::bit_cast<unsigned>(first.head.rotation[1][1]),"held readback and original sequence");
    Need(expired[2]==9001&&expired[4]==9&&expired[7]==7&&!expired[23]&&expired[28]&&!expired[29]&&
         expired[15]==std::bit_cast<unsigned>(Turn(-12)[1]),"expiry recorded the untouched pose without a write");
    f.head=first.head;
    for(unsigned i=15;i<=17;++i)path.Push(i,f);
    const auto pending=path.Apply(copy,1280,128);
    Need(head::Valid(pending.head)&&head::Sampled(pending.headSample),"replacement has pending turn");
    Store(Addr(copy.actor)+0x94,21u);
    copy.Set(6,Turn(55));player::PostFrame(Addr(copy.actor));
    Need(copy.Get(6)==Turn(55)&&Rows(player::HeadPoseStatus(),"display",72)==draws,"replaced seat cannot claim a draw");
    std::puts("PASS r607 missing request retains the applied bracket, expiry reads stock and replacement cannot claim a draw");
}
inline void SameWorkerRecovery(std::uintptr_t base){
    using native_join::menu::Sid;
    Rig copy(20,0x4f0cc758,0xc1cca4f4,base);
    const auto before=Rows(player::HeadPoseStatus(),"display",72).size();
    const auto prior=standalone::partner_input::enabled.load();
    for(bool tracing:{false,true}){
        standalone::partner_input::enabled=tracing;
        const auto draw=[&](unsigned seq,float angle){
            head::Pose pose{0x4f0cc758,0xc1cca4f4,{Turn(angle/2),Turn(angle),Turn(angle/3)}};
            player::ApplyFrame(Addr(copy.actor),nullptr,0,&pose,false,{143,9002,1,seq,seq,0,pose,pose});
            player::PostFrame(Addr(copy.actor));
        };
        const auto matches=[&](float angle){
            return copy.Get(5)==Turn(angle/2)&&copy.Get(6)==Turn(angle)&&copy.Get(7)==Turn(angle/3);
        };
        copy.Set(6,Turn(-20));
        draw(7,12);
        Need(matches(12),"warm playback cache");
        copy.names[6][0]=Sid("l_eyeball");
        draw(8,24);
        Need(matches(12),"sampled name mismatch must refuse the turn");
        copy.names[6][0]=Sid("heada");
        draw(9,36);
        Need(matches(36),"same worker must write the next fresh pose after immediate repair");
    }
    standalone::partner_input::enabled=prior;
    const auto rows=Rows(player::HeadPoseStatus(),"display",72);
    Need(rows.size()==before+1&&rows.back()[2]==9002&&rows.back()[4]==8&&rows.back()[7]==3&&!rows.back()[23],
         "only the traced refusal is recorded");
    std::puts("PASS r607 same worker writes the first repaired turn after a sampled refusal with tracing off and on");
}
inline void ExpiryRetention(std::uintptr_t base){
    Rig copy(20,0x4f0cc758,0xc1cca4f4,base);
    const auto before=Rows(player::HeadPoseStatus(),"display",72);
    const auto draw=[&](unsigned seq,const head::Pose& pose){
        player::ApplyFrame(Addr(copy.actor),nullptr,0,&pose,false,{143,9003,1,seq,seq,0,pose,pose});
        player::PostFrame(Addr(copy.actor));
    };
    draw(8,{0x4f0cc758,0xc1cca4f4,{Turn(5),Turn(37),Turn(2)}});
    Need(copy.Get(6)==Turn(37),"sampled turn before the gap");
    Sleep(120);
    copy.Set(6,Turn(-12));
    for(unsigned seq=9;seq<=3208;++seq)draw(seq,{});
    const auto rows=Rows(player::HeadPoseStatus(),"display",72);
    Need(rows.size()==before.size()+402&&std::equal(before.begin(),before.end(),rows.begin()),
         "3200 missing requests must retain all earlier turns");
    const auto& turn=rows[before.size()];
    Need(turn[2]==9003&&turn[4]==8&&turn[7]==6&&turn[25]==8&&copy.Get(6)==Turn(-12),"keep the original turn and leave stock alone");
    for(unsigned i=0;i<=400;++i){
        const auto& row=rows[before.size()+1+i];
        const auto seq=i?8+8*i:9;
        Need(row[2]==9003&&row[4]==seq&&row[5]==seq&&row[7]==7&&!row[23]&&row[28]&&!row[29]&&
             row[15]==std::bit_cast<unsigned>(Turn(-12)[1]),"one expiry transition then only the requested sequence stride");
    }
    std::puts("PASS r607 3200 missing requests retain turn 8, expiry at 9 and 400 sampled requests without eviction");
}
inline void FrozenExpiry(std::uintptr_t base){
    Rig copy(20,0x4f0cc758,0xc1cca4f4,base);
    const auto actor=Addr(copy.actor);
    const auto before=Rows(player::HeadPoseStatus(),"display",72).size();
    const auto publish=[&](unsigned seq,const head::Pose& pose){
        player::ApplyFrame(actor,nullptr,0,&pose,false,{143,9004,1,seq,seq,0,pose,pose});
    };
    const auto stock=[&](float angle){
        copy.Set(6,Turn(angle));
        player::PostFrame(actor);
        Need(copy.Get(6)==Turn(angle),"expired request must leave the moving stock head alone");
    };
    const head::Pose pose{0x4f0cc758,0xc1cca4f4,{Turn(5),Turn(37),Turn(2)}};
    publish(8,pose);
    player::PostFrame(actor);
    Need(copy.Get(6)==Turn(37),"write turn 8 before freezing the request");
    Sleep(120);
    stock(-12);
    stock(-11);
    publish(16,{});
    stock(-10);
    stock(-9);

    // A new live pose can still be held and then refused on the very same request.
    publish(23,pose);
    publish(24,{});
    player::PostFrame(actor);
    Need(copy.Get(6)==Turn(37),"missing 24 must still write held turn 23");
    copy.names[6][0]=native_join::menu::Sid("l_eyeball");
    player::PostFrame(actor);
    copy.names[6][0]=native_join::menu::Sid("heada");

    const auto rows=Rows(player::HeadPoseStatus(),"display",72);
    Need(rows.size()==before+5,"moving stock must log just one expiry each for frozen 8 and missing 16");
    const auto& turn=rows[before];
    Need(turn[2]==9004&&turn[4]==8&&turn[7]==6&&turn[25]==8,"keep the original matched turn");
    for(unsigned i=1;i<=2;++i){
        const auto& r=rows[before+i];
        Need(r[2]==9004&&r[4]==8*i&&r[5]==8*i&&r[7]==7&&!r[23]&&r[28]==i-1&&!r[29]&&
             r[15]==std::bit_cast<unsigned>(Turn(i==1?-12.f:-10.f)[1]),"retain the first stock read for each expiry");
    }
    const auto& held=rows[before+3];
    const auto& refused=rows[before+4];
    Need(held[2]==9004&&held[4]==24&&held[7]==6&&held[25]==23&&held[28]&&held[29]&&
         refused[2]==9004&&refused[4]==24&&refused[7]==3&&!refused[23]&&refused[28]&&!refused[29],
         "keep both the held write and changed outcome for request 24");
    std::puts("PASS r607 moving stock logs one expiry each for frozen 8 and missing 16, preserving a held write and refusal");
}
inline void Run(){
    Bench();
    for(bool encounter:{false,true})for(bool newest:{false,true})for(bool rebase:{false,true})
        Buffered(encounter,newest,rebase);
    std::puts("PASS r607 buffered hideout keeps the selected head and spine together, encounter unchanged");
    constexpr std::uintptr_t base=0x140000000;
    player::ResetFrames();player::BindFrameSeats(nullptr);player::InstallFrames(base);player::FrameStart();
    const auto verified=head::targetVerified.exchange(true);
    const auto priorLife=standalone::partner_input::Current().life;
    unsigned total=0,abbyEllie=0,ellieDina=0;
    for(const auto& body:nr_face_catalog::Banks)for(const auto& viewer:nr_face_catalog::Banks)for(bool guest:{false,true}){
        Rig owner(10,body.skeleton,body.hierarchy,base),copy(20,body.skeleton,body.hierarchy,base),
            local(30,viewer.skeleton,viewer.hierarchy,base);
        const auto neck=body.skeleton==0x9a018a16u?7u:5u;
        Buffer path(133,++total,guest);
        std::array<std::uintptr_t,2> slot{0,Addr(local.actor)};
        standalone::partner_input::Bind({71,31,41,0,Addr(slot),30,Addr(local.actor),0,153,153});
        Store(Addr(owner.actor)+0x4a88,Addr(slot));Store(Addr(owner.actor)+0x4a90,30u);
        Store(Addr(owner.actor)+0x3bd0,Addr(slot));Store(Addr(owner.actor)+0x3bd8,29u);
        wire::Frame frame{};frame.ownerAlive=frame.spineValid=true;frame.lifeStartSeq=1;
        head::Pose lower{},upper{};
        for(unsigned seq=7;seq<=9;++seq){
            player::FrameStart(); // binding and the first accepted stream retire the prior frame epoch
            player::OwnerSpine(Addr(owner.actor),frame.spine.data());
            owner.Set(neck,Turn(10));owner.Set(neck+1,Turn((guest?1.f:-1.f)*float(10*(seq-6))));owner.Set(neck+2,Turn(3));
            if(seq==7)Store(Addr(owner.actor)+0x4a90,29u);
            if(seq==8)Store(Addr(owner.actor)+0x4a90,30u);
            if(seq==9)Store(Addr(owner.actor)+0x4a88,std::uintptr_t{0});
            if(seq==9)Store(Addr(owner.actor)+0x4a90,0u);
            player::OwnerPostFrame(Addr(owner.actor));
            Need(player::SolvedHead(Addr(owner.actor),frame.head,frame.spine.data(),&frame.target),"completed rig head");
            const auto choice=seq==7?head::Target::Stale:seq==8?head::Target::Partner:head::Target::Empty;
            Need(frame.target.object==choice&&frame.target.interest==head::Target::Stale,"stock target uses slot and generation");
            if(seq==7)lower=frame.head;
            if(seq==8)upper=frame.head;
            path.Push(seq,frame);
        }
        motion::Vectors viewerSpine{};
        player::OwnerSpine(Addr(local.actor),viewerSpine.data());
        const auto prior=local.rows;
        const auto current=path.Apply(copy,1144,16);
        const auto& k=current.headSample;
        Need(k.lower==7&&k.upper==8&&k.fraction>.49f&&k.fraction<.51f,"viewer offset by one with a real interpolation bracket");
        const auto expected=head::At(lower,upper,k.fraction);
        player::PostFrame(Addr(copy.actor));
        Need(copy.Get(neck)==expected.rotation[0]&&copy.Get(neck+1)==expected.rotation[1]&&copy.Get(neck+2)==expected.rotation[2]&&
            local.rows==prior&&copy.Get(neck+3)==Turn(0),"copy alone receives signed head on this rig pair");
        if((body.family=="abby"&&viewer.family=="ellie")||(body.family=="ellie"&&viewer.family=="abby"))++abbyEllie;
        if((body.family=="dina"&&viewer.family=="ellie")||(body.family=="ellie"&&viewer.family=="dina"))++ellieDina;
    }
    standalone::partner_input::Bind(priorLife);
    head::targetVerified=verified;
    Need(total==1250&&abbyEllie==24&&ellieDina==16,"both network roles for all pair directions");
    const auto saved=player::HeadPoseStatus();
    const auto sent=Rows(saved,"sent",26),received=Rows(saved,"received",26),display=Rows(saved,"display",72);
    Need(sent.size()>=total&&received.size()>=total&&display.size()>=total,"all three lanes must contain every sampled turn");
    for(unsigned i=0;i<total;++i){
        const auto& s=sent[sent.size()-total+i];
        const auto& r=received[received.size()-total+i];
        const auto& d=display[display.size()-total+i];
        Need(s[2]==i+1&&s[4]==8&&s[7]==0&&s[23]==153&&s[24]==2&&s[25]==4&&r[7]==9&&
             std::equal(s.begin()+1,s.begin()+7,r.begin()+1)&&std::equal(s.begin()+8,s.begin()+22,r.begin()+8),"same accepted sequence and owner pose");
        Need(d[2]==s[2]&&d[4]==7&&d[5]==s[4]&&d[7]==6&&d[25]==7&&d[26]==8&&d[30]==s[8]&&
             std::equal(s.begin()+8,s.begin()+22,d.begin()+44)&&std::equal(d.begin()+8,d.begin()+22,d.begin()+58),
             "complete interpolation evidence and actual joint readback");
    }
    const auto priorTrace=standalone::partner_input::enabled.exchange(false);
    player::SentHead({777,55,1,8,8,0},{});player::ReceivedHead({777,55,1,8,8,0},{});
    standalone::partner_input::enabled=priorTrace;
    Need(saved==player::HeadPoseStatus(),"trace off omits observations");
    std::cout<<"PASS r607 "<<total<<" signed rig and viewer combinations, both network directions through the buffer\n";
    std::puts("PASS r607 every sampled send matches accepted sequence, both endpoints and post-animation readback");
    Cadence(base);
    Holds(base);
    SameWorkerRecovery(base);
    ExpiryRetention(base);
    FrozenExpiry(base);
    player::ResetFrames();player::FrameStart();player::InstallFrames(0);
}
}
