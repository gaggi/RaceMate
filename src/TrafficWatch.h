#pragma once
#include "PassingTimes.h"

namespace rm {
// Relative, Race Alerts and Traffic share the same observations, independent of display rate.
class TrafficWatch {
public:
    static constexpr int SampleHz=5;
    void Update(const Session&,const Frame&,const PassingTimes&);
    bool Closing(int i) const { return i>=0 && i<MaxCars && samples_[i].closing; }
    int slowMetres=-1, remaining=0;
    std::string group;
    struct Delta {
        std::string number;
        double change=0, showUntil=-1; // Positive is a loss on either side.
    };
    Delta ahead, behind;
    bool passed=false;
private:
    struct Sample {
        double pct=-1,slowSince=-1,seen=-1,speed=-1;
        bool closing=false, inGroup=false;
        int classId=-1;
    };
    // One comparison per neighbour and traffic car. The two neighbours can finish
    // at different times, and two prototypes can be between the same pair.
    struct Encounter {
        int traffic, classId, direction;
        std::string name, number;
        double initial, started;
        bool firstPassed=false;
    };
    struct Neighbour {
        int index=-1;
        std::string name, number;
        std::vector<Encounter> encounters;
    };
    Neighbour front_, rear_;
    void Compare(Neighbour&,Delta&,bool aheadOfMe,int rival,const Session&,const Frame&,
                 const PassingTimes&,const std::array<const Driver*,MaxCars>&);
    std::array<Sample,MaxCars> samples_{};
    unsigned generation_=0;
    int player_=-1,groupId_=-1;
    double time_=-1;
};
}
