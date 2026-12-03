#pragma once
// The friend's character on this PC is P2: a real player with its own inventory, health and clip.
// The game's player natives act on whichever player is the script context's ContextPlayer, so the
// same calls a script makes reach P2 inside that context (0x1ff4810). The original mod repeats a
// run's weapons for P2 the same way. So this PC tells the other what its own player has and does,
// and the other applies it to its P2:
// - Weapons: anything the friend has that P2 here doesn't is given to it with give-player-weapon,
//   so the bridge's weapon follow can draw it. Fresh complete inventory pages also remove inherited
//   extras and replicate physical holster selections. Its art is loaded first:
//   a weapon nobody here uses has none, so it wouldn't show, and the magazine it ejects crashed the
//   game in dev7. A weapon whose art isn't known is never given.
// - Reloads: when the friend starts reloading, by button or by running dry, P2 here does too. As
//   ss-afm-horse-controller-horse does it: a clip with no room is emptied first, with ammo to reload from.
//   Only with the art of what's in its hands loaded.
// - In co-op, the owner reports actual health loss. The remote copy mirrors that health through
//   the setter so its local player HUD and hurt voice are not triggered a second time.
//   The minimum visual-copy health is 1 while this character is active.
// The script thread reads and calls the game; the network thread only ever touches this book.
#include <cmath>
#include <mutex>
#include "../../run-join/native-encounter-join/join_core.hpp"
#include "../../run-join/native-encounter-join/weapon_art_catalog.hpp"

namespace encounter_join {
inline constexpr std::uint32_t FriendMagic=0x3146524eU; // "NRF1"
inline constexpr std::uint16_t FriendVersion=2;
inline constexpr std::size_t FriendWeaponSlots=40,FriendHolsterSlots=4,FriendHeaderBytes=56+FriendHolsterSlots*8;
inline constexpr std::size_t FriendPayloadBytes=FriendHeaderBytes+FriendWeaponSlots*8,FriendWireBytes=FriendPayloadBytes+MacBytes;
static_assert(FriendWireBytes!=WireBytes && FriendWireBytes<RulesWireBytes);
inline constexpr std::uint64_t FriendPollMs=50,FriendSendMs=100,FriendWeaponsMs=250,FriendHealthMs=200,FriendFreshMs=1000,FriendGiveRetryMs=2000;
inline constexpr std::uint64_t FriendArtPollMs=250,FriendArtSettleMs=1000,FriendArtLateMs=30000;
inline constexpr std::uint8_t FriendMaxGives=3;
inline constexpr std::int32_t FriendMaxDamage=60;
inline constexpr std::uint8_t FriendHasHealth=1,FriendHasElapsed=2,FriendReady=4,FriendHasInventory=8,FriendHasHolsters=16,FriendFlagBits=31;

struct FriendPage {
    Role role{Role::Host};
    std::uint64_t sender{},receiver{};
    std::uint32_t seq{},serial{},reloads{},hits{};
    std::int32_t hitDamage{},health{},elapsedMs{};
    std::uint8_t flags{},count{};
    std::array<std::uint64_t,FriendWeaponSlots> weapons{};
    std::array<std::uint64_t,FriendHolsterSlots> holsters{};
    bool operator==(const FriendPage&) const=default;
};
using FriendPayload=std::array<std::uint8_t,FriendPayloadBytes>;
inline FriendPayload EncodeFriend(const FriendPage& p) {
    FriendPayload out{};std::size_t at=0;
    auto put=[&](std::uint64_t value,std::size_t bytes){for(std::size_t i=0;i<bytes;++i)out[at++]=static_cast<std::uint8_t>(value>>(i*8));};
    put(FriendMagic,4);put(FriendVersion,2);put(p.count,1);put(static_cast<std::uint8_t>(p.role),1);
    put(p.sender,8);put(p.receiver,8);put(p.seq,4);put(p.serial,4);put(p.reloads,4);put(p.hits,4);
    put(static_cast<std::uint32_t>(p.hitDamage),4);put(static_cast<std::uint32_t>(p.health),4);put(static_cast<std::uint32_t>(p.elapsedMs),4);
    put(p.flags,1);put(0,3);
    for(const auto id:p.weapons)put(id,8);
    for(const auto id:p.holsters)put(id,8);
    return out;
}
inline bool DecodeFriend(std::span<const std::uint8_t> in,FriendPage& p) {
    if(in.size()!=FriendPayloadBytes)return false;
    std::size_t at=0;
    auto get=[&](std::size_t bytes){std::uint64_t value=0;for(std::size_t i=0;i<bytes;++i)value|=static_cast<std::uint64_t>(in[at++])<<(i*8);return value;};
    if(get(4)!=FriendMagic || get(2)!=FriendVersion)return false;
    const auto count=get(1),role=get(1);
    if(count>FriendWeaponSlots || role<1 || role>2)return false;
    FriendPage d;
    d.count=static_cast<std::uint8_t>(count);d.role=static_cast<Role>(role);
    d.sender=get(8);d.receiver=get(8);
    if(!d.sender)return false;
    d.seq=static_cast<std::uint32_t>(get(4));d.serial=static_cast<std::uint32_t>(get(4));d.reloads=static_cast<std::uint32_t>(get(4));d.hits=static_cast<std::uint32_t>(get(4));
    d.hitDamage=static_cast<std::int32_t>(get(4));d.health=static_cast<std::int32_t>(get(4));d.elapsedMs=static_cast<std::int32_t>(get(4));
    const auto flags=get(1),padding=get(3);
    if(flags>FriendFlagBits || padding)return false;
    d.flags=static_cast<std::uint8_t>(flags);
    for(std::size_t i=0;i<FriendWeaponSlots;++i) {
        d.weapons[i]=get(8);
        // The rest of a page is empty, so a page reads only one way.
        if(i<count?!d.weapons[i]:d.weapons[i]!=0)return false;
        if(i<count)for(std::size_t j=0;j<i;++j)if(d.weapons[j]==d.weapons[i])return false;
    }
    for(auto& id:d.holsters)id=get(8);
    if((d.flags&FriendHasHolsters)&&!(d.flags&FriendHasInventory))return false;
    for(const auto id:d.holsters){
        if(!(d.flags&FriendHasHolsters)){if(id)return false;}
        else if(id&&std::find(d.weapons.begin(),d.weapons.begin()+d.count,id)==d.weapons.begin()+d.count)return false;
    }
    p=d;
    return true;
}
// What one read of this PC's player found.
struct FriendLocal {
    bool known{},reloading{},weaponsRead{},holstersRead{};
    std::int32_t health{};
    std::uint8_t count{};
    std::array<std::uint64_t,FriendWeaponSlots> weapons{};
    std::array<std::uint64_t,FriendHolsterSlots> holsters{};
};
struct FriendInventoryResult {std::uint64_t removed{},selected{},refreshed{},deferred{};};
struct FriendLink {std::uint32_t sequence{};bool active{},inventoryOnly{};};
// dev12: hub inventory starts once both PCs have a run loaded and the bridge is armed in the hub. The two
// boards need not match: P2's live inventory is what P2 holds. dev11 also required matching boards, and in
// its test they differed, so Tommy's copy never received the rifle P2 drew.
struct HubView {bool bridgeKnown{},hub{},armed{},localBoard{},peerBoard{},boardsMatch{};};
inline bool HubInventoryReady(const HubView& v){return v.bridgeKnown&&v.hub&&v.armed&&v.localBoard&&v.peerBoard;}
inline FriendLink PlayerInventoryLink(std::uint32_t encounter,bool following,bool linked,bool matchingHub){
    if(!linked)return {};
    if(matchingHub)return {0x80000000u|encounter,true,true};
    return {encounter,following&&encounter!=0,false};
}
enum class FriendReload : std::uint8_t {NoWeapon,AlreadyReloading,NoArt,Played,PlayedEmptied};
enum class FriendArt : std::uint8_t {Unknown,Loading,Loaded};
inline std::uint64_t WeaponPackageId(const char* name) {
    std::uint64_t id=0xcbf29ce484222325ULL;
    for(;*name;++name){id^=static_cast<unsigned char>(*name);id*=0x100000001b3ULL;}
    return id;
}
// What a weapon's art needs here. Each package is wanted once and held for the process, so a weapon
// on screen never loses its art. Script thread only.
class WeaponArt {
    std::array<bool,WeaponPackages.size()> wanted_{};
public:
    template<class Packages> FriendArt Step(Packages& packages,std::uint64_t weapon) {
        const auto* plan=FindWeaponArt(weapon);
        if(!plan)return FriendArt::Unknown;
        bool loaded=true;
        for(std::uint8_t i=0;i<plan->count;++i) {
            const auto index=plan->packages[i];
            const auto* name=WeaponPackages[index];
            if(!wanted_[index]) {
                if(!packages.Want(name)){loaded=false;continue;}
                wanted_[index]=true;
            }
            if(!packages.Loaded(name))loaded=false;
        }
        return loaded?FriendArt::Loaded:FriendArt::Loading;
    }
};
class FriendBook {
    struct Given {
        std::uint64_t id{},due{},artAskedAt{},artLoadedAt{};
        std::uint8_t tries{};
        bool have{},noArt{},artLate{};
    };
    mutable std::mutex lock_;
    bool act_{true},stopped_{},following_{},haveThem_{},healthKnown_{},wasReloading_{},elapsedKnown_{},readyHere_{};
    Role role_{Role::Join};
    std::uint32_t seq_{},serial_{},theirSerial_{},reloads_{},hits_{},reloadsSeen_{},hitsSeen_{};
    std::int32_t hitDamage_{},health_{},elapsedMs_{};
    std::uint8_t mineCount_{};
    std::uint64_t theirSender_{},sentAt_{},theirAt_{};
    std::array<std::uint64_t,FriendWeaponSlots> mine_{};
    std::array<std::uint64_t,FriendHolsterSlots> mineHolsters_{};
    bool inventoryKnown_{},holstersKnown_{},inventoryOnly_{};
    std::uint64_t inventoryAt_{},inventoryRemoved_{},holstersSelected_{},holstersRefreshed_{},inventoryDeferred_{};
    FriendPage their_{};
    std::array<Given,FriendWeaponSlots> given_{};
    std::uint64_t polls_{},pagesSent_{},pagesReceived_{},pagesOther_{},given_count_{},giveFailed_{},alreadyHad_{},reloadsPlayed_{},reloadsEmptied_{},reloadsRefused_{},
        reloadsNoArt_{},noArt_{},artLate_{},copyChanges_{},hitsPlayed_{},hitsMirrored_{},hitsRefused_{},healthSet_{},copyMissing_{};
    // Only the one thread inside AfterFrame touches these.
    std::atomic<bool> polling_{};
    std::uint64_t polledAt_{},weaponsAt_{},healthAt_{},copySeen_{};
    template<class Natives> void Poll(Natives& natives,std::uint64_t now) {
        {
            std::lock_guard guard(lock_);
            if(!following_ || stopped_)return;
            ++polls_;
        }
        FriendLocal local;
        const bool readWeapons=now-weaponsAt_>=FriendWeaponsMs;
        natives.ReadMine(local,readWeapons);
        if(readWeapons)weaponsAt_=now;
        const bool paused=natives.Paused();
        bool reload=false,hit=false,mirror=false;
        std::int32_t damage=0,friendHealth=0,confirmedHealth=0;
        std::uint64_t check=0,checkLoadedAt=0;
        std::uint32_t checkSlot=0;
        bool reconcile=false;FriendPage inventoryPage;
        {
            std::lock_guard guard(lock_);
            if(local.known) {
                if(local.reloading && !wasReloading_)++reloads_;
                wasReloading_=local.reloading;
                if(healthKnown_ && local.health<health_){++hits_;hitDamage_=health_-local.health;}
                health_=local.health;healthKnown_=true;
            }
            if(readWeapons){inventoryKnown_=local.weaponsRead;holstersKnown_=local.weaponsRead&&local.holstersRead;}
            if(local.weaponsRead){mineCount_=local.count;mine_=local.weapons;mineHolsters_=local.holsters;}
            if(act_ && !paused && haveThem_) {
                if((their_.flags&FriendHasInventory)&&now>=theirAt_&&now-theirAt_<=FriendFreshMs&&now-inventoryAt_>=FriendWeaponsMs){
                    inventoryAt_=now;inventoryPage=their_;reconcile=true;}
                if(!inventoryOnly_){
                    if(their_.reloads!=reloadsSeen_){reloadsSeen_=their_.reloads;reload=true;}
                    if(their_.hits!=hitsSeen_){hitsSeen_=their_.hits;hit=true;confirmedHealth=their_.health;damage=(std::clamp)(their_.hitDamage,1,FriendMaxDamage);}
                    if((their_.flags&FriendHasHealth) && now-healthAt_>=FriendHealthMs){healthAt_=now;mirror=true;friendHealth=(std::max)(their_.health,1);}
                }
                for(std::uint32_t i=0;i<their_.count && !check;++i) {
                    const auto& g=given_[i];
                    if(!g.have && !g.noArt && g.tries<FriendMaxGives && now>=g.due){check=g.id;checkSlot=i;checkLoadedAt=g.artLoadedAt;}
                }
            }
        }
        if(reload || hit || mirror || check || reconcile) {
            if(!natives.EnterCopy()) {
                std::lock_guard guard(lock_);
                ++copyMissing_;
            } else {
                const auto copyIs=natives.CopyIdentity();
                bool had=false,gave=false,played=false,emptied=false,refused=false,noArt=false,set=false,hitLanded=false;
                FriendArt art=FriendArt::Unknown;
                FriendInventoryResult inventoryResult;
                if(check) {
                    had=natives.CopyHas(check);
                    // Even for one P2 has: it may have come another way, and a reload needs its art.
                    art=natives.Art(check);
                    if(!had && art==FriendArt::Loaded && checkLoadedAt && now-checkLoadedAt>=FriendArtSettleMs){natives.CopyGive(check);gave=true;}
                }
                if(reload) {
                    const auto result=natives.CopyReload();
                    played=result==FriendReload::Played || result==FriendReload::PlayedEmptied;
                    emptied=result==FriendReload::PlayedEmptied;
                    refused=!played;
                    noArt=result==FriendReload::NoArt;
                }
                if(hit){
                    if constexpr(requires{natives.ConfirmedPeerHealth(their_.health);}){
                        // Snapshot the owner-confirmed health under the same lock that consumed its hit counter.
                        hitLanded=natives.ConfirmedPeerHealth(confirmedHealth);
                    }else hitLanded=natives.CopyHit(damage);
                }
                if(mirror)set=natives.CopyHealth(friendHealth);
                if(reconcile){
                    bool current=false;{std::lock_guard guard(lock_);current=following_&&!stopped_&&haveThem_&&their_.sender==inventoryPage.sender
                        &&their_.seq==inventoryPage.seq&&their_.weapons==inventoryPage.weapons&&their_.holsters==inventoryPage.holsters&&their_.flags==inventoryPage.flags;}
                    if(current)inventoryResult=natives.CopyInventory(inventoryPage,now);
                }
                natives.LeaveCopy();
                std::lock_guard guard(lock_);
                inventoryRemoved_+=inventoryResult.removed;holstersSelected_+=inventoryResult.selected;
                holstersRefreshed_+=inventoryResult.refreshed;inventoryDeferred_+=inventoryResult.deferred;
                if(check) {
                    auto& g=given_[checkSlot];
                    if(g.id==check) {
                        if(!g.artAskedAt)g.artAskedAt=now;
                        if(art!=FriendArt::Loaded)g.artLoadedAt=0;
                        else if(!g.artLoadedAt)g.artLoadedAt=now;
                        g.due=now+FriendArtPollMs;
                        if(had && art!=FriendArt::Loading){g.have=true;++alreadyHad_;}
                        else if(!had && art==FriendArt::Unknown){g.noArt=true;++noArt_;}
                        else if(gave) {
                            g.due=now+FriendGiveRetryMs;
                            if(++g.tries>=FriendMaxGives)++giveFailed_;
                            ++given_count_;
                        }
                        if(art==FriendArt::Loading && !g.artLate && now-g.artAskedAt>=FriendArtLateMs){g.artLate=true;++artLate_;}
                    }
                }
                // A respawned P2 is a new character, with nothing on it yet.
                if(copyIs && copyIs!=copySeen_) {
                    if(copySeen_) {
                        ++copyChanges_;
                        for(auto& g:given_){g.have=false;g.tries=0;g.due=0;}
                    }
                    copySeen_=copyIs;
                }
                if(played)++reloadsPlayed_;
                if(emptied)++reloadsEmptied_;
                if(refused)++reloadsRefused_;
                if(noArt)++reloadsNoArt_;
                if(hitLanded){
                    if constexpr(requires{natives.ConfirmedPeerHealth(confirmedHealth);})++hitsMirrored_;
                    else ++hitsPlayed_;
                }
                else if(hit)++hitsRefused_;
                if(set)++healthSet_;
            }
        }
        if(natives.Faulted()) {
            std::lock_guard guard(lock_);
            stopped_=true;
        }
    }
    void ListTheirs() {
        // A weapon stays known across pages, so an unchanged list isn't checked again.
        std::array<Given,FriendWeaponSlots> next{};
        for(std::uint8_t i=0;i<their_.count;++i) {
            next[i].id=their_.weapons[i];
            for(const auto& g:given_)if(g.id==next[i].id){next[i]=g;break;}
        }
        given_=next;
    }
public:
    void Configure(Role role,bool act) {
        std::lock_guard guard(lock_);
        role_=role;act_=act;
    }
    void Link(std::uint32_t seq,bool following,bool inventoryOnly=false) {
        std::lock_guard guard(lock_);
        following_=following;inventoryOnly_=inventoryOnly;
        if(seq==seq_)return;
        seq_=seq;haveThem_=false;healthKnown_=false;wasReloading_=false;elapsedKnown_=false;readyHere_=false;theirSerial_=0;theirSender_=0;given_={};
        inventoryKnown_=holstersKnown_=false;mineHolsters_={};
    }
    // Network thread: this PC's time since its load, for the other PC to compare.
    void SetElapsed(bool known,std::int32_t elapsedMs) {
        std::lock_guard guard(lock_);
        elapsedKnown_=known;elapsedMs_=elapsedMs;
    }
    // Network thread: how far the other PC's game clock is since its load, right now.
    bool PeerElapsed(std::uint64_t now,std::int64_t& elapsedMs) const {
        std::lock_guard guard(lock_);
        if(!haveThem_ || !(their_.flags&FriendHasElapsed) || now-theirAt_>FriendFreshMs)return false; // a clock behind it wraps, and is stale
        elapsedMs=static_cast<std::int64_t>(their_.elapsedMs)+static_cast<std::int64_t>(now-theirAt_);
        return true;
    }
    // Network thread: tells the other PC this one is ready to start.
    void SetReady(bool ready) {
        std::lock_guard guard(lock_);
        readyHere_=ready;
    }
    // Network thread: the other PC has said it's ready, in a page that's still fresh.
    bool PeerReady(std::uint64_t now) const {
        std::lock_guard guard(lock_);
        return haveThem_ && (their_.flags&FriendReady) && now-theirAt_<=FriendFreshMs;
    }
    // Network thread: everything the friend has is on P2, or never will be.
    bool WeaponsSettled() const {
        std::lock_guard guard(lock_);
        if(!act_ || stopped_)return true;
        if(!haveThem_)return false;
        for(std::uint8_t i=0;i<their_.count;++i) {
            const auto& g=given_[i];
            if(!g.have && !g.noArt && g.tries<FriendMaxGives)return false;
        }
        return true;
    }
    // Script thread, after the once-a-frame native. Stops here on all but a few frames.
    template<class Natives> void AfterFrame(Natives& natives,std::uint64_t caller,std::uint64_t symbol) {
        if(caller!=VmCallSite || !symbol || polling_.exchange(true))return;
        const auto now=natives.Tick();
        if(now-polledAt_>=FriendPollMs){polledAt_=now;Poll(natives,now);}
        polling_.store(false);
    }
    bool Build(std::uint64_t now,bool peerPresent,std::uint64_t sender,std::uint64_t receiver,FriendPage& page) {
        std::lock_guard guard(lock_);
        if(!following_ || !peerPresent || !healthKnown_ || (sentAt_ && now-sentAt_<FriendSendMs))return false;
        sentAt_=now;
        page={};
        page.role=role_;page.sender=sender;page.receiver=receiver;page.seq=seq_;page.serial=++serial_;
        page.reloads=reloads_;page.hits=hits_;page.hitDamage=hitDamage_;page.health=health_;page.elapsedMs=elapsedMs_;
        page.flags=static_cast<std::uint8_t>(FriendHasHealth|(elapsedKnown_?FriendHasElapsed:0)|(readyHere_?FriendReady:0)
            |(inventoryKnown_?FriendHasInventory:0)|(holstersKnown_?FriendHasHolsters:0));
        if(inventoryKnown_){page.count=mineCount_;page.weapons=mine_;}
        if(holstersKnown_)page.holsters=mineHolsters_;
        ++pagesSent_;
        return true;
    }
    void Receive(const FriendPage& page,std::uint64_t now) {
        std::lock_guard guard(lock_);
        ++pagesReceived_;
        if(page.seq!=seq_ || !seq_){++pagesOther_;return;}
        if(theirSender_==page.sender && page.serial<=theirSerial_){++pagesOther_;return;}
        const bool first=!haveThem_ || theirSender_!=page.sender;
        theirSender_=page.sender;theirSerial_=page.serial;
        const bool listChanged=first || page.count!=their_.count || page.weapons!=their_.weapons;
        their_=page;theirAt_=now;haveThem_=true;
        // Only what happens from here on: a start or a reconnect replays nothing.
        if(first){reloadsSeen_=page.reloads;hitsSeen_=page.hits;}
        if(listChanged)ListTheirs();
    }
    std::string Json() const {
        std::lock_guard guard(lock_);
        const auto num=[](std::uint64_t v){return std::to_string(v);};
        std::uint32_t have=0,waiting=0;
        for(std::uint8_t i=0;i<their_.count;++i) {
            if(given_[i].have)++have;
            else if(!given_[i].noArt && !given_[i].artLoadedAt)++waiting;
        }
        std::string out="{\"act\":";out+=act_?"true":"false";
        out+=",\"stopped\":";out+=stopped_?"true":"false";
        out+=",\"seq\":"+num(seq_)+",\"polls\":"+num(polls_)+",\"pagesSent\":"+num(pagesSent_)+",\"pagesReceived\":"+num(pagesReceived_)+",\"pagesOther\":"+num(pagesOther_);
        out+=",\"weaponsHere\":"+num(mineCount_)+",\"weaponsFriend\":"+num(their_.count)+",\"weaponsCopyHas\":"+num(have)+",\"gives\":"+num(given_count_)+",\"givesGaveUp\":"+num(giveFailed_)+",\"alreadyHad\":"+num(alreadyHad_)
            +",\"weaponsWaitingForArt\":"+num(waiting)+",\"weaponsArtLate\":"+num(artLate_)+",\"weaponsNoArt\":"+num(noArt_)+",\"copyChanges\":"+num(copyChanges_);
        out+=",\"reloadsHere\":"+num(reloads_)+",\"reloadsFriend\":"+num(their_.reloads)+",\"reloadsPlayed\":"+num(reloadsPlayed_)+",\"reloadsEmptied\":"+num(reloadsEmptied_)+",\"reloadsRefused\":"+num(reloadsRefused_)+",\"reloadsNoArt\":"+num(reloadsNoArt_);
        out+=",\"hitsHere\":"+num(hits_)+",\"hitsFriend\":"+num(their_.hits)+",\"hitsPlayed\":"+num(hitsPlayed_)+",\"hitsMirrored\":"+num(hitsMirrored_)+",\"hitsRefused\":"+num(hitsRefused_)+",\"healthHere\":"+std::to_string(health_)+",\"healthFriend\":"+std::to_string(their_.health)+",\"healthSet\":"+num(healthSet_);
        out+=",\"copyMissing\":"+num(copyMissing_)+'}';
        out.pop_back();out+=",\"inventoryRemoved\":"+num(inventoryRemoved_)+",\"holstersSelected\":"+num(holstersSelected_)
            +",\"holstersRefreshed\":"+num(holstersRefreshed_)+",\"inventoryDeferred\":"+num(inventoryDeferred_)+'}';
        return out;
    }
};
}
