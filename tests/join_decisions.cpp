// Compile this same driver against the baseline headers and the candidate.
// Output contains only deterministic decisions and fixed, synthetic input.
#include <winsock2.h>
#include <iostream>
#include <filesystem>
#include <fstream>
#include "lib/run-join/encounter-join/join_net.hpp"
#include "lib/join-run/network.hpp"
#include "lib/join-run/ui.hpp"
using namespace native_join;

static void Trace(const Flow& f,Effects e={}){
    const auto bytes=std::array<unsigned char,18>{
        static_cast<unsigned char>(f.State()),static_cast<unsigned char>(f.Error()),
        static_cast<unsigned char>(f.EndedStage()),static_cast<unsigned char>(f.Attempt()),
        f.Client(),f.Paired(),f.ActorAllowed(),f.CanHost(),f.LoadingGuest(f.Attempt()),
        e.probe,e.select,e.connect,e.continueRun,e.unpair,e.removeActor,e.sendLeave,e.showFailure,e.promptAddress};
    std::cout.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
}
static void Flows(){
    for(unsigned variant=0;variant<256;++variant)for(unsigned cut=0;cut<13;++cut){
        Flow f;
        const auto step=[&](Effects e,unsigned n){
            Trace(f,e);
            if(n==cut)Trace(f,(variant&128)?f.Cancel():f.Tick(190000,true));
        };
        step(f.EnterAddress(true),0);
        const auto ticket=f.Attempt();
        step(f.AddressConfirmed(ticket,10,variant&1),1);
        step(f.Tick((variant&2)?2510:2509,false),2);
        step(f.Available(ticket,!(variant&4),!(variant&8)),3);
        step(f.CharacterConfirmed(4000),4);
        step(f.Connected(ticket,4500),5);
        step(f.Rules(ticket,!(variant&16),!(variant&32),5000),6);
        f.StartRun();step({},7);
        step(f.Observe(Scene::Loading,false,true),8);
        step(f.Observe(Scene::Hub,true,!(variant&64)),9);
        step(f.Observe(Scene::Encounter,true,true),10);
        step(f.Observe(Scene::Menu,false,true),11);
        step(f.RemoteLeave(),12);Trace(f,f.NewRun());
        f.AcceptHost(variant&1,variant&2,11000);Trace(f);
        Trace(f,f.Observe(Scene::Hub,true,variant&4));
        Trace(f,f.RemoteLeave((variant&8)!=0));Trace(f,f.Leave());
    }
}
#ifdef NR_COMPARE_CANDIDATE
static unsigned stockMessages{};
static void __fastcall Stock(void*,const void*){++stockMessages;}
static int CheckOptIn(){
    bool found{};
    if(std::string_view(ui::LocalizeHook(nullptr,menu::CopyLabel,&found))!="HOST"||!found||
       std::string_view(ui::LocalizeHook(nullptr,menu::JoinLabel,&found))!="JOIN"||
       std::string_view(ui::PanelText(ui::Panel::WaitHost))!="Waiting for the host to start the run")return 10;
    // Only the copied selection is read. The stock callback is a counter.
    std::array<std::uint8_t,28> local{};
    native::game=reinterpret_cast<std::uintptr_t>(local.data())-0x4162cec;
    ui::originalMessage=&Stock;
    shared.menuHooks=shared.ready=true;
    std::array<std::uint8_t,0x130> message{};
    auto* root=local.data();
    for(unsigned choice=0;choice<12;++choice){
        shared.Apply(shared.flow.EnterAddress(true));
        const auto ticket=shared.flow.Attempt();
        if(!shared.BeginJoining(ticket,*setup::Invite::Read(L"127.0.0.1:28771"),1))return 11;
        shared.Apply(shared.flow.Available(ticket,true,true));
        shared.preRun.guestPage=true;shared.rogue=root;
        Put(message.data(),ui::CharacterChosen,8);
        Put(local.data()+12,200+choice,8);Put(local.data()+20,300+choice,8);
        if(std::string_view(ui::PanelText(ui::Panel::WaitArrival))!="Waiting for the other player")return 12;
        Put(local.data(),choice,4);Put(local.data()+4,100+choice,8);
        ui::MessageHook(root,message.data());
        if(shared.flow.State()!=Stage::WaitingHost||shared.preRun.link.character!=choice||
           shared.preRun.link.look!=100+choice||shared.selection!=local||stockMessages)return 13;
        ui::setupPanel=ui::Panel::WaitHost;ui::panelTicket=ticket;ui::modal.closing=false;
        Put(message.data(),menu::Sid("messageBoxOk"),8);
        ui::SetupResponse(nullptr,message.data());
        if(shared.flow.State()!=Stage::WaitingHost||ui::modal.closing)return 19;
        Put(message.data(),menu::Sid("messageBoxCancel"),8);
        ui::SetupResponse(nullptr,message.data());
        if(shared.flow.State()!=Stage::Solo||shared.preRun.Active()||!shared.unwindSetup)return 14;
        shared.unwindSetup=false;shared.resetPending=false;
    }
    if(!shared.BeginHosting()||!shared.flow.OpenSetup())return 15;
    shared.preRun.hostPage=true;
    Put(message.data(),ui::CharacterChosen,8);
    ui::MessageHook(root,message.data());
    if(!shared.preRun.confirmPending||stockMessages||!shared.preRun.link.ready)return 16;
    shared.preRun.confirmPending=false;shared.preRun.link.other.kind=setup::Kind::Ready;
    ui::MessageHook(root,message.data());
    if(stockMessages!=1||shared.selection!=local)return 17;
    Put(message.data(),menu::Sid("popped"),8);Put(message.data()+0x128,2,2);
    Put(message.data()+0x28,ui::RunPromptPage,8);Put(message.data()+0x34,7,2);
    Put(message.data()+0x38,ui::RunSummary,8);Put(message.data()+0x44,7,2);
    ui::MessageHook(root,message.data());ui::ResolvePromptReturns();
    if(shared.flow.State()!=Stage::Solo||shared.preRun.Active()||setup::requested)return 18;
    std::cout<<"PASS r674 opt-in labels, all 12 guest selections and 28 bytes, ignored wait OK, wait Cancel, host readiness and summary Back\n";
    return 0;
}
#endif
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 1;
    WSADATA wsa{};if(WSAStartup(MAKEWORD(2,2),&wsa))return 2;
#ifdef NR_COMPARE_CANDIDATE
    setup::enabled=setup::Enabled(argv[1]);
    if(setup::enabled)return CheckOptIn();
#else
    (void)argv;
#endif
    for(auto id:{menu::JoinLabel,menu::CopyLabel,menu::DirectLabel,ui::AddressLabel,ui::AddressJoinLabel}){
        bool found{};std::cout<<ui::LocalizeHook(nullptr,id,&found)<<'|'<<found<<'\n';
    }
    for(unsigned state=0;state<=static_cast<unsigned>(Stage::EnteringAddress);++state)
        for(unsigned phase=0;phase<=static_cast<unsigned>(lobby::Phase::Fallback);++phase){
            lobby::State l;l.phase=static_cast<lobby::Phase>(phase);
            const auto s=static_cast<Stage>(state);
            std::cout<<StageName(s)<<'|'<<lobby::JoinButtonText(l,s)<<'|'<<lobby::CanCancel(l,s)<<'\n';
        }
    for(unsigned i=0;i<=static_cast<unsigned>(Failure::NoOffer);++i)
        std::cout<<FailureTitle(static_cast<Failure>(i))<<'|'<<FailureText(static_cast<Failure>(i))<<'\n';
    for(auto input:{L"",L"10.1.2.3",L"192.168.1.9:28771",L"127.0.0.1:65534",L"9.9.9.9:443",
                    L"ABC12-34567",L" 100.64.1.1 ",L"NR2-INVALID",L"224.0.0.1",L"192.168.1.2:"}){
        address_entry::Attempt a;a.ticket=17;a.port=28771;
        std::cout<<a.Submit(17,input,2)<<'|'<<a.destination.ip<<'|'<<a.destination.port<<'|'<<a.lobbyCode.has_value()
                 <<'|'<<a.directCode.has_value()<<'|'<<a.TakeInvalid(17,3)<<'\n';
    }
    for(unsigned i=0;i<5;++i){
        internet::Snapshot map;map.state=static_cast<internet::State>(i);
        std::cout<<map.Message(false)<<'|'<<map.Message(true)<<'|'<<map.Status()<<'\n';
    }
    for(unsigned flags=0;flags<128;++flags){
        std::cout<<join_flow::NewRunPageFor(1,flags&1,flags&2,flags&4,flags&8,flags&16,int(flags>>5)-1)<<'|';
        ui::PromptReturns p;
        if(flags&1)p.Pop(ui::RunSummary);
        if(flags&2)p.Pop(ui::OverwriteRun);
        if(flags&4)p.Response(ui::RunSummary);
        if(flags&8)p.Response(ui::OverwriteRun);
        std::cout<<p.ConsumeBack()<<p.ConsumeBack()<<'\n';
    }
    Flows();
    WSACleanup();return std::cout?0:4;
}
