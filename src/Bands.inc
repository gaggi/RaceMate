// Rows shared by the overlay pages: the name at the top, removing it at the bottom, the Window section, rounded corners under Layout, and header and footer,
// each with a switch and its values for the left and the right side in the expanded row.
std::wstring SlotsText(const Slots& metrics) {
    auto side=[](const std::vector<int>& ids) {
        std::wstring text; for(int id:ids) text+=(text.empty()?L"":L", ")+std::wstring(MetricTitles[id]);
        return text.empty()?std::wstring(L"\u2014"):text;
    };
    return L"Left: "+side(metrics.left)+L"  \u00B7  Right: "+side(metrics.right);
}
RowList::Row RoundedRow(const Overlay& o) {
    RowList::Row row; row.title=L"Rounded corners"; row.detail=L"Off: square corners."; row.toggle=o.place.rounded?1:0; return row;
}
void SetRounded(Overlay& o,bool on) { o.place.rounded=on; Fit(o); }
// Where an overlay shows, first on every overlay page, and its Window section right under it: name, size, opacity,
// anchor corner, updates and OBS's alpha. A page lists these rows under its own key with the WindowItem as id; the
// name row expands to its edit field. Size and opacity are sliders, a few values are chosen in the row, and the
// others' buttons show their value.
enum WindowItem { WindowName, WindowSize, WindowOpacity, WindowBackground, WindowCorner, WindowRate, WindowObs, WindowShows, WindowRemove, WindowFont };
constexpr int WindowNameEditId=180, WindowNameHeight=48;
const wchar_t* OverlayCorners[]={L"Top left",L"Top right",L"Bottom left",L"Bottom right"};
int CornerIndex(const Placement& place) { return (place.growLeft?1:0)+(place.growUp?2:0); }
// A value on a button that opens a menu of the others.
std::wstring MenuButton(const std::wstring& value) { return value+L"  ▾"; }
// Off, your screen, OBS, or both: a bit for each, as the choices stand.
RowList::Row ShowsRow(const Overlay& o) {
    RowList::Row row; row.title=L"Output"; row.choices={L"Off",L"Screen",L"OBS",L"Both"}; row.choice=(o.place.enabled?1:0)+(o.place.spout?2:0);
    const auto sender=L"“"+Wide(SpoutSenderName(o))+L"”";
    row.detail=row.choice==0?L"Neither on your screen nor in OBS":(row.choice==1?L"Your screen":(row.choice==2?L"OBS only, as Spout2 source "+sender:L"Your screen, and OBS as Spout2 source "+sender));
    return row;
}
// The name, first on the page, above Output; its arrow expands it to the edit field.
RowList::Row OverlayNameRow(const Overlay& o,bool open) {
    RowList::Row row; row.title=L"Name"; row.detail=Name(o)+(o.customName.empty()?L"":L"  \u00B7  "+std::wstring(Titles[o.kind]));
    row.iconButtons={open?Glyph::Collapse:Glyph::Expand}; row.expandHeight=open?WindowNameHeight:0;
    return row;
}
// Last on the page, under its own heading.
RowList::Row RemoveOverlayRow() {
    RowList::Row row; row.title=L"Remove overlay"; row.detail=L"With its settings. Add overlay in the list adds a new one."; row.button=L"Remove..."; row.buttonDanger=true; return row;
}
// Asks first. The main window removes it afterwards: its page, which asked, closes with it.
void RemoveOverlayChoice(Overlay& o) {
    const auto question=L"Remove "+Name(o)+L" and its settings?";
    if(MessageBoxW(app.main,question.c_str(),L"RaceMate",MB_OKCANCEL|MB_ICONQUESTION)==IDOK) PostMessageW(app.main,RemoveOverlayMessage,0,reinterpret_cast<LPARAM>(&o));
}
std::vector<std::pair<int,RowList::Row>> WindowRows(const Overlay& o) {
    std::vector<std::pair<int,RowList::Row>> rows;
    auto add=[&](int item,const wchar_t* title,std::wstring detail) { RowList::Row row; row.title=title; row.detail=std::move(detail); rows.emplace_back(item,std::move(row)); return &rows.back().second; };
    auto slider=[](RowList::Row* row,int value,int from,int to) { row->slider=value; row->sliderMin=from; row->sliderMax=to; row->sliderStep=5; row->sliderUnit=L" %"; };
    slider(add(WindowSize,L"Size",L"Scales text and layout together"),o.place.scale,50,150);
    if(o.kind!=StreamCoverKind && o.kind!=SideWarningKind) rows.emplace_back(WindowFont,FontRow(o.place.font,false));
    slider(add(WindowOpacity,L"Opacity",L"Lower lets the game show through"),o.place.opacity,40,100);
    if(o.kind!=IndicatorsKind) add(WindowBackground,L"Fade background only",L"Only the panel fades; text and markings stay fully visible")->toggle=o.place.backgroundOnly?1:0;
    // The Side by Side's bars stay centred on their monitor, so no corner holds them.
    if(o.kind!=SideWarningKind) {
        auto* corner=add(WindowCorner,L"Anchor corner",std::wstring(OverlayCorners[CornerIndex(o.place)])+L"  \u00B7  it grows away from it");
        corner->choices={L"↖",L"↗",L"↙",L"↘"}; corner->choice=CornerIndex(o.place);
    }
    if(o.kind!=IndicatorsKind) {
        auto* rate=add(WindowRate,L"Refresh rate",L"Times a second it redraws; lower uses less CPU");
        for(int n:OverlayRates) rate->choices.push_back(std::to_wstring(n));
        rate->choice=static_cast<int>(std::find(std::begin(OverlayRates),std::end(OverlayRates),o.place.rate)-std::begin(OverlayRates));
    }
    // Straight alpha only for OBS's Default mode; while OBS gets nothing, nothing to choose.
    if(o.place.spout) {
        auto* alpha=add(WindowObs,L"OBS alpha",o.place.spoutPremultiplied?L"For OBS's Premultiplied alpha mode":L"For OBS's Default alpha mode");
        alpha->choices={L"Premultiplied",L"Straight"}; alpha->choice=o.place.spoutPremultiplied?0:1;
    }
    return rows;
}
// A Window row's switch, slider, choice or button; choose is the page's menu, picked the choice clicked or the
// slider's value. The name row's arrow is the page's own: it expands it.
template<class Choose> void WindowCommand(Overlay& o,int item,int code,bool on,int picked,Choose choose) {
    if(item==WindowFont && (code==RowList::kButton || code==RowList::kActivated)) {
        const int font=PickFont(o.place.font,false,choose);
        if(font!=o.place.font) { o.place.font=font; SettingChanged(); }
        return;
    }
    if(item==WindowBackground) { if(code==RowList::kToggled) { o.place.backgroundOnly=on; Fit(o); SettingChanged(); } return; }
    if(code==RowList::kChoice) {
        if(item==WindowShows) { o.place.enabled=picked&1; o.place.spout=(picked&2)!=0; if(picked) o.place.lastShows=picked; SettingChanged(); }
        if(item==WindowCorner) SetOverlayCorner(o,picked);
        if(item==WindowObs) { o.place.spoutPremultiplied=picked==0; SettingChanged(); }
        if(item==WindowRate && picked>=0 && picked<static_cast<int>(std::size(OverlayRates))) { o.place.rate=OverlayRates[picked]; o.due=0; Timer(); SettingChanged(); UpdateStatus(); }
        return;
    }
    if(code==RowList::kSlider) {
        if(item==WindowSize) { o.place.scale=picked; Fit(o); SettingChanged(); }
        if(item==WindowOpacity) { o.place.opacity=picked; if(o.place.backgroundOnly) { Fit(o); SettingChanged(); } else { ApplyOpacity(o); Save(); } }
        return;
    }
    if(code!=RowList::kButton) return;
    if(item==WindowRemove) RemoveOverlayChoice(o);
}
void WindowNameEditor(RowEditors& editors,const Overlay& o) {
    editors.Label(L"Name",0,10,84); SendMessageW(editors.Edit(WindowNameEditId,Name(o),88,10,410),EM_SETLIMITTEXT,127,0);
}
// Typed names are kept as typed; leaving the field trims them, and an empty name restores the default.
// True when the page should show the new name.
bool WindowNameCommand(Overlay& o,RowEditors& editors,int code) {
    if(code==EN_CHANGE) { o.customName=editors.Text(WindowNameEditId).substr(0,127); Save(); return false; }
    if(code!=EN_KILLFOCUS) return false;
    o.customName=CustomName(o,o.customName);
    const auto title=Name(o);
    if(o.window) SetWindowTextW(o.window,title.c_str());
    if(o.mirror) SetWindowTextW(o.mirror,title.c_str());
    if(ui.page==Page::Overlay && ui.overlay==&o) SetWindowTextW(ui.title,OverlayTitle(o).c_str());
    if(ui.pane && IsWindowVisible(ui.pane)) SendMessageW(ui.pane,WM_COMMAND,MAKEWPARAM(PageRefreshId,0),0);
    Save(); InvalidateModel(); return true;
}
RowList::Row BandRow(const Overlay& o,bool footer) {
    RowList::Row row; row.title=footer?L"Footer":L"Header";
    row.detail=SlotsText(footer?o.bands.footer.metrics:o.bands.headerMetrics);
    if(const int hidden=o.hiddenValues[footer?1:0]) row.detail=std::to_wstring(hidden)+L" hidden, the overlay is too narrow  \u00B7  "+row.detail;
    row.toggle=(footer?o.bands.footer.enabled:o.bands.header)?1:0;
    return row;
}
void SetBand(Overlay& o,bool footer,bool on) { (footer?o.bands.footer.enabled:o.bands.header)=on; }
// The values of an expanded header or footer row: the left side's list beside the right side's, which fits the
// narrowest window. Each value has a grip to drag it, a combo box and a button to remove it; one more button adds.
constexpr int BandComboId=3000, BandRemoveId=3100, BandGripId=3200, BandAddId=3300, BandEndId=3302, BandSidePitch=268;
constexpr WORD BandPressed=0x7F02; // A posted click: the page replaces the clicked button itself.
static_assert(MaxSideValues<=50);
bool IsBandId(int id) { return id>=BandComboId && id<BandEndId; }
Slots& BandSlots(Overlay& o,bool footer) { return footer?o.bands.footer.metrics:o.bands.headerMetrics; }
int BandEditorHeight(const Overlay& o,bool footer) {
    const Slots& metrics=footer?o.bands.footer.metrics:o.bands.headerMetrics;
    return 74+DragGrip::Pitch*static_cast<int>(std::max(metrics.left.size(),metrics.right.size()));
}
void BandEditors(RowEditors& editors,const Overlay& o,bool footer) {
    const Slots& metrics=footer?o.bands.footer.metrics:o.bands.headerMetrics;
    const std::vector<std::wstring> titles(std::begin(MetricTitles)+1,std::end(MetricTitles)); // Without None: remove it instead.
    const std::array<int,2> counts{static_cast<int>(metrics.left.size()),static_cast<int>(metrics.right.size())};
    for(int side=0;side<2;++side) {
        const auto& ids=side?metrics.right:metrics.left; const int x=side*BandSidePitch;
        editors.Label(side?L"Right side":L"Left side",x,6,200);
        for(int i=0;i<counts[side];++i) {
            const int y=34+i*DragGrip::Pitch, slot=side*50+i;
            editors.Grip(BandGripId+slot,L"Move "+std::wstring(MetricTitles[ids[i]]),side,i,counts,BandSidePitch,x,y);
            const HWND choice=editors.Combo(BandComboId+slot,titles,ids[i]-1,x+24,y,188);
            editors.SquareButton(BandRemoveId+slot,L"\u2715",choice,x+216,y);
        }
        if(counts[side]<MaxSideValues) editors.Button(BandAddId+side,L"Add value",x+24,34+counts[side]*DragGrip::Pitch,100);
    }
}
// Value: another value in place. Layout: added, removed or moved; the page builds its controls anew and gives `focus` the focus.
enum class BandChange { None, Value, Layout };
BandChange BandCommand(RowEditors& editors,Overlay& o,bool footer,int id,int code,LPARAM target,HWND page,int& focus) {
    Slots& metrics=BandSlots(o,footer);
    if(code==BN_CLICKED && id>=BandRemoveId && (id<BandGripId || id>=BandAddId)) { PostMessageW(page,WM_COMMAND,MAKEWPARAM(id,BandPressed),0); return BandChange::None; }
    if(id>=BandAddId) {
        const int side=id-BandAddId; auto& ids=side?metrics.right:metrics.left;
        if(code!=BandPressed || static_cast<int>(ids.size())>=MaxSideValues) return BandChange::None;
        // The first value neither side shows yet.
        int next=TrackMetric;
        for(int metric=NoMetric+1;metric<MetricCount;++metric)
            if(std::find(metrics.left.begin(),metrics.left.end(),metric)==metrics.left.end() && std::find(metrics.right.begin(),metrics.right.end(),metric)==metrics.right.end()) { next=metric; break; }
        ids.push_back(next); focus=BandComboId+side*50+static_cast<int>(ids.size())-1; return BandChange::Layout;
    }
    const int slot=(id-BandComboId)%100, side=slot/50, index=slot%50; auto& ids=side?metrics.right:metrics.left;
    if(index>=static_cast<int>(ids.size())) return BandChange::None;
    if(id<BandRemoveId) {
        if(code!=CBN_SELCHANGE || editors.Selection(id)<0) return BandChange::None;
        ids[index]=std::clamp(editors.Selection(id)+1,NoMetric+1,MetricCount-1); return BandChange::Value;
    }
    if(id<BandGripId) {
        if(code!=BandPressed) return BandChange::None;
        ids.erase(ids.begin()+index);
        focus=ids.empty()?BandAddId+side:BandRemoveId+side*50+std::min(index,static_cast<int>(ids.size())-1); return BandChange::Layout;
    }
    if(code!=DragGrip::kMoved) return BandChange::None;
    const int toSide=target>=100?1:0; int to=static_cast<int>(target%100); auto& other=toSide?metrics.right:metrics.left;
    if(toSide!=side && static_cast<int>(other.size())>=MaxSideValues) return BandChange::None;
    const int metric=ids[index]; ids.erase(ids.begin()+index);
    if(toSide==side && to>index) --to;
    to=std::clamp(to,0,static_cast<int>(other.size())); other.insert(other.begin()+to,metric);
    focus=BandGripId+toSide*50+to; return BandChange::Layout;
}
