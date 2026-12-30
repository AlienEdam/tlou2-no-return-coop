#pragma once
#include "menu_document.hpp"
#include "setup_exchange.hpp"
#include <algorithm>

// The lobby of JoinFlow=3 is a stock page that retail never opens: a leftover
// four-button menu from a demo. Its document is rearranged in memory while it is
// loaded, with copies of its own nodes, and put back before the game frees it.
namespace native_join::menu {
inline constexpr const char* LobbyPageName="menu/page-loadout-select-hands-on";
inline constexpr std::array LobbyButtons{"buttonCoopLobby0","buttonCoopLobby1","buttonCoopLobby2","buttonCoopLobby3"};
inline constexpr std::array LobbyLabels{"NATIVE_COOP_LOBBY_0","NATIVE_COOP_LOBBY_1","NATIVE_COOP_LOBBY_2","NATIVE_COOP_LOBBY_3"};
enum LobbyText:unsigned {HostTitle,HostName,HostState,GuestTitle,GuestName,GuestState,Status,LobbyTexts};
inline constexpr std::array<const char*,LobbyTexts> LobbyTextNames{"coopLobbyHostTitle","coopLobbyHostName","coopLobbyHostState",
    "coopLobbyGuestTitle","coopLobbyGuestName","coopLobbyGuestState","coopLobbyStatus"};
inline int LobbyButton(std::uint64_t id){
    for(unsigned i=0;i<LobbyButtons.size();++i)if(id==Sid(LobbyButtons[i]))return static_cast<int>(i);
    return -1;
}
class LobbyPatch {
    Container* array_{};Container before_{};
    std::vector<std::unique_ptr<OwnedObject>> nodes_;
    std::vector<std::uint64_t> entries_;
    std::vector<std::uint8_t> types_;
    static bool Number(OwnedObject& node,std::uint64_t key,float value){
        const int i=Field(&node.node,key);if(i<0||node.types[i]!=2)return false;
        node.values[i]=std::bit_cast<std::uint32_t>(value);return true;
    }
    static constexpr auto X=Sid("pivotAs.x"),Y=OffsetYKey,Width=Sid("rectSizeDelta.width");
public:
    LobbyPatch()=default;
    LobbyPatch(const LobbyPatch&)=delete;
    LobbyPatch& operator=(const LobbyPatch&)=delete;
    ~LobbyPatch(){Restore();}
    bool Installed()const{return array_!=nullptr;}
    bool Install(Container* document){
        if(array_||!document||document->kind!=5||document->count!=1||!document->values||!document->types||document->types[0]!=6)return false;
        auto* page=reinterpret_cast<Container*>(document->values[0]);
        const auto n=Field(page,NodesKey);
        if(n<0||page->types[n]!=5)return false;
        auto* nodes=reinterpret_cast<Container*>(page->values[n]);
        if(!nodes||nodes->kind!=5||nodes->count!=11||!nodes->values||!nodes->types)return false;
        for(std::uint32_t i=0;i<nodes->count;++i)if(nodes->types[i]!=6)return false;
        const auto at=[&](unsigned i){return reinterpret_cast<const Container*>(nodes->values[i]);};
        constexpr auto Group="11765c1864ac5240967ff890d4d6a508";
        struct Known {const char* name;const char* guid;};
        constexpr std::array<Known,11> known{{
            {"root","4962212070eb2940a49c318a2dc794f5"},{"container",Group},
            {"mask","b0df0dd82f3b4740a391ae3d9d6965d5"},{"border","3c04f8092b94134b91e29586a7eb26a5"},
            {"title","e346404915cd6d499fda96c6648c6ef2"},{"buttonLaunchDemo2Balanced","87b915886694c5479d9a889176d4400b"},
            {"buttonLaunchDemo2Stealth","7ae5fbd0775adb429dcd1fe730e32092"},{"buttonLaunchDemo2Aggressive","1eca402baffb7d44b55fc7bd12bd6a83"},
            {"buttonLaunchDemo2Crafty","286f22b0c8d1984a807f0b444d193ac7"},{"description","3648fc46d198cf419de6942deee5c973"},
            {"text0","460639ebeba4234cab938fd9da7c7262"}}};
        for(unsigned i=0;i<known.size();++i)
            if(!IsString(at(i),Sid("name"),known[i].name)||!IsString(at(i),Sid("guid"),known[i].guid))return false;
        for(unsigned i=5;i<9;++i)
            if(!IsString(at(i),Sid("class"),"Reference")||!IsString(at(i),Sid("source"),"menu/components/button-large.widget")||
               !IsString(at(i),Sid("parent"),Group))return false;
        std::vector<std::unique_ptr<OwnedObject>> made;
        std::vector<std::uint64_t> entries;
        const auto keep=[&](unsigned i){entries.push_back(nodes->values[i]);};
        const auto add=[&](unsigned from)->OwnedObject&{
            made.push_back(std::make_unique<OwnedObject>(*at(from)));
            entries.push_back(reinterpret_cast<std::uint64_t>(&made.back()->node));
            return *made.back();
        };
        // A transition mask that covers the left side, and the demo's description,
        // stay out. Nothing in the document refers to them.
        keep(0);
        auto& group=add(1);
        if(!Number(group,X,460)||!Number(group,Y,720))return false;
        keep(3);
        auto& title=add(4);
        if(!title.String(Sid("text"),"CO-OP LOBBY")||!Number(title,Width,859))return false;
        for(unsigned i=0;i<LobbyButtons.size();++i){
            auto& button=add(5+i);
            if(!button.String(Sid("name"),LobbyButtons[i])||!button.String(LabelKey,LobbyLabels[i]))return false;
        }
        struct Place {const char* guid;float x,y,width;};
        constexpr float Right=1060,RightWidth=1700;
        // The title's pivot is its lower edge.
        constexpr std::array<Place,LobbyTexts> places{{
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c01",Right,56,RightWidth},{"5b0e7e1fd1c14f3b9d5a6cf3f2a81c02",Right,130,RightWidth},
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c03",Right,204,RightWidth},{"5b0e7e1fd1c14f3b9d5a6cf3f2a81c04",Right,334,RightWidth},
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c05",Right,408,RightWidth},{"5b0e7e1fd1c14f3b9d5a6cf3f2a81c06",Right,482,RightWidth},
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c07",0,600,2760}}};
        for(unsigned i=0;i<LobbyTexts;++i){
            const bool status=i==Status;
            auto& text=add(status?10u:4u);
            if(!text.String(Sid("name"),LobbyTextNames[i])||!text.String(Sid("guid"),places[i].guid)||!text.String(Sid("text"),"")||
               !text.String(Sid("parent"),Group)||!Number(text,X,places[i].x)||!Number(text,Y,places[i].y)||
               !Number(text,Width,places[i].width))return false;
            // The multi-line text fills its group. Give it a fixed box instead.
            if(status&&(!Number(text,HeightKey,420)||!Number(text,Sid("anchorMaxN.x"),0)||!Number(text,Sid("anchorMaxN.y"),0)))return false;
        }
        nodes_=std::move(made);entries_=std::move(entries);types_.assign(entries_.size(),6);
        before_=*nodes;array_=nodes;
        nodes->values=entries_.data();nodes->types=types_.data();nodes->count=static_cast<std::uint32_t>(entries_.size());
        return true;
    }
    void Restore(){if(array_){*array_=before_;array_=nullptr;}}
};
}
namespace native_join::setup {
// The game's own order of its characters.
inline constexpr std::array<const char*,12> CharacterNames{"ELLIE","ABBY","DINA","JOEL","LEV","TOMMY","YARA","JESSE","MANNY","MEL","MARLENE","BILL"};
// Everything the page shows, worked out without the game so it can be checked alone.
struct LobbyView {
    std::array<std::string,menu::LobbyTexts> text;
    std::array<const char*,4> label{};
    std::array<bool,4> usable{},shown{};
};
struct LobbyInput {
    bool guest{},joined{},busy{}; // busy: another page is open or closing.
    Seat mine,theirs;
    // The host's code: whether it can be copied now, was copied, and what the connection says.
    bool codeReady{},copied{};
    std::string advice;
    const char* notice{};
};
inline bool CanStart(const LobbyInput& in){return !in.guest&&in.joined&&in.mine.Chosen()&&in.theirs.Chosen()&&in.theirs.ready;}
inline LobbyView DescribeLobby(const LobbyInput& in){
    using namespace menu;
    LobbyView v;
    const auto& host=in.guest?in.theirs:in.mine;const auto& guest=in.guest?in.mine:in.theirs;
    v.text[HostTitle]=in.guest?"HOST":"HOST (YOU)";v.text[GuestTitle]=in.guest?"GUEST (YOU)":"GUEST";
    const auto name=[](const Seat& s){return s.Chosen()?CharacterNames[s.character]:"CHOOSING A CHARACTER";};
    v.text[HostName]=name(host);v.text[HostState]=host.Chosen()?"READY":"NOT READY";
    if(in.joined){v.text[GuestName]=name(guest);v.text[GuestState]=guest.ready?"READY":"NOT READY";}
    else {v.text[GuestName]="WAITING FOR A PLAYER";v.text[GuestState]="";}
    const bool leaving=in.guest&&(in.theirs.starting||in.theirs.launched);
    if(in.guest){
        v.label={in.mine.ready?"CANCEL READY":"READY","SELECT CHARACTER","LEAVE",""};
        v.usable={in.mine.Chosen()&&!leaving&&!in.busy,!leaving&&!in.busy,true,false};
        v.shown={true,true,true,false};
    }else{
        v.label={"START RUN","SELECT CHARACTER","COPY CODE","LEAVE"};
        v.usable={CanStart(in)&&!in.busy,!in.busy,in.codeReady&&!in.joined,true};
        v.shown={true,true,true,true};
    }
    auto& status=v.text[Status];
    if(leaving)status="The host is starting the run...";
    else if(in.guest)status=!in.mine.Chosen()?"Choose a character, then select READY.":in.mine.ready?"Waiting for the host to start the run.":"Select READY when you are set.";
    else if(!in.joined){
        status=!in.codeReady?"Getting your code...":in.copied?"Code copied. Send it privately to your partner.":"Select COPY CODE and send the code to your partner.";
        if(!in.mine.Chosen())status+="<br>You can choose your character while you wait.";
        if(!in.advice.empty())status+="<br>"+in.advice;
    }else status=!in.mine.Chosen()?"Your partner is here. Choose your character.":!CanStart(in)?"Waiting for your partner to get ready.":"Both players are ready. Select START RUN.";
    if(in.notice)status=std::string(in.notice)+"<br>"+status;
    return v;
}
}
