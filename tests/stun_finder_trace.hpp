#pragma once
#include "../src/stun_finder_trace.hpp"

namespace stun_finder_tests {
extern "C" int NrTestFinderEarly(void(*)(),std::uint64_t,std::uint64_t,unsigned);
extern "C" void NrTestFinderReturn();
inline void EarlyExits(){
    namespace trace=standalone::stun_finder;
    Check(trace::passes.Prepare(),"finder fiber scope");
    const auto previous=trace::NrFinderEarlyCheck;
    trace::NrFinderEarlyCheck=&trace::RecordEarly;
    for(unsigned i=0;i<trace::EarlySites.size();++i){
        const auto continuation=trace::NrFinderEarlyStock[i];
        trace::NrFinderEarlyStock[i]=reinterpret_cast<void*>(&NrTestFinderReturn);
        for(unsigned input:{0u,1u}){
            trace::Pass pass{123};
            auto sample=[&]{
                Check(NrTestFinderEarly(trace::EarlyDispatch[i],124,0,input)==(input==0),"unrelated controller keeps stock flags");
                Check(pass.early==trace::EarlyExit::None,"unrelated controller excluded");
                Check(NrTestFinderEarly(trace::EarlyDispatch[i],123,0,input)==(input==0),"finder continuation keeps stock flags");
            };
            trace::passes.Within(&pass,[](void* p){(*static_cast<decltype(sample)*>(p))();},&sample);
            const bool taken=i<2?input!=0:input==0;
            Check(static_cast<unsigned>(pass.early)==(taken?i+1:0),"only the taken refusal is recorded");
            std::ostringstream out;trace::WritePass(out,pass);
            Check(out.str().find(trace::EarlyNames[taken?i+1:0])!=std::string::npos,"finder refusal exported");
        }
        trace::NrFinderEarlyStock[i]=continuation;
    }
    trace::NrFinderEarlyCheck=previous;
    std::puts("PASS r436 physical finder reports its first early exit and preserves stock branch flags");
}
// Replay the archived selection with every early exit compatible with that
// sample. The stock condition reads ZF directly. The traced path goes through
// the production adapter and its continuation, just as the unit fixture does.
inline void Archive(const char* path){
    namespace trace=standalone::stun_finder;
    Check(trace::passes.Prepare(),"archive finder scope");
    trace::NrFinderEarlyCheck=&trace::RecordEarly;
    for(auto& slot:trace::NrFinderEarlyStock)slot=reinterpret_cast<void*>(&NrTestFinderReturn);
    std::ifstream in(path);
    Check(in.good(),"open finder archive fixture");
    std::string seat;
    trace::Id tick{},target{},candidate{};
    unsigned generation{},candidateGeneration{},options{},edgeCode{};
    while(in>>seat>>tick>>target>>generation>>candidate>>candidateGeneration>>options>>edgeCode){
        const bool option=target&&candidate==target&&candidateGeneration==generation&&(options&0x10u);
        const unsigned count=static_cast<unsigned>(trace::EarlySites.size());
        Check(edgeCode<=count+1,"unknown archived finder edge");
        const unsigned first=edgeCode>=2?edgeCode-2:(edgeCode?0:count);
        const unsigned last=edgeCode==1?count-1:first;
        for(unsigned stop=first;stop<=last;++stop){
            trace::Pass pass{123};
            bool baseline=true,observed=true;
            auto simulate=[&]{
                for(unsigned i=0;i<count&&observed;++i){
                    const bool nonzero=(i==stop)==(i<2);
                    const bool zeroAfter=NrTestFinderEarly(trace::EarlyDispatch[i],pass.controller,0,nonzero)!=0;
                    if(i<2?nonzero:!nonzero)baseline=false;
                    if(i<2?!zeroAfter:zeroAfter)observed=false;
                }
            };
            trace::passes.Within(&pass,[](void* p){(*static_cast<decltype(simulate)*>(p))();},&simulate);
            Check(baseline==observed,"archived finder branch preserved");
            Check(static_cast<unsigned>(pass.early)==(stop==count?0:stop+1),"archived path records its actual exit");
            std::cout<<seat<<' '<<tick<<' '<<target<<' '<<stop<<' '<<(baseline&&option)<<' '<<(observed&&option)<<'\n';
        }
    }
    Check(in.eof(),"invalid finder press fixture");
}
extern "C" void NrTestQueryHandle(void(*)(),std::uint64_t,std::uint64_t,unsigned);
extern "C" void NrTestQueryResume();
inline void LookupDetail(){
    namespace t=standalone::stun_finder;
    using Detail=t::LookupDetail;
    const auto query=t::NrFinderQueryCheck;
    const auto early=t::NrFinderEarlyCheck;
    const auto oldQuery=t::NrFinderQueryStock,oldExit=t::NrFinderEarlyStock[3];
    t::NrFinderQueryCheck=&t::RecordQuery;t::NrFinderEarlyCheck=&t::RecordEarly;
    t::NrFinderQueryStock=reinterpret_cast<void*>(&NrTestQueryResume);
    t::NrFinderEarlyStock[3]=reinterpret_cast<void*>(&NrTestFinderReturn);
    struct Case {bool visited;unsigned slot,generation,raw;Detail expected;};
    for(auto c:{Case{false,0,0,0,Detail::NoQueryHandleRead},Case{true,0,7,0,Detail::NoSlot},
                Case{true,1,0,0,Detail::NoGeneration},Case{true,1,7,0,Detail::Unresolved},
                Case{false,0,0,1,Detail::TypeFilter},Case{true,1,7,1,Detail::TypeFilter}}){
        t::Pass pass{123};
        auto run=[&]{
            NrTestQueryHandle(t::NrFinderQueryDispatch,124,1,9);
            Check(!pass.queryHandleRead,"unrelated controller cannot supply a search result");
            if(c.visited)NrTestQueryHandle(t::NrFinderQueryDispatch,123,c.slot,c.generation);
            Check(NrTestFinderEarly(t::EarlyDispatch[3],123,c.raw,0)==1,"lookup observer preserves the empty branch");
        };
        t::passes.Within(&pass,[](void* p){(*static_cast<decltype(run)*>(p))();},&run);
        Check(pass.lookup==c.expected&&pass.queryHandleGeneration==c.generation,"finder lookup detail from native operands");
        std::ostringstream json;t::WritePass(json,pass);
        Check(json.str().find(t::LookupNames[static_cast<unsigned>(c.expected)])!=std::string::npos,"lookup detail exported");
    }
    t::Pass unobserved{123};unobserved.valuesOnly=true;unobserved.queryUnavailable=true;
    t::passes.Within(&unobserved,[](void*){t::RecordEarly(123,3,0);},nullptr);
    std::ostringstream missing;t::WritePass(missing,unobserved);
    Check(unobserved.lookup==Detail::Unmeasured&&missing.str().find("\"handleRead\":null,\"slotTag\":null")!=std::string::npos&&
          missing.str().find("\"finderQueryHandleGeneration\":null")!=std::string::npos,"disabled query is unknown, not empty");
    std::puts("PASS r731 unobserved selector handle remains unknown after an empty lookup");
    t::NrFinderQueryCheck=query;t::NrFinderEarlyCheck=early;
    t::NrFinderQueryStock=oldQuery;t::NrFinderEarlyStock[3]=oldExit;
    std::puts("PASS r444 physical target lookup separates empty search handles from object type refusals");
}
// Replay delivery and natural timeout at the recorded seat-local times. The old
// recorder omitted the raw mask, so exercise every one-bit retail stun class.
inline void NativeArchive(const char* path){
    using namespace standalone::clicker_reaction;
    std::ifstream in(path);Check(in.good(),"open signed stun archive");
    unsigned host{},ordinal{},sourceGen{},localGen{},wound{},index{},count{},solo{};
    Id tick{},receipt{},began{},closed{},observed{},onset{},frame{},clip{},actor{},recipe{},boot1{},boot2{};
    float phase{};
    while(in>>host>>ordinal>>tick>>receipt>>began>>closed>>observed>>onset>>frame>>clip>>actor>>recipe>>
          boot1>>boot2>>sourceGen>>localGen>>wound>>index>>count>>solo>>phase){
        Key k{{boot1,boot2,1,1},{recipe,1,actor,actor},wound,!host};
        Witness w{clip,onset,observed,frame,0,sourceGen,index,count,UINT32_MAX,phase};
        w.copyNumber=1;w.nativeStun=2;Check(DirectionalStun(clip)&&closed>began&&began>=receipt,"recorded directional wound window");
        unsigned exercised{},active{};
        for(unsigned bit=1;bit<=NativeWindow::mask;bit<<=1){
            if(!(bit&NativeWindow::mask))continue;
            // Use the recorded visual window as a scenario. The owner deadline was never captured.
            w.window={bit,static_cast<unsigned>(closed-receipt)};
            encounter_join::Digest key{};Key id{};Witness peer{};
            const auto bytes=Encode(key,k,w,true,observed);
            Check(Decode(key,bytes,id,peer,true),"archive signed request decoded");
            auto replayLedger=std::make_unique<Ledger>();
            replayLedger->Peer(id,peer,receipt);
            replayLedger->Wound(id,host!=0,84,localGen,108,{},UINT32_MAX,began,true);
            replayLedger->Settled(id,true);
            Id deadline{};unsigned requests{};
            replayLedger->Present(k.scope,began,[&](const Row& row){
                auto play=row.playback;
                ApplyNativeStun(row,play,began,0,[&]{return ControlRead{solo?standalone::clicker_reaction::Control::Solo:standalone::clicker_reaction::Control::Free};},
                    [&](NativeWindow native){
                        Check(replayLedger->ReserveNative(row)&&native.flags==bit,"archive native request once for matching life");
                        ++requests;deadline=began+native.milliseconds;play.nativeRequested=true;
                    });
                return play;
            });
            Check(requests==1&&deadline==closed,"projection limited to the supplied owner duration");
            ++exercised;active+=tick<deadline;
        }
        std::cout<<ordinal<<' '<<exercised<<' '<<active<<'\n';
    }
    Check(in.eof(),"malformed signed stun archive");
}
inline void SignedNativeWindow(){
    using namespace standalone::clicker_reaction;
    const standalone::hits::Scope scope{4441,4442,1,1};
    const standalone::hits::Target target{8646814886783720135ULL,1,101,201};
    encounter_join::Digest secret{};
    Witness w{stunClips[0],100,125,10240,0,17,2,3,UINT32_MAX,.25f};
    w.copyNumber=1;w.nativeStun=2;w.window={0x200,5000};
    for(bool fromHost:{false,true}){
        Key key{scope,target,33,fromHost},id{};Witness decoded{};
        auto bytes=Encode(secret,key,w,true,225);
        Check(!Decode(secret,bytes,id,decoded)&&Decode(secret,bytes,id,decoded,true)&&id==key&&
              decoded.window.flags==w.window.flags&&decoded.window.milliseconds==4900,"signed owner flags and retry age");
        bytes[136]^=1;Check(!Decode(secret,bytes,id,decoded,true),"altered native flags rejected");
        const auto legacy=Encode(secret,key,w,false,225);
        Check(Decode(secret,legacy,id,decoded)&&!decoded.window.Valid(),"legacy wound retains its original format");
        auto rows=std::make_unique<Ledger>();
        Row row{};row.key=key;row.host=!fromHost;row.peer=w;row.peerAt=500;row.settledBullet=true;
        Check(RemainingStun(row,530,14.5f).milliseconds==4955,"receiver subtracts queue time and one-way transit");
        row.host=fromHost;Check(!RemainingStun(row,530,0).Valid(),"own shot keeps its stock state");
        row.host=!fromHost;row.peer.endTick=531;Check(!RemainingStun(row,531,0).Valid(),"signed exit closes admission");
        row.peer.endTick=0;row.superseded=true;Check(!RemainingStun(row,530,0).Valid(),"superseding wound closes admission");
        row.superseded=false;Check(!RemainingStun(row,650,0).Valid(),"late start rejected");
        rows->Wound(key,!fromHost,87,17,99,{},UINT32_MAX,480,true);rows->Peer(key,w,500);
        rows->Settled(key,true);row.slot=87;row.body=99;row.local.generation=18;
        Check(!rows->ReserveNative(row),"rebound generation rejected");
        row.local.generation=17;
        Check(rows->ReserveNative(row)&&!rows->ReserveNative(row),"one native request per signed life and wound");
        std::array<HostWoundTarget,128> targets{};
        Check(rows->HostPressTargets(scope,540,targets)==unsigned(!fromHost),"only the authoritative receiver samples partner wounds");
        if(!fromHost){
            Check(targets[0].serial==33&&targets[0].generation==17&&targets[0].target==target&&targets[0].body==99,
                  "host press is joined to the exact wound and local generation");
            auto other=scope;++other.encounter;
            Check(rows->HostPressTargets(other,540,targets)==0u&&rows->HostPressTargets(scope,5500,targets)==0u,
                  "different room and expired window excluded");
            rows->Present(scope,540,[](const Row& active){
                auto play=active.playback;
                play.stunReceipt={"stock returned false",540,{0x200,4960}};
                return play;
            });
            auto end=w;++end.copyNumber;end.endTick=620;end.window={};rows->Peer(key,end,620);
            Check(rows->HostPressTargets(scope,621,targets)==0u,"signed END releases press attribution");
            const auto evidence=rows->Json();
            Check(evidence.find("\"nativeStunResult\":\"stock returned false\"")!=std::string::npos&&
                  evidence.find("\"nativeRequestMs\":4960")!=std::string::npos,"END retains the actual request outcome and duration");
        }
    }
    std::puts("PASS r462 host wound presses retain the requested stun window and stock result");
    std::puts("PASS signed native wound stun preserves owner flags, lifetime and strike authority on both seats");
}
inline void Run(){
    SignedNativeWindow();
    EarlyExits();
    LookupDetail();
    namespace state=standalone::r20_awareness;
    namespace trace=standalone::stun_finder;
    using Pair=r15_awareness_fixture::EngagementPair;
    std::array<state::Authority::StunnedCopy,state::Capacity> copies{};
    for(auto recipe:{8646814886783720135ULL,301ULL}){
        auto pair=std::make_unique<Pair>();
        pair->guest.target.spawner=pair->host.target.spawner=recipe;
        const auto guest=Pair::Link(false,Pair::G+1);
        pair->p1.authority.ObserveHost(Pair::Link(true,Pair::H),Pair::HostScope,Pair::HostSlot,
            pair->host,Pair::H,false,{},0,state::Stun::Active);
        pair->Read(Pair::G);pair->Round(Pair::H,Pair::G);pair->Round(Pair::H+1,Pair::G+1);
        auto& auth=pair->p2.authority;
        Check(auth.TryStunnedCopies(guest,Pair::GuestScope,Pair::G+1,copies)==1u&&
              copies[0].binding==pair->guest&&copies[0].revision==auth.Revision(Pair::GuestSlot),
              "fresh signed life enters unbound press observation");
        auto other=guest;++other.encounter;
        Check(!auth.TryStunnedCopies(other,Pair::GuestScope,Pair::G+1,copies),"other encounter excluded");
        const auto expiry=copies[0].until;
        Check(auth.TryStunnedCopies(Pair::Link(false,expiry),Pair::GuestScope,expiry,copies)==0u,"expired stun excluded");
        pair->p1.authority.UpdateHostStun(Pair::Link(true,Pair::H+8),Pair::HostScope,Pair::HostSlot,pair->host,Pair::H+8,state::Stun::Clear);
        pair->Deliver(pair->Send(true,Pair::H+8),false,Pair::G+8);
        Check(auth.TryStunnedCopies(guest,Pair::GuestScope,Pair::G+8,copies)==0u,"cleared occurrence excluded");
    }
    native_join::Body player{},target{};player.v[7]=1.f;target.v[2]=2.f;
    Check(trace::RootFacing(player,target)==1.f,"press-time forward direction");
    target.v[2]=-2.f;Check(trace::RootFacing(player,target)==-1.f,"press-time target behind player");
    target.v[2]=0.f;Check(!trace::RootFacing(player,target),"coincident roots have no direction");
    trace::Pass p{123};
    p.facing={{},2.0f,1.0f,true};
    std::ostringstream out;trace::WritePass(out,p);
    Check(out.str().find("\"rejected\":1")!=std::string::npos&&
          out.str().find("\"finderRangeMeters\":null")!=std::string::npos,"direction rejection preserves unvisited range");
    p.range={{},1.2f,1.2f,true};p.nativeWindow=0;p.stockFact=1;std::ostringstream r;
    trace::WritePass(r,p);
    Check(r.str().find("\"rejected\":0")!=std::string::npos&&r.str().find("\"finderNativeStunAndTiming\":0")!=std::string::npos,
          "range equality passes with independently observed native and fact inputs");
    standalone::clicker_strike_choice::Journal journal;
    journal.Target({7,123,400,4,71,3,0,true,p});
    journal.Target({7,123,416,5,71,3,0,true,p});
    journal.Target({7,123,448,7,71,3,0,true,p});
    Check(journal.Json().find("\"physicalFinderSpanTotal\":2")!=std::string::npos&&
          journal.Json().find("\"firstFrame\":4,\"lastFrame\":5")!=std::string::npos,
          "shooter finder retained without a press and a missing frame splits the span");
    journal.Press({},7,123,449,7,false);
    Check(journal.Json().find("\"finderNativeStunAndTiming\":0")!=std::string::npos,
          "a selected candidate exports its finder operands without an unbound snapshot");
    std::puts("PASS r407 unbound stun presses retain fresh lives and stock finder predicates");
}
}
