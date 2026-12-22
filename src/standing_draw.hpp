// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "human_clip_retarget.hpp"
#include "role_asset.hpp"
#include "lib/join-run/native_read_bytes.hpp"
#include <span>

namespace standalone::standing_draw {
namespace hc=human_clip;
using Id=std::uint64_t;
using Asset=paired_down::RoleAsset;
using Words=std::span<const std::uint32_t>;
struct Memory {
    bool operator()(Id at,auto& value)const{return Bytes(at,&value,sizeof value);}
    bool Bytes(Id at,void* out,size_t n)const{return native_join::native::ReadBytes(at,out,n);}
    Id ImageBase()const{return hc::retargetImage.load();}
    hc::StockTables tables{};
};

// Use the existing pinned stock lookup and its complete ordered skeleton,
// segment mask, scale and joint map checks. A known bank or equal length is
// insufficient. No asset request or retarget table is retained between frames.
template<class Read,class Tables>
hc::Decision Map(Id body,const auto& c,unsigned& source,unsigned& target,Id image,Read read,Tables tables){
    Id fg{},skel{},hierarchy{},bound{},control{},data{};
    unsigned joints{},registered{};
    if(!image)return hc::Decision::Unproven;
    if(!read(body+0x1b8,control)||control!=c.controller||!read(body+0x1c0,fg)||!fg||
       !read(fg+0x28,skel)||!skel||skel!=c.skeleton||!read(skel+0x50,hierarchy)||!hierarchy||
       !read(fg+0xd8,bound)||bound!=hierarchy||!read(hierarchy+4,registered)||registered!=c.bodyHierarchy||
       !read(skel+0x34,target)||!target||!read(skel+0x48,joints)||!joints||joints>512)
        return hc::Decision::Layout;
    if(!read(c.art+0x50,source)||!source)return hc::Decision::WrongSource;
    if(!read(c.art+0x38,data)||data!=c.data||!hc::ClipFits(c.art,c.clipHierarchy,0.f,read))
        return hc::Decision::Data;
    if(c.bodyHierarchy==c.clipHierarchy)return hc::Decision::Same;
    return hc::CheckPair({source,c.clipHierarchy,{target,c.bodyHierarchy,joints}},skel,image,read,tables.row,tables.skeleton);
}

// Only an operand from the current program can supply an asset address.
// An alias is a comparison key, never authority to accept a different asset.
template<class Read>
bool Operand(const Asset& fit,Id body,Id rig,Id resource,Id art,Read read){
    Id control{},instance{},model{},hierarchy{},mirror{},name{},data{};
    unsigned authored{},receiver{};
    if(!fit||!body||!rig||resource!=fit.skeleton||art!=fit.art||
       !read(body+0x1b8,control)||control!=fit.controller||!read(body+0x1c0,instance)||instance!=rig||
       !read(instance+0x28,model)||model!=resource||!read(model+0x50,hierarchy)||!hierarchy||
       !read(instance+0xd8,mirror)||mirror!=hierarchy||!read(hierarchy+4,receiver)||receiver!=fit.bodyHierarchy||
       !read(art+0x18,name)||name!=fit.name||!read(art+0x38,data)||data!=fit.data||
       !read(data+4,authored)||authored!=fit.clipHierarchy)return false;
    if(fit.mapping==Asset::Mapping::Same)return true;
    unsigned source{},target{};
    return Map(body,fit,source,target,read.ImageBase(),read,read.tables)==hc::Decision::Mapped&&
           source==fit.source&&target==fit.target;
}

// A single program may sample the same operand several times.
struct Match {
    bool checked{},valid{};
    template<class Read>
    bool Test(const Asset& fit,Id body,Id rig,Id resource,Id art,Read read){
        if(art!=fit.art)return false;
        if(!checked){
            checked=true;
            valid=Operand(fit,body,rig,resource,art,read);
        }
        return valid;
    }
};

inline Id Fingerprint(Words words){
    Id hash=14695981039346656037ULL;
    for(auto word:words)hash=(hash^word)*1099511628211ULL;
    return hash;
}

// Completion can lag the builder. Verify the same command bytes and check
// the live operand again before publishing a positive draw.
template<class Read>
bool Current(Words words,const Asset& fit,Id body,Id rig,Read read){
    for(size_t at=2;at<words.size();){
        const auto* c=words.data()+at;
        const unsigned n=c[0]>>16;
        if(!n||n>words.size()-at)return false;
        if(c[0]==0x60007u){
            const auto art=Id{c[2]}|(Id{c[3]}<<32);
            if(art==fit.art)return Operand(fit,body,rig,fit.skeleton,art,read);
        }
        at+=n;
    }
    return false;
}
}
