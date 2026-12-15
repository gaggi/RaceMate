#include "Core.h"
#include <cmath>
#include <algorithm>
using namespace rm;
void Require(bool,const char*);
void Near(double,double,const char*);
namespace {
Session Race() {
    Session s; s.type="Race"; s.number=1; s.key="prediction-test";
    s.drivers.push_back({0,1,2000,0xffcc44,false,false,"Leader","12","GT3"});
    s.drivers.push_back({1,2,2000,0x55aaff,false,false,"Own car","24","GT4"});
    return s;
}
void Progress(Car& car,double progress) {
    car.completed=static_cast<int>(std::floor(progress)); car.lap=car.completed+1; car.pct=progress-car.completed;
    car.estTime=car.pct*100; car.best=car.last=100; car.surface=3;
}
Frame RacingFrame() {
    Frame f; f.connected=f.onTrack=f.fuelKnown=f.timeLeftKnown=true; f.session=1; f.player=1; f.state=4;
    f.time=1200; f.timeLeft=1103; f.fuel=20; f.lastLap=f.bestLap=100; f.lapsLeft=32767;
    Progress(f.cars[0],10.98); f.cars[0].position=1;
    Progress(f.cars[1],8.5); f.cars[1].position=2;
    f.lapCompleted=8; f.lapPct=.5; return f;
}
void PitHistoryTests() {
    Driver gt; gt.carName="Porsche 911 GT3 R (992)";
    Require(TireLabel(gt,0)=="Dry" && TireLabel(gt,1)=="Wet" && TireLabel(gt,-1).empty(),"GT3 tire labels");
    gt.carName="Porsche 963 GTP"; Require(TireLabel(gt,0)=="Dry" && TireLabel(gt,1)=="Wet","GTP tire labels");
    Driver indy; indy.carName="Dallara IR18";
    Require(TireLabel(indy,0)=="Primary" && TireLabel(indy,1)=="Alternate" && TireLabel(indy,2)=="Wet","IndyCar compounds distinguish dry and wet");
    Driver formula; formula.carName="Dallara iR-01";
    Require(TireLabel(formula,0)=="Soft" && TireLabel(formula,1)=="Medium" && TireLabel(formula,2)=="Hard" && TireLabel(formula,3).empty(),"three dry compounds do not become wet");
    formula.carName="Mercedes-AMG W13 E Performance"; Require(TireLabel(formula,1)=="Medium","W13 compound labels");

    Require(CarBrand("bmwm4gt3","BMW M4 GT3")=="BMW" && CarBrand("astonmartin_vantagegt3","")=="Aston Martin" && CarBrand("mercedesamgevogt3","")=="Mercedes","brands from CarPath");
    Require(CarBrand("rayff1600","Ray FF1600")=="Ray" && CarBrand("","").empty(),"brand falls back to the first word of the car name");
    Require(CarBrand("amvantageevogt3","Aston Martin Vantage GT3 EVO")=="Aston Martin" && CarBrand("amvantagegt4","")=="Aston Martin","Aston Martin's short paths");
    Require(CarBrand("xyz123","Aston Martin DBR9 GT1")=="Aston Martin" && CarBrand("xyz123","Mercedes-AMG GT3 2020")=="Mercedes","a path without the maker: its name");
    {
        // A league class without a short name: GT3 from every car's name; one model gives its name; nothing shared, no name.
        std::vector<Driver> drivers(5);
        const char* cars[]={"Aston Martin Vantage GT3 EVO","Mercedes-AMG GT3 2020","Porsche 911 GT3 R (992)","Ford Mustang GT3","BMW M2 CS Racing"};
        for(int i=0;i<5;++i) { drivers[i].classId=i<4?4091:7; drivers[i].carName=cars[i]; }
        drivers[4].paceCar=true; drivers.push_back(drivers[0]); drivers.back().classId=12; drivers.back().className="GT4";
        NameUnnamedClasses(drivers);
        Require(drivers[0].className=="GT3" && drivers[3].className=="GT3" && drivers[4].className.empty() && drivers[5].className=="GT4","unnamed class takes its cars' common class");
        // IDs iRacing does not list, so the cars name them.
        std::vector<Driver> cup(2); for(auto& d:cup) { d.classId=900005; d.carName="Porsche 911 GT3 Cup (992)"; }
        std::vector<Driver> mixed(2); mixed[0].carName="Mazda MX-5 Cup"; mixed[1].carName="Toyota GR86"; for(auto& d:mixed) d.classId=900006;
        NameUnnamedClasses(cup); NameUnnamedClasses(mixed);
        Require(cup[0].className=="Porsche 911 GT3 Cup (992)" && mixed[0].className.empty(),"one model names its class; nothing in common leaves it unnamed");
    }
    {
        // Known CarClassIDs without a short name take iRacing's, before anything from the cars.
        Require(KnownClassName(4029)=="GTP" && KnownClassName(4011)=="IMSA23" && KnownClassName(900001).empty(),"class names by CarClassID");
        std::vector<Driver> drivers(3);
        drivers[0].classId=4029; drivers[0].carName="Porsche 963 GTP";
        drivers[1].classId=4011; drivers[1].carName="Ferrari 296 GT3";
        drivers[2].classId=4029; drivers[2].carName="Acura ARX-06 GTP";
        NameUnnamedClasses(drivers);
        Require(drivers[0].className=="GTP" && drivers[2].className=="GTP" && drivers[1].className=="IMSA23","a missing name comes from the class list, not the cars");
        // A name from the session stays, also for a known ID.
        std::vector<Driver> named(2); for(auto& d:named) { d.classId=4029; d.carName="Porsche 963 GTP"; }
        named[0].className=named[1].className="Hypercar";
        NameUnnamedClasses(named);
        Require(named[0].className=="Hypercar" && named[1].className=="Hypercar","the session's class name has priority");
        // Pace car and spectators stay unnamed.
        std::vector<Driver> pace(1); pace[0].classId=4029; pace[0].paceCar=true;
        NameUnnamedClasses(pace); Require(pace[0].className.empty(),"the pace car takes no class name");
    }
    {
        // Standings keep classes apart by CarClassID: known names, two unknown classes of the same name, and an
        // unknown one with nothing to name it, shown by its number.
        Session s=Race(); Frame f=RacingFrame();
        s.drivers.clear();
        const int ids[]={4029,4011,900001,900002,900003};
        const char* cars[]={"Porsche 963 GTP","Ferrari 296 GT3","Ford Mustang GT3","BMW M4 GT3","Mystery Car"};
        for(int i=0;i<5;++i) {
            Driver d; d.index=i; d.classId=ids[i]; d.carName=cars[i]; d.name="Driver "+std::to_string(i); d.number=std::to_string(i+1);
            s.drivers.push_back(d); Progress(f.cars[i],10-i); f.cars[i].position=i+1; f.cars[i].classPosition=1;
        }
        f.player=0;
        NameUnnamedClasses(s.drivers);
        StandingsOptions options; options.separateClasses=true;
        const auto groups=SelectStandings(s,f,options);
        auto named=[&](int id) { for(const auto& g:groups) if(g.classId==id) return g.name; return std::string("missing"); };
        Require(groups.size()==5,"every CarClassID is its own group");
        Require(named(4029)=="GTP" && named(4011)=="IMSA23","known IDs show iRacing's class names");
        Require(named(900001)=="Ford Mustang GT3" && named(900002)=="BMW M4 GT3","unknown IDs keep the names from their cars");
        Require(named(900003)=="Mystery Car","one car names its class");
        s.drivers[3].carName="Ford Mustang GT3"; s.drivers[3].className.clear(); s.drivers[2].className.clear();
        NameUnnamedClasses(s.drivers);
        const auto same=SelectStandings(s,f,options);
        int sameName=0; for(const auto& g:same) if(g.name=="Ford Mustang GT3") ++sameName;
        Require(same.size()==5 && sameName==2,"two classes of the same name stay apart");
        s.drivers[4].className.clear(); s.drivers[4].carName.clear(); NameUnnamedClasses(s.drivers);
        std::string unnamed="missing"; for(const auto& g:SelectStandings(s,f,options)) if(g.classId==900003) unnamed=g.name;
        Require(unnamed=="Class 900003","a class with no name at all shows its number");
    }
    Require(CarBrand("rufrt12r","")=="RUF" && CarBrand("fordgt2017","Ford GT")=="Ford" && CarBrand("trucks\\silverado","")=="Chevrolet","short fragments match at the start only");

    auto s=Race(); auto f=RacingFrame(); PitHistory history;
    {
        // Equal ratings: the class leader gains, the last loses, about as much; other classes rank separately.
        auto rated=Race(); auto order=RacingFrame();
        rated.drivers={{0,1,2000},{1,1,2000},{2,1,2000},{3,2,1500}};
        for(int i=0;i<3;++i) order.cars[i].classPosition=i+1;
        order.cars[3].classPosition=1;
        const auto change=IRatingChanges(rated,order);
        Require(change[0]>0 && change[2]<0 && std::abs(change[0]+change[2])<=2 && std::abs(change[1])<=2,"equal ratings: gain for the leader, loss for the last");
        Require(change[3]==NoRatingChange,"a class of one has no change");
        rated.drivers[2].rating=4000; Require(IRatingChanges(rated,order)[2]<change[2],"losing to weaker drivers costs more");
        rated.drivers[2].ai=true; Require(IRatingChanges(rated,order)[2]==NoRatingChange && IRatingChanges(rated,order)[0]!=change[0],"AI drivers have no iRating change and do not count for others");
        rated.type="Practice"; Require(IRatingChanges(rated,order)[0]==NoRatingChange,"no change outside races");
    }
    s.gridPositions[0]=4; s.gridPositions[1]=7;
    Row row; row.driver=s.drivers[1]; row.car.position=5; row.car.classPosition=1;
    Require(PositionsGained(s,row,false)==2,"overall gained positions use starting grid");
    Require(PositionsGained(s,row,true)==0,"class gained excludes other classes");
    s.drivers.push_back({2,2}); s.gridPositions[2]=3;
    Require(PositionsGained(s,row,true)==1,"class starting position counts same class only");
    row.car.position=9; Require(PositionsGained(s,row,false)==-2,"lost positions have negative sign");
    s.type="Practice"; Require(PositionsGained(s,row,false)==-MaxCars,"practice has no gained positions"); s.type="Race";
    history.Update(s,f); f.time+=.1; f.cars[0].pit=true; f.cars[0].surface=1; history.Update(s,f);
    Require(f.cars[0].towing,"direct track to stall return detected as tow");
    f.time+=1; history.Update(s,f); Require(f.cars[0].towing,"inferred tow persists in stall");
    f.cars[0].towingKnown=true; f.cars[0].towing=false; f.time+=1; history.Update(s,f);
    Require(!f.cars[0].towing,"direct SDK tow state overrides inferred state");
    f.cars[0].towingKnown=false; f.cars[0].surface=2; f.time+=.1; history.Update(s,f); Require(!f.cars[0].towing,"leaving stall clears tow");
    f.time+=.1; f.cars[0].surface=1; history.Update(s,f); Require(!f.cars[0].towing,"normal lane to stall visit is not tow");
    history.Reset(); history.Update(s,f); Require(!f.cars[0].towing,"joining at stall does not invent tow");
    f=RacingFrame(); history.Reset();
    history.Update(s,f); f.time+=1; f.cars[0].pit=true; f.cars[0].lap=12; history.Update(s,f);
    f.time+=4; history.Update(s,f); f.time+=1; f.cars[0].pit=false; history.Update(s,f);
    Require(f.cars[0].lastPitLap==12,"pit entry lap retained"); Near(f.cars[0].lastPitDuration,5,"pit entry to exit duration");
    Require(f.cars[0].outLap,"observed pit exit starts outlap");
    f.time+=1; history.Update(s,f); Require(f.cars[0].outLap,"outlap persists between crossings");
    f.time+=1; f.cars[0].lap=13; history.Update(s,f); Require(!f.cars[0].outLap,"finish crossing ends outlap");
    history.Reset(); f.cars[0].pit=true; history.Update(s,f); f.time+=1; f.cars[0].pit=false; history.Update(s,f);
    Require(f.cars[0].lastPitLap<0,"joining during pit visit does not invent duration");
    Require(f.cars[0].outLap,"outlap needs observed exit but not full pit entry history");
    f.time+=1; f.cars[0].pit=true; history.Update(s,f); f.time+=10; f.cars[0].pit=false; history.Update(s,f);
    Require(f.cars[0].lastPitLap<0 && !f.cars[0].outLap,"telemetry gaps discard partial visits and unknown outlap");
    f.time-=100; history.Update(s,f); Require(f.cars[0].lastPitDuration<0,"replay rewind clears stop history");
    // Laps since the last stop and the stop count: unknown when joining mid-race, counted when watched from the start.
    history.Reset(); f=RacingFrame(); history.Update(s,f);
    Require(f.cars[0].stintLaps==-1 && f.cars[0].stops==-1,"joining mid-race leaves stint and stops unknown");
    f.time+=1; f.cars[0].pit=true; history.Update(s,f); Require(f.cars[0].stintLaps==-1,"a pit visit alone does not start a stint");
    f.time+=1; f.cars[0].pit=false; history.Update(s,f); Require(f.cars[0].stintLaps==0 && f.cars[0].stops==-1,"pit exit starts a stint, stop count stays unknown");
    f.time+=1; Progress(f.cars[0],13.2); history.Update(s,f); Require(f.cars[0].stintLaps==3,"stint counts laps since pit exit");
    history.Reset(); f=RacingFrame(); Progress(f.cars[0],0.1); f.time=10; history.Update(s,f);
    Require(f.cars[0].stintLaps==0 && f.cars[0].stops==0,"watched from the start: no stops, stint from lap 0");
    f.time+=1; Progress(f.cars[0],5.5); history.Update(s,f); Require(f.cars[0].stintLaps==5,"first stint counts race laps");
    f.time+=1; f.cars[0].pit=true; history.Update(s,f); Require(f.cars[0].stintLaps==0,"car in the pits shows L0");
    f.time+=1; f.cars[0].pit=false; history.Update(s,f); Require(f.cars[0].stops==1,"observed stop counted");
    // Separate time stopped inside the stall from transit, creeping and waiting elsewhere.
    history.Reset(); f=RacingFrame(); s.trackMeters=1000; auto& c=f.cars[0]; c.pct=.5;
    history.Update(s,f); f.time+=1; c.pit=true; c.pct=.6; history.Update(s,f);
    f.time+=.5; c.surface=1; c.pct=.601; history.Update(s,f);
    f.time+=.5; history.Update(s,f); Near(c.pitStationary,.5,"live stationary time starts after sustained stillness");
    history.Update(s,f); Near(c.pitStationary,.5,"duplicate snapshots do not add stationary time");
    f.time+=1; history.Update(s,f); Near(c.pitStationary,1.5,"stationary time accumulates at stall");
    f.time+=.5; c.pct=.602; history.Update(s,f);
    f.time+=.5; c.surface=3; c.pct=.65; history.Update(s,f);
    f.time+=.5; history.Update(s,f); // stopped in the lane, outside the stall
    f.time+=.5; c.pit=false; history.Update(s,f);
    Near(c.lastPitStationary,1.5,"moving in stall and lane waiting do not count as service standstill");
    Near(c.lastPitDuration,4,"lane duration remains independent of stationary time");
    f.time+=1; c.pit=true; history.Update(s,f); f.time+=.5; c.surface=1; history.Update(s,f);
    f.time+=2; history.Update(s,f); f.time+=.5; c.pit=false; c.surface=3; history.Update(s,f);
    Require(c.lastPitStationary<0,"sample gaps invalidate stationary result");
    history.Reset(); c.pit=true; c.surface=1; history.Update(s,f);
    f.time+=1; history.Update(s,f); f.time+=1; c.pit=false; c.surface=3; history.Update(s,f);
    Require(c.lastPitStationary<0,"joining mid-stop does not invent stationary duration");
    history.Reset(); s.trackMeters=-1; c.pit=false; history.Update(s,f);
    f.time+=.5; c.pit=true; history.Update(s,f); f.time+=.5; c.surface=1; history.Update(s,f);
    f.time+=.5; history.Update(s,f); f.time+=.5; c.pit=false; c.surface=3; history.Update(s,f);
    Require(c.lastPitStationary<0,"missing position speed information is unavailable, not zero");
    history.Reset(); c.speed=0; c.pit=false; history.Update(s,f);
    f.time+=.5; c.pit=true; history.Update(s,f); f.time+=.5; c.surface=1; history.Update(s,f);
    f.time+=1; history.Update(s,f); f.time+=.5; c.speed=2; history.Update(s,f);
    f.time+=.5; c.pit=false; c.surface=3; history.Update(s,f);
    Near(c.lastPitStationary,1,"direct own-car speed works without track length");
    const auto parsed=ParseSession("DriverInfo:\n Drivers:\n - CarIdx: 0\n   UserName: Test\n   LicString: A 3.45\n   LicColor: 0x123456\n   IRating: 2345\n",0);
    Require(parsed.drivers.size()==1 && parsed.drivers[0].license=="A 3.45" && parsed.drivers[0].licenseColor==0x123456 && parsed.drivers[0].rating==2345,"license color and rating parsed");
}
void PitWindowTests() {
    auto s=Race(); auto f=RacingFrame(); s.fuelCapacity=30; f.lapCompleted=7; f.lapPct=.45; f.fuel=27.4; f.pit=false;
    auto window=CalculatePitWindow(s,f,12.55,3.12);
    Require(window.status==PitWindowStatus::Open && window.currentLap==8 && window.firstLap==11 && window.lastLap==17 && window.finishLap==20,"one final tank opens when remaining consumption fits capacity and closes before empty");
    const auto later=f; f.lapCompleted=9; f.fuel-=2*3.12; window=CalculatePitWindow(s,f,10.55,3.12);
    Require(window.firstLap==11 && window.lastLap==17,"window stays stable as laps and fuel advance together");
    {
        // A reserve kept at the finish: needed like a lap more, so the window opens a lap later; its end and the finish stay.
        const auto plain=CalculatePitWindow(s,later,12.55,3.12), kept=CalculatePitWindow(s,later,12.55,3.12,-1,1);
        Require(kept.firstLap==plain.firstLap+1 && kept.lastLap==plain.lastLap && kept.finishLap==plain.finishLap,"reserve moves the window's start only");
        Near(kept.fuelAtEnd,plain.fuelAtEnd-3.12,"fuel at the finish counts above the reserve");
        auto close=later; close.fuel=40;
        Require(CalculatePitWindow(s,close,12.55,3.12).status==PitWindowStatus::NoStopNeeded && CalculatePitWindow(s,close,12.55,3.12,-1,1/3.12).status!=PitWindowStatus::NoStopNeeded,"a litre of reserve turns a narrow finish into a stop");
        // Below zero: arriving with a lap less in the tank, as when saving fuel at the end.
        const auto less=CalculatePitWindow(s,later,12.55,3.12,-1,-1);
        Near(less.fuelAtEnd,plain.fuelAtEnd+3.12,"a reserve below zero leaves more at the finish");
        Require(less.firstLap==plain.firstLap-1 && less.lastLap==plain.lastLap,"a reserve below zero opens the window a lap earlier");
        auto short1=later; short1.fuel=3.12*12.55-2;
        Require(CalculatePitWindow(s,short1,12.55,3.12).status!=PitWindowStatus::NoStopNeeded && CalculatePitWindow(s,short1,12.55,3.12,-1,-1).status==PitWindowStatus::NoStopNeeded,"a reserve below zero can save a stop");
    }
    f=later; f.fuel=50; Require(CalculatePitWindow(s,f,12.55,3.12).status==PitWindowStatus::NoStopNeeded,"no green window when current fuel already reaches finish");
    f.fuel=2; Require(CalculatePitWindow(s,f,30,3.12).stops==4,"multi-stop race provides next-stop window instead of suppressing it");
    f.lapCompleted=10; f.lapPct=0; f.fuel=9; s.fuelCapacity=30;
    window=CalculatePitWindow(s,f,10,3); Require(window.firstLap==11 && window.lastLap==13,"exact empty crossing is excluded and current lap number is completed plus one");
    f.replay=true; Require(CalculatePitWindow(s,f,10,3).status==PitWindowStatus::Unavailable,"replay pit window unavailable"); f.replay=false;
    s.fuelCapacity=-1; Require(CalculatePitWindow(s,f,10,3).status==PitWindowStatus::Unavailable,"missing tank capacity does not invent a window");
    s.fuelCapacity=30; f.pit=true; Require(CalculatePitWindow(s,f,10,3).status==PitWindowStatus::Unavailable,"pit and refueling suppress old window"); f.pit=false;
    Require(CalculatePitWindow(s,f,-1,3).status==PitWindowStatus::Unavailable && CalculatePitWindow(s,f,10,0).status==PitWindowStatus::Unavailable,"unknown forecast or consumption unavailable");
    s.type="Practice"; Require(CalculatePitWindow(s,f,10,3).status==PitWindowStatus::Unavailable,"only race finish has final pit window");
    s.type="Race"; s.fuelCapacity=100; f=RacingFrame(); f.lapCompleted=0; f.lapPct=0; f.fuel=100;
    window=CalculatePitWindow(s,f,75,5,120);
    Require(window.stops==3 && window.firstLap==17 && window.lastLap==20 && !window.openNow,"three-stop race waits until early fill can preserve three stops");
    Near(window.timeEmpty,2400,"time empty uses average burn and own lap pace"); Near(window.fuelAtEnd,-275,"fuel at end retains signed shortfall");
    f.lapCompleted=5; f.fuel=75; window=CalculatePitWindow(s,f,70,5,120);
    Require(window.stops==3 && !window.openNow,"early pit window remains closed despite needing fuel later");
    f.fuel=100; Require(CalculatePitWindow(s,f,70,5).stops==3,"an early top-up would still leave three more stops and thus cost an extra stop");
    f.lapCompleted=17; f.fuel=15; window=CalculatePitWindow(s,f,58,5,120);
    Require(window.stops==3 && window.openNow,"scheduled first-stop window is open");
    f.fuel=100; window=CalculatePitWindow(s,f,58,5,120); Require(window.stops==2 && !window.openNow,"after first fill plan recomputes two stops and next window");
    f.lapCompleted=36; f.fuel=5; window=CalculatePitWindow(s,f,39,5,120); Require(window.stops==2 && window.openNow,"second-stop window preserves two remaining stops");
    f.fuel=100; Require(CalculatePitWindow(s,f,39,5).stops==1,"second fill leaves one final stop");
    f.lapCompleted=55; f.fuel=5; window=CalculatePitWindow(s,f,20,5); Require(window.stops==1 && window.openNow,"final stop window opens");
    f.fuel=100; window=CalculatePitWindow(s,f,20,5); Require(window.stops==0 && window.fuelAtEnd==0,"final fill reaches finish with zero planned surplus");
    f.fuel=110; Near(CalculatePitWindow(s,f,20,5).fuelAtEnd,10,"positive finish fuel remains signed surplus");
    s.fuelCapacity=-1; window=CalculatePitWindow(s,f,20,5,120); Require(window.stops<0 && window.timeEmpty>0 && window.fuelAtEnd==10,"missing capacity does not hide independently known time and finish fuel");
    auto restricted=ParseSession("DriverInfo:\n DriverCarFuelMaxLtr: 100\n DriverCarMaxFuelPct: 0.3\n Drivers:\n - CarIdx: 0\n   CarClassMaxFuelPct: 0.5\n",0);
    Near(restricted.fuelCapacity,30,"capacity respects series restriction from own-driver metadata");
    Require(ParseSession("DriverInfo:\n DriverCarFuelMaxLtr: 100\n",0).fuelCapacity<0,"missing restriction remains unknown");
}
void TimedTests() {
    PitHistoryTests();
    auto s=Race(); auto f=RacingFrame(); RacePredictor calculator; calculator.Update(s,f);
    auto p=calculator.Predict(s,f);
    Require(p.status==PredictionStatus::Racing && p.finish.valid,"timed race forecast available before fuel learning");
    Near(p.finish.leaderTotalDistance,22.01,"leader total at expiry retains fractional laps");
    Near(p.finish.leaderDistance,12.02,"leader remaining finish distance includes partial lap");
    Require(p.finish.leaderCrossings==13,"leader integer laps are displayed independently of fractional distance");
    Near(p.finish.finalLapTimeLeft,1,"clock remaining when leader starts final lap");
    Near(p.finish.leaderFinishIn,1202,"leader crossing after expiry, no blanket extra lap");
    auto shortRace=f; shortRace.timeLeft=49;
    Near(calculator.Predict(s,shortRace).finish.finalLapTimeLeft,47,"short race clock at upcoming final lap start");
    shortRace.timeLeft=0;
    Near(calculator.Predict(s,shortRace).finish.finalLapTimeLeft,98,"clock at already started final lap remains anchored to lap start");
    Near(p.finish.ownFinishIn,1250,"own crossing after leader");
    Near(p.finish.ownDistance,12.5,"own fuel distance, not leader distance");
    Require(p.finish.ownCrossings==13,"own integer crossings are separate from distance");
    f.player=0; f.lapCompleted=10; f.lapPct=.98;
    p=calculator.Predict(s,f);
    Near(p.finish.ownFinishIn,p.finish.leaderFinishIn,"player is leader does not add another lap at simultaneous finish");
    Require(p.finish.ownCrossings==13,"leader's own crossing count");
    // A car in the pit lane carries the assumed pit loss until its own stop has been measured.
    f=RacingFrame(); f.cars[0].pit=true;
    Near(calculator.Predict(s,f).finish.leaderTotalDistance,22.01-.45,"active pit visit delays the leader by the assumed loss");
    // Fractional leader distance and the clock at the final-lap start are distinct
    // from the player's rounded finishing lap and need no consumption samples.
    f=RacingFrame(); f.timeLeft=1316.25;
    f.cars[0].best=f.cars[0].last=162.5; f.cars[0].estTime=f.cars[0].pct*162.5;
    f.lastLap=f.bestLap=f.cars[1].last=f.cars[1].best=180; f.cars[1].estTime=f.cars[1].pct*180;
    p=calculator.Predict(s,f);
    Near(p.finish.leaderTotalDistance,19.08,"19.08 leader laps at expiry are not rounded to the own final lap");
    Near(p.finish.finalLapTimeLeft,13,"leader starts the projected final lap with thirteen seconds on the race clock");
    Near(p.finish.leaderDistance,9.02,"leader remaining distance to the flag differs from total progress at expiry");
    f.cars[0].pit=true; p=calculator.Predict(s,f);
    Require(p.finish.valid && p.finish.leaderTotalDistance<19,"a leader's active pit loss can remove the twentieth race lap");
    s.drivers.push_back({2,1,2100,0xffcc44,false,false,"Challenger","13","GT3"});
    Progress(f.cars[2],10.92); f.cars[2].position=2; f.cars[1].position=3;
    f.cars[2].best=f.cars[2].last=162.5; f.cars[2].estTime=f.cars[2].pct*162.5;
    p=calculator.Predict(s,f);
    Require(p.finish.winner==2 && p.finish.raceFinishIn>f.timeLeft,"another contender can preserve the extra lap when the old leader pits");
    Near(10.92+p.finish.raceFinishIn/162.5,20,"leader pit loss alone must not automatically cut a lap for the whole race");
}
void LeaderChangeTests() {
    auto s=Race(); auto f=RacingFrame();
    s.drivers.push_back({2,1,2100,0xffcc44,false,false,"Challenger","13","GT3"});
    Progress(f.cars[2],10.7); f.cars[2].position=2; f.cars[1].position=3;
    RacePredictor calculator; calculator.Update(s,f); auto p=calculator.Predict(s,f);
    Require(p.finish.winner==0,"leader keeps the win at equal pace");
    f.cars[2].best=f.cars[2].last=90; f.cars[2].estTime=f.cars[2].pct*90;
    p=calculator.Predict(s,f); Require(p.finish.winner==2,"pace-based leadership change without a pit stop");
}
void CrossingInvariantTests() {
    for(double leaderPct:{0.0,.1,.5,.98}) for(double ownPct:{0.0,.2,.7,.99}) for(double expiry:{0.0,49.0,100.0,250.0,1103.0}) {
        auto s=Race(); auto f=RacingFrame(); f.timeLeft=expiry;
        Progress(f.cars[0],10+leaderPct); Progress(f.cars[1],8+ownPct);
        f.lastLap=f.bestLap=f.cars[1].last=f.cars[1].best=121;
        f.cars[1].estTime=ownPct*121;
        RacePredictor predictor; predictor.Update(s,f); const auto forecast=predictor.Predict(s,f);
        {   const auto& scene=forecast.finish;
            Require(scene.valid && scene.ownFinishIn>=scene.raceFinishIn-1e-6,"own crossing never precedes predicted checkered");
            Near(scene.ownDistance,scene.ownCrossings-ownPct,"fuel distance equals partial lap plus full laps");
            if(scene.ownCrossings>1) Require(scene.ownFinishIn-121<scene.raceFinishIn+1e-6,"own finish uses first eligible crossing, not an extra lap");
            Require(scene.raceFinishIn>expiry-1e-6,"timed race flag cannot precede timer expiry");
        }
    }
}
void LimitAndStateTests() {
    auto s=Race(); auto f=RacingFrame(); RacePredictor calculator; calculator.Update(s,f);
    s.totalLaps=20;
    auto p=calculator.Predict(s,f);
    Near(p.finish.leaderFinishIn,902,"combined limits use earlier lap limit");
    Near(p.finish.leaderTotalDistance,20,"earlier lap limit caps total distance instead of driving past race finish");
    Near(p.finish.ownDistance,9.5,"lapped driver's distance follows leader lap limit");
    f.timeLeft=-1; f.timeLeftKnown=false;
    Near(calculator.Predict(s,f).finish.leaderFinishIn,902,"pure lap race supported");
    s.totalLaps=-1; Require(!calculator.Predict(s,f).finish.valid,"unknown race limits are not guessed");
    f.timeLeftKnown=true;
    Near(calculator.Predict(s,f).finish.leaderFinishIn,2,"expired timer still waits for leader line crossing");
    f=RacingFrame(); f.state=3; Require(calculator.Predict(s,f).status==PredictionStatus::Gridding,"no pre-race forecast");
    f.state=4; f.replay=true; Require(calculator.Predict(s,f).status==PredictionStatus::Replay,"no replay race prediction");
    {
        // Spectating live sets IsReplayPlaying too; only footage behind live stops the forecast.
        auto live=f; live.onTrack=false; live.replaySession=live.session; live.replayTime=live.time;
        Require(calculator.Predict(s,live).status!=PredictionStatus::Replay,"spectating live keeps the forecast");
        live.replayFramesBehind=1; Require(calculator.Predict(s,live).status!=PredictionStatus::Replay,"live point by frame count");
        auto review=live; review.replayFramesBehind=-1; review.replayTime=live.time-30;
        Require(calculator.Predict(s,review).status==PredictionStatus::Replay,"old footage stops the forecast");
        review.replay=false; Require(calculator.Predict(s,review).status==PredictionStatus::Replay,"paused replay is still a replay");
        review.replayFramesBehind=600; review.replayTime=live.time; Require(calculator.Predict(s,review).status==PredictionStatus::Replay,"frames behind live win over times");
    }
    f.replay=false; f.cars[0].surface=-1; Require(calculator.Predict(s,f).status==PredictionStatus::MissingLeader,"missing leader position cannot silently use another car");
    f=RacingFrame(); f.cars[1].surface=-1;
    p=calculator.Predict(s,f); Require(p.finish.valid && p.finish.ownDistance<0 && p.status==PredictionStatus::MissingPace,"leader forecast remains visible when own car unavailable");
    f=RacingFrame(); f.state=5; calculator.Update(s,f);
    p=calculator.Predict(s,f); Require(p.finish.ownCrossings==1 && p.finish.raceFinishIn==0,"checkered does not keep forecasting extra race laps");
    for(int t=1;t<=51;++t) { f.time=1200+t; Progress(f.cars[1],8.5+t*.01); calculator.Update(s,f); }
    Require(calculator.Predict(s,f).finish.ownCrossings==0,"own finish is latched after post-checkered crossing");
    f.state=6; p=calculator.Predict(s,f); Require(p.status==PredictionStatus::Finished && p.finish.ownDistance==0,"cooldown needs no fuel to finish");
    f.cars[0].surface=-1; f.cars[0].position=0;
    Require(calculator.Predict(s,f).finish.ownDistance==0,"finished state remains authoritative after leader disconnects");
    s.type="Practice"; Require(calculator.Predict(s,f).status==PredictionStatus::NotRace,"practice does not claim a race finish");
}
void HistoryTests() {
    auto s=Race(); auto f=RacingFrame(); RacePredictor calculator;
    for(int t=0;t<=1000;++t) {
        f.time=t; f.timeLeft=2000-t;
        double progress;
        bool pit=false;
        if(t<400) progress=.2+t*.01;
        else if(t<440) { progress=4.2+(t-400)*.0025; pit=true; }
        else if(t<900) progress=4.3+(t-440)*.01;
        else if(t<930) { progress=8.9+(t-900)/300.0; pit=true; }
        else progress=9+(t-930)*.01;
        Progress(f.cars[0],progress); f.cars[0].pit=pit;
        Progress(f.cars[1],std::max(.05,progress-.1)); f.lapCompleted=f.cars[1].completed; f.lapPct=f.cars[1].pct;
        calculator.Update(s,f);
    }
    Near(calculator.Predict(s,f).leaderPace,100,"pit laps excluded from learned race pace");
    // Observed stops measured 25 s of loss; a new pit visit uses that instead of the assumed 45 s.
    f.time+=1; Progress(f.cars[0],f.cars[0].completed+f.cars[0].pct+.0025); f.cars[0].pit=true; calculator.Update(s,f);
    RacePredictor unmeasured;
    Near(unmeasured.Predict(s,f).finish.leaderFinishIn-calculator.Predict(s,f).finish.leaderFinishIn,20,"measured pit loss replaces the assumption");
}
void MulticlassEnduranceTests() {
    auto s=Race(); s.fuelCapacity=100;
    auto f=RacingFrame(); f.timeLeft=3600; f.pit=false;
    Progress(f.cars[0],100.25); f.cars[0].best=f.cars[0].last=60; f.cars[0].estTime=15;
    Progress(f.cars[1],50.5); f.cars[1].best=f.cars[1].last=120; f.cars[1].estTime=60;
    f.lastLap=f.bestLap=120; f.lapCompleted=50; f.lapPct=.5;
    // A faster car in our own class must not replace the overall race leader.
    s.drivers.push_back({2,2,2200,0x55aaff,false,false,"Class leader","25","GT4"});
    Progress(f.cars[2],51.1); f.cars[2].position=2; f.cars[2].best=f.cars[2].last=118; f.cars[2].estTime=11.8;
    f.cars[1].position=3;
    RacePredictor predictor; predictor.Update(s,f);
    auto prediction=predictor.Predict(s,f);
    Require(prediction.leader==0 && prediction.finish.winner==0,"multiclass uses overall leader, not own class leader");
    Near(prediction.finish.raceFinishIn,3645,"overall leader triggers flag after timed expiry");
    Near(prediction.finish.leaderTotalDistance,160.25,"leader total is fractional progress at timer expiry including completed laps");
    Near(prediction.finish.leaderDistance,60.75,"fast class remaining distance");
    Near(prediction.finish.ownDistance,30.5,"slow class needs half the distance plus its eligible finish crossing");
    Near(prediction.finish.ownFinishIn,3660,"lapped slow class finishes at first own line crossing after flag");
    Require(prediction.finish.leaderCrossings==61 && prediction.finish.ownCrossings==31,"thirty further laps lost over one remaining hour");
    Require(prediction.finish.leaderLaps==161 && prediction.finish.ownLaps==81,"finishing laps show the lapped car's eighty laps fewer");
    // Learn fuel independently, then feed the slow-class forecast into the entire fuel plan.
    FuelCalculator fuel; auto learning=f; learning.time=0; learning.lapCompleted=0; learning.fuel=100;
    fuel.Update(s,learning);
    for(int lap=1;lap<=11;++lap) { learning.time=lap*120; learning.lapCompleted=lap; learning.fuel-=3; fuel.Update(s,learning); }
    f.fuel=20; const auto plan=fuel.Plan(f,&prediction);
    Near(plan.lapsToFinish,30.5,"fuel plan preserves slow class distance despite being many laps behind");
    Near(plan.estimates[5].consumption,3,"whole-race average learned for multiclass fuel plan");
    Near(plan.estimates[5].add,71.5,"fuel add uses own 91.5 liters required, not leader 182.25 liters");
    const auto window=CalculatePitWindow(s,f,plan.lapsToFinish,plan.estimates[5].consumption,prediction.ownPace);
    Near(window.fuelAtEnd,-71.5,"finish fuel uses same multiclass distance as refuel amount");
    Near(window.timeEmpty,800,"time empty uses own slower pace");
    Require(window.stops==1 && window.finishLap==81,"multiclass pit plan needs one stop and own lap 81 finish");
    Require(CalculatePitWindow(s,f,prediction.finish.leaderDistance,3).stops==2,"using leader distance would wrongly require an extra stop");
    auto lapRace=s; lapRace.totalLaps=161; auto untimed=f; untimed.timeLeft=-1; untimed.timeLeftKnown=false;
    const auto lapPrediction=predictor.Predict(lapRace,untimed);
    Near(lapPrediction.finish.leaderTotalDistance,161,"pure lap race total remains its finish lap limit");
    Near(lapPrediction.finish.ownDistance,30.5,"lapped own finish also follows overall leader in lap-limited races");
    f.timeLeft=10800;
    prediction=predictor.Predict(s,f);
    Near(prediction.finish.leaderTotalDistance,280.25,"three-hour leader total uses expiry position rather than integer finish goal");
    Near(prediction.finish.ownDistance,90.5,"three-hour slow-class forecast includes repeated future lapping");
    Require(prediction.finish.leaderCrossings-prediction.finish.ownCrossings==90,"ninety further leader crossings over three hours");
    f.timeLeft=3600; f.lastLap=f.bestLap=f.cars[1].best=f.cars[1].last=150; f.cars[1].estTime=75;
    prediction=predictor.Predict(s,f);
    Near(prediction.finish.ownDistance,24.5,"slower updated own pace lowers remaining distance without manual lap adjustment");
    Near(fuel.Plan(f,&prediction).estimates[5].add,53.5,"updated class pace propagates into required fuel");
}
void FuelForecastTests() {
    auto s=Race(); auto f=RacingFrame(); FuelCalculator fuel;
    f.pit=false; f.time=0; f.lapCompleted=0; f.fuel=100; fuel.Update(s,f);
    for(int i=1;i<=11;++i) { f.time=i*100; f.lapCompleted=i; f.fuel-=3; fuel.Update(s,f); }
    f.fuel=20;
    RacePredictor predictor; predictor.Update(s,f); const auto forecast=predictor.Predict(s,f);
    const auto plan=fuel.Plan(f,&forecast);
    Near(plan.estimates[1].add,forecast.finish.ownDistance*3-20,"baseline refuel uses own projected finish distance");
    RacePrediction missing;
    Require(fuel.Plan(f,&missing).estimates[1].add<0,"missing prediction never falls back to the obsolete time-plus-one rule");
    f.replay=true; Require(fuel.Plan(f,&forecast).estimates[1].add<0,"no refuel amount in replay");
}
void OpponentFuelTests() {
    auto s=Race(); auto f=RacingFrame(); s.drivers[1].classId=1; s.fuelCapacity=60;
    f.cars[0].fuelStintStart=1000;
    FuelPlan plan; plan.prediction.status=PredictionStatus::Racing; plan.prediction.finish.valid=true;
    plan.prediction.ownPace=100; plan.prediction.carFinishIn[0]=1700;
    plan.estimates[static_cast<int>(FuelMetric::Average10)]={3,-1,3};
    auto status=[&](int extra=1) { return OpponentFuel(s,f,plan,0,extra); };
    Require(status()==OpponentFuelStatus::End,"normal full-tank time budget reaches the finish");
    plan.prediction.carFinishIn[0]=1701;
    Require(status()==OpponentFuelStatus::End,"green does not require an additional reserve lap");
    plan.prediction.carFinishIn[0]=2000;
    Require(status(2)==OpponentFuelStatus::Save && status()==OpponentFuelStatus::None,"additional saving laps extend only the yellow time budget");
    plan.prediction.carFinishIn[0]=2001; Require(status(2)==OpponentFuelStatus::None,"beyond saving tolerance stays blank");
    plan.prediction.carFinishIn[0]=1800;
    Require(status(0)==OpponentFuelStatus::End,"exact normal range is green even with saving disabled");
    plan.prediction.carFinishIn[0]=1900;
    Require(status(1)==OpponentFuelStatus::Save && status(0)==OpponentFuelStatus::None,"plus one lap is yellow only and zero saving disables yellow");
    // Long circuits convert a lap of tolerance to more time; absolute race lap numbers do not enter the budget.
    plan.prediction.ownPace=600; plan.prediction.carFinishIn[0]=12400; s.trackMeters=24000;
    Require(status(1)==OpponentFuelStatus::Save,"Nordschleife tolerance is converted to 600 seconds");
    plan.prediction.ownPace=40; s.trackMeters=900;
    Require(status(1)==OpponentFuelStatus::None,"short circuit tolerance cannot cover a long time deficit");
    plan.prediction.ownPace=100; plan.prediction.carFinishIn[0]=1500;
    f.cars[0].fuelStintStart=-1; Require(status()==OpponentFuelStatus::None,"late join cannot assume unseen refuel"); f.cars[0].fuelStintStart=1000;
    f.cars[0].pit=true; Require(status()==OpponentFuelStatus::None,"pit visits hide the old stint forecast"); f.cars[0].pit=false;
    f.cars[0].towing=true; Require(status()==OpponentFuelStatus::None,"towed car has no fuel badge"); f.cars[0].towing=false;
    s.drivers[0].classId=2; Require(status()==OpponentFuelStatus::None,"another class stays blank"); s.drivers[0].classId=1;
    Require(OpponentFuel(s,f,plan,f.player,2)==OpponentFuelStatus::None,"own car uses its actual fuel calculator instead");
    f.onTrack=false; f.camera=0; Require(status()==OpponentFuelStatus::End,"watching another car still uses the actual player's class and fuel data"); f.onTrack=true;
    f.replay=true; Require(status()==OpponentFuelStatus::None,"no badge in replay"); f.replay=false;
    f.state=5; Require(status()==OpponentFuelStatus::None,"no stale badge after the flag"); f.state=4;
    f.connected=false; Require(status()==OpponentFuelStatus::None,"no badge disconnected"); f.connected=true;
    s.type="Practice"; Require(status()==OpponentFuelStatus::None,"no badge outside races"); s.type="Race";
    auto& estimate=plan.estimates[static_cast<int>(FuelMetric::Average10)];
    estimate.samples=2; Require(status()==OpponentFuelStatus::None,"wait for three clean fuel samples"); estimate.samples=3;
    estimate.consumption=std::numeric_limits<double>::quiet_NaN(); Require(status()==OpponentFuelStatus::None,"invalid consumption stays blank"); estimate.consumption=3;
    s.fuelCapacity=-1; Require(status()==OpponentFuelStatus::None,"unknown capacity stays blank"); s.fuelCapacity=60;
    plan.prediction.carFinishIn[0]=-1; Require(status()==OpponentFuelStatus::None,"missing per-car finish time stays blank");

    // Forecast all entrants at their own first crossing after the overall flag, including lapped cars.
    f=RacingFrame(); s=Race(); s.drivers.push_back({2,2}); Progress(f.cars[2],7.25); f.cars[2].position=3;
    RacePredictor predictor; predictor.Update(s,f); const auto prediction=predictor.Predict(s,f);
    Near(prediction.carFinishIn[0],prediction.finish.leaderFinishIn,"leader per-car finish matches leader forecast");
    Near(prediction.carFinishIn[1],prediction.finish.ownFinishIn,"player per-car finish matches own forecast");
    Near(prediction.carFinishIn[2],1275,"lapped opponent runs to its first crossing after the overall flag");
    Require(prediction.classLeader==prediction.leader,"without class positions the class leader is the overall leader");
    Require(prediction.finish.classLeaderLaps==prediction.finish.leaderLaps,"and its laps are the leader's");
    {
        // P1 of your class, ahead of you and behind the overall leader: its own laps at the flag.
        f=RacingFrame(); s=Race(); s.drivers.push_back({2,2}); Progress(f.cars[2],9.9); f.cars[2].position=2; f.cars[1].position=3;
        f.cars[0].classPosition=1; f.cars[2].classPosition=1; f.cars[1].classPosition=2;
        RacePredictor classes; classes.Update(s,f); const auto forecast=classes.Predict(s,f);
        Require(forecast.classLeader==2 && forecast.leader==0,"class leader is P1 of the player's class");
        Require(forecast.finish.classLeaderLaps>=forecast.finish.ownLaps && forecast.finish.classLeaderLaps<forecast.finish.leaderLaps,"class leader laps lie between own and overall leader laps");
        Require(forecast.finish.classLeaderTotalDistance>0,"class leader projected distance");
    }

    PitHistory history; f=RacingFrame(); auto& car=f.cars[0]; history.Update(s,f);
    Require(car.fuelStintStart<0,"joining mid-race has no fuel anchor");
    Require(car.stintStartTime<0,"joining mid-stint cannot invent its elapsed time");
    auto sample=[&](double seconds) { f.time+=seconds; history.Update(s,f); };
    auto stop=[&] {
        car.pit=true; car.surface=2; car.speed=20; sample(.5);
        car.surface=1; car.speed=0; sample(.5);
        for(int i=0;i<5;++i) sample(.5);
        car.surface=2; car.speed=20; sample(.5);
        car.pit=false; car.surface=3; sample(.5);
    };
    stop(); Near(car.fuelStintStart,f.time,"complete observed service stop anchors a full-tank assumption");
    Near(car.stintStartTime,f.time,"observed pit exit starts the stint clock");
    const double anchor=car.fuelStintStart; sample(.5); Near(car.fuelStintStart,anchor,"driving retains original fuel anchor");
    car.pit=true; car.surface=2; sample(.5); car.pit=false; car.surface=3; sample(.5);
    Require(car.fuelStintStart<0,"drive-through does not imply a new full tank");
    Near(car.stintStartTime,f.time,"drive-through exit starts the same stint clock as the existing lap counter");
    stop(); sample(6); Require(car.fuelStintStart<0,"telemetry gaps invalidate unseen fuel history");
    Require(car.stintStartTime<0,"telemetry gaps also invalidate the stint clock");
    stop(); car.surface=-1; sample(.5); car.surface=3; sample(.5); Require(car.fuelStintStart<0,"missing car invalidates fuel anchor");
    stop(); car.towingKnown=car.towing=true; sample(.5); car.towing=false; sample(.5); Require(car.fuelStintStart<0,"tow does not revive the previous fuel anchor");
    car.pit=true; car.surface=2; sample(.5); car.surface=1; car.speed=0; car.towing=true; sample(.5);
    car.towing=false; for(int i=0;i<5;++i) sample(.5); car.surface=2; sample(.5); car.pit=false; car.surface=3; sample(.5);
    Require(car.fuelStintStart<0,"a serviced tow visit cannot create a full tank assumption");
    stop(); f.replay=true; sample(.5); f.replay=false; sample(.5); Require(car.fuelStintStart<0,"replay invalidates the fuel anchor");
    stop(); ++f.session; sample(.5); Require(car.fuelStintStart<0,"session change discards fuel anchor");
    history.Reset(); f=RacingFrame(); f.state=3; Progress(f.cars[0],0); history.Update(s,f); f.state=4; sample(.5);
    Near(f.cars[0].fuelStintStart,f.time,"observed start anchors the initial full-tank assumption");
    Near(f.cars[0].stintStartTime,f.time,"observed race start starts the first stint clock");
    history.Reset(); history.Update(s,f); Require(f.cars[0].fuelStintStart<0,"first seen after green is not an observed start");
    history.Reset(); f.state=3; f.replay=true; history.Update(s,f); f.state=4; sample(.5); f.replay=false; sample(.5);
    Require(f.cars[0].fuelStintStart<0,"a replayed green flag cannot establish a live fuel anchor");
    Require(f.cars[0].stintStartTime<0,"a replayed green flag cannot establish a live stint clock");
}
}
// iRacing's estimate runs on the class reference lap: 60 s of a 120 s reference is half the lap, at a 100 s pace
// 50 s to the line, not 40 s from dividing by the car's own 100 s lap.
// Your laps: iRacing's own time when it arrives, the measured one without it; pit, caution and partial laps
// shown but not counted; a stint average that starts again after the pits; the session's best lap.
void LapTimesTests() {
    auto s=Race(); auto f=RacingFrame(); LapTimes times; f.flags=0; f.lastLap=-1;
    auto lap=[&](double seconds,double exact,bool pit=false,bool caution=false) {
        // Across a lap at 20 frames a second, then iRacing's time a few frames after the line.
        const int start=f.lapCompleted;
        for(double t=0;t<seconds;t+=.05) {
            f.time+=.05; f.pit=pit && t>seconds/2; f.inStall=false; f.flags=caution?SessionFlag::Caution:0;
            if(t+.05>=seconds) f.lapCompleted=start+1;
            times.Update(s,f);
        }
        f.pit=false; f.flags=0;
        for(int i=0;i<4;++i) { f.time+=.05; if(i==2 && exact>0) f.lastLap=exact; times.Update(s,f); }
    };
    auto wait=[&]{ for(int i=0;i<8;++i) { f.time+=.5; times.Update(s,f); } };
    times.Update(s,f);
    lap(100,0); // Joined mid-lap: not timed.
    Require(times.Summary().laps.empty(),"the first partial lap is not timed");
    lap(100,99.512); lap(98,98.004); lap(99,0); wait();
    auto sum=times.Summary();
    Require(sum.laps.size()==3 && std::abs(sum.laps[0].time-99.512)<1e-9 && std::abs(sum.laps[1].time-98.004)<1e-9,"iRacing's own lap time replaces the measured one");
    Require(std::abs(sum.laps[2].time-99)<.3 && sum.laps[2].counted,"without iRacing's time the measured one stays");
    Require(sum.stintLaps==3 && std::abs(sum.best-98.004)<1e-9,"the best lap of the session");
    lap(97,97.1,false,true);
    sum=times.Summary(); Require(sum.laps.back().caution && !sum.laps.back().counted && std::abs(sum.best-98.004)<1e-9 && sum.stintLaps==3,"a caution lap is shown but not counted");
    lap(120,120.3,true); // In-lap: the stint ends when the car leaves the pits.
    lap(110,110.2);      // Out-lap of the next stint.
    sum=times.Summary(); Require(sum.laps.back().pit && sum.stintLaps==0 && sum.stintAverage<0 && sum.laps.back().stint==sum.laps.front().stint+1,"leaving the pits starts a stint; its out-lap does not count");
    lap(98.5,98.5); lap(97.5,97.5);
    sum=times.Summary(); Require(sum.stintLaps==2 && std::abs(sum.stintAverage-98)<1e-9 && std::abs(sum.best-97.5)<1e-9,"the stint average counts only this stint's laps");
    for(int i=0;i<12;++i) lap(99,99+i*.01);
    wait();
    Require(times.Summary().laps.size()==static_cast<size_t>(LapTimes::Size) && times.Summary().stintLaps==14,"ten laps listed; the stint average counts all of the stint");
    f.session=2; times.Update(s,f); Require(times.Summary().laps.empty() && times.Summary().best<0,"a new session starts without laps");
}
// Sectors of your laps: timed between the frames around each split; against iRacing's delta (its change over the
// sector), your best sectors and your class's as they stood before the lap.
void LapTimesSectorTests() {
    auto s=Race(); s.type="Practice"; s.sectors={{1,0},{2,.4},{3,.7}};
    auto f=RacingFrame(); LapTimes times; f.flags=0; f.lastLap=-1; f.pit=false; f.inStall=false; f.lapPct=.9;
    struct References final : ClassBests {
        mutable int laps=0, splits=0;
        double Lap() const override { ++laps; return 99; }
        double Sector(int index) const override { ++splits; return std::array{39.5,29.,31.}.at(index); }
    } classBests;
    // A lap of three sectors of the given seconds; iRacing's best-lap delta changes by the given seconds in each.
    // iRacing reports the previous lap's time a few frames into this one.
    auto lap=[&](std::array<double,3> seconds,std::array<double,3> deltas,double previous) {
        const double starts[]={0,.4,.7,1}; double delta=0; int frame=0;
        for(int k=0;k<3;++k) for(double t=.05;t<=seconds[k]+1e-9;t+=.05) {
            f.time+=.05; f.lapPct=starts[k]+(starts[k+1]-starts[k])*t/seconds[k]; f.deltas[0]=delta+deltas[k]*t/seconds[k];
            if(f.lapPct>=1-1e-9) { f.lapPct=0; ++f.lapCompleted; f.deltas[0]=0; }
            if(++frame==3 && previous>0) f.lastLap=previous;
            times.Update(s,f,&classBests);
            if(t+.05>seconds[k]+1e-9) delta+=deltas[k];
        }
    };
    times.Update(s,f,&classBests);
    while(true) { f.time+=.05; f.lapPct+=.01; const bool line=f.lapPct>=1; if(line) { f.lapPct=0; ++f.lapCompleted; } times.Update(s,f,&classBests); if(line) break; }
    lap({40,30,30},{-.12,-.09,-.09},0);
    lap({39,30,30.5},{.05,0,.1},100.0);
    for(int i=0;i<70;++i) { f.time+=.05; f.lapPct+=.0005; if(i==2) f.lastLap=99.5; times.Update(s,f,&classBests); }
    const auto sum=times.Summary();
    Require(classBests.laps==3 && classBests.splits==7,"class references only at the line and the two intermediate splits, including the joined lap's line");
    Require(sum.laps.size()>=2,"the laps with sectors are listed");
    const auto& a=sum.laps[sum.laps.size()-2]; const auto& b=sum.laps.back();
    Require(a.sectors.size()==3 && std::abs(a.sectors[0]-40)<.06 && std::abs(a.sectors[1]-30)<.06 && std::abs(a.sectors[2]-30)<.06,"each sector timed from split to split");
    Require(std::abs(a.sectors[0]+a.sectors[1]+a.sectors[2]-100)<1e-6,"the last sector takes the rest of iRacing's lap time");
    Require(std::abs(a.sectorGaps[ReferenceBestLap][0]+.12)<.01 && std::abs(a.sectorGaps[ReferenceBestLap][1]+.09)<.01 && std::abs(a.sectorGaps[ReferenceBestLap][2]+.09)<.01,"a sector against iRacing's reference: the delta's change over it");
    Require(std::abs(a.gap[ReferenceBestLap]+.3)<.01,"the lap against iRacing's reference: the delta at the line");
    Require(!std::isfinite(a.gap[ReferenceOwnBest]) && !std::isfinite(a.sectorGaps[ReferenceOwnBest][0]),"the first timed lap has no best of yours to compare with");
    Require(std::abs(a.gap[ReferenceClassBest]-1)<1e-6 && std::abs(a.sectorGaps[ReferenceClassBest][1]-1)<.06 && std::abs(a.sectorGaps[ReferenceClassBest][2]+1)<.06,"against your class's best as it stood");
    Require(std::abs(b.gap[ReferenceOwnBest]+.5)<1e-6 && std::abs(b.sectorGaps[ReferenceOwnBest][0]+1)<.06 && std::abs(b.sectorGaps[ReferenceOwnBest][2]-.5)<.06,"against your best lap and sectors before it");
    Require(std::abs(sum.bestSectors[0]-39)<.06 && std::abs(sum.bestSectors[2]-30)<.06,"your best of each sector");
    Require(!std::isfinite(a.sectorGaps[ReferenceOptimalLap][0]),"a reference iRacing marks invalid stays unknown");
}
void LapTimesStartAndRewindTests() {
    auto s=Race(); s.sectors={{1,0},{2,.5}};
    auto f=RacingFrame(); f.lapCompleted=0; f.lapPct=0; f.lastLap=-1;
    LapTimes times;
    f.onTrack=false; f.state=2; times.Update(s,f);
    f.onTrack=true; f.state=3; ++f.time; times.Update(s,f);
    f.state=4; ++f.time; times.Update(s,f);
    auto drive=[&](double duration,bool finalize=true) {
        const double start=f.time;
        for(int i=1;i<=20;++i) {
            f.time=start+duration*i/20; f.lapPct=i%20/20.;
            if(i==20) ++f.lapCompleted;
            times.Update(s,f);
        }
        if(finalize) { f.lastLap=duration; f.time+=.01; times.Update(s,f); }
    };
    auto rewind=[&](int lap) {
        f.lapCompleted=lap; f.time-=20; f.lapPct=.8; times.Update(s,f);
    };
    drive(110);
    const auto& sum=times.Summary();
    Require(sum.stintLaps==1 && sum.best==110 && !sum.laps.back().interrupted,"waiting before the grid does not interrupt the first race lap");
    drive(100); drive(90); rewind(2);
    Require(sum.laps.size()==2 && sum.stintLaps==2 && sum.best==100 && sum.stintAverage==105,"rewinding a counted record restores the stint and best");
    Near(sum.bestSectors[0],50.01,"rewinding restores personal sector records");
    drive(80);
    Require(sum.laps.back().interrupted && sum.stintLaps==2,"an actual reset still interrupts the lap");
    for(int i=0;i<12;++i) drive(110+i);
    drive(75,false); rewind(15);
    Require(sum.stintLaps==14 && sum.best==100 && sum.laps.back().lap==15,"rewind discards pending lap and keeps the stint beyond ten display rows");
    f.pit=true; ++f.time; times.Update(s,f); drive(140);
    f.pit=false; ++f.time; times.Update(s,f); drive(135); drive(95);
    Require(sum.stintLaps==1 && sum.best==95,"a later stint counts afresh");
    rewind(15);
    Require(sum.stintLaps==14 && sum.best==100,"rewind across a pit stop restores the earlier stint");
    rewind(1);
    Require(sum.stintLaps==1 && sum.stintAverage==110 && sum.best==110,"a deep rewind retains only earlier records");
}
// Interruptions lose no lap: an active reset running the clock back, a tow, a replay. The lap is listed with iRacing's
// time, or without one, marked and not counted; the laps before it stay. Laps rewound leave the list.
void LapTimesInterruptionTests() {
    auto s=Race(); s.type="Practice"; auto f=RacingFrame(); LapTimes times; f.flags=0; f.lastLap=-1; f.pit=false; f.inStall=false;
    auto drive=[&](double seconds) { for(double t=0;t<seconds;t+=.05) { f.time+=.05; times.Update(s,f); } };
    auto line=[&](double exact) { ++f.lapCompleted; times.Update(s,f); for(int i=0;i<4;++i) { f.time+=.05; if(i==2 && exact>0) f.lastLap=exact; times.Update(s,f); } };
    times.Update(s,f); drive(50); line(0);   // Joined mid-lap.
    drive(100); line(100.1); drive(99); line(99.2); drive(10);
    auto sum=times.Summary(); Require(sum.laps.size()==2 && std::abs(sum.best-99.2)<1e-9,"two laps before the interruptions");
    // Active reset: the session clock runs back 20 s.
    drive(40); f.time-=20; drive(60); line(101.5); drive(10);
    sum=times.Summary();
    Require(sum.laps.size()==3 && sum.laps[0].lap==sum.laps[1].lap-1,"time running back keeps the laps listed");
    Require(sum.laps.back().interrupted && !sum.laps.back().counted && std::abs(sum.laps.back().time-101.5)<1e-9,"a reset lap shows iRacing's time, marked and not counted");
    drive(90); line(99.0);
    sum=times.Summary(); Require(sum.laps.size()==4 && sum.laps.back().counted && !sum.laps.back().interrupted && std::abs(sum.best-99.0)<1e-9,"the lap after a reset counts again");
    // A tow: off the track, iRacing reports no time for the lap.
    drive(30); f.onTrack=false; drive(5); f.onTrack=true; drive(60); line(0); drive(5);
    sum=times.Summary(); Require(sum.laps.size()==5 && sum.laps.back().interrupted && sum.laps.back().time<0,"a lap without any time stays listed, without one");
    // A replay watched mid-lap.
    drive(30); f.replay=true; drive(10); f.replay=false; drive(60); line(100.4); drive(5);
    sum=times.Summary(); Require(sum.laps.size()==6 && sum.laps.back().interrupted && std::abs(sum.laps.back().time-100.4)<1e-9,"a replay mid-lap loses no lap");
    // An active reset back across the line: the lap rewound leaves the list and comes again.
    const int last=sum.laps.back().lap;
    drive(5); --f.lapCompleted; f.time-=10; drive(20); line(100.9); drive(5);
    sum=times.Summary(); Require(sum.laps.size()==6 && sum.laps.back().lap==last && std::abs(sum.laps.back().time-100.9)<1e-9,"a lap rewound is listed once, with its new time");
    Require(std::abs(sum.best-99.0)<1e-9,"interrupted laps never set the best lap");
}
// Top speeds from the track position: a whole lap's, none for a lap with a jump, the session's and your own car's.
void TopSpeedTests() {
    auto s=Race(); s.trackMeters=4000; auto f=RacingFrame(); TopSpeeds speeds;
    double progress=10.9; f.cars[1].speed=70;
    // 50 m/s, 80 m/s for a stretch in the middle of each lap, 60 frames a second.
    auto drive=[&](double until) {
        while(progress<until) {
            const double at=progress-std::floor(progress), speed=at>.4 && at<.6?80:50;
            progress+=speed/60/s.trackMeters; f.time+=1.0/60; Progress(f.cars[0],progress); speeds.Update(s,f);
        }
    };
    drive(11.5); Require(f.cars[0].lapTopSpeed<0,"no top speed before a whole lap");
    drive(12.01);
    Require(std::abs(f.cars[0].lapTopSpeed-80)<1,"top speed of a whole lap within 1 m/s");
    Require(f.cars[0].sessionTopSpeed>=f.cars[0].lapTopSpeed,"session top speed at least the lap's");
    Require(std::abs(f.cars[1].sessionTopSpeed-70)<.001,"your own car's top speed from iRacing's speed");
    // A tow halfway: no reading of the jump, and that lap not whole.
    drive(12.3); progress+=.4; drive(13.01);
    Require(f.cars[0].lapTopSpeed<0 && f.cars[0].sessionTopSpeed<TopSpeeds::MaxSpeed && std::abs(f.cars[0].sessionTopSpeed-80)<1,"a jump is no speed and spoils its lap");
    drive(14.01); Require(std::abs(f.cars[0].lapTopSpeed-80)<1,"the next whole lap counts again");
    // A new session starts again.
    f.session=2; speeds.Update(s,f); Require(f.cars[0].sessionTopSpeed<0 && f.cars[0].lapTopSpeed<0,"a new session starts without top speeds");
}
void SdkScaleTests() {
    auto s=Race(); s.drivers[1].estimatedLapTime=120; auto f=RacingFrame(); f.state=5; f.cars[1].estTime=60;
    RacePredictor predictor; const auto p=predictor.Predict(s,f);
    Near(p.finish.ownFinishIn,50,"SDK estimate divided by its class reference lap");
}
void PredictionTests() { SdkScaleTests(); TopSpeedTests(); LapTimesTests(); LapTimesInterruptionTests(); LapTimesSectorTests(); LapTimesStartAndRewindTests(); PitWindowTests(); TimedTests(); LeaderChangeTests(); CrossingInvariantTests(); LimitAndStateTests(); HistoryTests(); MulticlassEnduranceTests(); FuelForecastTests(); OpponentFuelTests(); }
