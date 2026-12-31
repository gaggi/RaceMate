// Optional, bounded Relative diagnostics. No file I/O while driving.
struct GapTrace {
    struct Pair {
        int car; double raw,accepted,gap,pace;
        Row::GapSource source; bool limited;
    };
    struct Sample {
        int session,tick,reference;
        unsigned generation;
        ULONGLONG age;
        double time,raw,accepted;
        std::vector<Pair> neighbours;
    };
    struct Clip { bool bookmark; std::deque<Sample> samples; };
    std::deque<Sample> recent;
    std::deque<Clip> clips;
    double lastJump=-10;
    void Clear() { recent.clear(); lastJump=-10; }
    void Capture(bool manual) {
        if(recent.empty()) return;
        if(clips.size()>=16) {
            auto old=std::find_if(clips.begin(),clips.end(),[](const Clip& c){ return !c.bookmark; });
            if(old==clips.end() && !manual) return;
            clips.erase(old==clips.end()?clips.begin():old);
        }
        clips.push_back({manual,recent});
    }
    void Record(Sample sample) {
        bool jump=false;
        if(!recent.empty()) {
            const auto& prev=recent.back();
            if(sample.generation!=prev.generation || sample.reference!=prev.reference || sample.session!=prev.session ||
               sample.time<prev.time || sample.time-prev.time>.5) Clear();
            else if(sample.time-prev.time<=.2 && sample.time-lastJump>=5) {
                for(const auto& a:sample.neighbours) for(const auto& b:prev.neighbours)
                    if(a.car==b.car && std::isfinite(a.gap) && std::isfinite(b.gap) &&
                       std::abs(a.gap-b.gap)>=.5 && std::min(std::abs(a.gap),std::abs(b.gap))<=10) jump=true;
            }
        }
        recent.push_back(std::move(sample));
        while(recent.size()>51 || recent.back().time-recent.front().time>5) recent.pop_front();
        if(jump) { lastJump=recent.back().time; Capture(false); }
    }
    void Update(const Session& s,const Frame& f,const PassingTimes& times,ULONGLONG age) {
        const int ref=ReferenceCar(f);
        if(ref<0 || ref>=MaxCars || f.replay || !f.connected || age>=750) { Clear(); return; }
        if(!recent.empty() && recent.back().generation==times.Generation() && recent.back().reference==ref &&
           f.time>=recent.back().time && f.time-recent.back().time<.099) return;
        Sample sample{f.session,f.tick,ref,times.Generation(),age,f.time,f.cars[ref].pct,times.AcceptedPosition(ref)};
        for(const auto& r:Relative(s,f,9,false,false,&times)) if(!r.player)
            sample.neighbours.push_back({r.driver.index,r.car.pct,times.AcceptedPosition(r.driver.index),r.gap,
                r.gapPace,r.gapSource,r.gapPaceLimited});
        Record(std::move(sample));
    }
    void Flush(const std::filesystem::path& config) {
        Clear();
        if(clips.empty() || config.empty()) return;
        std::ofstream out(config.parent_path()/L"gap-trace.csv",std::ios::trunc);
        if(!out) return;
        out.precision(12);
        out<<"clip,trigger,session,generation,time,tick,tick_age_ms,reference,ref_raw,ref_accepted,car,raw,accepted,gap_s,source,pace,limited\n";
        const char* sources[]={"none","own","class","stored","measured","capped","estimate"};
        int id=0;
        for(const auto& clip:clips) {
            ++id;
            for(const auto& s:clip.samples) for(const auto& p:s.neighbours)
                out<<id<<','<<(clip.bookmark?"bookmark":"jump")<<','<<s.session<<','<<s.generation<<','<<s.time<<','<<s.tick<<','
                   <<s.age<<','<<s.reference<<','<<s.raw<<','<<s.accepted<<','<<p.car<<','<<p.raw<<','<<p.accepted<<','
                   <<p.gap<<','<<sources[static_cast<int>(p.source)]<<','<<p.pace<<','<<p.limited<<'\n';
        }
        out.close();
        if(out) clips.clear();
    }
} gapTrace;
