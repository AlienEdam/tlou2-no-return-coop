// SPDX-License-Identifier: GPL-3.0-only
// Stock substitutes only copy bytes, consume pending and create descriptors.
// Neither callback is told a network ID. The fixture labels physical inputs
// before the sender runs, including two byte-identical records on one gun.
namespace capture {
enum Phase:unsigned {Before,During,After};
struct InputShot {
    fire::Args args{},saved{};
    Phase sound{},trail{};
    unsigned fireAt{},lateAt{};
    unsigned At(Phase p)const{return p==Before?fireAt-2:p==During?fireAt:lateAt;}
};
InputShot inputs[2]{};
unsigned current{};
Fake secondRay{16};
Fake& Ray(unsigned i){return i?secondRay:tracer;}
Ptr Slot(){return item.at+fire::ParametersOffset;}
Ptr __fastcall Copy(Ptr dest,const void* src){
    std::memcpy(reinterpret_cast<void*>(dest),src,sizeof(fire::RecordBytes));
    SetLastError(81);return dest;
}
void Move(Ptr dest,Ptr src){
    if(fire::CopyHook(dest,reinterpret_cast<const void*>(src))!=dest||GetLastError()!=81)std::abort();
}
void* __fastcall Spawn(void* desc,void* error){
    if(Ptr(desc)==rayDesc.at)return reinterpret_cast<void*>(Ray(current).at);
    return Create(desc,error);
}
void Effects(Phase phase){
    const auto& input=inputs[current];
    auto& origin=current?item:mine;
    rayArgs.Put(0,origin.who.entry);rayArgs.Put(8,origin.who.generation);
    for(unsigned j=0;j<2;++j){
        const bool sound=bool(j^current);
        if((sound?input.sound:input.trail)!=phase)continue;
        void* result{};
        if(!PlayerSpawn(reinterpret_cast<void*>(sound?description.at:rayDesc.at),nullptr,sound?0x118487e:17,result)||
           Ptr(result)!=(sound?process.at:Ray(current).at))std::abort();
    }
}
void __fastcall Commit(Ptr gun,Ptr body,bool immediate){
    if(gun!=item.at||body!=mine.at||!fire::Armed(gun))std::abort();
    item.Put(0xd9c,std::uint8_t{0});
    if(!immediate)Effects(After);
    SetLastError(82);
}
void __fastcall Fire(Ptr gun,Ptr args){
    if(gun!=item.at||!fire::scopes.Current())std::abort();
    Move(Slot(),args);
    item.Put(0xd9c,std::uint8_t{1});
    Effects(During);
    const auto& input=inputs[current];
    if(input.sound!=After&&input.trail!=After)fire::CommitHook(gun,mine.at,true);
    SetLastError(83);
}
void Setup(shot::Context& sender,Id now,bool numbered){
    presentationNow=now;
    auto& ch=shot::channel;
    ch.SetContext({},now);ch.SetContext(sender,now,numbered);ch.SetBodies({mine.who,remote.who},now);
    sender=ch.Current(now);Select(mine);description.Put(0x178,player);
    calls=0;gunQueue={};muzzlePoints={};spawn=&Spawn;
    fire::stockFire=&Fire;fire::stockCopy=&Copy;fire::stockCommit=&Commit;
    secondRay.Put(0x1b0,Ptr(&particle));secondRay.Put(0x1b8,particleGen);
    item.Put(0xd9c,std::uint8_t{0});
}
void Plan(unsigned i,unsigned timing,unsigned late){
    auto& input=inputs[i];input={};
    const fire::mem::Handle holder{mine.who.entry,mine.who.generation,0};
    std::memcpy(input.args.data.data()+0x40,&holder,sizeof(holder));
    input.sound=Phase(timing/3);input.trail=Phase(timing%3);input.fireAt=3+6*i;input.lateAt=late;
}
fire::Scope Owner(const shot::Context& sender){
    fire::Scope s;s.holder={sender,shot::channel.Bodies(presentationNow),mine.who,mine.at,item.at,weapon,0,1};
    s.event=fire::Source(s.holder,Ptr(&inputs[current].args));
    s.event.origin=1;s.event.start={3,4,5};return s;
}
bool Generate(shot::Context& sender,Id now,bool numbered,unsigned count,unsigned a,unsigned b,bool reverse,Copies& packets){
    Setup(sender,now,numbered);
    Plan(0,a,reverse?17:12);Plan(1,b,reverse?12:17);
    auto& ch=shot::channel;
    unsigned sent[6]{},born[6]{};Id numbers[2]{},serials[6]{};
    for(unsigned i=0;i<count;++i){
        born[3*i]=inputs[i].fireAt;born[3*i+1]=20+i;
        born[3*i+2]=inputs[i].At(inputs[i].sound)+unsigned(gun::MuzzleMs);
    }
    for(unsigned ms=0;ms<=200;++ms){
        presentationNow=now+ms;
        for(current=0;current<count;++current){
            auto& input=inputs[current];
            const auto args=Ptr(&input.args);
            if(ms==input.fireAt-2&&(input.sound==Before||input.trail==Before)){
                Move(Slot(),args);item.Put(0xd9c,std::uint8_t{1});
                if(fire::scopes.Any())return false;
                Effects(Before);
            }
            if(ms==input.fireAt){
                auto s=Owner(sender);fire::BeginDischarge(s,args);
                fire::Call call{&s,args};fire::scopes.Within(&s,fire::Forward,&call);
                if(GetLastError()!=83||!s.entered||fire::scopes.Any()||!ch.Publish(sender,s.event,presentationNow))return false;
                numbers[current]=s.event.objectId;
                if(bool(numbers[current])!=numbered||(numbered&&current&&numbers[0]==numbers[1]))return false;
                if(count==2&&fire::Armed(item.at)){
                    Move(Ptr(&input.saved),Slot());
                    item.Put(0xd9c,std::uint8_t{0});
                }
            }
            if(ms==input.lateAt&&(input.sound==After||input.trail==After)){
                if(count==2){
                    Move(Slot(),Ptr(&input.saved));item.Put(0xd9c,std::uint8_t{1});
                }
                if(fire::scopes.Any())return false;
                fire::CommitHook(item.at,mine.at,false);
                if(GetLastError()!=82||fire::scopes.Any()||fire::Armed(item.at))return false;
            }
            if(ms==20+current)visual::EndWith(reinterpret_cast<void*>(Ray(current).at),&rayArgs,1,&NoPoint,&End);
        }
        PumpPlayerShotSources(presentationNow);
        ch.Send(presentationNow,[](shot::Span){return std::array<std::uint8_t,32>{};},[&](shot::Span bytes){
            shot::Packet p;
            if(bytes.size()!=shot::WireSize||!shot::Decode(bytes.first(shot::Payload),p))std::abort();
            // Label by the input timeline, never by the ID we are testing.
            unsigned k{};
            while(k<count*3&&born[k]+p.age!=ms)++k;
            constexpr unsigned ages[]{0,50,150};
            constexpr shot::Kind kinds[]{shot::Kind::Fire,shot::Kind::Trail,shot::Kind::Sound};
            if(k>=count*3||sent[k]>=3||p.age!=ages[sent[k]]||p.event.kind!=kinds[k%3]||
               p.event.objectId!=numbers[k/3]||(sent[k]&&serials[k]!=p.serial))std::abort();
            for(unsigned i=0;i<count*3;++i)if(i!=k&&serials[i]==p.serial)std::abort();
            serials[k]=p.serial;
            std::copy(bytes.begin(),bytes.end(),packets[k][sent[k]++].begin());return true;
        });
    }
    Select(remote);description.Put(0x178,spatial);spawn=&Create;
    for(unsigned i=0;i<count*3;++i)if(sent[i]!=3)return false;
    return calls==count&&!visual::pendingCount;
}

// The wire has no capture clock. Check that *every byte* in every send
// agrees with the full arrival sweep after renaming distinct serials and
// sender-local shot numbers. Generate checked both equivalence relations.
bool Equivalent(const Copies& actual,const Copies& reference,unsigned size){
    for(unsigned k=0;k<size;++k)for(unsigned i=0;i<3;++i){
        shot::Packet p,q;
        if(!shot::Decode(shot::Span(actual[k][i]).first(shot::Payload),p)||
           !shot::Decode(shot::Span(reference[k][i]).first(shot::Payload),q))return false;
        if(bool(p.event.objectId)!=bool(q.event.objectId))return false;
        p.serial=q.serial;p.event.objectId=q.event.objectId;
        const auto encoded=shot::Encode(p);
        if(!std::equal(encoded.begin(),encoded.begin()+shot::Payload,reference[k][i].begin())||
           !std::equal(actual[k][i].begin()+shot::Payload,actual[k][i].end(),reference[k][i].begin()+shot::Payload))return false;
    }
    return true;
}
bool Retire(shot::Context sender,Id now){
    for(unsigned change=0;change<10;++change){
        Setup(sender,now,true);current=0;Plan(0,8,19);
        auto s=Owner(sender);const auto args=Ptr(&inputs[0].args);
        fire::BeginDischarge(s,args);fire::Call call{&s,args};
        fire::scopes.Within(&s,fire::Forward,&call);
        const auto id=s.event.objectId;
        auto lookup=[&]{return fire::DischargeId(shot::channel.Current(now),mine.who,item.at,mine.at);};
        if(!id||lookup()!=id)return false;
        switch(change){
        case 0:item.Put(0xd9c,std::uint8_t{0});break;
        case 1:item.Put(0xdb0+0x60,37u);break;
        case 2:item.Put(0xdb0+0x48,mine.who.generation+1);break;
        case 3:inventory.Put(0x18,mine.who.generation+1);break;
        case 4:item.Put(0x94,item.who.generation+1);selection.Put(0x78,item.who.generation+1);break;
        case 5:item.Put(0x840,weapon+1);break;
        case 6:shot::channel.SetBodies({},now);shot::channel.SetBodies({mine.who,remote.who},now);break;
        case 7:++sender.peerIncarnation;shot::channel.SetContext(sender,now,true);break;
        case 8:++sender.link.joinBoot;shot::channel.SetContext(sender,now,true);shot::channel.SetBodies({mine.who,remote.who},now);break;
        case 9:Plan(1,8,17);Move(Slot(),Ptr(&inputs[1].args));break;
        }
        if(lookup()==id)return false;
        item.Put(0x94,item.who.generation);selection.Put(0x78,item.who.generation);
        Select(mine);item.Put(0xd9c,std::uint8_t{1});
        if(lookup()==id)return false;
        item.Put(0xd9c,std::uint8_t{0});
    }
    fire::stockFire=nullptr;fire::stockCopy=nullptr;fire::stockCommit=nullptr;spawn=&Create;
    return true;
}
}
