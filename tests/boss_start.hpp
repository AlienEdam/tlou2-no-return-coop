#pragma once
#include "../src/boss_test.hpp"
#include "../src/lib/run-join/world-import/fixture_memory.hpp"

namespace boss_start_tests {
namespace bt=standalone::boss_test;
namespace wi=world_import;
namespace nj=native_join;
using Id=std::uint64_t;
using wi::Sid;
using Memory=world_import_fixture::Memory;

inline std::unique_ptr<wi::Target> Board(){
    auto t=std::make_unique<wi::Target>();
    t->settings=wi::Effective(1,795371300,Sid("template-1"),2,{});
    t->count=14;
    for(unsigned i=0;i<14;++i){
        auto& n=t->encounters[i];n.present=wi::Required;
        n.values={Sid("capitol-hill"),0,0,100+i,3,1,Sid("t2r-assault"),200+i,Sid("t2r-capitol-hill-assault")};
    }
    auto& first=t->encounters[0];
    first.values={Sid("street-patrol"),2,0,1958286376,3,3,Sid("t2r-defense"),1110415102,Sid("t2r-street-patrol-defense")};
    first.modifierCount=1;first.modifiers[0]=0x993fdc5323e59fa7ULL;
    first.present|=1u<<wi::Buddy;first.values[wi::Buddy]=Sid("dina");
    t->encounters[4]=first;
    auto& last=t->encounters[13];
    last.values={Sid("infected-theater"),4,0,924408879,0,UINT64_MAX,Sid("t2r-bosses"),2300277370u,Sid("t2r-theater-fight")};
    return t;
}

// Independent local names, reward boxes and arrays, including empty skulls.
inline std::unique_ptr<Memory> Native(const wi::Target& t,Id seat,bool alias=false){
    auto g=std::make_unique<wi::Graph>();
    g->count=t.count;g->requestedStructure=Memory::Root;
    for(unsigned i=0;i<t.count;++i){
        const auto& n=t.encounters[i];
        auto& e=g->encounters[i];e.name=seat+i;
        e.modifierCount=n.modifierCount;e.modifiers=n.modifiers;
        for(unsigned k=0;k<wi::Keys.size();++k){
            if(!(n.present&(1u<<k))&&k!=wi::Manual&&k!=wi::Skulls)continue;
            const auto value=k==wi::Manual?seat+500+i:k==wi::Skulls?seat+200+i:n.values[k];
            e.values[e.fields++]={wi::Keys[k],{value,0,static_cast<std::uint16_t>(wi::Tags[k]),0}};
        }
        std::sort(e.values.begin(),e.values.begin()+e.fields,[](const auto& a,const auto& b){return a.key<b.key;});
    }
    return std::make_unique<Memory>(*g,static_cast<unsigned>(seat),std::pair<unsigned,unsigned>{1,alias?2u:1u});
}
struct Store {
    Memory& memory;
    unsigned calls{},fail{},skip{};
    bool operator()(Id process,Id key,const wi::Box& value,bool existed){
        const auto* c=memory.ByProcess(process);
        if(!c||key==wi::Keys[wi::Manual])return false;
        std::array<wi::Property,wi::MaxFields> props{};
        Id n{};
        if(!memory.ReadBytes(process+0x120,&n,sizeof(n))||n>c->capacity||
           !memory.ReadBytes(c->data,props.data(),n*sizeof(wi::Property)))return false;
        Id at=0;while(at<n&&props[at].key<key)++at;
        if(existed!=(at<n&&props[at].key==key))return false;
        if(++calls==skip)return true;
        if(!value.tag){
            if(!existed)return false;
            for(Id j=at;j+1<n;++j)props[j]=props[j+1];
            --n;
        }else{
            if(!existed){
                if(n==c->capacity)return false;
                for(Id j=n;j>at;--j)props[j]=props[j-1];
                ++n;
            }
            props[at]={key,value};
        }
        for(Id i=0;i<n;++i)memory.Put(c->data+i*sizeof(wi::Property),props[i]);
        memory.Put(process+0x120,n);
        return calls!=fail; // The setter can fail after the store.
    }
};
inline auto Reader(Memory& m){return [&m](Id a,void* p,std::size_t n){return m.ReadBytes(a,p,n);};}

inline std::shared_ptr<const wi::Target> Transfer(const wi::Target& host){
    const auto text=wi::Serialize(host);
    join_flow::Bytes32 key{};key.fill(17);
    nj::Control sender,receiver;sender.Start(key,false);receiver.Start(key,true);
    nj::Presence peer;peer.scene=nj::Scene::Hub;peer.canJoin=peer.boardKnown=true;peer.rules=83;
    Check(ej::DigestFromHex(wi::Sha256Hex(text),peer.board),"host signs the reread board");
    nj::BoardInbox inbox;
    const auto pages=(text.size()+nj::BoardChunk-1)/nj::BoardChunk;
    Check(pages>1,"multi-page board");
    for(std::size_t i=pages;i-->0;){
        const auto offset=i*nj::BoardChunk,count=(std::min)(nj::BoardChunk,text.size()-offset);
        join_flow::Datagram page(nj::BoardHeader+count,0);
        std::memcpy(page.data(),"NJB1",4);
        nj::Put(page.data()+4,text.size(),4);nj::Put(page.data()+8,i,4);nj::Put(page.data()+16,peer.rules,8);
        std::copy(peer.board.begin(),peer.board.end(),page.begin()+24);
        std::memcpy(page.data()+nj::BoardHeader,text.data()+offset,count);
        const auto tag=sender.BoardMac(page);
        page.back()^=1;
        Check(!join_flow::Same(tag,receiver.BoardMac(page)),"changed board page refused");
        page.back()^=1;
        nj::BoardPiece piece{static_cast<unsigned>(text.size()),static_cast<unsigned>(i),peer.rules,peer.board,
                             join_flow::Span(page).subspan(nj::BoardHeader)};
        auto wrong=peer;wrong.board[1]^=1;
        Check(!inbox.Push(piece,wrong)&&!inbox.Get(peer),"wrong offer or incomplete board refused");
        Check(join_flow::Same(tag,receiver.BoardMac(page))&&inbox.Push(piece,peer),"signed page admitted");
    }
    auto target=inbox.Get(peer);++peer.rules;
    Check(target&&*target==host&&!inbox.Get(peer),"complete target bound to host rules and digest");
    return target;
}

inline unsigned Exercise(const wi::Target& original,int choice,std::ostream* receipt=nullptr){
    auto memory=Native(original,1000);
    auto read=Reader(*memory);Store set{*memory};
    auto source=std::make_unique<wi::Graph>();
    auto candidate=std::make_unique<wi::Target>();
    auto work=std::make_unique<wi::BoardWork>();
    const auto bytes=memory->bytes;
    auto good=[](){return true;};
    auto d=bt::Apply(choice,read,set,good,0,Memory::Root,original.settings,*source,*candidate,*work);
    if(receipt){bt::Write(*receipt,d);*receipt<<'\n';}
    if(!bt::Choice(choice).id){
        Check(!d.applied&&!set.calls&&memory->bytes==bytes,"off or unsupported leaves every byte stock");
        return 0;
    }
    const auto& before=original.encounters[0].values;
    const auto& first=candidate->encounters[0];
    const auto room=bt::Choice(choice);
    if(choice==1||choice==2)Check(room.id==(choice==1?0x728547a3a517790dULL:0x1a899f927ca630c0ULL)&&
        room.sub==(choice==1?0x10aa006db946a524ULL:0x19fb201e91c1c949ULL),"original r787 boss values");
    const std::array<Id,12> want{room.id,4,0,before[3],0,UINT64_MAX,0x01eddde6439c46c3ULL,before[7],room.sub};
    Check(d.applied&&d.readback&&d.before==original.encounters[0]&&d.after==first&&first.values==want&&
          first.present==wi::Required&&!first.modifierCount&&set.calls==d.writer.writes,"verified first boss and original seeds");
    auto observed=std::make_unique<wi::Graph>();
    auto reread=std::make_unique<wi::Target>();
    Check(wi::Capture(read,0,Memory::Root,*observed)==wi::Error::None&&wi::FromGraph(*observed,original.settings,*reread)&&
          *reread==*candidate&&observed->count==source->count&&observed->encounters[0].name==source->encounters[0].name&&
          wi::BoardValue(observed->encounters[0],wi::Keys[wi::Manual])==wi::BoardValue(source->encounters[0],wi::Keys[wi::Manual])&&
          std::equal(source->encounters.begin()+1,source->encounters.end(),observed->encounters.begin()+1),
          "first name, personal reward, route count, empty arrays and every later box preserved");
    for(std::size_t i=0;i<work->count;++i)Check(!work->changes[i].route,"only route zero touched");
    const auto incoming=Transfer(*reread);
    auto guest=Native(original,3000);auto guestRead=Reader(*guest);Store guestSet{*guest};
    auto noCreate=[](std::span<const Id>,Id&){return false;};
    const auto result=wi::ImportBoard(guestRead,guestSet,noCreate,good,0,Memory::Root,original.settings,*incoming,*work);
    Check(result.state==wi::BoardResult::Applied&&wi::Capture(guestRead,0,Memory::Root,*observed)==wi::Error::None&&
          wi::Matches(*observed,*reread)&&wi::BoardValue(observed->encounters[0],wi::Keys[wi::Manual]).payload==3500,
          "guest imports only the signed world with guest names and rewards");
    return set.calls;
}

inline void Refusals(const wi::Target& original,unsigned writes){
    for(unsigned fail=0;fail<3;++fail)for(unsigned i=1;i<=writes;++i){
        auto mem=Native(original,1000);auto read=Reader(*mem);
        auto source=std::make_unique<wi::Graph>();
        auto target=std::make_unique<wi::Target>();
        auto work=std::make_unique<wi::BoardWork>();
        Store set{*mem,0,fail==0?i:0,fail==1?i:0};
        auto current=[&](){return fail!=2||set.calls<i;};
        auto d=bt::Apply(2,read,set,current,0,Memory::Root,original.settings,*source,*target,*work);
        Check(!d.applied&&d.writer.state==wi::BoardResult::RolledBack&&d.readback&&d.before==d.after&&
              work->observed==*source,"failed store, missed write or lost owner restores all original boxes");
    }
    for(unsigned fault=0;fault<10;++fault){
        auto altered=std::make_unique<wi::Target>(original);
        auto& final=altered->encounters[13];
        if(fault==0)altered->settings.runTemplate=1;
        if(fault==1)altered->count=13;
        if(fault==2)final.values[8]=bt::Resort.sub;
        if(fault==3)altered->encounters[0].values[6]=bt::Boss;
        if(fault==4)altered->encounters[3]=final;
        if(fault==5)final.values[5]=3;
        auto mem=Native(*altered,1000,fault==6);auto read=Reader(*mem);Store set{*mem};
        const auto bytes=mem->bytes;
        auto source=std::make_unique<wi::Graph>();
        auto target=std::make_unique<wi::Target>();
        auto work=std::make_unique<wi::BoardWork>();
        unsigned checks{};
        auto current=[&](){
            if(++checks==2&&fault==7){
                // Last route changes between planning and the writer's first capture.
                const auto& c=mem->collections.at(1013);
                mem->Put(c.data+8,Id{77});
            }
            return fault!=8;
        };
        if(fault==9)mem->Put(mem->collections.at(1000).data+8+12,std::uint16_t{2});
        auto d=bt::Apply(1,read,set,current,0,Memory::Root,altered->settings,*source,*target,*work);
        Check(!d.applied&&!set.calls&&(fault==7||fault==9||mem->bytes==bytes),"unexpected, aliased, stale or unreadable board never written");
    }
}
inline void Hosts(){
    auto s=std::make_unique<nj::Shared>();auto service=std::make_unique<nj::direct::Service>();
    auto owner=[&](bool setup,bool host=true,bool practice=false){return bt::Owner(*s,*service,setup,host,practice,100);};
    s->flow.NewRun();
    Check(!owner(false)&&!owner(true),"solo New Run has no hosting intent");
    service->path.active=true;service->lobby.phase=nj::lobby::Phase::Ready;
    service->lobby.generation=5;service->lobby.deadline=110;
    const auto invite=owner(false);
    Check(invite&&!owner(false,false)&&!owner(false,true,true)&&!owner(true),"only pre-hideout host with the invite");
    bt::Journal journal;
    Check(journal.Begin(invite,1)&&!journal.Begin(invite,1),"one edit per run");
    service->lobby.deadline=99;Check(!owner(false),"expired invite is solo");
    service->lobby.deadline=110;service->HostScene(true,false);
    Check(!owner(false),"old hideout invite is not a new host");
    Check(s->flow.HostMenu()&&s->flow.OpenSetup(),"host selected setup");
    auto& p=s->preRun;p.ticket=s->flow.Attempt();
    p.link.peer.port=1;p.link.verified=p.link.ready=true;p.link.other.kind=nj::setup::Kind::Ready;
    Check(!owner(true),"waiting for host start");p.link.started=true;
    Check(owner(true)&&!owner(true,false)&&!owner(true,true,true),"verified HOST start only");
    p.link.peer.port=0;Check(!owner(true),"unbound setup");p.link.peer.port=1;
    p.link.finished=true;Check(!owner(true),"closed setup");p.link.finished=false;
    p.link.guest=true;Check(!owner(true),"guest link");p.link.guest=false;
    p.guest=true;Check(!owner(true),"guest option ignored");p.guest=false;
    ++p.ticket;Check(!owner(true),"foreign setup ticket");
    bt::Decision poisoned{};poisoned.writer.state=wi::BoardResult::RollbackFailed;
    journal.Finish(poisoned,99);
    Check(journal.Blocked(99)&&!journal.Blocked(100),"unverified restoration cannot be offered");
}
inline void Options(){
    const auto path=std::filesystem::temp_directory_path()/(L"boss-start-"+std::to_wstring(GetCurrentProcessId())+L".ini");
    for(const auto& [text,expected]:std::array<std::pair<const char*,int>,7>{{
        {"",0},{"BossTest=0",0},{"BossTest=1",1},{"BossTest=2",2},{"BossTest=3",3},{"BossTest=1oops",-1},{"BossTest=-1",-1}}}){
        {std::ofstream f(path);f<<"[NoReturnStandalone]\n"<<text<<"\n";Check(f.good(),"write offline INI");}
        const auto value=bt::Option(path.c_str());
        std::filesystem::remove(path);
        Check(value==expected,"strict host option and off by default");
    }
}
inline void Run(const char* inputs=nullptr){
    if(inputs){
        std::ifstream f(inputs);std::string line;unsigned rows{};
        auto target=std::make_unique<wi::Target>();
        while(std::getline(f,line)){
            Check(wi::Parse(line,*target)==wi::TargetError::None&&wi::Serialize(*target)==line,"archived canonical board");
            for(int choice:{0,1,2,3,4,5,6,7})Exercise(*target,choice,&std::cout);
            ++rows;
        }
        Check(rows&&f.eof(),"read archived boards");
        std::cout<<"PASS boss start archived boards "<<rows<<"\n";return;
    }
    Options();Hosts();
    auto t=Board();
    for(int choice:{-1,0,7,9})Exercise(*t,choice);
    const auto writes=Exercise(*t,1);
    for(int choice=2;choice<=6;++choice)Check(writes==Exercise(*t,choice)&&writes>4,"every boss exercises every field");
    Refusals(*t,writes);
    Check(standalone::practice::GasBoard(*t)&&standalone::practice::Gas(t->encounters[0]),"practice retains its own first room");
    std::cout<<"PASS r787 host boss start, both signed guest boards, rewards, stock later routes, defaults, solo, practice and rollback\n";
}
}
