#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace encounter_join {
// A v4/v5 notice identifies an occurrence on both boots. Retransmissions
// have new page serials, but they describe the same death.
struct GuestNoticeKey {
    std::uint64_t hostBoot{},guestBoot{},spawner{},hostId{},guestId{},shot{};
    std::uint32_t run{},encounter{};
    std::uint16_t occurrence{};
    bool operator==(const GuestNoticeKey&)const=default;
};
struct GuestNoticeVisual {
    std::optional<bool> reserved,queued;
    std::optional<bool> Pending()const{
        if(reserved.value_or(false)||queued.value_or(false))return true;
        if(reserved&&queued)return false;
        return {};
    }
};
struct PlayerLethal {
    std::uint64_t serial{},received{};
    std::uint32_t generation{};
    bool bullet{},finisher{},relocated{},pairedBullet{};
    bool Matches(std::uint64_t shot,std::uint32_t actorGeneration,std::uint64_t noticeAt,std::uint64_t now)const{
        constexpr std::uint64_t lifeMs=3000; // authenticated combat request lifetime
        if(pairedBullet&&(!bullet||shot!=serial))return false;
        return serial&&received&&noticeAt&&generation&&generation==actorGeneration&&
            now>=noticeAt&&now>=received&&
            (relocated?(shot&&shot==serial&&bullet):(now-noticeAt<lifeMs&&now-received<lifeMs))&&
            (!shot||(bullet&&shot==serial));
    }
};
enum class GuestDeathAuthority { BoundNotice, PlayerLethal };
struct GuestNoticeDecision {
    const char* reason{};
    bool authority{},bound{};
    std::uint64_t registeredHost{},boundGuest{};
    std::uint32_t bookGeneration{},registeredGeneration{},observedGeneration{};
    GuestNoticeVisual visual;
    bool peerAlreadyDead{};
    PlayerLethal cause{};
};
class GuestDeathNotices {
    struct Record {
        GuestNoticeKey key{};
        GuestNoticeDecision first{},last{};
        std::uint64_t arrival{},updated{},credited{},receipts{};
    };
    static constexpr unsigned Capacity=128;
    std::vector<Record> rows_;
    unsigned next_{};
public:
    void Reserve(){rows_.reserve(Capacity);}
    void RecordDecision(GuestNoticeKey key,GuestNoticeDecision decision,std::uint64_t now,bool receipt,bool advanced){
        auto found=std::find_if(rows_.begin(),rows_.end(),[&](const auto& row){return row.key==key;});
        if(found==rows_.end()){
            if(rows_.size()<Capacity){rows_.emplace_back();found=rows_.end()-1;}
            else{found=rows_.begin()+next_;next_=(next_+1)%Capacity;}
            *found={key,decision,decision,now};
        }
        found->last=decision;found->updated=now;
        if(receipt)++found->receipts;
        if(advanced&&!found->credited)found->credited=now;
    }
    std::string Json()const{
        const auto num=[](auto value){return std::to_string(value);};
        const auto yes=[](bool value){return value?"true":"false";};
        const auto gen=[&](auto value){return value?num(value):std::string("null");};
        const auto flag=[&](std::optional<bool> value){return value?yes(*value):"null";};
        const auto fields=[&](const GuestNoticeDecision& d){
            return std::string("{\"reason\":\"")+d.reason+"\",\"authority\":"+yes(d.authority)+",\"bound\":"+yes(d.bound)+
                ",\"registeredHostId\":"+num(d.registeredHost)+",\"boundGuestId\":"+num(d.boundGuest)+
                ",\"rosterGeneration\":"+num(d.bookGeneration)+",\"registeredGeneration\":"+gen(d.registeredGeneration)+
                ",\"observedGeneration\":"+gen(d.observedGeneration)+",\"peerAlreadyDead\":"+yes(d.peerAlreadyDead)+
                ",\"playerLethalSerial\":"+gen(d.cause.serial)+",\"playerLethalReceivedTick\":"+gen(d.cause.received)+
                ",\"playerLethalKind\":"+(d.cause.serial?(d.cause.pairedBullet?"\"paired measured bullet\"":d.cause.relocated?"\"relocated measured bullet\"":d.cause.finisher?"\"finisher\"":d.cause.bullet?"\"bullet\"":"\"wound\""):"null")+
                ",\"pendingLethalVisual\":"+flag(d.visual.Pending())+",\"queuedSignedFinisher\":"+flag(d.visual.queued)+
                ",\"boundLethalReservation\":"+flag(d.visual.reserved)+"}";
        };
        std::string out="[";
        for(std::size_t i=0;i<rows_.size();++i){
            const auto& row=rows_[(next_+i)%rows_.size()];const auto& k=row.key;
            if(i)out+=',';
            out+="{\"hostBoot\":"+num(k.hostBoot)+",\"guestBoot\":"+num(k.guestBoot)+",\"run\":"+num(k.run)+
                ",\"encounter\":"+num(k.encounter)+",\"spawner\":"+num(k.spawner)+",\"occurrence\":"+num(k.occurrence)+
                ",\"hostId\":"+num(k.hostId)+",\"guestId\":"+num(k.guestId)+",\"bulletSerial\":"+num(k.shot)+
                ",\"firstTick\":"+num(row.arrival)+",\"lastTick\":"+num(row.updated)+",\"received\":"+num(row.receipts)+
                ",\"advancedRoster\":"+yes(row.credited!=0)+",\"creditedAt\":"+gen(row.credited)+
                ",\"first\":"+fields(row.first)+",\"last\":"+fields(row.last)+"}";
        }
        return out+"]";
    }
};
}
