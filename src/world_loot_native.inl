// Included in world_resources::native. Only the game thread creates or retires pickups.
inline void Align();
inline void Discover(Ptr pressed);
using DropFn=Ptr(__fastcall*)(Ptr);
using EnemyLookup=bool(*)(Id,loot::Enemy&);
using GenerationLookup=unsigned(*)(Id,unsigned,Id&);
inline DropFn stockDrop{},stockEquipment{},stockWeapon{};
inline EnemyLookup enemyLookup{};
inline GenerationLookup generationLookup{};
inline thread_local Body dropping{};
struct ContainerScope {Body body{};Key key{};};
inline thread_local ContainerScope opening{};
inline thread_local const loot::Entry* materializing{};
// Stock resolves an authored locator before returning it to the script. The
// spawn binding then passes its resolved pose storage to the typed initializer.
struct LocatorStamp {const void* address{};native_join::Body pose{};Id frame{};};
inline thread_local std::array<LocatorStamp,8> authoredLocators{};
inline thread_local unsigned nextLocator{};
inline thread_local LocatorStamp spawnPlacement{};
inline native_join::Body* __fastcall AuthoredPose(void* locator,native_join::Body* out){
    auto* result=stockPose(locator,out);
    if(result==out&&out&&native_join::ValidBody(*out))
        authoredLocators[nextLocator++%authoredLocators.size()]={locator,*out,native_join::shared.frames.load()};
    return result;
}
inline native_join::Body* __fastcall SpawnPose(void* locator,native_join::Body* out){
    auto* result=stockPose(locator,out);spawnPlacement={};
    if(result!=out||!out)return result;
    const Id frame=native_join::shared.frames.load();
    for(const auto& stamp:authoredLocators)if(stamp.address==locator&&stamp.frame==frame&&stamp.pose.v==out->v){
        spawnPlacement={out,*out,frame};break;
    }
    return result;
}
inline std::map<Anchor,unsigned> slotCounts;
inline std::map<Key,std::vector<std::pair<Id,unsigned>>> incarnations;
inline std::map<std::pair<Id,unsigned>,unsigned> dropSlots;
inline std::map<Id,Provenance> dropSources;
inline Ptr (*processLookup)(Id){};
inline std::set<Key> worldWork;
inline std::map<Id,Key> spawnedIds;
inline std::set<Id> canceledIds;
inline std::set<Key> spawningKeys;
inline std::vector<Body> replicas,oldReplicas;
inline std::set<std::pair<Ptr,unsigned>> retiredLoot;
inline std::size_t lootCursor{};
inline bool modernBound{},rebindLoot{};
inline Id nextLootFrame{};
inline void CancelPendingSpawns(){
    for(const auto& [id,key]:spawnedIds)canceledIds.insert(id);
    spawnedIds.clear();spawningKeys.clear();
}
inline void ResetLoot(){
    slotCounts.clear();incarnations.clear();dropSlots.clear();dropSources.clear();worldWork.clear();
    CancelPendingSpawns();retiredLoot.clear();
    oldReplicas.insert(oldReplicas.end(),replicas.begin(),replicas.end());replicas.clear();
    lootCursor=0;modernBound=false;rebindLoot=true;nextLootFrame=0;
}
inline Key ProducerLife(loot::Enemy enemy,Id localId,unsigned generation){
    const auto base=loot::Producer(enemy,1);
    auto& lives=incarnations[base];
    const auto local=std::make_pair(localId,generation);
    auto it=std::find(lives.begin(),lives.end(),local);
    if(it==lives.end()){lives.push_back(local);it=std::prev(lives.end());}
    return loot::Producer(enemy,static_cast<unsigned>(it-lives.begin())+1);
}
inline void ResolveProducer(Provenance& src){
    if(!src.owner||!enemyLookup||src.producer.Valid())return;
    loot::Enemy enemy;
    if(!enemyLookup(src.owner.id,enemy))return;
    src.unregistered=!enemy;
    if(!enemy)return;
    src.enemy=enemy;src.producer=ProducerLife(enemy,src.owner.id,src.owner.generation);
    if(book.Host())loot::catalog.Publish({loot::Type::Generation,src.producer,{}, {},src.owner.generation});
}
inline void NoteProducer(Body body){
    std::lock_guard lock(mutex);Align();
    if(!activeRoom||!body)return;
    auto& source=dropSources[body.id];
    if(source.owner!=body){source={};source.owner=body;}
    ResolveProducer(source);
}
inline Ptr DropFrom(DropFn fn,Ptr p){
    const auto prior=dropping;dropping=ident::BodyOf(p);NoteProducer(dropping);
    Ptr value{};
    __try{value=fn(p);}__finally{dropping=prior;}
    return value;
}
inline Ptr __fastcall NpcDrop(Ptr p){return DropFrom(stockDrop,p);}
inline Ptr __fastcall NpcEquipment(Ptr p){return DropFrom(stockEquipment,p);}
inline Ptr __fastcall NpcWeapon(Ptr p){return DropFrom(stockWeapon,p);}

inline void ReadOrigin(Birth& b,Ptr args){
    Ptr info{},transform{};Id tag{};
    if(ident::Read(args+0x20,transform)&&transform)ident::Read(transform,b.pose);
    if(b.source==Source::Data&&ident::Read(args+0x28,info)&&info&&ident::Read(info,tag)&&tag==loot::Domain("ItemPickupSpawnInfo")){
        ident::Read(info+0x18,b.origin.interaction);
        ident::Read(info+0x90,b.origin.ownerId);
        if(b.origin.interaction==loot::Scavenge){
            const auto parent=ident::Handle(info+0x50);
            if(parent&&parent.id==b.origin.ownerId)b.origin.owner=parent;
        }
    }
    if(dropping&&(!b.origin.ownerId||b.origin.ownerId==dropping.id)){
        b.origin.family=Family::Enemy;b.origin.owner=dropping;
    }else if(opening.body&&b.origin.ownerId==opening.body.id&&b.origin.interaction==loot::Scavenge){
        b.origin.family=Family::Child;b.origin.box=opening.key;
    }else if(transform&&spawnPlacement.address==reinterpret_cast<void*>(transform)&&
             spawnPlacement.frame==native_join::shared.frames.load()&&spawnPlacement.pose.v==b.pose.v){
        b.origin.family=Family::World;spawnPlacement={};
    }
    if(b.body)Locate(b);
}
inline void CaptureContents(Ptr p,Birth& b){
    if(b.source==Source::Container)return;
    if(!native_join::ValidBody(b.pose)&&stockPose){
        __try{stockPose(reinterpret_cast<void*>(p+0x100),&b.pose);}__except(EXCEPTION_EXECUTE_HANDLER){}
    }
    if(b.source==Source::Data){
        ident::Read(p+0x640,b.contents.item);ident::Read(p+0x648,b.contents.amount);
        ident::Read(p+0x64c,b.contents.ammo);ident::Read(p+0x650,b.contents.bundle);
    }else{
        const auto ctl=Component(b.body);
        if(!ctl||!Item(ctl,b.contents.item))return;
        using Number=int(__fastcall*)(Ptr);
        __try{
            b.contents.amount=reinterpret_cast<Number>(image+retail::resource::itemAmount)(ctl);
            b.contents.ammo=reinterpret_cast<Number>(image+retail::resource::ammoAmount)(ctl);
        }__except(EXCEPTION_EXECUTE_HANDLER){b.contents={};}
    }
}
inline std::array<float,3> BirthPoint(const Birth& b){
    if(native_join::ValidBody(b.pose))return {b.pose.v[0],b.pose.v[1],b.pose.v[2]};
    return {std::bit_cast<float>(b.anchor.position[0]),std::bit_cast<float>(b.anchor.position[1]),std::bit_cast<float>(b.anchor.position[2])};
}
inline void Classify(Birth& b){
    auto& s=b.origin;
    if(b.source==Source::Container)return;
    // The typed descriptor retains the NPC ID even if its constructor runs
    // after the drop routine returns or after that NPC leaves the live roster.
    if(s.ownerId&&(s.family==Family::Unknown||s.family==Family::Enemy)){
        const auto it=dropSources.find(s.ownerId);
        if(it!=dropSources.end()&&(!s.owner||s.owner==it->second.owner)){
            const auto& source=it->second;
            s.family=Family::Enemy;s.owner=source.owner;
            if(!s.producer.Valid()){s.enemy=source.enemy;s.producer=source.producer;}
        }
    }
    if(s.family!=Family::Unknown)return;
    if(s.owner&&s.interaction==loot::Scavenge){
        auto parent=byHandle.find(s.owner.entry);
        if(parent!=byHandle.end()&&parent->second.body==s.owner&&parent->second.key.anchor.kind==Kind::Container){
            s.family=Family::Child;s.box=parent->second.key;return;
        }
    }
    if(s.interaction==loot::Dropped&&s.ownerId)s.family=Family::Runtime;
    else if(s.interaction==loot::Scavenge||b.origin.authored.Valid()||b.anchor.spawner)s.family=Family::World;
    else s.family=Family::Runtime;
}
inline Anchor RuntimeSlots(Id ownerId,const std::array<float,3>& point){
    if(ownerId){
        for(unsigned seat=0;seat<2;++seat){
            const auto player=ident::BodyOf(native_join::native::Player(seat));
            if(player&&player.id==ownerId)
                return MakeAnchor(Kind::Pickup,loot::Domain("world-loot-player-drop"),1u+(book.Host()?seat:1u-seat),0,{});
        }
        Birth owner{processLookup?ident::BodyOf(processLookup(ownerId)):Body{},Source::Data};
        if(owner.body&&owner.body.id==ownerId&&Locate(owner)&&owner.origin.authored.Valid()){
            auto anchor=owner.origin.authored;anchor.spawner^=loot::Domain("world-loot-dropped-by-prop");
            if(anchor.Valid())return anchor;
        }
    }
    return loot::LooseSlots(point);
}
inline void PrepareKey(Birth& b){
    if(b.source==Source::Container||b.origin.family==Family::Personal)return;
    auto& s=b.origin;
    Classify(b);
    if(s.shared.Valid())return;
    if(s.family==Family::Child){s.shared=loot::ContainerChild(s.box);return;}
    if(s.family==Family::Enemy){
        if(!s.slot){
            s.slot=++dropSlots[{s.owner.id,s.owner.generation}];
            // Retain the birth point even if the roster is busy during initialization.
            const auto spot=MakeAnchor(Kind::Pickup,loot::Domain("world-loot-unmapped-enemy"),loot::Dropped,0,BirthPoint(b));
            if(spot.Valid())s.fallback={spot,++slotCounts[spot]};
        }
        ResolveProducer(s);return;
    }
    Anchor anchor;
    if(s.family==Family::World)anchor=s.authored.Valid()?s.authored:(b.anchor.spawner?b.anchor:loot::ScavengeSpot(BirthPoint(b)));
    else anchor=RuntimeSlots(s.ownerId,BirthPoint(b));
    if(anchor.Valid())s.shared={anchor,++slotCounts[anchor]};
}
inline Key SharedKey(Provenance& s){
    if(s.family!=Family::Enemy)return s.shared;
    ResolveProducer(s);
    if(s.unregistered&&!s.producer.Valid())return book.World().start?s.fallback:Key{};
    const auto* row=loot::catalog.Find(loot::Type::Generation,s.producer);
    if(!row){
        if(!book.Host()&&s.producer.Valid()&&loot::catalog.Enabled())loot::missingSources.insert(s.producer);
        return {};
    }
    return {loot::EnemySlots(s.enemy,row->generation),s.slot};
}
inline void SelectKey(Binding& b){
    if(b.origin.family==Family::Personal){b.key={};return;}
    if(b.origin.family==Family::Unknown)return;
    const auto canonicalKey=SharedKey(b.origin);
    if(book.Host()&&canonicalKey.Valid()&&!book.Alias(b.legacy,canonicalKey)){b.key={};return;}
    const bool signedLoot=loot::catalog.Enabled()&&(book.World().start||canonicalKey.Valid());
    b.key=signedLoot?canonicalKey:b.legacy;
}
inline bool SameWorldItem(const Binding& b,const loot::Entry& e){
    return b.contents==e.contents&&b.pose.v==e.pose.v;
}
inline bool LootReady(const Binding& b){
    if(!loot::catalog.Enabled()||book.Host()||b.origin.family!=Family::World)return true;
    const auto* chosen=loot::catalog.Find(loot::Type::World,b.key);
    return chosen&&SameWorldItem(b,*chosen)&&book.History().size()>=loot::catalog.ReceiptFloor();
}

inline void SaveBox(Ptr p,const Key& key){
    if(!book.Host()||key.anchor.kind!=Kind::Container)return;
    loot::Contents c{};
    if(!ident::Read(p+0x720,c.item)||!ident::Read(p+0x728,c.art)||!ident::Read(p+0x730,c.amount))return;
    if(!Named(c.item)||c.amount<=0)c={};
    loot::catalog.Publish({loot::Type::Box,key,c});
}
inline void SaveOpenedBox(Ptr p,const Key& key){
    if(Opened(p)){std::lock_guard lock(mutex);SaveBox(p,key);}
}
inline void OpenStock(Ptr p,const void* actor,Id action,bool immediate,const Key& key){
    const auto prior=opening;opening={ident::BodyOf(p),key};
    __try{stockOpen(p,actor,action,immediate);}__finally{opening=prior;}
    const auto error=GetLastError();
    SaveOpenedBox(p,key);
    SetLastError(error);
}
inline bool RestoreBox(Ptr p,const loot::Contents& c){
    // Retail restores the saved tuple when +734 is set, then runs its own lid,
    // persistence, attachment and child-handle code, including an empty roll.
    __try{
        std::memcpy(reinterpret_cast<void*>(p+0x720),&c.item,8);
        std::memcpy(reinterpret_cast<void*>(p+0x728),&c.art,8);
        std::memcpy(reinterpret_cast<void*>(p+0x730),&c.amount,4);
        *reinterpret_cast<unsigned char*>(p+0x734)=1;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void RetireLoot(Body body){
    const auto p=ident::Resolve(body);if(!p)return;
    {std::lock_guard lock(mutex);if(!retiredLoot.emplace(body.entry,body.generation).second)return;}
    stockRetire(p);
}
inline void CleanupReplicas(){
    std::vector<Body> gone;
    {std::lock_guard lock(mutex);gone.swap(oldReplicas);}
    for(auto body:gone)if(auto p=ident::Resolve(body))stockRetire(p);
}
inline bool OpenShared(const Binding& target,Ptr p,const void* emptyActor){
    std::optional<loot::Contents> saved;
    {
        std::lock_guard lock(mutex);
        if(!book.Host()&&loot::catalog.Enabled()){
            const auto* row=loot::catalog.Find(loot::Type::Box,target.key);
            if(!row)return false;
            saved=row->contents;
        }
    }
    if(Opened(p)){
        if(!saved){std::lock_guard lock(mutex);SaveBox(p,target.key);return true;}
        Id item{},art{};int amount{};
        if(!ident::Read(p+0x720,item)||!ident::Read(p+0x728,art)||!ident::Read(p+0x730,amount))return false;
        if((item==saved->item&&art==saved->art&&amount==saved->amount)||(!Named(item)&&!saved->item))return true;
        if(auto child=ident::Handle(p+0x6e8);child){RetireLoot(child);return false;}
    }
    if(saved&&!RestoreBox(p,*saved))return false;
    OpenStock(p,emptyActor,openSymbol,false,target.key);
    return true;
}

// The retail raw spawn builds the same 0xf8 arguments and 0xc0 typed pickup
// descriptor on its stack. Preserve the local attachment and process fields.
struct SpawnArgs {std::array<std::byte,0xf8> bytes{};};
struct alignas(16) ItemInfo {std::array<std::byte,0xc0> bytes{};};
template<class B,class T> inline void At(B& b,unsigned offset,const T& v){std::memcpy(b.bytes.data()+offset,&v,sizeof(v));}
inline Ptr ChosenInit(InitFn stock,Ptr p,Ptr out,Ptr args,const loot::Contents& c){
    alignas(16) SpawnArgs frame;ItemInfo info;Ptr local{};
    if(!ident::Read(args,frame.bytes)||!ident::Read(args+0x28,local))return 0;
    if(local){Id tag{};if(!ident::Read(local,info.bytes)||!ident::Read(local,tag)||tag!=loot::Domain("ItemPickupSpawnInfo"))return 0;}
    else{
        At(info,0,loot::Domain("ItemPickupSpawnInfo"));At(info,0x18,loot::Scavenge);
        At(info,0x20,std::uint8_t{1});At(info,0x8c,1.f);
    }
    At(info,0x28,c.item);At(info,0x38,c.amount);At(info,0x3c,c.ammo);At(info,0x40,c.bundle);
    At(frame,0x28,reinterpret_cast<Ptr>(&info));
    // An explicit host item must also choose its own display asset. Ignore the
    // guest's old table-derived art; stock resolves missing art from that item.
    unsigned flags{};std::memcpy(&flags,frame.bytes.data()+0x60,4);At(frame,0x60,flags|4u);At(frame,0x78,c.art);
    return stock(p,out,reinterpret_cast<Ptr>(&frame));
}
inline Ptr NoWorldItem(Ptr out){
    struct Result {int status,padding;Id detail;};
    const Result value{0x0cf10002,0,0};
    std::memcpy(reinterpret_cast<void*>(out),&value,sizeof(value));return out;
}
inline Ptr InitWorld(InitFn stock,Birth& b,Ptr p,Ptr out,Ptr args){
    std::optional<loot::Contents> choice;
    {
        std::lock_guard lock(mutex);Align();
        Id localId=b.body.id;if(!localId)ident::Read(p+0xc0,localId);
        if(!materializing&&canceledIds.erase(localId))return NoWorldItem(out);
        const auto allocated=spawnedIds.find(localId);
        const auto* replay=materializing;
        if(!replay&&allocated!=spawnedIds.end())replay=loot::catalog.Find(loot::Type::World,allocated->second);
        if(replay){
            if(!activeRoom||book.Done(replay->key))return NoWorldItem(out);
            b.origin.family=Family::World;b.origin.shared=replay->key;b.origin.replica=true;choice=replay->contents;
        }else if(activeRoom){
            Classify(b);
            if(b.origin.family==Family::World&&(b.origin.authored.Valid()||b.anchor.spawner||native_join::ValidBody(b.pose))){
                PrepareKey(b);
                if(!book.Host()&&loot::catalog.Enabled()){
                    auto key=b.origin.shared;
                    const auto* row=loot::catalog.Find(loot::Type::World,key);
                    auto body=byKey.find(key);
                    if(!row||row->pose.v!=b.pose.v||book.History().size()<loot::catalog.ReceiptFloor()||book.Done(key)||spawningKeys.contains(key)||
                       (body!=byKey.end()&&ident::Resolve(body->second)))return NoWorldItem(out);
                    choice=row->contents;
                }
            }
        }
    }
    if(!choice)return stock(p,out,args);
    const auto result=ChosenInit(stock,p,out,args,*choice);
    return result?result:NoWorldItem(out);
}
using SpawnFn=Id*(__fastcall*)(Id*,Id,const void*,int,int,Id);
inline Id SpawnChosen(const loot::Entry& e){
    namespace loc=tw_player_locator::detail;
    alignas(16) native_join::Body pose=e.pose;loc::Parent parent{};loc::BoundFrame where{};
    const auto bind=reinterpret_cast<loc::InitParent>(image+tw_player_locator::ParentConstructor.rva);
    const auto frame=reinterpret_cast<loc::MakeFrame>(image+tw_player_locator::FrameConstructor.rva);
    Id id{};
    if(bind(&parent,nullptr)!=&parent||frame(&where,&pose,&parent)!=&where)return false;
    reinterpret_cast<SpawnFn>(image+retail::resource::spawnItem)(&id,e.contents.item,&where,e.contents.amount,e.contents.ammo,loot::Scavenge);
    return id;
}
inline Id (*spawnChosen)(const loot::Entry&)=SpawnChosen;
inline Id Materialize(const loot::Entry& e){
    const auto previous=materializing;materializing=&e;
    Id id{};__try{id=spawnChosen(e);}__finally{materializing=previous;}
    return id;
}
inline void AnswerSources(){
    for(auto it=loot::requestedSources.begin();it!=loot::requestedSources.end();){
        const auto key=*it;
        if(!loot::catalog.Find(loot::Type::Generation,key)&&generationLookup){
            if(const auto owner=loot::ReadProducer(key)){
                Id hostId{};
                const auto gen=generationLookup(owner.spawner,owner.occurrence,hostId);
                if(gen&&hostId)
                    loot::catalog.Publish({loot::Type::Generation,ProducerLife(owner,hostId,gen),{}, {},gen});
            }
        }
        if(loot::catalog.Find(loot::Type::Generation,key))it=loot::requestedSources.erase(it);
        else ++it;
    }
}
inline void ReconcileLoot(Id now){
    std::vector<std::pair<Key,Body>> replacements;
    std::vector<loot::Entry> create;
    Room room;Pair peers;
    {
        std::lock_guard lock(mutex);Align();
        if(!activeRoom||now<nextLootFrame)return;
        nextLootFrame=now+100;room=book.World();peers=book.Peers();
        bool refresh=rebindLoot||modernBound!=loot::catalog.Enabled();
        rebindLoot=false;modernBound=loot::catalog.Enabled();
        if(book.Host()&&modernBound)AnswerSources();
        const auto& rows=loot::catalog.Rows();
        while(lootCursor<rows.size()){
            const auto& e=rows[lootCursor++];
            if(e.type==loot::Type::Generation)refresh=true;
            if(!book.Host()&&e.type==loot::Type::World)worldWork.insert(e.key);
        }
        if(refresh){
            byKey.clear();
            for(auto& [handle,b]:byHandle){
                if(b.origin.family==Family::Personal)continue;
                SelectKey(b);
                if(!b.key.Valid()){rebindLoot=true;continue;}
                if(auto it=byKey.find(b.key);it==byKey.end()||!ident::Resolve(it->second)||ident::Resolve(b.body))
                    byKey[b.key]=b.body;
                if(book.Done(b.key))toApply.insert(b.key);
                if(!book.Host()&&b.origin.family==Family::World)worldWork.insert(b.key);
            }
        }
        if(book.Host()||!modernBound||!book.Online()||book.History().size()<loot::catalog.ReceiptFloor())return;
        for(auto it=worldWork.begin();it!=worldWork.end();){
            const auto key=*it;
            const auto* choice=loot::catalog.Find(loot::Type::World,key);
            auto local=byKey.find(key);Binding* b=nullptr;
            if(local!=byKey.end()&&ident::Resolve(local->second)){
                auto found=byHandle.find(local->second.entry);
                if(found!=byHandle.end()&&found->second.body==local->second)b=&found->second;
            }
            if(book.Done(key)||(choice&&b&&SameWorldItem(*b,*choice))){it=worldWork.erase(it);continue;}
            if(b)replacements.emplace_back(key,b->body);
            else if(choice&&!spawningKeys.contains(key)&&create.size()<4)create.push_back(*choice);
            if(!choice&&!b)it=worldWork.erase(it);else ++it;
        }
    }
    for(const auto& [key,body]:replacements){
        {std::lock_guard lock(mutex);if(!activeRoom||room!=book.World()||peers!=book.Peers()||book.Done(key))continue;}
        RetireLoot(body);
    }
    for(const auto& e:create){
        {std::lock_guard lock(mutex);if(!activeRoom||room!=book.World()||peers!=book.Peers()||book.Done(e.key))continue;}
        if(const auto id=Materialize(e)){
            {std::lock_guard lock(mutex);
             if(room!=book.World()||peers!=book.Peers()){canceledIds.insert(id);continue;}
             canceledIds.erase(id);
             spawnedIds[id]=e.key;spawningKeys.insert(e.key);}
            Discover(0);
        }
    }
}
