// Named pose rows emitted by the actual ProcessBackpack, including its lid
// and straps. A request may affect only this peer's bound, same-look object.
struct MeshView {
    Ptr prop{},group{},rows{},asset{},table{},hier{};
    std::uint32_t generation{},rig{},hierarchy{},named{},raw{};std::uint64_t look{};
    bool operator==(const MeshView&)const=default;
};
inline MeshView MeshOf(const Binding& v){
    MeshView m{};m.prop=v.prop;m.generation=v.propHandle.generation;m.look=v.art;Ptr current{};
    if(!m.prop||!mem::Read(m.prop+0x1c0,m.group)||!m.group||!mem::Read(m.group+0xe0,m.rows)||!m.rows||
       !mem::Read(m.group+0x28,m.asset)||!m.asset||!mem::Read(m.asset+0x34,m.rig)||!m.rig||
       !mem::Read(m.asset+0x50,m.hier)||!m.hier||!mem::Read(m.group+0xd8,current)||current!=m.hier||
       !mem::Read(m.hier+4,m.hierarchy)||!m.hierarchy||!mem::Read(m.asset+0x68,m.table)||!m.table||
       !mem::Read(m.asset+0x44,m.named))return {};
    std::uint16_t raw{};if(!mem::Read(m.hier+0x10,raw))return {};
    m.raw=raw;
    if(!m.named||m.named>512||m.raw<m.named||m.raw>4096)return {};
    return m;
}
struct MeshMap {
    MeshView key{};
    std::uint64_t signature{};
    std::array<std::uint16_t,partner_hideout::MaxBagJoints> rows{};
    std::uint8_t count{};
};
inline const MeshMap* NamedMesh(const MeshView& m){
    if(!m.rows)return nullptr;
    static thread_local std::array<MeshMap,2> maps{};
    static thread_local unsigned next{};
    for(const auto& entry:maps)if(entry.key==m&&entry.count)return &entry;
    auto& map=maps[next++%maps.size()];map={};map.key=m;
    std::array<std::array<std::uint64_t,2>,512> names{};
    if(!mem::ReadBytes(m.table,names.data(),16*m.named))return nullptr;
    auto hash=0xcbf29ce484222325ULL;unsigned lid=UINT_MAX;
    for(unsigned i=0;i<m.named;++i){
        const auto name=names[i][0];if(name==partner_hideout::Sid("lid_a"))lid=i;
        hash=(hash^name)*0x100000001b3ULL;
        if(name&&map.count<map.rows.size())map.rows[map.count++]=static_cast<std::uint16_t>(i);
    }
    if(lid!=UINT_MAX&&map.count==map.rows.size()&&lid>map.rows.back())map.rows.back()=static_cast<std::uint16_t>(lid);
    map.signature=hash;return map.count?&map:nullptr;
}
inline partner_hideout::BagMesh CaptureMesh(const Binding& v){
    partner_hideout::BagMesh result{};
    const auto view=MeshOf(v);const auto* map=NamedMesh(view);
    if(!map)return {};
    result={view.rig,view.hierarchy,map->signature,map->count};
    for(unsigned i=0;i<map->count;++i){
        const auto row=view.rows+48ull*map->rows[i];auto& value=result.joints[i];
        if(!mem::Read(row+16,value.rotation)||!mem::Read(row+32,value.position))return {};
    }
    if(!partner_hideout::MeshValid(result)||MeshOf(v)!=view)return {};
    return result;
}
template<class Current> bool DisplayMesh(const Binding& v,const partner_hideout::BagMesh& desired,Current current){
    if(!partner_hideout::MeshValid(desired)||!current())return false;
    const auto view=MeshOf(v);const auto* map=NamedMesh(view);
    if(!map||map->signature!=desired.names||map->count!=desired.count||view.rig!=desired.rig||view.hierarchy!=desired.hierarchy||
       MeshOf(v)!=view||!current())return false;
    for(unsigned i=0;i<map->count;++i){
        const auto row=view.rows+48ull*map->rows[i];const auto& value=desired.joints[i];
        if(!mem::Write(row+16,value.rotation)||!mem::Write(row+32,value.position))return false;
    }
    return true;
}
inline void ObserveInventory(Handle owner,partner_hideout::Inventory& v,std::uint64_t* selected=nullptr){
    ++ownerPhases[static_cast<unsigned>(v.phase)];
    if(drawTrackPeer.load(std::memory_order_acquire))CaptureDraw(owner,v,selected);
    if(!partner_hideout::Acting(v.phase))return;
    if(partner_hideout::Valid(v.body))++inventorySamples;
    if(!v.bag.off||!v.bag.art)return;
    if(partner_hideout::Track(v.bag))++ownerRootRead;else ++ownerRootMiss;
    if(v.track.enabled)return;
    const auto binding=Bound(owner);
    if(!Same(mem::Seat(0),owner)||!binding.prop||binding.art!=v.bag.art||!binding.active||!binding.visible)return;
    const auto mesh=CaptureMesh(binding);
    if(mesh.count&&SameInstance(binding,Bound(owner))){v.mesh=mesh;++propMeshCaptured;}
}
