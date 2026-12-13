#pragma once
#include "player_draw_evidence.hpp"
#include <algorithm>
#include <string>

namespace standalone::partner_blend {
using player_draw::Fact;
using Id=std::uint64_t;
inline constexpr unsigned joints=7, allJoints=(1u<<joints)-1;
extern "C" {
    extern std::atomic<Id> NR_BlendCommand,NR_BlendEnd,NR_BlendSerial,NR_BlendDone;
    using Entry=void(*)();
    extern Entry NR_BlendOriginal;
    void NR_ObserveBlend();
}
struct Clip { Id name{}; unsigned source{},hierarchy{}; };
struct Node {
    unsigned op{},slot{},a{},b{},mode{},maskSet{},offset{};
    float weight{};
    Clip clip{};
};
// Node zero denotes unobserved ancestry. Nodes are immutable versions of slots,
// so an in-place blend keeps both inputs as they were before its write.
struct Plan {
    std::array<Node,192> nodes{};
    unsigned count{},root{},output{},receiver{},captureMask{};
    bool terminated{};
    std::array<unsigned,2> captured{};
    unsigned Import(const Plan& source,unsigned id){
        if(!id||id>source.count)return 0;
        std::array<unsigned,192> translated{};std::array<bool,192> wanted{};wanted[id]=true;
        for(unsigned i=id;i>0;--i)if(wanted[i]){
            wanted[source.nodes[i].a]=true;wanted[source.nodes[i].b]=true;
        }
        const auto needed=std::count(wanted.begin()+1,wanted.end(),true);
        if(count+static_cast<size_t>(needed)>=nodes.size())return 0;
        for(unsigned i=1;i<=id;++i)if(wanted[i]){
            auto v=source.nodes[i];v.a=translated[v.a];v.b=translated[v.b];
            translated[i]=++count;nodes[count]=v;
        }
        return translated[id];
    }
    template<class Resolve>
    bool Decode(std::span<const unsigned> words,Resolve resolve){
        return Decode(words,resolve,[](Id,bool){return -1;},nullptr);
    }
    template<class Resolve,class Store>
    bool Decode(std::span<const unsigned> words,Resolve resolve,Store store,const Plan* saved){
        count=root=output=captureMask=0;terminated=false;captured={};
        if(words.size()<4||words.size()>1280||words[0]!=0x20003||!words[1]||words[1]>64)return false;
        std::array<unsigned,64> slots{};
        const auto valid=[&](unsigned s){return s<words[1];};
        for(unsigned at=2;at<words.size();){
            const auto* c=words.data()+at;
            const unsigned op=c[0]&65535,n=c[0]>>16;
            if(!n||n>words.size()-at)return false;
            if(op==4){
                if(n!=2||at+n!=words.size())return false;
                terminated=true;output=root=slots[0];
                // Copies preserve both the provenance and the measured input pose.
                while(root&&(nodes[root].op==15||nodes[root].op==25))root=nodes[root].a;
                return root&&(nodes[root].op==8||nodes[root].op==9);
            }
            Node v{};v.op=op;v.offset=at;
            if(op==7&&n==6&&valid(c[4])){
                v.slot=c[4];v.clip=resolve(Id{c[2]}|(Id{c[3]}<<32));
            }else if((op==8||op==9)&&n==(op==8?6u:12u)&&valid(c[1])&&valid(c[2])&&valid(c[3])){
                if(c[3]!=c[1]&&c[3]!=c[2])return false;
                v.slot=c[3];v.a=slots[c[1]];v.b=slots[c[2]];v.mode=c[4];
                v.weight=std::bit_cast<float>(c[5]);
                if(!std::isfinite(v.weight)||v.weight<0||v.weight>1)return false;
                if(op==9)v.maskSet=c[10];
            }else if(op==15&&n==4&&valid(c[1])&&valid(c[2])){
                v.slot=c[2];v.a=slots[c[1]];
            }else if((op==13||op==11||op==10)&&n==2&&valid(c[1])){
                v.slot=c[1];if(op!=13)v.a=slots[c[1]];
            }else if((op==0x21&&n==4)||(op==0x0c&&n==10)||(op==0x20&&n==10)){
                if(!valid(c[1]))return false;
                v.slot=c[1];
                if(op==0x21){
                    const int i=store(Id{c[2]}|(Id{c[3]}<<32),false);
                    if(i>=0&&i<2){
                        if(captureMask&(1u<<i))v.a=captured[i];
                        else if(saved)v.a=Import(saved[i],saved[i].root);
                    }
                }
            }else if((op==0x22&&n==4)||(op==0x1b&&n==4)||(op==0x1c&&n==2)||(op==0x1d&&n==6)){
                if(op==0x22&&valid(c[1])){
                    const int i=store(Id{c[2]}|(Id{c[3]}<<32),true);
                    if(i>=0&&i<2){captured[i]=slots[c[1]];captureMask|=1u<<i;}
                }
                at+=n;continue;
            }else if(op==25&&(n==10||n==16)&&valid(c[6])){
                const Id kind=Id{c[2]}|(Id{c[3]}<<32);
                if(n==10&&(kind==0xae11f3fb9eb0b934ULL||kind==0x1af9425621463f95ULL)){
                    if(!valid(c[7])||(kind==0x1af9425621463f95ULL&&!valid(c[9])))return false;
                    at+=n;continue;
                }
                if(n==16&&kind==0x0bd2e9d87d2e194aULL){v.slot=c[6];v.a=slots[v.slot];}
                else return false;
            }else return false;
            if(count+1>=nodes.size())return false;
            nodes[++count]=v;slots[v.slot]=count;at+=n;
        }
        return false;
    }
};
struct Input {
    std::array<unsigned char,joints> lane{},group{};
    std::array<std::array<Id,2>,joints> mask{};
    std::array<Fact,joints> nearReference{};
    unsigned sampled{};
};
struct Key {
    Id actor{},handle{},generation{},frame{},rig{},resource{};
    bool operator==(const Key&)const=default;
};
// The native joint mask numbers lanes from the high bit of each 64-bit word.
inline bool Written(const std::array<Id,2>& mask,unsigned lane){
    return lane<128&&(mask[lane/64]&(Id{1}<<(63-(lane%64))))!=0;
}
template<class Read>
void ObserveInput(Input& input,unsigned joint,unsigned group,unsigned lane,Id slotLane,Id poses,Id masks,
                  const std::array<float,12>& rest,Read read){
    if(joint>=joints||lane>=128||group>255||(input.sampled&(1u<<joint)))return;
    if(!read(masks+16*slotLane,input.mask[joint].data(),16))return;
    input.sampled|=1u<<joint;input.group[joint]=static_cast<unsigned char>(group);
    input.lane[joint]=static_cast<unsigned char>(lane);
    Id pose{};std::array<float,12> actual{};
    if(Written(input.mask[joint],lane)&&read(poses+sizeof(Id)*slotLane,&pose,sizeof(pose))&&pose>=0x10000&&
       pose<0x00007ffffffff000ULL-128*sizeof(actual)&&read(pose+lane*sizeof(actual),actual.data(),sizeof(actual)))
        input.nearReference[joint]=player_draw::NearReferenceRotation(actual,rest);
}
struct Sample {
    Key key{};Plan plan{};
    unsigned publication{},route{},slots[2]{};
    std::array<Input,2> inputs{};
    std::array<float,joints> overlayWeight{};
    unsigned weighted{};
};
// Draw completion qualifies the last good sample, as in the TW receive ladder.
struct DrawHistory {
    Id lease{},scope{},frame{},lastGood{},lastTick{};
    bool Next(Id nextLease,Id nextScope,Id nextFrame,Id now,bool sameRig){
        if(lease!=nextLease||scope!=nextScope||!sameRig||now<lastTick||now-lastTick>250||
           nextFrame<frame||nextFrame-frame>1)lastGood=0;
        const bool fresh=nextFrame!=frame||lease!=nextLease||scope!=nextScope||!sameRig;
        lease=nextLease;scope=nextScope;frame=nextFrame;lastTick=now;
        return fresh;
    }
    bool CanHold(Id now)const{return lastGood&&now>=lastGood&&now-lastGood<=8156;}
};
struct CompletedDraw {Id actor{},rig{},frame{},generation{};bool bad{};};
inline std::atomic<CompletedDraw> completedDraw{};
struct HoldUse {Id frame{},source{},generation{};bool commands{};Id tick{},episode{},wire{},move{};};
inline std::array<HoldUse,256> uses{};
inline std::mutex useLock;
inline std::atomic<Id> useLoss{};
inline Id useCount{};
inline void NoteHold(Id frame,Id source,Id generation,bool commands,Id tick=0,player_draw::Watch watch={}){
    std::unique_lock lock(useLock,std::try_to_lock);
    if(!lock){++useLoss;return;}
    uses[useCount++%uses.size()]={frame,source,generation,commands,tick,watch.episode,watch.wire,watch.move};
}
inline std::atomic<Id> commandHolds{};
inline std::atomic<Id> heldDraws{},heldFrame{},heldSourceFrame{},heldGeneration{};
struct Trace {
    std::mutex worker,history;
    Sample pending{};
    Id command{},serial{};
    std::array<Sample,128> rows{};
    size_t next{},used{};
    // Preserve the first completed graph in a held sequence even if ordinary near-rest draws fill the journal.
    struct HeldGraph { Id source{}; Sample sample{}; };
    std::array<HeldGraph,8> heldGraphs{};
    size_t heldNext{};
    void KeepHeldGraph(Id frame,Id source,Id generation){
        std::unique_lock lock(history,std::try_to_lock);
        if(!lock||!used)return;
        const auto& sample=rows[(next+rows.size()-1)%rows.size()];
        if(sample.key.frame!=frame||sample.key.generation!=generation)return;
        const auto& prior=heldGraphs[(heldNext+heldGraphs.size()-1)%heldGraphs.size()];
        if(prior.source==source&&prior.sample.key.generation==generation&&prior.sample.key.rig==sample.key.rig)return;
        heldGraphs[heldNext]={source,sample};
        heldNext=(heldNext+1)%heldGraphs.size();
    }
    std::atomic<Id> lost{},unmatched{},emitted{};
    void Draw(const Key& key,Fact nearReference,bool visible,Id complete){
        if(!visible||nearReference!=Fact::Yes)return;
        std::unique_lock guard(worker,std::try_to_lock);
        if(!guard||pending.key!=key||!command||!complete||serial!=complete||complete!=NR_BlendSerial.load()){++unmatched;return;}
        std::unique_lock out(history,std::try_to_lock);
        if(!out){++lost;return;}
        if(used&&rows[(next+rows.size()-1)%rows.size()].key==key)return;
        rows[next]=pending;next=(next+1)%rows.size();
        if(used<rows.size())++used;else ++lost;
        ++emitted;
    }
    std::string Report(){
        std::vector<Sample> saved;
        {std::lock_guard lock(history);saved.reserve(used);
         for(size_t i=0;i<used;++i)saved.push_back(rows[(next+rows.size()-used+i)%rows.size()]);
         for(const auto& h:heldGraphs)if(h.source&&std::none_of(saved.begin(),saved.end(),[&](const Sample& s){return s.key==h.sample.key;}))
             saved.push_back(h.sample);}
        std::ostringstream o;
        o<<"{\"nearReferenceDrawsStored\":"<<emitted<<",\"unmatched\":"<<unmatched<<",\"lost\":"<<lost
         <<",\"lastGoodHolds\":"<<heldDraws.load()<<",\"lastHeldRender\":"<<heldFrame.load()
         <<",\"lastGoodRender\":"<<heldSourceFrame.load()<<",\"lastHeldGeneration\":"<<heldGeneration.load()
         <<",\"jointOrder\":[\"spinec\",\"l_clavicle\",\"r_clavicle\",\"l_shoulder\",\"r_shoulder\",\"l_elbow\",\"r_elbow\"],\"samples\":[";
        bool comma=false;
        for(const auto& s:saved){
            if(comma)o<<',';comma=true;
            const auto& p=s.plan;const auto& root=p.nodes[p.root];
            o<<"{\"render\":"<<s.key.frame<<",\"handle\":"<<s.key.handle<<",\"generation\":"<<s.key.generation
             <<",\"baseRoute\":\""<<player_draw::BaseName(static_cast<player_draw::BaseRoute>(s.route))<<"\",\"publication\":"<<s.publication
             <<",\"receiverHierarchy\":"<<p.receiver<<",\"finalBlend\":"<<p.root<<",\"deliveredNode\":"<<p.output<<",\"producers\":[";
            std::array<bool,192> usedNodes{};usedNodes[p.output]=true;
            for(unsigned i=p.output;i>0;--i)if(usedNodes[i]){usedNodes[p.nodes[i].a]=true;usedNodes[p.nodes[i].b]=true;}
            bool first=true;
            for(unsigned i=1;i<=p.output;++i)if(usedNodes[i]){
                const auto& v=p.nodes[i];if(!first)o<<',';first=false;
                o<<"{\"id\":"<<i<<",\"opcode\":"<<v.op<<",\"slot\":"<<v.slot<<",\"a\":"<<v.a<<",\"b\":"<<v.b;
                if(v.op==7)o<<",\"clip\":\""<<std::hex<<v.clip.name<<std::dec<<"\",\"sourceSkeleton\":"<<v.clip.source
                    <<",\"clipHierarchy\":"<<v.clip.hierarchy<<",\"hierarchyMatch\":"<<player_draw::Json(!v.clip.hierarchy||!p.receiver?Fact::Unknown:v.clip.hierarchy==p.receiver?Fact::Yes:Fact::No);
                if(v.op==8||v.op==9)o<<",\"mode\":"<<v.mode<<",\"weight\":"<<v.weight<<",\"jointSet\":"<<v.maskSet;
                o<<'}';
            }
            o<<"],\"inputs\":[";
            for(unsigned side=0;side<2;++side){
                if(side)o<<',';const auto& data=s.inputs[side];
                o<<"{\"slot\":"<<s.slots[side]<<",\"producer\":"<<(side?root.b:root.a)<<",\"upperJoints\":[";
                for(unsigned j=0;j<joints;++j){
                    if(j)o<<',';
                    if(!(data.sampled&(1u<<j))){o<<"null";continue;}
                    o<<"{\"group\":"<<unsigned(data.group[j])<<",\"lane\":"<<unsigned(data.lane[j])<<",\"poseMask\":[\""<<std::hex<<data.mask[j][0]<<"\",\""<<data.mask[j][1]<<std::dec
                     <<"\"],\"written\":"<<(Written(data.mask[j],data.lane[j])?"true":"false")<<",\"rotationNearReference\":"<<player_draw::Json(data.nearReference[j])<<",\"overlayFactor\":";
                    if(s.weighted&(1u<<j))o<<s.overlayWeight[j];else o<<"null";
                    o<<",\"authoredWeight\":";
                    if(!(s.weighted&(1u<<j))||(root.mode!=1&&root.mode!=2))o<<"null";
                    else o<<(side?s.overlayWeight[j]:root.mode==2?1.f:1.f-s.overlayWeight[j]);
                    o<<'}';
                }
                o<<"]}";
            }
            o<<"]}";
        }
        o<<"],\"twCommandHolds\":"<<commandHolds.load()<<",\"holdTraceDropped\":"<<useLoss.load();
        std::array<HoldUse,256> historyRows{};Id copied{};
        {std::lock_guard lock(useLock);historyRows=uses;copied=useCount;}
        const Id begin=copied>historyRows.size()?copied-historyRows.size():0;
        o<<",\"holdTraceOverwritten\":"<<begin<<",\"holdTrace\":[";
        for(auto i=begin;i<copied;++i){
            const auto& r=historyRows[i%historyRows.size()];if(i!=begin)o<<',';
            o<<"{\"frame\":"<<r.frame<<",\"sourceFrame\":"<<r.source<<",\"generation\":"<<r.generation
             <<",\"tick\":"<<r.tick<<",\"episode\":"<<r.episode<<",\"wire\":"<<r.wire<<",\"move\":"<<r.move
             <<",\"route\":\""<<(r.commands?"TW list":"evaluated pose")<<"\"}";
        }
        o<<"]}";return o.str();
    }
};
inline std::atomic<bool> enabled{true};
inline Trace trace;
}
