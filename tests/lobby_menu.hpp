#pragma once
#include "setup_menu.hpp"
#include <map>
#include <set>

namespace lobby_tests {
using namespace native_join;
using setup::Seat;using setup::Kind;using setup::Message;using setup::Encode;using setup::Bytes32;

// The page document, with only the fields the patch reads.
struct Node {
    std::vector<std::uint64_t> keys,values;std::vector<std::uint8_t> types;menu::Container node{};
    void Put(std::uint64_t k,std::uint8_t t,std::uint64_t v){keys.push_back(k);values.push_back(v);types.push_back(t);
        node.kind=6;node.count=static_cast<std::uint32_t>(keys.size());node.keys=keys.data();node.values=values.data();node.types=types.data();}
    void Text(const char* k,const char* v){Put(menu::Sid(k),4,reinterpret_cast<std::uint64_t>(v));}
    void Number(const char* k,float v){Put(menu::Sid(k),2,std::bit_cast<std::uint32_t>(v));}
};
inline void AddedField(){
    using namespace menu;
    for(bool sorted:{false,true}){
        Node n;n.Put(10,1,1);n.Put(30,4,3);n.Put(50,2,5);n.node.pad[0]=sorted;
        for(std::uint64_t key:{5ull,20ull,60ull,30ull}){
            OwnedObject o(n.node);o.Add(key,1,7);
            const int at=Field(&o.node,key);
            Check(at>=0&&o.node.types[at]==1&&o.node.values[at]==7&&o.node.count==(key==30?3u:4u),"field added or replaced");
            for(std::uint64_t old:{10ull,30ull,50ull})if(old!=key){const int i=Field(&o.node,old);Check(i>=0&&o.node.values[i]==old/10,"other fields kept");}
            if(sorted)Check(std::is_sorted(o.node.keys,o.node.keys+o.node.count),"still in the order that the game searches");
        }
        Check(n.node.count==3,"source untouched");
    }
}
inline void Document(){
    using namespace menu;
    constexpr std::array<const char*,11> names{"root","container","mask","border","title","buttonLaunchDemo2Balanced","buttonLaunchDemo2Stealth",
        "buttonLaunchDemo2Aggressive","buttonLaunchDemo2Crafty","description","text0"};
    constexpr std::array<const char*,11> guids{"4962212070eb2940a49c318a2dc794f5","11765c1864ac5240967ff890d4d6a508","b0df0dd82f3b4740a391ae3d9d6965d5",
        "3c04f8092b94134b91e29586a7eb26a5","e346404915cd6d499fda96c6648c6ef2","87b915886694c5479d9a889176d4400b","7ae5fbd0775adb429dcd1fe730e32092",
        "1eca402baffb7d44b55fc7bd12bd6a83","286f22b0c8d1984a807f0b444d193ac7","3648fc46d198cf419de6942deee5c973","460639ebeba4234cab938fd9da7c7262"};
    std::array<Node,11> node;
    Node blur,conceal,still,keys,frames,moves;
    blur.Text("blurScreen","1");conceal.Text("concealBelowDepth","2");conceal.Text("focusDirection","vertical");
    still.Put(menu::Sid("keyframes"),6,0);
    keys.Number("type",0);
    for(auto key:{"fcolor.a","pivotAs.x","pivotAs.y"})frames.Put(menu::Sid(key),6,reinterpret_cast<std::uint64_t>(&keys.node));
    moves.Put(menu::Sid("keyframes"),6,reinterpret_cast<std::uint64_t>(&frames.node));
    std::array<std::uint64_t,11> entries{};std::array<std::uint8_t,11> types;types.fill(6);
    for(unsigned i=0;i<11;++i){
        auto& n=node[i];
        n.Text("name",names[i]);n.Text("guid",guids[i]);
        const bool button=i>=5&&i<9;
        const bool text=i==4||i==10,group=i<2;
        n.Text("class",button?"Reference":text?"Text":"Group");
        n.Text("parent",i==10?guids[9]:guids[1]);
        if(button){n.Text("source","menu/components/button-large.widget");n.Put(LabelKey,4,reinterpret_cast<std::uint64_t>("MENU_DEMO_LOADOUT"));}
        if(text){n.Text("text","Select Your Loadout");n.Text("style","menu-large");n.Text("effect","Regular");
            n.Put(Sid("alignH"),1,0);n.Put(Sid("alignV"),1,0);}
        if(i==3){n.Text("path","menu/border-default");n.Text("scaleMode","Slice");}
        if(group){n.Text("flowDirection","Vertical");n.Number("flowSpacing",0);
            n.Put(Sid("tags"),6,reinterpret_cast<std::uint64_t>(i?&conceal.node:&blur.node));}
        n.Put(Sid("animation"),6,reinterpret_cast<std::uint64_t>(i==1?&moves.node:&still.node));
        for(auto key:{"color.a","tint.start","tint.end"})n.Put(Sid(key),1,0xff);
        for(auto key:{"pivotAs.x","pivotAs.y","rectSizeDelta.width","rectSizeDelta.height","anchorMinN.x","anchorMinN.y",
            "anchorMaxN.x","anchorMaxN.y","pivotN.x","pivotN.y","depth"})n.Number(key,1);
        entries[i]=reinterpret_cast<std::uint64_t>(&n.node);
    }
    Container nodes{};nodes.kind=5;nodes.count=11;nodes.values=entries.data();nodes.types=types.data();
    Node page;page.Put(NodesKey,5,reinterpret_cast<std::uint64_t>(&nodes));
    std::uint64_t rootAt=reinterpret_cast<std::uint64_t>(&page.node);std::uint8_t type=6;
    Container doc{};doc.kind=5;doc.count=1;doc.values=&rootAt;doc.types=&type;
    const auto original=entries;
    {
        LobbyPatch patch;
        Check(ui::InstallLobby(&patch,&doc)&&!patch.Install(&doc)&&nodes.count==3+4+8+4+2+2+LobbyTexts,"lobby page rebuilt once");
        const auto at=[&](unsigned i){return reinterpret_cast<Container*>(nodes.values[i]);};
        const auto number=[&](const Container* n,const char* key){const int f=Field(n,Sid(key));Check(f>=0&&n->types[f]==2,"number");
            return std::bit_cast<float>(static_cast<std::uint32_t>(n->values[f]));};
        const auto child=[&](const Container* n,const char* key){const int f=Field(n,Sid(key));Check(f>=0&&n->types[f]==6,"part");
            return reinterpret_cast<const Container*>(n->values[f]);};
        // No blur, the page's own prompts, the stock fade without the moving position, and only the buttons are stacked.
        Check(child(at(0),"tags")->count==1&&IsString(child(at(0),"tags"),Sid("legendContents"),"[menu-back]MENU_BACK"),"clear background");
        const auto* fade=child(child(at(1),"animation"),"keyframes");
        Check(fade->count==1&&Field(fade,Sid("fcolor.a"))==0&&IsString(at(1),Sid("flowDirection"),"NoFlow")&&child(at(1),"tags")->count==1,"page group");
        Check(IsString(at(2),Sid("flowDirection"),"Vertical")&&IsString(child(at(2),"tags"),Sid("focusDirection"),"vertical")&&
              child(at(2),"animation")==&still.node&&number(at(2),"flowSpacing")==70,"button group");
        // Nothing that can hold text may cover something else that can.
        struct Area {float left,top,right,bottom;};std::vector<Area> areas;
        const auto area=[&](const Container* n,float x,float y,float width){
            const float left=x+number(n,"pivotAs.x"),top=y+number(n,"pivotAs.y");
            areas.push_back({left,top,left+(width?width:number(n,"rectSizeDelta.width")),top+number(n,"rectSizeDelta.height")});
        };
        unsigned buttons{},texts{},words{},pictures{};std::set<std::string> ids;
        for(unsigned i=0;i<nodes.count;++i){
            const auto* n=at(i);
            Check(nodes.types[i]==6&&ids.insert(reinterpret_cast<const char*>(n->values[Field(n,Sid("guid"))])).second,"unique nodes");
            for(auto name:LobbyButtons)if(IsString(n,Sid("name"),name)){
                area(n,number(at(2),"pivotAs.x"),number(at(2),"pivotAs.y"),number(at(2),"rectSizeDelta.width"));
                Check(IsString(n,Sid("source"),"menu/components/button-default.widget")&&IsString(n,Sid("parent"),reinterpret_cast<const char*>(at(2)->values[Field(at(2),Sid("guid"))]))&&
                      IsString(n,LabelKey,LobbyLabels[buttons])&&name==LobbyButtons[buttons],"native buttons in order");
                const int hover=Field(n,Sid("isHoverable"));
                Check(hover>=0&&n->types[hover]==1&&n->values[hover]==1&&Field(&node[5].node,Sid("isHoverable"))<0,"the mouse can reach every button");
                ++buttons;
            }
            for(auto name:LobbyTextNames)if(IsString(n,Sid("name"),name)){
                Check(IsString(n,Sid("parent"),guids[1])&&IsString(n,Sid("text"),""),"empty text in the page group");++texts;
            }
            bool word{};
            for(const auto& card:LobbyReady)if(IsString(n,Sid("name"),card[1])){Check(IsString(n,Sid("text"),"READY"),"READY");word=true;++words;}
            for(const auto& card:LobbyPictures)for(unsigned low=0;low<2;++low)if(IsString(n,Sid("name"),card[low])){
                Check(IsString(n,Sid("path"),NoPicture)&&IsString(n,Sid("scaleMode"),"StretchAspect"),"empty picture");++pictures;
                if(!low)area(n,0,0,0); // The lower one takes its place, never beside it.
                else Check(number(n,"pivotAs.x")+number(n,"rectSizeDelta.width")<=3070&&number(n,"pivotAs.x")>2392,"lower picture inside its half");
            }
            // READY stands where NOT READY does. Only one of them ever shows.
            if(IsString(n,Sid("class"),"Text")&&!word)area(n,0,0,0);
            Check(!IsString(n,Sid("name"),"border")&&!IsString(n,Sid("name"),"mask")&&!IsString(n,Sid("name"),"description")&&!IsString(n,Sid("name"),"text0"),"demo parts left out");
        }
        Check(buttons==4&&texts==LobbyTexts&&words==2&&pictures==4&&areas.size()==4+2+2+LobbyTexts,"four buttons, two pictures and every text");
        for(std::size_t a=0;a<areas.size();++a){
            const auto& p=areas[a];Check(p.left>=0&&p.top>=0&&p.right<=3840&&p.bottom<=1950,"inside the page, above the prompts");
            for(std::size_t b=0;b<a;++b){
                const auto& q=areas[b];
                Check(p.left>=q.right||q.left>=p.right||p.top>=q.bottom||q.top>=p.bottom,"no text over another");
            }
        }
        patch.Restore();
        Check(nodes.count==11&&nodes.values==entries.data()&&entries==original&&IsString(&node[5].node,Sid("name"),names[5])&&
              IsString(&node[4].node,Sid("text"),"Select Your Loadout"),"stock document untouched");
    }
    for(unsigned bad=0;bad<11;++bad){
        const auto keep=node[bad].values[1];node[bad].values[1]=reinterpret_cast<std::uint64_t>("another page");
        LobbyPatch patch;Check(!patch.Install(&doc)&&!patch.Installed()&&nodes.count==11,"any other document refused");
        node[bad].values[1]=keep;
    }
    std::cout<<"PASS r835 lobby page made from the unused stock page, restored exactly, other documents refused\n";
}
inline Message Round(const Bytes32& key,setup::Exchange& from,setup::Exchange& to,Failure expected=Failure::None){
    const auto wire=Encode(key,from.Snapshot(from.Current()));
    Check(!wire.empty()&&to.Receive({0x7f000001,28773},wire,1000)==expected,"lobby message");
    return to.other;
}
inline void Messages(){
    const auto keep=setup::lobby;
    Bytes32 key{};key[0]=7;
    const auto bound=[&](bool guest){setup::Exchange x;x.Bind(guest,{0x7f000001,28773},28771,key,1);return x;};
    setup::lobby=true;
    auto host=bound(false),guest=bound(true);
    Check(Round(key,host,guest).kind==Kind::Here&&guest.Current()==Kind::Lobby,"guest enters the lobby once the host is verified");
    Round(key,guest,host);
    Check(host.verified&&!host.theirs.Chosen()&&host.Current()==Kind::Lobby,"host sees an undecided guest");
    guest.mine={5,77,false};Round(key,guest,host);
    Check(host.theirs==Seat{5,77,false},"character without ready");
    guest.mine.ready=true;Round(key,guest,host);Check(host.theirs.ready,"ready");
    guest.mine={3,78,false};Round(key,guest,host);Check(host.theirs==Seat{3,78,false},"ready taken back with another character");
    guest.mine.ready=true;Round(key,guest,host);
    host.mine={1,9,true,true};Round(key,host,guest);
    Check(guest.theirs.starting&&!guest.theirs.launched,"guest knows that the host is starting");
    host.mine.starting=false;Round(key,host,guest);Check(!guest.theirs.starting,"host came back");
    host.mine.starting=true;host.started=host.mine.launched=true;Round(key,host,guest);Check(guest.theirs.launched,"host launched");
    guest.Choose(3,78);
    Check(Round(key,guest,host).kind==Kind::Ready&&host.theirs==Seat{3,78,true},"launched guest commits through the ordinary message");
    // The plain flow continues from here. A guest cannot fall back into the lobby.
    guest.ready=false;Round(key,guest,host,Failure::Incompatible);
    // Refuse impossible seats, whoever signs them.
    const auto valid=[&](bool fromGuest,std::uint32_t character,std::uint64_t look,std::uint32_t flags){
        Message m;m.sequence=1;m.guest=fromGuest;m.kind=Kind::Lobby;m.character=character;m.look=look;m.settings.mode=flags;return m.Valid();
    };
    Check(valid(true,UINT32_MAX,0,0)&&valid(true,11,1,1)&&valid(false,0,1,1)&&valid(false,0,1,7),"possible seats");
    Check(!valid(true,UINT32_MAX,0,1)&&!valid(true,12,1,0)&&!valid(true,UINT32_MAX,3,0)&&!valid(true,1,1,2)&&!valid(false,1,1,8)&&
          !valid(false,1,1,2)&&!valid(false,1,1,5),"impossible seats refused");
    Message extra;extra.sequence=1;extra.kind=Kind::Lobby;extra.settings.rules=1;Check(!extra.Valid(),"no settings in a lobby message");
    // Without an INI the lobby is on.
    const wchar_t* none=L"C:\\no-such-folder-r845\\NoReturnCoop.ini";
    Check(setup::Flow(none)==3&&setup::Enabled(none)&&setup::Lobby(none),"the lobby is the default");
    // JoinFlow=2 and 3 must never pair, and must say why.
    const auto with=[&](bool on,bool typed,bool outside){setup::lobby=on;return setup::PathBuild(typed,outside);};
    for(bool typed:{false,true})for(bool outside:{false,true}){
        const auto two=with(false,typed,outside),three=with(true,typed,outside);
        setup::lobby=false;Check(two!=three&&setup::Compatibility(three)==Failure::JoinMode,"JoinFlow 2 meets 3");
        setup::lobby=true;Check(setup::Compatibility(two)==Failure::JoinMode,"JoinFlow 3 meets 2");
    }
    Check(setup::Compatibility(ActiveHandshakeBuild()^0x12345678u)==Failure::UpdateNeeded,"another version is still reported as one");
    setup::lobby=false;
    auto plain=bound(true);plain.verified=true;
    Check(plain.Current()==Kind::Confirmed,"JoinFlow=2 messages unchanged");
    host=bound(false);host.verified=true;Check(host.Current()==Kind::Here,"JoinFlow=2 host unchanged");
    setup::lobby=true;host.mine={1,9,true};const auto wire=Encode(key,host.Snapshot(Kind::Lobby));setup::lobby=false;
    Check(plain.Receive({0x7f000001,28773},wire,1000)==Failure::None&&!plain.theirs.Chosen()&&plain.other.kind!=Kind::Lobby,"lobby message ignored outside the lobby");
    setup::lobby=keep;
    std::cout<<"PASS r835 lobby messages, taken back ready, start and return, JoinFlow 2 and 3 kept apart\n";
}
inline void Views(){
    setup::LobbyInput in;
    const auto text=[&](unsigned i){return setup::DescribeLobby(in).text[i];};
    const auto view=[&]{return setup::DescribeLobby(in);};
    auto v=view();
    Check(std::string_view(v.label[0])=="START RUN"&&std::string_view(v.label[1])=="SELECT CHARACTER"&&std::string_view(v.label[2])=="COPY CODE"&&
          std::string_view(v.label[3])=="LEAVE"&&!v.usable[0]&&v.usable[1]&&!v.usable[2]&&v.usable[3],"host alone, no code yet");
    Check(v.text[menu::GuestTitle]=="GUEST"&&v.text[menu::GuestName]=="WAITING..."&&v.text[menu::GuestState].empty()&&!v.ready[0]&&!v.ready[1],
          "an empty guest card");
    in.codeReady=true;Check(view().usable[2],"code can be copied");
    in.mine={0,1,true};Check(!view().usable[0]&&text(menu::HostName)=="ELLIE"&&text(menu::HostState).empty()&&view().ready[0],"no start alone");
    in.joined=true;in.theirs={11,1,false};
    Check(!view().usable[0]&&!view().usable[2]&&text(menu::GuestName)=="BILL"&&text(menu::GuestState)=="NOT READY","start greyed until the guest is ready");
    in.theirs.ready=true;Check(view().usable[0]&&text(menu::GuestState).empty()&&view().ready[0]&&view().ready[1],"start available");
    in.mine={};Check(!view().usable[0],"the host needs a character too");
    in.mine={1,1,true};in.busy=true;Check(!view().usable[0]&&view().usable[3],"only LEAVE while another page is open");
    in={};in.guest=in.joined=true;v=view();
    Check(std::string_view(v.label[0])=="READY"&&std::string_view(v.label[2])=="LEAVE"&&!v.shown[3]&&!v.usable[3]&&!v.usable[0]&&v.usable[2],
          "guest buttons, READY needs a character");
    in.mine={4,1,false};Check(view().usable[0]&&text(menu::GuestName)=="LEV"&&text(menu::GuestTitle)=="GUEST (YOU)","guest can get ready");
    in.mine.ready=true;in.theirs={1,1,true,true};v=view();
    Check(!v.usable[0]&&!v.usable[1]&&v.usable[2]&&v.text[menu::HostName]=="ABBY","guest is held while the host starts, LEAVE stays");
    // Every character has its own picture, in the place that fits it, on the right card.
    in={};in.joined=true;
    const std::string_view none=menu::NoPicture;
    Check(view().picture[0][0]==none&&view().picture[1][1]==none,"no picture before a choice");
    for(std::uint32_t c=0;c<setup::CharacterNames.size();++c){
        std::string name=setup::CharacterNames[c];for(char& x:name)x=static_cast<char>(x+32);
        const auto path="streaming/character-select/"+name+"/"+name+"-icon.png";
        const unsigned low=name=="lev"||name=="yara";
        for(bool guest:{false,true}){
            in.guest=guest;in.mine={c,1,false};in.theirs={};v=view();
            Check(v.picture[guest][low]==path&&v.picture[guest][!low]==none&&v.picture[!guest][0]==none&&v.picture[!guest][1]==none,"own picture");
            in.mine={};in.theirs={c,1,false};v=view();
            Check(v.picture[!guest][low]==path&&v.picture[!guest][!low]==none,"partner's picture");
        }
    }
    in.guest=in.joined=false;v=view();Check(v.picture[1][0]==none&&v.picture[1][1]==none,"no picture of a partner who is not here");
    std::cout<<"PASS r842 lobby pictures for all characters\n";
    // Every skin in the game's list shows its own picture for its own character only.
    std::set<std::uint32_t> seen;std::uint64_t before{};
    for(const auto& row:setup::LookPictures){
        Check(row.look>before,"looks are sorted and unique");before=row.look;
        const std::string_view path=row.path;unsigned owners{};
        for(std::uint32_t c=0;c<setup::CharacterNames.size();++c){
            const std::string_view base=setup::CharacterPictures[c];
            const bool own=path.starts_with(base.substr(0,base.rfind('/')+1));
            Check(std::string_view(setup::PictureOf(c,row.look))==(own?path:base),"a skin of another character is not shown");
            if(!own)continue;
            ++owners;seen.insert(c);in={};in.joined=in.guest=true;in.mine={c,1,false};in.theirs={c,row.look,true};v=view();
            Check(v.picture[0][setup::LowPicture(c)]==path&&v.picture[1][setup::LowPicture(c)]==base,"each card shows its own skin");
        }
        Check(owners==1,"one character per skin");
    }
    Check(seen.size()==12&&std::size(setup::LookPictures)==78,"skins of every character");
    std::cout<<"PASS r843 lobby shows the chosen skin of both players\n";
    // A skin from another mod is found in the list the game has loaded.
    {
        std::map<std::uintptr_t,std::uint8_t> memory;
        const auto put=[&](std::uintptr_t at,const auto& value){
            std::uint8_t raw[sizeof value];std::memcpy(raw,&value,sizeof value);for(auto b:raw)memory[at++]=b;
        };
        const auto letters=[&](std::uintptr_t at,const std::string& s){for(char c:s)memory[at++]=std::uint8_t(c);memory[at]=0;};
        const auto read=[&](std::uintptr_t at,auto& value){
            std::uint8_t raw[sizeof value];
            for(auto& b:raw){const auto i=memory.find(at++);if(i==memory.end())return false;b=i->second;}
            std::memcpy(&value,raw,sizeof value);return true;
        };
        using Ptr=std::uintptr_t;constexpr std::uint64_t modded=0x1b8811323cbfdd13;
        const std::string lake="streaming/character-select/ellie/ellie-icon-aquarium.png";
        put(0x100,Ptr{0x200});put(0x108,std::int32_t{2});put(0x200,Ptr{0x300});put(0x208,Ptr{0x400});
        put(0x30c,std::uint32_t{1});put(0x338,Ptr{0x500});put(0x500,Ptr{0x520});put(0x508,std::int32_t{1});put(0x520,Ptr{0x600});
        put(0x40c,std::uint32_t{0});put(0x438,Ptr{0x540});put(0x540,Ptr{0x560});put(0x548,std::int32_t{2});
        put(0x560,Ptr{0x600});put(0x568,Ptr{0x700});
        put(0x600,std::uint64_t{5});put(0x610,Ptr{0x800});put(0x700,modded);put(0x710,Ptr{0x900});
        letters(0x800,"streaming/character-select/abby/abby-icon.png");letters(0x900,lake);
        const auto find=[&](std::uint32_t c,std::uint64_t look){return setup::LivePicture(0x100,c,look,read);};
        Check(!setup::KnownLook(modded)&&find(0,modded)==lake,"the added skin's own picture");
        Check(find(1,modded).empty()&&find(2,modded).empty()&&find(0,7).empty()&&find(0,0).empty()&&find(12,modded).empty(),"another character, unknown and empty skins");
        Check(find(1,5)=="streaming/character-select/abby/abby-icon.png"&&find(0,5).empty(),"a picture outside the character's folder is refused");
        Check(setup::LivePicture(0,0,modded,read).empty()&&setup::LivePicture(0x5000,0,modded,read).empty(),"no list");
        letters(0x900,std::string(200,'x'));Check(find(0,modded).empty(),"an endless path is refused");
        letters(0x900,lake+" ");Check(find(0,modded).empty(),"a path with a space is refused");
        letters(0x900,lake);put(0x548,std::int32_t{100000});Check(find(0,modded).empty(),"an impossible count is refused");put(0x548,std::int32_t{2});
        ui::SkinPictures cache;unsigned asked{};bool ready{};
        const auto lookup=[&](std::uint32_t c,std::uint64_t look){++asked;return ready?find(c,look):std::string{};};
        const setup::Seat seat{0,modded,false};
        Check(!cache.Get(seat,1000,lookup)&&!cache.Get(seat,1500,lookup)&&asked==1,"a list that is not loaded is not asked every frame");
        ready=true;const char* found=cache.Get(seat,2000,lookup);
        Check(found&&found==lake&&cache.Get(seat,9000,lookup)==found&&asked==2,"found once and kept");
        Check(!cache.Get({},9000,lookup)&&!cache.Get({0,setup::LookPictures[0].look,false},9000,lookup)&&asked==2,"original skins are not looked up");
        for(bool guest:{false,true}){
            in={};in.joined=true;in.guest=guest;in.mine=seat;in.theirs={0,setup::LookPictures[0].look,true};in.myPicture=found;v=view();
            Check(v.picture[guest][0]==std::string_view(lake)&&v.picture[!guest][0]!=std::string_view(lake),"on the right card");
        }
        in={};in.mine=seat;v=view();Check(v.picture[0][0]==std::string_view(setup::CharacterPictures[0]),"the default outfit when it cannot be found");
    }
    std::cout<<"PASS r844 lobby shows skins added by other mods\n";
    std::cout<<"PASS r835 lobby buttons, names and ready states for both players\n";
}

// The page flow. Substitute only the stack, the widgets and the stock calls.
using setup_menu_tests::Widget;
inline Widget root,lobbyPage,selector,newRun,settings;
inline std::vector<Widget*> pages;
inline std::array<std::uint8_t,0x1650> stack{};
inline unsigned pushes{},selectors{},runs{},pops{},replays{},focuses{};
inline std::array<bool,4> off{},shown{};
inline std::array<std::string,menu::LobbyTexts> drawn{};
inline void Name(Widget& w,std::uint64_t name){Put(w.bytes.data()+0x128,name,8);}
inline void* Stack(){return stack.data();}
inline void* __fastcall Front(void*){return pages.back()->bytes.data();}
inline const char* Free(void*){return nullptr;}
inline bool Push(void*){++pushes;pages.push_back(&lobbyPage);return true;}
inline void __fastcall Pop(void*,std::uint64_t name){
    std::uint64_t at{};Check(pages.size()>1&&native::Read(pages.back()->Address()+0x128,at)&&at==name,"pop only the page on top");
    ++pops;pages.pop_back();
}
inline std::uintptr_t Find(std::uintptr_t page,const char* name){
    if(page!=lobbyPage.Address())return 0;
    for(unsigned i=0;i<4;++i)if(!std::strcmp(name,menu::LobbyButtons[i]))return 0x100+i;
    for(unsigned i=0;i<menu::LobbyTexts;++i)if(!std::strcmp(name,menu::LobbyTextNames[i]))return 0x200+i;
    for(unsigned i=0;i<4;++i){
        if(!std::strcmp(name,menu::LobbyReady[i/2][i%2]))return 0x300+i;
        if(!std::strcmp(name,menu::LobbyPictures[i/2][i%2]))return 0x400+i;
    }
    return 0;
}
inline bool Text(std::uintptr_t at,const char* text){Check(at>=0x200&&at<0x200+menu::LobbyTexts,"known text");drawn[at-0x200]=text;return true;}
inline bool Off(std::uintptr_t at,bool value){off[at-0x100]=value;return true;}
inline std::array<bool,4> marks{};inline std::array<std::string,4> pictured{};inline unsigned pictureCalls{};
inline void Show(std::uintptr_t at,bool value){if(at>=0x300)marks[at-0x300]=value;else shown[at-0x100]=value;}
inline bool Focus(std::uintptr_t at){Check(at==0x101,"start on SELECT CHARACTER");++focuses;return true;}
inline bool Picture(std::uintptr_t at,const char* path){Check(at>=0x400&&at<0x404,"known picture");pictured[at-0x400]=path;++pictureCalls;return true;}
inline void __fastcall Selector(int page){Check(page==5&&shared.flow.Attempt(),"selector page");++selectors;pages.push_back(&selector);}
inline void __fastcall NewRun(int page){Check(page==1,"run type page");++runs;pages.push_back(&newRun);}
inline void __fastcall Stock(void*,const void* message){
    std::uint64_t id{};std::memcpy(&id,message,8);if(id==ui::CharacterChosen)++replays;
}
inline void Frame(unsigned count=1){
    ui::LobbyOps ops{&Stack,&Free,&Push,&Pop,&Find,&Text,&Off,&Show,&Focus,&Picture};
    while(count--){
        ++shared.frames;ui::SetupFrameWith(Scene::Menu,&Free,&Stack,&Pop,[](ui::Panel,std::uint64_t){return false;});
        ui::LobbyFrameWith(Scene::Menu,ops);
    }
}
template<class Done> void Until(Done done,const char* what){
    for(const auto from=GetTickCount64();!done();Sleep(5)){Check(GetTickCount64()-from<3000,what);Frame();}
}
inline void Send(std::uint64_t id){
    std::array<std::uint8_t,0x130> message{};Put(message.data(),id,8);ui::MessageHook(root.bytes.data(),message.data());
}
// As the game does it: the event reaches the lobby page. The run menu never sees it.
inline void Press(unsigned button){
    std::array<std::uint8_t,0x130> message{};Put(message.data(),menu::Sid(menu::LobbyButtons[button]),8);
    ui::LobbyEvent(lobbyPage.bytes.data(),message.data());
}
inline void Choose(std::uint32_t character,std::uint8_t* selection){
    Press(1);Until([&]{return pages.back()==&selector;},"selector opens");Frame(3);
    const auto before=replays;
    Put(selection,character,4);Put(selection+4,900+character,8);Send(ui::CharacterChosen);
    Check(replays==before,"stock never sees the lobby's choice");
    Until([&]{return pages.back()==&lobbyPage&&!ui::lobbyUi.Busy();},"back in the lobby");
    Check(shared.preRun.seat.character==character&&shared.preRun.seat.look==900u+character,"choice kept");
}
inline void Pages(){
    setup::enabled=setup::lobby=true;
    static std::array<std::uint8_t,0x4162cec-0x4144614+28> memory{};
    native::game=reinterpret_cast<std::uintptr_t>(memory.data())-0x4144614;
    auto* selection=memory.data()+memory.size()-28;
    shared.menuHooks=shared.ready=true;shared.local.scene=Scene::Menu;
    root.Init(1);lobbyPage.Init(2);selector.Init(3);newRun.Init(4);settings.Init(5);
    Name(lobbyPage,menu::Sid(menu::LobbyPageName));Name(selector,ui::CharacterPage);Name(newRun,menu::Sid("menu/page-new-run"));
    Name(settings,menu::Sid("menu/page-new-run-difficulty"));
    pages={&root};shared.rogue=root.bytes.data();ui::rootLife=native_address::Weak::Capture(root.Address());
    ui::setupForeground=&Front;ui::originalMessage=&Stock;ui::pageFunction=&Selector;ui::startHostPage=&NewRun;
    auto& s=shared.preRun;
    // Host.
    Check(shared.BeginHosting(),"HOST");ui::lobbyUi.Begin(shared.flow.Attempt());
    Until([]{return ui::lobbyUi.page.Get()!=0;},"lobby opens");
    Frame(4);Check(pushes==1&&focuses==1&&s.hostPage,"one lobby page");
    Until([]{return shown[3];},"buttons drawn");Check(off[0]&&!off[1]&&off[2]&&!off[3],"no start and no code yet");
    Press(0);Frame(4);Check(!runs,"START RUN refused alone");
    Send(menu::Sid(menu::LobbyButtons[3]));Check(shared.flow.Attempt()==ui::lobbyUi.ticket&&shared.lobbyPresses[3]==0,"the run menu does not answer for the lobby");
    {std::array<std::uint8_t,0x130> m{};Put(m.data(),menu::Sid(menu::LobbyButtons[3]),8);ui::LobbyEvent(root.bytes.data(),m.data());
     Check(shared.flow.Attempt()==ui::lobbyUi.ticket&&shared.lobbyPresses[3]==0,"another page cannot press LEAVE");}
    // Back out of the selector, then choose.
    Press(1);Until([]{return pages.back()==&selector;},"selector opens");Frame(3);pages.pop_back();
    Until([]{return !ui::lobbyUi.Busy();},"selector closed with Back");Check(!s.seat.Chosen()&&!pops,"nothing chosen");
    Send(ui::CharacterChosen);Check(!s.seat.Chosen()&&!replays,"a late choice after Back is dropped");
    Choose(1,selection);Check(s.seat.ready&&pops==1,"the host is ready with its character");
    // A partner arrives.
    Check(shared.flow.OpenSetup(),"partner verified");
    {std::lock_guard lock(shared.mutex);s.link.verified=true;s.link.theirs={0,5,false};}
    Press(0);Frame(6);Check(!runs,"START RUN refused until the partner is ready");
    {std::lock_guard lock(shared.mutex);s.link.theirs.ready=true;}
    Until([]{return !off[0]&&marks[2]&&marks[3];},"start available");
    Check(marks[0]&&marks[1]&&drawn[menu::GuestState].empty()&&pictured[0].ends_with("abby-icon.png")&&pictured[2].ends_with("ellie-icon.png")&&
          pictured[1]==menu::NoPicture&&pictured[3]==menu::NoPicture&&pictureCalls==6,"both cards, each picture set once");
    Press(0);Until([]{return pages.back()==&newRun;},"run settings");Frame(3);Check(runs==1&&s.seat.starting,"guest is told");
    // Back to the lobby.
    pages.pop_back();Until([]{return !ui::lobbyUi.Busy();},"back from the run settings");Frame();Check(!s.seat.starting&&s.Active(),"lobby kept");
    // Back from the summary closes the settings but not the lobby.
    Press(0);Until([]{return pages.back()==&newRun;},"run settings again");Frame(3);
    ui::TrackSetupPage();pages.push_back(&settings);Frame(3);
    {std::lock_guard lock(shared.mutex);Check(ui::LobbyBack(),"summary Back");}
    Until([]{return pages.back()==&lobbyPage&&!ui::lobbyUi.Busy();},"settings closed");Check(pops==3&&s.Active()&&!replays,"both settings pages closed");
    // The partner takes ready back while the host is in the settings.
    Press(0);Until([]{return pages.back()==&newRun;},"third start");Frame(3);
    {std::lock_guard lock(shared.mutex);s.link.theirs.ready=false;}
    Until([]{return pages.back()==&lobbyPage&&!ui::lobbyUi.Busy();},"returned");
    Until([]{return drawn[menu::Status].starts_with("Your partner is no longer ready.");},"reason shown");
    Check(!ui::LobbySkipsSelector(),"no start from the lobby itself");
    // The character page is answered from the lobby.
    {std::lock_guard lock(shared.mutex);s.link.theirs.ready=true;}
    Until([]{return !off[0];},"start available again");
    Press(0);Until([]{return pages.back()==&newRun;},"last start");Frame(3);
    std::memset(selection,0,28);
    Check(ui::LobbySkipsSelector(),"character page skipped");Frame(3);
    Check(replays==1&&s.link.ready&&s.link.character==1&&Get(selection,4)==1&&Get(selection+4,8)==901,"saved choice confirmed once");
    // LEAVE closes everything the lobby opened.
    {std::lock_guard lock(shared.mutex);shared.Cancel();}
    Until([]{return pages.size()==1&&!shared.unwindSetup;},"all pages closed");
    Check(!s.Active()&&!ui::lobbyUi.ticket&&shared.flow.State()==Stage::Solo,"left");
    // Guest.
    shared.Apply(shared.flow.EnterAddress(true));auto ticket=shared.flow.Attempt();
    Check(shared.BeginJoining(ticket,*setup::Invite::Read(L"127.0.0.1:28771"),GetTickCount64()),"JOIN");
    s.link.verified=true;shared.Apply(shared.flow.Available(ticket,true,true));
    off={};shown={};pushes=pops=0;
    Check(ui::OpenSelector(Scene::Menu)&&selectors==2,"lobby instead of the selector");
    Until([]{return ui::lobbyUi.page.Get()!=0&&shown[2];},"guest lobby");
    Check(pushes==1&&s.guestPage&&off[0]&&!off[1]&&!off[2]&&!shown[3],"guest buttons");
    Press(0);Check(!s.seat.ready,"READY needs a character");
    Choose(4,selection);Check(!s.seat.ready,"choosing is not ready");
    Press(0);Check(s.seat.ready,"READY");Press(0);Check(!s.seat.ready,"taken back");Press(0);
    Press(3);Check(s.Active(),"hidden button does nothing");
    {std::lock_guard lock(shared.mutex);s.link.theirs={1,5,true,true};}
    Press(0);Press(1);Frame(4);Check(s.seat.ready&&selectors==3,"held while the host starts");
    {std::lock_guard lock(shared.mutex);shared.CommitLobby();Check(shared.flow.State()==Stage::Selecting,"not before the launch");
     s.link.theirs.launched=true;shared.CommitLobby();}
    Check(shared.flow.State()==Stage::WaitingHost&&s.link.ready&&s.link.character==4&&s.link.look==904,"choice committed once the host launched");
    Frame(3);Check(ui::setupPanel==ui::Panel::None&&s.Active(),"no extra box over the lobby");
    Press(2);Until([]{return pages.size()==1&&!shared.unwindSetup;},"guest left");Check(!s.Active()&&!ui::lobbyUi.ticket,"clean");
    // The guest keeps its saved run at the overwrite question: that ends the join, as without the lobby.
    for(bool answered:{false,true}){
        shared.Apply(shared.flow.EnterAddress(true));ticket=shared.flow.Attempt();
        Check(shared.BeginJoining(ticket,*setup::Invite::Read(L"127.0.0.1:28771"),GetTickCount64()),"JOIN again");
        s.link.verified=true;shared.Apply(shared.flow.Available(ticket,true,true));
        off={};shown={};Check(ui::OpenSelector(Scene::Menu),"lobby again");
        Until([]{return ui::lobbyUi.page.Get()!=0&&shown[2];},"guest lobby again");
        Choose(2,selection);Press(0);
        {std::lock_guard lock(shared.mutex);s.link.theirs={1,9,true,true,true};shared.CommitLobby();}
        Check(shared.flow.StartTogether(100),"both start");shared.Apply(shared.flow.Rules(shared.flow.Attempt(),true,true,100));
        Check(shared.flow.State()==Stage::ConfirmingRun,"guest confirms its run");
        const auto message=[](std::uint64_t id,std::uint64_t first,std::uint64_t second){
            alignas(16) std::array<std::uint8_t,0x130> m{};
            Put(m.data(),id,8);Put(m.data()+0x128,2,2);Put(m.data()+0x34,4,2);Put(m.data()+0x44,4,2);
            Put(m.data()+0x28,first,8);Put(m.data()+0x38,second,8);ui::MessageHook(root.bytes.data(),m.data());
        };
        if(answered)message(menu::Sid("messageBoxCancel"),ui::OverwriteRun,0);
        message(menu::Sid("popped"),ui::RunPromptPage,ui::OverwriteRun);
        {std::lock_guard lock(shared.mutex);ui::ResolvePromptReturns();}
        Check(shared.flow.State()==Stage::Solo&&!s.Active(),"declined run ends the join at once");
        Until([]{return pages.size()==1&&!shared.unwindSetup&&!ui::lobbyUi.ticket;},"back at the menu");
    }
    // The page never appears.
    Check(shared.flow.State()==Stage::Solo&&shared.BeginHosting(),"HOST again");ui::lobbyUi.Begin(shared.flow.Attempt());
    ui::LobbyOps broken{&Stack,&Free,[](void*){return false;},&Pop,&Find,&Text,&Off,&Show,&Focus,&Picture};
    ui::LobbyFrameWith(Scene::Menu,broken);
    Check(shared.flow.State()==Stage::Failed&&shared.flow.Error()==Failure::MenuTransition,"reported when the page cannot open");
    std::cout<<"PASS r835 lobby pages: choose, start, back, ready taken back, character page skipped, leave, guest commit\n";
}
inline void Run(){AddedField();Document();Messages();Views();Pages();}
}
