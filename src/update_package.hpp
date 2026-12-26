// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#pragma comment(lib,"bcrypt.lib")

// What a published update says about itself, and how it replaces this plugin.
// Nothing here uses the network or the game.
namespace standalone::update {
using Hash=std::array<std::uint8_t,32>;
using Key=std::array<std::uint8_t,64>;
using Signature=std::array<std::uint8_t,64>;
inline constexpr std::uint64_t MaxPlugin=256ull<<20;
inline constexpr std::size_t MaxNotice=1024;

inline bool Unset(const Key& key){return std::all_of(key.begin(),key.end(),[](auto b){return b==0;});}
class Sha256 {
    BCRYPT_ALG_HANDLE algorithm_{};
    BCRYPT_HASH_HANDLE hash_{};
    bool ok_{};
public:
    Sha256(){
        ok_=BCryptOpenAlgorithmProvider(&algorithm_,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0&&
            BCryptCreateHash(algorithm_,&hash_,nullptr,0,nullptr,0,0)>=0;
    }
    Sha256(const Sha256&)=delete;
    Sha256& operator=(const Sha256&)=delete;
    ~Sha256(){if(hash_)BCryptDestroyHash(hash_);if(algorithm_)BCryptCloseAlgorithmProvider(algorithm_,0);}
    void Add(const void* data,std::size_t size){
        ok_=ok_&&BCryptHashData(hash_,static_cast<PUCHAR>(const_cast<void*>(data)),static_cast<ULONG>(size),0)>=0;
    }
    bool Finish(Hash& out){
        ok_=ok_&&BCryptFinishHash(hash_,out.data(),static_cast<ULONG>(out.size()),0)>=0;
        return std::exchange(ok_,false);
    }
};
inline bool Signed(std::string_view text,const Signature& signature,const Key& key){
    if(Unset(key))return false;
    Sha256 sha;Hash digest{};
    sha.Add(text.data(),text.size());
    if(!sha.Finish(digest))return false;
    std::array<std::uint8_t,sizeof(BCRYPT_ECCKEY_BLOB)+64> blob{};
    const BCRYPT_ECCKEY_BLOB header{BCRYPT_ECDSA_PUBLIC_P256_MAGIC,32};
    std::memcpy(blob.data(),&header,sizeof(header));
    std::memcpy(blob.data()+sizeof(header),key.data(),key.size());
    BCRYPT_ALG_HANDLE algorithm{};BCRYPT_KEY_HANDLE handle{};
    const bool ok=BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_ECDSA_P256_ALGORITHM,nullptr,0)>=0&&
        BCryptImportKeyPair(algorithm,nullptr,BCRYPT_ECCPUBLIC_BLOB,&handle,blob.data(),static_cast<ULONG>(blob.size()),0)>=0&&
        BCryptVerifySignature(handle,nullptr,digest.data(),static_cast<ULONG>(digest.size()),
            const_cast<PUCHAR>(signature.data()),static_cast<ULONG>(signature.size()),0)==0;
    if(handle)BCryptDestroyKey(handle);
    if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);
    return ok;
}
template<std::size_t N> bool Unhex(std::string_view text,std::array<std::uint8_t,N>& out){
    if(text.size()!=N*2)return false;
    for(std::size_t i=0;i<N;++i){
        const auto* at=text.data()+i*2;
        if(std::from_chars(at,at+2,out[i],16).ptr!=at+2)return false;
    }
    return true;
}
template<class T> bool Number(std::string_view text,T& out){
    const auto* end=text.data()+text.size();
    const auto read=std::from_chars(text.data(),end,out);
    return !text.empty()&&text[0]!='0'&&read.ec==std::errc{}&&read.ptr==end;
}
// "standalone-r824" and "r824" are both release 824.
constexpr unsigned Revision(std::string_view build){
    unsigned n{};
    for(char c:build.substr(build.find_last_of('r')+1)){if(c<'0'||c>'9')break;n=n*10+unsigned(c-'0');}
    return n;
}
struct Release {
    unsigned revision{};
    std::string name; // shown to the player, such as v0.9.1
    std::uint64_t size{};
    Hash hash{};
};
// update.txt has six fixed lines. The last one signs every byte before it.
inline std::optional<Release> Read(std::string text,const Key& key){
    std::erase(text,'\r');
    if(text.size()>MaxNotice)return {};
    const auto mark=text.find("signature=");
    if(mark==std::string::npos||!mark||text[mark-1]!='\n')return {};
    const std::string_view body(text.data(),mark);
    std::string_view last(text.data()+mark+10,text.size()-mark-10);
    if(last.ends_with('\n'))last.remove_suffix(1);
    Signature signature{};
    if(!Unhex(last,signature)||!Signed(body,signature,key))return {};
    auto rest=body;
    const auto line=[&](std::string_view label)->std::optional<std::string_view>{
        const auto end=rest.find('\n');
        if(end==rest.npos||!rest.starts_with(label))return {};
        const auto value=rest.substr(label.size(),end-label.size());
        rest.remove_prefix(end+1);
        return value;
    };
    const auto title=line("no-return-coop-update 1");
    const auto revision=line("version=r");
    const auto name=line("name=");
    const auto size=line("size=");
    const auto hash=line("sha256=");
    if(!title||!title->empty()||!revision||!name||!size||!hash||!rest.empty())return {};
    Release out;
    if(!Number(*revision,out.revision)||!Number(*size,out.size)||out.size>MaxPlugin||!Unhex(*hash,out.hash))return {};
    const auto shown=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'||c==' ';};
    if(name->empty()||name->size()>24||!std::all_of(name->begin(),name->end(),shown))return {};
    out.name=*name;
    return out;
}
// Receives the new plugin into its own file. It counts as complete only when
// both the size and the signed hash are right; otherwise the file is removed.
class Download {
    HANDLE file_=INVALID_HANDLE_VALUE;
    std::filesystem::path path_;
    Sha256 sha_;
    const Release& release_;
    std::uint64_t written_{};
    bool complete_{};
    void Close(){if(file_!=INVALID_HANDLE_VALUE)CloseHandle(std::exchange(file_,INVALID_HANDLE_VALUE));}
public:
    Download(std::filesystem::path path,const Release& release):path_(std::move(path)),release_(release){
        file_=CreateFileW(path_.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    }
    Download(const Download&)=delete;
    Download& operator=(const Download&)=delete;
    ~Download(){const bool opened=Open();Close();if(opened&&!complete_)DeleteFileW(path_.c_str());}
    bool Open()const{return file_!=INVALID_HANDLE_VALUE;}
    bool Add(std::span<const char> bytes){
        DWORD done{};
        if(!Open()||bytes.size()>release_.size-written_||
           !WriteFile(file_,bytes.data(),static_cast<DWORD>(bytes.size()),&done,nullptr)||done!=bytes.size())return false;
        sha_.Add(bytes.data(),bytes.size());written_+=done;
        return true;
    }
    unsigned Percent()const{return static_cast<unsigned>(written_*100/release_.size);}
    bool Finish(){
        Hash hash{};
        if(!Open()||written_!=release_.size||!sha_.Finish(hash)||hash!=release_.hash||!FlushFileBuffers(file_))return false;
        complete_=true;
        Close();
        return true;
    }
};
// Windows lets a loaded plugin be renamed but not overwritten. If the new file
// cannot take its place, the old one goes straight back.
inline bool Swap(const std::filesystem::path& plugin,const std::filesystem::path& fresh,const std::filesystem::path& previous){
    if(!DeleteFileW(previous.c_str())&&GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
    if(!MoveFileExW(plugin.c_str(),previous.c_str(),MOVEFILE_WRITE_THROUGH))return false;
    if(MoveFileExW(fresh.c_str(),plugin.c_str(),MOVEFILE_WRITE_THROUGH))return true;
    MoveFileExW(previous.c_str(),plugin.c_str(),MOVEFILE_WRITE_THROUGH);
    return false;
}
}
