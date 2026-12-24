#pragma once
#include "runner_swing_names.hpp"
#include "perception_native.hpp"
#include "lib/enemy/types.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

namespace standalone::runner_approach {
using Id = std::uint64_t;
inline std::atomic<bool> enabled{};

struct Subject {
    Id hostBoot{}, guestBoot{}, hostId{}, guestId{};
    std::uint32_t run{}, encounter{}, book{};
    std::uint16_t occurrence{};
    bool host{};Id spawner{};
    bool operator==(const Subject&) const = default;
};

inline std::optional<Subject> Identify(const nr_enemy::Link& link, const nr_enemy::View& v, Id at) {
    if (!link.Fresh(at) || !v.key || v.key.run != link.run || v.key.encounter != link.encounter ||
        !infected_archetype::Runner(v.key.spawner) || !v.paired || !v.alive || !v.peerAlive || v.killed || v.peerKilled || v.friendly || !v.peerId)
        return {};
    return Subject{link.hostBoot, link.joinBoot, link.host ? v.key.id : v.peerId, link.host ? v.peerId : v.key.id,
                   v.key.run, v.key.encounter, v.key.book, v.key.occurrence, link.host,v.key.spawner};
}

struct Row {
    Subject subject{};
    Id begin{}, end{}, move{};
    long p1mm{}, p2mm{};
    int target{}, seen{};
    bool modPreference{}, distanceOnly{}, accepted{},hostPreference{};
};
// Store only numbers on game threads. The status worker groups scopes and formats its own copy.
template<std::size_t N> struct Ring {
    std::array<Row,N> data{};
    Id count{};
    void Put(const Row& row) { data[count++ % N] = row; }
    void Copy(std::vector<Row>& out) const {
        const Id first = count > N ? count - N : 0;
        for (auto i = first; i < count; ++i) out.push_back(data[i % N]);
    }
};

class Journal {
    std::mutex mutex_;
    Ring<384> samples_;
    Ring<128> attempts_;
    std::atomic<Id> missedSamples_{}, missedAttempts_{};
public:
    bool Sample(const Subject& subject, Id begin, Id end, float p1, float p2, int target, int seen, Id move,
                bool preference, bool distanceOnly,bool hostPreference=false) {
        if (!subject.host || !begin || end < begin || !std::isfinite(p1) || !std::isfinite(p2) ||
            p1 < 0 || p2 < 0 || p1 > 1000000.f || p2 > 1000000.f || target < -1 || target > 3 || seen < -1 || seen > 3)
            return false;
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock) { ++missedSamples_; return false; }
        samples_.Put({subject, begin, end, move, std::lround(p1*1000.), std::lround(p2*1000.), target, seen, preference, distanceOnly,false,hostPreference});
        return true;
    }
    void PhysicalRequest(const Subject& subject, Id begin, Id end, Id move, bool accepted) {
        if (!begin || end < begin || !runner_swing::RunnerStrikeFor(move)) return;
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock) { ++missedAttempts_; return; }
        Row row{}; row.subject=subject; row.begin=begin; row.end=end; row.move=move; row.accepted=accepted;
        attempts_.Put(row);
    }
    std::string Json(bool includeHostPreference=false) {
        std::vector<Row> samples, attempts;
        samples.reserve(samples_.data.size()); attempts.reserve(attempts_.data.size());
        Id sampleCount{}, attemptCount{}, sampleLoss{}, attemptLoss{};
        {
            std::lock_guard lock(mutex_);
            samples_.Copy(samples); attempts_.Copy(attempts);
            sampleCount=samples_.count; attemptCount=attempts_.count;
            sampleLoss=missedSamples_.load(); attemptLoss=missedAttempts_.load();
        }
        std::vector<Subject> subjects;
        std::ostringstream out;
        const auto prefix = [&](const Row& r) {
            auto it=std::find(subjects.begin(),subjects.end(),r.subject);
            const auto index=it-subjects.begin();
            if (it==subjects.end()) subjects.push_back(r.subject);
            out << '[' << index << ',' << r.begin << ',' << r.end;
        };
        out << "{\"schema\":1,\"sampleCount\":" << sampleCount << ",\"attemptCount\":" << attemptCount
            << ",\"missedSamples\":" << sampleLoss << ",\"missedAttempts\":" << attemptLoss << ",\"samples\":[";
        for (std::size_t i=0; i<samples.size(); ++i) {
            if(i) out << ',';
            const auto& r=samples[i]; prefix(r);
            out << ',' << r.p1mm << ',' << r.p2mm << ',' << r.target << ',' << r.seen << ",\"" << r.move << "\","
                << (r.modPreference?1:0) << ',' << (r.distanceOnly?1:0);
            if(includeHostPreference)out << ',' << (r.hostPreference?1:0);
            out << ']';
        }
        out << "],\"attempts\":[";
        for (std::size_t i=0; i<attempts.size(); ++i) {
            if(i) out << ',';
            const auto& r=attempts[i]; prefix(r);
            out << ",\"" << r.move << "\"," << (r.accepted?1:0) << ']';
        }
        out << "],\"subjects\":[";
        for (std::size_t i=0; i<subjects.size(); ++i) {
            if(i) out << ',';
            const auto& s=subjects[i];
            out << "{\"hostBoot\":" << s.hostBoot << ",\"guestBoot\":" << s.guestBoot << ",\"run\":" << s.run
                << ",\"encounter\":" << s.encounter << ",\"book\":" << s.book << ",\"spawner\":" << s.spawner
                << ",\"occurrence\":" << s.occurrence << ",\"hostId\":" << s.hostId << ",\"guestId\":" << s.guestId
                << ",\"host\":" << (s.host?"true":"false") << '}';
        }
        return out.str()+"]}";
    }
};
inline Journal journal,humanTargets;

// A poll's actual target, the preference readback and the next target are
// independent observations. -2 means skipped, -1 failed, zero a negative read.
struct HumanDecision {
    int target{-2},moveRead{-2},see1{-2},see2{-2},reach{-2},available{-2};
    Id targetId{},move{};
    unsigned aware{},shared{},priorOwner{},owner{},requested{};
    bool closeOwned{},pendingRay{};
    std::string_view ray{"skipped"},reason{"skipped"},retry{"skipped"},fire{"none"};
    r17_perception::PreferenceAudit preference{};
    bool operator==(const HumanDecision&)const=default;
};
struct HumanPoll {
    Subject subject{};
    unsigned generation{};
    Id at{};
    HumanDecision state{};
    long d1{-1},d2{-1};
    Id mismatchMs{},order{},nextId{},elapsed{};
    int next{-2};
    bool firstMismatch{};
};
struct HumanObservations {
    std::optional<HumanDecision> last;
    Id pending{};
    bool reported{};
};
class HumanHistory {
    std::mutex mutex_;
    std::array<HumanPoll,384> rows_{};
    Id count_{};
    std::atomic<Id> missed_{},lostNext_{};
    std::array<std::atomic<Id>,6> polls_{};
public:
    void Record(HumanObservations& life,HumanPoll row){
        const auto& d=row.state;
        ++polls_[d.target+2];
        row.firstMismatch=!life.reported&&row.mismatchMs>=800;
        const bool changed=life.last!=d||row.firstMismatch;
        const bool resolve=life.pending&&d.target>=0;
        if(!changed&&!resolve)return;
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(resolve){
            const auto order=std::exchange(life.pending,Id{});
            if(lock){
                auto& prior=rows_[(order-1)%rows_.size()];
                if(prior.order==order&&prior.subject==row.subject&&prior.generation==row.generation&&row.at>prior.at){
                    prior.next=d.target;prior.nextId=d.targetId;prior.elapsed=row.at-prior.at;
                }else ++lostNext_;
            }else ++lostNext_;
        }
        if(!changed)return;
        if(!lock){++missed_;life.last.reset();return;}
        row.order=++count_;
        rows_[(row.order-1)%rows_.size()]=row;
        life.last=d;
        life.reported|=row.firstMismatch;
        if(d.target>=0)life.pending=row.order;
    }
    void Write(std::ostream& out){
        std::vector<HumanPoll> copy;
        copy.reserve(rows_.size());
        Id end{};
        {
            std::lock_guard lock(mutex_);
            end=count_;
            for(Id i=end>rows_.size()?end-rows_.size():0;i<end;++i)copy.push_back(rows_[i%rows_.size()]);
        }
        out<<"{\"schema\":1,\"count\":"<<end<<",\"missed\":"<<missed_.load()<<",\"missedNext\":"<<lostNext_.load()
           <<",\"polls\":{\"skipped\":"<<polls_[0]<<",\"failed\":"<<polls_[1]<<",\"none\":"<<polls_[2]
           <<",\"p1\":"<<polls_[3]<<",\"p2\":"<<polls_[4]<<",\"other\":"<<polls_[5]<<"},\"rows\":[";
        bool comma=false;
        for(const auto& r:copy){
            const auto& s=r.subject;const auto& d=r.state;const auto& p=d.preference;
            if(comma)out<<',';
            comma=true;
            out<<"{\"order\":"<<r.order<<",\"hostBoot\":"<<s.hostBoot<<",\"guestBoot\":"<<s.guestBoot
               <<",\"run\":"<<s.run<<",\"encounter\":"<<s.encounter<<",\"book\":"<<s.book<<",\"spawner\":"<<s.spawner
               <<",\"occurrence\":"<<s.occurrence<<",\"hostId\":"<<s.hostId<<",\"guestId\":"<<s.guestId
               <<",\"generation\":"<<r.generation<<",\"at\":"<<r.at<<",\"p1mm\":"<<r.d1<<",\"p2mm\":"<<r.d2
               <<",\"target\":"<<d.target<<",\"targetId\":"<<d.targetId<<",\"see1\":"<<d.see1<<",\"see2\":"<<d.see2
               <<",\"moveRead\":"<<d.moveRead<<",\"move\":"<<d.move<<",\"reach\":"<<d.reach<<",\"ray\":\""<<d.ray
               <<"\",\"pendingRay\":"<<d.pendingRay<<",\"aware\":"<<d.aware<<",\"shared\":"<<d.shared
               <<",\"priorOwner\":"<<d.priorOwner<<",\"closeOwned\":"<<d.closeOwned<<",\"available\":"<<d.available
               <<",\"reason\":\""<<d.reason<<"\",\"requested\":"<<d.requested<<",\"result\":\""<<p.result
               <<"\",\"release\":\""<<p.release<<"\",\"replaced\":"<<p.replaced<<",\"read\":"<<p.read
               <<",\"before\":"<<p.before<<",\"readBack\":"<<p.readBack<<",\"after\":"<<p.after
               <<",\"owner\":"<<d.owner<<",\"mismatchMs\":"<<r.mismatchMs<<",\"firstMismatch\":"<<r.firstMismatch
               <<",\"fire\":\""<<d.fire<<"\",\"retry\":\""<<d.retry<<"\",\"next\":"<<r.next<<",\"nextId\":"<<r.nextId<<",\"elapsedMs\":"<<r.elapsed<<'}';
        }
        out<<"]}";
    }
};
inline HumanHistory humanDecisions;
}
