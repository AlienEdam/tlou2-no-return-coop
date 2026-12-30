#pragma once
// jdom::Static container layout audited against the pinned game's WidgetFile
// loader and Static::Relocate. All allocations below belong to this ASI.
// Only the native page's flat node-array descriptor is temporarily replaced;
// it is restored before WidgetFile::Unload frees the original document.
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace native_join::menu {
constexpr std::uint64_t Sid(const char* text) {
    std::uint64_t h=0xcbf29ce484222325ULL;
    while(*text) {h^=static_cast<unsigned char>(*text++);h*=0x100000001b3ULL;}
    return h;
}
inline constexpr auto JoinButton=Sid("buttonJoinRun");
inline constexpr auto JoinLabel=Sid("NATIVE_COOP_JOIN_RUN");
inline constexpr auto CopyButton=Sid("buttonCopyJoinCode"),CopyLabel=Sid("NATIVE_COOP_COPY_JOIN_CODE");
inline constexpr auto DirectButton=Sid("buttonDirectInternet"),DirectLabel=Sid("NATIVE_COOP_DIRECT_INTERNET");
inline constexpr auto NodesKey=0x3e7884bf4f412c6fULL;
inline constexpr auto LabelKey=0xc8e802f97568b027ULL;
inline constexpr auto OverrideKey=0xd91c3bef076f8580ULL;
inline constexpr auto HeightKey=0x1dcc2893ad321811ULL,OffsetYKey=0x4d1ad74b7c70262aULL;
struct Container {
    std::uint8_t kind{},pad[3]{};
    std::uint32_t count{};
    std::uint64_t* values{};
    std::uint8_t* types{};
    std::uint64_t* keys{};
};
static_assert(sizeof(Container)==32);
inline int Field(const Container* c,std::uint64_t key) {
    if(!c||c->kind!=6||c->count>1024||!c->keys||!c->values||!c->types) return -1;
    for(std::uint32_t i=0;i<c->count;++i) if(c->keys[i]==key) return static_cast<int>(i);
    return -1;
}
inline bool IsString(const Container* c,std::uint64_t key,const char* expected) {
    const int i=Field(c,key);return i>=0&&c->types[i]==4&&c->values[i]&&std::strcmp(reinterpret_cast<const char*>(c->values[i]),expected)==0;
}
struct OwnedObject {
    Container node{};
    std::vector<std::uint64_t> values,keys;
    std::vector<std::uint8_t> types;
    explicit OwnedObject(const Container& source):node(source),values(source.values,source.values+source.count),
        keys(source.keys,source.keys+source.count),types(source.types,source.types+source.count) {Bind();}
    void Bind() {node.values=values.data();node.keys=keys.data();node.types=types.data();node.count=static_cast<std::uint32_t>(values.size());}
    bool String(std::uint64_t key,const char* value) {
        const int i=Field(&node,key);if(i<0)return false;
        types[i]=4;values[i]=reinterpret_cast<std::uint64_t>(value);return true;
    }
    bool Set(std::uint64_t key,std::uint8_t type,std::uint64_t value) { // Only a field that exists with this type.
        const int i=Field(&node,key);if(i<0||types[i]!=type)return false;
        values[i]=value;return true;
    }
    bool Number(std::uint64_t key,float value) {return Set(key,2,std::bit_cast<std::uint32_t>(value));}
    void Add(std::uint64_t key,std::uint8_t type,std::uint64_t value) { // Also a field that the document leaves out.
        const int i=Field(&node,key);
        if(i>=0){types[i]=type;values[i]=value;return;}
        // The game searches an object marked as sorted by halves, so the new key goes where that search looks.
        std::size_t at=keys.size();
        if(node.pad[0]&1)for(at=0;at<keys.size()&&keys[at]<key;)++at;
        const auto here=static_cast<std::ptrdiff_t>(at);
        keys.insert(keys.begin()+here,key);types.insert(types.begin()+here,type);values.insert(values.begin()+here,value);Bind();
    }
    bool Only(std::uint64_t key) { // Keep one field, drop the others.
        const int i=Field(&node,key);if(i<0)return false;
        values={values[i]};keys={keys[i]};types={types[i]};Bind();return true;
    }
    bool Shift(std::uint64_t key,float amount) {
        const int i=Field(&node,key);if(i<0||types[i]!=2)return false;
        const auto value=std::bit_cast<float>(static_cast<std::uint32_t>(values[i]));
        values[i]=std::bit_cast<std::uint32_t>(value+amount);return true;
    }
};
class PagePatch {
    Container* array_{};Container before_{};
    std::unique_ptr<OwnedObject> button_,first_,overrides_;
    std::vector<std::unique_ptr<OwnedObject>> layout_;
    std::vector<std::uint64_t> entries_;
    std::vector<std::uint8_t> types_;
public:
    PagePatch()=default;
    PagePatch(const PagePatch&)=delete;
    PagePatch& operator=(const PagePatch&)=delete;
    ~PagePatch() {Restore();}
    bool Installed() const {return array_!=nullptr;}
    bool Install(Container* document,bool setupFlow=false) {
        if(array_||!document||document->kind!=5||document->count!=1||!document->values||!document->types||document->types[0]!=6) return false;
        auto* page=reinterpret_cast<Container*>(document->values[0]);
        const auto n=Field(page,NodesKey);
        if(n<0||page->types[n]!=5) return false;
        auto* nodes=reinterpret_cast<Container*>(page->values[n]);
        if(!nodes||nodes->kind!=5||nodes->count!=29||!nodes->values||!nodes->types) return false;
        std::uint32_t index=nodes->count;
        for(std::uint32_t i=0;i<nodes->count;++i) {
            if(nodes->types[i]!=6) return false;
            const auto* item=reinterpret_cast<Container*>(nodes->values[i]);
            if(IsString(item,Sid("name"),"buttonJoinRun")||IsString(item,Sid("name"),"buttonCopyJoinCode"))return false;
            if(IsString(item,Sid("name"),"buttonNewRun")) {if(index!=nodes->count)return false;index=i;}
        }
        if(index!=24) return false;
        const auto* source=reinterpret_cast<Container*>(nodes->values[index]);
        if(!IsString(source,Sid("class"),"Reference")||!IsString(source,Sid("guid"),"7a47231396d5484c8eb485abea428cba")||
            !IsString(source,Sid("source"),"menu/components/button-default_autobright_lock.widget"))return false;
        const auto* flowGroup=reinterpret_cast<const Container*>(nodes->values[11]);
        auto isFloat=[](const Container* c,std::uint64_t key,float value){const int i=Field(c,key);return i>=0&&c->types[i]==2&&static_cast<std::uint32_t>(c->values[i])==std::bit_cast<std::uint32_t>(value);};
        if(!IsString(flowGroup,Sid("name"),"otherFlow")||!isFloat(flowGroup,HeightKey,434.0f)||!isFloat(flowGroup,Sid("flowSpacing"),70.0f)||
            !isFloat(source,HeightKey,56.0f)||!isFloat(source,OffsetYKey,0.0f))return false;
        button_=std::make_unique<OwnedObject>(*source);
        if(!button_->String(Sid("name"),"buttonJoinRun")||
            !button_->String(Sid("guid"),"a487b26c673e4cb5ba1dce495f478981")||
            !button_->String(LabelKey,"NATIVE_COOP_JOIN_RUN")) return false;
        // Keep the game's button template, parent, layout and focus properties.
        // Remove only New Run's dynamic data-source override from the new copy.
        const int o=Field(&button_->node,OverrideKey);
        if(o<0||button_->types[o]!=6)return false;
        const auto* originalOverrides=reinterpret_cast<const Container*>(button_->values[o]);
        if(Field(originalOverrides,Sid("dataSource"))<0)return false;
        overrides_=std::make_unique<OwnedObject>(*originalOverrides);
        if(!overrides_->String(Sid("dataSource"),""))return false;
        button_->values[o]=reinterpret_cast<std::uint64_t>(&overrides_->node);
        // The native COPY slot is now used only by HOST in the setup flow.
        first_=std::make_unique<OwnedObject>(button_->node);
        if(!first_->String(Sid("name"),setupFlow?"buttonCopyJoinCode":"buttonDirectInternet")||
           !first_->String(Sid("guid"),setupFlow?"815ce1bfe5fb4271a9265f4ce287dd62":"6329a2c0ddf54e57b211e29263ef960b")||
           !first_->String(LabelKey,setupFlow?"NATIVE_COOP_COPY_JOIN_CODE":"NATIVE_COOP_DIRECT_INTERNET"))return false;
        constexpr float row=56.0f+70.0f;
        if(!first_->Shift(OffsetYKey,row)||!button_->Shift(OffsetYKey,2*row))return false;
        entries_.assign(nodes->values,nodes->values+nodes->count);
        types_.assign(nodes->types,nodes->types+nodes->count);
        // Reserve both rows before the native vertical group first lays out its children.
        bool parent=false;
        for(std::uint32_t i=0;i<nodes->count;++i) {
            const auto* item=reinterpret_cast<const Container*>(nodes->values[i]);
            const bool group=IsString(item,Sid("guid"),"c97e6db599e3b54e999539b30a61f82b");
            const bool following=i>index&&IsString(item,Sid("parent"),"c97e6db599e3b54e999539b30a61f82b");
            if(!group&&!following)continue;
            auto clone=std::make_unique<OwnedObject>(*item);
            if(!clone->Shift(group?HeightKey:OffsetYKey,2*row))return false;
            parent=parent||group;entries_[i]=reinterpret_cast<std::uint64_t>(&clone->node);layout_.push_back(std::move(clone));
        }
        if(!parent)return false;
        const auto append=[&](std::uint32_t n,OwnedObject& widget){
            entries_.insert(entries_.begin()+index+n,reinterpret_cast<std::uint64_t>(&widget.node));
            types_.insert(types_.begin()+index+n,6);
        };
        append(1,*first_);
        append(2,*button_);
        before_=*nodes;array_=nodes;
        nodes->values=entries_.data();nodes->types=types_.data();nodes->count=static_cast<std::uint32_t>(entries_.size());
        return true;
    }
    void Restore() {if(array_) {*array_=before_;array_=nullptr;}}
};
}
