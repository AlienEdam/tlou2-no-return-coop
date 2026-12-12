#pragma once
#include "partner_layer_packages.hpp"
#include "tw_face_stream_cache.hpp"
#include <charconv>

namespace standalone::body_stream {
namespace pkg=partner_packages;
namespace archive=tw_face_stream::detail;
using Id=std::uint64_t;
struct Parent { Id id{}; pkg::Package bank{}; };
inline Id Extend(Id id,std::string_view suffix){
    for(unsigned char c:suffix)id=(id^c)*0x100000001b3ull;
    return id;
}
// FNV-1a is reversible for a known suffix. Require the author namespace,
// the parent's exact melee bank, and its concrete first chunk in the catalog.
inline Parent Identify(Id chunk,unsigned source){
    constexpr Id inverse=0xce965057aff6957bull;
    static_assert(inverse*0x100000001b3ull==1);
    Parent result{};
    for(unsigned n=1;n<=99;++n){
        char digits[3]{};
        const auto end=std::to_chars(digits,digits+3,n).ptr;
        Id candidate=chunk;
        for(auto p=end;p!=digits;)candidate=(candidate*inverse)^*--p;
        for(char c:std::string_view("-knuhc-"))candidate=(candidate*inverse)^c;
        const auto bank=pkg::ExactPackage(candidate,source);
        if(!bank.name||!std::string_view(bank.name).starts_with("anim-melee-")||!pkg::Allowed(bank.name))continue;
        const auto first=pkg::ExactPackage(Extend(candidate,"-chunk-0"),source);
        if(first.name!=bank.name)continue;
        if(result.id)return {};
        result={candidate,bank};
    }
    return result;
}
inline Parent CachedParent(Id clip,unsigned source){
    struct Cached {Id clip{};unsigned source{};Parent parent{};};
    thread_local std::array<Cached,32> cache{};
    auto& row=cache[(clip^(clip>>32)^source)%cache.size()];
    if(row.clip!=clip||row.source!=source)row={clip,source,Identify(clip,source)};
    return row.parent;
}
struct Request {
    Id parent{};unsigned source{},hierarchy{};
    std::array<char,160> name{};
    const char* bank{};
};
struct Slot {
    Request request{};
    const archive::Image* image{};
    bool taken{};
    const char* result{"queued"};
    Id requestedAt{},finishedAt{};
};
inline std::array<Slot,48> slots{};
inline std::mutex mutex;
inline std::atomic<Id> hits{},requests{},failed{},ready{};
inline size_t usedBytes{}; // Only the archive worker allocates images.
inline bool Same(const Request& a,const Request& b){
    return a.parent==b.parent&&a.source==b.source&&a.hierarchy==b.hierarchy;
}
inline std::uintptr_t Lookup(const Request& request,Id chunk){
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock)return 0;
    for(auto& slot:slots){
        if(!slot.request.parent){slot.request=request;slot.requestedAt=GetTickCount64();++requests;break;}
        if(!Same(slot.request,request))continue;
        if(slot.image){
            if(const auto* clip=archive::Find(slot.image->clips,chunk)){
                ++hits;return reinterpret_cast<std::uintptr_t>(slot.image->data.get()+clip->descriptor);
            }
        }
        break;
    }
    return 0;
}
inline std::unique_ptr<archive::Image> Load(const std::filesystem::path& root,const Request& r,const char** result=nullptr){
    const auto stage=[&](const char* label){if(result)*result=label;};
    stage("member name hash");
    const auto path=std::string("animstream97/")+r.bank+"."+r.name.data()+".stm";
    std::array<unsigned char,16> hash{};
    BCRYPT_ALG_HANDLE algorithm{};
    if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_MD5_ALGORITHM,nullptr,0)<0)return {};
    const auto status=BCryptHash(algorithm,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(path.data())),
                                 static_cast<ULONG>(path.size()),hash.data(),static_cast<ULONG>(hash.size()));
    BCryptCloseAlgorithmProvider(algorithm,0);
    if(status<0)return {};
    archive::Archive file;
    tw_face_stream::Member member{};
    stage("archive open");
    if(!file.Open(root/L"build/pc/main/sp-common.psarc"))return {};
    stage("member lookup");
    if(!file.FindMember(hash,member))return {};
    stage("member budget");
    if(!member.size||member.size>archive::MaxMember-usedBytes)return {};
    stage("allocate member");
    auto image=std::make_unique<archive::Image>();
    image->data.reset(static_cast<unsigned char*>(VirtualAlloc(nullptr,member.size,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE)));
    if(!image->data)return {};
    archive::Bytes bytes(image->data.get(),member.size);
    stage("member read");
    if(!file.ReadMember(member,bytes))return {};
    const tw_face_stream::Bank bank{{},{},r.source,r.hierarchy,0,0,{}};
    size_t at=0;
    while(at<bytes.size()){
        stage("stream header");
        if(image->clips.size()>=100||!archive::Fits(bytes.size(),at,16)||
           std::memcmp(bytes.data()+at+4,"ANIMMAGICSTR",12))return {};
        at+=16;
        size_t extent{};tw_face_stream::ClipEntry clip{};
        const auto accepts=[&](Id sid,unsigned frames){
            if(!frames||frames>32)return false;
            for(unsigned i=0;i<=99;++i){
                char digits[3];const auto end=std::to_chars(digits,digits+3,i).ptr;
                if(Extend(Extend(r.parent,"-chunk-"),{digits,static_cast<size_t>(end-digits)})==sid)return true;
            }
            return false;
        };
        stage("descriptor format");
        if(bytes.size()-at<0xb0+0x80||archive::Read<unsigned>(bytes.data()+at+0xb0+0x50)!=0x41430102u)return {};
        stage("numbered package validation");
        if(!archive::PrepareNumberedPackage(bytes.subspan(at),at,bank,clip,extent,accepts))return {};
        image->clips.push_back(clip);at+=extent;
    }
    std::sort(image->clips.begin(),image->clips.end(),[](auto a,auto b){return a.sid<b.sid;});
    stage("unique nonempty clip set");
    if(image->clips.empty()||std::adjacent_find(image->clips.begin(),image->clips.end(),
           [](auto a,auto b){return a.sid==b.sid;})!=image->clips.end())return {};
    DWORD old{};
    stage("protect member");
    if(!VirtualProtect(bytes.data(),bytes.size(),PAGE_READONLY,&old))return {};
    stage("ready");
    usedBytes+=bytes.size();
    return image;
}
inline void Service(const std::filesystem::path& root){
    Request r{};Slot* pending{};
    {
        std::lock_guard guard(mutex);
        for(auto& slot:slots){
            if(!slot.request.parent)break;
            if(!slot.taken){slot.taken=true;r=slot.request;pending=&slot;break;}
        }
    }
    if(!pending)return;
    std::unique_ptr<archive::Image> image;
    const char* result="worker exception";
    try {image=Load(root,r,&result);} catch(...){result="worker exception";}
    std::lock_guard guard(mutex);
    pending->result=result;pending->finishedAt=GetTickCount64();
    if(image){pending->image=image.release();++ready;}else ++failed;
}
} // namespace standalone::body_stream
