// Footer values are also used as repaint keys: unchanged displayed values do not repaint.
std::wstring FooterDuration(double seconds,bool clock=false) {
    if(!std::isfinite(seconds) || seconds<0 || seconds>=604800) return L"—";
    const int value=static_cast<int>(seconds); wchar_t text[40];
    if(clock) swprintf_s(text,L"%02d:%02d",value/3600%24,value/60%60);
    else if(value>=3600) swprintf_s(text,L"%d:%02d:%02d",value/3600,value/60%60,value%60);
    else swprintf_s(text,L"%d:%02d",value/60,value%60);
    return text;
}
std::wstring FooterTemperature(double value) {
    if(!std::isfinite(value)) return L"—";
    wchar_t text[40]; swprintf_s(text,L"%.0f°C",value); return text;
}
// Strength of field with iRacing's exponential formula; cars receives the class entrants. -1 without ratings.
// The plain average iRating of a class's rated drivers; -1 without any.
int ClassAverageRating(int classId) {
    long long sum=0; int rated=0;
    for(const auto& d:app.session.drivers) if(d.classId==classId && !d.paceCar && !d.spectator && !d.ai && d.rating>0) { sum+=d.rating; ++rated; }
    return rated?static_cast<int>(std::lround(static_cast<double>(sum)/rated)):-1;
}
int ClassSof(int classId,int& cars) {
    double sum=0; int rated=0; const double scale=1600/std::log(2.0); cars=0;
    for(const auto& d:app.session.drivers) if(d.classId==classId && !d.paceCar && !d.spectator) {
        ++cars; if(d.rating>0 && !d.ai) { sum+=std::exp(-d.rating/scale); ++rated; }
    }
    return rated && sum>0?static_cast<int>(std::lround(scale*std::log(rated/sum))):-1;
}
// A metric as alternating label and value parts ("Track " "24°C"); overlays draw labels muted and values bright.
struct MetricText {
    std::array<std::wstring,4> parts;
    COLORREF pill=CLR_INVALID; // Drawn as a pill of this color with the value only.
    MetricText(std::wstring value={}) { parts[1]=std::move(value); }
    MetricText(std::wstring label,std::wstring value,std::wstring label2={},std::wstring value2={}) : parts{std::move(label),std::move(value),std::move(label2),std::move(value2)} {}
    std::wstring Text() const { return parts[0]+parts[1]+parts[2]+parts[3]; }
};
// Overall-leader values do not follow the watched car and need no fuel samples. ownClass: the leader of your class.
std::wstring LeaderDistanceValue(bool ownClass=false) {
    const auto& finish=Plan().prediction.finish; const double distance=ownClass?finish.classLeaderTotalDistance:finish.leaderTotalDistance;
    return finish.valid && std::isfinite(distance) && distance>=0?EstimateMark()+Format(distance,2):L"—";
}
// The lap your car finishes on, the one the fuel plan counts; -1 without a forecast.
int OwnFinishLaps() { const auto& finish=Plan().prediction.finish; return finish.valid?finish.ownLaps:-1; }
// How many laps fewer than the leader you finish, as when lapped; 0 on the leader's lap, -1 without the leader's.
int OwnLapsFewer(bool ownClass=false) {
    const auto& finish=Plan().prediction.finish; const int leader=ownClass?finish.classLeaderLaps:finish.leaderLaps;
    if(!finish.valid || finish.ownLaps<0 || leader<0) return -1;
    return std::max(0,leader-finish.ownLaps);
}
std::wstring WhiteFlagTimeValue() {
    const auto& p=Plan().prediction; const double seconds=p.finish.finalLapTimeLeft;
    if(!p.finish.valid || !std::isfinite(seconds) || seconds<0 || seconds>=604800) return L"—";
    const int rounded=static_cast<int>(std::lround(seconds));
    return EstimateMark()+(rounded<60?std::to_wstring(rounded)+L" s":FooterDuration(rounded));
}
MetricText Metric(int metric,const Overlay* o=nullptr) {
    if(metric==OverlayNameMetric) return o?Name(*o):std::wstring(L"—");
    if(metric==NoMetric) return {};
    if(metric==LocalTimeMetric) { SYSTEMTIME time{}; GetLocalTime(&time); wchar_t text[20]; swprintf_s(text,L"%02d:%02d",time.wHour,time.wMinute); return std::wstring(text); }
    const auto& f=app.frame; const auto& s=app.session;
    if(!f.connected) return std::wstring(L"—");
    const int reference=ReferenceCar(f);
    const auto driver=std::find_if(s.drivers.begin(),s.drivers.end(),[&](const Driver& d){return d.index==reference;});
    const Car* car=reference>=0 && reference<MaxCars?&f.cars[reference]:nullptr;
    const int current=reference==f.player && f.lapCompleted>=0?f.lapCompleted+1:(car?car->lap:-1);
    switch(metric) {
    case TrackMetric: return s.track.empty()?L"—":Wide(s.track);
    case PitExitMetric: {
        const auto& r=PitExit();
        if(!r.valid) return {L"Pit exit ",L"—"};
        return {L"Pit exit ",EstimateMark()+L"P"+std::to_wstring(r.classPosition),L" · ",Format(r.loss,0)+L" s"+(app.pitExitPartial?L"?":L"")};
    }
    case TrackLayoutMetric:
        if(app.preview && o && o->kind==TrackMapKind) return std::wstring(TrackMapPreviewName);
        return s.track.empty()?L"—":Wide(s.track+(s.trackConfig.empty()?"":" · "+s.trackConfig));
    case IncidentsMetric: {
        const int incidents=reference==f.player && f.incidentsKnown?f.incidents:(driver!=s.drivers.end()?driver->incidentCount:-1);
        // Race limits: the first warning (drive-through) and the disqualification.
        if(incidents<0) return std::wstring(L"—");
        std::wstring text=std::to_wstring(incidents);
        if(s.type=="Race" && s.incidentWarning>0) text+=L"/"+std::to_wstring(s.incidentWarning);
        if(s.type=="Race" && s.incidentLimit>0) text+=L"/"+std::to_wstring(s.incidentLimit);
        return text+L"x";
    }
    case TrackTempMetric: return {L"Track ",FooterTemperature(f.trackTemperature)};
    case AirTempMetric: return {L"Air ",FooterTemperature(f.airTemperature)};
    case TemperaturesMetric: return {L"Air ",FooterTemperature(f.airTemperature),L" · Track ",FooterTemperature(f.trackTemperature)};
    case TimeRemainingMetric: return {L"Left ",FooterDuration(f.timeLeftKnown?f.timeLeft:-1)};
    case TimeElapsedMetric: return {L"Elapsed ",FooterDuration(f.time)};
    case LeaderDistanceMetric: return {L"Leader ",LeaderDistanceValue(),L" laps"};
    case WhiteFlagTimeMetric: return {L"Final lap ",WhiteFlagTimeValue()};
    case CurrentLapMetric: return {L"Lap ",current>0?std::to_wstring(current):L"—"};
    case LapLeaderDistanceMetric: {
        // The overall leader's current lap beside its projected distance; your own laps are Current / Expected Final Lap.
        const int leader=Plan().prediction.leader; int lap=-1;
        if(leader>=0 && leader<MaxCars) { const auto& c=f.cars[leader]; lap=c.completed>=0?c.completed+1:c.lap; }
        return {L"Leader lap ",lap>0?std::to_wstring(lap):L"—",L" / ",LeaderDistanceValue()};
    }
    case FinalLapMetric: case LapsRemainingMetric: {
        double distance=Plan().lapsToFinish;
        double progress=f.lapCompleted>=0?f.lapCompleted+f.lapPct:-1;
        if(reference!=f.player) {
            Frame watched=f; watched.player=reference; watched.lapCompleted=car?(car->completed>=0?car->completed:(car->lap>0?car->lap-1:-1)):-1; watched.lapPct=car?car->pct:0; watched.lastLap=car?car->last:-1; watched.bestLap=car?car->best:-1;
            const auto forecast=app.predictor.Predict(s,watched);
            distance=forecast.finish.valid?forecast.finish.ownDistance:-1;
            progress=car && watched.lapCompleted>=0 && car->pct>=0?watched.lapCompleted+car->pct:-1;
        }
        if(metric==LapsRemainingMetric) return distance>=0?MetricText(L"",EstimateMark()+Format(distance),L" laps"):MetricText(L"—");
        const int finish=s.totalLaps>0 && s.type!="Race"?s.totalLaps:(distance>=0 && progress>=0?static_cast<int>(std::ceil(progress+distance-1e-6)):-1);
        return {L"Lap ",(current>0?std::to_wstring(current):L"—")+L" / "+(finish>=0?EstimateMark()+std::to_wstring(std::max(current,finish)):L"—")};
    }
    case SimTimeMetric: return {L"Sim ",FooterDuration(f.timeOfDay,true)};
    case SessionTypeMetric: return s.type.empty()?L"—":Wide(s.type);
    case WetnessMetric: return std::wstring(f.trackWetness>=0 && f.trackWetness<8?WetnessNames[f.trackWetness]:L"—");
    case WindMetric: return {L"Wind ",f.windSpeed>=0?Format(f.windSpeed*3.6,0)+L" km/h":L"—"};
    case SofMetric: {
        int cars=0; const int sof=driver==s.drivers.end()?-1:ClassSof(driver->classId,cars);
        return {L"SOF ",sof>0?std::to_wstring(sof):L"—"};
    }
    case PositionMetric: {
        // Class position among the class entrants: the overall position in single-class sessions.
        int cars=0; if(driver!=s.drivers.end()) ClassSof(driver->classId,cars);
        return {L"P ",car && car->classPosition>0 && cars>0?std::to_wstring(car->classPosition)+L"/"+std::to_wstring(cars):L"—"};
    }
    case StopsNeededMetric: {
        const auto window=FuelWindow(); MetricText text;
        // With the fuel left at the finish once it is known.
        if(window.status==PitWindowStatus::NoStopNeeded) { text.parts[1]=std::isfinite(window.fuelAtEnd) && window.fuelAtEnd>=0?L"NO STOP \u00B7 "+SignedLitres(FuelAtFinish(window,BasisEstimate(Plan()).consumption)):L"NO STOP NEEDED"; text.pill=Ink::Green; }
        else if(window.status==PitWindowStatus::Open) { text.parts[1]=std::to_wstring(window.stops)+(window.stops==1?L" STOP NEEDED":L" STOPS NEEDED"); text.pill=Ink::Orange; }
        else if(window.status==PitWindowStatus::ExtraStopNeeded) { text.parts[1]=L"NO PIT WINDOW"; text.pill=Ink::Red; }
        return text;
    }
    case FuelAtFinishMetric: { const auto window=FuelWindow(); return {L"At finish ",SignedLitres(FuelAtFinish(window,BasisEstimate(Plan()).consumption))}; }
    case LastSectorMetric: {
        if(app.preview) return {L"S2 ",EstimateMark()+L"+0.14 s"};
        if(View(f)!=ViewMode::Replay) for(int i=app.sectors.Count()-1;i>=0;--i) {
            const double last=app.sectors.Latest(reference,i), best=app.sectors.ClassBest(reference,i);
            if(last<=0) continue;
            if(!app.sectors.Counted(reference,i) || best<=0) break;
            return {L"S"+std::to_wstring(i+1)+L" ",EstimateMark()+L"+"+Format(std::max(0.,last-best),2)+L" s"};
        }
        return {L"Sector ",L"—"};
    }
    case ExtraFuelMetric: {
        const auto spare=ExtraFuel();
        return {L"Tires ",spare.empty()?L"—":spare};
    }
    case HumidityMetric: return {L"Humidity ",std::isfinite(f.humidity) && f.humidity>=0?Format(f.humidity*100,0)+L" %":L"—"};
    case DeclaredWetMetric: { MetricText text; if(f.declaredWet) { text.parts[1]=L"DECLARED WET"; text.pill=RGB(140,198,255); } return text; }
    case BrakeBiasMetric: return {L"BB ",reference==f.player && (f.dialsKnown>>BrakeBiasDial&1) && std::isfinite(f.dials[BrakeBiasDial])?Format(f.dials[BrakeBiasDial],1):L"—"};
    }
    return std::wstring(L"—");
}
std::wstring FooterValue(int metric,const Overlay* o=nullptr) { return Metric(metric,o).Text(); }
