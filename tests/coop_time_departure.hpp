// Included in coop_time_tests. The reference charges a whole second at
// the start of each stock wait. Before the cut, a physical bag on either
// seat can buy that second. After the cut only the surviving seat can.
inline void Departures(nr_enemy::Signer& signer){
    // Late capability is still the same pair until a confirmed departure.
    // Clear and restore the exact address between any two stock ticks.
    for(bool owner:{false,true})for(unsigned ready=1;ready<=3;++ready)
    for(unsigned cut=1;cut<=ready+1;++cut){
        hp::Channel c;
        hp::ScriptClock vm;
        for(unsigned i=0;i<=ready;++i){
            if(i==cut)c.Route({},false,false,false,hp::Reading::Left);
            c.Route(room,owner,i==ready,true);
            const auto code=vm.Poll(c,true,5-i,2,0,float(i),0,100+1000*i);
            const auto expected=i==cut?hp::Stock:i<ready?hp::StockTick:owner?hp::Update:hp::Wait;
            Check(code==expected,"late capability belongs only to the original pair");
            if(i==cut)break;
        }
    }
    constexpr unsigned last=24; // 3 countdown + 2 backpack + 1 final wait, in quarter seconds
    unsigned runs=0,finished=0;
    for(unsigned bags=0;bags<64;++bags)for(bool host:{false,true})
    for(unsigned leave=0;leave<=last;++leave)for(unsigned join=leave;join<=last+1;++join)
    for(bool change:{false,true}){
        Pair p(signer);
        Adapter h,g;
        h.Frame(p.h,true,3,2,0,0,p.now);
        g.Frame(p.g,true,3,2,0,0,p.now);
        Check(p.Receive(true,p.Send(false)),"guest introduction before departure");
        const auto state=p.Send(true);
        Check(p.Receive(false,state)&&g.Frame(p.g,false,3,2,0,0,p.now)==hp::Update,"guest initial clocks");
        const auto receipt=p.Send(false);
        Check(p.Receive(true,receipt),"guest initial receipt");
        auto& channel=host?p.h:p.g;
        auto& vm=host?h:g;
        const auto& old=host?receipt:state;
        int main=3,extra=2;
        bool local=false,paidBag=false;
        unsigned due=0;
        for(unsigned q=0;q<leave&&main>=0;++q){
            const unsigned second=q/4;
            const unsigned level=second&&second<=3?(bags>>(2*(second-1)))&3:0;
            const bool a=(level&1)!=0,b=(level&2)!=0;
            local=host?a:b;
            if(q==due){
                paidBag=main>0&&(a||b)&&extra;
                if(paidBag)--extra;else --main;
                due+=4;
            }
            if(!q)continue;
            p.now+=250;
            const float time=float(q)/4;
            g.Frame(p.g,false,3,2,time,b,p.now);
            const auto claim=p.Send(false);
            if(!claim.empty())Check(p.Receive(true,claim),"deliver physical guest edge");
            const auto owner=h.Frame(p.h,false,3,2,time,a,p.now);
            const auto update=p.Send(true);
            if(!update.empty())Check(p.Receive(false,update),"deliver physical host interval");
            const auto copy=g.Frame(p.g,false,3,2,time,b,p.now);
            if((owner==hp::Complete)!=(main<0)||(copy==hp::Complete)!=(main<0))
                std::fprintf(stderr,"bags %u leave %u tick %u main %d extra %d results %u/%u\n",bags,leave,q,main,extra,owner,copy);
            Check((owner==hp::Complete)==(main<0)&&(copy==hp::Complete)==(main<0),"shared terminal before cut");
        }
        ++runs;
        const auto leavePair=[&]{channel.Route({},false,false,false,hp::Reading::Left);};
        leavePair();
        local=local!=change;
        bool stock=main<0;
        if(stock)++finished;
        for(unsigned q=leave;q<=last;++q){
            p.now=100+250*q;
            if(q==join)channel.Route(room,host,true,true);
            if(q==leave&&change)Check(!channel.Edge(local,p.now),"immediate stock callback before first poll");
            if(q==leave){
                Check(!p.Receive(host,old)&&p.Send(host).empty(),"no traffic for a retired period");
                leavePair(); // Multiple clears, including a second change of role.
                if(join==q)channel.Route(room,host,true,true);
            }
            if(stock){
                Check(!channel.Edge(false,p.now)&&!channel.Edge(true,p.now)&&p.Send(host).empty(),
                      "stock callbacks and no shared traffic through rejoin and final wait");
                continue;
            }
            const auto result=vm.Poll(channel,false,3,2,0,float(q)/4,-1,p.now,{.player=false});
            if(q==leave){
                Check(result==hp::Update,"local continuation needs no remote actor sample");
                std::array<Id,5> values{};
                for(unsigned i=0;i<5;++i)values[i]=vm.Value(i);
                const bool hold=local&&(extra>0||(paidBag&&q<due));
                if(values[0]!=Id(main)||values[1]!=Id(extra)||values[2]!=Id(hold))
                    std::fprintf(stderr,"bags %u host %d leave %u join %u change %d got %u/%u/%u expected %d/%d/%d\n",
                        bags,int(host),leave,join,int(change),unsigned(values[0]),unsigned(values[1]),unsigned(values[2]),
                        main,extra,int(hold));
                Check(values[0]==Id(main)&&values[1]==Id(extra)&&values[2]==Id(hold),
                      "keep paid seconds, remove only the other bag");
                Check(vm.Commit(channel,values,{})==(q==due?hp::Resume:hp::Update),
                      "immediate debit only at a stock boundary");
            }else{
                Check(result==(q==due?hp::Stock:hp::Wait),"finish exactly the remaining fraction once");
            }
            stock=q==due;
            Check(!channel.Edge(false,p.now)&&!channel.Edge(false,p.now)&&!channel.Edge(true,p.now),
                  "both close actions and a fresh open stay stock throughout the remaining wait");
        }
        Check(p.Send(host).empty(),"a later join cannot adopt an earlier script");
        channel.End();
        channel.Route(room,host,true,true);
        auto next=channel.Frame(true,3000,2000,0,0,p.now);
        Check(next.controlled&&!p.Receive(host,old),"fresh action on the same route rejects pre-cut messages");
    }
    Check(finished&&runs==89600,"all leave and rejoin schedules including the terminal wait");
    std::printf("PASS r764 %u stock departure and rejoin schedules across both seats, callbacks and final wait\n",runs);

    // Interrupt the VM between any two reads, at commit, or immediately
    // afterwards. Only the departing player had the backpack open.
    unsigned races=0;
    for(bool host:{false,true})for(unsigned cut=0;cut<=6;++cut)for(unsigned back=cut;back<=7;++back){
        Pair p(signer);
        Adapter h,g;
        h.Frame(p.h,true,3,2,0,!host,p.now);
        g.Frame(p.g,true,3,2,0,host,p.now);
        Check(p.Receive(true,p.Send(false))&&p.Receive(false,p.Send(true))&&p.Receive(true,p.Send(false)),
              "open on the other PC before the interrupted publication");
        auto& c=host?p.h:p.g;
        auto& vm=host?h:g;
        Check(vm.Poll(c,false,3,2,0,0,0,p.now)==hp::Update&&vm.fields[2],"partner hold pending");
        std::array<Id,5> values{};
        for(unsigned i=0;i<=7;++i){
            if(i==cut)c.Route({},false,false,false,hp::Reading::Left);
            if(i==back)c.Route(room,host,true,true);
            if(i<5)values[i]=vm.Value(i);
            if(i==5)Check(vm.Commit(c,values,{})==(cut<=5?hp::RetryRead:hp::Update),
                          "a new route cannot validate a stale shared commit");
        }
        auto retry=[&](float time,bool valid){
            Check(vm.Poll(c,false,3,2,1,time,-1,p.now,{.player=false})==hp::Update,"handoff publication");
            for(unsigned i=0;i<5;++i)values[i]=vm.Value(i);
            Check(!values[2],"discard the departing bag even without a player sample");
            return vm.Commit(c,values,{.hud=valid});
        };
        p.now+=250;
        Check(retry(.25f,false)==hp::RetryRead,"bad HUD retries locally");
        p.now+=1000;
        Check(retry(1.25f,true)==hp::Update&&values[0]==2&&values[1]==1&&
              std::bit_cast<float>(unsigned(values[3]))==2.f&&std::bit_cast<float>(unsigned(values[4]))==1.75f,
              "only the first quarter went to the other bag, then one second to the hunt");
        Check(vm.Poll(c,false,2,1,0,2,-1,p.now+750)==hp::Stock,"retry retained the original boundary");
        ++races;
    }
    std::printf("PASS r764 %u leave and rejoin orders across value reads, commit and failed HUD recovery\n",races);
}
