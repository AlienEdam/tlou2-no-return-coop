#pragma once

namespace host_projectile_tests {
using namespace standalone;
namespace gc=guest_combat;
namespace cr=clicker_reaction;
using Vec=std::array<float,4>;
struct Replay {
    unsigned serial;
    hits::Target target;
    std::uint64_t item,joint;
    Vec point,ray;
    unsigned senderGeneration;
    std::uint64_t received,ended;
    std::vector<std::uint64_t> presses;
};
inline unsigned debits{},responses{};
inline float loss{};
inline hits::ProjectileContact input{};
inline std::uintptr_t expectedBody{},expectedHp{};
inline native_join::native::Handle expectedSeat{};
inline void __fastcall Debit(void* body,float amount,std::uint8_t,std::uint8_t,std::uint8_t){
    Check(reinterpret_cast<std::uintptr_t>(body)==expectedBody,"exact host debit target");
    ++debits;loss+=amount;
}
inline void __fastcall Respond(void* body,void* data,void*,std::uintptr_t,std::uintptr_t){
    const auto& attack=*static_cast<gc::WeaponAttack*>(data);
    Check(reinterpret_cast<std::uintptr_t>(body)==expectedBody&&attack.Get<std::uintptr_t>(0)==r31_bullet_tests::Image+gc::HitEvent&&
          attack.Get<native_join::native::Handle>(8)==expectedSeat,"stock projectile belongs to the bound host NPC and partner");
    Check(attack.Get<std::uint64_t>(0x20)==input.item&&attack.Get<unsigned>(0x44)==input.points&&
          attack.Get<float>(0x150)==input.pointDamage&&attack.Get<unsigned>(0x48)==unsigned(input.joint!=0)&&attack.Get<std::uint64_t>(0x50)==input.joint&&
          attack.Get<Vec>(0x110)==input.point&&attack.Get<Vec>(0x120)==input.ray&&
          attack.Get<std::uint8_t>(0x9b4)==input.headshot,"stock receives the signed hit fields");
    Check(gc::ReactionDebit::Block(expectedHp,0,1.f),"stock reaction cannot spend a second health debit");
    ++responses;
}
inline std::uint8_t __fastcall ThrowDispatch(void* attack,void* body){
    Respond(body,attack,nullptr,0,0);
    return 0;
}
inline void ChannelRoundTrip(const hits::Event& event,bool upgraded,bool host=false){
    const encounter_join::Digest secret{46,2};
    const auto origin=host?hits::Origin::Host:hits::Origin::Guest;
    auto sender=std::make_unique<hits::Channel>(origin);
    auto receiver=std::make_unique<hits::Channel>(origin);
    sender->Pair(secret);receiver->Pair(secret);
    sender->Link(event.scope,host,100,true,false,false,false,true,true,upgraded);
    receiver->Link(event.scope,!host,100,true,false,false,false,true,true,upgraded);
    const auto serial=event.cause==hits::Cause::ThrownImpact?
        sender->QueueThrownImpact(event.scope,event.target,event.impactGeneration,100,event.bullet.contact):
        sender->QueueMeasuredImpact(event.scope,event.target,event.amount,event.bullet,event.health,100);
    Check(serial!=0,"numbered stock contact queued");
    std::vector<std::uint8_t> packet;
    sender->Flush(101,[&](hits::Bytes bytes){if(!cr::IsWire(bytes))packet.assign(bytes.begin(),bytes.end());});
    Check(!packet.empty()&&hits::IsProjectile(packet)==upgraded,"wire follows peer capability");
    Check(hits::IsHostWound(packet)==host,"attack and receipt use the physical shooter channel");
    receiver->Receive(packet,102);receiver->Receive(packet,103);
    unsigned applications{};
    receiver->Drain(104,[&](const hits::Event& hit,hits::Progress&){
        Check(hit.target==event.target&&hit.serial==serial&&hit.bullet.contact==(upgraded?event.bullet.contact:hits::ProjectileContact{}),
              "contact remains attached to the same target and serial");
        ++applications;return hits::Result::Applied;
    });
    receiver->Flush(105,[&](hits::Bytes ack){sender->Receive(ack,106);});
    Check(applications==1&&sender->acknowledged==1,"one application and one confirmed receipt across duplicates");
}
inline void Run(){
    using h=hits::Event;
    const hits::Scope room{7690917128742814516ULL,15155055130203503245ULL,1,1};
    // r461 LAN clock. The throw archive retains item and victim, but no vectors.
    const std::array<Replay,4> archive{{
        {25,{8646814886783720135ULL,1,17821509623394298461ULL,17821509623394298461ULL},2480600429267913356ULL,10027636507843692755ULL,
         {-44.886536f,1.643042f,100.052971f,1.662774f},{-0.616923f,-0.004244f,-0.787012f,-0.00131f},112546,73888921,73895343,
         {73890812,73891671,73891859,73892031,73892187,73892328,73892484,73892640,73892781,73892937,73893125,73893265,73893437,73893593,73893765,73893937,73894093,73894250,73894406,73894578,73894734,73894906,73895046,73895218}},
        {27,{8646814886783720135ULL,0,17821508523882670250ULL,17821508523882670250ULL},2480600429267913356ULL,10027636507843692755ULL,
         {-41.481899f,1.67858f,103.40049f,1.671502f},{0.059817f,0.001174f,0.998209f,-3.6e-05f},112466,73900140,73906109,
         {73902171,73902437,73902578,73902750,73902890,73903046,73903218,73903500}},
        {12,{5454861603677196160ULL,2,14514633795161380031ULL,14514633795161380031ULL},17952312515857951898ULL,0,
         {},{},59344,73770265,73773859,
         {73772203,73773515}},
        {5,{211336530113448753ULL,1,14349479277476673631ULL,14349479277476673631ULL},16220499410559332265ULL,0,
         {},{},197099,74228343,74231640,
         {}},
    }};
    unsigned inputs{},shots{},throws{};
    for(const auto& r:archive){
        const bool shot=r.joint!=0;
        const hits::Scope scope=r.serial==5?hits::Scope{12787537273939253568ULL,5215817054961350428ULL,1,1}:room;
        h event{scope,r.serial,r.target,shot?52.f:0.f,shot?hits::Cause::Bullet:hits::Cause::ThrownImpact};
        if(shot){
            event.health={150.f,99.f};event.bullet.weapon=r.item;
            std::copy_n(r.ray.begin(),3,event.bullet.direction.begin());
            event.bullet.world=hits::BulletWorld{r.point,r.ray[3],1,0};
        }else event.impactGeneration=r.senderGeneration;
        // The archive identifies headb, but does not retain the independent headshot bit.
        input={r.item,r.joint,r.point,r.ray,unsigned(shot),static_cast<std::uint8_t>(shot),0};
        event.bullet.contact=input;
        ChannelRoundTrip(event,true);ChannelRoundTrip(event,false);
        if(shot){
            gc::WeaponAttack physical{};
            physical.Put(0x20,r.item);physical.Put(0x40,52.f);
            physical.Put(0x44,1u);physical.Put(0x150,37.f);
            physical.Put(0x48,1u);physical.Put(0x50,r.joint);
            physical.Put(0x110,r.point);physical.Put(0x120,r.ray);physical.Put(0x9a0,1u);
            physical.Put(0x9b4,std::uint8_t{1});
            const auto captured=gc::ReadNpcBullet(reinterpret_cast<std::uintptr_t>(physical.data.data()),true);
            Check(captured.Valid()&&captured.impact.contact.joint==r.joint&&captured.impact.contact.points==1&&
                  captured.impact.contact.headshot==1&&captured.impact.contact.pointDamage==37.f,"physical source registers the point, hit joint and independent projectile flag");
        }
        const encounter_join::Digest key{46,2};
        std::vector<std::uint8_t> wire;
        if(shot)wire=hits::EncodeProjectile(key,hits::Encode<hits::MeasuredImpactDatagram>(key,hits::Kind::Request,event,0),input);
        else wire=hits::EncodeProjectile(key,hits::Encode(key,hits::Kind::Request,event,0),input);
        hits::Kind kind{};unsigned age{};h decoded{};
        Check(hits::Decode(key,wire,kind,decoded,age)&&decoded==event,"authenticated event preserves exact numbered contact");
        auto corrupt=wire;corrupt[12]^=1;
        Check(!hits::Decode(key,corrupt,kind,decoded,age),"altered joint is rejected");
        Check(hits::Decode(key,wire,kind,decoded,age),"decode archived reconstruction");
        NavigationActor player{0,73},victim{2,80};
        expectedSeat=player.handle;expectedBody=victim.Address();
        alignas(16) std::array<std::uint8_t,0x80> hp{};
        expectedHp=reinterpret_cast<std::uintptr_t>(hp.data());
        native_join::native::Write(expectedBody+0xc0,r.target.hostId);
        native_join::native::Write(expectedBody+0x610,expectedHp);
        debits=responses=0;loss=0;
        gc::WeaponMeleeMethods methods{r43_bullet_tests::Fixture::Init,r43_bullet_tests::Fixture::Destroy,Debit,Respond};
        const gc::ScopedDebit guard(expectedHp);
        if(shot){
            hits::BulletApplication receipt{};
            Check(gc::ApplyWeaponAttack(r31_bullet_tests::Image,decoded,expectedSeat,reinterpret_cast<void*>(expectedBody),methods,
                []{return true;},[]{return true;},receipt.nativeAttack,&receipt),"host dispatched the signed gunshot");
            Check(debits==1&&loss==51.f&&responses==1,"one 51 HP debit and one local stock response");
            ++shots;
        }else{
            cr::Sample sample{};
            Check(gc::ApplyThrownProjectile(r31_bullet_tests::Image,decoded,expectedSeat,expectedBody,methods,ThrowDispatch,
                []{return true;},sample)&&debits==0&&responses==1,"one zero-damage stock item response");
            Check(!gc::ApplyThrownProjectile(r31_bullet_tests::Image,decoded,expectedSeat,expectedBody,methods,ThrowDispatch,
                []{return false;},sample)&&responses==1,"changed occurrence refuses the stock call");
            ++throws;
        }
        if(!shot){ChannelRoundTrip(event,true,true);ChannelRoundTrip(event,false,true);}
        cr::Row row{};row.host=true;row.settled=true;row.settledBullet=shot;
        row.at=row.peerAt=r.received;row.peer.firstFrame=1;row.peer.nativeStun=2;row.peer.window={0x200,6000};
        row.peer.thrownImpact=!shot;row.impactGeneration=shot?0:r.senderGeneration;row.peer.generation=r.senderGeneration;
        cr::Playback initial{};
        unsigned requests{};
        const auto free=[] {return cr::ControlRead{cr::Control::Free};};
        cr::ApplyNativeStun(row,initial,r.received,0,free,[&](auto){++requests;});
        Check(requests==1,"same inputs would have reserved the legacy guest-copy stun");
        row.hostStockProjectile=true;
        cr::ApplyNativeStun(row,initial,r.received,0,free,[&](auto){++requests;});
        Check(requests==1,"host stock response owns the stun before the first press");
        if(shot){
            row.local.firstFrame=1;
            row.local.symbol=row.peer.symbol=416287019957668597ULL;
            row.local.nativeStun=1;
            cr::ApplyNativeStun(row,initial,r.received+16,0,free,[&](auto window){
                Check(window.flags==0x200&&window.milliseconds==5984,"aged physical stun");
                ++requests;
            });
            Check(requests==2,"matching host clip with clear local stun reaches stock request");
            row.local.nativeStun=2;
            cr::ApplyNativeStun(row,initial,r.received+16,0,free,[&](auto){++requests;});
            Check(requests==2,"active stock reaction keeps its own deadline");
        }
        for(const auto tick:r.presses){
            Check(tick>=r.received&&tick<=r.ended,"physical press belongs to this wound");
            cr::Playback lease{};
            cr::ApplyNativeStun(row,lease,tick,0,[]{return cr::ControlRead{cr::Control::Free};},
                [](auto){Check(false,"an input may not issue another stun for a host-owned reaction");});
            ++inputs;
            std::cout<<"serial "<<r.serial<<" press "<<tick<<" historical selector empty; host stock response already issued\n";
        }
    }
    Check(inputs==34&&shots==2&&throws==2,"all 32 clicker presses, two brick presses and unpressed bottle");
    std::cout<<"PASS r469 cross-seat projectile wounds reconcile missing stun and preserve thrown items\n";
    std::cout<<"PASS r462 host stock projectile reactions for two clicker headshots, brick, bottle and 34 retained presses\n";
}
}
