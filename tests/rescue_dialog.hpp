#pragma once
#include "../src/rescue_dialog.hpp"

namespace rescue_dialog_tests {
namespace g=standalone::grapple_rescue;
namespace s=standalone::speech;
inline void Run(){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("rescue dialogue invariant");};
    nr_enemy::Link host{11,22,3,4,1000,true,true,true},guest=host;guest.host=false;
    nr_enemy::Signer auth{ej::Digest{}};
    auto sign=[&](g::Bytes b){return auth.Mac(b);};
    auto verify=[&](g::Bytes b,g::Bytes tag){auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    using Step=g::Step;
    using State=g::StruggleState;
    using Id=g::Id;
    Id now=GetTickCount64();
    for(bool seat:{false,true})for(bool release:{false,true}){
        g::DialogHistory h;
        const auto player=s::VictimOf(guest,seat);
        const g::Grab grab{{18,35,71,2},91,g::Variant::Wall,seat};
        s::RescueQuiet quiet;
        quiet.watch[seat].Follow(8,grab);
        require(h.Observe(player,State::Visible,0));h.used=1;
        if(release)quiet.Event(8,grab,now+2500,true);
        for(auto read:{State::Outside,State::Unknown,State::Outside}){
            require(!h.Observe(player,h.Physical(read,true,false,false),2.5f));
            require(h.used==1&&h.began==0);
        }
        require(h.Observe(player,State::Visible,3.45f)&&h.Current(3.45f)==2);
        require(quiet.Allowed(seat,now+5499)!=release&&quiet.Allowed(seat,now+5500));
        require(h.Physical(State::Outside,false,false,false)==State::Unknown);
        require(h.Physical(State::Outside,false,true,false)==State::Outside);
        require(h.Physical(State::Visible,true,false,true)==State::Outside);
    }
    std::puts("PASS r666 witnessed gaps and interrupted saves preserve speech until physical exit on either seat");
    for(bool physical:{true,false})for(unsigned changed=1;changed<=3;++changed){
        g::HoldLifetime hold;
        std::array<g::Actor,3> actors{};
        standalone::victim_roots::Action native{0x1000,0x76883cbce76ce9dbULL,{},7};
        g::Grab a{{18,35,71,2},g::HoldGenerations(7,9),g::Variant::Wall,false};
        const auto identity=[&](g::Grab observed,Id episode){
            const auto local=hold.Bind(observed,actors,native,0,false,true);
            return physical?local.token:episode;
        };
        const auto first=identity(a,211);
        g::DialogHistory history;
        const auto player=s::VictimOf(guest,false);
        s::RescueQuiet quiet;
        quiet.watch[0].Follow(8,a);
        auto stage=[&](float clock,Id at){
            require(history.Observe(player,State::Visible,clock));
            const unsigned next=history.Current(clock);
            if(next<=history.used||!quiet.Allowed(false,at))return 0u;
            return history.used=next;
        };
        require(stage(0,0)==1&&stage(1,1000)==0);
        if(changed&1){native.instance+=0x100;++native.generation;}
        auto rebuilt=a;
        rebuilt.token=g::HoldGenerations(native.generation,9+((changed>>1)&1));
        require(g::DialogHistory::Rebuilt(a,rebuilt,first,identity(rebuilt,211)));
        quiet.watch[0].Follow(8,rebuilt);
        quiet.Event(8,a,2500,true);
        require(quiet.until[0]==0&&stage(2.5f,2500)==0&&stage(3.45f,3450)==2&&stage(5.5f,5500)==0);
        auto second=rebuilt;
        second.token=g::HoldGenerations(11,12);
        hold.End();
        require(!g::DialogHistory::Rebuilt(rebuilt,second,first,identity(second,212)));
        quiet.Event(8,rebuilt,5501,true);
        quiet.watch[0].Follow(8,second);
        history={};
        require(stage(5.502f,5502)==0&&stage(8.5f,8500)==0&&stage(8.501f,8501)==1);
        auto other=rebuilt;++other.target.occurrence;
        require(!g::DialogHistory::Rebuilt(a,other,first,first)&&!g::DialogHistory::Rebuilt(a,rebuilt,0,0));
    }
    std::puts("PASS r653 guest wall rebuild on either or both roles keeps opening and first help on both PCs, next grab waits for quiet");
    for(bool seat:{false,true}){
        const g::Grab grab{{18,35,71,2},91,g::Variant::Open,seat};
        const g::HostHold hold{31,19};
        g::Message m{};m.id.grab=grab;m.sequence=9;m.received=1000;m.age=10;
        m.step=Step::Offer;m.hostDecision=seat;m.decision=g::ClipDecision{1};
        if(seat)m.hostHold=g::RescuePress{hold};
        auto valid=[&](g::Message copy){return g::CurrentOffer(copy,grab,hold,1170);};
        require(valid(m)&&!g::CurrentOffer(m,grab,hold,1171)&&!g::CurrentOffer(m,grab,hold,999));
        auto bad=m;bad.id.grab.victimHost=!seat;require(!valid(bad));
        bad=m;++bad.id.grab.target.host;require(!valid(bad));
        bad=m;++bad.id.grab.target.guest;require(!valid(bad));
        bad=m;++bad.id.grab.target.occurrence;require(!valid(bad));
        bad=m;++bad.id.grab.token;require(!valid(bad));
        bad=m;bad.step=Step::Released;require(!valid(bad));
        bad=m;bad.hostDecision=!seat;require(!valid(bad));
        if(seat){
            bad=m;++bad.hostHold->hold.episode;require(!valid(bad));
            bad=m;++bad.hostHold->hold.generation;require(!valid(bad));
            bad=m;bad.hostHold.reset();require(!valid(bad));
        }else{bad=m;bad.decision->families=0;require(!valid(bad));}
    }
    for(bool seat:{false,true}){
        const g::Grab a{{18,35,71,2},91,g::Variant::Open,seat};
        auto b=a;++b.token;
        auto& q=s::quiet;auto& w=q.watch[seat];w.Follow(8,a);
        g::Message stop{{a,9},Step::Released,{},9};
        q.until[seat]=0;s::ObserveRescue(8,stop,"signed receive",1100);
        require(q.rescue[seat]==w.ticket&&q.until[seat]==4100);
        w.Follow(8,b);require(q.rescue[seat]!=w.ticket);q.rescue[seat]=0;
        s::ObserveRescue(8,stop,"older sequence",1200);
        stop.id.grab=b;s::ObserveRescue(7,stop,"signed receive",1300);
        ++stop.id.grab.target.host;s::ObserveRescue(8,stop,"signed receive",1400);
        require(!q.rescue[seat]&&q.until[seat]==4100);
        w.Follow(0,g::Grab{});q.until[seat]=0;
        for(bool late:{false,true}){
            g::Channel owner,copy;
            auto victim=seat?host:guest,other=seat?guest:host;
            auto publish=[&](Id at){owner.Publish(8,at,{a,0},Step::Offer,{},false,g::Family::Knife,
                g::ClipDecision{1},{},seat?std::optional{g::RescuePress{{81,1}}}:std::nullopt);};
            auto send=[&](bool ask,Id at,Id delay,bool checks=true){
                unsigned n{};auto from=ask?other:victim,to=ask?victim:other;
                from.at=at;to.at=at+delay;
                (ask?copy:owner).SendFrames(from,8,at,sign,[&](g::Bytes bytes){
                    ++n;require((ask?owner:copy).Receive(bytes,to,8,to.at,verify,true,true,nullptr,false,true,true,checks));
                },checks);return n;
            };
            publish(1000);require(send(false,1010,0)==1&&!send(true,1012,0,false));
            require(!g::Confirmed(copy.Latest(8,0),1012,0)&&send(true,1020,5)==1&&!send(false,1030,0));
            publish(1050);const Id delay=late?350:5;
            require(send(false,1060,delay)==2);
            auto result=copy.Latest(8,0);
            require(result.Fresh(1080+delay,180)&&g::Confirmed(result,1080+delay,0)==!late);
            require(!g::Confirmed(result,1080+delay,1021)&&!g::Confirmed(result,1201+delay,0));
            require(send(true,1090+delay,0)==1);owner.Clear(8,0);
            require(send(false,1100+delay,0)==1&&copy.Latest(8,0).withdrawn);
            publish(1150+delay);send(false,1160+delay,0);
            require(copy.Latest(8,0).withdrawn&&!g::Confirmed(copy.Latest(8,0),1161+delay,0));
        }
    }
    std::puts("PASS r653 both directions, 350 ms delay, unanswered hold, post-refusal check, withdrawal and scoped releases");
    std::puts("PASS r653 signed offer expiry, withdrawal, exact seat, enemy, both lives and episode");
    {
        g::RetryWindow w{100};
        for(unsigned n=0;n<16;++n){
            const Id at=100+250*n;
            require(w.Ready(at));++w.tries;w.Refused(at);require(!w.Ready(at+249));
        }
        require(!w.Ready(4100)&&!w.Expired(4099)&&w.Expired(4100));
        g::DialogHistory h;h.began=0;
        require(h.Current(-1)==0&&h.Current(3.44f)==1&&h.Current(3.45f)==2);
        require(h.Current(11.50f)==3&&h.Current(18.40f)==4);
        w.tries=16;w.next=0;require(!w.Ready(500));
    }
    std::puts("PASS r653 refusal spacing and limits, missing clock and crossed stage");
    for(bool seat:{false,true})for(unsigned stage=1;stage<=4;++stage){
        using V=s::Verdict;
        g::DialogHistory h;
        require(h.Observe(s::VictimOf(host,seat),State::Visible,0));
        const float clock=h.times[stage-1];
        for(unsigned i=1;i<=stage;++i)require(h.Due(clock,100)==i&&h.Consume(i));
        require(!h.Due(clock,101)&&!h.Consume(stage));
        auto end=[&](V v,Id at){return h.EndWait(v,at,600,clock,State::Visible,false);};
        require(!end(V::Waiting,600)&&!end(V::Refused,600)&&!end(V::Retry,600));
        require(std::string_view(end(V::Accepted,101))=="stock accepted");
        require(std::string_view(end(V::Lost,101))=="request lost");
        require(std::string_view(end(V::Waiting,601))=="no stock verdict");
        require(std::string_view(end(V::Refused,601))=="effort continued"&&end(V::Retry,601));
        require(h.EndWait(V::Retry,102,600,clock,State::Visible,true));
        for(auto state:{State::Outside,State::Unknown})require(h.EndWait(V::Retry,102,600,clock,state,false));
        if(stage<4)require(std::string_view(h.EndWait(V::Retry,102,600,h.times[stage],State::Visible,false))=="stage changed");
    }
    std::puts("PASS r653 effort wait on both seats, four stages, rescue at release, expiry and lost verdict");
    {
        for(bool seat:{false,true})for(unsigned stage=1;stage<=4;++stage){
            g::DialogHistory h;
            require(h.Observe(s::VictimOf(guest,seat),State::Visible,0));
            for(unsigned i=1;i<stage;++i)require(h.Due(20,1000)==i&&h.Consume(i));
            require(h.Due(20,1000)==stage&&h.deadline==1500);
            h.grab=17;
            const auto before=s::serial;
            h.Finish(seat,1500);
            require(s::serial==before);
            h.Finish(seat,1501);h.Finish(seat,1502);
            const auto& row=s::rows[before%s::rows.size()];
            require(s::serial==before+1&&row.key.victimHost==seat&&row.key.stage==stage&&
                    row.key.grab==17&&std::string_view(row.reason)=="request window expired");
            if(stage<4){
                require(h.Due(20,1600)==stage+1);
                h.Finish(seat,1610,"struggle ended");h.Finish(seat,2200);
                require(s::serial==before+2&&std::string_view(s::rows[(before+1)%s::rows.size()].reason)=="struggle ended");
            }
        }
        s::Key key{};key.grab=42;key.stage=1;
        const auto before=s::busyDecisions.load();
        {s::Guard held;s::DecisionGuard refused(key);require(held.held&&!refused.held);}
        s::DecisionGuard::Retry();
        const auto& last=s::rows[(s::serial-1)%s::rows.size()];
        require(s::busyDecisions==before+1&&last.key.grab==42&&std::string_view(last.reason)=="speech guard busy");
        for(unsigned gen:{0u,42u}){
            s::AddedLine active{7,22,100};
            require(active.Busy(22,12099)&&!active.Busy(22,12100));
            active.Start(7,99,gen,800);
            require(active.Busy(22,12799)&&!active.Busy(22,12800));
            active={8,22,12800};
            active.End(7);require(active.Busy(22,12801));
            active.End(8);require(!active.Busy(22,12802));
        }
    }
    std::puts("PASS r633 all stages, final expiry and busy guard reasons, lost end and later grab");
    for(bool victimHost:{false,true}){
        const auto packet=[&](Step step,Id seq,Id token,Id episode=211){
            g::Message m{};m.hostDecision=true;m.step=step;m.sequence=seq;
            m.id.grab={{18,35,71,2},token,g::Variant::Wall,victimHost};
            if(step==Step::Offer)m.hostHold=g::RescuePress{{episode,18}};
            else m.id.press=1;
            return m;
        };
        const auto player=s::VictimOf(host,victimHost);
        g::HelpRoute route;
        route.Fail(5016);
        route.Fail(victimHost,5048);
        require(!route.Ready(!victimHost,8015)&&route.Ready(!victimHost,8016));
        require(!route.Ready(victimHost,5047)&&!route.Ready(victimHost,8047)&&route.Ready(victimHost,8048));
        g::DialogHistory delayed;
        require(delayed.Observe(player,State::Visible,0)&&delayed.Due(0,4000)==1&&delayed.Consume(1));
        require(!delayed.Due(3.46f,7460,route.Ready(victimHost,7460)));
        require(!delayed.Due(4.047f,8047,route.Ready(victimHost,8047)));
        require(delayed.Due(4.048f,8048,route.Ready(victimHost,8048))==2&&delayed.Consume(2));
        require(delayed.Due(11.5f,15500)==3&&delayed.Consume(3));
        route.Fail(22000);
        require(!delayed.Due(18.4f,22400,route.Ready(victimHost,22400)));
        require(!delayed.Due(20.999f,24999,route.Ready(victimHost,24999)));
        require(delayed.Due(21,25000,route.Ready(victimHost,25000))==4&&delayed.Consume(4));
        g::DialogHistory h;
        for(unsigned i=0;i<4;++i){
            constexpr float times[]{0,3.45f,11.5f,18.4f};
            now+=5000;
            require(h.Observe(player,State::Visible,times[i])&&h.Due(times[i],now)==i+1);
            require(h.Consume(i+1)&&!h.Consume(i+1)&&!h.Due(times[i],now));
            const auto event=i==0?s::Grabbed:i==2?s::Desperate:s::Help;
            require(h.Arguments(i+1,14)==std::array<Id,7>{event,14});
        }
        const auto used=h.used;
        require(!h.Observe(player,State::Unknown,24)&&h.used==used);
        require(h.Observe(player,State::Visible,25)&&!h.Due(25,now+7000));
        require(h.Observe(player,State::Visible,26)&&!h.Due(26,now+8000));
        require(!h.Observe(player,State::Unknown,27));
        require(h.Observe(player,State::Visible,28)&&!h.Due(28,now+9000)&&h.used==used);
        require(!h.Consume(5)&&!h.Observe(player,State::Outside,29));
        require(h.Observe(player,State::Visible,30)&&h.Due(30,now+10000)==1);
        require(h.Consume(1));
        auto reconnect=host;
        reconnect.connected=false;
        require(s::VictimOf(reconnect,victimHost)==player);
        reconnect.connected=true;
        ++(victimHost?reconnect.joinBoot:reconnect.hostBoot);
        require(h.Observe(s::VictimOf(reconnect,victimHost),State::Visible,33.5f));
        require(h.Due(33.5f,now+13500)==2&&h.Consume(2));
        ++(victimHost?reconnect.hostBoot:reconnect.joinBoot);
        require(h.Observe(s::VictimOf(reconnect,victimHost),State::Visible,34)&&h.Due(34,now+14000)==1&&h.Consume(1));
        ++reconnect.encounter;
        require(h.Observe(s::VictimOf(reconnect,victimHost),State::Visible,35)&&h.Due(35,now+15000)==1);
        const std::array table{packet(Step::Started,11,1),packet(Step::Offer,10,1),
            packet(Step::Released,12,1),packet(Step::Offer,13,2)};
        for(bool absent:{false,true}){
            std::array order{0,1,2,3};
            unsigned count=0;
            do{
                if(absent&&order.back()!=1)continue;
                ++count;now+=5000;
                Id stop{};
                for(auto n:order){
                    if(absent&&n==1)continue;
                    s::ObserveRescue(8,table[n],"signed receive",++now);
                    if(n==0||n==2)stop=now;
                    require(s::quiet.Allowed(victimHost,now)==!stop);
                }
                for(Id i=0;i<60;++i)
                    s::ObserveRescue(8,packet(Step::Offer,14+i,2,212),"signed receive",now+i*50);
                require(!s::quiet.Allowed(victimHost,stop+2999)&&s::quiet.Allowed(victimHost,stop+3000));
                require(s::quiet.Allowed(!victimHost,stop));
            }while(std::next_permutation(order.begin(),order.end()));
            require(count==(absent?6u:24u));
        }
        for(bool hostDecision:{false,true})for(auto step:{Step::Started,Step::Phase,Step::Released,Step::Cancel}){
            now+=5000;
            auto m=packet(step,++now,2);m.hostDecision=hostDecision;
            s::ObserveRescue(8,m,"signed send",now);
            s::ObserveRescue(8,m,"signed send",now+2500);
            require(!s::quiet.Allowed(victimHost,now+2999)&&s::quiet.Allowed(victimHost,now+3000));
            now+=4000;
            s::ObserveRescue(8,m,"signed receive",now);
            s::ObserveRescue(8,m,"duplicate sequence",now+2500);
            require(!s::quiet.Allowed(victimHost,now+2999)&&s::quiet.Allowed(victimHost,now+3000));
        }
        // An earlier observation finishing late cannot shorten the newest stop.
        now+=5000;
        s::ObserveRescue(8,packet(Step::Started,15,2),"signed receive",now);
        s::ObserveRescue(8,table[2],"older sequence",now+500);
        s::quiet.Stop(victimHost,now+100);
        require(!s::quiet.Allowed(victimHost,now+3499)&&s::quiet.Allowed(victimHost,now+3500));
        s::quiet.until[victimHost]=0;
    }
    std::puts("PASS r605 B16 both victims keep the clock across reconnect and helper changes, new player and encounter reopen");
    for(bool helperHost:{false,true}){
        const auto& helper=helperHost?host:guest;
        const bool victimHost=!helperHost;
        g::Grab grab{{18,35,71,2},1,g::Variant::Wall,victimHost};
        const g::Attempt attempt{grab,1};
        auto local=[&](auto event){
            s::quiet.until[victimHost]=0;
            const auto before=GetTickCount64();
            event();
            const auto end=s::quiet.until[victimHost].load();
            require(end>=before+3000&&end<=GetTickCount64()+3000);
            require(!s::quiet.Allowed(victimHost,end-1)&&s::quiet.Allowed(victimHost,end));
            require(s::quiet.Allowed(helperHost,before));
        };
        for(auto name:{"mapped combo rose","mapped press before queue","pending rescue pose refreshed",
                       "press joined host rescue","press covered by existing rescue","rescue approach stopped",
                       "accepted rescue","rescue refused"})
            local([&]{s::Milestone(name,8,attempt,0,nullptr);});
        for(bool hostDecision:{false,true}){
            g::Channel tx;
            g::HelperChoice choice;
            require(choice.Reserve(grab,1,4095,hostDecision));
            local([&]{tx.Publish(8,4095,choice.current,Step::Request,{},false,g::Family::Knife,{},{},{},hostDecision);});
            if(hostDecision)local([&]{tx.Publish(8,4400,attempt,Step::Approach,{},false,g::Family::Knife,{},{},{},true);});
            require(choice.Message(4440)==Step::Request&&choice.Message(4460)==Step::Cancel);
            local([&]{tx.Publish(8,4460,attempt,choice.Message(4460),{},false,g::Family::Knife,{},{},{},hostDecision);});
            require(tx.Published(8,1).step==Step::Cancel&&!s::quiet.Allowed(victimHost,GetTickCount64()));
            auto link=helper;link.at=4470;
            unsigned sent{};
            tx.SendFrames(link,8,4470,sign,[&](g::Bytes){++sent;});
            require(sent>0);
        }
        s::quiet.until[victimHost]=0;s::quiet.rescue[victimHost]=false;
    }
    for(bool victimHost:{false,true}){
        const g::Grab grab{{18,35,71,2},1,g::Variant::Wall,victimHost};
        const g::Attempt attempt{grab,1};
        g::HelperChoice reserved;
        g::ApproachGrant approach;
        g::ChangeRescue(1400,{grab},[&]{require(reserved.Reserve(grab,1,1400,true));});
        g::ChangeRescue(1420,{grab},[&]{approach={attempt,{211,13},2920};});
        require(s::quiet.until[victimHost]==4420);
        auto drop=[&](g::Id at){
            g::ChangeRescue(at,{reserved.current.grab,approach.id.grab},[&]{
                require(!reserved.current.press||s::quiet.until[victimHost]==at+3000);
                reserved={};approach={};
            });
        };
        drop(1801);drop(1849);
        require(!s::quiet.Allowed(victimHost,4460)&&!s::quiet.Allowed(victimHost,4800));
        require(s::quiet.Allowed(victimHost,4801)&&s::quiet.Allowed(!victimHost,1801));
        require(!s::quiet.rescue[victimHost]);
        g::Channel tx;
        tx.Publish(8,1400,attempt,Step::Request);
        for(bool room:{false,true}){
            s::quiet.until[victimHost]=0;
            if(room)require(!tx.Published(9,1).sequence);
            else tx.Clear(8,1);
            const auto end=s::quiet.until[victimHost].load();
            require(end&&s::quiet.Allowed(!victimHost,1801));
            s::quiet.until[victimHost]=0;
            tx.Clear(room?9:8,1);
            require(!s::quiet.until[victimHost]);
            if(!room)tx.Publish(8,1400,attempt,Step::Request);
        }
    }
    std::puts("PASS r605 B15 both helpers drop active rescue once, empty cleanup and room reset, 4800 silent 4801 eligible");
    std::puts("PASS r605 B13 both helpers quiet on local press, reservation, approach, cancellation and acceptance before sending");
    std::puts("PASS r605 B14 unknown preserves all four used stages until confirmed exit");
    std::puts("PASS r605 four stock stages once per struggle and S9 same player after exit");
    std::puts("PASS r605 B6 all 24 orders and six missing first offers per seat, independent quiet deadlines");
    std::puts("PASS r605 both authorities, starts, phases, releases, cancellations and S8 reversed stops at 2999 and 3000 ms");
    std::puts("PASS r605 repeated sends and duplicate receipts do not extend the last rescue event");
    namespace melee=standalone::r97_melee;
    namespace opt=standalone::playback_options;
    namespace vr=standalone::voice_rows;
    for(bool seat:{false,true}){
        g::DialogHistory local,copy;
        const auto player=s::VictimOf(host,seat);
        const auto choose=[&](g::DialogHistory& h,const nr_enemy::Link& link,const g::Grab& hold,unsigned stage,Id at){
            const float clock=stage==1?0.f:3.46f;
            require(h.Observe(s::VictimOf(link,hold.victimHost),State::Visible,clock));
            require(h.Due(clock,at)==stage&&h.Consume(stage));
            const Id seed=vr::EnemySeed(link.run,link.encounter,hold.target.spawner,hold.target.occurrence,hold.victimHost);
            return vr::Rescue(vr::Players[0],vr::Players[1],stage,seed,[](Id v,Id e,Id n){
                const unsigned count=e==vr::Grab?11u:9u;
                return vr::Choice{v,e,n%count+1,count,true};
            }).take;
        };
        Id opening{};
        for(unsigned i=0;i<4;++i){
            g::Grab witness{{18,35,71,2},g::HoldGenerations(7+i,9+i),g::Variant::Wall,seat};
            if(i==1)++witness.target.occurrence;
            const Id at=10000+i*10000;
            const auto first=choose(local,seat?host:guest,witness,1,at);
            if(!i)opening=first;
            if(i>=2)require(first==opening);
            if(i!=2){
                auto replacement=witness;replacement.token=i+2;replacement.variant=g::Variant::Open;
                require(first&&choose(copy,seat?guest:host,replacement,1,at+625)==first);
                const auto help=choose(local,seat?host:guest,witness,2,at+3460);
                require(help&&choose(copy,seat?guest:host,replacement,2,at+4085)==help);
                require(!copy.Observe(player,State::Outside,5));
            }
            require(!local.Observe(player,State::Outside,5));
        }
    }
    std::puts("PASS r633 victim before offer, late copy after replacement, new enemy, missed regrab and same enemy on both seats");
    const bool oldHost=opt::rescueHostDecides.exchange(false),oldAssist=opt::rescueApproachAssist.exchange(true);
    for(unsigned loss=0;loss<8;++loss){
        melee::Messages rx{melee::Stream::PlayerDodges},tx{melee::Stream::PlayerDodges};
        auto receiveCapability=[&](g::Bytes bytes){
            if((bytes[6]==0xeb&&(loss&1))||(bytes[6]==0xec&&(loss&2))||(bytes[6]==0xef&&(loss&4)))return true;
            return rx.Receive(bytes,host,8,1000,verify);
        };
        tx.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,8,1000,sign,receiveCapability,true);
        require(rx.SupportsSpeech(8)==!(loss&1)&&rx.SupportsExactSpeech(8)==!(loss&3)&&!rx.SupportsExactSpeech(9));
        require(rx.SupportsHoldCheck(8)==!loss&&!rx.SupportsHoldCheck(9));
    }
    std::puts("PASS r633 exact rescue requires both signed capabilities, legacy speech remains independent");
    for(bool hostSeat:{false,true})for(bool miss:{false,true}){
        melee::Messages rx{melee::Stream::PlayerDodges},legacy{melee::Stream::PlayerDodges};
        auto receiveLegacy=[&](g::Bytes b){
            return b[6]==0xec||rx.Receive(b,hostSeat?host:guest,8,1000,verify);
        };
        legacy.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(hostSeat?guest:host,8,1000,sign,receiveLegacy,true);
        require(rx.SupportsSpeech(8)&&!rx.SupportsExactSpeech(8));
        for(auto event:{standalone::voice_rows::PlayerGrab,standalone::voice_rows::Struggle}){
            auto& common=s::recentLines.seat[hostSeat];auto& extra=s::playerLines.seat[hostSeat];
            common.Reset();extra.Reset();
            if(miss)s::Observations(event).Miss(22,event,1000);else s::Observations(event).Note(22,event,1000);
            require(!extra.Note(22,s::LineKind(event),1001,true,false));
            require(common.Note(22,s::LineKind(event),1001,true));
            common.Reset();extra.Reset();
        }
    }
    std::puts("PASS r633 both mixed seats keep legacy script grouping on stock calls and busy callbacks");
    std::vector<std::uint8_t> expected;
    for(unsigned loss=0;loss<4;++loss){
        melee::Messages a{melee::Stream::PlayerDodges},b{melee::Stream::PlayerDodges};
        auto toHost=[&](g::Bytes bytes){return ((loss&1)&&bytes[6]==0xeb)||a.Receive(bytes,host,8,1000,verify);};
        auto toGuest=[&](g::Bytes bytes){return ((loss&2)&&bytes[6]==0xeb)||b.Receive(bytes,guest,8,1000,verify);};
        b.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,8,1000,sign,toHost,true);
        a.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,8,1000,sign,toGuest,true);
        require(a.SupportsSpeech(8)==!(loss&1)&&b.SupportsSpeech(8)==!(loss&2));
        require(a.SupportsHostRescue(8)&&b.SupportsHostRescue(8)&&a.SupportsGuestHold(8)&&b.SupportsGuestHold(8));
        g::Channel tx,rx;
        g::Grab witness{{18,35,71,2},g::HoldGenerations(7,9),g::Variant::Wall,false};
        tx.Publish(8,1000,{witness,0},g::Step::Offer,{},false,g::Family::Knife,g::ClipDecision{1},{},{},false,true);
        std::vector<std::uint8_t> packet;
        tx.SendFrames(guest,8,1000,sign,[&](g::Bytes bytes){packet.assign(bytes.begin(),bytes.end());});
        if(!loss)expected=packet;
        require(packet==expected&&packet.size()==g::HeaderBytes+g::DecisionBytes+g::MacBytes);
        auto receive=[&]{return rx.Receive(packet,host,8,1010,verify,true,true,nullptr,false,true,true);};
        packet.back()^=1;require(!receive());packet.back()^=1;
        require(receive()&&receive());
        standalone::bystander::Stage stage{};
        stage.action=211;stage.move=stage.enemyMove=73;stage.ticket.playerWire=22;
        stage.ticket.generation={7,9};stage.target=witness.target;
        const auto accepted=rx.Latest(8,0);
        require(accepted.sequence==1&&g::GuestHoldMatches(accepted,stage,1011)&&!rx.Reply(8).sequence);
        ++stage.ticket.generation[0];require(!g::GuestHoldMatches(accepted,stage,1011));
    }
    opt::rescueApproachAssist=false;
    {
        melee::Messages a{melee::Stream::PlayerDodges},b{melee::Stream::PlayerDodges};
        auto toHost=[&](g::Bytes v){return a.Receive(v,host,8,1000,verify);};
        b.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,8,1000,sign,toHost,true);
        auto toGuest=[&](g::Bytes v){return b.Receive(v,guest,8,1000,verify);};
        a.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,8,1000,sign,toGuest,true);
        for(auto* seat:{&a,&b})require(seat->SupportsSpeech(8)&&seat->SupportsRescue(8)&&
            !seat->SupportsHostRescue(8)&&!seat->SupportsRescueApproach(8));
    }
    std::puts("PASS r605 B11 both seats negotiate speech with host decision and approach assist off");
    opt::rescueHostDecides=oldHost;opt::rescueApproachAssist=oldAssist;
    std::puts("PASS r605 B3 identical signed guest offer with both, either or neither speech flag, no native fallback or unauthorized action");
    std::puts("PASS r605 B18 shared route loss and separate cast gaps delay first and late help on both seats without spending a stage");
}
}
