#pragma once
#include "../../pose_lossless.hpp"

namespace nr_enemy::segmented::transport {
// All state belongs to the network worker. Deltas reference only an explicitly
// acknowledged complete frame. Full packets remain independently decodable.
inline constexpr unsigned Envelope=28,Magic=0x3144454e;
struct Saved {std::uint32_t sequence{},crc{};std::vector<std::uint8_t> bytes;};
struct State {
    std::array<Saved,8> tx{},rx{};unsigned txNext{},rxNext{};
    Saved acknowledged{};std::uint64_t acknowledgedAt{},fullAt{};
    void Reset(){for(auto& x:tx)x={};for(auto& x:rx)x={};acknowledged={};txNext=rxNext=0;acknowledgedAt=fullAt=0;}
    bool Ack(std::uint32_t sequence,std::uint32_t crc,std::uint64_t now){
        if(sequence<=acknowledged.sequence)return false;
        for(const auto& f:tx)if(f.sequence==sequence&&f.crc==crc&&!f.bytes.empty()){
            acknowledged=f;acknowledgedAt=now;return true;}
        return false;
    }
    void Remember(std::uint32_t sequence,std::span<const std::uint8_t> bytes,bool sending){
        auto& f=sending?tx[txNext++%tx.size()]:rx[rxNext++%rx.size()];
        f.sequence=sequence;f.crc=nr_pose_transport::Crc(bytes);f.bytes.assign(bytes.begin(),bytes.end());
    }
};
inline std::vector<std::uint8_t> Shuffle(std::span<const std::uint8_t> input,bool reverse){
    std::vector<std::uint8_t> out(input.size());const auto words=input.size()/4;
    for(std::size_t i=0;i<words;++i)for(unsigned lane=0;lane<4;++lane)
        if(reverse)out[i*4+lane]=input[lane*words+i];else out[lane*words+i]=input[i*4+lane];
    for(auto i=words*4;i<input.size();++i)out[i]=input[i];return out;
}
class Codec {
    nr_pose_transport::Codec full_,delta_;
public:
    std::atomic<std::uint64_t> rawBytes{},wireBytes{},fullFrames{},deltaFrames{},decoded{},rejected{},missingBase{},acks{};
    std::vector<std::uint8_t> Pack(State& state,std::uint32_t sequence,std::span<const std::uint8_t> input,unsigned maximum,std::uint64_t now){
        if(!sequence||input.empty()||input.size()>maximum)return {};
        auto packed=full_.Pack(input,maximum);if(packed.empty())return {};
        unsigned mode{};const auto& base=state.acknowledged;
        if(base.sequence&&base.bytes.size()==input.size()&&now>=state.acknowledgedAt&&now-state.acknowledgedAt<=250&&
            state.fullAt&&now>=state.fullAt&&now-state.fullAt<750){
            std::vector<std::uint8_t> diff(input.size());for(std::size_t i=0;i<input.size();++i)diff[i]=input[i]^base.bytes[i];
            auto encoded=delta_.Pack(Shuffle(diff,false),maximum);
            if(!encoded.empty()&&encoded.size()<packed.size()){packed=std::move(encoded);mode=1;}
        }
        std::vector<std::uint8_t> out(Envelope+packed.size());
        nr_pose_transport::Put32(out.data(),Magic);nr_pose_transport::Put32(out.data()+4,mode);
        nr_pose_transport::Put32(out.data()+8,static_cast<std::uint32_t>(input.size()));
        nr_pose_transport::Put32(out.data()+12,mode?base.sequence:0);nr_pose_transport::Put32(out.data()+16,mode?base.crc:0);
        nr_pose_transport::Put32(out.data()+20,nr_pose_transport::Crc(input));nr_pose_transport::Put32(out.data()+24,static_cast<std::uint32_t>(packed.size()));
        std::memcpy(out.data()+Envelope,packed.data(),packed.size());state.Remember(sequence,input,true);
        if(mode)++deltaFrames;else {++fullFrames;state.fullAt=now;}
        rawBytes+=input.size();wireBytes+=out.size();return out;
    }
    bool Unpack(const State& state,std::span<const std::uint8_t> input,unsigned maximum,std::vector<std::uint8_t>& output){
        output.clear();const auto fail=[&]{output.clear();++rejected;return false;};
        if(input.size()<=Envelope||input.size()>maximum+nr_pose_transport::EnvelopeBytes+Envelope||nr_pose_transport::Get32(input.data())!=Magic)return fail();
        const auto mode=nr_pose_transport::Get32(input.data()+4),size=nr_pose_transport::Get32(input.data()+8);
        const auto sequence=nr_pose_transport::Get32(input.data()+12),crc=nr_pose_transport::Get32(input.data()+16);
        if(mode>1||!size||size>maximum||nr_pose_transport::Get32(input.data()+24)!=input.size()-Envelope||(!mode&&(sequence||crc)))return fail();
        const Saved* base=nullptr;
        if(mode){for(const auto& f:state.rx)if(f.sequence==sequence&&f.crc==crc&&f.bytes.size()==size){base=&f;break;}
            if(!base){++missingBase;return fail();}}
        if(!full_.Unpack(input.subspan(Envelope),maximum,output)||output.size()!=size)return fail();
        if(mode){output=Shuffle(output,true);for(std::size_t i=0;i<output.size();++i)output[i]^=base->bytes[i];}
        if(nr_pose_transport::Crc(output)!=nr_pose_transport::Get32(input.data()+20))return fail();++decoded;return true;
    }
    std::string Json()const{return "{\"codec\":\"acknowledged_xor_shuffle_xpress_lossless\",\"rawBytes\":"+std::to_string(rawBytes.load())+
        ",\"wireBytes\":"+std::to_string(wireBytes.load())+",\"fullFrames\":"+std::to_string(fullFrames.load())+",\"deltaFrames\":"+std::to_string(deltaFrames.load())+
        ",\"decoded\":"+std::to_string(decoded.load())+",\"rejected\":"+std::to_string(rejected.load())+",\"missingBase\":"+std::to_string(missingBase.load())+",\"acks\":"+std::to_string(acks.load())+"}";}
};
}
