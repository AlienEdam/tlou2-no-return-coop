// Included in coop_time_tests. Inject a bad observation before, during or
// after agreement. The model counts physical seconds and independently
// remembers which input or state was delivered, never decoding the wire.
enum class Fault {
    Pairing,Run,Loading,Mode,Map,Start,Trial,Seat,Count,Budget,Held,Callback,Clock,
    Value0,Value1,Value2,Value3,Value4,Path,Box,Commit,LostPoll,Page,Button,Top,List,Paused,Result,Size
};
struct Model {
    unsigned main=4,bag=1;
    bool holding=false;
    void Tick(bool open){
        if(!main)return;
        if(holding)--bag;else --main;
        holding=main&&bag&&open;
    }
    void CheckFields(const hp::ScriptClock& vm)const{
        const auto& f=vm.fields;
        Check(f[0]==(main?main-1:UINT32_MAX)&&f[1]==bag&&f[2]==Id(holding)&&
              std::bit_cast<float>(unsigned(f[3]))==float(main)&&std::bit_cast<float>(unsigned(f[4]))==float(bag),
              "both manager clocks and HUD values match delivered physical seconds");
    }
};
inline void PageInput(Fault fault){
    menu::Page page{"page",55,66};
    menu::Controller ui;
    const auto event=[&](std::initializer_list<Id> args){
        return ui.Event(fault==Fault::Page?nullptr:&page,true,{args.begin(),args.size()});
    };
    if(fault==Fault::Page||fault==Fault::Button){
        Check(!event({menu::Probe,fault==Fault::Button?2u:1u})&&!ui.target,"no page or unreadable command stays stock");
    }
    ui.target=&page;ui.owned=true;
    if(fault==Fault::Result){
        Check(!event({menu::Result,55,0,2}),"failed stack confirmation");
    }else{
        auto action=event({menu::Select,55,fault==Fault::Top?UINT64_MAX:66,fault==Fault::List?2u:1u,
                           fault==Fault::Button?2u:0u,fault==Fault::Paused?2u:0u});
        Check(action==(fault==Fault::Page?unsigned(menu::Action::Navigate):0u),"only usable page inputs affect controls");
    }
    Check(ui.target==&page&&ui.owned,"bad observation cannot retire the owned page");
    Check(ui.Step(&page,true,false,false,66,true)==menu::Action::Navigate&&
          ui.Step(&page,true,false,true,66,true)==menu::Action::Pop,"restored controls close the same page");
}
struct Station {
    hp::ScriptClock vm;
    bool complete{};
    void Sample(Pair& pair,bool host,unsigned second,bool open,Fault fault,const Model& expected){
        auto& c=host?pair.h:pair.g;
        const auto now=pair.now;
        if(fault>=Fault::Page&&fault<Fault::Size)PageInput(fault);
        if(complete)return;
        const auto observe=[&](Fault bad){
            hp::Observation o{bad!=Fault::Pairing,bad!=Fault::Run,bad!=Fault::Loading,false,
                              bad==Fault::Mode?0:hp::Mode,bad==Fault::Start?0u:1u};
            auto seen=room;
            if(bad==Fault::Map)seen.map=0;
            if(bad==Fault::Trial)seen.encounter=0;
            c.Route(seen,host,true,true,o.Read(seen));
        };
        const auto apply=[&](Fault bad,bool retry){
            observe(bad);
            if(bad==Fault::LostPoll)return hp::RetryRead;
            hp::Inputs inputs{.player=bad!=Fault::Seat,.script=bad!=Fault::Callback};
            auto status=vm.Poll(c,!vm.started,bad==Fault::Count?UINT64_MAX:4,bad==Fault::Budget?UINT64_MAX:1,
                bad==Fault::Held?2:0,bad==Fault::Clock?NAN:host?float(second):float(100-second),
                open,now,inputs,retry);
            Check(status!=hp::Stock,"a bad input must not return a paired action to stock");
            if(status!=hp::Update&&status!=hp::Complete)return status;
            std::array<Id,5> values{};
            for(unsigned i=0;i<values.size();++i)
                if(unsigned(bad)!=unsigned(Fault::Value0)+i)values[i]=vm.Value(i);
            inputs.hud=bad!=Fault::Path&&bad!=Fault::Box;
            inputs.script=bad!=Fault::Commit;
            return vm.Commit(c,values,inputs);
        };
        auto result=apply(fault,false);
        if(fault<Fault::Page){
            Check(result==hp::Wait||result==hp::RetryRead,"failed input cannot release a script or write either clock");
            if(fault<=Fault::Trial)Check(pair.Send(host).empty(),"unknown room blocks transmission");
            result=apply(Fault::Size,fault==Fault::LostPoll);
        }
        if(result==hp::Complete||result==hp::Update){
            expected.CheckFields(vm);
            complete=result==hp::Complete;
            Check(complete==!expected.main,"only the delivered terminal permits exit");
            if(complete)c.End();
        }else Check(result==hp::Wait&&!host&&expected.main,"no local guest progression");
    }
};
inline void InputSchedules(nr_enemy::Signer& signer){
    unsigned cases{};
    for(unsigned f=0;f<unsigned(Fault::Size);++f)for(unsigned at=0;at<=5;++at)
    for(unsigned seats=1;seats<=3;++seats)for(unsigned variant=0;variant<3;++variant)
    for(unsigned pattern=0;pattern<64;++pattern){
        Pair p(signer);
        Station host,guest;
        Model clock,accepted,queued;
        Packet delayed;
        bool remote=false;
        unsigned remoteAt=0;
        // At each instant the delivery order is guest claim, host poll,
        // host message, guest poll. At entry, introduce both new periods.
        auto fault=[&](unsigned t,unsigned seat){return t==at&&(seats&seat)?Fault(f):Fault::Size;};
        host.Sample(p,true,0,false,fault(0,1),clock);
        guest.Sample(p,false,0,false,fault(0,2),accepted);
        Check(p.Receive(true,p.Send(false))&&p.Receive(false,p.Send(true))&&p.Receive(true,p.Send(false)),
              "agreement after missing entry observations");
        guest.Sample(p,false,0,false,Fault::Size,accepted);
        for(unsigned i=1;i<=6&&!guest.complete;++i){
            const auto code=i>3?0u:(pattern>>(2*(i-1)))&3;
            const bool h=variant==0?(code&1)!=0:i==2;
            const bool g=variant==0?(code&2)!=0:i==1;
            const bool loseClaim=variant==1&&(code&1),loseState=variant==1&&(code&2);
            const bool queue=variant==2&&code==1,earlier=variant==2&&code==2;
            // Refresh the guest observation before the send. The clock
            // sample still belongs to the previous physical interval.
            p.now+=1000;
            p.g.Frame(false,0,0,0,g,p.now);
            auto claim=p.Send(false);
            if(!loseClaim){
                Check(!claim.empty()&&p.Receive(true,claim),"deliver guest observation");
                remote=g;remoteAt=i;
            }
            clock.Tick(h||(remote&&i-remoteAt<=2));
            host.Sample(p,true,i,h,fault(i,1),clock);
            const auto data=p.Send(true);
            Check(!data.empty(),"unacknowledged state available");
            const auto deliver=[&](const Packet& packet,Model model,bool fresh){
                if(packet.empty())return;
                Check(p.Receive(false,packet)==fresh&&!p.Receive(false,packet),"delivery order and duplicate");
                if(fresh)accepted=model;
            };
            if(earlier)deliver(delayed,queued,true);
            if(!queue&&!loseState)deliver(data,clock,true);
            if(!earlier)deliver(delayed,queued,queue||loseState);
            delayed=queue?data:Packet{};queued=clock;
            // A terminal receipt can reach the host before this script runs.
            if(!accepted.main&&(pattern&1))Check(p.Receive(true,p.Send(false)),"early terminal receipt");
            guest.Sample(p,false,i,g,fault(i,2),accepted);
        }
        Check(host.complete&&guest.complete,"reliable tail releases both seats");
        ++cases;
    }
    std::printf("PASS r764 %u generated input schedules across both seats, clock edges, loss, delay and receipts\n",cases);
}
