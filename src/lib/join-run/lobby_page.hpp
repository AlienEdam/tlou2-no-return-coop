#pragma once
#include "menu_document.hpp"
#include "setup_exchange.hpp"
#include <algorithm>
#include <iterator>
#include <string>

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
// Shown only on a ready player's card: its bright edge and the word itself.
inline constexpr std::array<std::array<const char*,2>,2> LobbyReady{{{"coopLobbyHostReady","coopLobbyHostReadyText"},{"coopLobbyGuestReady","coopLobbyGuestReadyText"}}};
// Two places for each player's picture: the game's pictures of Lev and Yara are lower than the others.
inline constexpr std::array<std::array<const char*,2>,2> LobbyPictures{{{"coopLobbyHostPicture","coopLobbyHostPictureLow"},{"coopLobbyGuestPicture","coopLobbyGuestPictureLow"}}};
inline constexpr const char* NoPicture="general-textures/transparent.png"; // What stock shows for an empty path.
inline int LobbyButton(std::uint64_t id){
    for(unsigned i=0;i<LobbyButtons.size();++i)if(id==Sid(LobbyButtons[i]))return static_cast<int>(i);
    return -1;
}
class LobbyPatch {
    Container* array_{};Container before_{};
    std::vector<std::unique_ptr<OwnedObject>> nodes_,parts_; // parts_: tags and animations of the nodes.
    std::vector<std::uint64_t> entries_;
    std::vector<std::uint8_t> types_;
    struct Box {float x,y,width,height;}; // From the top left of a 3840 by 2160 page.
    static constexpr auto X=Sid("pivotAs.x"),Y=OffsetYKey,Width=Sid("rectSizeDelta.width"),Guid=Sid("guid"),Name=Sid("name"),
        Parent=Sid("parent"),Tags=Sid("tags"),Animation=Sid("animation"),Alpha=Sid("color.a"),Style=Sid("style");
    static bool Place(OwnedObject& node,const Box& at){
        for(const char* key:{"anchorMinN.x","anchorMinN.y","anchorMaxN.x","anchorMaxN.y","pivotN.x","pivotN.y"})if(!node.Number(Sid(key),0))return false;
        return node.Number(X,at.x)&&node.Number(Y,at.y)&&node.Number(Width,at.width)&&node.Number(HeightKey,at.height);
    }
    static bool Tint(OwnedObject& node,const char* color){return node.String(Sid("tint.start"),color)&&node.String(Sid("tint.end"),color);}
    static const Container* Child(const Container* node,std::uint64_t key){
        const int i=Field(node,key);return i>=0&&node->types[i]==6?reinterpret_cast<const Container*>(node->values[i]):nullptr;
    }
    static std::uint64_t At(const std::unique_ptr<OwnedObject>& part){return reinterpret_cast<std::uint64_t>(&part->node);}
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
            if(!IsString(at(i),Name,known[i].name)||!IsString(at(i),Guid,known[i].guid))return false;
        for(unsigned i=5;i<9;++i)
            if(!IsString(at(i),Sid("class"),"Reference")||!IsString(at(i),Sid("source"),"menu/components/button-large.widget")||
               !IsString(at(i),Parent,Group))return false;
        const auto* pageTags=Child(at(0),Tags);const auto* groupTags=Child(at(1),Tags);
        const auto* still=Child(at(4),Animation);const auto* moves=Child(at(1),Animation);
        const auto* frames=moves?Child(moves,Sid("keyframes")):nullptr;
        if(!pageTags||!groupTags||!still||!frames)return false;
        std::vector<std::unique_ptr<OwnedObject>> made,parts;
        std::vector<std::uint64_t> entries;
        unsigned depth{};
        const auto add=[&](unsigned from)->OwnedObject&{
            made.push_back(std::make_unique<OwnedObject>(*at(from)));
            entries.push_back(reinterpret_cast<std::uint64_t>(&made.back()->node));
            return *made.back();
        };
        const auto part=[&](const Container* from){parts.push_back(std::make_unique<OwnedObject>(*from));return parts.back().get();};
        // The page is centred like every other full page. Only the demo asked for the blurred, dark
        // background. Its one tag now names the prompts, or those of the page below would stay.
        auto& root=add(0);
        auto* tags=part(pageTags);
        if(tags->node.count!=1||tags->keys[0]!=Sid("blurScreen")||tags->types[0]!=4)return false;
        tags->keys[0]=Sid("legendContents");tags->values[0]=reinterpret_cast<std::uint64_t>("[menu-back]MENU_BACK");
        for(const char* key:{"anchorMinN.x","anchorMinN.y","anchorMaxN.x","anchorMaxN.y"})if(!root.Number(Sid(key),.5f))return false;
        if(!root.Number(X,0)||!root.Number(Y,0)||!root.Set(Tags,6,At(parts.back())))return false;
        // One group for the whole page. It keeps the stock fade for pages that open on top,
        // but not the animated position, and it does not stack its children.
        auto& all=add(1);
        if(!part(groupTags)->Only(Sid("concealBelowDepth"))||!all.Set(Tags,6,At(parts.back())))return false;
        if(!part(frames)->Only(Sid("fcolor.a")))return false;
        const auto fade=At(parts.back());
        if(!part(moves)->Set(Sid("keyframes"),6,fade)||!all.Set(Animation,6,At(parts.back()))||
           !all.String(Sid("flowDirection"),"NoFlow")||!Place(all,{0,0,3840,2160}))return false;
        // The buttons stand in a stacked group of their own, spaced as in the game's menus.
        constexpr auto Buttons="5b0e7e1fd1c14f3b9d5a6cf3f2a81c40";
        constexpr float Row=126,ButtonHeight=56,Left=230,First=522; // First: the middle of the first row.
        auto& stack=add(1);
        if(!part(groupTags)->Only(Sid("focusDirection"))||!stack.Set(Tags,6,At(parts.back()))||
           !stack.Set(Animation,6,reinterpret_cast<std::uint64_t>(still))||!stack.String(Name,"coopLobbyButtons")||
           !stack.String(Guid,Buttons)||!stack.String(Parent,Group)||!stack.Number(Sid("flowSpacing"),Row-ButtonHeight)||
           !Place(stack,{Left,First-ButtonHeight/2,1000,LobbyButtons.size()*Row}))return false;
        for(unsigned i=0;i<LobbyButtons.size();++i){
            auto& button=add(5+i);
            if(!button.String(Name,LobbyButtons[i])||!button.String(LabelKey,LobbyLabels[i])||!button.String(Parent,Buttons)||
               !button.String(Sid("source"),"menu/components/button-default.widget")||
               !button.Number(HeightKey,ButtonHeight)||!button.Number(Y,i*Row))return false;
            // The demo page is older than mouse support. Without this field a button never gets its hover area.
            button.Add(Sid("isHoverable"),1,1);
        }
        const auto free=[&](OwnedObject& node,const char* name,const char* guid,const Box& where){
            return node.String(Name,name)&&node.String(Guid,guid)&&node.String(Parent,Group)&&node.Number(Sid("depth"),static_cast<float>(++depth))&&Place(node,where);
        };
        const auto fill=[&](const char* guid,const Box& where,const char* color,unsigned alpha,const char* name="coopLobbyFill"){
            auto& image=add(3);
            if(!free(image,name,guid,where)||!image.String(Sid("path"),"general-textures/square-32px.png")||
               !image.String(Sid("scaleMode"),"Stretch")||!image.Set(Alpha,1,alpha))return false;
            return color?Tint(image,color):image.Set(Sid("tint.start"),1,0xff000000)&&image.Set(Sid("tint.end"),1,0xff000000);
        };
        const auto write=[&](const char* name,const char* guid,const char* text,const Box& where,bool centred,const char* color,const char* style,bool outline){
            auto& label=add(4);
            return free(label,name,guid,where)&&label.String(Sid("text"),text)&&label.Set(Sid("alignH"),1,centred)&&label.Set(Sid("alignV"),1,1)&&
                label.String(Style,style)&&Tint(label,color)&&(!outline||label.String(Sid("effect"),"SoftOutline"));
        };
        constexpr auto Head="menu-header",Small="menu-tooltip",White="t2-white",Grey="t2-med-grey",Line="t2-menu-line",Bright="t2-yellow";
        // One card for each player: the picture on the left, then who it is, the character and ready or not.
        constexpr float CardX=2380,CardWidth=1340,CardHeight=700,TopCard=300,NextCard=TopCard+CardHeight+36,Edge=12;
        constexpr float TextX=CardX+690,TextWidth=620;
        constexpr auto row=[](float x,float middle,float width){return Box{x,middle-35,width,70};};
        if(!fill("5b0e7e1fd1c14f3b9d5a6cf3f2a81c10",{CardX,TopCard,CardWidth,CardHeight},nullptr,0xb0)||
           !fill("5b0e7e1fd1c14f3b9d5a6cf3f2a81c11",{CardX,NextCard,CardWidth,CardHeight},nullptr,0xb0)||
           !fill("5b0e7e1fd1c14f3b9d5a6cf3f2a81c12",{CardX,TopCard,Edge,CardHeight},Line,0xff)||
           !fill("5b0e7e1fd1c14f3b9d5a6cf3f2a81c13",{CardX,NextCard,Edge,CardHeight},Line,0xff)||
           !fill("5b0e7e1fd1c14f3b9d5a6cf3f2a81c14",{CardX,TopCard,Edge,CardHeight},Bright,0xff,LobbyReady[0][0])||
           !fill("5b0e7e1fd1c14f3b9d5a6cf3f2a81c15",{CardX,NextCard,Edge,CardHeight},Bright,0xff,LobbyReady[1][0])||
           !fill("5b0e7e1fd1c14f3b9d5a6cf3f2a81c16",{585,143,3,50},Line,0xff)||
           !fill("5b0e7e1fd1c14f3b9d5a6cf3f2a81c17",{920,167,2780,3},Line,0xff)||
           !write("coopLobbyHead0","5b0e7e1fd1c14f3b9d5a6cf3f2a81c20","NO RETURN",row(150,168,420),false,Grey,Head,true)||
           !write("coopLobbyHead1","5b0e7e1fd1c14f3b9d5a6cf3f2a81c21","CO-OP",row(652,168,250),false,White,Head,true))return false;
        const auto picture=[&](const char* name,const char* guid,const Box& where){
            auto& image=add(3);
            return free(image,name,guid,where)&&image.String(Sid("path"),NoPicture)&&image.String(Sid("scaleMode"),"StretchAspect")&&
                image.Set(Alpha,1,0xff)&&image.Set(Sid("tint.start"),1,0xffffffff)&&image.Set(Sid("tint.end"),1,0xffffffff);
        };
        // The pictures are 600 wide and 662 high, those of Lev and Yara 386 and 360. All are cut off at
        // the bottom, so they stand on the bottom of the card. The game draws them without smaller
        // copies, so at half their size or less the edges get rough: 680 of 2160 lines is 453 at 1440p.
        constexpr float Tall=680,Low=372,Wide=616,Centre=CardX+350;
        for(unsigned i=0;i<2;++i){
            const float bottom=(i?NextCard:TopCard)+CardHeight;
            if(!picture(LobbyPictures[i][0],i?"5b0e7e1fd1c14f3b9d5a6cf3f2a81c52":"5b0e7e1fd1c14f3b9d5a6cf3f2a81c50",{Centre-Wide/2,bottom-Tall,Wide,Tall})||
               !picture(LobbyPictures[i][1],i?"5b0e7e1fd1c14f3b9d5a6cf3f2a81c53":"5b0e7e1fd1c14f3b9d5a6cf3f2a81c51",{Centre-Wide/2,bottom-Low,Wide,Low}))return false;
        }
        struct Spot {const char* guid;Box where;bool centred;const char* color;const char* style;};
        constexpr float Role=245,Who=340,State=447; // From the top of a card.
        constexpr std::array<Spot,Status> spots{{
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c01",row(TextX,TopCard+Role,TextWidth),false,Grey,Small},
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c02",row(TextX,TopCard+Who,TextWidth),false,White,Head},
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c03",row(TextX,TopCard+State,TextWidth),false,Grey,"menu-large"},
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c04",row(TextX,NextCard+Role,TextWidth),false,Grey,Small},
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c05",row(TextX,NextCard+Who,TextWidth),false,White,Head},
            {"5b0e7e1fd1c14f3b9d5a6cf3f2a81c06",row(TextX,NextCard+State,TextWidth),false,Grey,"menu-large"}}};
        for(unsigned i=0;i<spots.size();++i)
            if(!write(LobbyTextNames[i],spots[i].guid,"",spots[i].where,spots[i].centred,spots[i].color,spots[i].style,false))return false;
        if(!write(LobbyReady[0][1],"5b0e7e1fd1c14f3b9d5a6cf3f2a81c24","READY",row(TextX,TopCard+State,TextWidth),false,Bright,"menu-large",false)||
           !write(LobbyReady[1][1],"5b0e7e1fd1c14f3b9d5a6cf3f2a81c25","READY",row(TextX,NextCard+State,TextWidth),false,Bright,"menu-large",false))return false;
        // What to do next, below the buttons, where the game's menus put their descriptions.
        auto& status=add(10);
        if(!free(status,LobbyTextNames[Status],"5b0e7e1fd1c14f3b9d5a6cf3f2a81c08",{Left,1180,1700,600})||!status.String(Sid("text"),"")||
           !status.String(Style,"menu-tooltip")||!Tint(status,White)||!status.String(Sid("effect"),"SoftOutline"))return false;
        nodes_=std::move(made);parts_=std::move(parts);entries_=std::move(entries);types_.assign(entries_.size(),6);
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
// The game's own small picture of each character in its default outfit.
inline constexpr std::array<const char*,12> CharacterPictures{
    "streaming/character-select/ellie/ellie-icon.png","streaming/character-select/abby/abby-icon.png","streaming/character-select/dina/dina-icon.png",
    "streaming/character-select/joel/joel-icon.png","streaming/character-select/lev/lev-icon.png","streaming/character-select/tommy/tommy-icon.png",
    "streaming/character-select/yara/yara-icon.png","streaming/character-select/jesse/jesse-icon.png","streaming/character-select/manny/manny-icon.png",
    "streaming/character-select/mel/mel-icon.png","streaming/character-select/marlene/marlene-icon.png","streaming/character-select/bill/bill-icon.png"};
struct LookPicture {std::uint64_t look;const char* path;};
inline constexpr LookPicture LookPictures[]={
#include "look_pictures.inl"
};
// The picture of the chosen skin. An unknown skin, or one of another character, gets the default outfit.
inline const char* PictureOf(std::uint32_t character,std::uint64_t look){
    const std::string_view base=CharacterPictures[character];
    const auto folder=base.substr(0,base.rfind('/')+1);
    const auto* end=std::end(LookPictures);
    const auto* row=std::lower_bound(std::begin(LookPictures),end,look,[](const LookPicture& a,std::uint64_t id){return a.look<id;});
    return row!=end&&row->look==look&&std::string_view(row->path).starts_with(folder)?row->path:CharacterPictures[character];
}
inline bool KnownLook(std::uint64_t look){
    const auto* end=std::end(LookPictures);
    const auto* row=std::lower_bound(std::begin(LookPictures),end,look,[](const LookPicture& a,std::uint64_t id){return a.look<id;});
    return row!=end&&row->look==look;
}
// A skin added by another mod: the list this game has loaded names its picture.
// The list holds one entry per character, each with its own rows of skins.
template<class Read> std::string LivePicture(std::uintptr_t list,std::uint32_t character,std::uint64_t look,Read read){
    if(!list||character>=std::size(CharacterPictures)||!look)return {};
    std::uintptr_t entries{};std::int32_t count{};
    if(!read(list,entries)||!read(list+8,count)||!entries||count<=0||count>64)return {};
    for(std::int32_t i=0;i<count;++i){
        std::uintptr_t entry{},rows{},row{},text{};std::uint32_t number{};std::int32_t skins{};
        if(!read(entries+8ull*i,entry)||!entry||!read(entry+0xc,number)||number!=character)continue;
        if(!read(entry+0x38,rows)||!rows||!read(rows,row)||!row||!read(rows+8,skins)||skins<=0||skins>256)return {};
        for(std::int32_t k=0;k<skins;++k){
            std::uintptr_t skin{};std::uint64_t id{};
            if(!read(row+8ull*k,skin)||!skin||!read(skin,id)||id!=look)continue;
            if(!read(skin+0x10,text)||!text)return {};
            std::string path;
            for(char c{};path.size()<96;path+=c){
                if(!read(text+path.size(),c))return {};
                if(!c)break;
                if(c<=' '||c>'~')return {};
            }
            const std::string_view base=CharacterPictures[character];
            return path.starts_with(base.substr(0,base.rfind('/')+1))&&path.ends_with(".png")?path:std::string{};
        }
        return {};
    }
    return {};
}
inline constexpr bool LowPicture(std::uint32_t character){return character==4||character==6;} // Lev and Yara.
// Everything the page shows, worked out without the game so it can be checked alone.
struct LobbyView {
    std::array<std::string,menu::LobbyTexts> text;
    std::array<const char*,4> label{};
    std::array<bool,4> usable{},shown{};
    std::array<bool,2> ready{}; // Host, guest.
    std::array<std::array<const char*,2>,2> picture{{{menu::NoPicture,menu::NoPicture},{menu::NoPicture,menu::NoPicture}}};
};
struct LobbyInput {
    bool guest{},joined{},busy{}; // busy: another page is open or closing.
    Seat mine,theirs;
    const char* myPicture{};const char* theirPicture{}; // Of a skin that is not in the original game.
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
    v.text[HostTitle]=in.guest?"HOST":"HOST (YOU)";
    v.text[GuestTitle]=in.guest?"GUEST (YOU)":"GUEST";
    const auto name=[](const Seat& s){return s.Chosen()?CharacterNames[s.character]:"CHOOSING";};
    v.text[HostName]=name(host);if(!host.Chosen())v.text[HostState]="NOT READY";
    v.text[GuestName]=in.joined?name(guest):"WAITING...";
    if(in.joined&&!guest.ready)v.text[GuestState]="NOT READY";
    v.ready={host.Chosen(),in.joined&&guest.ready};
    const auto show=[&](unsigned card,const Seat& s,const char* live){
        if(s.Chosen())v.picture[card][LowPicture(s.character)]=live?live:PictureOf(s.character,s.look);
    };
    show(0,host,in.guest?in.theirPicture:in.myPicture);if(in.joined)show(1,guest,in.guest?in.myPicture:in.theirPicture);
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
