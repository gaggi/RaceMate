// UI-thread state. Workers own their inputs and publish through cancellable mailboxes.
struct TrackMapState {
    BackgroundTask<trackmap::Loaded> task;
    BackgroundTask<trackmap::StartFit> calibration;
    trackmap::Geometry geometry;
    std::string identity;
    std::wstring message=L"Waiting for iRacing";
    int id=-1;
    unsigned revision=0;
    bool ready=false, cached=false, preview=false;
} trackMap;
std::filesystem::path TrackMapCache() {
    return std::filesystem::path(app.config).parent_path()/L"trackmaps"/L"v1";
}
void RetryTrackMap(bool retryLabels=false) {
    trackMap.task.Cancel(); trackMap.calibration.Cancel(); trackMap.identity.clear();
    if(retryLabels && trackMap.id>=0) { std::error_code error; std::filesystem::remove(TrackMapCache()/std::to_wstring(trackMap.id)/L"turns-attempt.txt",error); }
}
void RefreshPage();
// What your car measured about the official maps, beside the SVGs: north per track, the lap start per layout.
// North used to have north.ini of its own; its entries move over once.
std::wstring MeasuredFile() {
    const auto cache=TrackMapCache(), file=cache/L"measured.ini", old=cache/L"north.ini";
    static bool moved=false; std::error_code error;
    if(!moved && std::filesystem::exists(old,error)) {
        std::vector<wchar_t> section(32768);
        const DWORD size=GetPrivateProfileSectionW(L"North",section.data(),static_cast<DWORD>(section.size()),old.c_str());
        for(const wchar_t* entry=section.data();entry<section.data()+size && *entry;entry+=wcslen(entry)+1) {
            const std::wstring line(entry); const auto equals=line.find(L'=');
            if(equals!=std::wstring::npos) WritePrivateProfileStringW(L"North",line.substr(0,equals).c_str(),line.substr(equals+1).c_str(),file.c_str());
        }
        std::filesystem::remove(old,error);
    }
    moved=true;
    return file.wstring();
}
// Where north lies on the official map: TrackNorthOffset from the session info, until your car in its pit stall
// settles it. A settled turn is kept per track (all its layouts are drawn alike).
struct NorthState { std::string track; int settled=-1; } north;
void ForgetNorth() {
    if(!north.track.empty()) WritePrivateProfileStringW(L"North",Wide(north.track).c_str(),nullptr,MeasuredFile().c_str());
    north.settled=-1;
}
// Where iRacing starts the lap on the drawing: some maps draw the start line where the timing line is not (COTA).
// Your car's compass heading around a lap, against the drawing's direction of travel, settles it per layout; until
// then the drawn stripe counts. Headings are summed in 500 parts of the lap while you drive on track.
// The same lap also checks the driving direction read from the SVG's arrow: when the drawing fits clearly better the
// other way around, or the arrow gave none, the measured direction replaces it. Both are kept per layout.
struct StartState {
    int layout=-1; bool settled=false; double shift=0;
    int direction=0; bool directionSettled=false; // 1 or -1 along the drawn path, as Geometry::direction.
    std::vector<trackmap::Point> headings; int samples=0, evaluated=0;
} lapStart;
constexpr int StartParts=500;
// The SVG's direction before any measured one replaced it.
int drawnDirection=0;
void ForgetStart() {
    trackMap.calibration.Cancel();
    if(lapStart.layout>=0) for(const wchar_t* section:{L"Start",L"Direction"}) WritePrivateProfileStringW(section,std::to_wstring(lapStart.layout).c_str(),nullptr,MeasuredFile().c_str());
    lapStart.settled=lapStart.directionSettled=false; lapStart.shift=0; lapStart.direction=0;
    lapStart.headings.assign(StartParts,{}); lapStart.samples=lapStart.evaluated=0;
    if(trackMap.ready) {
        trackMap.geometry.direction=drawnDirection; trackMap.geometry.shift=0; ++trackMap.revision;
        trackMap.message=drawnDirection?L"SVG distance projection":L"Direction unresolved; car positions hidden";
    }
}
void ApplyStart(const trackmap::StartFit& fit);
void UpdateStart() {
    const int layout=trackMap.ready?trackMap.id:-1;
    if(layout!=lapStart.layout) {
        trackMap.calibration.Cancel();
        lapStart={}; lapStart.layout=layout; lapStart.headings.assign(StartParts,{});
        if(layout>=0) {
            const auto key=std::to_wstring(layout); const auto file=MeasuredFile();
            wchar_t text[32]{}; GetPrivateProfileStringW(L"Start",key.c_str(),L"",text,32,file.c_str());
            wchar_t* end=nullptr; const double shift=std::wcstod(text,&end);
            if(end!=text && std::isfinite(shift) && std::abs(shift)<.5) { lapStart.settled=true; lapStart.shift=shift; }
            const int direction=static_cast<int>(GetPrivateProfileIntW(L"Direction",key.c_str(),0,file.c_str()));
            if(direction==1 || direction==-1) { lapStart.direction=direction; lapStart.directionSettled=true; }
        }
    }
    if(layout<0) return;
    if(trackMap.geometry.shift!=lapStart.shift) { trackMap.geometry.shift=lapStart.shift; ++trackMap.revision; }
    if(lapStart.direction && trackMap.geometry.direction!=lapStart.direction) {
        trackMap.geometry.direction=lapStart.direction; ++trackMap.revision;
        trackMap.message=L"SVG distance projection";
    }
    if((lapStart.settled && lapStart.directionSettled) || trackMap.preview || trackMap.id!=app.session.trackId) return;
    std::optional<trackmap::StartFit> measured;
    if(trackMap.calibration.Poll(measured) && measured) {
        ApplyStart(*measured);
        return;
    }
    // Only your own car driving on track, live: its heading is where it goes.
    const auto& f=app.frame;
    if(!f.onTrack || f.replay || f.player<0 || f.player>=MaxCars || ReferenceCar(f)!=f.player || !std::isfinite(f.yawNorth)) return;
    const auto& c=f.cars[f.player];
    if(c.surface!=3 || c.pit || c.speed<10 || c.pct<0 || c.pct>=1) return;
    auto& part=lapStart.headings[std::min(StartParts-1,static_cast<int>(c.pct*StartParts))];
    part.x+=std::cos(f.yawNorth); part.y+=std::sin(f.yawNorth);
    // Evaluated once nearly a lap is covered, then after every further 500 samples until it settles.
    if(++lapStart.samples<lapStart.evaluated+StartParts || trackMap.calibration.Running()) return;
    lapStart.evaluated=lapStart.samples;
    const auto covered=std::count_if(lapStart.headings.begin(),lapStart.headings.end(),[](const trackmap::Point& p){return p.x!=0 || p.y!=0;});
    if(covered<StartParts*9/10) return;
    trackMap.calibration.Start([route=trackMap.geometry.CalibrationRoute(),headings=lapStart.headings,reverse=!lapStart.directionSettled](const std::atomic_bool& cancelled) {
        return cancelled.load()?trackmap::StartFit{}:trackmap::FitStart(route,headings,reverse);
    });
}
void ApplyStart(const trackmap::StartFit& fit) {
    const auto key=std::to_wstring(lapStart.layout); const auto file=MeasuredFile();
    bool changed=false;
    if(fit.directionFound && !lapStart.directionSettled) {
        lapStart.directionSettled=true;
        // A start measured the other way around belongs to the wrong direction.
        if(fit.direction!=trackMap.geometry.direction && lapStart.settled) { lapStart.settled=false; lapStart.shift=0; WritePrivateProfileStringW(L"Start",key.c_str(),nullptr,file.c_str()); }
        lapStart.direction=fit.direction; trackMap.geometry.direction=fit.direction; trackMap.geometry.shift=lapStart.shift;
        WritePrivateProfileStringW(L"Direction",key.c_str(),std::to_wstring(fit.direction).c_str(),file.c_str());
        trackMap.message=L"SVG distance projection"; changed=true;
    }
    if(fit.found && !lapStart.settled && fit.direction==trackMap.geometry.direction) {
        lapStart.settled=true; lapStart.shift=fit.shift;
        wchar_t text[32]; swprintf(text,32,L"%.4f",fit.shift);
        WritePrivateProfileStringW(L"Start",key.c_str(),text,file.c_str());
        trackMap.geometry.shift=fit.shift; changed=true;
    }
    if(changed) { ++trackMap.revision; RefreshPage(); }
}
int MapNorthTurn() { return north.settled>=0?north.settled:NorthTurnFromOffset(app.session.trackNorthOffset); }
// Your car in its pit stall stands along the pit lane: its YawNorth against the drawn pit lane beside the stall
// (the track there, without a pit drawing) settles north. Once settled, nothing more is measured on this track.
void UpdateNorth() {
    const std::string track=app.preview?std::string():trackmap::TrackFolder(app.session.trackId);
    if(track!=north.track) {
        north={}; north.track=track;
        if(!track.empty()) { std::error_code error; std::filesystem::create_directories(TrackMapCache(),error); north.settled=static_cast<int>(GetPrivateProfileIntW(L"North",Wide(track).c_str(),-1,MeasuredFile().c_str())); }
    }
    if(track.empty() || north.settled>=0 || !trackMap.ready || trackMap.preview || trackMap.id!=app.session.trackId) return;
    const auto& f=app.frame;
    if(!f.onTrack || f.replay || f.player<0 || f.player>=MaxCars || ReferenceCar(f)!=f.player) return;
    const auto& c=f.cars[f.player];
    if(c.surface!=1 || c.pct<0 || c.speed>.5) return;
    const auto& g=trackMap.geometry; double heading=g.PitHeading(c.pct);
    if(!std::isfinite(heading)) heading=g.Heading(c.pct);
    const int measured=NorthTurnFromHeadings(f.yawNorth,heading); if(measured<0) return;
    // Within 2 degrees of the session info, that stays; otherwise the pit box.
    const int formula=NorthTurnFromOffset(app.session.trackNorthOffset), apart=formula<0?360:std::abs(measured-formula)%360;
    north.settled=std::min(apart,360-apart)<=2?formula:measured;
    WritePrivateProfileStringW(L"North",Wide(track).c_str(),std::to_wstring(north.settled).c_str(),MeasuredFile().c_str());
    ++trackMap.revision; RefreshPage();
}
// A wind arrow while you watch another car live takes its heading from the official map, when its north is known.
bool WindArrowNeedsMap() {
    return !app.preview && MapNorthTurn()>=0 && std::any_of(app.overlays.begin(),app.overlays.end(),[](const Overlay& o){
        const auto& d=o.weather.display; return o.kind==WeatherKind && LayoutRunning(o.layout) && (o.place.enabled || o.place.spout) && d[WindModule] && d[WindRose] && d[WindRelative]; });
}
// The reference car's compass heading from the official map: its direction of travel there, turned to north.
double MapHeading() {
    const int turn=MapNorthTurn(), car=ReferenceCar(app.frame);
    if(!trackMap.ready || trackMap.preview || turn<0 || car<0 || car>=MaxCars) return std::numeric_limits<double>::quiet_NaN();
    // Not in the world or in the pit stall: no direction of travel.
    const auto& c=app.frame.cars[car];
    if(c.pct<0 || c.surface<0 || c.surface==1) return std::numeric_limits<double>::quiet_NaN();
    constexpr double pi=3.141592653589793;
    return std::fmod(trackMap.geometry.Heading(c.pct)+turn*pi/180,2*pi);
}
void UpdateTrackMap() {
    // Only the official map needs the SVGs; circle and line work without them.
    const bool enabled=WindArrowNeedsMap() || std::any_of(app.overlays.begin(),app.overlays.end(),[](const Overlay& o){return o.kind==TrackMapKind && LayoutRunning(o.layout) && (o.place.enabled || o.place.spout) && o.map.layout==MapLayout;});
    if(!enabled || (!app.preview && !app.frame.connected)) {
        if(trackMap.task.Running() || trackMap.ready || !trackMap.identity.empty()) {
            trackMap.task.Cancel(); trackMap.calibration.Cancel(); trackMap.identity.clear(); trackMap.geometry={}; trackMap.ready=false; ++trackMap.revision;
        }
        trackMap.message=L"Waiting for iRacing"; return;
    }
    const int id=app.preview?353:app.session.trackId;
    const std::string name=app.preview?"limerock 2019 gp":app.session.trackName;
    const bool labels=std::any_of(app.overlays.begin(),app.overlays.end(),[](const Overlay& o){return o.kind==TrackMapKind && LayoutRunning(o.layout) && (o.place.enabled || o.place.spout) && o.map.layout==MapLayout && (o.map.cornerNumbers || o.map.cornerNames);});
    const std::string layout=std::to_string(id)+":"+trackmap::NormalizeName(name)+(app.preview?":preview":"");
    const std::string identity=layout+(labels?":labels":"");
    if(trackMap.identity!=identity) {
        trackMap.calibration.Cancel();
        const bool sameLayout=trackMap.ready && (trackMap.identity==layout || trackMap.identity==layout+":labels");
        trackMap.task.Cancel();
        if(!sameLayout) { trackMap.geometry={}; trackMap.ready=false; trackMap.cached=false; ++trackMap.revision; }
        trackMap.identity=identity; trackMap.id=id; trackMap.preview=app.preview;
        const auto* source=trackmap::FindSource(id,name);
        if(!source) trackMap.message=trackmap::FindSource(id)?L"Track ID and layout name disagree":L"No official SVG indexed for this layout";
        else if(!sameLayout || (labels && trackMap.geometry.labels.empty())) {
            trackMap.message=L"Loading official SVGs ...";
            const auto cache=TrackMapCache(); const auto input=*source;
            std::error_code cacheError;
            if(app.diagnostics && !std::filesystem::exists(cache/std::to_wstring(id)/L"source.txt",cacheError)) trackMap.message=L"No cached SVG for diagnostics";
            else if(!trackMap.task.Start([input,cache,labels](const std::atomic_bool& cancelled){return trackmap::Load(input,cache,cancelled,labels);})) trackMap.message=L"Could not start SVG loader; retry in settings";
        }
    }
    std::optional<trackmap::Loaded> result;
    if(trackMap.task.Poll(result)) {
        trackMap.calibration.Cancel();
        ++trackMap.revision;
        if(result && result->map) {
            trackMap.geometry=std::move(result->map.geometry); trackMap.ready=true; trackMap.cached=result->cached; drawnDirection=trackMap.geometry.direction;
            trackMap.message=trackMap.geometry.direction?L"SVG distance projection":L"Direction unresolved; car positions hidden";
        } else trackMap.message=result?Wide(result->map.error):L"SVG loader failed; retry in settings";
    }
    UpdateStart(); UpdateNorth();
}
struct MapTransform {
    double scale=1,x=0,y=0;
    double cosine=1,sine=0; // The drawing turned clockwise, for north up.
    void Turn(int degrees) { cosine=std::cos(degrees*3.141592653589793/180); sine=std::sin(degrees*3.141592653589793/180); }
    trackmap::Point Apply(trackmap::Point p) const { return {x+(p.x*cosine-p.y*sine)*scale,y+(p.x*sine+p.y*cosine)*scale}; }
};
bool ShowMapLabel(const trackmap::Label& label,const TrackMapSettings& settings) {
    return label.number?settings.cornerNumbers:settings.cornerNames;
}
int MapStyle(const TrackMapSettings& settings) {
    return (settings.background?1:0)|(settings.pitLane?2:0)|(settings.startFinish?4:0)
        |(settings.cornerNumbers?8:0)|(settings.cornerNames?16:0)|(settings.labelContrast?32:0)|(settings.labelScale<<6)|(settings.layout<<15)|(settings.whiteTrack?1<<17:0)
        |(settings.surroundings?1<<18:0)|(settings.allConfigs?1<<19:0)|(settings.northUp?1<<20:0)|(settings.directionArrow?1<<21:0);
}
// Circle and line: where a lap fraction lies in an area of this physical size; the scene and the static drawing share it.
struct MapShapeInfo {
    int layout=MapLayout; double width=0,height=0,inset=0;
    double Radius() const { return std::max(1.,std::min(width,height)/2-inset); }
    trackmap::Point At(double pct) const {
        if(layout==LineLayout) return {inset+pct*(width-2*inset),height/2};
        const double angle=2*3.141592653589793*pct;
        return {width/2+Radius()*std::sin(angle),height/2-Radius()*std::cos(angle)};
    }
};
MapShapeInfo MapShape(const Overlay& o,int width,int height) {
    return {o.map.layout,static_cast<double>(width),static_cast<double>(height),static_cast<double>(MulDiv(14,o.dpi*o.place.scale,9600))};
}
MapTransform MapFit(const trackmap::Geometry& g,int width,int height,const TrackMapSettings& settings) {
    // North up turns the map when its north is known; bounds are taken after turning, labels stay upright.
    MapTransform transform; transform.Turn(settings.northUp?std::max(0,MapNorthTurn()):0);
    trackmap::Point low{std::numeric_limits<double>::max(),std::numeric_limits<double>::max()},high{-low.x,-low.y};
    auto extend=[&](trackmap::Point p) { low.x=std::min(low.x,p.x); low.y=std::min(low.y,p.y); high.x=std::max(high.x,p.x); high.y=std::max(high.y,p.y); };
    // Turned by an odd angle, the corners of the bounds would leave a margin: the drawing itself then.
    if(transform.sine==0) for(double x:{g.low.x,g.high.x}) for(double y:{g.low.y,g.high.y}) extend(transform.Apply({x,y}));
    else for(const auto* layer:{&g.active,&g.finish}) for(const auto& shape:layer->shapes) for(const auto& path:shape.paths) for(const auto p:path.points) extend(transform.Apply(p));
    // The other configurations shown whole; the surroundings may run off the edges.
    if(settings.allConfigs) for(const auto& shape:g.inactive.shapes) for(const auto& path:shape.paths) for(const auto p:path.points) extend(transform.Apply(p));
    for(const auto& label:g.labels) if(ShowMapLabel(label,settings)) {
        // Conservative text bounds also reserve room for names outside the road.
        const double size=label.size*settings.labelScale/100.,w=label.text.size()*size*.75;
        const double left=label.anchor==1?-w/2:(label.anchor==2?-w:0);
        const double cosine=std::cos(label.angle),sine=std::sin(label.angle);
        const auto at=transform.Apply(label.position);
        for(double x:{left-size*.1,left+w+size*.1}) for(double y:{-size*1.1,size*.3}) extend({at.x+x*cosine-y*sine,at.y+x*sine+y*cosine});
    }
    const double w=high.x-low.x,h=high.y-low.y;
    // Small inset protects the contrast outline against clipping at bitmap edges.
    width=std::max(8,width); height=std::max(8,height);
    int inset=(settings.cornerNumbers || settings.cornerNames)?3:0;
    // The start/finish bar and the sector marks reach past the road's edge: room for them at the map's edge too.
    if(settings.startFinish || settings.directionArrow || settings.sectors) inset=std::max(inset,std::max(6,std::min(width,height)/40));
    const double scale=std::min((width-2*inset)/w,(height-2*inset)/h);
    transform.scale=scale; transform.x=(width-w*scale)/2-low.x*scale; transform.y=(height-h*scale)/2-low.y*scale;
    return transform;
}
// A layer in one colour; with an edge, a black rim of that width goes around every shape first, so one shape's
// rim never cuts into the next.
void DrawMapLayer(Gdiplus::Graphics& graphics,const trackmap::Layer& layer,const MapTransform& transform,COLORREF color,float edge=0) {
    const Gdiplus::Color ink(255,GetRValue(color),GetGValue(color),GetBValue(color)), black(255,0,0,0);
    Gdiplus::SolidBrush brush(ink);
    std::vector<std::unique_ptr<Gdiplus::GraphicsPath>> paths;
    for(const auto& shape:layer.shapes) {
        auto path=std::make_unique<Gdiplus::GraphicsPath>(shape.evenOdd?Gdiplus::FillModeAlternate:Gdiplus::FillModeWinding);
        for(const auto& line:shape.paths) {
            std::vector<Gdiplus::PointF> points; points.reserve(line.points.size());
            for(const auto p:line.points) { const auto q=transform.Apply(p); points.emplace_back(static_cast<float>(q.x),static_cast<float>(q.y)); }
            if(points.size()<2) continue;
            path->StartFigure(); path->AddLines(points.data(),static_cast<int>(points.size()));
            if(line.closed) path->CloseFigure();
        }
        paths.push_back(std::move(path));
    }
    auto width=[&](const trackmap::Shape& shape){ return static_cast<float>(std::max(1.,shape.strokeWidth*transform.scale)); };
    if(edge>0) for(size_t i=0;i<paths.size();++i) {
        const auto& shape=layer.shapes[i];
        Gdiplus::Pen rim(black,(shape.strokeWidth>0?width(shape):0)+2*edge); rim.SetLineJoin(Gdiplus::LineJoinRound); rim.SetStartCap(Gdiplus::LineCapRound); rim.SetEndCap(Gdiplus::LineCapRound);
        graphics.DrawPath(&rim,paths[i].get());
    }
    for(size_t i=0;i<paths.size();++i) {
        const auto& shape=layer.shapes[i];
        if(shape.filled) graphics.FillPath(&brush,paths[i].get());
        if(shape.strokeWidth>0) { Gdiplus::Pen pen(ink,width(shape)); pen.SetLineJoin(Gdiplus::LineJoinRound); graphics.DrawPath(&pen,paths[i].get()); }
    }
}
void DrawMapLabels(Gdiplus::Graphics& graphics,const Overlay& o,const MapTransform& transform) {
    const auto& family=MapFontFamily(o);
    Gdiplus::StringFormat format(Gdiplus::StringFormat::GenericTypographic()); format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush brush(Gdiplus::Color(255,232,237,242));
    Gdiplus::Pen outline(Gdiplus::Color(255,12,15,19),static_cast<float>(std::max(1.,1.4*o.place.scale/100.))); outline.SetLineJoin(Gdiplus::LineJoinRound);
    for(const auto& item:trackMap.geometry.labels) if(ShowMapLabel(item,o.map)) {
        const auto text=Wide(item.text); const auto p=transform.Apply(item.position);
        const float size=static_cast<float>(item.size*transform.scale*o.map.labelScale/100.);
        const auto style=item.number?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular;
        const float ascent=size*family.GetCellAscent(style)/family.GetEmHeight(style);
        format.SetAlignment(item.anchor==1?Gdiplus::StringAlignmentCenter:(item.anchor==2?Gdiplus::StringAlignmentFar:Gdiplus::StringAlignmentNear));
        Gdiplus::GraphicsPath path; path.AddString(text.c_str(),static_cast<int>(text.size()),&family,style,size,Gdiplus::PointF(0,-ascent),&format);
        Gdiplus::Matrix matrix; matrix.Translate(static_cast<float>(p.x),static_cast<float>(p.y)); matrix.Rotate(static_cast<float>(item.angle*180/3.141592653589793)); path.Transform(&matrix);
        if(o.map.labelContrast) graphics.DrawPath(&outline,&path);
        graphics.FillPath(&brush,&path);
    }
}
// Start/finish drawn by RaceMate at 0 % of the lap instead of the SVG stripe and arrow, which can lie outside the
// map's tight bounds and be cut off (COTA). The SVG stripe still places 0 % when the map loads. A checkered bar
// across the road; optionally an arrow in the driving direction beside it, at the first spot clear of road and edges.
// road(x,y): whether that pixel is road, other parts of the circuit included; blocked(x,y): road or pit lane, which
// the arrow keeps clear of. Over recoloured sectors only the bar is drawn again; the arrow lies off the road.
template<class Road,class Blocked> void DrawStartFinish(Gdiplus::Graphics& graphics,const Overlay& o,const MapTransform& transform,int width,int height,Road road,Blocked blocked,bool bar,bool arrow) {
    const float scale=static_cast<float>(o.dpi*o.place.scale)/9600;
    auto point=[&](double pct) { const auto p=transform.Apply(trackMap.geometry.At(pct-std::floor(pct))); return Gdiplus::PointF(static_cast<float>(p.x),static_cast<float>(p.y)); };
    auto along=[&](double pct) {
        const auto p=point(pct),q=point(pct+.0015); const float dx=q.X-p.X,dy=q.Y-p.Y,len=std::max(.001f,std::sqrt(dx*dx+dy*dy));
        return Gdiplus::PointF(dx/len,dy/len);
    };
    // How far the road reaches from p along d, at least the drawn track's half width.
    auto reach=[&](Gdiplus::PointF p,Gdiplus::PointF d) {
        float last=3*scale;
        for(float s=0;s<40*scale;s+=1) {
            const int x=static_cast<int>(std::lround(p.X+d.X*s)),y=static_cast<int>(std::lround(p.Y+d.Y*s));
            if(x<0 || x>=width || y<0 || y>=height) break;
            if(road(x,y)) last=s; else if(s>2) break;
        }
        return last+scale;
    };
    const auto p=point(0),t=along(0); const Gdiplus::PointF n(-t.Y,t.X);
    // At least 4 px either side, so the bar stays visible on a thin track as a whole circuit like the Nordschleife.
    const float left=std::max(reach(p,Gdiplus::PointF(-n.X,-n.Y)),5*scale),right=std::max(reach(p,n),5*scale);
    // Two rows of squares, black and white, so the bar shows on a white or a grey track.
    const float square=std::max(2.f,2.5f*scale); const int squares=std::max(2,static_cast<int>(std::ceil((left+right)/square)));
    Gdiplus::SolidBrush black(Gdiplus::Color(255,12,15,19)),white(Gdiplus::Color(255,255,255,255));
    for(int row=0;row<2 && bar;++row) for(int i=0;i<squares;++i) {
        const float a=-left+i*square,b=a+square,c=(row-1)*square,d=c+square;
        auto at=[&](float across,float ahead) { return Gdiplus::PointF(p.X+n.X*across+t.X*ahead,p.Y+n.Y*across+t.Y*ahead); };
        const Gdiplus::PointF quad[]={at(a,c),at(b,c),at(b,d),at(a,d)};
        graphics.FillPolygon((row+i)%2?&black:&white,quad,4);
    }
    if(!arrow || !trackMap.geometry.direction) return;
    // The arrow: just past the line, outside the circuit first, inside if there is no room.
    const float length=14*scale,head=4*scale,gap=4*scale;
    for(double pct:{.012,.02,.03,.006,.045}) for(float side:{1.f,-1.f}) {
        const auto q=point(pct),u=along(pct); Gdiplus::PointF m(-u.Y,u.X);
        if(m.X*(q.X-width/2.f)+m.Y*(q.Y-height/2.f)<0) { m.X=-m.X; m.Y=-m.Y; }
        m.X*=side; m.Y*=side;
        const float off=reach(q,m)+gap+head;
        const Gdiplus::PointF tail(q.X+m.X*off-u.X*length/2,q.Y+m.Y*off-u.Y*length/2),tip(tail.X+u.X*length,tail.Y+u.Y*length);
        // Every pixel within 3 px of the arrow must be clear: a dashed pit lane has gaps to slip through.
        bool clear=true; const float margin=head+3*scale;
        for(float a=-3*scale;a<=length+3*scale && clear;a+=1) for(float w=-margin;w<=margin;w+=1) {
            const float x=tail.X+u.X*a+m.X*w,y=tail.Y+u.Y*a+m.Y*w;
            if(x<1 || y<1 || x>=width-1 || y>=height-1 || blocked(static_cast<int>(x),static_cast<int>(y))) { clear=false; break; }
        }
        if(!clear) continue;
        const Gdiplus::PointF wing[]={Gdiplus::PointF(tip.X-u.X*head+m.X*head,tip.Y-u.Y*head+m.Y*head),tip,Gdiplus::PointF(tip.X-u.X*head-m.X*head,tip.Y-u.Y*head-m.Y*head)};
        for(const bool edge:{true,false}) {
            Gdiplus::Pen pen(edge?Gdiplus::Color(255,12,15,19):Gdiplus::Color(255,255,255,255),(edge?3.2f:1.8f)*scale);
            pen.SetStartCap(Gdiplus::LineCapRound); pen.SetEndCap(Gdiplus::LineCapRound); pen.SetLineJoin(Gdiplus::LineJoinRound);
            graphics.DrawLine(&pen,tail,tip); graphics.DrawLines(&pen,wing,3);
        }
        return;
    }
}
#include "TrackMapSectors.inc"
void BlendMatte(Overlay& o,const RECT& r,const std::uint32_t* source,int width,int height);
void PaintMap(Overlay& o,const DrawCommand& c,HRGN dirty) {
    if(o.map.layout==MapLayout && !trackMap.ready) return;
    const int width=c.r.right-c.r.left,height=c.r.bottom-c.r.top;
    const int style=MapStyle(o.map)|(o.foregroundMatte?0x40000000:0);
    if(!o.mapBitmap || o.mapRevision!=trackMap.revision || o.mapWidth!=width || o.mapHeight!=height || o.mapStyle!=style) {
        ProfileScope creation(true,[&]{ return ProfileName(o,"map cache build"); });
        o.sectorPaths.clear(); o.sectorColors.clear(); o.sectorMask.clear();
        if(o.sectorBitmap) DeleteObject(o.sectorBitmap);
        o.sectorBitmap=nullptr; o.sectorPixels=nullptr;
        if(o.mapBitmap) DeleteObject(o.mapBitmap);
        // A DIB, so a whole-map pass copies its rows straight into the buffer.
        BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB}; void* bits=nullptr;
        o.mapBitmap=CreateDIBSection(o.dc,&info,DIB_RGB_COLORS,&bits,nullptr,0); o.mapPixels=static_cast<const std::uint32_t*>(bits);
        o.mapWidth=width; o.mapHeight=height; o.mapRevision=trackMap.revision; o.mapStyle=style;
        if(!o.mapBitmap) return;
        {
            // Drawn with alpha: without background the empty map is transparent and every edge keeps its coverage.
            Gdiplus::Bitmap canvas(width,height,width*4,PixelFormat32bppPARGB,static_cast<BYTE*>(bits));
            Gdiplus::Graphics graphics(&canvas); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            graphics.Clear((MapOnly(o) || o.foregroundMatte)?Gdiplus::Color(0,0,0,0):Gdiplus::Color(255,12,15,19));
            if(o.map.layout!=MapLayout) {
                // The circuit as a ring or a bar in the map's color; start/finish as a white mark at 0 %.
                const auto shape=MapShape(o,width,height); const float stroke=static_cast<float>(std::max(2,MulDiv(6,o.dpi*o.place.scale,9600)));
                const float edge=o.map.whiteTrack?std::max(1.f,static_cast<float>(MulDiv(15,o.dpi*o.place.scale,9600))/10):0;
                Gdiplus::Pen rim(Gdiplus::Color(255,0,0,0),stroke+2*edge); rim.SetStartCap(Gdiplus::LineCapRound); rim.SetEndCap(Gdiplus::LineCapRound);
                Gdiplus::Pen road(o.map.whiteTrack?Gdiplus::Color(255,255,255,255):Gdiplus::Color(255,110,120,134),stroke); road.SetStartCap(Gdiplus::LineCapRound); road.SetEndCap(Gdiplus::LineCapRound);
                const float w=static_cast<float>(width),h=static_cast<float>(height),inset=static_cast<float>(shape.inset),r=static_cast<float>(shape.Radius());
                for(auto* pen:{&rim,&road}) {
                    if(pen==&rim && edge<=0) continue;
                    if(o.map.layout==CircleLayout) graphics.DrawEllipse(pen,w/2-r,h/2-r,2*r,2*r);
                    else graphics.DrawLine(pen,inset,h/2,w-inset,h/2);
                }
                if(o.map.startFinish) {
                    // On a white track the mark is black.
                    Gdiplus::Pen mark(o.map.whiteTrack?Gdiplus::Color(255,0,0,0):Gdiplus::Color(255,255,255,255),std::max(2.f,stroke/2));
                    if(o.map.layout==CircleLayout) graphics.DrawLine(&mark,w/2,h/2-r-stroke,w/2,h/2-r+stroke);
                    else for(float x:{inset,w-inset}) graphics.DrawLine(&mark,x,h/2-stroke*1.5f,x,h/2+stroke*1.5f);
                }
            } else {
                const auto transform=MapFit(trackMap.geometry,width,height,o.map);
                // Underneath: the surroundings, then the other configurations in a dim grey.
                if(o.map.surroundings) DrawMapLayer(graphics,trackMap.geometry.background,transform,RGB(34,40,48));
                if(o.map.allConfigs) DrawMapLayer(graphics,trackMap.geometry.inactive,transform,RGB(74,82,94));
                if(o.map.pitLane) DrawMapLayer(graphics,trackMap.geometry.pit,transform,Ink::Muted);
                // White with a black edge by default; start/finish keeps white and gets the same edge to stay visible on it.
                const float edge=o.map.whiteTrack?std::max(1.f,static_cast<float>(MulDiv(15,o.dpi*o.place.scale,9600))/10):0;
                DrawMapLayer(graphics,trackMap.geometry.active,transform,o.map.whiteTrack?Ink::White:RGB(110,120,134),edge);
                if(o.map.startFinish || o.map.directionArrow) {
                    // Where the road and the pit lane are: those layers alone, rendered once more into masks.
                    std::vector<uint32_t> road(static_cast<size_t>(width)*height,0),pit(road.size(),0);
                    for(auto* layer:{&road,&pit}) {
                        Gdiplus::Bitmap mask(width,height,width*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(layer->data()));
                        Gdiplus::Graphics g(&mask); DrawMapLayer(g,layer==&road?trackMap.geometry.active:trackMap.geometry.pit,transform,RGB(255,255,255)); g.Flush(Gdiplus::FlushIntentionSync);
                    }
                    auto on=[&](const std::vector<uint32_t>& layer,int x,int y){ return (layer[static_cast<size_t>(y)*width+x]>>24)>0; };
                    DrawStartFinish(graphics,o,transform,width,height,[&](int x,int y){ return on(road,x,y); },[&](int x,int y){ return on(road,x,y) || on(pit,x,y); },o.map.startFinish,o.map.directionArrow);
                }
                DrawMapLabels(graphics,o,transform);
            }
        }
        GdiFlush();
    }
    const std::uint32_t* mapPixels=o.mapPixels;
    const HBITMAP mapBitmap=SectorMapBitmap(o,width,height,mapPixels);
    // The whole map in this pass: its rows straight into the buffer, and the cars and numbers after it too.
    RECT box{}; const bool whole=!dirty || (GetRgnBox(dirty,&box)==SIMPLEREGION && box.left<=c.r.left && box.top<=c.r.top && box.right>=c.r.right && box.bottom>=c.r.bottom);
    o.direct=o.pixels && o.mapPixels && whole;
    if(o.direct) {
        GdiFlush(); // GDI may still be drawing the background.
        const int left=std::max(0,static_cast<int>(-c.r.left)), right=std::min(width,o.width-static_cast<int>(c.r.left));
        for(int y=std::max(0,static_cast<int>(-c.r.top));y<height && c.r.top+y<o.height && right>left;++y)
            std::memcpy(o.pixels+(c.r.top+y)*o.width+c.r.left+left,mapPixels+y*width+left,(right-left)*sizeof(std::uint32_t));
        return;
    }
    if(o.matteAreas && mapPixels) { BlendMatte(o,c.r,mapPixels,width,height); return; }
    HDC source=CreateCompatibleDC(o.dc); const auto old=SelectObject(source,mapBitmap);
    if(o.foregroundMatte) AlphaBlend(o.dc,c.r.left,c.r.top,width,height,source,0,0,width,height,BLENDFUNCTION{AC_SRC_OVER,0,255,AC_SRC_ALPHA});
    else BitBlt(o.dc,c.r.left,c.r.top,width,height,source,0,0,SRCCOPY);
    SelectObject(source,old); DeleteDC(source);
}
// Premultiplied source at r over the target pixels, within clip (inside the target): a few hundred pixels per car
// instead of an AlphaBlend call each.
void BlendInto(std::uint32_t* target,int stride,const RECT& clip,const RECT& r,const std::uint32_t* source,int width,int height) {
    const int left=r.left,top=r.top;
    const int first=std::max(0,static_cast<int>(clip.left)-left),last=std::min(width,static_cast<int>(clip.right)-left);
    const __m128i zero=_mm_setzero_si128(),opaque=_mm_set1_epi32(255),full=_mm_set1_epi16(255),half=_mm_set1_epi16(128);
    // Each 16-bit channel times the pixel's 255 - alpha, divided by 255 the same way as below.
    auto scale=[&](__m128i channels,__m128i alpha){ __m128i v=_mm_add_epi16(_mm_mullo_epi16(channels,_mm_sub_epi16(full,alpha)),half); return _mm_srli_epi16(_mm_add_epi16(v,_mm_srli_epi16(v,8)),8); };
    for(int y=std::max(0,static_cast<int>(clip.top)-top);y<height && top+y<clip.bottom;++y) {
        const std::uint32_t* from=source+y*width; std::uint32_t* to=target+static_cast<size_t>(top+y)*stride+left;
        int x=first;
        // Four pixels at a time (SSE2, on every x64 processor): the same results as one at a time.
        for(;x+4<=last;x+=4) {
            const __m128i s=_mm_loadu_si128(reinterpret_cast<const __m128i*>(from+x)),alpha=_mm_srli_epi32(s,24);
            if(_mm_movemask_epi8(_mm_cmpeq_epi32(alpha,zero))==0xFFFF) continue;
            if(_mm_movemask_epi8(_mm_cmpeq_epi32(alpha,opaque))==0xFFFF) { _mm_storeu_si128(reinterpret_cast<__m128i*>(to+x),s); continue; }
            const __m128i d=_mm_loadu_si128(reinterpret_cast<const __m128i*>(to+x)),pair=_mm_or_si128(alpha,_mm_slli_epi32(alpha,16));
            const __m128i low=scale(_mm_unpacklo_epi8(d,zero),_mm_unpacklo_epi32(pair,pair)),high=scale(_mm_unpackhi_epi8(d,zero),_mm_unpackhi_epi32(pair,pair));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(to+x),_mm_add_epi8(s,_mm_packus_epi16(low,high)));
        }
        for(;x<last;++x) {
            const std::uint32_t s=from[x],alpha=s>>24;
            if(!alpha) continue;
            if(alpha==255) { to[x]=s; continue; }
            // Red with blue and alpha with green, two channels at a time; (x+128+((x+128)>>8))>>8 is x/255 rounded.
            const std::uint32_t d=to[x],keep=255-alpha;
            std::uint32_t rb=(d&0x00FF00FFu)*keep+0x00800080u; rb=((rb+((rb>>8)&0x00FF00FFu))>>8)&0x00FF00FFu;
            std::uint32_t ag=((d>>8)&0x00FF00FFu)*keep+0x00800080u; ag=((ag+((ag>>8)&0x00FF00FFu))>>8)&0x00FF00FFu;
            // Alpha blends too, so a transparent buffer gets the coverage of each edge.
            to[x]=s+(rb|ag<<8);
        }
    }
}
void Blend(Overlay& o,const RECT& r,const std::uint32_t* source,int width,int height) { BlendInto(o.pixels,o.width,{0,0,o.width,o.height},r,source,width,height); }
// Background only: into a matte's pixels, within each of the pass's areas, the same as AlphaBlend would.
void BlendMatte(Overlay& o,const RECT& r,const std::uint32_t* source,int width,int height) {
    GdiFlush(); // GDI may still be drawing what lies under it.
    const RECT box{r.left,r.top,r.left+width,r.top+height};
    // A region's rectangles run top to bottom: from the first that reaches the box until one starts below it.
    const auto& areas=*o.matteAreas;
    for(auto area=std::partition_point(areas.begin(),areas.end(),[&](const RECT& a){ return a.bottom<=box.top; });area!=areas.end() && area->top<box.bottom;++area) {
        RECT clip{}; if(IntersectRect(&clip,&*area,&box)) BlendInto(o.dibPixels,o.width,clip,r,source,width,height);
    }
}
// Into the pixels in a whole-map pass or a matte, else through GDI with the pass's clipping.
void PutMapBitmap(Overlay& o,const RECT& r,HBITMAP bitmap,const std::uint32_t* pixels,int width,int height) {
    if(o.direct) { Blend(o,r,pixels,width,height); return; }
    if(o.matteAreas) { BlendMatte(o,r,pixels,width,height); return; }
    HDC source=CreateCompatibleDC(o.dc); const auto old=SelectObject(source,bitmap);
    AlphaBlend(o.dc,r.left,r.top,width,height,source,0,0,width,height,{AC_SRC_OVER,0,255,AC_SRC_ALPHA});
    SelectObject(source,old); DeleteDC(source);
}
// A car number or PIT in the overlay's font, centred in its box.
void DrawMapText(Gdiplus::Graphics& graphics,const Overlay& o,const DrawCommand& c,int width,int height) {
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    // Typographic: no padding around the text, so three digits fit where two did.
    Gdiplus::StringFormat format(Gdiplus::StringFormat::GenericTypographic()); format.SetAlignment(Gdiplus::StringAlignmentCenter); format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap|Gdiplus::StringFormatFlagsNoClip);
    Gdiplus::SolidBrush brush(Gdiplus::Color(255,GetRValue(c.color),GetGValue(c.color),GetBValue(c.color)));
    auto draw=[&](const Gdiplus::Font& font) {
        graphics.DrawString(c.text.c_str(),static_cast<int>(c.text.size()),&font,Gdiplus::RectF(0,0,static_cast<float>(width),static_cast<float>(height)),&format,&brush);
    };
    if(o.bufferFont>0) {
        // Private GDI faces are not necessarily discoverable by GDI+ from an HFONT.
        LOGFONTW spec{}; GetObjectW(o.fonts[c.font],sizeof(spec),&spec);
        const auto style=spec.lfWeight>=FW_SEMIBOLD?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular;
        Gdiplus::Font font(&MapFontFamily(o),static_cast<float>(std::abs(spec.lfHeight)),style,Gdiplus::UnitPixel);
        if(font.GetLastStatus()==Gdiplus::Ok) { draw(font); return; }
    }
    draw(Gdiplus::Font(o.dc,o.fonts[c.font]));
}
// Text without a marker under it, such as PIT; drawn once, then blended.
void PaintMapLabel(Overlay& o,const DrawCommand& c) {
    const int width=c.r.right-c.r.left,height=c.r.bottom-c.r.top;
    if(width<=0 || height<=0) return;
    const Overlay::MapText* text=nullptr;
    for(const auto& item:o.mapTexts) if(item.width==width && item.height==height && item.color==c.color && item.text==c.text) { text=&item; break; }
    if(!text) {
        BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
        void* bits=nullptr; HBITMAP bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!bitmap) return;
        {
            Gdiplus::Bitmap target(width,height,width*4,PixelFormat32bppPARGB,static_cast<BYTE*>(bits));
            Gdiplus::Graphics graphics(&target); graphics.Clear(Gdiplus::Color(0,0,0,0));
            DrawMapText(graphics,o,c,width,height);
        }
        GdiFlush();
        // Numbers are few; a new size or colour set starts over.
        if(o.mapTexts.size()>=MaxCars*4) { for(const auto& item:o.mapTexts) DeleteObject(item.bitmap); o.mapTexts.clear(); }
        o.mapTexts.push_back({c.text,c.color,width,height,bitmap,static_cast<const std::uint32_t*>(bits)});
        text=&o.mapTexts.back();
    }
    PutMapBitmap(o,c.r,text->bitmap,text->bits,width,height);
}
// A marker, and the number on it when given: drawn together once, then blended as one.
void PaintMapCar(Overlay& o,const DrawCommand& c,const DrawCommand* label) {
    const int width=c.r.right-c.r.left,height=c.r.bottom-c.r.top,stroke=std::max(1,static_cast<int>(c.shape[0]));
    const bool hollow=c.shape[1]!=0; HBITMAP bitmap=nullptr; const std::uint32_t* pixels=nullptr;
    const COLORREF textColor=label?label->color:0;
#ifdef RACEMATE_DIAGNOSTICS
    const LONGLONG started=commandTiming?DiagnosticTicks():0; long long compared=0;
#endif
    for(auto& marker:o.mapMarkers) {
#ifdef RACEMATE_DIAGNOSTICS
        ++compared;
#endif
        if(marker.width==width && marker.height==height && marker.stroke==stroke && marker.color==c.color && marker.hollow==hollow
            && marker.textColor==textColor && (label?marker.text==label->text:marker.text.empty())) { bitmap=marker.bitmap; pixels=marker.bits; marker.used=o.mapPass; break; }
    }
#ifdef RACEMATE_DIAGNOSTICS
    const LONGLONG searched=commandTiming?DiagnosticTicks():0;
    if(commandTiming) { ++markerStats.calls; markerStats.compared+=compared; markerStats.lookup+=searched-started; }
#endif
    if(!bitmap) {
        // Draw each antialiased symbol once into premultiplied pixels. GDI+ / GDI
        // transitions for every moving car are much more expensive than AlphaBlend.
        BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
        void* bits=nullptr; bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!bitmap) return;
        {
            Gdiplus::Bitmap target(width,height,width*4,PixelFormat32bppPARGB,static_cast<BYTE*>(bits));
            Gdiplus::Graphics graphics(&target); graphics.Clear(Gdiplus::Color(0,0,0,0)); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            const Gdiplus::Color ink(255,GetRValue(c.color),GetGValue(c.color),GetBValue(c.color));
            Gdiplus::SolidBrush brush(hollow?Gdiplus::Color(255,24,28,35):ink);
            const float w=static_cast<float>(width),h=static_cast<float>(height),s=static_cast<float>(stroke);
            graphics.FillEllipse(&brush,s,s,w-2*s,h-2*s);
            Gdiplus::Pen pen(hollow?ink:Gdiplus::Color(255,18,22,28),s);
            graphics.DrawEllipse(&pen,s/2,s/2,w-s,h-s);
            if(label) DrawMapText(graphics,o,*label,width,height);
        }
        // With numbers each car has its own; positions change hands, so the cache keeps what the last pass drew
        // and lets the rest go. Scale/DPI changes clear the entire cache in Overlay::Free().
        if(o.mapMarkers.size()>=MaxCars*4+4) {
            std::erase_if(o.mapMarkers,[&](const Overlay::MapMarker& marker){ const bool old=marker.used+1<o.mapPass; if(old) DeleteObject(marker.bitmap); return old; });
            if(o.mapMarkers.size()>=MaxCars*4+4) { for(const auto& marker:o.mapMarkers) DeleteObject(marker.bitmap); o.mapMarkers.clear(); }
        }
        GdiFlush(); pixels=static_cast<const std::uint32_t*>(bits);
        o.mapMarkers.push_back({width,height,stroke,c.color,hollow,label?label->text:std::wstring(),textColor,bitmap,pixels,o.mapPass});
#ifdef RACEMATE_DIAGNOSTICS
        if(commandTiming) { ++markerStats.created; markerStats.create+=DiagnosticTicks()-searched; }
#endif
    }
#ifdef RACEMATE_DIAGNOSTICS
    const LONGLONG blending=commandTiming?DiagnosticTicks():0;
    if(commandTiming) { markerStats.direct+=o.direct; markerStats.pixels+=static_cast<double>(width)*height; }
#endif
    PutMapBitmap(o,c.r,bitmap,pixels,width,height);
#ifdef RACEMATE_DIAGNOSTICS
    if(commandTiming) { GdiFlush(); markerStats.blend+=DiagnosticTicks()-blending; }
#endif
}
