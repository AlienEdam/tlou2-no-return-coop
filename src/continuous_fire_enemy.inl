// Included by limb_record.hpp after the existing command decoder. Sample
// both families, including the peer's enemies that never received a hit.
namespace fire_tail {
namespace cf=::standalone::continuous_fire;
struct Sample {
    Id room{},id{},peer{},spawner{},at{},motion{};
    unsigned generation{},ordinal{},hp{};
};
inline unsigned Health(Id actor,Body who,Id base){
    Id component{},vtable{},again{};int hp{};float fraction{};
    if(base&&who&&Read(actor+0x610,component)&&component&&Read(component,vtable)&&vtable==base+0x2fc1050&&
       Read(component+0x40,hp)&&hp>=0&&hp<=1000000&&Read(component+0x44,fraction)&&fraction>=0&&fraction<1&&
       Read(actor+0x610,again)&&again==component&&ident::BodyOf(actor)==who)
        return std::bit_cast<unsigned>(float(hp)+fraction);
    return std::bit_cast<unsigned>(-1.f);
}
// Called only by the owning service batch after VM and decision scopes leave.
template<class Actors> void Follow(Room key,Id version,const Actors& actors,Id now){
    if(!cf::Watching(now)||!version||!key.run||!key.encounter||Deciding())return;
    static std::array<Sample,32> previous{};
    static Id last{},room{};
    if(room==version&&now>=last&&now-last<80)return;
    const auto error=GetLastError();
    room=version;last=now;
    const auto frame=Frame();
    unsigned index{};
    for(const auto& a:actors){
        if(index==previous.size())break;
        auto& p=previous[index++];
        const auto who=ident::BodyOf(a.actor);
        if(!who||who.id!=a.id||who.generation!=a.generation){
            cf::health.Add(now,"unbound","frame room actor generation",frame,version,a.id,a.generation);continue;
        }
        const auto hp=Health(a.actor,who,image);
        const auto motion=Latest(who,now);
        if(p.room==version&&p.id==a.id&&p.peer==a.peerId&&p.generation==a.generation&&p.spawner==a.key.spawner&&
           p.ordinal==a.key.occurrence&&p.hp==hp&&p.motion==motion.set&&now>=p.at&&now-p.at<1000)continue;
        p={version,a.id,a.peerId,a.key.spawner,now,motion.set,a.generation,a.key.occurrence,hp};
        cf::health.Add(now,"roster","frame room hostBoot guestBoot run encounter host spawner occurrence actor peer generation hpBits motion motionFrame local",
            frame,version,key.hostBoot,key.guestBoot,key.run,key.encounter,key.host,a.key.spawner,a.key.occurrence,
            a.id,a.peerId,a.generation,hp,motion.set,motion.frame,a.ownedHere);
    }
    SetLastError(error);
}

// Sample the completed list after the job's own locks have left. Never read
// the receive queue, publish a new animation, or infer a burn from a clip.
inline void Built(Id now,unsigned slot,Id actor,Id ac,Id list,unsigned start,bool valid,bool peer){
    if(!cf::Watching(now)||Deciding())return;
    static std::array<std::atomic<Id>,128> due{};
    if(slot>=due.size())return;
    auto at=due[slot].load(std::memory_order_relaxed);
    if(now<at||!due[slot].compare_exchange_strong(at,now+125,std::memory_order_relaxed))return;
    const auto body=ident::BodyOf(actor);
    Id control{},base{};unsigned end{};
    if(!body||!Read(actor+0x1b8,control)||control!=ac){
        cf::animation.Add(now,"unbound job","slot peer",slot,peer);return;
    }
    List clips{};
    bool read=valid&&Read(list,base)&&base&&Read(list+12,end)&&end>start&&end-start<=2048;
    if(read){
        std::array<unsigned,2048> copy;
        read=native_join::native::ReadBytes(base+4ull*start,copy.data(),4ull*(end-start));
        if(read)clips.Decode(copy.data(),end-start,true,[](const char*){return 0u;});
    }
    if(ident::BodyOf(actor)!=body||!Read(actor+0x1b8,control)||control!=ac){
        cf::animation.Add(now,"changed job","slot actor generation",slot,body.id,body.generation);return;
    }
    const auto& c=clips.clips;
    cf::animation.Add(now,read?"built":"no list","frame actor generation slot peer count skipped clip0 clip1 clip2 clip3 clip4 clip5 clip6 clip7 clip8",
        Frame(),body.id,body.generation,slot,peer,clips.count,clips.skipped,c[0].id,c[1].id,c[2].id,c[3].id,c[4].id,c[5].id,c[6].id,c[7].id,c[8].id);
    if(clips.count>9)cf::animation.Add(now,"continued","actor generation slot clip9 clip10 clip11",
        body.id,body.generation,slot,c[9].id,c[10].id,c[11].id);
}
} // namespace fire_tail
