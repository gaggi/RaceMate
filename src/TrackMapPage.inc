class TrackMapPage : public PageWindow {
public:
    explicit TrackMapPage(Overlay& overlay) : PageWindow(ui.heading,ui.text), o_(overlay) {}
private:
    enum Key { Info, WindowKey, LayoutKey, WhiteTrackKey, SurroundingsKey, AllConfigsKey, NorthUpKey, Numbers, ReduceLabels, OwnClass, Pit, PitExitKey, Details, Rounded, Header, Footer, Retry, NorthKey, StartKey, Cache, Background, PitLane, StartFinish, CornerNumbers, CornerNames, LabelSize, LabelContrast, SectorsKey, SectorPartsKey, SectorMarksKey, SectorLabelsKey, DirectionKey };
    static constexpr int ListId=100;
    void OnCreate() override { list_.Create(Instance(),Handle(),ListId,HeadingFont(),TextFont()); editors_.Attach(list_,Instance(),TextFont()); Refresh(); }
    void OnSize(int width,int height) override { Place(list_.Handle(),0,0,width,height); }
    void Refresh() {
        std::vector<RowList::Row> rows; keys_.clear(); items_.clear();
        auto push=[&](RowList::Row row,Key key,int item=-1) { rows.push_back(std::move(row)); keys_.push_back(key); items_.push_back(item); };
        auto heading=[&](const wchar_t* title) { RowList::Row row; row.header=true; row.title=title; push(std::move(row),Info); };
        auto toggle=[&](const wchar_t* title,const wchar_t* detail,bool on,Key key) { RowList::Row row; row.title=title; row.detail=detail; row.toggle=on?1:0; push(std::move(row),key); };
        // Where it shows first, its window right under it, then what it shows.
        push(OverlayNameRow(o_,expanded_==WindowKey),WindowKey,WindowName);
        push(ShowsRow(o_),WindowKey,WindowShows);
        heading(L"Window");
        for(auto& [item,row]:WindowRows(o_)) push(std::move(row),WindowKey,item);
        heading(L"Display");
        {
            // Circle and line need no SVG: for any track, and the line for wide monitors.
            static constexpr const wchar_t* names[]={L"Map",L"Circle",L"Line"};
            static constexpr const wchar_t* details[]={L"The official iRacing track drawing",L"Cars on a ring by lap position, 0 % at the top, clockwise; no download",L"Cars on a bar by lap position, for 21:9 and 32:9 monitors; no download"};
            RowList::Row layout; layout.title=L"Map type"; layout.detail=details[o_.map.layout]; layout.choices={std::begin(names),std::end(names)}; layout.choice=o_.map.layout; push(std::move(layout),LayoutKey);
        }
        toggle(L"White track",L"White with a black edge, readable over any background. Off: grey, as the panel.",o_.map.whiteTrack,WhiteTrackKey);
        toggle(L"Background and frame",L"Off: transparent map and cars only. Hides the frame, captions, header and footer; their settings are kept.",o_.map.background,Background);
        toggle(L"Pit lane",L"Show the official pit-lane drawing, independently of cars in the pits.",o_.map.pitLane,PitLane);
        toggle(L"Surroundings",L"iRacing's drawing of what lies around the track, under it.",o_.map.surroundings,SurroundingsKey);
        toggle(L"All configurations",L"The track's other layouts in grey under this one; the map makes room for them.",o_.map.allConfigs,AllConfigsKey);
        toggle(L"North up",L"iRacing turns some maps to fit the screen; this turns them back. Where north lies: North, under Map data.",o_.map.northUp,NorthUpKey);
        for(size_t i=rows.size()-3;i<rows.size();++i) { rows[i].muted=o_.map.layout!=MapLayout; rows[i].toggleEnabled=o_.map.layout==MapLayout; }
        toggle(L"Start/finish marking",L"A checkered bar across the road where the lap starts. Position mapping keeps using the official stripe when hidden.",o_.map.startFinish,StartFinish);
        toggle(L"Direction arrow",L"An arrow beside the track just past the line, in the driving direction, where there is room.",o_.map.directionArrow,DirectionKey);
        {
            static constexpr const wchar_t* texts[]={L"Car numbers",L"Position in class",L"Overall position"};
            RowList::Row row; row.title=L"Marker labels"; row.toggle=o_.map.numbers?1:0; row.choices={L"Number",L"Class",L"Overall"}; row.choice=o_.map.markerText;
            row.detail=std::wstring(texts[o_.map.markerText])+L"  \u00B7  off for smaller dots. Cars use their class color; the car you drive or watch is yellow with a white ring.";
            push(std::move(row),Numbers);
        }
        toggle(L"Reduce overlapping labels",L"Keep nearby class rivals above the pack and shrink crowded markers to dots.",o_.map.reduceLabels,ReduceLabels);
        toggle(L"My class only",L"Uses the class of your car, or the car you are watching.",o_.map.ownClass,OwnClass);
        toggle(L"Cars in the pits",L"Hollow markers; on the drawn pit lane beside their lap position when Pit lane is on, else on the circuit.",o_.map.pit,Pit);
        toggle(L"Pit exit",L"A blue PIT ring where you would rejoin if you boxed now. Times under Settings, Pit stop estimate.",o_.map.pitExit,PitExitKey);
        toggle(L"Map info line",L"Under the map: track ID, where the drawing comes from and its refresh rate. With Background and frame only.",o_.map.details,Details);
        rows.back().muted=MapOnly(o_); rows.back().toggleEnabled=!MapOnly(o_);
        auto rounded=RoundedRow(o_); rounded.muted=MapOnly(o_); rounded.toggleEnabled=!MapOnly(o_); push(std::move(rounded),Rounded);
        heading(L"Sectors and mini-sectors");
        toggle(L"Show sectors",L"Colour the full track width for your car (or the car you watch). Dark split marks and sector labels.",o_.map.sectors,SectorsKey);
        if(o_.map.sectors) {
            RowList::Row row; row.title=L"Sector detail"; row.detail=o_.map.sectorParts==3?L"Three equal-distance mini-sectors per sector":L"iRacing's sectors"; row.choices={L"Sectors",L"Mini-sectors"}; row.choice=o_.map.sectorParts==3?1:0; push(std::move(row),SectorPartsKey);
            toggle(L"Split marks",L"Dark lines across the road where sectors (and mini-sectors) begin.",o_.map.sectorMarks,SectorMarksKey);
            toggle(L"Sector labels",L"S1, S2 \u2026 beside the middle of each sector, always next to the road, never on it or on another part of the circuit.",o_.map.sectorLabels,SectorLabelsKey);
            RowList::Row note; note.title=L"Sector colours"; note.detail=L"Green: personal best. Purple: fastest observed in this session within the car's class. Yellow: slower, or with pit lane, off-track or caution (never a record). Grey: not yet completed this lap. A new S1 clears the previous lap's later splits. Estimated timing; no all-time history."; push(std::move(note),Info);
        }
        heading(L"Corner labels");
        toggle(L"Corner numbers",L"Numbers at their official SVG positions. Also available with a transparent background.",o_.map.cornerNumbers,CornerNumbers);
        toggle(L"Corner names",L"Official names where iRacing supplies them. Tracks with numbers only do not get invented names.",o_.map.cornerNames,CornerNames);
        toggle(L"Outline around labels",L"A dark outline keeps the text readable over the circuit or other windows.",o_.map.labelContrast,LabelContrast);
        RowList::Row size; size.title=L"Label size"; size.detail=L"Of the official SVG text size; follows the overlay scale.";
        size.slider=o_.map.labelScale; size.sliderMin=75; size.sliderMax=200; size.sliderStep=25; size.sliderUnit=L" %"; push(std::move(size),LabelSize);
        heading(L"Header and footer");
        for(Key key:{Header,Footer}) {
            RowList::Row row=BandRow(o_,key==Footer); row.iconButtons={expanded_==key?Glyph::Collapse:Glyph::Expand}; row.expandHeight=expanded_==key?BandEditorHeight(o_,key==Footer):0;
            row.muted=MapOnly(o_); row.toggleEnabled=!MapOnly(o_);
            push(std::move(row),key);
        }
        heading(L"Map data");
        RowList::Row status; status.title=L"Track detection"; status.detail=L"Automatic lookup using TrackID and TrackName. Preview uses Lime Rock GP with sample cars."; push(std::move(status),Info);
        RowList::Row retry; retry.title=L"Retry loading this map"; retry.detail=L"Uses valid cached geometry. Retries missing corner labels immediately; otherwise failed label requests wait six hours."; retry.button=L"Retry"; push(std::move(retry),Retry);
        {
            // Where north lies: iRacing's TrackNorthOffset, checked by your car in the pit box the first time on a track.
            const int formula=NorthTurnFromOffset(app.session.trackNorthOffset);
            RowList::Row row; row.title=L"North";
            if(north.track.empty()) row.detail=L"From iRacing's TrackNorthOffset, checked by your car in the pit box the first time on a track. Used for North up and the wind arrow while you watch.";
            else if(north.settled>=0 && north.settled==formula) { row.detail=std::to_wstring(north.settled)+L"\u00B0 from iRacing's TrackNorthOffset, confirmed by your car in the pit box."; row.button=L"Measure again"; }
            else if(north.settled>=0) { row.detail=std::to_wstring(north.settled)+L"\u00B0 from your car in the pit box; iRacing's TrackNorthOffset gives "+(formula<0?std::wstring(L"none"):std::to_wstring(formula)+L"\u00B0")+L"."; row.button=L"Measure again"; }
            else if(formula>=0) row.detail=std::to_wstring(formula)+L"\u00B0 from iRacing's TrackNorthOffset; checked the next time your car sits in the pit box here.";
            else row.detail=L"Checked the next time your car sits in the pit box here.";
            push(std::move(row),NorthKey);
        }
        {
            // Where iRacing starts the lap: the drawn line until your car has driven a lap on this layout.
            RowList::Row row; row.title=L"Start/finish";
            if(lapStart.layout<0) row.detail=L"Where iRacing starts the lap on the drawing, measured once per layout from your car's heading around a lap. Until then the drawn line counts.";
            else if(lapStart.settled) {
                wchar_t text[96]; swprintf(text,96,L"%+.1f %% of the lap from the drawn line, measured from your car's heading around a lap.",lapStart.shift*100);
                row.detail=text; row.button=L"Measure again";
            } else row.detail=L"The drawn line, until your car has driven a lap on this layout; then measured from its heading.";
            // The driving direction is checked on the same lap; say so where it differs from the SVG's arrow.
            if(lapStart.layout>=0 && lapStart.directionSettled) {
                row.detail+=lapStart.direction==drawnDirection?L" Driving direction confirmed by your car.":(drawnDirection?L" Driving direction measured by your car; the SVG's arrow points the other way.":L" Driving direction measured by your car; the SVG has none.");
                row.button=L"Measure again";
            }
            push(std::move(row),StartKey);
        }
        RowList::Row cache; cache.title=L"Map cache"; cache.detail=TrackMapCache().wstring(); cache.button=L"Open folder"; push(std::move(cache),Cache);
        RowList::Row note; note.title=L"Car positions"; note.detail=L"Start/finish and direction come from the official SVG; where iRacing starts the lap, and the driving direction, are measured once per layout, as above. Lap percentages follow the drawing's path length. SVGs download once per layout while this overlay is enabled."; push(std::move(note),Info);
        heading(L"Overlay"); push(RemoveOverlayRow(),WindowKey,WindowRemove);
        list_.SetRows(std::move(rows));
    }
    void BuildEditors() {
        editors_.Clear();
        if(expanded_!=Header && expanded_!=Footer && expanded_!=WindowKey) return;
        for(size_t i=0;i<keys_.size();++i) if(keys_[i]==expanded_ && (expanded_!=WindowKey || items_[i]==WindowName)) {
            syncing_=true; editors_.Begin(static_cast<int>(i));
            if(expanded_==WindowKey) WindowNameEditor(editors_,o_);
            else BandEditors(editors_,o_,expanded_==Footer);
            syncing_=false; editors_.Position(); return;
        }
    }
    bool OnCommand(int id,int code,HWND control) override {
        if(id==PageRefreshId) { Refresh(); BuildEditors(); return true; }
        if(id==WindowNameEditId) { if(!syncing_ && WindowNameCommand(o_,editors_,code)) Refresh(); return true; }
        if(IsBandId(id)) {
            if(syncing_) return true;
            int focus=0; const auto change=BandCommand(editors_,o_,expanded_==Footer,id,code,reinterpret_cast<LPARAM>(control),Handle(),focus);
            if(change!=BandChange::None) { SettingChanged(); Refresh(); }
            if(change==BandChange::Layout) { BuildEditors(); if(const HWND next=editors_.Get(focus)) SetFocus(next); }
            return true;
        }
        if(id!=ListId) return false;
        if(code==RowList::kLayoutChanged) { editors_.Position(); return true; }
        const int index=list_.NotifiedRow(); if(index<0 || static_cast<size_t>(index)>=keys_.size()) return true;
        const Key key=keys_[index]; const bool on=list_.Rows()[index].toggle==1;
        if(key==WindowKey) {
            if(items_[index]!=WindowName) { WindowCommand(o_,items_[index],code,on,code==RowList::kChoice?list_.NotifiedChoice():(code==RowList::kSlider?list_.Rows()[index].slider:-1),[this](const std::vector<std::wstring>& items,int checked){ return ChooseFromMenu(items,checked); }); Refresh(); }
            else if(code==RowList::kIconButton || code==RowList::kActivated) { expanded_=expanded_==WindowKey?Info:WindowKey; Refresh(); BuildEditors(); }
            return true;
        }
        if(code==RowList::kChoice) {
            const int picked=list_.NotifiedChoice();
            if(key==LayoutKey && picked!=o_.map.layout) { o_.map.layout=picked; Fit(o_); SettingChanged(); Refresh(); }
            if(key==SectorPartsKey) { o_.map.sectorParts=picked?3:1; SettingChanged(); Refresh(); }
            if(key==Numbers) { o_.map.markerText=picked; SettingChanged(); Refresh(); }
            return true;
        }
        if(code==RowList::kSlider) {
            if(key==LabelSize) { o_.map.labelScale=list_.Rows()[index].slider; SettingChanged(); Refresh(); }
            return true;
        }
        if(code==RowList::kToggled) {
            if(key==Numbers) o_.map.numbers=on;
            if(key==ReduceLabels) o_.map.reduceLabels=on;
            if(key==OwnClass) o_.map.ownClass=on;
            if(key==Pit) o_.map.pit=on;
            if(key==PitExitKey) o_.map.pitExit=on;
            if(key==WhiteTrackKey) o_.map.whiteTrack=on;
            if(key==Details) o_.map.details=on;
            if(key==Background) { o_.map.background=on; expanded_=Info; editors_.Clear(); Fit(o_); }
            if(key==PitLane) o_.map.pitLane=on;
            if(key==SurroundingsKey) o_.map.surroundings=on;
            if(key==AllConfigsKey) o_.map.allConfigs=on;
            if(key==NorthUpKey) o_.map.northUp=on;
            if(key==StartFinish) o_.map.startFinish=on;
            if(key==DirectionKey) o_.map.directionArrow=on;
            if(key==CornerNumbers) o_.map.cornerNumbers=on;
            if(key==CornerNames) o_.map.cornerNames=on;
            if(key==LabelContrast) o_.map.labelContrast=on;
            if(key==Rounded) SetRounded(o_,on);
            if(key==SectorsKey) { o_.map.sectors=on; Fit(o_); }
            if(key==SectorMarksKey) o_.map.sectorMarks=on;
            if(key==SectorLabelsKey) o_.map.sectorLabels=on;
            if(key==Header || key==Footer) SetBand(o_,key==Footer,on);
            SettingChanged(); Refresh(); return true;
        }
        if(code==RowList::kButton || code==RowList::kActivated || code==RowList::kIconButton) {
            if(key==Header || key==Footer) { expanded_=expanded_==key?Info:key; Refresh(); BuildEditors(); }
            if(key==Retry) { RetryTrackMap(true); UpdateOverlays(); }
            if(key==NorthKey) { ForgetNorth(); ++trackMap.revision; UpdateOverlays(); Refresh(); }
            if(key==StartKey) { ForgetStart(); UpdateTrackMap(); UpdateOverlays(); Refresh(); }
            if(key==Cache) { std::error_code error; std::filesystem::create_directories(TrackMapCache(),error); if(!error) ShellExecuteW(Handle(),L"open",TrackMapCache().c_str(),nullptr,nullptr,SW_SHOWNORMAL); }
        }
        return true;
    }
    Overlay& o_; RowList list_; RowEditors editors_; std::vector<Key> keys_; std::vector<int> items_; Key expanded_=Info; bool syncing_=false;
};
HWND CreateTrackMapPage(HWND parent,Overlay& overlay) { return PageWindow::Show(std::make_unique<TrackMapPage>(overlay),app.instance,parent,560,360); }
