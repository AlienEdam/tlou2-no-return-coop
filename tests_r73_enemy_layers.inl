#pragma once
// Exercise the received native animation job with the enemy's actual local table layout.
namespace r73_enemy_layers {
using namespace r58_twin_native;
using r23_native_face_fixture::Clip;
using r23_native_face_fixture::Tables;
using r23_native_face_fixture::TableLookup;

enum class Scene { Layer, Base, Global, WrongGlobal, WrongBase, WrongSource, WrongHierarchy, Missing, OtherSkin, LocallyOwned };
struct Choice {const char* name;Scene scene;};
inline constexpr std::array cases{
    Choice{"layerOnly",Scene::Layer}, Choice{"baseOnly",Scene::Base}, Choice{"globalOnly",Scene::Global},
    Choice{"wrongGlobalThenLayer",Scene::WrongGlobal}, Choice{"wrongBaseThenLayer",Scene::WrongBase},
    Choice{"otherClipSource",Scene::WrongSource}, Choice{"otherClipHierarchy",Scene::WrongHierarchy},
    Choice{"missingAsset",Scene::Missing}, Choice{"differentSkin",Scene::OtherSkin}, Choice{"localFight",Scene::LocallyOwned}
};
std::string Evaluate(const cmd::Record& packet){
    const auto beforeEngine=nr_player_assets::engine;
    nr_player_assets::engine.lookup=TableLookup;
    Tables tables;tables.Bind(actor);
    Clip good,wrong;
    good.SetTo(99,LocalSkin,7,64);
    std::string result="{";
    for(const auto& [name,scene]:cases){
        // Retire the previous binding and its last-good frame before starting the next scene.
        cmd::SetActors({},false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
        ++mapped.key.scope;mapped.ownedHere=false;mapped.room={71,72,1,1,1};
        SetRig(LocalSkin,scene==Scene::OtherSkin?OtherSkin:LocalSkin,scene==Scene::OtherSkin);
        wrong.SetTo(99,scene==Scene::WrongSource?OtherSkin:LocalSkin,scene==Scene::WrongSource?7:18,64);
        const bool hasLayer=scene==Scene::Layer||scene==Scene::WrongGlobal||scene==Scene::WrongBase||
            scene==Scene::OtherSkin||scene==Scene::LocallyOwned;
        tables.baseTable.clip=scene==Scene::Base?good.Ptr():
            (scene==Scene::WrongBase||scene==Scene::WrongSource||scene==Scene::WrongHierarchy)?wrong.Ptr():0;
        tables.faceTable.clip=hasLayer?good.Ptr():0;
        cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
        const auto now=nr_replay::NowUs();
        for(unsigned i=0;i<3;++i){
            root::Pose pose{};pose.position[0]=2.f+i;
            const auto ago=(3-i)*Step;
            Require(root::Push(mapped.key,i+1,packet.captureUs+i*Step,pose,Count()-ago/1000,now-ago),"warm the ordinary enemy clock");
        }
        const auto expected=scene==Scene::OtherSkin?cmd::Arrival::Refused:cmd::Arrival::Stored;
        Require(cmd::ReceiveAuthenticated(mapped.key.scope,packet,{},Count())==expected,"the ordinary receiver validates the sender body at ingest");
        if(scene==Scene::LocallyOwned){
            mapped.ownedHere=true;cmd::SetActors(std::span(&mapped,1),false,mapped.key.scope,Count());
        }
        cmd::Refresh(mapped.key.scope,Count());
        const auto lookup=[&](std::uint32_t source,std::uint64_t clip)->std::uintptr_t{
            Require(source==LocalSkin&&clip==99,"job carries original source and clip identifier");
            return scene==Scene::Global?good.Ptr():scene==Scene::WrongGlobal?wrong.Ptr():0;
        };
        std::array<std::uint32_t,128> words{};Job job{Address(words)};
        auto skel=Address(actor.skel);const auto called=stockCalls;
        Require(nr_census::BuildJob(Address(actor.control),Address(skel),Address(job),lookup)!=0,"complete a guest drawing job");
        std::uintptr_t selected{};std::memcpy(&selected,words.data()+4,sizeof(selected));
        const char* choice="other";
        if(stockCalls==called+1&&job.cursor==10&&selected==Address(actor.clip)&&nr_replay::F(words[7])==41.f)choice="native";
        else if(stockCalls==called&&job.cursor==10&&nr_replay::F(words[7])==2.f)
            choice=selected==good.Ptr()?"host":selected==wrong.Ptr()?"hostAcrossHierarchy":"other";
        else if(stockCalls==called&&job.cursor==6&&nr_census::CmdOp(words[2])==nr_census::OpEmpty&&words[3]==0)choice="empty";
        if(result.size()>1)result+=",";
        result+="\""+std::string(name)+"\":\""+choice+"\"";
    }
    cmd::SetActors({},false,mapped.key.scope,Count());cmd::Refresh(mapped.key.scope,Count());
    Set(actor.control,0x20,0u);Set(actor.control,0x28,std::uintptr_t{});
    nr_player_assets::engine=beforeEngine;
    return result+"}";
}
}
