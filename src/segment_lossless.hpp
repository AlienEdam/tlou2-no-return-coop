#pragma once
#include <Windows.h>
#include <compressapi.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include <algorithm>
#include <cstring>
#pragma comment(lib,"cabinet.lib")

// Worker-thread transport only. Every frame is independent: no temporal delta,
// quantization, baseline cache or native animation changes. The caller verifies
// the existing fragment MAC/session before passing assembled bytes here.
namespace nr_pose_transport {
inline constexpr std::size_t EnvelopeBytes=20;
inline constexpr std::uint32_t Magic=0x31434c50; // PLC1
inline void Put32(std::uint8_t* p,std::uint32_t value){for(unsigned i=0;i<4;++i)p[i]=static_cast<std::uint8_t>(value>>(i*8));}
inline std::uint32_t Get32(const std::uint8_t* p){std::uint32_t v{};for(unsigned i=0;i<4;++i)v|=std::uint32_t(p[i])<<(i*8);return v;}
inline constexpr auto CrcTable=[] {
    std::array<std::uint32_t,256> table{};
    for(unsigned i=0;i<table.size();++i){auto c=i;for(unsigned b=0;b<8;++b)c=(c>>1)^(0xedb88320u&(~(c&1u)+1u));table[i]=c;}return table;
}();
inline std::uint32_t Crc(std::span<const std::uint8_t> bytes){
    std::uint32_t c=~0u;for(const auto b:bytes)c=CrcTable[(c^b)&255]^(c>>8);return ~c;
}
class Codec {
    COMPRESSOR_HANDLE compressor_{};DECOMPRESSOR_HANDLE decompressor_{};
    bool triedCompressor_{},triedDecompressor_{};
public:
    std::atomic<std::uint64_t> rawBytes{},wireBytes{},packed{},raw{},decoded{},rejected{};
    Codec()=default;Codec(const Codec&)=delete;Codec& operator=(const Codec&)=delete;
    ~Codec(){if(compressor_)CloseCompressor(compressor_);if(decompressor_)CloseDecompressor(decompressor_);}
    std::vector<std::uint8_t> Pack(std::span<const std::uint8_t> input,std::size_t maximum){
        if(input.empty()||input.size()>maximum||maximum>100000)return {};
        if(!triedCompressor_){triedCompressor_=true;CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&compressor_);}
        std::vector<std::uint8_t> result(EnvelopeBytes+input.size());SIZE_T written{};
        const bool compressed=compressor_&&Compress(compressor_,input.data(),input.size(),result.data()+EnvelopeBytes,input.size(),&written)
            &&written>0&&written<input.size();
        if(compressed){result.resize(EnvelopeBytes+written);++packed;}
        else {std::memcpy(result.data()+EnvelopeBytes,input.data(),input.size());++raw;}
        Put32(result.data(),Magic);result[4]=1;result[5]=compressed?1:0;
        Put32(result.data()+8,static_cast<std::uint32_t>(input.size()));
        Put32(result.data()+12,static_cast<std::uint32_t>(result.size()-EnvelopeBytes));Put32(result.data()+16,Crc(input));
        rawBytes+=input.size();wireBytes+=result.size();return result;
    }
    bool Unpack(std::span<const std::uint8_t> input,std::size_t maximum,std::vector<std::uint8_t>& output){
        output.clear();
        const auto fail=[&]{output.clear();++rejected;return false;};
        if(maximum>100000||input.size()<=EnvelopeBytes||input.size()>maximum+EnvelopeBytes||Get32(input.data())!=Magic
            ||input[4]!=1||input[5]>1||input[6]||input[7])return fail();
        const auto count=Get32(input.data()+8),encoded=Get32(input.data()+12);
        if(!count||count>maximum||encoded!=input.size()-EnvelopeBytes||!encoded)return fail();
        if(!input[5]){
            if(encoded!=count)return fail();output.assign(input.begin()+EnvelopeBytes,input.end());
        }else{
            if(encoded>=count)return fail();
            if(!triedDecompressor_){triedDecompressor_=true;CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&decompressor_);}
            if(!decompressor_)return fail();
            // Never allocate the length suggested by the OS or the compressed
            // buffer. Only this authenticated, independently bounded size.
            output.resize(count);SIZE_T actual{};
            if(!Decompress(decompressor_,input.data()+EnvelopeBytes,encoded,output.data(),count,&actual)||actual!=count)return fail();
        }
        if(Crc(output)!=Get32(input.data()+16))return fail();++decoded;return true;
    }
    std::string Json()const{return "{\"codec\":\"xpress_huff_lossless\",\"rawBytes\":"+std::to_string(rawBytes.load())+
        ",\"wireBytes\":"+std::to_string(wireBytes.load())+",\"compressedFrames\":"+std::to_string(packed.load())+
        ",\"rawFrames\":"+std::to_string(raw.load())+",\"decoded\":"+std::to_string(decoded.load())+",\"rejected\":"+std::to_string(rejected.load())+"}";}
};
}
