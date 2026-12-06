#pragma once
#include "platform.hpp"
#include "owner_snapshot.hpp"

namespace nr::owner {
class Signer {
    Sha256 hash_{true};Digest key_{};
public:
    explicit Signer(const Digest& pairing) {
        static constexpr char domain[]="NoReturnOwnerPresentation-v1";
        key_=hash_.Bytes(std::span(reinterpret_cast<const std::uint8_t*>(domain),sizeof(domain)-1),pairing);
    }
    ~Signer(){SecureZeroMemory(key_.data(),key_.size());}
    Signer(const Signer&)=delete;Signer& operator=(const Signer&)=delete;
    Wire Sign(const Sample& sample) {
        if(!Valid(sample))throw std::runtime_error("Invalid owner snapshot");
        const auto payload=Encode(sample);const auto mac=hash_.Bytes(payload,key_);Wire wire{};
        std::copy(payload.begin(),payload.end(),wire.begin());std::copy(mac.begin(),mac.end(),wire.begin()+SignedBytes);return wire;
    }
    bool Read(std::span<const std::uint8_t> wire,Sample& out) {
        if(wire.size()!=WireBytes)return false;
        const auto mac=hash_.Bytes(wire.first(SignedBytes),key_);unsigned diff=0;
        for(std::size_t i=0;i<mac.size();++i)diff|=mac[i]^wire[SignedBytes+i];
        return !diff && Decode(wire.first(SignedBytes),out);
    }
};
inline bool IsCompanion(const Wire& wire) {return wire[0]=='N' && wire[1]=='P' && wire[2]=='S' && wire[3]=='1';}
inline bool Admitted(const Sample& sample,const Packet& local,const RemoteSample& peer) {
    return Valid(sample) && peer.connected && (peer.packet.flags&HasPose) && ValidArea(peer.packet.flags)
        && sample.boot==peer.packet.boot && sample.epoch==peer.packet.epoch && sample.echoBoot==local.boot
        && sample.ackEpoch==local.epoch && sample.scene==local.scene && sample.scene==peer.packet.scene
        && (local.flags&HasScene);
}
// Short try-lock on native callbacks; only the worker may wait. Keeps copied
// values, never native actor pointers. This candidate observes, it does not write.
class Channel {
    SRWLOCK lock_=SRWLOCK_INIT;
    Sample outgoing_{};
    Pose replica_{};
    bool replicaValid_{};
    Sample previous_{};
    Timeline timeline_;
    std::optional<Render> presentation_;
    Clock presentationAt_{};
    std::uint64_t remoteBoot_{},remoteEpoch_{};SceneIdentity remoteScene_{};
public:
    std::atomic<std::uint64_t> samples{},sent{},received{},rejected{},evaluated{},frozen{},reordered{};
    std::atomic<float> residual{-1};
    std::atomic<std::uint32_t> remoteCapabilities{};
    static constexpr std::uint32_t Capabilities=Samples;
    // Native consumers copy one worker-evaluated body/camera/velocity sample.
    // This does not advertise or grant any native write capability.
    std::optional<Render> Presentation(Clock now) {
        if(!TryAcquireSRWLockShared(&lock_))return std::nullopt;
        auto value=presentation_;
        if(!presentationAt_ || now<presentationAt_ || now-presentationAt_>100)value.reset();
        ReleaseSRWLockShared(&lock_);return value;
    }
    void Capture(const Sample& value,const Pose& replica,bool replicaValid) {
        if(!TryAcquireSRWLockExclusive(&lock_))return;
        auto next=value;
        if(previous_.captured && previous_.epoch==next.epoch && previous_.scene==next.scene
            && next.captured>previous_.captured && next.captured-previous_.captured<=150) {
            const float dt=static_cast<float>(next.captured-previous_.captured)*.001f;
            for(unsigned i=0;i<3;++i)next.velocity[i]=(next.body.position[i]-previous_.body.position[i])/dt;
        }
        if(next.captured && next.captured!=previous_.captured)++samples;
        previous_=next;outgoing_=next;replica_=replica;replicaValid_=replicaValid;
        ReleaseSRWLockExclusive(&lock_);
    }
    std::optional<Sample> Outgoing(const Packet& header,Clock now) {
        Sample next;AcquireSRWLockShared(&lock_);next=outgoing_;ReleaseSRWLockShared(&lock_);
        if(!(header.flags&HasPose) || !(header.flags&HasScene) || !next.captured || now<next.captured
            || now-next.captured>150 || next.epoch!=header.epoch || next.scene!=header.scene)return std::nullopt;
        next.boot=header.boot;next.echoBoot=header.echoBoot;next.ackEpoch=header.ackEpoch;
        next.sequence=header.sequence;next.sent=now;next.capabilities=Capabilities;
        if(!Valid(next))return std::nullopt;return next;
    }
    bool Receive(const Sample& value,const Packet& local,const RemoteSample& peer,Clock now) {
        if(!Admitted(value,local,peer)){++rejected;return false;}
        if(value.boot!=remoteBoot_ || value.epoch!=remoteEpoch_ || value.scene!=remoteScene_) {
            timeline_.Reset();remoteBoot_=value.boot;remoteEpoch_=value.epoch;remoteScene_=value.scene;
        }
        if(!timeline_.Push(value,now)){++rejected;return false;}
        remoteCapabilities.store(value.capabilities);++received;reordered.store(timeline_.reordered);return true;
    }
    void Evaluate(Clock now,const RemoteSample& peer) {
        if(!peer.connected || !(peer.packet.flags&HasPose) || !(peer.packet.flags&HasScene) || !ValidArea(peer.packet.flags)
            || peer.packet.boot!=remoteBoot_ || peer.packet.epoch!=remoteEpoch_ || peer.packet.scene!=remoteScene_) {
            timeline_.Reset();remoteCapabilities=0;residual=-1;
            AcquireSRWLockExclusive(&lock_);presentation_.reset();presentationAt_=0;ReleaseSRWLockExclusive(&lock_);return;
        }
        const auto result=timeline_.Evaluate(now);
        AcquireSRWLockExclusive(&lock_);presentation_=result;presentationAt_=result?now:0;ReleaseSRWLockExclusive(&lock_);
        if(!result)return;
        ++evaluated;if(result->frozen){++frozen;remoteCapabilities=0;}
        Pose actual;bool valid;AcquireSRWLockShared(&lock_);actual=replica_;valid=replicaValid_;ReleaseSRWLockShared(&lock_);
        residual.store(valid?std::sqrt(Distance2(result->sample.body,actual)):-1);
    }
};
}
