#pragma once
#include "control.hpp"
#include "../run-join/world-import/runtime_core.hpp"
#include <atomic>
#include <memory>

namespace native_join {
inline constexpr std::size_t BoardHeader=56, BoardTag=32, BoardChunk=1024;
inline constexpr auto BoardLimit=world_import::MaxCanonicalBytes;
inline constexpr std::size_t BoardPages=(BoardLimit+BoardChunk-1)/BoardChunk;

struct BoardPiece {
    std::uint32_t size{},index{};
    std::uint64_t rules{};
    join_flow::Bytes32 digest{};
    join_flow::Span bytes{};
};
inline bool BoardShape(const BoardPiece& p) {
    if(!p.size || p.size>BoardLimit || !p.rules || p.index>=(p.size+BoardChunk-1)/BoardChunk || p.digest==join_flow::Bytes32{})return false;
    return p.bytes.size()==(std::min)(BoardChunk,static_cast<std::size_t>(p.size)-p.index*BoardChunk);
}

// Lives only on the authenticated join worker. The completed target is immutable.
class BoardInbox {
    join_flow::Bytes32 digest_{};
    std::uint64_t rules_{};
    std::uint32_t size_{}, count_{};
    std::array<bool,BoardPages> seen_{};
    std::string text_;
    std::shared_ptr<const world_import::Target> target_;
public:
    void Clear() {
        digest_={};rules_=0;size_=count_=0;seen_.fill(false);text_.clear();target_.reset();
    }
    std::shared_ptr<const world_import::Target> Get(const Presence& peer,bool loading=false) const {
        if(!peer.boardKnown || !peer.canJoin || (peer.scene!=Scene::Hub&&!(loading&&peer.scene==Scene::Loading)) || peer.rules!=rules_ || peer.board!=digest_)return {};
        return target_;
    }
    bool Push(const BoardPiece& p,const Presence& peer,bool loading=false) {
        if(!BoardShape(p) || !peer.boardKnown || !peer.canJoin || (peer.scene!=Scene::Hub&&!(loading&&peer.scene==Scene::Loading)) || peer.rules!=p.rules || peer.board!=p.digest)return false;
        if(p.digest!=digest_ || p.rules!=rules_ || p.size!=size_) {
            Clear();digest_=p.digest;rules_=p.rules;size_=p.size;text_.resize(size_);
        }
        if(seen_[p.index])return true;
        std::memcpy(text_.data()+p.index*BoardChunk,p.bytes.data(),p.bytes.size());
        seen_[p.index]=true;++count_;
        if(count_!=(size_+BoardChunk-1)/BoardChunk)return true;
        auto target=std::make_shared<world_import::Target>();
        std::string expected;
        static constexpr char Hex[]="0123456789abcdef";
        expected.reserve(64);
        for(const auto byte:digest_){expected+=Hex[byte>>4];expected+=Hex[byte&15];}
        std::string actual;
        world_import::TargetError error{};
        if(world_runtime::LoadTarget(text_,expected,*target,actual,error)!=world_runtime::Load::Loaded) {
            Clear();return false;
        }
        target_=std::move(target);
        text_.clear();
        return true;
    }
};
}
