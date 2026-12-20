#pragma once
namespace finished_target_tests {
using namespace paired_melee_hit_tests;
namespace ft=standalone::finished_target;
namespace pd=standalone::player_dodge;
namespace en=standalone::enemies;
using ft::Seat;
constexpr Id chest=nr_runner::Sid("switchblade-chest-finisher-sync");
constexpr Id light=nr_runner::Sid("abby-1h-blunt-light-1");
constexpr Id transfer=nr_runner::Sid("1h-blunt-far-finisher-transfer");

inline void Life(){
    ft::Ledger table;
    nr_enemy::View v{};v.key={1,2,3,4,5,6};v.peerId=7;v.paired=true;
    gc::Actor actor{{8,9},5};
    Require(table.Observe(11,v,actor)==Seat::None,"unclaimed target");
    Require(table.Observe(11,v,actor,Seat::Physical)==Seat::Physical,"first physical finish");
    Require(table.Observe(11,v,actor,Seat::Partner)==Seat::Physical,"late signed terminal cannot take the pair");
    const auto check=[&](const nr_enemy::View& other){Require(table.Observe(11,other,actor)==Seat::None,"different life");};
    auto other=v;++other.key.occurrence;check(other);
    other=v;++other.key.book;check(other);
    other=v;++other.key.spawner;check(other);
    other=v;++other.peerId;check(other);
    other=v;other.friendly=true;check(other);
    auto replacement=actor;++replacement.handle.generation;
    Require(table.Observe(11,v,replacement)==Seat::None&&table.Observe(12,v,actor)==Seat::None,"generation and session");
    ++actor.handle.slot;
    Require(table.Observe(11,v,actor)==Seat::None,"replaced slot");
    pd::Move m{};m.hostId=5;m.guestId=7;m.spawner=4;m.witnessedPair=true;m.episode=m.serial=110;
    for(const auto name:{transfer,light,nr_runner::Sid("switchblade-chest-finisher")}){
        m.name=name;Require(!pd::TerminalStage(m),"approach or light attack cannot finish a life");
    }
    m.name=chest;
    Require(pd::TerminalStage(m),"signed terminal move");
    m.ended=true;Require(!pd::TerminalStage(m),"END alone");m.ended=false;
    m.witnessedPair=false;Require(!pd::TerminalStage(m),"unconfirmed target");m.witnessedPair=true;
    const auto clips=standalone::terminal_tracks::pairs[0];
    m.name=light;
    m.performers=standalone::r97_melee::NativePair{{light,clips[0],1,0},{light,clips[1],2,1}};
    Require(pd::TerminalStage(m),"authored lethal clip pair");
    m.performers->player.role=1;m.performers->infected.role=0;
    Require(!pd::TerminalStage(m),"enemy initiator cannot claim a player finish");
    std::puts("PASS r686 terminal roles, first claimant, actor generation, occurrence and session");
}
inline bool LightSelection(mem::Handle handle){
    std::array<Id,40> def{};std::array<Id,10> args{};
    def[0]=light;args[0]=Address(def);
    Put(Address(args)+8,mem::Seat(0));Put(Address(args)+24,handle);
    return gate::Selection(Address(args));
}
inline void Physical(impact_release_tests::Contact& c,const nr_enemy::View& v,Id pool){
    const auto actor=c.pair.defender;
    const auto handle=actor.handle;
    const auto scope=en::scopeVersion.load();
    // Isolate the recorded crossing from the remaining death and successor fixtures.
    en::scopeVersion=scope+50000;
    const auto version=en::scopeVersion.load();
    Require(!gate::FinishedTarget(actor.id)&&!LightSelection(handle)&&!SelectPair(handle,chest),"first selection remains available");
    Require(ft::ledger.Observe(version,v,actor,Seat::Partner)==Seat::Partner,"partner confirmed");
    Require(gate::FinishedTarget(actor.id)&&LightSelection(handle)&&SelectPair(handle,chest)&&
        SelectPair(handle,nr_runner::Sid("switchblade-chest-finisher"),false),"miss on cache, light follow-up, terminal or intro");
    Require(FullHealth(pool)==1&&!SelectPair(handle,chest,true,1)&&
        !SelectPair(handle,standalone::grapple_rescue::Moves[0].sync),"no debit, replay or rescue interference");
    Require(SelectPair(handle,nr_runner::Sid("meatshield-abby-pistol-whip-finisher")),"second shield kill");
    const auto body=c.pair.defenderBody;
    Put(body+0x610,Id{});Require(LightSelection(handle),"no health sample after confirmation");Put(body+0x610,pool);
    alignas(16) std::array<std::byte,0x620> moved{};
    const auto other=Address(moved);
    Put(other+0x80,handle.slot);Put(other+0x94,handle.generation);Put(other+0xc0,actor.id);Put(handle.slot+8,other);
    Require(gate::FinishedTarget(actor.id)&&LightSelection(handle),"same handle after relocation");
    Put(handle.slot+8,body);
    en::scopeVersion=scope;
    Require(!gate::FinishedTarget(actor.id)&&!LightSelection(handle),"scope change reopens");
    std::puts("PASS r686 confirmed partner at one HP, cached light swing, intro, terminal, relocation and ordinary miss");
}
}
