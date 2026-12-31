#include "TrafficWatch.h"
#include <algorithm>
#include <cmath>

namespace rm {
namespace {
double Wrap(double x) { return x-std::floor(x+.5); }
bool Usable(const Car& c) { return c.surface==3 && !c.pit && !c.towing && c.pct>=0 && c.pct<1; }
}
void TrafficWatch::Update(const Session& s,const Frame& f,const PassingTimes& times) {
    const int me=f.player;
    if(!f.connected || !f.onTrack || f.replay || f.pit || me<0 || me>=MaxCars || !Usable(f.cars[me]) ||
       !(s.trackMeters>0) || (s.type=="Race" && f.state!=4)) { *this={}; return; }
    if(times.Generation()!=generation_ || me!=player_ || f.time<time_ || f.time-time_>1) {
        *this={}; player_=me; generation_=times.Generation();
    }
    const double dt=f.time-time_;
    // A timestamp exactly on a 200 ms boundary may subtract to slightly less than 0.2.
    constexpr double tolerance=1e-6;
    if(time_>=0 && dt+tolerance<1./SampleHz) return;
    const auto& own=f.cars[me];
    const auto mine=std::find_if(s.drivers.begin(),s.drivers.end(),[&](const Driver& d){return d.index==me;});
    if(mine==s.drivers.end()) { *this={}; return; }
    const bool continuous=time_>=0 && dt<=.55;
    const auto prior=samples_[me].pct;
    const double ownSpeed=continuous && prior>=0?Wrap(own.pct-prior)*s.trackMeters/dt:0;
    time_=f.time;
    samples_[me].pct=own.pct;
    slowMetres=-1;
    std::array<const Driver*,MaxCars> drivers{};
    int front=-1,rear=-1;
    samples_[me].speed=ownSpeed;
    for(const auto& d:s.drivers) {
        const int i=d.index;
        if(i==me || i<0 || i>=MaxCars || d.spectator || d.paceCar) continue;
        drivers[i]=&d;
        const int position=f.cars[i].classPosition;
        if(d.classId==mine->classId && position>0 && own.classPosition>0) {
            if(position==own.classPosition-1) front=i;
            if(position==own.classPosition+1) rear=i;
        }
        auto& sample=samples_[i]; const auto& c=f.cars[i];
        if(!Usable(c)) { sample.closing=false; sample.slowSince=-1; sample.pct=-1; continue; }
        const double metres=Wrap(c.pct-own.pct)*s.trackMeters;
        const double speed=continuous && sample.pct>=0?Wrap(c.pct-sample.pct)*s.trackMeters/dt:-1000;
        sample.pct=c.pct; sample.speed=speed;
        sample.closing=metres<0 && speed<120 && speed>ownSpeed+1;
        // Two or more independent position samples. Compare to the normal speed at
        // this point, not the approaching car's speed in a different braking zone.
        double threshold=3;
        if(metres>5 && metres<=350 && ownSpeed>8 && ownSpeed<120 && speed>=-10 && speed<35) {
            int p=i;
            if(!times.HasProfile(p)) p=times.ClassProfile(d.classId);
            if(p<0) p=times.StoredProfile(d.classId);
            if(p>=0) {
                const double span=15/s.trackMeters;
                const double t=times.Along(p,c.pct-span-std::floor(c.pct-span),c.pct+span-std::floor(c.pct+span));
                if(t>0) threshold=std::clamp(.38*30/t,3.,30.);
            }
            if(speed<threshold && ownSpeed>speed+5) {
                if(sample.slowSince<0) sample.slowSince=f.time;
                if(f.time-sample.slowSince+tolerance>=.4 && (slowMetres<0 || metres<slowMetres))
                    slowMetres=static_cast<int>(std::lround(metres));
                continue;
            }
        }
        sample.slowSince=-1;
    }
    if(f.flags&SessionFlag::Neutralized || !continuous) {
        for(auto& a:samples_) a.inGroup=false;
        remaining=0; groupId_=-1; passed=false;
        front_={}; rear_={}; ahead={}; behind={};
        return;
    }
    // Relative's group count is independent of the two traffic comparisons.
    for(const auto& car:CarsBehind(s,f,5,true,&times)) {
        const int i=car.index;
        if(!drivers[i] || !samples_[i].closing || !Usable(f.cars[i])) continue;
        const auto& d=*drivers[i];
        if(groupId_<0) {
            groupId_=d.classId; group=d.className.empty()?"FAST":d.className; passed=false;
        }
        if(d.classId==groupId_) {
            auto& a=samples_[i];
            a.inGroup=true; a.seen=f.time; a.classId=d.classId;
        }
    }
    remaining=0;
    for(int i=0;i<MaxCars;++i) {
        auto& a=samples_[i];
        if(!a.inGroup) continue;
        const auto& c=f.cars[i];
        const double beyond=Wrap(c.pct-own.pct)*s.trackMeters;
        if(f.time-a.seen>1.5 || c.pit || c.towing || (drivers[i] && drivers[i]->classId!=a.classId)) {
            a.inGroup=false;
        } else if(drivers[i] && Usable(c) && beyond>5 && beyond<100) {
            passed=true; a.inGroup=false;
        } else ++remaining;
    }
    if(!remaining) groupId_=-1;
    drivers[me]=&*mine;
    Compare(front_,ahead,true,front,s,f,times,drivers);
    Compare(rear_,behind,false,rear,s,f,times,drivers);
}

void TrafficWatch::Compare(Neighbour& neighbour,Delta& result,bool aheadOfMe,int rival,
                           const Session& s,const Frame& f,const PassingTimes& times,
                           const std::array<const Driver*,MaxCars>& drivers) {
    const int me=f.player;
    const auto& own=f.cars[me];
    if(rival<0 || own.completed<0 || !Usable(f.cars[rival]) || f.cars[rival].completed<0) {
        neighbour={}; result={}; return;
    }
    const auto& other=*drivers[rival];
    if(neighbour.index!=rival || neighbour.name!=other.name || neighbour.number!=other.number) {
        neighbour={rival,other.name,other.number,{}};
        result={};
    }
    const int leader=aheadOfMe?rival:me, follower=aheadOfMe?me:rival;
    const auto& a=f.cars[leader]; const auto& b=f.cars[follower];
    const double separation=a.completed-b.completed+a.pct-b.pct;
    const double gap=times.Gap(leader,follower);
    auto& pending=neighbour.encounters;
    // Scoring can lag a position swap. Do not compare different rivals, reversed
    // running order, different race laps or gaps inferred from class pace.
    if(separation<=0 || separation>.25 || !std::isfinite(gap) || gap>15) {
        pending.clear(); return;
    }
    for(auto it=pending.begin();it!=pending.end();) {
        const int i=it->traffic;
        const auto& c=f.cars[i];
        const auto* d=drivers[i];
        if(!d || !Usable(c) || d->classId!=it->classId || d->number!=it->number || d->name!=it->name ||
           f.time-it->started>45 || samples_[i].speed<0 || samples_[i].speed>120) {
            it=pending.erase(it); continue;
        }
        // Positive means the traffic car has cleared the respective rival.
        // Incoming: behind -> me -> ahead. Outgoing: ahead -> me -> behind.
        const bool incoming=it->direction>0;
        const double first=it->direction*Wrap(c.pct-(incoming?b:a).pct)*s.trackMeters;
        const double last=it->direction*Wrap(c.pct-(incoming?a:b).pct)*s.trackMeters;
        if(first>5) it->firstPassed=true;
        if((it->firstPassed && first<-5) || first<-350 || last>100) {
            it=pending.erase(it); continue;
        }
        if(!it->firstPassed || last<=5) { ++it; continue; }
        const double change=(gap-it->initial)*(aheadOfMe?1:-1);
        if(std::abs(change)>=.05) result={other.number,change,f.time+4};
        it=pending.erase(it);
    }
    // Start BEFORE the first of the two cars meets the traffic car. If we
    // started watching midway through a pass, no before/after claim is made.
    const auto& mine=*drivers[me];
    for(const auto& d:s.drivers) {
        const int i=d.index;
        if(i<0 || i>=MaxCars || i==me || i==rival || !drivers[i] || !Usable(f.cars[i])) continue;
        const auto& c=f.cars[i];
        const double speed=samples_[i].speed;
        if(speed<0 || speed>120) continue;
        const double laps=c.completed>=0?c.completed-own.completed+c.pct-own.pct:0;
        const bool otherClass=d.classId!=mine.classId && mine.estimatedLapTime>0 && d.estimatedLapTime>0;
        const bool faster=laps>.5 || (otherClass && d.estimatedLapTime<=mine.estimatedLapTime*.98);
        const bool slower=laps<-.5 || (otherClass && d.estimatedLapTime>mine.estimatedLapTime*1.02);
        const double fromRear=Wrap(b.pct-c.pct)*s.trackMeters;
        const double fromFront=Wrap(c.pct-a.pct)*s.trackMeters;
        int direction=0;
        if(faster && fromRear>0 && fromRear<=std::min(250.,speed*3) && speed>samples_[follower].speed+1)
            direction=1;
        else if(slower && fromFront>0 && fromFront<=std::min(250.,samples_[leader].speed*3) && samples_[leader].speed>speed+1)
            direction=-1;
        if(!direction || std::any_of(pending.begin(),pending.end(),[&](const Encounter& e){return e.traffic==i;})) continue;
        pending.push_back({i,d.classId,direction,d.name,d.number,gap,f.time});
    }
}
}
