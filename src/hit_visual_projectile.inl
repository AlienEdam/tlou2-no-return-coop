// Included in player_shot_surface beside the verified physical projectile hooks.
using BulletVictimFn=void(__fastcall*)(Ptr,Ptr,Ptr,unsigned char);
using SubmitRayFn=Ptr(__fastcall*)(Ptr,Ptr,unsigned,Ptr);
inline BulletVictimFn bulletVictim{};
inline SubmitRayFn submitRay{};
inline void __fastcall BulletVictimHook(Ptr projectile,Ptr victim,Ptr attack,unsigned char flags){
    hit_visuals::Attack frame{projectile,attack,victim};
    auto* prior=hit_visuals::bullet.Set(&frame);
    __try{bulletVictim(projectile,victim,attack,flags);}
    __finally{hit_visuals::bullet.Set(prior);}
}
inline enemy_wound_surface::Source PelletSource(Ptr projectile,const Quad* point,Id parent,Id now){
    if(!hit_visuals::available||!parent||unsigned(parent)>UINT16_MAX)return {};
    const auto room=hit_visuals::channel.Current(now);if(!room.generation)return {};
    // The fifth argument holds the collision transform key. Retail checks its table
    // generation and resolves the owning actor before copying its handle to the query.
    Ptr transform{},actor{};unsigned generation{};Id gun{};hit_visuals::Vec xyz{};
    if(!id::Read(image+0x8f0b080+sizeof(Ptr)*unsigned(parent),transform)||!transform||
       !id::Read(transform+0x40,generation)||generation!=unsigned(parent>>32)||!id::Read(transform+0x68,actor)||
       !id::Read(projectile+0xb0,gun)||!Firearm(gun)||!id::Read(reinterpret_cast<Ptr>(point),xyz))return {};
    const auto shooter=enemy_wound_actor::ResolveHandle(projectile),victim=id::BodyOf(actor);
    const auto local=enemy_wound_actor::ResolveHandle(image+0x41227b0),remote=enemy_wound_actor::ResolveHandle(image+0x41227c0);
    if(!shooter||!victim||victim==local||victim==remote||shooter!=local||id::Resolve(victim)!=actor)return {};
    const auto ticket=hit_visuals::owner.Pellet({enemy_wounds::Scope(room.link),shooter,victim,gun,xyz,projectile,room.link.host},now,hit_visuals::skin::JointName(image,actor,transform));
    return ticket?enemy_wound_surface::Source{id::Resolve(shooter),actor,gun,0,0,0,false,0,ticket}:enemy_wound_surface::Source{};
}
inline Ptr __fastcall SubmitRayHook(Ptr request,Ptr file,unsigned line,Ptr label){
    const auto incoming=GetLastError();const auto* ticket=hit_visuals::pellet.Get();
    if(ticket&&*ticket&&reinterpret_cast<Ptr>(_ReturnAddress())==image+0x11a2b97){
        Ptr callback{},context{};hit_visuals::QueryKey key{};
        if(id::Read(request+0x128,callback)&&callback==image+0x11a4870&&
           id::Read(request+0x130,context)&&id::Read(context,key)){
            hit_visuals::owner.Query(*ticket,false);hit_visuals::queries.Submitted(key,*ticket,GetTickCount64());}
    }
    SetLastError(incoming);return submitRay(request,file,line,label);
}
