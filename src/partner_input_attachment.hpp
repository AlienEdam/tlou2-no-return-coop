// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <compressapi.h>
#include <ostream>
#include <vector>
#pragma comment(lib,"cabinet.lib")

namespace standalone::partner_input {
using Bytes=std::vector<unsigned char>;
inline void Append(Bytes& out,const void* ptr,size_t n){
    const auto* data=static_cast<const unsigned char*>(ptr);out.insert(out.end(),data,data+n);
}
// Incident-only work. Keep the JSON readable and use one durable write for all
// three histories. Incompressible data and compression failures use raw bytes.
inline void Attachment(std::ostream& out,const char* name,const Bytes& raw){
    Bytes compressed;
    if(raw.size()>256){
        COMPRESSOR_HANDLE encoder{};
        if(CreateCompressor(COMPRESS_ALGORITHM_XPRESS,nullptr,&encoder)){
            struct Close {COMPRESSOR_HANDLE h;~Close(){CloseCompressor(h);}} close{encoder};
            size_t n{};
            Compress(encoder,const_cast<unsigned char*>(raw.data()),raw.size(),nullptr,0,&n);
            if(n){
                compressed.resize(n);
                if(Compress(encoder,const_cast<unsigned char*>(raw.data()),raw.size(),compressed.data(),n,&n)&&n<raw.size())compressed.resize(n);
                else compressed.clear();
            }
        }
    }
    const auto& data=compressed.empty()?raw:compressed;
    out<<",\""<<name<<"\":{\"bytes\":"<<raw.size()<<",\"encoding\":\""<<(compressed.empty()?"raw":"xpress")<<"\",\"base64\":\"";
    constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for(size_t i=0;i<data.size();i+=3){
        const unsigned word=unsigned(data[i])<<16|(i+1<data.size()?unsigned(data[i+1])<<8:0)|(i+2<data.size()?data[i+2]:0);
        const char block[]{alphabet[word>>18],alphabet[(word>>12)&63],i+1<data.size()?alphabet[(word>>6)&63]:'=',
                           i+2<data.size()?alphabet[word&63]:'='};
        out.write(block,4);
    }
    out<<"\"}";
}
}
