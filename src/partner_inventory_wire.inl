// Included after the shared body and prop codec.
inline void WriteBagJoint(std::uint8_t*& dest,const BagJoint& row){
    const auto q=Pack(row.rotation);std::memcpy(dest,&q,4);dest+=4;
    for(float p:row.position){const auto mm=static_cast<std::int16_t>(std::lround(p*1000));std::memcpy(dest,&mm,2);dest+=2;}
}
inline bool ReadBagJoint(std::span<const std::uint8_t>& data,BagJoint& row){
    if(data.size()<10)return false;
    std::uint32_t q{};std::memcpy(&q,data.data(),4);data=data.subspan(4);
    if(!Unpack(q,row.rotation))return false;
    for(float& p:row.position){std::int16_t mm{};std::memcpy(&mm,data.data(),2);p=float(mm)*.001f;data=data.subspan(2);}
    return JointValid(row);
}
inline void WriteInventory(std::uint8_t* dest,const Inventory& v){
    const bool body=Acting(v.phase)&&Valid(v.body);
    const bool bag=Art(v.bag.art);
    *dest++=static_cast<std::uint8_t>(static_cast<unsigned>(v.phase)|(body?8:0)|(bag?16:0)|(bag&&Track(v.bag)?32:0));
    const auto count=static_cast<std::uint8_t>(Acting(v.phase)&&bag&&v.bag.off&&MeshValid(v.mesh)?v.mesh.count:0);
    *dest++=count;
    const auto grip=static_cast<std::uint8_t>(body&&GripValid(v.body.grip)?v.body.grip.mask:0);
    *dest++=grip;
    if(body){std::memcpy(dest,&v.body.rig,4);std::memcpy(dest+4,&v.body.hierarchy,4);dest+=8;}
    Frame frame{};if(body)frame.pose=v.body;frame.bag=v.bag;
    Write(dest,frame);
    dest+=Size(frame);
    for(unsigned i=0;i<GripBones.size();++i)if(grip&(1u<<i))WriteBagJoint(dest,v.body.grip.joints[i]);
    if(!count)return;
    std::memcpy(dest,&v.mesh.rig,4);std::memcpy(dest+4,&v.mesh.hierarchy,4);std::memcpy(dest+8,&v.mesh.names,8);dest+=16;
    for(unsigned i=0;i<count;++i)WriteBagJoint(dest,v.mesh.joints[i]);
}
inline bool ReadInventory(std::span<const std::uint8_t> bytes,Inventory& v){
    if(bytes.size()<3||InventoryShape(bytes.front(),bytes[1],bytes[2])!=bytes.size())return false;
    const auto meta=bytes.front(),count=bytes[1],grip=bytes[2];bytes=bytes.subspan(3);partner_head::Pose identity{};
    if(meta&8){
        std::memcpy(&identity.skeleton,bytes.data(),4);std::memcpy(&identity.hierarchy,bytes.data()+4,4);
        if(!identity.skeleton||!identity.hierarchy)return false;
        bytes=bytes.subspan(8);
    }
    const auto extra=GripBytes(grip)+(count?16u+10u*count:0u);
    Frame decoded{};if(!Read(bytes.first(bytes.size()-extra),identity,decoded))return false;
    if(bool(meta&8)!=Valid(decoded.pose)||bool(meta&16)!=Art(decoded.bag.art)||bool(meta&32)!=Track(decoded.bag))return false;
    v={static_cast<InventoryPhase>(meta&7),decoded.pose,decoded.bag};
    if(!Coherent(v.phase,v.bag))return false;
    bytes=bytes.last(extra);v.body.grip.mask=grip;
    for(unsigned i=0;i<GripBones.size();++i)if((grip&(1u<<i))&&!ReadBagJoint(bytes,v.body.grip.joints[i]))return false;
    if(!count)return true;
    if(!v.bag.off)return false;
    std::memcpy(&v.mesh.rig,bytes.data(),4);std::memcpy(&v.mesh.hierarchy,bytes.data()+4,4);std::memcpy(&v.mesh.names,bytes.data()+8,8);
    v.mesh.count=count;bytes=bytes.subspan(16);
    for(unsigned i=0;i<count;++i)if(!ReadBagJoint(bytes,v.mesh.joints[i]))return false;
    return MeshValid(v.mesh);
}
