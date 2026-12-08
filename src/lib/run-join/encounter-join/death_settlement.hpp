#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace encounter_join {
enum class DeathGate : unsigned {
    Unbound, QueuedFinisher, NativePhysical, NativePartner, SignedReservation, SignedPlayback,
    ControllerChanged, RearmBlocked, Deadline, ObservationUnavailable, HealthBindingChanged,
    ContactPending, CancelRefused, BeforeBlow, StockNotIssued, ReservedWithoutBlow, SeatUnavailable,
    TargetUnavailable, LifeUnavailable, StaleLink, TargetGenerationChanged, UnstableActions,
    MovedRoleBinding, MovedContactBinding, ContactBindingChanged, ContactClaimed, Count
};

// One receipt per occurrence, retained across encounter resets. Samples are counted on
// the receiving PC. The scorer takes the visible result from the two render journals.
class DeathSettlements {
    using Id=std::uint64_t;
    struct Row {
        Id ticket{},hostBoot{},guestBoot{},spawner{},hostId{},guestId{},notice{},issued{},dead{},last{};
        unsigned run{},encounter{},occurrence{},generation{};
        std::array<unsigned,static_cast<unsigned>(DeathGate::Count)> gates{};
        DeathGate lastGate{};
    };
    std::array<Row,128> rows_{};
    Id total_{};
    Row* Find(Id ticket){
        if(!ticket)return nullptr;
        auto& row=rows_[(ticket-1)%rows_.size()];
        return row.ticket==ticket?&row:nullptr;
    }
public:
    Id Begin(Id hb,Id gb,unsigned run,unsigned encounter,Id spawner,unsigned occurrence,
             Id hostId,Id guestId,Id at){
        const auto ticket=++total_;
        rows_[(ticket-1)%rows_.size()]={ticket,hb,gb,spawner,hostId,guestId,at,0,0,0,run,encounter,occurrence};
        return ticket;
    }
    void Sample(Id ticket,DeathGate gate,Id now,unsigned generation=0){
        if(auto* row=Find(ticket)){
            ++row->gates[static_cast<unsigned>(gate)];row->last=now;row->lastGate=gate;
            if(generation)row->generation=generation;
        }
    }
    void Issued(Id ticket,Id now){if(auto* r=Find(ticket);r&&!r->issued)r->issued=now;}
    void Dead(Id ticket,Id now){if(auto* r=Find(ticket);r&&!r->dead)r->dead=now;}
    std::string Json()const{
        static constexpr std::array names{"unbound notice","queued finisher","physical native role","partner native role",
            "signed reservation","signed playback","controller changed in hold","rearm blocked","deadline reached",
            "observation unavailable","health binding changed","contact pending","cancel refused","before stock blow",
            "stock blow not issued","reserved without stock blow","seat handle unavailable","actor or health target unavailable",
            "stock life unavailable","room not current","target generation changed","action allocation or binding unstable",
            "same actor moved with role health component","same actor moved with contact health component",
            "contact identity or component differs","contact already issued"};
        static_assert(names.size()==static_cast<unsigned>(DeathGate::Count));
        std::string out="{\"total\":"+std::to_string(total_)+",\"rows\":[";
        const auto first=total_>rows_.size()?total_-rows_.size():0;
        for(auto i=first;i<total_;++i){
            const auto& r=rows_[i%rows_.size()];
            if(i!=first)out+=',';
            out+="{\"hostBoot\":"+std::to_string(r.hostBoot)+",\"guestBoot\":"+std::to_string(r.guestBoot)+
                ",\"run\":"+std::to_string(r.run)+",\"encounter\":"+std::to_string(r.encounter)+
                ",\"spawner\":"+std::to_string(r.spawner)+",\"occurrence\":"+std::to_string(r.occurrence)+
                ",\"hostId\":"+std::to_string(r.hostId)+",\"guestId\":"+std::to_string(r.guestId)+
                ",\"noticeTick\":"+std::to_string(r.notice)+",\"issuedTick\":"+std::to_string(r.issued)+
                ",\"deadTick\":"+std::to_string(r.dead)+",\"generation\":"+std::to_string(r.generation)+
                ",\"lastGateTick\":"+std::to_string(r.last)+",\"lastGate\":"+
                (r.last?"\""+std::string(names[static_cast<unsigned>(r.lastGate)])+"\"":"null")+",\"samples\":{";
            bool comma=false;
            for(unsigned j=0;j<names.size();++j)if(r.gates[j]){
                if(comma)out+=',';
                out+='\"';out+=names[j];out+="\":"+std::to_string(r.gates[j]);comma=true;
            }
            out+="}}";
        }
        return out+"]}";
    }
};

// A death can arrive before the guest has a local occurrence to attach to it.
// Keep transport observations keyed only by the identifiers actually on the host page.
class HostDeathPages {
    using Id=std::uint64_t;
public:
    enum class Stage {Built, Received, Admitted};
private:
    struct Key {
        Id hostBoot{},guestBoot{},spawner{},hostId{};unsigned run{},encounter{},occurrence{};
        bool operator==(const Key&)const=default;
    };
    struct Row {
        Key key{};Id first{},last{},guestId{};unsigned firstSerial{},lastSerial{},built{},received{},admitted{},missingLocal{};
    };
    std::array<Row,128> rows_{};
    Id total_{};
public:
    template<class Page,class Entry> void Note(const Page& p,const Entry& e,Stage stage,Id now,Id local=0){
        const Key key{p.sender,p.receiver,e.spawner,e.id,p.seq,p.epoch,e.occurrence};
        if(!key.hostBoot||!key.guestBoot||!key.spawner||!key.hostId||!now)return;
        Row* row{};
        const Id first=total_>rows_.size()?total_-rows_.size():0;
        for(Id i=total_;i>first;--i){
            auto& candidate=rows_[(i-1)%rows_.size()];
            if(candidate.key==key){row=&candidate;break;}
        }
        if(!row){row=&rows_[total_++%rows_.size()];*row={key,now,now,0,p.serial};}
        row->last=now;row->lastSerial=p.serial;
        if(stage==Stage::Built)++row->built;
        if(stage==Stage::Received)++row->received;
        if(stage==Stage::Admitted){++row->admitted;if(!local)++row->missingLocal;}
        if(local)row->guestId=local;
    }
    std::string Json()const{
        std::string out="{\"total\":"+std::to_string(total_)+",\"rows\":[";
        const Id first=total_>rows_.size()?total_-rows_.size():0;
        for(Id i=first;i<total_;++i){
            const auto& row=rows_[i%rows_.size()];const auto& k=row.key;
            if(i!=first)out+=',';
            out+="{\"hostBoot\":"+std::to_string(k.hostBoot)+",\"guestBoot\":"+std::to_string(k.guestBoot)+
                ",\"run\":"+std::to_string(k.run)+",\"encounter\":"+std::to_string(k.encounter)+
                ",\"spawner\":"+std::to_string(k.spawner)+",\"occurrence\":"+std::to_string(k.occurrence)+
                ",\"hostId\":"+std::to_string(k.hostId)+",\"guestId\":"+std::to_string(row.guestId)+
                ",\"firstTick\":"+std::to_string(row.first)+",\"lastTick\":"+std::to_string(row.last)+
                ",\"firstSerial\":"+std::to_string(row.firstSerial)+",\"lastSerial\":"+std::to_string(row.lastSerial)+
                ",\"built\":"+std::to_string(row.built)+",\"received\":"+std::to_string(row.received)+
                ",\"admitted\":"+std::to_string(row.admitted)+",\"missingLocal\":"+std::to_string(row.missingLocal)+"}";
        }
        return out+"]}";
    }
};
}
