// Render checks and regression diagnostics; excluded from the production build.
// Both tables' settings, saved and restored around checks that change many of them.
struct TableSnapshot { TableSettings table; Bands bands; };
std::array<TableSnapshot,2> Tables() { return {TableSnapshot{First(RelativeKind).table,First(RelativeKind).bands},TableSnapshot{First(StandingsKind).table,First(StandingsKind).bands}}; }
void RestoreTables(const std::array<TableSnapshot,2>& tables) { for(int kind:{RelativeKind,StandingsKind}) { First(kind).table=tables[kind].table; First(kind).bands=tables[kind].bands; } }
bool Export(HWND window,const std::wstring& path,bool transparentChecker=false) {
    RECT r{}; GetClientRect(window,&r); const int w=r.right,h=r.bottom;
    BITMAPINFO info{}; info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); info.bmiHeader.biWidth=w; info.bmiHeader.biHeight=-h;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32; info.bmiHeader.biCompression=BI_RGB;
    HDC screen=GetDC(window),dc=CreateCompatibleDC(screen); void* bits=nullptr;
    HBITMAP bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0); auto old=SelectObject(dc,bitmap);
    if(window==app.main || window==raceControl.window) {
        // Let the freshly shown window and its custom controls paint before capturing it.
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
        for(int pass=0;pass<5;++pass) { MSG message{}; while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&message); Sleep(20); }
        PrintWindow(window,dc,PW_RENDERFULLCONTENT);
    }
    else if(UiTheme::IsClass(window,L"#32770")) {
        // WM_PRINT positions the dialog's children relative to its outer frame.
        RECT outer{}; POINT client{}; GetWindowRect(window,&outer); ClientToScreen(window,&client);
        FillRect(dc,&r,UiTheme::BackgroundBrush());
        const int saved=SaveDC(dc);
        SetViewportOrgEx(dc,outer.left-client.x,outer.top-client.y,nullptr);
        SendMessageW(window,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
        RestoreDC(dc,saved);
    }
    else SendMessageW(window,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    GdiFlush(); // Complete batched text and child controls before reading DIB memory.
    if(transparentChecker) {
        auto* pixels=static_cast<uint32_t*>(bits);
        // Premultiplied pixels over a checkerboard, as the desktop would show them.
        for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
            const uint32_t p=pixels[y*w+x], keep=255-(p>>24), back=((x/18+y/18)%2)?0x303840u:0x46515cu;
            uint32_t out=0; for(int shift:{0,8,16}) out|=std::min(255u,((p>>shift)&255)+((back>>shift)&255)*keep/255)<<shift;
            pixels[y*w+x]=out;
        }
    }
    BITMAPFILEHEADER file{}; file.bfType=0x4d42; file.bfOffBits=sizeof(file)+sizeof(info.bmiHeader); file.bfSize=file.bfOffBits+w*h*4;
    std::ofstream out(path,std::ios::binary); out.write(reinterpret_cast<char*>(&file),sizeof(file)); out.write(reinterpret_cast<char*>(&info.bmiHeader),sizeof(info.bmiHeader)); out.write(static_cast<char*>(bits),static_cast<std::streamsize>(w)*h*4);
    SelectObject(dc,old); DeleteObject(bitmap); DeleteDC(dc); ReleaseDC(window,screen); return out.good();
}
// A DPI change rebuilds fonts and the current page in place.
bool MainDpiDiagnostics(std::ostream& report) {
    bool ok=true;
    OpenOverlay(First(RelativeKind));
    for(UINT target:{96u,192u,GetDpiForWindow(app.main)}) {
        RECT bounds{}; GetWindowRect(app.main,&bounds);
        SendMessageW(app.main,WM_DPICHANGED,MAKEWPARAM(target,target),reinterpret_cast<LPARAM>(&bounds));
        const bool same=ui.page==Page::Overlay && ui.overlay==&First(RelativeKind) && ui.host.Content()!=nullptr && ui.text!=nullptr;
        report<<"DPI "<<target<<": page kept="<<same<<"\n"; ok=same && ok;
    }
    ShowPage(Page::Overlays);
    return ok;
}

#include "SectorDiagnostics.inc"
// Messages for a while, timers included, as the running app handles them.
void PumpFor(int ms) { const ULONGLONG end=GetTickCount64()+ms; MSG m{}; while(GetTickCount64()<end) { while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(5); } }
// The desktop's pixels in a rectangle, layered windows included.
std::vector<std::uint32_t> GrabScreen(const RECT& r) {
    const int w=r.right-r.left,h=r.bottom-r.top; std::vector<std::uint32_t> pixels(static_cast<size_t>(std::max(0,w))*std::max(0,h));
    if(pixels.empty()) return pixels;
    // Finish the desktop composition after a window is shown/hidden before comparing its pixels.
    using Flush=HRESULT(WINAPI*)();
    static const auto flush=reinterpret_cast<Flush>(GetProcAddress(LoadLibraryW(L"dwmapi.dll"),"DwmFlush"));
    GdiFlush();
    if(flush) flush();
    HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen); BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB}; void* bits=nullptr;
    HBITMAP bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0); const auto old=SelectObject(dc,bitmap);
    BitBlt(dc,0,0,w,h,screen,r.left,r.top,SRCCOPY|CAPTUREBLT); GdiFlush(); std::memcpy(pixels.data(),bits,pixels.size()*4);
    SelectObject(dc,old); DeleteObject(bitmap); DeleteDC(dc); ReleaseDC(nullptr,screen); return pixels;
}
// With its page open, the overlay is seen on the desktop: at least a tenth of its pixels differ from the same place
// once the page is closed again. Closes the page.
bool SeenOnScreen(const Overlay& o,std::ostream& report,const char* how) {
    RECT r{}; if(o.window) GetWindowRect(o.window,&r);
    InflateRect(&r,-4,-4); const auto with=GrabScreen(r);
    ShowPage(Page::Overlays); PumpFor(250);
    const auto without=GrabScreen(r); size_t changed=0;
    for(size_t i=0;i<with.size() && i<without.size();++i) changed+=((with[i]^without[i])&0xffffffu)!=0;
    const bool seen=!with.empty() && changed*10>=with.size();
    report<<"  "<<how<<", "<<o.kind<<" "<<o.number<<" (layout "<<o.layout<<"): "<<changed<<" of "<<with.size()<<" pixels changed: "<<(seen?"seen":"NOT SEEN")<<"\n";
    return seen;
}
// --verify-editor: the same with a copy of real settings in build/qa/editor-settings.ini, nothing live and no preview:
// each overlay's Settings button pressed once, as after starting RaceMate. Writes build/qa/editor-check.txt.
int RunEditorCheck() {
    std::ofstream report("build/qa/editor-check.txt"); bool ok=true;
    app.preview=false; ShowWindow(app.main,SW_SHOWNORMAL); Tick(); PumpFor(500);
    for(const auto& l:app.layouts) {
        app.openLayoutGroups={l.id}; ShowPage(Page::Overlays); PumpFor(300);
        for(auto& o:app.overlays) if(o.layout==l.id && o.kind!=SideWarningKind) {
            bool pressed=false;
            if(const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr)) {
                auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA));
                for(int i=0;i<static_cast<int>(rows->Rows().size()) && !pressed;++i) if(rows->Rows()[i].button==L"Settings" && rows->Rows()[i].title==Name(o)) { rows->ScrollIntoView(i); rows->PressButton(i); pressed=true; }
            }
            if(!pressed) { report<<"  no Settings button for "<<o.kind<<" "<<o.number<<"\n"; ok=false; continue; }
            PumpFor(1200); ok=SeenOnScreen(o,report,"first opening") && ok;
        }
    }
    report<<"Each overlay's page shows it on the screen: "<<(ok?"PASS":"FAIL")<<"\n";
    return ok?0:2;
}
bool FontDiagnostics(std::ostream& report) {
    auto& laps=First(LapTimesKind); auto& standings=First(StandingsKind);
    const auto oldLaps=laps.place,oldTable=standings.place;
    const int original=app.defaultFont;
    laps.place.font=-1; laps.place.enabled=standings.place.enabled=true;
    standings.place.font=overlayFonts->Id(L"Tahoma");
    bool ok=true;
    int number=0;
    for(const auto name:RecommendedFonts) {
        app.defaultFont=overlayFonts->Id(name); UpdateOverlays();
        const auto& face=overlayFonts->faces[app.defaultFont];
        wchar_t actual[LF_FACESIZE]{};
        const auto old=SelectObject(laps.dc,laps.fonts[Regular]);
        GetTextFaceW(laps.dc,LF_FACESIZE,actual); SelectObject(laps.dc,old);
        const bool changed=face.available && face.family && !_wcsicmp(actual,name) &&
            laps.bufferFont==app.defaultFont && standings.bufferFont==standings.place.font;
        if(!changed) report<<"  Font "<<number<<" unavailable or stale, selected "<<laps.bufferFont<<", expected "<<app.defaultFont<<"\n";
        ok=changed && Export(laps.window,L"build\\qa\\font-"+std::to_wstring(number++)+L".bmp") && ok;
    }
    // Choose a locally installed family beyond the short list. Exercise a
    // no-match search and the disabled confirmation button as well.
    FontPicker picker; picker.selected=L"Segoe UI";
    HWND dialog=CreateDialogParamW(app.instance,MAKEINTRESOURCEW(230),app.main,FontPicker::Dialog,reinterpret_cast<LPARAM>(&picker));
    if(dialog) {
        ShowWindow(dialog,SW_SHOWNOACTIVATE);
        SetDlgItemTextW(dialog,231,L"_no_such_family_");
        ok=!picker.usable && !IsWindowEnabled(GetDlgItem(dialog,IDOK)) && ok;
        SetDlgItemTextW(dialog,231,L"verdana");
        ok=picker.usable && picker.selected==L"Verdana" && IsWindowEnabled(GetDlgItem(dialog,IDOK)) && ok;
        if(picker.usable) standings.place.font=overlayFonts->Id(picker.selected.c_str());
        SetDlgItemTextW(dialog,231,L"");
        RedrawWindow(dialog,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
        PumpFor(150);
        ok=Export(dialog,L"build\\qa\\font-picker.bmp") && ok;
        DestroyWindow(dialog);
    } else ok=false;
    Save(); standings.place.font=-1; app.defaultFont=0; Load(); UpdateOverlays();
    ok=overlayFonts->faces[app.defaultFont].name==L"Barlow Condensed" && laps.place.font<0 &&
        standings.place.font>=0 && overlayFonts->faces[standings.place.font].name==L"Verdana" &&
        ColumnWidth(standings,BestColumn)>=overlayFonts->faces[standings.place.font].widths.time &&
        ColumnWidth(standings,GapColumn)>=overlayFonts->faces[standings.place.font].widths.leader && ok;
    ok=Export(standings.window,L"build\\qa\\font-standings.bmp") && ok;
    standings.place.font=overlayFonts->Id(L"RaceMate absent font");
    Save(); Load(); UpdateOverlays();
    ok=standings.bufferFont==0 && standings.place.font>=0 &&
        overlayFonts->faces[standings.place.font].name==L"RaceMate absent font" && ok;
    WindowCommand(standings,WindowFont,RowList::kButton,false,-1,[](const auto&,int){return 0;});
    ok=standings.place.font==-1 && standings.bufferFont==app.defaultFont && ok;
    app.defaultFont=original; laps.place=oldLaps; standings.place=oldTable; Save(); UpdateOverlays();
    report<<"Overlay fonts, private faces, search, preview, inheritance, persistence and fallback: "<<(ok?"PASS":"FAIL")<<"\n";
    return ok;
}
// Options of rows: checkboxes below each other, starting below the title; Top speed of the last lap, the session or both.
bool OptionDiagnostics(std::ostream& report) {
    bool ok=true; auto step=[&](int number,bool passed) { if(!passed) { ok=false; report<<"  row options: step "<<number<<"\n"; } };
    auto& o=First(StandingsKind); const auto saved=o.table; const auto place=o.place; const auto section=Section(o);
    app.savedSettings.clear(); Save(); // The run has switched every overlay on in memory only; Load below must find them so.
    // Files from before hold the session's switch alone.
    WritePrivateProfileStringW(section.c_str(),L"TopSpeedLap",nullptr,app.config.c_str()); WritePrivateProfileStringW(section.c_str(),L"TopSpeedSession",L"1",app.config.c_str());
    Load(); step(1,!o.table.topSpeedLap && o.table.topSpeedSession);
    WritePrivateProfileStringW(section.c_str(),L"TopSpeedSession",L"0",app.config.c_str()); Load(); step(2,o.table.topSpeedLap && !o.table.topSpeedSession);
    app.savedSettings.clear(); o.place.enabled=true; o.table.extraColumns[TopSpeedColumn-BrandColumn]=true; SettingChanged();
    const int single=ColumnWidth(o,TopSpeedColumn);
    auto open=[&](Overlay& of,const wchar_t* title,int checks,const wchar_t* file) {
        OpenOverlay(of);
        const HWND window=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr); auto* list=reinterpret_cast<RowList*>(GetWindowLongPtrW(window,GWLP_USERDATA)); int row=-1;
        for(size_t i=0;i<list->Rows().size();++i) if(list->Rows()[i].title==title) row=static_cast<int>(i);
        if(row<0) { step(3,false); return window; }
        list->PressIconButton(row,0); list->ScrollIntoView(row);
        // One below the other, all at the same left edge, inside the open row.
        const RECT area=list->ExpansionRect(row); std::vector<RECT> boxes;
        for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) if(IsWindowVisible(child)) { RECT r{}; GetWindowRect(child,&r); MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2); boxes.push_back(r); }
        std::sort(boxes.begin(),boxes.end(),[](const RECT& a,const RECT& b){ return a.top<b.top; });
        bool stacked=static_cast<int>(boxes.size())==checks;
        for(size_t i=0;i<boxes.size();++i) stacked=boxes[i].left==area.left && boxes[i].bottom<=area.bottom+MulDiv(10,GetDpiForWindow(window),96) && (!i || boxes[i].top>=boxes[i-1].bottom) && stacked;
        step(4,stacked); step(5,Export(app.main,file)); return window;
    };
    const HWND list=open(o,L"Top speed",2,L"build\\qa\\options-top-speed.bmp");
    SendMessageW(GetDlgItem(list,223),BM_CLICK,0,0); step(6,o.table.topSpeedLap && o.table.topSpeedSession && ColumnWidth(o,TopSpeedColumn)==2*single);
    const auto draws=[&](double speed) { const auto text=std::to_wstring(std::lround(speed*3.6)); return std::any_of(o.scene.begin(),o.scene.end(),[&](const DrawCommand& c){ return c.text==text; }); };
    const auto& car=app.frame.cars[app.frame.player]; step(7,draws(car.lapTopSpeed) && draws(car.sessionTopSpeed));
    step(8,Export(o.window,L"build\\qa\\top-speed-both.bmp"));
    o.table.columnHeaders=true; SettingChanged(); step(9,Export(o.window,L"build\\qa\\top-speed-both-headings.bmp"));
    app.savedSettings.clear(); Save(); Load(); step(10,o.table.topSpeedLap && o.table.topSpeedSession);
    open(o,L"Status badges",5,L"build\\qa\\options-badges.bmp");
    open(First(FuelKind),FuelModules[FiguresModule].title,FuelMetricCount,L"build\\qa\\options-fuel.bmp");
    o.table=saved; o.place=place; SettingChanged(); ShowPage(Page::Overlays);
    report<<"Row options below each other and below the title; top speed of the last lap, the session or both: "<<(ok?"PASS":"FAIL")<<"\n";
    return ok;
}
// Alternating rows of every list: one switch and one contrast in Settings; off looks as before, with the quieter own row.
bool RowShadeDiagnostics(std::ostream& report) {
    bool ok=true; auto step=[&](int number,bool passed) { if(!passed) { ok=false; report<<"  alternating rows: step "<<number<<"\n"; } };
    const auto fills=[](const Overlay& of,COLORREF color) { return std::count_if(of.scene.begin(),of.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Fill && c.color==color; }); };
    const std::array<int,3> kinds{RelativeKind,StandingsKind,LapTimesKind}; std::array<bool,3> enabled{};
    for(int i=0;i<3;++i) { enabled[i]=First(kinds[i]).place.enabled; First(kinds[i]).place.enabled=true; }
    ShowPage(Page::Settings);
    const HWND window=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr); auto* list=reinterpret_cast<RowList*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    int toggle=-1,contrast=-1; for(size_t i=0;i<list->Rows().size();++i) { if(list->Rows()[i].title==L"Alternating rows") toggle=static_cast<int>(i); if(list->Rows()[i].title==L"Contrast of alternating rows") contrast=static_cast<int>(i); }
    step(1,toggle>=0 && contrast==toggle+1 && app.alternateRows && app.rowContrast==100 && AlternateRowInk()==RGB(27,31,36)); if(toggle<0 || contrast<0) return false;
    for(int percent:{20,100,300}) {
        list->SlideTo(contrast,percent); UpdateOverlays(); step(2,app.rowContrast==percent);
        for(int kind:kinds) { const auto& o=First(kind); step(3,fills(o,AlternateRowInk())>0 && (kind==LapTimesKind || (fills(o,Ink::OwnRowStrong)==1 && !fills(o,Ink::OwnRow)))); }
        step(4,Export(First(RelativeKind).window,L"build\\qa\\row-contrast-"+std::to_wstring(percent)+L".bmp"));
    }
    app.savedSettings.clear(); Save(); app.rowContrast=100; Load(); step(5,app.rowContrast==300 && app.alternateRows);
    list->ScrollIntoView(contrast); step(6,Export(app.main,L"build\\qa\\settings-alternating-rows.bmp"));
    // A click on the switch.
    const RECT box=list->ToggleRect(toggle); const LPARAM at=MAKELPARAM((box.left+box.right)/2,(box.top+box.bottom)/2);
    SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,at); SendMessageW(window,WM_LBUTTONUP,0,at); UpdateOverlays();
    step(7,!app.alternateRows && list->Rows()[contrast].muted);
    for(int kind:kinds) { const auto& o=First(kind); step(8,!fills(o,AlternateRowInk()) && !fills(o,Ink::OwnRowStrong) && (kind==LapTimesKind || fills(o,Ink::OwnRow)==1)); }
    app.alternateRows=true; Load(); step(9,!app.alternateRows);
    app.alternateRows=true; app.rowContrast=100; for(int i=0;i<3;++i) First(kinds[i]).place.enabled=enabled[i];
    SettingChanged(); ShowPage(Page::Overlays);
    report<<"Alternating rows: switch and contrast in Settings for Relative, Standings and Lap Times, stored, off as before: "<<(ok?"PASS":"FAIL")<<"\n"; return ok;
}
int RunDiagnostics(bool fontsOnly=false,bool optionsOnly=false) {
    // ok: the checks since the last one that reported it; allOk: every check. Each report line is its own verdict.
    bool allOk=true;
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY),&monitor);
    std::ofstream report("build/qa/controls.txt");
    // The overlay list as built at startup: one row per overlay, each with its own title.
    bool startupOk=false;
    if(const HWND list=ui.pane?FindWindowExW(ui.pane,nullptr,L"LaunchMateRowList",nullptr):nullptr) {
        auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA));
        auto titles=[&]{ std::vector<std::wstring> found; for(const auto& row:rows->Rows()) if(row.toggle>=0) found.push_back(row.title); return found; };
        const auto shown=titles();
        startupOk=shown.size()>=OverlayCount; for(int kind=0;kind<OverlayCount && startupOk;++kind) startupOk=shown[kind]==Titles[kind];
    }
    report<<"Overlay list at startup shows every overlay by its own name: "<<(startupOk?"PASS":"FAIL")<<"\n"; allOk=(startupOk) && allOk;
    app.preview=true; app.edit=false; PreviewData(0); UpdateStatus(); RefreshPage();
    SetWindowPos(app.main,nullptr,-30000,-30000,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    ShowWindow(app.main,SW_SHOWNOACTIVATE); UpdateWindow(app.main);
    if(fontsOnly) return FontDiagnostics(report)?0:2;
    if(optionsOnly) { const bool options=OptionDiagnostics(report); return RowShadeDiagnostics(report) && options?0:2; }
    allOk=OptionDiagnostics(report) && allOk;
    allOk=RowShadeDiagnostics(report) && allOk;
    bool ok=Export(app.main,L"build\\qa\\main-overlays.bmp");
    bool sectorChecked=false;
    {
        auto& o=First(TrackMapKind); const auto settings=o.map; const auto savedSession=app.session; const auto savedFrame=app.frame;
        bool mapOk=true, exercised=false;
        for(int id:{353,166,168}) {
            const auto cache=TrackMapCache(); std::error_code error;
            if(!std::filesystem::exists(cache/std::to_wstring(id)/L"source.txt",error)) continue;
            exercised=true;
            const std::atomic_bool cancelled=false;
            const bool haveTurns=std::filesystem::exists(cache/std::to_wstring(id)/L"turns.svg",error);
            const auto name=id==353?"limerock 2019 gp":(id==168?"suzuka grandprix":"okayama full");
            auto loaded=trackmap::Load(*trackmap::FindSource(id,name),cache,cancelled,haveTurns);
            mapOk=loaded.fromCache && loaded.map && loaded.map.geometry.direction!=0 && mapOk;
            if(!loaded.map) continue;
            app.preview=false; app.session.trackId=id; app.session.trackName=name;
            app.session.track=id==353?"Lime Rock Park":(id==168?"Suzuka International Racing Course":"Okayama International Circuit"); app.session.trackConfig=id==166?"Full Course":"Grand Prix";
            if(id==168) mapOk=loaded.map.geometry.bridged && loaded.map.geometry.length>4500 && loaded.map.geometry.length<5000 && mapOk;
            for(const auto& d:app.session.drivers) app.frame.cars[d.index].pct=std::fmod(d.index*.091+.05,1.);
            trackMap.task.Cancel(); trackMap.identity=std::to_string(id)+":"+trackmap::NormalizeName(app.session.trackName); trackMap.id=id;
            trackMap.track=loaded.track; trackMap.geometry=std::move(loaded.map.geometry); trackMap.ready=trackMap.cached=true; ++trackMap.revision;
            o.map={}; UpdateOverlays();
            if(id==353) { allOk=SectorDiagnostics(report) && allOk; sectorChecked=true; }
            const auto bitmap=o.mapBitmap;
            mapOk=bitmap && Export(o.window,L"build\\qa\\trackmap-"+std::to_wstring(id)+L".bmp") && mapOk;
            auto markers=[&] { return std::count_if(o.scene.begin(),o.scene.end(),[](const DrawCommand& c){return c.type==DrawCommand::MapCar;}); };
            const auto all=markers(); o.map.ownClass=true; UpdateOverlays();
            const auto sprites=o.mapMarkers.size();
            app.frame.cars[0].pct+=.001; UpdateOverlays();
            mapOk=markers()<all && o.mapBitmap==bitmap && sprites>0 && o.mapMarkers.size()==sprites && mapOk;
            // Layer visibility must invalidate the static bitmap without changing
            // the prepared route, start/finish alignment or live marker positions.
            auto mapPixels=[&] {
                std::vector<uint32_t> pixels(static_cast<size_t>(o.mapWidth)*o.mapHeight);
                BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),o.mapWidth,-o.mapHeight,1,32,BI_RGB};
                GetDIBits(o.dc,o.mapBitmap,0,o.mapHeight,pixels.data(),&info,DIB_RGB_COLORS);
                for(auto& pixel:pixels) pixel&=0xffffff;
                return pixels;
            };
            if(!trackMap.geometry.labels.empty()) {
                const auto basePixels=mapPixels(); const auto routePoint=trackMap.geometry.At(.37);
                o.map.cornerNumbers=true; trackMap.identity+=":labels"; UpdateOverlays();
                mapOk=basePixels!=mapPixels() && (o.mapStyle&8)!=0 && mapOk;
                mapOk=Export(o.window,L"build\\qa\\trackmap-corner-numbers-"+std::to_wstring(id)+L".bmp") && mapOk;
                o.map.cornerNames=true; o.map.labelScale=125; Save(); Load(); UpdateOverlays();
                mapOk=o.map.cornerNumbers && o.map.cornerNames && o.map.labelScale==125 && o.map.labelContrast && trackMap.geometry.At(.37).x==routePoint.x && mapOk;
                mapOk=Export(o.window,L"build\\qa\\trackmap-corner-labels-"+std::to_wstring(id)+L".bmp") && mapOk;
                const auto labeledBitmap=o.mapBitmap; app.frame.cars[0].pct+=.001; UpdateOverlays();
                mapOk=o.mapBitmap==labeledBitmap && mapOk;
                o.map.background=false; UpdateOverlays();
                mapOk=Export(o.window,L"build\\qa\\trackmap-corner-transparent-"+std::to_wstring(id)+L".bmp",true) && mapOk;
                OpenOverlay(o);
                if(const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr)) {
                    auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA));
                    for(size_t row=0;row<rows->Rows().size();++row) if(rows->Rows()[row].title==L"Label size") {
                        rows->ScrollIntoView(static_cast<int>(row));
                        mapOk=rows->Rows()[row].sliderMin==75 && rows->Rows()[row].sliderMax==200 && mapOk;
                        rows->SlideTo(static_cast<int>(row),150);
                        mapOk=o.map.labelScale==150 && mapOk;
                        mapOk=Export(app.main,L"build\\qa\\trackmap-corner-settings.bmp") && mapOk;
                        break;
                    }
                } else mapOk=false;
                ShowPage(Page::Overlays);
                o.map.cornerNumbers=o.map.cornerNames=false; o.map.labelScale=100; o.map.background=true;
                UpdateOverlays(); mapOk=trackMap.ready && !trackMap.task.Running() && mapOk;
                o.map.cornerNames=true; UpdateOverlays();
                mapOk=trackMap.ready && !trackMap.task.Running() && mapOk;
                o.map.cornerNames=false; UpdateOverlays();
            }
            const auto start=trackMap.geometry.At(0); const auto revision=trackMap.revision; const auto withLayers=mapPixels();
            o.map.pitLane=false; UpdateOverlays(); const auto withoutPit=mapPixels();
            mapOk=(trackMap.geometry.pit.shapes.empty() || withLayers!=withoutPit) && mapOk;
            o.map.startFinish=false; UpdateOverlays();
            mapOk=withoutPit!=mapPixels() && trackMap.revision==revision && trackMap.geometry.At(0).x==start.x && trackMap.geometry.At(0).y==start.y && mapOk;
            o.map.background=false; Save(); Load(); UpdateOverlays();
            COLORREF key=0; BYTE alpha=0; DWORD flags=0;
            // Per-pixel alpha: an empty corner is fully transparent, the window takes its content from the buffer.
            mapOk=!o.map.background && !o.map.pitLane && !o.map.startFinish && o.layeredAlpha && o.pixels && (o.pixels[0]>>24)==0
                && !GetLayeredWindowAttributes(o.window,&key,&alpha,&flags) && BaseHeight(o)==240
                && !ShowOverlayHeader(o) && FooterHeight(o)==0 && std::none_of(o.scene.begin(),o.scene.end(),[](const DrawCommand& c){return c.type==DrawCommand::Outline;}) && mapOk;
            mapOk=Export(o.window,L"build\\qa\\trackmap-transparent-"+std::to_wstring(id)+L".bmp",true) && mapOk;
            o.map.background=true; UpdateOverlays();
            GetLayeredWindowAttributes(o.window,&key,&alpha,&flags);
            mapOk=!o.layeredAlpha && (flags&LWA_ALPHA) && !(flags&LWA_COLORKEY) && ShowOverlayHeader(o)==o.bands.header && mapOk;
            o.map.numbers=false; o.map.pit=false; o.map.details=false; Save(); Load(); UpdateOverlays();
            mapOk=!o.map.numbers && o.map.ownClass && !o.map.pit && !o.map.details && Export(o.window,L"build\\qa\\trackmap-dots-"+std::to_wstring(id)+L".bmp") && mapOk;
        }
        app.preview=false; app.session.trackId=999999; app.session.trackName="unknown layout"; UpdateOverlays();
        mapOk=!trackMap.ready && !trackMap.task.Running() && std::none_of(o.scene.begin(),o.scene.end(),[](const DrawCommand& c){return c.type==DrawCommand::Map;}) && mapOk;
        o.map=settings; app.preview=true; app.session=savedSession; app.frame=savedFrame; RetryTrackMap(); UpdateOverlays(); Save();
        OpenOverlay(o); mapOk=Export(app.main,L"build\\qa\\trackmap-settings.bmp") && mapOk;
        report<<"Track map: cached SVGs/markers, class/pit filters, transparent background, optional pit lane/start-finish, corner labels/size editor, persistence and unchanged geometry: "<<(mapOk?(exercised?"PASS":"PASS (no cached real SVGs to render)"):"FAIL")<<"\n";
        ok=mapOk && ok;
        ShowPage(Page::Overlays);
    }
    if(!sectorChecked) allOk=SectorDiagnostics(report) && allOk;
    {
        // --profile: ticks are measured per part and written to profile.txt beside settings.ini.
        bool profileOk=true; auto& map=First(TrackMapKind); const auto placement=map.place; map.place.enabled=true; SettingChanged();
        profiler.on=true; profiler.entries.clear(); profiler.start=GetTickCount64(); profiler.cpuStart=ProcessCpuMicroseconds(); profiler.ticks=0;
        for(int i=0;i<20;++i) { for(auto& o:app.overlays) o.due=0; Tick(); }
        profiler.start=GetTickCount64()-10001; Tick();
        std::ifstream file(std::filesystem::path(app.config).parent_path()/L"profile.txt"); const std::string text((std::istreambuf_iterator<char>(file)),{});
        profileOk=text.find("Process CPU")!=std::string::npos && text.find("tick (everything below)")!=std::string::npos
            && text.find("overlay Track Map: update")!=std::string::npos && text.find("session YAML parsing")!=std::string::npos && profileOk;
        profiler.on=false; profiler.entries.clear(); map.place=placement; SettingChanged();
        report<<"Profile: parts measured and written every 10 s: "<<(profileOk?"PASS":"FAIL")<<"\n"; allOk=profileOk && allOk;
        if(!profileOk) report<<text;
    }
    {
        // Pit exit in the preview: 22 s lane loss plus 20 s service; metric, Fuel module and the ring on the track map.
        bool pitOk=true; InvalidateModel();
        const auto& rejoin=PitExit(); const std::wstring position=L"P"+std::to_wstring(rejoin.classPosition);
        pitOk=rejoin.valid && rejoin.loss==42 && rejoin.classPosition>=1 && FooterValue(PitExitMetric)==L"Pit exit "+position+L" · 42 s" && pitOk;
        auto& fuel=First(FuelKind); const auto fuelSettings=fuel.fuel;
        fuel.fuel.display[PitExitModule]=true; SettingChanged();
        pitOk=std::any_of(fuel.scene.begin(),fuel.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Text && c.text==position; }) && Export(fuel.window,L"build\\qa\\fuel-pit-exit.bmp") && pitOk;
        fuel.fuel=fuelSettings; SettingChanged();
        auto& map=First(TrackMapKind); const auto placement=map.place; map.place.enabled=true; SettingChanged();
        if(trackMap.ready) pitOk=std::any_of(map.scene.begin(),map.scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::MapCar && c.color==Ink::Accent; }) && Export(map.window,L"build\\qa\\trackmap-pit-exit.bmp") && pitOk;
        // Exercise both label modes, with the original race-order checks in full-label mode.
        const bool savedReduce=map.map.reduceLabels;
        map.map.layout=LineLayout; map.map.reduceLabels=true; Fit(map); SettingChanged();
        auto countLabels=[&] { return std::count_if(map.scene.begin(),map.scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::MapLabel; }); };
        const auto reduced=countLabels();
        map.map.reduceLabels=false; SettingChanged();
        pitOk=reduced>0 && reduced<=countLabels() && pitOk;
        // Circle and line: no SVG needed, every car placed, the ring included; their own sizes.
        for(int layout:{CircleLayout,LineLayout}) {
            map.map.layout=layout; Fit(map); SettingChanged();
            const auto markers=std::count_if(map.scene.begin(),map.scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::MapCar; });
            pitOk=OverlayWidth(map)==TrackMapWidthOf(map.map) && markers>=static_cast<long long>(app.session.drivers.size()) && std::any_of(map.scene.begin(),map.scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::MapLabel && c.text==L"PIT"; }) && pitOk;
            pitOk=Export(map.window,layout==CircleLayout?L"build\\qa\\trackmap-circle.bmp":L"build\\qa\\trackmap-line.bmp") && pitOk;
            // Your car is drawn last, marker then number, above every other car and number.
            std::vector<const DrawCommand*> drawn; for(const auto& c:map.scene) if(c.type==DrawCommand::MapCar || c.type==DrawCommand::MapLabel) drawn.push_back(&c);
            pitOk=drawn.size()>=2 && drawn.back()->type==DrawCommand::MapLabel && drawn[drawn.size()-2]->type==DrawCommand::MapCar && drawn[drawn.size()-2]->color==Ink::Yellow && pitOk;
            // The other cars from the back to the front, each number right after its own marker, so the leader is on top.
            int previousPosition=MaxCars+2; const DrawCommand* previous=nullptr;
            for(size_t i=0;i+2<drawn.size();++i) if(drawn[i]->type==DrawCommand::MapLabel && drawn[i]->text!=L"PIT") {
                const auto d=std::find_if(app.session.drivers.begin(),app.session.drivers.end(),[&](const Driver& x){ return Wide(x.number)==drawn[i]->text; });
                const int standing=d!=app.session.drivers.end() && app.frame.cars[d->index].position>0?app.frame.cars[d->index].position:MaxCars+1;
                pitOk=standing<=previousPosition && i>0 && drawn[i-1]->type==DrawCommand::MapCar && pitOk;
                previousPosition=standing; previous=drawn[i];
            }
            pitOk=previous!=nullptr && pitOk;
        }
        // Positions instead of car numbers: in class and overall, as the cars stand.
        for(int mode:{1,2}) {
            map.map.markerText=mode; SettingChanged();
            const auto sample=std::find_if(app.session.drivers.begin(),app.session.drivers.end(),[](const Driver& d){ return d.index!=ReferenceCar(app.frame) && app.frame.cars[d.index].position>0 && app.frame.cars[d.index].surface>=0; });
            const int standing=sample==app.session.drivers.end()?-1:(mode==1?app.frame.cars[sample->index].classPosition:app.frame.cars[sample->index].position);
            pitOk=standing>0 && std::any_of(map.scene.begin(),map.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::MapLabel && c.text==std::to_wstring(standing); }) && pitOk;
            pitOk=std::none_of(map.scene.begin(),map.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::MapLabel && c.text==Wide(sample->number) && Wide(sample->number)!=std::to_wstring(standing); }) && pitOk;
        }
        map.map.markerText=0; SettingChanged();
        // Three-digit numbers keep all digits: the label is as wide as the text, centred on the marker.
        {
            const auto savedDrivers=app.session.drivers;
            for(auto& d:app.session.drivers) d.number=std::to_string(100+d.index*11);
            map.map.layout=LineLayout; Fit(map); SettingChanged();
            const auto label=std::find_if(map.scene.begin(),map.scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::MapLabel && c.text.size()==3; });
            pitOk=label!=map.scene.end() && label->r.right-label->r.left>=[&]{ SIZE size{}; SelectObject(map.dc,map.fonts[SmallBold]); GetTextExtentPoint32W(map.dc,label->text.c_str(),3,&size); return static_cast<LONG>(size.cx); }() && Export(map.window,L"build\\qa\\trackmap-three-digits.bmp") && pitOk;
            app.session.drivers=savedDrivers;
        }
        // A car in the pits beside the start straight sits on the drawn pit lane, not on the track.
        map.map.layout=MapLayout; Fit(map); SettingChanged();
        // Circle and line released the SVG map; it loads again from the cache in the background.
        for(int wait=0;wait<300 && !trackMap.ready && trackMap.task.Running();++wait) { Sleep(10); UpdateOverlays(); }
        if(trackMap.ready && !trackMap.geometry.pitPaths.empty()) {
            const auto savedNow=app.now; const auto pitting=std::find_if(app.session.drivers.begin(),app.session.drivers.end(),[](const Driver& d){ return app.frame.cars[d.index].pit; });
            if(pitting!=app.session.drivers.end()) {
                app.frame.cars[pitting->index].pct=.995; InvalidateModel(); UpdateOverlays();
                const double lap=app.frame.cars[pitting->index].pct;
                const auto onPit=trackMap.geometry.PitAt(lap), onTrack=trackMap.geometry.At(lap);
                pitOk=(onPit.x!=onTrack.x || onPit.y!=onTrack.y) && Export(map.window,L"build\\qa\\trackmap-pit-lane.bmp") && pitOk;
                app.now=savedNow; UpdateOverlays();
            }
            // iRacing's background and the other configurations under the track, where the layout has them.
            const int style=MapStyle(map.map);
            map.map.surroundings=map.map.allConfigs=true; SettingChanged();
            pitOk=MapStyle(map.map)!=style && map.mapStyle==MapStyle(map.map) && Export(map.window,L"build\\qa\\trackmap-layers.bmp") && pitOk;
            report<<"  track map layers: background "<<trackMap.geometry.background.shapes.size()<<" shapes, other configurations "<<trackMap.geometry.inactive.shapes.size()<<" shapes\n";
            map.map.surroundings=map.map.allConfigs=false; SettingChanged();
        }
        map.place=placement; map.map.reduceLabels=savedReduce; map.map.layout=MapLayout; Fit(map); SettingChanged();
        // Standings: a faded row of its own at the predicted position, only when switched on.
        auto& standings=First(StandingsKind); const auto table=standings.table;
        const auto withoutExit=Rows(standings);
        pitOk=std::none_of(withoutExit.begin(),withoutExit.end(),[](const Row& r){ return r.pitExit; }) && pitOk;
        standings.table.pitExit=true; SettingChanged();
        const auto withExit=Rows(standings);
        pitOk=std::count_if(withExit.begin(),withExit.end(),[](const Row& r){ return r.pitExit; })==1 && pitOk;
        pitOk=std::any_of(standings.scene.begin(),standings.scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::Fill && c.color==Ink::PitExitRow; }) && Export(standings.window,L"build\\qa\\standings-pit-exit.bmp") && pitOk;
        // Right behind the car just ahead after the stop, even where the usual selection shows only the leader:
        // two cars ahead and two behind the row are added.
        standings.table.standings.separateClasses=true; standings.table.standings.leaders=1; standings.table.standings.ahead=standings.table.standings.behind=0; SettingChanged();
        {
            const auto rows=Rows(standings); const auto row=std::find_if(rows.begin(),rows.end(),[](const Row& r){ return r.pitExit; });
            const auto& r=PitExit();
            if(row!=rows.end()) { auto previous=row; while(previous!=rows.begin() && (previous-1)->player) --previous; pitOk=(r.classAhead<0 || (previous!=rows.begin() && (previous-1)->driver.index==r.classAhead)) && pitOk; }
            else pitOk=false;
            int own=0; for(const auto& x:rows) if(!x.pitExit && x.driver.classId==row->driver.classId && !x.player) ++own;
            // Only the leader would be shown besides you; the cars around the row make it at least three.
            pitOk=own>=3 && pitOk;
            pitOk=Export(standings.window,L"build\\qa\\standings-pit-exit-around.bmp") && pitOk;
        }
        standings.table=table; SettingChanged();
        // Leaving the pits or replays give no estimate.
        app.frame.pit=true; InvalidateModel(); pitOk=!PitExit().valid && FooterValue(PitExitMetric)==L"Pit exit —" && pitOk;
        app.frame.pit=false; InvalidateModel();
        // Settings: lane loss and service times, the service row expanded to its two fields.
        ShowPage(Page::Settings);
        if(const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr)) {
            auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)); int service=-1, lane=-1;
            for(size_t i=0;i<rows->Rows().size();++i) { if(rows->Rows()[i].title==L"Pit lane loss") lane=static_cast<int>(i); if(rows->Rows()[i].title.rfind(L"Service times",0)==0) service=static_cast<int>(i); }
            pitOk=lane>=0 && service>=0 && pitOk;
            if(service>=0) {
                rows->PressIconButton(service,0); rows->ScrollIntoView(service);
                RedrawWindow(app.main,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
                pitOk=Export(app.main,L"build\\qa\\settings-pit-stop.bmp") && pitOk;
                rows->PressIconButton(service,0);
            }
        } else pitOk=false;
        ShowPage(Page::Overlays);
        report<<"Pit exit estimate: metric, Fuel module, track map ring and settings: "<<(pitOk?"PASS":"FAIL")<<"\n"; allOk=pitOk && allOk;
    }
    {
        bool forecastOk=true;
        InvalidateModel(); Plan();
        const auto savedPlan=app.fuelPlan;
        auto& finish=app.fuelPlan.prediction.finish;
        finish.leaderTotalDistance=19.08; finish.finalLapTimeLeft=13;
        forecastOk=LeaderDistanceValue()==L"19.08" && WhiteFlagTimeValue()==L"13 s" && forecastOk;
        // The leader of your class instead of overall: its own projection, and laps fewer than it; unknown stays unknown.
        finish.valid=true; finish.classLeaderTotalDistance=17.5; finish.ownLaps=15; finish.leaderLaps=19; finish.classLeaderLaps=16;
        forecastOk=LeaderDistanceValue(true)==L"17.50" && OwnLapsFewer()==4 && OwnLapsFewer(true)==1 && forecastOk;
        finish.classLeaderLaps=15; forecastOk=OwnLapsFewer(true)==0 && forecastOk;
        finish.classLeaderLaps=-1; finish.classLeaderTotalDistance=-1; forecastOk=OwnLapsFewer(true)==-1 && LeaderDistanceValue(true)==L"—" && forecastOk;
        forecastOk=FooterValue(LapLeaderDistanceMetric)==L"Leader lap 8 / 19.08" && forecastOk;
        const Frame savedFrame=app.frame;
        // The leader's lap whichever car you watch, and not your own.
        app.frame.onTrack=false; app.frame.camera=3; app.frame.cars[0].completed=11; app.frame.cars[3].lap=5;
        forecastOk=FooterValue(LapLeaderDistanceMetric)==L"Leader lap 12 / 19.08" && forecastOk;
        app.frame=savedFrame;
        finish.finalLapTimeLeft=73; forecastOk=WhiteFlagTimeValue()==L"1:13" && forecastOk;
        finish.finalLapTimeLeft=0; forecastOk=WhiteFlagTimeValue()==L"0 s" && forecastOk;
        finish.finalLapTimeLeft=std::numeric_limits<double>::quiet_NaN(); forecastOk=WhiteFlagTimeValue()==L"—" && forecastOk;
        finish.valid=false; forecastOk=LeaderDistanceValue()==L"—" && WhiteFlagTimeValue()==L"—" && forecastOk;
        forecastOk=FooterValue(LapLeaderDistanceMetric)==L"Leader lap 8 / —" && forecastOk;
        app.fuelPlan=savedPlan;
        // One registry and renderer for both bands of every kind, including the Pit Assist.
        for(int kind=0;kind<OverlayCount;++kind) {
            if(NoBands(First(kind))) continue;
            auto& o=First(kind); const Bands bands=o.bands;
            o.bands.header=true; o.bands.footer.enabled=true;
            o.bands.headerMetrics={{LeaderDistanceMetric},{WhiteFlagTimeMetric}};
            o.bands.footer.metrics={{WhiteFlagTimeMetric},{LeaderDistanceMetric}};
            Save(); Load(); UpdateOverlays();
            forecastOk=o.bands.header && o.bands.footer.enabled && o.bands.headerMetrics==Slots{{LeaderDistanceMetric},{WhiteFlagTimeMetric}} && o.bands.footer.metrics==Slots{{WhiteFlagTimeMetric},{LeaderDistanceMetric}} && forecastOk;
            bool leader=false,time=false;
            for(const auto& command:o.scene) { leader=leader || command.text==LeaderDistanceValue(); time=time || command.text==WhiteFlagTimeValue(); }
            forecastOk=leader && time && Export(o.window,L"build\\qa\\forecast-bands-"+std::to_wstring(kind)+L".bmp") && forecastOk;
            OpenOverlay(o);
            const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
            auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA));
            int header=-1; for(size_t i=0;rows && i<rows->Rows().size();++i) if(rows->Rows()[i].title==L"Header") header=static_cast<int>(i);
            if(header<0) forecastOk=false;
            else {
                rows->PressIconButton(header,0);
                int combos=0;
                for(HWND child=GetWindow(list,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
                    wchar_t name[32]{}; GetClassNameW(child,name,32);
                    if(wcscmp(name,L"ComboBox")==0) { ++combos; forecastOk=SendMessageW(child,CB_GETCOUNT,0,0)==MetricCount-1 && forecastOk; }
                }
                forecastOk=combos==2 && forecastOk;
            }
            ShowPage(Page::Overlays); o.bands=bands; Save();
        }
        auto& fuel=First(FuelKind); const FuelSettings settings=fuel.fuel;
        fuel.fuel.strip=false; fuel.fuel.display.fill(false); fuel.fuel.display[LeaderDistanceModule]=fuel.fuel.display[WhiteFlagTimeModule]=true;
        fuel.fuel.order=FuelOrder; Save(); Load(); UpdateOverlays();
        forecastOk=FuelHeight(fuel)==64 && Export(fuel.window,L"build\\qa\\fuel-leader-forecast.bmp") && forecastOk;
        fuel.fuel.strip=true; Save(); Load(); UpdateOverlays();
        forecastOk=FuelStripCount(fuel)==2 && InStrip(FuelKind,LeaderDistanceModule) && InStrip(FuelKind,WhiteFlagTimeModule) && Export(fuel.window,L"build\\qa\\fuel-leader-forecast-strip.bmp") && forecastOk;
        // Your laps and the laps fewer than the leader take a labelled cell each.
        fuel.fuel.display[OwnLapsModule]=true; UpdateOverlays();
        forecastOk=FuelStripCount(fuel)==4 && Export(fuel.window,L"build\\qa\\fuel-own-laps-strip.bmp") && forecastOk;
        // Counted from the leader of your class: the same cells under their own labels, stored with the module switches.
        fuel.fuel.display[ClassLeaderOption]=true; Save(); fuel.fuel.display[ClassLeaderOption]=false; Load(); UpdateOverlays();
        forecastOk=fuel.fuel.display[ClassLeaderOption] && FuelStripCount(fuel)==4 && Export(fuel.window,L"build\\qa\\fuel-class-leader-strip.bmp") && forecastOk;
        forecastOk=std::any_of(fuel.scene.begin(),fuel.scene.end(),[](const DrawCommand& c){ return c.text==L"CLASS P1"; }) && std::any_of(fuel.scene.begin(),fuel.scene.end(),[](const DrawCommand& c){ return c.text==L"VS CLASS P1"; }) && forecastOk;
        fuel.fuel=settings; Save(); UpdateOverlays();
        report<<"Leader forecast precision, final-lap clock, independent Fuel modules and universal header/footer choices: "<<(forecastOk?"PASS":"FAIL")<<"\n"; allOk=forecastOk && allOk;
    }
    {
        const auto savedTables=Tables(); const int savedExtra=app.opponentFuelExtraLaps;
        bool fuelOk=true;
        app.opponentFuelExtraLaps=4; Save(); app.opponentFuelExtraLaps=0; Load();
        fuelOk=app.opponentFuelExtraLaps==4 && fuelOk;
        for(int kind:{RelativeKind,StandingsKind}) {
            auto& o=First(kind); auto& t=o.table;
            // Old saved orders gain the appended column without renumbering existing columns.
            t.columnOrder=DefaultColumns[kind]; t.columnOrder.pop_back(); Save(); Load();
            fuelOk=t.columnOrder==DefaultColumns[kind] && fuelOk;
            SetColumnVisible(o,FuelColumn,false); const int before=OverlayWidth(o);
            SetColumnVisible(o,FuelColumn,true); Save(); Load();
            fuelOk=ColumnVisible(o,FuelColumn) && OverlayWidth(o)==before+ColumnWidth(o,FuelColumn) && fuelOk;
            {
                Row rated; rated.driver.rating=2456; rated.driver.license="A 3.45"; Cell badge{{},Ink::White}; CellRenderers[CombinedRatingColumn](rated,o,badge);
                rated.driver.rating=0; Cell none{{},Ink::White}; CellRenderers[CombinedRatingColumn](rated,o,none);
                fuelOk=badge.text==L"2456" && badge.box==Cell::Filled && badge.boxColor==LicenseFill(rated.driver) && none.text==L"—" && none.box!=Cell::Filled && fuelOk;
                SetColumnVisible(o,CombinedRatingColumn,true); const int wide=OverlayWidth(o); SetColumnVisible(o,CombinedRatingColumn,false);
                fuelOk=wide==OverlayWidth(o)+ColumnWidth(o,CombinedRatingColumn) && fuelOk;
            }
            Row row; row.driver.index=0; Cell end{{},Ink::White}; CellRenderers[FuelColumn](row,o,end);
            row.driver.index=4; Cell save{{},Ink::White}; CellRenderers[FuelColumn](row,o,save);
            row.driver.index=6; Cell unknown{{},Ink::White}; CellRenderers[FuelColumn](row,o,unknown);
            fuelOk=end.text==L"END" && end.box==Cell::Filled && end.boxColor==Ink::Green && save.text==L"SAVE" && save.boxColor==Ink::Yellow && unknown.text.empty() && unknown.box==Cell::Plain && fuelOk;
            t.extraColumns.fill(false); t.extraColumns[FuelColumn-BrandColumn]=true;
            t.driverColumns.fill(false); t.driverColumns[PitStopColumn-LicenseColumn]=true;
            t.columnHeaders=true; t.best=t.last=false; t.interval=kind==StandingsKind;
            t.columnOrder=kind==RelativeKind?std::vector<int>{PositionColumn,NumberColumn,DriverColumn,GapColumn,PitStopColumn,FuelColumn}:
                std::vector<int>{PositionColumn,NumberColumn,DriverColumn,GapColumn,IntervalColumn,BestColumn,LastColumn,PitStopColumn,FuelColumn};
            o.bands.header=false; o.bands.footer.enabled=true;
            UpdateOverlays();
            fuelOk=Export(o.window,L"build\\qa\\fuel-column-"+std::to_wstring(kind)+L".bmp") && fuelOk;
            OpenOverlay(o);
            const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
            auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA));
            bool found=false; if(rows) for(const auto& item:rows->Rows()) if(item.title==L"Fuel to finish") found=item.toggle==1;
            fuelOk=found && Export(app.main,L"build\\qa\\fuel-column-settings-"+std::to_wstring(kind)+L".bmp") && fuelOk;
            // Each overlay's switch remains independent.
            SetColumnVisible(o,FuelColumn,false);
        }
        RestoreTables(savedTables); app.opponentFuelExtraLaps=savedExtra; Save(); UpdateOverlays();
        report<<"Opponent fuel column: END/SAVE colors, blank unknowns, independent visibility, old order migration and shared saving setting: "<<(fuelOk?"PASS":"FAIL")<<"\n";
        allOk=fuelOk && allOk;
    }
    {
        ShowPage(Page::Settings); UpdateWindow(app.main); ok=Export(app.main,L"build\\qa\\main-settings.bmp") && ok;
        bool pagesOk=ui.page==Page::Settings && ui.host.Content()!=nullptr;
        for(int kind=0;kind<OverlayCount;++kind) {
            OpenOverlay(First(kind)); UpdateWindow(app.main);
            pagesOk=ui.page==Page::Overlay && ui.overlay==&First(kind) && IsWindowVisible(ui.pane) && pagesOk;
            ok=Export(app.main,L"build\\qa\\main-"+std::to_wstring(kind)+L".bmp") && ok;
        }
        ShowPage(Page::Overlays); UpdateWindow(app.main); pagesOk=!IsWindowVisible(ui.hint) && IsWindowVisible(ui.pane) && pagesOk;
        report<<"Main window pages, banner and navigation: "<<(pagesOk && ui.page==Page::Overlays?"PASS":"FAIL")<<"\n"; allOk=(pagesOk && ui.page==Page::Overlays) && allOk;
    }
    allOk=FontDiagnostics(report) && allOk;
    const bool viewportOk=MainDpiDiagnostics(report);
    report<<"Main window DPI changes keep the current page: "<<(viewportOk?"PASS":"FAIL")<<"\n";
    allOk=viewportOk && allOk;
    {
        // Save() writes only changed keys, also right after Load(); without a file it writes all again.
        Save(); const unsigned before=app.settingsWrites; Save();
        bool saveOk=app.settingsWrites==before;
        app.showTitleBar=!app.showTitleBar; Save(); saveOk=app.settingsWrites==before+1 && saveOk;
        const bool title=app.showTitleBar; Load(); saveOk=app.showTitleBar==title && saveOk;
        app.showTitleBar=!app.showTitleBar; Save(); Load(); saveOk=app.showTitleBar!=title && saveOk;
        const unsigned loaded=app.settingsWrites; Save(); saveOk=app.settingsWrites==loaded && saveOk;
        // Snapping: the nearest of start, middle and end within reach goes onto its line; the grid counts from the monitor.
        {
            const std::vector<SnapLine> lines{{100,0,50},{300,0,50}}; const SnapLine* hit=nullptr;
            saveOk=SnapAxis(95,40,lines,8,hit)==5 && hit==&lines[0] && saveOk;
            saveOk=SnapAxis(237,120,lines,8,hit)==3 && hit==&lines[1] && saveOk; // Its middle, 297, goes onto 300.
            saveOk=SnapAxis(150,40,lines,8,hit)==0 && hit==nullptr && saveOk;
            saveOk=SnapToGrid(1924,1920,10)==1920 && SnapToGrid(1926,1920,10)==1930 && SnapToGrid(-13,0,10)==-10 && saveOk;
        }
        const auto kept=app.config+L".kept"; MoveFileExW(app.config.c_str(),kept.c_str(),MOVEFILE_REPLACE_EXISTING);
        const unsigned full=app.settingsWrites; Save(); saveOk=app.settingsWrites-full>100 && saveOk;
        MoveFileExW(kept.c_str(),app.config.c_str(),MOVEFILE_REPLACE_EXISTING);
        report<<"Settings save only changed keys and survive a reload: "<<(saveOk?"PASS":"FAIL")<<"\n"; allOk=saveOk && allOk;
    }
    {
        // Caution laps never count now, so the fuel page has a layout and modules instead of a filter.
        const auto savedFuel=First(FuelKind).fuel; bool fuelOk=true;
        First(FuelKind).fuel.strip=true; First(FuelKind).fuel.display[TwoLongerRow]=true; SettingChanged(); Load();
        fuelOk=First(FuelKind).fuel.strip && First(FuelKind).fuel.display[TwoLongerRow] && OverlayWidth(First(FuelKind))==FuelStripCount(First(FuelKind))*FuelStripCell && HeightWithTitle(First(FuelKind))==32+50 && fuelOk;
        First(FuelKind).fuel=savedFuel; SettingChanged();
        report<<"Fuel layout and modules persist; the strip's width follows its values: "<<(fuelOk?"PASS":"FAIL")<<"\n"; allOk=fuelOk && allOk;
    }
    UpdateOverlays();
    for(auto& o:app.overlays) ok=Export(o.window,L"build\\qa\\overlay-"+std::to_wstring(o.kind)+L".bmp")&&ok;
    {
        const auto savedTables=Tables();
        const auto savedFrame=app.frame; bool displayOk=true;
        app.frame.cars[1].outLap=true; app.frame.cars[1].sessionFlags=0x80000u; app.frame.cars[2].pit=true; app.frame.cars[2].sessionFlags=0x100000u;
        for(int kind=0;kind<2;++kind) {
            First(kind).table.showDriver=First(kind).table.showStatus=First(kind).table.columnHeaders=true; First(kind).bands.header=false; First(kind).bands.footer.enabled=true; First(kind).table.nameFormat=0; Save(); UpdateOverlays();
            Row test; test.driver.name="Daniel Fischer";
            for(int format=0;format<3;++format) {
                First(kind).table.nameFormat=format; SettingChanged();
                const wchar_t* expected[]={L"Daniel Fischer",L"D. Fischer",L"D Fischer"}; displayOk=DriverName(test,First(kind).table)==expected[format] && displayOk;
            }
            test.driver.name="Éric van der Meer"; First(kind).table.nameFormat=1; displayOk=DriverName(test,First(kind).table)==L"É. van der Meer" && displayOk;
            Row status; status.car.pit=status.car.towing=status.car.outLap=true; status.car.sessionFlags=0x190000u;
            displayOk=OverlayStatus(status,First(kind).table)==L"PIT" && displayOk; status.car.pit=false;
            displayOk=OverlayStatus(status,First(kind).table)==L"TOW" && displayOk; status.car.towing=false;
            displayOk=OverlayStatus(status,First(kind).table)==L"BLACK" && displayOk; status.car.sessionFlags&=~0x10000u;
            displayOk=OverlayStatus(status,First(kind).table)==L"REPAIR" && displayOk; status.car.sessionFlags&=~0x100000u;
            displayOk=OverlayStatus(status,First(kind).table)==L"SLOW" && displayOk; status.car.sessionFlags=0;
            displayOk=OverlayStatus(status,First(kind).table)==L"OUT" && displayOk;
            First(kind).table.nameFormat=1; SettingChanged();
            int before=BaseHeight(First(kind));
            First(kind).bands.header=true; SettingChanged(); displayOk=BaseHeight(First(kind))==before+32 && displayOk;
            First(kind).bands.headerMetrics={{OverlayNameMetric},{TrackTempMetric,LocalTimeMetric}}; SettingChanged();
            Load(); displayOk=First(kind).bands.headerMetrics==Slots{{OverlayNameMetric},{TrackTempMetric,LocalTimeMetric}} && FooterValue(OverlayNameMetric,&First(kind))==Titles[kind] && First(kind).bands.footer.metrics==savedTables[kind].bands.footer.metrics && displayOk;
            OpenOverlay(First(kind)); Export(app.main,L"build\\qa\\integrated-settings-"+std::to_wstring(kind)+L".bmp"); Export(First(kind).window,L"build\\qa\\configured-header-status-"+std::to_wstring(kind)+L".bmp");
            const int expandedWidth=OverlayWidth(First(kind));
            First(kind).table.columnHeaders=false; SettingChanged(); displayOk=BaseHeight(First(kind))==before+5 && OverlayWidth(First(kind))<expandedWidth && displayOk;
            Export(First(kind).window,L"build\\qa\\compact-status-"+std::to_wstring(kind)+L".bmp");
            int width=OverlayWidth(First(kind));
            SetColumnVisible(First(kind),DriverColumn,false); displayOk=!ColumnVisible(First(kind),DriverColumn) && OverlayWidth(First(kind))==width-ColumnWidth(First(kind),DriverColumn) && displayOk;
            width=OverlayWidth(First(kind));
            SetColumnVisible(First(kind),StatusColumn,false); displayOk=!First(kind).table.showStatus && OverlayWidth(First(kind))==width && displayOk;
            First(kind).bands.footer.enabled=false; SettingChanged();
            displayOk=BaseHeight(First(kind))==before+5-28 && displayOk;
            Load(); displayOk=!First(kind).table.showDriver && !First(kind).table.showStatus && !First(kind).table.columnHeaders && First(kind).bands.header && !First(kind).bands.footer.enabled && First(kind).table.nameFormat==1 && displayOk;
        }
        RestoreTables(savedTables); app.frame=savedFrame; Save(); UpdateOverlays();
        report<<"Table page settings, name formats, single status priority, configurable headers and independent footer persistence: "<<(displayOk?"PASS":"FAIL")<<"\n"; allOk=displayOk && allOk;
    }
    {
        // Best and last lap: optional in the Relative (off by default), always in the Standings.
        bool lapsOk=!ColumnVisible(First(RelativeKind),BestColumn) && !ColumnVisible(First(RelativeKind),LastColumn) && ColumnVisible(First(StandingsKind),BestColumn) && ColumnVisible(First(StandingsKind),LastColumn);
        const int width=OverlayWidth(First(RelativeKind));
        SetColumnVisible(First(RelativeKind),BestColumn,true); SetColumnVisible(First(RelativeKind),LastColumn,true);
        lapsOk=OverlayWidth(First(RelativeKind))==width+ColumnWidth(First(RelativeKind),BestColumn)+ColumnWidth(First(RelativeKind),LastColumn) && lapsOk;
        const auto columns=VisibleColumns(First(RelativeKind));
        // Best then Last, side by side where the column order puts them (by default just before Gap).
        const auto best=std::find(columns.begin(),columns.end(),BestColumn);
        lapsOk=best!=columns.end() && best+1<columns.end() && best[1]==LastColumn && lapsOk;
        UpdateOverlays(); lapsOk=Export(First(RelativeKind).window,L"build\\qa\\relative-lap-times.bmp") && lapsOk;
        SetColumnVisible(First(StandingsKind),BestColumn,false); lapsOk=!ColumnVisible(First(StandingsKind),BestColumn) && lapsOk;
        SetColumnVisible(First(StandingsKind),BestColumn,true);
        Load(); lapsOk=First(RelativeKind).table.best && First(RelativeKind).table.last && lapsOk;
        SetColumnVisible(First(RelativeKind),BestColumn,false); SetColumnVisible(First(RelativeKind),LastColumn,false);
        Load(); lapsOk=!First(RelativeKind).table.best && !First(RelativeKind).table.last && OverlayWidth(First(RelativeKind))==width && lapsOk;
        report<<"Relative best and last lap columns: "<<(lapsOk?"PASS":"FAIL")<<"\n"; allOk=lapsOk && allOk;
    }
    {
        GapTrace trace;
        GapTrace::Sample sample{1,100,0,1,0,3,.1,.1,{{1,.11,.11,-1,1,Row::GapSource::Own,false}}};
        trace.Record(sample);
        sample.time+=.1; sample.neighbours.front().gap=-2; trace.Record(sample);
        bool traceOk=!app.traceGaps && trace.clips.size()==1 && trace.clips.front().samples.size()==2;
        sample.time+=.1; ++sample.generation; sample.neighbours.front().gap=-1; trace.Record(sample);
        trace.Capture(true);
        traceOk=traceOk && trace.clips.size()==2 && trace.clips.back().bookmark && trace.clips.back().samples.size()==1;
        trace.Flush(app.config);
        std::ifstream csv(std::filesystem::path(app.config).parent_path()/L"gap-trace.csv");
        std::string line; int jumps=0,marks=0;
        while(std::getline(csv,line)) { if(line.starts_with("1,jump,")) ++jumps; if(line.starts_with("2,bookmark,")) ++marks; }
        traceOk=traceOk && trace.clips.empty() && jumps==2 && marks==1;
        report<<"Relative gap trace: jump, session reset, manual capture and CSV: "<<(traceOk?"PASS":"FAIL")<<"\n";
        allOk=traceOk && allOk;
    }
    {
        // Gap signs: off by default; the row order tells ahead from behind.
        const auto savedTables=Tables();
        First(StandingsKind).table.standings.separateClasses=false;
        Row ahead; ahead.gap=-7.5; Row behind; behind.gap=2.5;
        Row standing; standing.car.position=3; standing.gap=2.6; standing.interval=1.2;
        Row lapped=standing; lapped.lapDifference=1; lapped.intervalLaps=1;
        Row rough=behind; rough.gapSource=Row::GapSource::Estimate;
        bool marksOk=!app.markEstimates && Gap(rough,First(RelativeKind))==Gap(behind,First(RelativeKind));
        app.markEstimates=true; Save(); app.markEstimates=false; Load();
        marksOk=marksOk && app.markEstimates && Gap(rough,First(RelativeKind))==L"≈"+Gap(behind,First(RelativeKind));
        app.markEstimates=false; Save();
        bool signsOk=marksOk && !First(RelativeKind).table.gapSigns && !First(StandingsKind).table.gapSigns;
        signsOk=Gap(ahead,First(RelativeKind))==Format(7.5,First(RelativeKind).table.gapDecimals) && Gap(behind,First(RelativeKind))==Format(2.5,First(RelativeKind).table.gapDecimals) && signsOk;
        signsOk=Gap(standing,First(StandingsKind))==L"2.6" && Interval(standing,First(StandingsKind).table)==L"1.2" && Gap(lapped,First(StandingsKind))==L"1 L" && Interval(lapped,First(StandingsKind).table)==L"1 L" && signsOk;
        // The Standings' own gap decimals cover gap and interval, stored with the table.
        First(StandingsKind).table.gapDecimals=3; Save(); First(StandingsKind).table.gapDecimals=1; Load();
        signsOk=First(StandingsKind).table.gapDecimals==3 && Gap(standing,First(StandingsKind))==L"2.600" && Interval(standing,First(StandingsKind).table)==L"1.200" && signsOk;
        First(StandingsKind).table.gapDecimals=1;
        SetGapSigns(First(RelativeKind),true);
        signsOk=Gap(ahead,First(RelativeKind))==L"−"+Format(7.5,First(RelativeKind).table.gapDecimals) && Gap(behind,First(RelativeKind))==L"+"+Format(2.5,First(RelativeKind).table.gapDecimals) && Gap(standing,First(StandingsKind))==L"2.6" && signsOk;
        SetGapSigns(First(StandingsKind),true);
        signsOk=Gap(standing,First(StandingsKind))==L"+2.6" && Interval(standing,First(StandingsKind).table)==L"+1.2" && Gap(lapped,First(StandingsKind))==L"+1 L" && Interval(lapped,First(StandingsKind).table)==L"+1 L" && signsOk;
        Load(); signsOk=First(RelativeKind).table.gapSigns && First(StandingsKind).table.gapSigns && signsOk;
        RestoreTables(savedTables); Save();
        report<<"Gap signs switch per table, off by default: "<<(signsOk?"PASS":"FAIL")<<"\n"; allOk=signsOk && allOk;
    }
    {
        // The session as a layout's second condition: iRacing's session types sorted into practice, qualifying and race.
        bool sessionOk=SessionKind("Race")==RaceSession && SessionKind("Lone Qualify")==QualifySession && SessionKind("Open Qualify")==QualifySession
            && SessionKind("Time Trial")==QualifySession && SessionKind("Practice")==PracticeSession && SessionKind("Warmup")==PracticeSession
            && SessionKind("Offline Testing")==PracticeSession && SessionKind("")==-1;
        const Layout race{1,L"Race",InCarCondition,RaceSession}, any{1,L"Any",AlwaysCondition,AnySession}, qualifying{1,L"Qualifying",AlwaysCondition,QualifySession};
        sessionOk=LayoutApplies(race,InCarSituation,RaceSession) && !LayoutApplies(race,InCarSituation,QualifySession) && !LayoutApplies(race,GarageSituation,RaceSession) && sessionOk;
        sessionOk=LayoutApplies(any,-1,-1) && !LayoutApplies(qualifying,-1,-1) && LayoutApplies(qualifying,GarageSituation,QualifySession) && sessionOk;
        // Stored with the layout, read back on the next start.
        const auto savedLayouts=app.layouts;
        app.layouts.front().session=QualifySession; Save(); app.layouts.front().session=AnySession; LoadLayouts();
        sessionOk=app.layouts.front().session==QualifySession && sessionOk;
        app.layouts=savedLayouts; Save();
        report<<"Session condition for layouts: kinds, matching and storage: "<<(sessionOk?"PASS":"FAIL")<<"\n"; allOk=sessionOk && allOk;
    }
    {
        // A reserve at the finish: stored, and kept in the fuel at the finish the window counts.
        bool reserveOk=true; const int savedTenths=app.reserveTenths; const bool savedLaps=app.reserveInLaps;
        app.reserveTenths=0; InvalidateModel(); const auto plain=FuelWindow();
        app.reserveTenths=20; app.reserveInLaps=false; Save(); app.reserveTenths=0; Load();
        reserveOk=app.reserveTenths==20 && !app.reserveInLaps && ReserveText()==L"+2.0 L" && reserveOk;
        InvalidateModel(); const auto kept=FuelWindow();
        reserveOk=(!std::isfinite(plain.fuelAtEnd) || std::abs(kept.fuelAtEnd-(plain.fuelAtEnd-2))<1e-6) && reserveOk;
        app.reserveInLaps=true; app.reserveTenths=10; reserveOk=ReserveLaps(3)==1 && ReserveLitres(3)==3 && ReserveText()==L"+1 lap" && reserveOk;
        app.reserveInLaps=false; app.reserveTenths=30; reserveOk=ReserveLaps(3)==1 && ReserveLitres(-1)==3 && ReserveLaps(-1)==0 && reserveOk;
        // Below zero: arriving with less leaves more at the finish.
        app.reserveTenths=-15; reserveOk=ReserveLitres(3)==-1.5 && ReserveText()==L"−1.5 L" && reserveOk;
        InvalidateModel(); const auto less=FuelWindow();
        reserveOk=(!std::isfinite(plain.fuelAtEnd) || std::abs(less.fuelAtEnd-(plain.fuelAtEnd+1.5))<1e-6) && reserveOk;
        // 8 L, five laps at 3 L and 10 L below zero: 3 L above the reserve is 7 L short, to save, not spare.
        app.reserveTenths=-100; { PitWindow w; w.fuelAtEnd=3; reserveOk=std::abs(FuelAtFinish(w,3)+7)<1e-9 && reserveOk; }
        app.reserveTenths=20; { PitWindow w; w.fuelAtEnd=3; reserveOk=FuelAtFinish(w,3)==3 && reserveOk; }
        app.reserveTenths=savedTenths; app.reserveInLaps=savedLaps; InvalidateModel(); Save();
        // Fuel use per lap: a 5-lap average or one by hand, stored. The strip shows the chosen figures, as the panel does.
        const int savedBasis=app.fuelBasis, savedManual=app.manualBurnHundredths;
        app.fuelBasis=BasisManual; app.manualBurnHundredths=285; Save(); app.fuelBasis=BasisAverage10; app.manualBurnHundredths=0; Load(); InvalidateModel();
        reserveOk=app.fuelBasis==BasisManual && app.manualBurnHundredths==285 && std::abs(BasisEstimate(Plan()).consumption-2.85)<1e-9 && BasisMetric()<0 && reserveOk;
        app.fuelBasis=BasisAverage5; InvalidateModel();
        reserveOk=BasisMetric()==static_cast<int>(FuelMetric::Average5) && BasisEstimate(Plan()).consumption==Plan().estimates[static_cast<int>(FuelMetric::Average5)].consumption && reserveOk;
        {
            auto& fuel=First(FuelKind); const FuelSettings settings=fuel.fuel;
            fuel.fuel.strip=true; fuel.fuel.display.fill(false); fuel.fuel.display[FiguresModule]=true; fuel.fuel.figures.fill(false);
            // The switches follow the figures' display order.
            auto figure=[](FuelMetric metric){ for(int i=0;i<FuelMetricCount;++i) if(FuelFigures[i].metric==static_cast<int>(metric)) return i; return 0; };
            fuel.fuel.figures[figure(FuelMetric::Average5)]=true; const int one=FuelStripCount(fuel);
            fuel.fuel.figures[figure(FuelMetric::Last)]=true; UpdateOverlays();
            reserveOk=one==1 && FuelStripCount(fuel)==2 && std::any_of(fuel.scene.begin(),fuel.scene.end(),[](const DrawCommand& c){ return c.text.rfind(L"AVG 5",0)==0; }) &&
                std::any_of(fuel.scene.begin(),fuel.scene.end(),[](const DrawCommand& c){ return c.text==L"LAST"; }) && reserveOk;
            fuel.fuel=settings; UpdateOverlays();
        }
        app.fuelBasis=savedBasis; app.manualBurnHundredths=savedManual; InvalidateModel(); Save();
        report<<"Fuel reserve and plan: stored, in litres or laps, below zero, kept at the finish; 5-lap or manual consumption; chosen figures in the strip: "<<(reserveOk?"PASS":"FAIL")<<"\n"; allOk=reserveOk && allOk;
    }
    {
        // Lap Times: the preview's laps newest first, the best in purple, the stint average under them; its settings
        // stored, with height and width following them. The refuel shortcut enters the planned fuel and says so.
        bool lapsOk=true; auto& laps=First(LapTimesKind); const auto savedLaps=laps.lapTimes; const bool savedEnabled=laps.place.enabled;
        laps.place.enabled=true; UpdateOverlays();
        auto shows=[&](const std::wstring& text,COLORREF color){ return std::any_of(laps.scene.begin(),laps.scene.end(),[&](const DrawCommand& c){ return c.text==text && c.color==color; }); };
        lapsOk=laps.window && shows(L"0:53.412",Ink::Purple) && shows(L"L18",Ink::Label) && shows(L"CAUTION",Ink::Muted) && shows(L"STINT AVG (13)",Ink::Label) && lapsOk;
        lapsOk=shows(L"vs. Personal best",Ink::Label) && !shows(L"LAP",Ink::Label) && Export(laps.window,L"build\\qa\\lap-times.bmp") && lapsOk;
        laps.lapTimes={5,false,false,true}; Save(); laps.lapTimes={}; Load();
        lapsOk=laps.lapTimes.laps==5 && !laps.lapTimes.gap && !laps.lapTimes.stint && laps.lapTimes.best && OverlayWidth(laps)==LapTimesNarrow &&
            HeightWithTitle(laps)==32+5*LapTimesRow+LapTimesSummary+FooterHeight(laps) && lapsOk;
        laps.lapTimes.laps=10; Fit(laps); UpdateOverlays();
        lapsOk=shows(L"CAUTION",Ink::Muted) && !shows(L"vs. Personal best",Ink::Label) && Export(laps.window,L"build\\qa\\lap-times-compact.bmp") && lapsOk;
        // Sectors beside the laps, time over gap, against a reference chosen and stored.
        laps.lapTimes={10,true,true,true,SectorTimesAndGaps,ReferenceSessionBest,true,true}; Fit(laps); UpdateOverlays();
        const auto signedIn=[&](COLORREF color){ return std::any_of(laps.scene.begin(),laps.scene.end(),[&](const DrawCommand& c){ return c.color==color && (c.text.rfind(L"+",0)==0 || c.text.rfind(L"\u2212",0)==0); }); };
        lapsOk=OverlayWidth(laps)==LapTimesWidth+3*LapSectorWidth && HeightWithTitle(laps)==32+LapHeadingHeight(laps.lapTimes)+10*LapTimesTallRow+LapTimesSummary+FooterHeight(laps)
            && shows(L"vs. Session best",Ink::Label) && shows(L"LAP",Ink::Label) && shows(L"GAP",Ink::Label) && shows(L"S3",Ink::Label)
            && signedIn(Ink::Green) && signedIn(Ink::Red) && shows(Format(PreviewLaps().bestSectors[0],3),Ink::Purple) && Export(laps.window,L"build\\qa\\lap-times-sectors.bmp") && lapsOk;
        laps.lapTimes.gap=false; Fit(laps); UpdateOverlays();
        lapsOk=shows(L"vs. Session best",Ink::Label) && !shows(L"GAP",Ink::Label) && shows(L"CAUTION",Ink::Muted) && lapsOk;
        laps.lapTimes.showReference=false;
        Save(); laps.lapTimes={}; Load(); Fit(laps); UpdateOverlays();
        lapsOk=laps.lapTimes.sectors==SectorTimesAndGaps && laps.lapTimes.reference==ReferenceSessionBest && laps.lapTimes.columnHeaders
            && !laps.lapTimes.showReference && !shows(L"vs. Session best",Ink::Label) && lapsOk;
        laps.lapTimes=savedLaps; laps.place.enabled=savedEnabled; Fit(laps); Save(); UpdateOverlays();
        app.refuelSetAt=0; SendMessageW(app.main,WM_HOTKEY,7,0);
        lapsOk=app.refuelSetAt && app.refuelText.ends_with(L" L preview") && RefuelNote()==L"pit menu: "+app.refuelText && lapsOk;
        app.refuelSetAt=0; UpdateOverlays();
        report<<"Lap Times: newest first, best, caution and stint average, sectors with gaps to a stored reference, stored settings and size; the refuel shortcut and its note: "<<(lapsOk?"PASS":"FAIL")<<"\n"; allOk=lapsOk && allOk;
    }
    {
        // Wheel buttons: one awaited is assigned beside the keys and stored with its device; pressed, it runs its
        // shortcut and another button does not; the settings row shows both; the reset arrow removes it.
        bool joyOk=true; const auto savedButtons=app.joyButtons;
        JoyDevice wheel; wheel.vendor=0x346E; wheel.product=0x0006; wheel.name=L"Sample wheel";
        app.joyCapture=6; ListenToButtons(); JoyPressed(wheel,12);
        joyOk=app.joyCapture<0 && app.joyButtons[6]==JoyButton{0x346E,0x0006,12} && app.joyListening && joyOk;
        app.joyButtons[6]={}; Load();
        joyOk=app.joyButtons[6].button==12 && app.joyButtons[6].vendor==0x346E && app.joyButtons[6].name==L"Sample wheel" && app.hotkeys[6]==DefaultHotkeys[6] && joyOk;
        app.refuelSetAt=0; JoyPressed(wheel,11); joyOk=!app.refuelSetAt && joyOk;
        JoyPressed(wheel,12); joyOk=app.refuelSetAt!=0 && joyOk; app.refuelSetAt=0;
        ShowPage(Page::Settings);
        if(const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr)) {
            auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)); int refuel=-1;
            for(int i=0;i<static_cast<int>(rows->Rows().size());++i) if(rows->Rows()[i].title==L"Set refuel in iRacing") refuel=i;
            joyOk=refuel>=0 && rows->Rows()[refuel].button==HotkeyText(DefaultHotkeys[6])+L", Button 12" && rows->Rows()[refuel].detail.find(L"Button 12 on Sample wheel")!=std::wstring::npos && joyOk;
            if(refuel>=0) { rows->PressIconButton(refuel,0); joyOk=!app.joyButtons[6].button && joyOk; }
        } else joyOk=false;
        app.joyButtons=savedButtons; Save(); ListenToButtons(); UpdateOverlays(); ShowPage(Page::Overlays);
        report<<"Wheel buttons: assigned while awaited, stored with the device, run their shortcut, shown and reset: "<<(joyOk?"PASS":"FAIL")<<"\n"; allOk=joyOk && allOk;
    }
    {
        // A layout to a file and back as a new layout, with or without its places; general settings in the file stay out.
        bool fileOk=true; const auto savedLayouts=app.layouts; const int savedActive=app.layout; const int savedExtra=app.opponentFuelExtraLaps;
        const auto path=std::filesystem::absolute(L"build\\qa\\layout-export.racemate-layout").wstring();
        auto& relative=First(RelativeKind); const int source=relative.layout; const Placement savedPlace=relative.place;
        relative.place.x=123; relative.place.y=234; relative.customName=L"Quali Relative"; Save();
        fileOk=ExportLayout(source,path) && fileOk;
        WritePrivateProfileStringW(L"General",L"OpponentFuelExtraLaps",L"9",path.c_str());
        auto imported=[&](int id)->Overlay* { for(auto& o:app.overlays) if(o.layout==id && o.kind==RelativeKind && o.number==1) return &o; return nullptr; };
        const int placed=ImportLayout(path,true), loose=ImportLayout(path,false);
        fileOk=placed>0 && loose>placed && fileOk;
        if(const Overlay* o=placed?imported(placed):nullptr) fileOk=o->place.x==123 && o->place.y==234 && o->customName==L"Quali Relative" && fileOk; else fileOk=false;
        if(const Overlay* o=loose?imported(loose):nullptr) fileOk=o->place.x!=123 && o->customName==L"Quali Relative" && fileOk; else fileOk=false;
        fileOk=ReadInt(L"General",L"OpponentFuelExtraLaps",-1)==savedExtra && fileOk;
        fileOk=ImportLayout(std::filesystem::absolute(L"build\\qa\\controls.txt").wstring(),true)==0 && fileOk;
        for(int id:{loose,placed}) if(id>0) RemoveLayout(id);
        relative.customName.clear(); relative.place=savedPlace; app.layouts=savedLayouts; app.layout=savedActive; Save(); LoadOverlays(); UpdateOverlays();
        report<<"Layout export and import: as a new layout, with or without positions, general settings refused: "<<(fileOk?"PASS":"FAIL")<<"\n"; allOk=fileOk && allOk;
    }
    {
        // The Relative counts places within each car's class by default, overall when chosen, and keeps the choice.
        const auto savedTables=Tables(); auto& relative=First(RelativeKind);
        Row row; row.car.position=5; row.car.classPosition=2; Cell inClass{{},Ink::White}, overall{{},Ink::White};
        bool positionOk=relative.table.classPositions; CellRenderers[PositionColumn](row,relative,inClass);
        relative.table.classPositions=false; SettingChanged(); CellRenderers[PositionColumn](row,relative,overall);
        positionOk=inClass.text==L"2" && overall.text==L"5" && positionOk;
        Load(); positionOk=!First(RelativeKind).table.classPositions && positionOk;
        RestoreTables(savedTables); Save();
        report<<"Relative positions in class by default, overall on request: "<<(positionOk?"PASS":"FAIL")<<"\n"; allOk=positionOk && allOk;
    }
    {
        const auto savedTables=Tables(); const auto savedFrame=app.frame; bool flagsOk=true;
        app.frame.cars[0].sessionFlags=0x10000u; app.frame.cars[1].sessionFlags=0x80000u; app.frame.cars[2].sessionFlags=0x100000u; app.frame.cars[3].sessionFlags=0x190000u;
        for(int kind=0;kind<2;++kind) {
            First(kind).table.driverFlags={true,true,true}; SettingChanged(); OpenOverlay(First(kind));
            Export(app.main,L"build\\qa\\driver-flags-settings-"+std::to_wstring(kind)+L".bmp"); Export(First(kind).window,L"build\\qa\\driver-flags-overlay-"+std::to_wstring(kind)+L".bmp");
            First(kind).table.driverFlags={false,false,false}; SettingChanged();
            Load(); flagsOk=First(kind).table.showStatus && std::none_of(First(kind).table.driverFlags.begin(),First(kind).table.driverFlags.end(),[](bool v){return v;}) && flagsOk;
        }
        RestoreTables(savedTables); app.frame=savedFrame; Save(); UpdateOverlays();
        report<<"Driver flag display settings, independent overlays and persisted disabled flags with PIT/OUT status retained: "<<(flagsOk?"PASS":"FAIL")<<"\n"; allOk=flagsOk && allOk;
    }
    {
        bool okBadges=true;
        const auto saved=Tables();
        for(int kind:{RelativeKind,StandingsKind}) {
            auto& o=First(kind); const auto section=Section(o);
            WritePrivateProfileStringW(section.c_str(),L"ShowDriverStatus",nullptr,app.config.c_str());
            for(const auto key:{L"ShowStatus",L"ShowTeamStatus",L"ShowTeam"})
                WritePrivateProfileStringW(section.c_str(),key,L"1",app.config.c_str());
            Load();
            okBadges=!o.table.showStatus && TeamBadge(o) && okBadges;
            Row row; row.driver.name="Driver"; row.driver.team="Team"; row.car.pit=true;
            for(int mask=0;mask<4;++mask) {
                o.table.showStatus=(mask&1)!=0; o.table.teamStatus=(mask&2)!=0;
                Cell driver{},team{};
                RenderCell(DriverColumn,row,o,driver); RenderCell(TeamColumn,row,o,team);
                okBadges=(driver.badge==L"PIT")==o.table.showStatus && (team.badge==L"PIT")==o.table.teamStatus && okBadges;
            }
            Save(); Load(); okBadges=o.table.showStatus && TeamBadge(o) && okBadges;
        }
        RestoreTables(saved); Save(); UpdateOverlays();
        report<<"Both name badges independently, old Team priority and saved choices: "<<(okBadges?"PASS":"FAIL")<<"\n"; allOk=okBadges && allOk;
    }
    {
        // Every new column, the status badge and class colors on and off; the previews are for review.
        const auto savedTables=Tables();
        const auto savedFrame=app.frame; bool columnsOk=true;
        app.frame.cars[1].outLap=true; app.frame.cars[2].pit=true; app.frame.cars[2].best=app.frame.cars[2].last;
        for(int i=0;i<10;++i) app.frame.cars[i].stintLaps=i==4?-1:i;
        for(int kind=0;kind<2;++kind) {
            const int before=OverlayWidth(First(kind));
            for(auto& on:First(kind).table.extraColumns) on=true;
            First(kind).table.driverColumns[0]=First(kind).table.driverColumns[1]=First(kind).table.driverColumns[2]=true; First(kind).bands.header=true; SettingChanged();
            columnsOk=OverlayWidth(First(kind))>before && Export(First(kind).window,L"build\\qa\\columns-all-"+std::to_wstring(kind)+L".bmp") && columnsOk;
            const int both=OverlayWidth(First(kind));
            First(kind).table.brandName=false; SettingChanged(); columnsOk=OverlayWidth(First(kind))<both && columnsOk;
            columnsOk=Export(First(kind).window,L"build\\qa\\columns-logo-only-"+std::to_wstring(kind)+L".bmp") && columnsOk;
            First(kind).table.brandName=true; First(kind).table.brandLogo=false; SettingChanged(); Load(); columnsOk=!First(kind).table.brandLogo && First(kind).table.brandName && OverlayWidth(First(kind))<both && columnsOk;
            First(kind).table.brandLogo=true; SettingChanged();
            First(kind).table.classColors=false; SettingChanged();
            columnsOk=Export(First(kind).window,L"build\\qa\\columns-neutral-"+std::to_wstring(kind)+L".bmp") && columnsOk;
            Load(); columnsOk=!First(kind).table.classColors && std::all_of(First(kind).table.extraColumns.begin(),First(kind).table.extraColumns.end(),[](bool on){return on;}) && columnsOk;
        }
        columnsOk=RatingChanges()[0]>0 && RatingChanges()[9]<0 && columnsOk;
        // Logos for every brand the demo uses, decoded once per size and the atlas released after painting.
        columnsOk=BrandLogo("BMW")>=0 && BrandLogo("Aston Martin")>=0 && BrandLogo("Unknown")<0 && !First(0).logos.empty() && !logoAtlas.bitmap && columnsOk;
        RestoreTables(savedTables); app.frame=savedFrame; Save(); UpdateOverlays();
        report<<"Car, iRating change and stint columns, license pills, status badge and neutral class colors: "<<(columnsOk?"PASS":"FAIL")<<"\n"; allOk=columnsOk && allOk;
    }
    {
        const auto savedTables=Tables();
        bool shortOk=true;
        for(int kind=0;kind<2;++kind) {
            First(kind).table.driverShortView={false,false}; First(kind).table.driverColumns[0]=First(kind).table.driverColumns[1]=true;
            First(kind).table.driverShortView={true,true}; SettingChanged();
            Load(); shortOk=First(kind).table.driverShortView[0] && First(kind).table.driverShortView[1] && shortOk;
            Row test; test.driver.license="A 3.45"; test.driver.rating=2400;
            shortOk=DriverValue(test,0,&First(kind).table)==L"3,45" && DriverValue(test,1,&First(kind).table)==L"2,4K" && DriverValue(test,0)==L"A 3.45" && shortOk;
            test.driver.license="Pro 4.99"; test.driver.rating=3450;
            shortOk=DriverValue(test,0,&First(kind).table)==L"4,99" && DriverValue(test,1,&First(kind).table)==L"3,5K" && shortOk;
            test.driver.license=""; test.driver.rating=0;
            shortOk=DriverValue(test,0,&First(kind).table)==L"—" && DriverValue(test,1,&First(kind).table)==L"—" && shortOk;
            OpenOverlay(First(kind)); Export(app.main,L"build\\qa\\short-view-settings-"+std::to_wstring(kind)+L".bmp");
            UpdateOverlays(); Export(First(kind).window,L"build\\qa\\short-view-overlay-"+std::to_wstring(kind)+L".bmp");
            // Hiding the column keeps its short-view choice.
            for(int i=0;i<2;++i) { SetColumnVisible(First(kind),LicenseColumn+i,false); shortOk=!ColumnVisible(First(kind),LicenseColumn+i) && First(kind).table.driverShortView[i] && shortOk; }
        }
        RestoreTables(savedTables); Save(); UpdateOverlays();
        report<<"Independent short license/iRating views, formatting, missing values, kept choice when hidden and persistence: "<<(shortOk?"PASS":"FAIL")<<"\n"; allOk=shortOk && allOk;
    }
    {
        // Header and footer values: older files, any number per side, the editor, and too little room.
        bool sidesOk=true; auto& o=First(RelativeKind); const auto section=Section(o); const auto savedBands=o.bands; const auto savedTable=o.table;
        auto step=[&](int number,bool passed) { if(!passed) { sidesOk=false; report<<"  header and footer values: step "<<number<<"\n"; } };
        auto old=[&](const wchar_t* const keys[],std::array<int,4> values) { for(int i=0;i<4;++i) WritePrivateProfileStringW(section.c_str(),keys[i],std::to_wstring(values[i]).c_str(),app.config.c_str()); };
        for(const auto* key:{HeaderKeys[0],HeaderKeys[1],FooterKeys[0],FooterKeys[1]}) WritePrivateProfileStringW(section.c_str(),key,nullptr,app.config.c_str());
        old(OldHeaderKeys,{LocalTimeMetric,SimTimeMetric,NoMetric,IncidentsMetric}); old(OldFooterKeys,{NoMetric,NoMetric,BrakeBiasMetric,NoMetric});
        Load(); step(1,o.bands.headerMetrics==Slots{{LocalTimeMetric},{SimTimeMetric,IncidentsMetric}} && o.bands.footer.metrics==Slots{{},{BrakeBiasMetric}});
        app.savedSettings.clear(); o.bands.footer.metrics={{},{}}; Save(); Load();
        step(2,o.bands.headerMetrics==Slots{{LocalTimeMetric},{SimTimeMetric,IncidentsMetric}} && o.bands.footer.metrics==Slots{});
        o.bands.header=true; o.bands.headerMetrics={{LocalTimeMetric,SimTimeMetric},{IncidentsMetric}}; SettingChanged();
        OpenOverlay(o);
        const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr); const HWND page=GetParent(list);
        auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA));
        int header=-1; for(size_t i=0;rows && i<rows->Rows().size();++i) if(rows->Rows()[i].title==L"Header") header=static_cast<int>(i);
        step(3,header>=0);
        if(header>=0) {
            rows->PressIconButton(header,0);
            auto send=[&](int id,WORD code,LPARAM target=0) { SendMessageW(page,WM_COMMAND,MAKEWPARAM(id,code),target); };
            { RECT choice{},remove{}; GetWindowRect(GetDlgItem(list,BandComboId),&choice); GetWindowRect(GetDlgItem(list,BandRemoveId),&remove);
              step(16,remove.top==choice.top-1 && remove.bottom==choice.bottom+1 && remove.right-remove.left==remove.bottom-remove.top); }
            send(BandGripId+1,DragGrip::kMoved,0); step(4,o.bands.headerMetrics==Slots{{SimTimeMetric,LocalTimeMetric},{IncidentsMetric}}); // Up within the left side.
            send(BandGripId,DragGrip::kMoved,2); step(5,o.bands.headerMetrics==Slots{{LocalTimeMetric,SimTimeMetric},{IncidentsMetric}});  // Down again.
            send(BandGripId,DragGrip::kMoved,101); step(6,o.bands.headerMetrics==Slots{{SimTimeMetric},{IncidentsMetric,LocalTimeMetric}});  // To the right side's end.
            step(7,GetFocus()==GetDlgItem(list,BandGripId+51));
            send(BandRemoveId+50,BandPressed); step(8,o.bands.headerMetrics==Slots{{SimTimeMetric},{LocalTimeMetric}} && !GetDlgItem(list,BandComboId+51));
            send(BandAddId,BandPressed); step(9,o.bands.headerMetrics==Slots{{SimTimeMetric,TrackMetric},{LocalTimeMetric}});
            SendMessageW(GetDlgItem(list,BandComboId+1),CB_SETCURSEL,AirTempMetric-1,0); send(BandComboId+1,CBN_SELCHANGE);
            step(10,o.bands.headerMetrics==Slots{{SimTimeMetric,AirTempMetric},{LocalTimeMetric}} && !o.hiddenValues[0]);
            // A real drag over the grip, from the left side's top to the right side's top.
            rows->ScrollIntoView(header);
            const HWND grip=GetDlgItem(list,BandGripId); const int dpi=GetDpiForWindow(grip); const LPARAM across=MAKELPARAM(MulDiv(BandSidePitch+20,dpi,96),2);
            // Someone using the computer can take the mouse from the test, which cancels a drag, as it should: said, and tried again.
            bool shot=false;
            for(int attempt=0;attempt<3;++attempt) {
                SendMessageW(grip,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,5)); SendMessageW(grip,WM_MOUSEMOVE,MK_LBUTTON,across); PumpFor(200);
                if(GetCapture()==grip) SendMessageW(grip,WM_MOUSEMOVE,MK_LBUTTON,across);
                shot=Export(app.main,L"build\\qa\\header-values-drag.bmp");
                if(GetCapture()==grip) { SendMessageW(grip,WM_LBUTTONUP,0,across); break; }
                report<<"  header and footer values: another window took the mouse, dragging again\n"; PumpFor(500);
            }
            step(11,shot);
            PumpFor(500); // It settles, then the page takes the new order.
            { const bool dropped=o.bands.headerMetrics==Slots{{AirTempMetric},{SimTimeMetric,LocalTimeMetric}} && !GetDlgItem(list,BandComboId+1); step(12,dropped);
              if(!dropped) { report<<"  left"; for(int id:o.bands.headerMetrics.left) report<<" "<<id; report<<", right"; for(int id:o.bands.headerMetrics.right) report<<" "<<id; report<<", grip kept "<<(GetDlgItem(list,BandGripId)==grip)<<"\n"; } }
            // Esc puts it back.
            { const HWND back=GetDlgItem(list,BandGripId+50); SendMessageW(back,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,5)); SendMessageW(back,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(5,MulDiv(40,dpi,96)));
              PumpFor(100); SendMessageW(back,WM_KEYDOWN,VK_ESCAPE,0); PumpFor(500);
              step(17,o.bands.headerMetrics==Slots{{AirTempMetric},{SimTimeMetric,LocalTimeMetric}} && GetDlgItem(list,BandGripId+50)==back && GetCapture()!=back); }
            o.bands.headerMetrics={{LocalTimeMetric,SimTimeMetric,SofMetric},{TrackTempMetric,TimeRemainingMetric,IncidentsMetric}}; o.table.driverColumns[1]=o.table.interval=true; SettingChanged();
            send(PageRefreshId,0); send(BandGripId,DragGrip::kMoved,0); rows->ScrollIntoView(header); SetFocus(app.main);
            step(13,Export(app.main,L"build\\qa\\header-values-editor.bmp") && Export(o.window,L"build\\qa\\header-values.bmp"));
            o.bands.headerMetrics={{LocalTimeMetric,TrackLayoutMetric,SimTimeMetric,TemperaturesMetric,WindMetric},{SofMetric,TimeElapsedMetric,IncidentsMetric}}; SettingChanged(); send(PageRefreshId,0); send(BandGripId,DragGrip::kMoved,0); rows->ScrollIntoView(header);
            // The outermost values stay; the settings say how many are hidden.
            step(14,o.hiddenValues[0]>0); step(18,rows->Rows()[header].detail.find(L"hidden")!=std::wstring::npos);
            // The clock may have moved on since the overlay was drawn.
            { const auto drawn=[&](const std::wstring& clock) { return std::any_of(o.scene.begin(),o.scene.end(),[&](const DrawCommand& c){ return c.text==clock; }); };
              const bool same=drawn(FooterValue(LocalTimeMetric)); if(!same) report<<"  header and footer values: the clock moved on, compared again after a redraw\n";
              if(!same) { InvalidateModel(); UpdateOverlays(); } step(19,same || drawn(FooterValue(LocalTimeMetric))); }
            step(15,Export(o.window,L"build\\qa\\header-values-narrow.bmp") && Export(app.main,L"build\\qa\\header-values-settings.bmp") && Export(app.main,L"build\\qa\\header-values-settings.bmp"));
        }
        ShowPage(Page::Overlays); o.bands=savedBands; o.table=savedTable; SettingChanged();
        report<<"Header and footer values per side: older files, empty side, move, drag, remove, add, choose, too narrow: "<<(sidesOk?"PASS":"FAIL")<<"\n"; allOk=sidesOk && allOk;
    }
    {
        const Frame originalFrame=app.frame; const Session originalSession=app.session;
        bool footerOk=true;
        for(int kind=0;kind<2;++kind) {
            First(kind).bands.footer.metrics={{TrackTempMetric},{CurrentLapMetric,TimeRemainingMetric}}; SettingChanged();
            Save(); Load(); footerOk=First(kind).bands.footer.metrics==Slots{{TrackTempMetric},{CurrentLapMetric,TimeRemainingMetric}} && footerOk;
            footerOk=Export(First(kind).window,L"build\\qa\\footer-custom-"+std::to_wstring(kind)+L".bmp") && footerOk;
            const int before=HeightWithTitle(First(kind));
            First(kind).bands.footer.enabled=false; SettingChanged();
            Load(); footerOk=!First(kind).bands.footer.enabled && HeightWithTitle(First(kind))==before-28 && footerOk;
            footerOk=Export(First(kind).window,L"build\\qa\\footer-hidden-"+std::to_wstring(kind)+L".bmp") && footerOk;
            First(kind).bands.footer={}; SettingChanged();
        }
        footerOk=FooterValue(9)==L"Lap 8 / 20" && FooterValue(10)==L"12.6 laps" && FooterValue(16).find(L"SOF ")==0 && footerOk;
        for(int metric=1;metric<MetricCount;++metric) footerOk=!FooterValue(metric).empty() && footerOk;
        app.frame.airTemperature=-5; app.frame.timeOfDay=86400+65*60;
        footerOk=FooterValue(4)==L"Air -5°C" && FooterValue(12)==L"Sim 01:05" && FooterValue(8)==L"Lap 8" && footerOk;
        app.frame.incidents=3; app.session.incidentLimit=17; footerOk=FooterValue(2)==L"3/17x" && footerOk;
        app.frame.humidity=0.62; footerOk=FooterValue(HumidityMetric)==L"Humidity 62 %" && footerOk;
        app.session.type="Practice"; footerOk=FooterValue(2)==L"3x" && footerOk;
        app.session.type="Qualify"; footerOk=FooterValue(2)==L"3x" && footerOk; app.session.type="Race";
        app.frame.onTrack=false; app.frame.camera=0; app.frame.cars[0].lap=12; app.session.drivers[0].incidentCount=4;
        footerOk=FooterValue(8)==L"Lap 12" && FooterValue(2)==L"4/17x" && footerOk;
        app.frame.trackWetness=7; footerOk=FooterValue(14)==L"Extremely Wet" && footerOk;
        app.frame.airTemperature=std::numeric_limits<double>::quiet_NaN(); footerOk=FooterValue(4)==L"Air —" && footerOk;
        app.frame.connected=false; footerOk=FooterValue(3)==L"—" && FooterValue(9)==L"—" && footerOk;
        app.frame=originalFrame; app.session=originalSession; UpdateOverlays();
        report<<"Independent footers, choices, persistence, resize, watched car, missing values and signed temperatures: "<<(footerOk?"PASS":"FAIL")<<"\n";
        allOk=footerOk && allOk;
    }
    {
        const auto saved=app.frame; constexpr double pi=3.141592653589793;
        PreviewWeather(); bool windOk=OverlayWidth(First(4))==WeatherPanelWidth && BaseHeight(First(4))==32+WeatherHeight(First(WeatherKind));
        for(int direction=0;direction<5;++direction) {
            const double angle=direction==4?25*pi/180:direction*pi/2;
            app.frame.yawNorth=.4; app.frame.windDirection=.4+angle; app.frame.windSpeed=5;
            UpdateOverlays(); windOk=std::abs(RelativeWindAngle(app.frame)-angle)<.001 && windOk;
            windOk=Export(First(4).window,L"build\\qa\\wind-"+std::to_wstring(direction)+L".bmp") && windOk;
        }
        app.frame.onTrack=false; UpdateOverlays(); windOk=Export(First(4).window,L"build\\qa\\wind-unavailable.bmp") && windOk;
        app.frame=saved; UpdateOverlays();
        report<<"Wind overlay cardinal and arbitrary source angles, speed, missing heading and rendering: "<<(windOk?"PASS":"FAIL")<<"\n"; allOk=windOk && allOk;
    }
    {
        bool weatherOk=true; OpenOverlay(First(WeatherKind));
        weatherOk=Export(app.main,L"build\\qa\\weather-settings.bmp") && weatherOk;
        for(int module=0;module<WeatherModuleCount;++module) { First(WeatherKind).weather.display[module]=false; SettingChanged(); Load(); weatherOk=!First(WeatherKind).weather.display[module] && weatherOk; }
        First(WeatherKind).bands.header=false; SettingChanged();
        weatherOk=First(4).editorPreview && IsWindowVisible(First(4).window) && BaseHeight(First(4))==40 && weatherOk;
        ShowPage(Page::Overlays); UpdateOverlays();
        weatherOk=!IsWindowVisible(First(4).window) && weatherOk;
        OpenOverlay(First(WeatherKind));
        First(WeatherKind).weather.display.fill(true); SettingChanged(); PreviewWeather(); UpdateOverlays();
        weatherOk=IsWindowVisible(First(4).window) && BaseHeight(First(4))==84+36+62+76+108+32+32 && weatherOk;
        First(WeatherKind).bands.header=true; First(WeatherKind).bands.footer.enabled=true; SettingChanged();
        weatherOk=BaseHeight(First(4))==32+84+36+62+76+108+32+32+28 && Export(First(4).window,L"build\\qa\\weather-header-footer.bmp") && weatherOk;
        First(WeatherKind).bands=DefaultBands(WeatherKind); SettingChanged();
        weatherOk=Export(First(4).window,L"build\\qa\\weather-all.bmp") && weatherOk;
        // Only the wind rose: the overlay narrows to the ring.
        const auto allModules=First(WeatherKind).weather.display;
        First(WeatherKind).weather.display.fill(false); First(WeatherKind).weather.display[WindModule]=First(WeatherKind).weather.display[WindRose]=First(WeatherKind).weather.display[WindRelative]=true; First(WeatherKind).bands.header=false; SettingChanged(); Load();
        weatherOk=WindRoseOnly(First(WeatherKind)) && OverlayWidth(First(4))==WindRoseWidth && BaseHeight(First(4))==108 && Export(First(4).window,L"build\\qa\\weather-wind-rose.bmp") && weatherOk;
        First(WeatherKind).weather.display[WindRose]=false; First(WeatherKind).weather.display[WindText]=true; SettingChanged();
        weatherOk=!WindRoseOnly(First(WeatherKind)) && OverlayWidth(First(4))==WeatherPanelWidth && BaseHeight(First(4))==76 && Export(First(4).window,L"build\\qa\\weather-wind-text.bmp") && weatherOk;
        First(WeatherKind).weather.display=allModules; First(WeatherKind).bands=DefaultBands(WeatherKind); SettingChanged();
        First(WeatherKind).bands.header=false; First(WeatherKind).weather.strip=true; SettingChanged(); Load();
        weatherOk=First(WeatherKind).weather.strip && OverlayWidth(First(4))==WeatherStripCount(First(WeatherKind))*WeatherStripCell && Export(First(4).window,L"build\\qa\\weather-strip.bmp") && weatherOk;
        // The page marks what the strip leaves out.
        OpenOverlay(First(WeatherKind));
        if(const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr)) for(const auto& row:reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA))->Rows()) {
            if(row.title==WeatherModules[DetailsModule].title) weatherOk=row.pill==L"Panel only" && weatherOk;
            if(row.title==WeatherModules[RainModule].title) weatherOk=row.pill.empty() && weatherOk;
            // Reordered by their grips, without arrows.
            if(row.title==WeatherModules[ConditionModule].title || row.title==WeatherModules[UsageModule].title) weatherOk=row.dragGroup && row.iconButtons.size()==1 && weatherOk;
        } else weatherOk=false;
        First(WeatherKind).weather.strip=false; First(WeatherKind).bands=DefaultBands(WeatherKind); SettingChanged();
        report<<"Weather modules, strip layout, persistence and all-hidden visibility: "<<(weatherOk?"PASS":"FAIL")<<"\n"; allOk=weatherOk && allOk;
    }
    {
        // A second Weather reduced to the wind rose, a second Relative with defaults; both survive a reload and go again.
        bool instancesOk=true;
        auto& wind=NewInstance(WeatherKind);
        instancesOk=InstanceCount(WeatherKind)==2 && wind.number==2 && Name(wind)==L"Weather 2" && wind.window && wind.place.enabled && instancesOk;
        wind.weather.display.fill(false); wind.weather.display[WindModule]=wind.weather.display[WindRose]=true; wind.bands.header=false; SettingChanged();
        instancesOk=OverlayWidth(wind)==WindRoseWidth && OverlayWidth(First(WeatherKind))==WeatherPanelWidth && instancesOk;
        auto& second=NewInstance(RelativeKind);
        instancesOk=second.table.columnOrder==DefaultColumns[RelativeKind] && second.table.rows==7 && !Rows(second).empty() && instancesOk;
        Load(); instancesOk=InstanceCount(WeatherKind)==2 && InstanceCount(RelativeKind)==2 && WindRoseOnly(wind) && instancesOk;
        PreviewWeather(); UpdateOverlays();
        instancesOk=Export(wind.window,L"build\\qa\\weather-2-wind-rose.bmp") && instancesOk;
        ShowPage(Page::Overlays); instancesOk=Export(app.main,L"build\\qa\\main-instances.bmp") && instancesOk;
        // Removing an added instance takes its settings section along.
        RemoveInstance(second); RemoveInstance(wind);
        wchar_t left[8]{}; GetPrivateProfileStringW(L"Weather 2",L"X",L"",left,8,app.config.c_str());
        instancesOk=InstanceCount(WeatherKind)==1 && InstanceCount(RelativeKind)==1 && !left[0] && instancesOk;
        Load(); instancesOk=InstanceCount(WeatherKind)==1 && InstanceCount(RelativeKind)==1 && instancesOk;
        report<<"Further instances: defaults, own size, persistence, removal of settings: "<<(instancesOk?"PASS":"FAIL")<<"\n"; allOk=instancesOk && allOk;
    }
    {
        // Layouts: a copy starts with the same overlays and keeps its own places and settings; switching brings
        // each back, also after a reload; conditions switch once a situation held for a second; a layout chosen
        // by hand stays until the situation changes; removal takes its overlays' sections along.
        bool layoutOk=true;
        const auto savedFrame=app.frame; const auto savedSession=app.session; const bool savedPreview=app.preview; const ULONGLONG savedNow=app.now;
        const Placement place=First(RelativeKind).place; const int rows=First(RelativeKind).table.rows;
        AddLayout(true); const int second=app.layout;
        layoutOk=app.layouts.size()==2 && second!=1 && First(RelativeKind).place.x==place.x && First(RelativeKind).table.rows==rows && layoutOk;
        // Regression: sample-data mode must not restrict activation to the edited group.
        auto& previewFirst=*std::find_if(app.overlays.begin(),app.overlays.end(),[](const Overlay& o){return o.layout==1 && o.kind==RelativeKind && o.number==1;});
        auto& previewSecond=First(RelativeKind);
        bool previewLayoutsOk=app.preview && app.activeLayouts.size()==2 && LayoutRunning(1) && LayoutRunning(second) && IsWindowVisible(previewFirst.window) && IsWindowVisible(previewSecond.window);
        const HWND firstPreviewWindow=previewFirst.window, secondPreviewWindow=previewSecond.window;
        SwitchLayout(1); UpdateOverlays();
        previewLayoutsOk=previewFirst.window==firstPreviewWindow && previewSecond.window==secondPreviewWindow && LayoutRunning(second) && previewLayoutsOk;
        SwitchLayout(second); ShowPage(Page::Overlays);
        if(const HWND list=FindWindowExW(ui.pane,nullptr,L"LaunchMateRowList",nullptr)) {
            int active=0; for(const auto& row:reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA))->Rows()) if(row.dragGroup==1 && row.pill==L"Preview" && row.pillTone==RowList::Tone::Warning) ++active;
            previewLayoutsOk=active==2 && previewLayoutsOk;
        } else previewLayoutsOk=false;
        for(auto& l:app.layouts) l.condition=GarageCondition;
        ReconsiderLayout(); UpdateOverlays();
        previewLayoutsOk=app.activeLayouts.empty() && !previewFirst.window && !previewSecond.window && previewLayoutsOk;
        for(auto& l:app.layouts) l.condition=AlwaysCondition;
        ReconsiderLayout(); UpdateOverlays();
        previewLayoutsOk=app.activeLayouts.size()==2 && IsWindowVisible(previewFirst.window) && IsWindowVisible(previewSecond.window) && previewLayoutsOk;
        report<<"Sample rendering: two matching layouts, yellow Preview pills, independent editor selection, no fallback when none matches: "<<(previewLayoutsOk?"PASS":"FAIL")<<"\n";
        layoutOk=previewLayoutsOk && layoutOk;
        First(RelativeKind).place.x+=200; First(RelativeKind).table.rows=5; Fit(First(RelativeKind)); SettingChanged();
        auto& extra=NewInstance(WeatherKind); (void)extra; layoutOk=InstanceCount(WeatherKind)==2 && layoutOk;
        SwitchLayout(1);
        layoutOk=app.layout==1 && First(RelativeKind).place.x==place.x && First(RelativeKind).table.rows==rows && InstanceCount(WeatherKind)==1 && layoutOk;
        RECT window{}; GetWindowRect(First(RelativeKind).window,&window); layoutOk=window.left==place.x && layoutOk;
        SwitchLayout(second);
        layoutOk=First(RelativeKind).place.x==place.x+200 && First(RelativeKind).table.rows==5 && InstanceCount(WeatherKind)==2 && layoutOk;
        Load(); layoutOk=app.layout==second && app.layouts.size()==2 && First(RelativeKind).place.x==place.x+200 && InstanceCount(WeatherKind)==2 && layoutOk;
        // All applicable profiles run together; selecting one only changes the editor.
        for(auto& l:app.layouts) if(l.id==second) l.condition=InCarCondition;
        SwitchLayout(1);
        app.preview=false; app.hidden=false; app.edit=false;
        app.frame.connected=app.frame.onTrack=true; app.frame.replay=app.frame.garage=false;
        AutoLayout(); UpdateOverlays();
        auto find=[&](int id,int kind)->Overlay& { return *std::find_if(app.overlays.begin(),app.overlays.end(),[&](const Overlay& o){return o.layout==id && o.kind==kind && o.number==1;}); };
        auto& stream=find(1,RelativeKind); auto& car=find(second,RelativeKind);
        layoutOk=app.activeLayouts.size()==2 && stream.window && car.window && IsWindowVisible(stream.window) && IsWindowVisible(car.window) && layoutOk;
        const HWND streamWindow=stream.window;
        layoutOk=Section(stream)!=Section(car) && layoutOk;
        // Independent per-layout previews never stop live telemetry or publish samples.
        bool perLayoutPreviewOk=true;
        ToggleLayoutPreview(second); perLayoutPreviewOk=!LayoutPreviewRequested(second);
        for(auto& l:app.layouts) if(l.id==second) l.condition=GarageCondition;
        ReconsiderLayout(); stream.place.spout=true; UpdateOverlays();
        const auto liveSource=stream.spout; const auto liveTime=app.frame.time;
        ToggleLayoutPreview(second);
        perLayoutPreviewOk=liveSource && stream.spout==liveSource && LayoutLive(1) && LayoutPreviewing(second) && car.editorPreview &&
            IsWindowVisible(car.window) && !car.spout && !app.preview && app.frame.connected && app.frame.time==liveTime && perLayoutPreviewOk;
        app.frame.connected=false; AutoLayout(); ToggleLayoutPreview(1);
        perLayoutPreviewOk=LayoutPreviewing(1) && LayoutPreviewing(second) && !LayoutLive(1) && !LayoutLive(second) &&
            IsWindowVisible(stream.window) && IsWindowVisible(car.window) && !stream.spout && !car.spout && !app.frame.connected && perLayoutPreviewOk;
        const auto openGroups=app.openLayoutGroups; app.openLayoutGroups.clear(); ShowPage(Page::Overlays);
        if(const HWND list=FindWindowExW(ui.pane,nullptr,L"LaunchMateRowList",nullptr)) {
            int yellow=0, green=0; for(const auto& row:reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA))->Rows()) if(row.dragGroup==1) {
                yellow+=row.pill==L"Preview" && row.pillTone==RowList::Tone::Warning;
                green+=row.pill==L"Active";
            }
            perLayoutPreviewOk=yellow==2 && green==0 && perLayoutPreviewOk;
        } else perLayoutPreviewOk=false;
        perLayoutPreviewOk=Export(app.main,L"build\\qa\\layout-previews.bmp") && perLayoutPreviewOk;
        ToggleLayoutPreview(1);
        perLayoutPreviewOk=!LayoutPreviewing(1) && !IsWindowVisible(stream.window) && LayoutPreviewing(second) && IsWindowVisible(car.window) && perLayoutPreviewOk;
        ToggleLayoutPreview(second);
        perLayoutPreviewOk=app.previewLayouts.empty() && !car.window && !car.spout && perLayoutPreviewOk;
        app.openLayoutGroups=openGroups; app.frame.connected=true;
        for(auto& l:app.layouts) if(l.id==second) l.condition=InCarCondition;
        stream.place.spout=false; AutoLayout(); UpdateOverlays(); ShowPage(Page::Overlays);
        perLayoutPreviewOk=LayoutLive(1) && LayoutLive(second) && !LayoutPreviewing(1) && !LayoutPreviewing(second) && perLayoutPreviewOk;
        report<<"Per-layout previews: independent toggles, yellow badges, no sample OBS output, live data/source preserved and live priority: "<<(perLayoutPreviewOk?"PASS":"FAIL")<<"\n";
        layoutOk=perLayoutPreviewOk && layoutOk;
        const auto streamSection=Section(stream), carSection=Section(car);
        bool senderNamesOk=SpoutSenderName(stream)=="RaceMate - Default - Relative";
        {
            // A numbered, isolated instance simulates old and new OBS configurations.
            Overlay probe; probe.kind=SideWarningKind; probe.number=27;
            const auto section=Section(probe);
            auto check=[&](const wchar_t* values,const char* expected) {
                if(!WritePrivateProfileSectionW(section.c_str(),values,app.config.c_str())) return false;
                ReadInstance(probe);
                return Name(probe)==L"Side by Side 27" && SpoutSenderName(probe)==expected;
            };
            const char* oldName="RaceMate - Default - Side Warning 27";
            const char* newName="RaceMate - Default - Side by Side 27";
            bool names=section==L"Side Warning 27" && check(L"SpoutOutput=0\0",newName);
            names=check(L"SpoutOutput=1\0BarsApart=60\0",oldName) && probe.sideApart==60 && names;
            names=check(L"SpoutOutput=0\0LastShows=3\0",oldName) && names;
            probe.customName=L"Spotter";
            names=SpoutSenderName(probe)=="RaceMate - Default - Spotter" && names;
            names=check(L"SpoutOutput=1\0LegacySpoutName=0\0",newName) && names;
            WritePrivateProfileStringW(section.c_str(),nullptr,nullptr,app.config.c_str());
            report<<"Side by Side: preserved settings, legacy and new OBS names, custom sender: "<<(names?"PASS":"FAIL")<<"\n";
            senderNamesOk=names && senderNamesOk;
        }
        for(auto& l:app.layouts) if(l.id==second) l.name=L"OBS";
        stream.customName=L"Stream relative"; car.customName=L"Driver relative"; Save(); Load();
        layoutOk=Name(stream)==L"Stream relative" && Name(car)==L"Driver relative" && Section(stream)==streamSection && Section(car)==carSection && layoutOk;
        senderNamesOk=SpoutSenderName(stream)=="RaceMate - Default - Stream relative" && SpoutSenderName(car)=="RaceMate - OBS - Driver relative" && senderNamesOk;
        car.customName=L"\u00dcberblick";
        senderNamesOk=SpoutSenderName(car)=="RaceMate - OBS - \xC3\x9C" "berblick" && senderNamesOk;
        car.customName.assign(127,L'\u00e4');
        const auto longSenderName=SpoutSenderName(car);
        senderNamesOk=longSenderName.size()<=255 && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,longSenderName.data(),static_cast<int>(longSenderName.size()),nullptr,0)>0 && senderNamesOk;
        car.customName=L"Driver relative";
        stream.place.spout=true; UpdateOverlays();
        std::weak_ptr<rm::SpoutChannel> beforeRename=stream.spout;
        stream.customName=L"Broadcast relative"; PublishSpout(stream);
        senderNamesOk=beforeRename.expired() && stream.spoutName=="RaceMate - Default - Broadcast relative" && senderNamesOk;
        stream.customName=L"Stream relative"; PublishSpout(stream);
        report<<"Spout sender labels: layout and overlay display names, Default prefix, UTF-8, length limit and live rename: "<<(senderNamesOk?"PASS":"FAIL")<<"\n";
        layoutOk=senderNamesOk && layoutOk;
        const auto streamSource=stream.spout;
        SwitchLayout(second); UpdateOverlays();
        layoutOk=stream.window==streamWindow && app.activeLayouts.size()==2 && stream.spout==streamSource && streamSource && layoutOk;
        // A setting or removal belongs to its profile, including renumbering added instances.
        const auto streamPlace=stream.place; auto& extraRelative=NewInstance(RelativeKind);
        extraRelative.place.spout=true; const auto extraSection=Section(extraRelative); Save();
        RemoveInstance(extraRelative);
        layoutOk=stream.place.x==streamPlace.x && InstanceCount(RelativeKind,1)==1 && layoutOk;
        app.frame.onTrack=false; app.frame.garage=true; AutoLayout(); UpdateOverlays();
        layoutOk=app.activeLayouts.size()==1 && LayoutRunning(1) && stream.window==streamWindow && !car.window && !car.dc && !car.spout && layoutOk;
        stream.customName.clear(); stream.place.spout=false; Save(); UpdateOverlays();
        // Editing an inactive profile does not activate it or affect the stream.
        SwitchLayout(second); UpdateOverlays();
        layoutOk=!car.window && stream.window==streamWindow && layoutOk;
        // The layout list for the documentation: its groups folded, as after closing them.
        const auto groups=app.openLayoutGroups; app.openLayoutGroups.clear();
        ShowPage(Page::Overlays); layoutOk=Export(app.main,L"build\\qa\\main-layouts.bmp") && layoutOk;
        app.openLayoutGroups=groups;
        RemoveLayout(second);
        wchar_t left[8]{}; GetPrivateProfileStringW((L"Layout "+std::to_wstring(second)+L": Relative").c_str(),L"X",L"",left,8,app.config.c_str());
        layoutOk=app.layouts.size()==1 && app.layout==1 && !left[0] && InstanceCount(WeatherKind)==1 && First(RelativeKind).place.x==place.x && layoutOk;
        Load(); layoutOk=app.layouts.size()==1 && layoutOk;
        // No matching profile means no windows, buffers, or OBS channels, even after selecting it.
        app.layouts[0].condition=InCarCondition; AutoLayout(); UpdateOverlays();
        layoutOk=app.activeLayouts.empty() && std::all_of(app.overlays.begin(),app.overlays.end(),[](const Overlay& o){return !o.window && !o.dc && !o.spout;}) && layoutOk;
        SwitchLayout(1); UpdateOverlays(); layoutOk=app.activeLayouts.empty() && !First(RelativeKind).window && layoutOk;
        const auto liveFrame=app.frame; const auto liveSession=app.session;
        First(RelativeKind).place.spout=true;
        OpenOverlay(First(RelativeKind)); UpdateOverlays();
        layoutOk=First(RelativeKind).editorPreview && IsWindowVisible(First(RelativeKind).window) && !First(RelativeKind).scene.empty() && !First(RelativeKind).spout &&
            app.activeLayouts.empty() && !app.preview && app.frame.time==liveFrame.time && app.frame.onTrack==liveFrame.onTrack && app.session.key==liveSession.key && layoutOk;
        ShowPage(Page::Overlays);
        layoutOk=!First(RelativeKind).window && !First(RelativeKind).dc && layoutOk;
        First(RelativeKind).place.spout=false;
        app.frame.garage=false; app.frame.onTrack=true; AutoLayout(); UpdateOverlays();
        layoutOk=LayoutRunning(1) && IsWindowVisible(First(RelativeKind).window) && layoutOk;
        app.frame.onTrack=false; app.frame.replay=true; AutoLayout();
        layoutOk=app.activeLayouts.empty() && !First(RelativeKind).window && layoutOk;
        app.layouts[0].condition=AlwaysCondition; Save();
        app.frame=savedFrame; app.session=savedSession; app.preview=savedPreview; app.now=savedNow; AutoLayout(); UpdateOverlays();
        report<<"Layouts: independent settings, simultaneous matches, stream survives editor/situation changes, no fallback or inactive resources: "<<(layoutOk?"PASS":"FAIL")<<"\n"; allOk=layoutOk && allOk;
    }
    {
        // Rename through the Name row under Window on the overlay's page; settings identity and layout ownership stay stable.
        auto& relative=First(RelativeKind); const auto savedName=relative.customName; const auto section=Section(relative);
        OpenOverlay(relative);
        const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
        auto* rows=list?reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)):nullptr;
        int row=-1; if(rows) for(size_t i=0;i<rows->Rows().size();++i) if(rows->Rows()[i].title==L"Name") { row=static_cast<int>(i); break; }
        bool renameOk=row>=0;
        if(renameOk) {
            rows->PressIconButton(row,0); rows->ScrollIntoView(row);
            const HWND edit=GetDlgItem(list,WindowNameEditId); renameOk=edit!=nullptr;
            renameOk=Editing(relative) && FrameStyleOf(relative)==EditingFrame && IsWindowVisible(relative.window) && renameOk;
            SetWindowTextW(edit,L"  Driver relative  ");
            SendMessageW(list,WM_COMMAND,MAKEWPARAM(WindowNameEditId,EN_KILLFOCUS),reinterpret_cast<LPARAM>(edit));
            renameOk=relative.customName==L"Driver relative" && Section(relative)==section && renameOk;
            renameOk=Export(app.main,L"build\\qa\\overlay-naming.bmp") && renameOk;
            Load(); renameOk=relative.customName==L"Driver relative" && renameOk;
            SetWindowTextW(edit,savedName.c_str());
            SendMessageW(list,WM_COMMAND,MAKEWPARAM(WindowNameEditId,EN_KILLFOCUS),reinterpret_cast<LPARAM>(edit));
        }
        relative.customName=savedName; Save(); ShowPage(Page::Overlays);
        report<<"Overlay names: Window row editor, trimming, independent persistence and stable settings identity: "<<(renameOk?"PASS":"FAIL")<<"\n"; allOk=renameOk && allOk;
    }
    {
        // The Safety and iRating badge beside License and iRating, over drivers of every license class.
        auto& relative=First(RelativeKind); const auto savedTable=relative.table; const auto savedDrivers=app.session.drivers;
        const char* licenses[]={"A 3.45","B 2.81","C 3.12","D 1.97","R 2.50","A 4.20","B 3.66","C 2.04"}; const int ratings[]={3120,2215,1640,1105,860,4870,2790,1390};
        for(size_t i=0;i<app.session.drivers.size();++i) { app.session.drivers[i].license=licenses[i%8]; app.session.drivers[i].rating=ratings[i%8]; }
        relative.table.driverColumns[0]=relative.table.driverColumns[1]=true; relative.table.extraColumns[CombinedRatingColumn-BrandColumn]=true;
        relative.table.columnOrder={PositionColumn,NumberColumn,DriverColumn,LicenseColumn,IRatingColumn,CombinedRatingColumn,GapColumn};
        InvalidateModel(); Fit(relative); UpdateOverlays();
        const bool shot=Export(relative.window,L"build\\qa\\relative-ratings.bmp");
        relative.table=savedTable; app.session.drivers=savedDrivers; InvalidateModel(); Fit(relative); UpdateOverlays();
        report<<"Relative with License, iRating and Safety and iRating exported: "<<(shot?"PASS":"FAIL")<<"\n"; allOk=shot && allOk;
    }
    {
        // At the narrowest window every editor of an expanded row lies inside the visible list: the overlay's
        // size row, and header and footer of a table and of Fuel and Weather.
        bool fitOk=true; WINDOWPLACEMENT saved{sizeof(saved)}; GetWindowPlacement(app.main,&saved);
        ShowWindow(app.main,SW_RESTORE); SetWindowPos(app.main,nullptr,0,0,1,1,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE); // Clamped to the minimum size.
        auto Ascii=[](const std::wstring& text){ std::string ascii; for(wchar_t c:text) ascii+=static_cast<char>(c<128?c:'?'); return ascii; };
        auto check=[&](const std::wstring& title,int expected) {
            const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
            auto* rows=list?reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)):nullptr; int index=-1;
            if(rows) for(size_t i=0;i<rows->Rows().size() && index<0;++i) if(rows->Rows()[i].title==title) index=static_cast<int>(i);
            if(index<0) { fitOk=false; report<<"  no row "<<Ascii(title)<<"\n"; return; }
            rows->PressIconButton(index,0);
            RECT visible{},host{}; GetClientRect(list,&visible); MapWindowPoints(list,nullptr,reinterpret_cast<POINT*>(&visible),2);
            GetClientRect(ui.host.Handle(),&host); MapWindowPoints(ui.host.Handle(),nullptr,reinterpret_cast<POINT*>(&host),2);
            visible.right=std::min(visible.right,host.right); int editors=0;
            for(HWND child=GetWindow(list,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) if(IsWindowVisible(child)) {
                RECT r{}; GetWindowRect(child,&r); ++editors;
                if(r.left<visible.left || r.right>visible.right) { fitOk=false; report<<"  "<<Ascii(title)<<": editor ends at "<<r.right-visible.left<<" px of "<<visible.right-visible.left<<"\n"; }
            }
            if(editors!=expected) { fitOk=false; report<<"  "<<Ascii(title)<<": "<<editors<<" editors\n"; }
            rows->PressIconButton(index,0); // And collapsed again.
        };
        // Each overlay's name and the layout's name.
        for(auto& o:app.overlays) if(o.number==1) { OpenOverlay(o); check(L"Name",2); }
        ShowPage(Page::Overlays); check(L"Name",2);
        for(int kind:{RelativeKind,FuelKind,WeatherKind}) { OpenOverlay(First(kind)); const auto& b=First(kind).bands; const auto controls=[](const Slots& v){ return 4+3*static_cast<int>(v.left.size()+v.right.size()); }; check(L"Header",controls(b.headerMetrics)); check(L"Footer",controls(b.footer.metrics)); }
        for(int kind:{RelativeKind,StandingsKind}) { OpenOverlay(First(kind)); check(L"Status badges",5); }
        SetWindowPlacement(app.main,&saved); ShowPage(Page::Overlays);
        report<<"Expanded editors fit the narrowest window: "<<(fitOk?"PASS":"FAIL")<<"\n"; allOk=fitOk && allOk;
    }
    {
        // Opening an overlay's page shows it on the screen at once, the first time too: its pixels on the desktop change.
        bool shownOk=true; const auto savedLayouts=app.layouts; const Frame savedFrame=app.frame; const bool savedPreview=app.preview;
        const auto savedGroups=app.openLayoutGroups; app.openLayoutGroups={app.layout};
        app.preview=false; app.frame.connected=false; for(auto& l:app.layouts) l.condition=InCarCondition; AutoLayout(); ShowPage(Page::Overlays);
        auto pump=PumpFor;
        auto seen=[&](const Overlay& o,const char* how) { if(!SeenOnScreen(o,report,how)) shownOk=false; };
        // Its layout off, so the window is made on opening, twice; its layout on with nothing live, so a hidden window
        // waits; and straight from one overlay's page to the next.
        for(const bool composed:{false,true}) for(int pass=0;pass<4;++pass) {
            if(!pass) { for(auto& l:app.layouts) l.condition=InCarCondition; for(auto& o:app.overlays) o.place.backgroundOnly=composed; AutoLayout(); ShowPage(Page::Overlays); pump(50); }
            if(pass==2) { for(auto& l:app.layouts) l.condition=AlwaysCondition; AutoLayout(); ShowPage(Page::Overlays); pump(50); }
            const char* how=pass<2?(composed?"background only, layout off":"layout off"):(pass==2?(composed?"background only, layout on":"layout on"):(composed?"background only, one to the next":"one to the next"));
            Overlay* previous=nullptr;
            for(auto& o:app.overlays) if(o.number==1 && o.layout==app.layout && o.kind!=SideWarningKind) {
                pump(50);
                if(pass<2 && o.window) { shownOk=false; report<<"  "<<o.kind<<": window kept while its layout is off\n"; continue; }
                if(pass==3 && previous) { OpenOverlay(*previous); pump(150); }
                // The first pass presses the row's Settings button, as a click does; the others open the page directly.
                bool pressed=false;
                if(!pass) if(const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr)) {
                    auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA));
                    for(int i=0;i<static_cast<int>(rows->Rows().size()) && !pressed;++i) if(rows->Rows()[i].button==L"Settings" && rows->Rows()[i].title==Name(o)) { rows->PressButton(i); pressed=true; }
                }
                if(!pressed) OpenOverlay(o);
                pump(250); seen(o,how); previous=&o;
            }
        }
        for(auto& o:app.overlays) o.place.backgroundOnly=false;
        app.openLayoutGroups=savedGroups; app.layouts=savedLayouts; app.frame=savedFrame; app.preview=savedPreview; AutoLayout(); UpdateOverlays();
        report<<"Opening an overlay's page shows it on the screen, the first time too: "<<(shownOk?"PASS":"FAIL")<<"\n"; allOk=shownOk && allOk;
    }
    {
        // Shortcuts change in their row: click, press a combination; Esc cancels, Backspace turns it off, the reset arrow
        // appears only on a changed one and restores the default.
        bool keysOk=true; const auto savedKeys=app.hotkeys;
        ShowPage(Page::Settings);
        const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
        auto* rows=list?reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)):nullptr;
        const HWND field=FindWindowExW(ui.host.Content(),nullptr,HOTKEY_CLASSW,nullptr);
        auto row=[&](const wchar_t* title){ if(rows) for(int i=0;i<static_cast<int>(rows->Rows().size());++i) if(rows->Rows()[i].title==title) return i; return -1; };
        const int move=row(L"Move overlays");
        keysOk=rows && field && move>=0 && row(L"Open settings")>=0 && rows->Rows()[move].button==HotkeyText(DefaultHotkeys[0]) && rows->Rows()[move].iconButtons==std::vector<wchar_t>{0} && keysOk;
        if(keysOk) {
            rows->ScrollIntoView(row(L"Next event in Race Control"));
            rows->PressButton(move); keysOk=GetFocus()==field && rows->Rows()[move].button.find(L"Press")==0 && keysOk;
            keysOk=Export(app.main,L"build\\qa\\main-shortcuts.bmp") && keysOk;
            const WORD chosen=static_cast<WORD>(((HOTKEYF_CONTROL|HOTKEYF_ALT)<<8)|'J');
            SendMessageW(field,HKM_SETHOTKEY,chosen,0); SendMessageW(ui.host.Content(),WM_COMMAND,MAKEWPARAM(200,EN_CHANGE),reinterpret_cast<LPARAM>(field));
            keysOk=app.hotkeys[0]==chosen && GetFocus()!=field && rows->Rows()[move].button==HotkeyText(chosen) && rows->Rows()[move].iconButtons[0]==Glyph::Reset && keysOk;
            rows->PressButton(move); SendMessageW(field,WM_KEYDOWN,VK_ESCAPE,0); keysOk=app.hotkeys[0]==chosen && GetFocus()!=field && keysOk;
            rows->PressButton(move); SendMessageW(field,WM_KEYDOWN,VK_BACK,0); keysOk=app.hotkeys[0]==0 && rows->Rows()[move].button==L"Off" && keysOk;
            // An F key alone, which the field itself would turn into Ctrl+Alt+F6; the row says iRacing loses it.
            rows->PressButton(move); SendMessageW(field,WM_KEYDOWN,VK_F6,0);
            keysOk=app.hotkeys[0]==VK_F6 && rows->Rows()[move].button==L"F6" && rows->Rows()[move].detail.find(L"iRacing no longer gets F6")!=std::wstring::npos && keysOk;
            rows->PressIconButton(move,0); keysOk=app.hotkeys[0]==DefaultHotkeys[0] && rows->Rows()[move].iconButtons[0]==0 && keysOk;
        }
        app.hotkeys=savedKeys; RegisterHotkeys(); Save(); ShowPage(Page::Overlays);
        report<<"Shortcuts change, cancel, turn off and reset in their row: "<<(keysOk?"PASS":"FAIL")<<"\n"; allOk=keysOk && allOk;
    }
    {
        // Design rule: from the right expand, sort arrows, toggle, then a text button, each in one column per group;
        // a row with only a text button (Add, Reset) has it at the far right.
        bool alignOk=true; int toggles=0;
        auto aligned=[&](const char* page) {
            const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
            auto* rows=list?reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)):nullptr;
            if(!rows) { alignOk=false; report<<"  no list on "<<page<<"\n"; return; }
            LONG column=-1,buttons=-1,rightmost=0;
            const int count=static_cast<int>(rows->Rows().size());
            for(int i=0;i<count;++i) { const RECT toggle=rows->ToggleRect(i); rightmost=std::max(rightmost,toggle.right); }
            for(int i=0;i<count;++i) {
                const auto& row=rows->Rows()[i];
                if(row.header) {
                    if(row.title==L"When it shows") { report<<"  unexpected help section on "<<page<<"\n"; alignOk=false; }
                    column=buttons=-1; continue;
                }
                const RECT toggle=rows->ToggleRect(i), button=rows->ButtonRect(i);
                if(toggle.right>toggle.left) {
                    ++toggles;
                    if(column<0) column=toggle.right;
                    else if(toggle.right!=column) { alignOk=false; report<<"  "<<page<<": toggle in row "<<i<<" ends at "<<toggle.right<<", others at "<<column<<"\n"; }
                    if(button.right>button.left && button.right>toggle.left) { alignOk=false; report<<"  "<<page<<": button in row "<<i<<" is not left of its toggle\n"; }
                }
                if(button.right<=button.left) continue;
                if(row.toggle<0 && row.iconButtons.empty()) {
                    // Only a button: at the far right, past every toggle.
                    if(button.right<rightmost) { alignOk=false; report<<"  "<<page<<": button-only row "<<i<<" is not at the far right\n"; }
                    continue;
                }
                if(buttons<0) buttons=button.right;
                else if(button.right!=buttons) { alignOk=false; report<<"  "<<page<<": button in row "<<i<<" ends at "<<button.right<<", others at "<<buttons<<"\n"; }
            }
        };
        ShowPage(Page::Overlays); aligned("Overlays");
        ShowPage(Page::Settings); aligned("Settings");
        constexpr const char* pages[]={"Relative","Standings","Fuel Calculator","Pit Assist","Weather","Track Map","Side by Side","Radar","Traffic","Adjustments","Stream Cover","Lap Times","Driving Indicators","Race Alerts"};
        static_assert(std::size(pages)==OverlayCount);
        for(int kind=0;kind<OverlayCount;++kind) { OpenOverlay(First(kind)); aligned(pages[kind]); }
        ShowPage(Page::Overlays);
        report<<"Expand, toggle and button in order and in columns in every settings list: "<<(alignOk && toggles>40?"PASS":"FAIL")<<"\n"; allOk=alignOk && toggles>40 && allOk;
    }
    {
        // Every telemetry and overlay rate combination keeps its rate over a minute of jittered ticks, and a pause restarts without a burst.
        bool ratesOk=true;
        for(int telemetry:{1,2,5,10,15,20}) for(int rate:OverlayRates) {
            const int timer=1000/std::max(telemetry,rate), period=1000/rate; ULONGLONG due=0; int count=0;
            for(int tick=0;tick*timer<60000;++tick) { if(RefreshDue(due,static_cast<ULONGLONG>(tick*timer+(tick*7919)%(timer/4+1)),period,timer/2)) ++count; }
            const double hz=count/60.0;
            if(std::abs(hz-1000.0/period)>.03*rate) { ratesOk=false; report<<"  rate "<<rate<<" Hz on a "<<timer<<" ms timer: "<<hz<<" Hz\n"; }
            // Five seconds without ticks: the next tick refreshes once and the following ticks keep the rate.
            const ULONGLONG resume=60000+5000; int burst=0;
            for(int tick=0;tick<3;++tick) burst+=RefreshDue(due,resume+tick,period,timer/2);
            ratesOk=burst==1 && ratesOk;
        }
        // Paced by iRacing's 60 frames a second, every rate refreshes on whole frames at even intervals.
        const Frame savedFrame=app.frame; const bool savedPreview=app.preview; Overlay& paced=First(RelativeKind);
        app.preview=false; app.frame.connected=true; app.frame.tickRate=60;
        for(int rate:OverlayRates) {
            paced.due=1; paced.slot=-1; std::vector<int> at;
            for(int tick=1200;tick<1320;++tick) { app.frame.tick=tick; if(OverlayDue(paced,rate)) at.push_back(tick); }
            bool even=at.size()==static_cast<size_t>(2*rate);
            for(size_t i=1;i<at.size();++i) even=at[i]-at[i-1]==60/rate && even;
            if(!even) { ratesOk=false; report<<"  rate "<<rate<<" Hz on iRacing frames: "<<at.size()<<" refreshes in 2 s\n"; }
        }
        app.frame=savedFrame; app.preview=savedPreview; paced.due=0;
        report<<"Overlay rates on every telemetry rate, with jitter and pauses, and on iRacing frames: "<<(ratesOk?"PASS":"FAIL")<<"\n"; allOk=ratesOk && allOk;
    }
    {
        // Choices in a row: where an overlay shows, gap decimals, and the overlays bar's own switches.
        bool choiceOk=true; auto& relative=First(RelativeKind); const Placement savedPlace=relative.place; const int savedDecimals=relative.table.gapDecimals;
        auto list=[]{ const HWND handle=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr); return handle?reinterpret_cast<RowList*>(GetWindowLongPtrW(handle,GWLP_USERDATA)):nullptr; };
        auto find=[&](const wchar_t* title){ if(auto* rows=list()) for(int i=0;i<static_cast<int>(rows->Rows().size());++i) if(rows->Rows()[i].title==title) return i; return -1; };
        auto& alert=First(RaceAlertsKind);
        const auto oldAlert=alert.alerts,oldRelative=relative.alerts;
        const auto savedAlertPlace=alert.place;
        alert.place.enabled=alert.place.spout=false;
        bool alertsOk=true;
        for(auto* o:{&relative,&alert}) {
            OpenOverlay(*o);
            for(int i:{FasterGroup,AfterTraffic,SlowAhead}) {
                int row=find(AlertTitles[i]);
                if(o==&alert && i==FasterGroup) {
                    alertsOk=row<0 && alertsOk;
                    continue;
                }
                if(row<0 || !list()->Rows()[row].buttonEnabled) { alertsOk=false; continue; }
                list()->ScrollIntoView(row);
                list()->PressButton(row);
                const auto message=RaceNotice(*o);
                alertsOk=IsWindowVisible(o->window) && message.type==i && std::any_of(o->scene.begin(),o->scene.end(),[&](const DrawCommand& c){ return c.text==message.text; }) && alertsOk;
                if(o==&alert && i==SlowAhead)
                    alertsOk=Export(app.main,L"build\\qa\\race-alerts-settings.bmp") && alertsOk;
            }
            SetRaceAlert(*o,SlowAhead,RowList::kToggled,false);
            alertsOk=RaceNotice(*o).type<0 && !o->alerts[SlowAhead] && alertsOk;
            o->alertSample=-1;
            if(o==&relative) alertsOk=alert.alerts[SlowAhead] && alertsOk;
        }
        relative.alerts={true,true,false}; alert.alerts={false,false,true};
        Save(); relative.alerts.fill(true); alert.alerts.fill(true); Load();
        alertsOk=relative.alerts[FasterGroup] && !relative.alerts[SlowAhead] && !alert.alerts[FasterGroup] &&
            !alert.alerts[AfterTraffic] && alert.alerts[SlowAhead] && alertsOk;
        alert.alerts=oldAlert; relative.alerts=oldRelative; alert.place=savedAlertPlace; Save();
        report<<"Race Alerts and Relative: independent switches, two and three preview buttons respectively, disabled preview: "<<(alertsOk?"PASS":"FAIL")<<"\n";
        allOk=alertsOk && allOk;
        OpenOverlay(relative);
        int shows=find(L"Output"); choiceOk=shows>=0 && list()->Rows()[shows].choices.size()==4 && choiceOk;
        if(shows>=0) {
            list()->PressChoice(shows,2); choiceOk=!relative.place.enabled && relative.place.spout && choiceOk;
            shows=find(L"Output"); choiceOk=list()->Rows()[shows].choice==2 && find(L"OBS alpha")>=0 && choiceOk;
            list()->PressChoice(shows,1); choiceOk=relative.place.enabled && !relative.place.spout && find(L"OBS alpha")<0 && choiceOk;
        }
        const int decimals=find(L"Gap decimals"); if(decimals>=0) { list()->PressChoice(decimals,3); choiceOk=relative.table.gapDecimals==3 && choiceOk; } else choiceOk=false;
        const int corner=find(L"Anchor corner"); if(corner>=0) { list()->PressChoice(corner,3); choiceOk=relative.place.growLeft && relative.place.growUp && choiceOk; } else choiceOk=false;
        relative.place=savedPlace; relative.table.gapDecimals=savedDecimals; Fit(relative); Save();
        ShowPage(Page::Settings); choiceOk=find(L"Fuel use per lap")>=0 && choiceOk;
        OpenOverlay(First(LapTimesKind)); choiceOk=find(L"Lap reference")>=0 && choiceOk;
        OpenOverlay(First(AdjustmentsKind)); choiceOk=find(L"Display duration")>=0 && choiceOk;
        auto& cover=First(StreamCoverKind); const auto image=cover.cover.image;
        cover.cover.image=L"build\\qa\\main-overlays.bmp"; OpenOverlay(cover);
        choiceOk=find(L"Aspect ratio")>=0 && choiceOk;
        cover.cover.image=image;
        ShowPage(Page::Overlays);
        const bool savedEdit=app.edit; SendMessageW(app.main,WM_COMMAND,MAKEWPARAM(StatusButtonId,0),0);
        choiceOk=app.edit!=savedEdit && choiceOk; if(app.edit!=savedEdit) ToggleEdit();
        ShowPage(Page::Overlays);
        report<<"Choices in rows: Output, OBS alpha, gap decimals, anchor corner and the status bar's Move: "<<(choiceOk?"PASS":"FAIL")<<"\n"; allOk=choiceOk && allOk;
    }
    {
        // Beside an overlay's page and the layouts, the list of its layout's overlays: the layout marked on the
        // layouts, the open overlay on its page, the mark following when another opens; not on Settings.
        bool paneOk=true; ShowPage(Page::Settings); paneOk=ui.pane && !IsWindowVisible(ui.pane) && paneOk;
        ShowPage(Page::Overlays); paneOk=IsWindowVisible(ui.pane) && paneOk;
        Overlay& first=First(RelativeKind); OpenOverlay(first); paneOk=ui.pane && IsWindowVisible(ui.pane) && paneOk;
        const HWND handle=ui.pane?FindWindowExW(ui.pane,nullptr,L"LaunchMateRowList",nullptr):nullptr;
        auto* rows=handle?reinterpret_cast<RowList*>(GetWindowLongPtrW(handle,GWLP_USERDATA)):nullptr;
        int marked=-1,other=-1;
        if(rows) for(int i=0;i<static_cast<int>(rows->Rows().size());++i) {
            if(rows->Rows()[i].selected) marked=i;
            if(rows->Rows()[i].title==Name(First(StandingsKind))) other=i;
        }
        paneOk=marked>=0 && rows->Rows()[marked].title==Name(first) && other>=0 && paneOk;
        OpenOverlay(First(StandingsKind)); marked=-1;
        if(rows) for(int i=0;i<static_cast<int>(rows->Rows().size());++i) if(rows->Rows()[i].selected) marked=i;
        paneOk=marked==other && paneOk;
        ShowPage(Page::Overlays); marked=-1;
        if(rows) for(int i=0;i<static_cast<int>(rows->Rows().size());++i) if(rows->Rows()[i].selected) marked=i;
        paneOk=marked>=0 && rows->Rows()[marked].title==ActiveLayout()->name && paneOk;
        // Overlays in the sidebar opens the overlay open last, its name the only title.
        SendMessageW(app.main,WM_COMMAND,MAKEWPARAM(NavOverlaysId,0),0);
        paneOk=ui.page==Page::Overlay && ui.overlay==&First(StandingsKind) && !IsWindowVisible(ui.hint) && paneOk;
        // Size and opacity are sliders, in steps of 5 and within their range.
        {
            Overlay& standings=First(StandingsKind); const int scale=standings.place.scale, opacity=standings.place.opacity;
            const HWND page=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
            auto* list=page?reinterpret_cast<RowList*>(GetWindowLongPtrW(page,GWLP_USERDATA)):nullptr;
            int size=-1,fade=-1;
            if(list) for(int i=0;i<static_cast<int>(list->Rows().size());++i) { if(list->Rows()[i].title==L"Size") size=i; if(list->Rows()[i].title==L"Opacity") fade=i; }
            paneOk=list && size>=0 && fade>=0 && paneOk;
            if(paneOk) {
                list->SlideTo(size,125); paneOk=standings.place.scale==125 && paneOk;
                list->SlideTo(size,400); paneOk=standings.place.scale==150 && paneOk;
                list->SlideTo(fade,55); paneOk=standings.place.opacity==55 && paneOk;
                list->SlideTo(size,scale); list->SlideTo(fade,opacity);
            }
            paneOk=standings.place.scale==scale && standings.place.opacity==opacity && paneOk;
        }
        ShowPage(Page::Overlays);
        report<<"Overlay list beside overlay pages and layouts, the open one marked, Overlays opening the last: "<<(paneOk?"PASS":"FAIL")<<"\n"; allOk=paneOk && allOk;
    }
    {
        // The dark theme: chosen in its row, stored, the pages and Race Control drawn in it; then light again.
        bool darkOk=true;
        ShowPage(Page::Settings);
        const HWND handle=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
        auto* rows=handle?reinterpret_cast<RowList*>(GetWindowLongPtrW(handle,GWLP_USERDATA)):nullptr; int theme=-1;
        if(rows) for(int i=0;i<static_cast<int>(rows->Rows().size()) && theme<0;++i) if(rows->Rows()[i].title==L"Theme") theme=i;
        darkOk=theme>=0 && darkOk;
        if(theme>=0) rows->PressChoice(theme,2);
        darkOk=app.theme==2 && UiTheme::Dark && UiTheme::Background==UiTheme::DarkPalette.background && darkOk;
        app.theme=1; Load(); darkOk=app.theme==2 && darkOk;
        ShowPage(Page::Overlays); darkOk=Export(app.main,L"build\\qa\\main-dark-overlays.bmp") && darkOk;
        OpenOverlay(First(RelativeKind)); darkOk=Export(app.main,L"build\\qa\\main-dark-relative.bmp") && darkOk;
        ShowPage(Page::Settings); darkOk=Export(app.main,L"build\\qa\\main-dark-settings.bmp") && darkOk;
        OpenRaceControl(); darkOk=Export(raceControl.window,L"build\\qa\\race-control-dark.bmp") && darkOk; CloseRaceControl();
        {
            // A header value and an open column row in mid-drag; Esc puts them back.
            auto& o=First(StandingsKind); OpenOverlay(o);
            const HWND window=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr); auto* list=reinterpret_cast<RowList*>(GetWindowLongPtrW(window,GWLP_USERDATA));
            const int dpi=GetDpiForWindow(window); int header=-1,open=-1;
            for(size_t i=0;i<list->Rows().size();++i) { if(list->Rows()[i].title==L"Header") header=static_cast<int>(i); if(list->Rows()[i].title==L"Sector times") open=static_cast<int>(i); }
            list->PressIconButton(header,0); list->ScrollIntoView(header);
            const HWND grip=GetDlgItem(window,BandGripId);
            if(grip) {
                SendMessageW(grip,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,5)); SendMessageW(grip,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(MulDiv(200,dpi,96),MulDiv(22,dpi,96)));
                PumpFor(250); darkOk=Export(app.main,L"build\\qa\\header-values-drag-dark.bmp") && darkOk;
                SendMessageW(grip,WM_KEYDOWN,VK_ESCAPE,0); PumpFor(400);
            } else darkOk=false;
            list->PressIconButton(header,0); list->PressIconButton(open,0); list->ScrollIntoView(open);
            const RECT row=list->RowRect(open); const int x=MulDiv(18,dpi,96),y=(row.top+row.bottom)/2;
            SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y)); SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x,y-MulDiv(90,dpi,96)));
            PumpFor(250); darkOk=Export(app.main,L"build\\qa\\rows-drag-dark.bmp") && darkOk;
            SendMessageW(window,WM_KEYDOWN,VK_ESCAPE,0); PumpFor(400); ShowPage(Page::Overlays);
        }
        app.theme=1; ApplyTheme(); Save(); darkOk=!UiTheme::Dark && UiTheme::Background==UiTheme::LightPalette.background && darkOk;
        ShowPage(Page::Overlays);
        report<<"Dark theme: chosen, stored, pages and Race Control drawn, light again: "<<(darkOk?"PASS":"FAIL")<<"\n"; allOk=darkOk && allOk;
    }
    {
        // Rings outside the overlay: red on the one whose page is open, dashed yellow while moving; none on the Pit Assist; square corners on request.
        bool bordersOk=true; auto& relative=First(RelativeKind);
        auto ringAround=[](const Overlay& o) {
            RECT inner{},outer{}; GetWindowRect(o.window,&inner); GetWindowRect(o.frame,&outer); const int thick=MulDiv(FrameWidth,GetDpiForWindow(o.window),96);
            return o.frame && IsWindowVisible(o.frame) && outer.left==inner.left-thick && outer.top==inner.top-thick && outer.right==inner.right+thick && outer.bottom==inner.bottom+thick;
        };
        OpenOverlay(relative); UpdateWindow(app.main);
        bordersOk=Editing(relative) && !Editing(First(StandingsKind)) && FrameStyleOf(relative)==EditingFrame && ringAround(relative) && bordersOk;
        bordersOk=(!First(StandingsKind).frame || !IsWindowVisible(First(StandingsKind).frame)) && Export(relative.frame,L"build\\qa\\border-editing.bmp") && bordersOk;
        ShowPage(Page::Overlays); bordersOk=!Editing(relative) && !IsWindowVisible(relative.frame) && bordersOk;
        app.edit=true; UpdateOverlays(); bordersOk=FrameStyleOf(relative)==MovingFrame && ringAround(relative) && ringAround(First(StandingsKind)) && Export(relative.frame,L"build\\qa\\border-moving.bmp") && Export(relative.window,L"build\\qa\\border-overlay.bmp") && bordersOk;
        app.edit=false; UpdateOverlays(); bordersOk=!IsWindowVisible(relative.frame) && bordersOk;
        bordersOk=Export(First(PitLimiterKind).window,L"build\\qa\\border-pit-limiter.bmp") && bordersOk;
        relative.place.rounded=false; Fit(relative); SettingChanged(); Load(); bordersOk=!relative.place.rounded && bordersOk;
        bordersOk=Export(relative.window,L"build\\qa\\border-square.bmp") && bordersOk;
        relative.place.rounded=true; Fit(relative); SettingChanged();
        report<<"Overlay borders while editing and moving, Pit Assist without border, square corners: "<<(bordersOk?"PASS":"FAIL")<<"\n"; allOk=bordersOk && allOk;
    }
    {
        const auto rosterSession=app.session; const auto rosterFrame=app.frame; const auto rosterOptions=First(StandingsKind).table.standings;
        app.session.type="Qualify"; app.session.results={}; for(auto& car:app.frame.cars) car=Car{};
        app.frame.camera=-1; app.frame.onTrack=true; First(StandingsKind).table.standings.ownClass=false; First(StandingsKind).table.standings.leaders=MaxCars;
        UpdateOverlays(); bool rosterOk=!Rows(First(1)).empty() && Rows(First(0)).size()==1 && Rows(First(0))[0].gap==0 && Rows(First(0))[0].car.position==0;
        Export(First(0).window,L"build\\qa\\relative-missing-progress.bmp"); Export(First(1).window,L"build\\qa\\qualifying-untimed.bmp");
        First(StandingsKind).table.standings.fallbackByRating=true; SettingChanged();
        Load(); rosterOk=First(StandingsKind).table.standings.fallbackByRating && rosterOk;
        app.session=rosterSession; app.frame=rosterFrame; First(StandingsKind).table.standings=rosterOptions; Save(); UpdateOverlays();
        report<<"Untimed qualifying roster, relative missing progress and sort preference persistence: "<<(rosterOk?"PASS":"FAIL")<<"\n"; allOk=rosterOk && allOk;
        const bool savedGained=First(StandingsKind).table.gained; const auto gainedGrid=app.session.gridPositions;
        First(StandingsKind).table.gained=false; Save(); const int gainedWidth=OverlayWidth(First(1));
        SetColumnVisible(First(StandingsKind),GainedColumn,true);
        Load(); bool gainedOk=First(StandingsKind).table.gained && ColumnVisible(First(1),14) && !ColumnVisible(First(0),14) && OverlayWidth(First(1))==gainedWidth+ColumnWidth(First(1),14);
        for(const auto& driver:app.session.drivers) app.session.gridPositions[driver.index]=driver.index+2;
        app.session.gridPositions[0]=3; app.session.gridPositions[1]=2;
        app.frame.cars[2].towing=true; UpdateOverlays();
        Export(First(1).window,L"build\\qa\\standings-gained-tow.bmp");
        app.frame.cars[2].towing=false;
        First(StandingsKind).table.gained=savedGained; app.session.gridPositions=gainedGrid; Save();
        report<<"Standings gained column settings: "<<(gainedOk?"PASS":"FAIL")<<"\n"; allOk=gainedOk && allOk;
        const auto savedSession=app.session; const auto savedFrame=app.frame; const auto savedOrder=First(1).table.columnOrder; const bool savedLaps=First(StandingsKind).table.laps;
        First(StandingsKind).table.laps=false; Save(); UpdateOverlays(); const int before=OverlayWidth(First(1));
        SetColumnVisible(First(StandingsKind),LapsColumn,true);
        Load(); bool lapsOk=First(StandingsKind).table.laps && OverlayWidth(First(1))==before+ColumnWidth(First(1),13) && ColumnVisible(First(1),13) && !ColumnVisible(First(0),13);
        Row row; row.driver.index=0; row.car.completed=5; row.car.lap=7; lapsOk=CompletedLaps(row)==L"5" && lapsOk;
        row.car.completed=-1; row.car.lap=1; lapsOk=CompletedLaps(row)==L"0" && lapsOk;
        row.car.lap=-1; app.session.number=app.frame.session; app.session.results[0].completed=9; lapsOk=CompletedLaps(row)==L"9" && lapsOk;
        app.session.number=app.frame.session+1; lapsOk=CompletedLaps(row)==L"—" && lapsOk;
        app.session=savedSession;
        app.frame.cars[0].completed=6; app.frame.cars[0].lap=7;
        UpdateOverlays(); lapsOk=Export(First(1).window,L"build\\qa\\standings-laps.bmp") && lapsOk;
        OpenOverlay(First(StandingsKind)); lapsOk=Export(app.main,L"build\\qa\\standings-laps-settings.bmp") && lapsOk;
        const int index=static_cast<int>(std::find(First(1).table.columnOrder.begin(),First(1).table.columnOrder.end(),LapsColumn)-First(1).table.columnOrder.begin());
        for(int step=0;step<index;++step) MoveInOrder(First(1).table.columnOrder,LapsColumn,-1);
        Load(); lapsOk=First(1).table.columnOrder.front()==13 && First(StandingsKind).table.laps && lapsOk;
        lapsOk=Export(First(1).window,L"build\\qa\\standings-laps-first.bmp") && lapsOk;
        SetColumnVisible(First(StandingsKind),LapsColumn,false);
        lapsOk=!First(StandingsKind).table.laps && OverlayWidth(First(1))==before && lapsOk;
        app.session=savedSession; app.frame=savedFrame; First(1).table.columnOrder=savedOrder; First(StandingsKind).table.laps=savedLaps; Save(); UpdateOverlays();
        report<<"Standings completed laps: toggle, width, persistence, column order, live count, zero laps, session fallback and missing data: "<<(lapsOk?"PASS":"FAIL")<<"\n"; allOk=lapsOk && allOk;
    }
    {
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
        for(int kind:{1,4}) {
            auto& overlay=First(kind); InvalidateModel(); RefreshOverlay(overlay);
            const DWORD handles=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
            LARGE_INTEGER begin{},end{}; QueryPerformanceCounter(&begin);
            for(int pass=0;pass<300;++pass) { overlay.scene.clear(); InvalidateModel(); RefreshOverlay(overlay); }
            GdiFlush(); QueryPerformanceCounter(&end);
            report<<"Full scene + paint benchmark kind "<<kind<<": "<<(end.QuadPart-begin.QuadPart)*1000000.0/frequency.QuadPart/300<<" us; GDI handle delta "<<(static_cast<int>(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS))-static_cast<int>(handles))<<"\n";
        }
    }
    {
        const auto savedFrame=app.frame; const auto savedSession=app.session; const int savedRows=First(RelativeKind).table.rows; const bool savedHide=First(RelativeKind).table.hidePit;
        bool centerOk=true;
        First(RelativeKind).table.rows=9; First(RelativeKind).table.hidePit=true; app.session.type="Practice";
        for(const auto& driver:app.session.drivers) if(driver.index!=app.frame.player) app.frame.cars[driver.index].surface=-1;
        app.frame.cars[app.frame.player].pit=true;
        UpdateOverlays(); centerOk=Export(First(0).window,L"build\\qa\\relative-centered-alone.bmp") && centerOk;
        auto& overlay=First(0); const int centerDpi=GetDpiForWindow(overlay.window),factor=centerDpi*overlay.place.scale;
        const int midY=MulDiv(TableRowsTop(First(0))+(First(RelativeKind).table.rows/2)*27+13-(ShowOverlayHeader(First(0))?0:32),factor,9600);
        centerOk=GetPixel(overlay.dc,MulDiv(8,factor,9600),midY)==Ink::OwnRowStrong && centerOk;
        app.frame=savedFrame; app.session=savedSession; app.session.type="Practice";
        app.frame.incidents=18; app.frame.incidentsKnown=true; app.session.incidentLimit=25; First(0).bands.footer.metrics={{TrackMetric},{IncidentsMetric}};
        UpdateOverlays(); centerOk=FooterValue(2)==L"18x" && centerOk;
        centerOk=Export(First(0).window,L"build\\qa\\relative-practice-colors.bmp") && centerOk;
        First(RelativeKind).table.rows=savedRows; First(RelativeKind).table.hidePit=savedHide; app.frame=savedFrame; app.session=savedSession; Save(); UpdateOverlays();
        report<<"Relative center with empty slots and reference in pit; practice footer has incidents without race limit: "<<(centerOk?"PASS":"FAIL")<<"\n"; allOk=centerOk && allOk;
    }
    const double savedCapacity=app.session.fuelCapacity,savedFuel=app.frame.fuel;
    app.session.fuelCapacity=100; UpdateOverlays();
    auto fuelSummary=CalculatePitWindow(app.session,app.frame,Plan().lapsToFinish,Plan().estimates[5].consumption,Plan().prediction.ownPace);
    ok=fuelSummary.openNow && fuelSummary.timeEmpty>0 && fuelSummary.fuelAtEnd<0 && ok;
    ok=Export(First(2).window,L"build\\qa\\fuel-open.bmp") && ok;
    {
        // The footer adds its band below the target rows.
        const int before=BaseHeight(First(FuelKind));
        First(FuelKind).bands.footer.enabled=true; SettingChanged();
        ok=BaseHeight(First(FuelKind))==before+FooterHeight(First(FuelKind)) && Export(First(2).window,L"build\\qa\\fuel-footer.bmp") && ok;
        First(FuelKind).bands.footer.enabled=false; SettingChanged();
        // Pit window below the timeline: the cards split into two rows of 104; the order survives a reload.
        auto& fuel=First(FuelKind); const int paired=BaseHeight(fuel);
        ok=MoveInOrder(fuel.fuel.order,WindowCard,1) && BaseHeight(fuel)==paired+104 && ok;
        MoveInOrder(fuel.fuel.order,TankModule,2); Load();
        ok=First(FuelKind).fuel.order==std::vector<int>{LeaderDistanceModule,FiguresModule,TankModule,OwnLapsModule,WhiteFlagTimeModule,HistoryModule,RefuelCard,ShorterCard,TimelineModule,WindowCard,PitExitModule,OneShorterRow,TargetRow,OneLongerRow,TwoLongerRow} && BaseHeight(First(FuelKind))==paired+104 && ok;
        ok=Export(First(FuelKind).window,L"build\\qa\\fuel-reordered.bmp") && ok;
        auto& weather=First(WeatherKind); const int weatherHeight=BaseHeight(weather);
        ok=MoveInOrder(weather.weather.order,ConditionModule,3) && BaseHeight(weather)==weatherHeight && ok;
        Load(); ok=First(WeatherKind).weather.order[3]==ConditionModule && Export(First(WeatherKind).window,L"build\\qa\\weather-reordered.bmp") && ok;
        First(FuelKind).fuel.order=FuelOrder; First(WeatherKind).weather.order=WeatherOrder; SettingChanged();
        // Caution marks: off by default and switched inside the expanded "Last 10 laps" row, not as a row of their own.
        ok=!FuelModules[CautionMarks].on && !FuelModules[LeaderDistanceModule].on && !FuelModules[WhiteFlagTimeModule].on && ok; // Leader rows start off too.
        OpenOverlay(First(FuelKind));
        if(const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr)) {
            auto* rows=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)); int history=-1;
            for(size_t i=0;i<rows->Rows().size();++i) {
                ok=rows->Rows()[i].title!=FuelModules[CautionMarks].title && ok;
                if(rows->Rows()[i].title==FuelModules[HistoryModule].title) history=static_cast<int>(i);
            }
            ok=history>=0 && ok;
            if(history>=0) {
                rows->PressIconButton(history,0); bool check=false;
                for(HWND child=GetWindow(list,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
                    wchar_t text[64]{}; GetWindowTextW(child,text,64);
                    check=check || (IsWindowVisible(child) && std::wstring(text)==FuelModules[CautionMarks].title);
                }
                ok=check && ok; rows->PressIconButton(history,0);
            }
        } else ok=false;
    }
    app.frame.fuel=50; UpdateOverlays();
    fuelSummary=CalculatePitWindow(app.session,app.frame,Plan().lapsToFinish,Plan().estimates[5].consumption);
    ok=fuelSummary.stops==0 && fuelSummary.fuelAtEnd>0 && ok;
    ok=Export(First(2).window,L"build\\qa\\fuel-surplus.bmp") && ok;
    {
        // With no stop needed: the fuel left at the finish in the card, the tank bar's legend, the header pill and its own metric.
        auto& fuel=First(FuelKind); const auto window=FuelWindow();
        auto shows=[&](const std::wstring& text){ return std::any_of(fuel.scene.begin(),fuel.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Text && c.text.find(text)!=std::wstring::npos; }); };
        const auto spare=SignedLitres(window.fuelAtEnd);
        bool finishOk=window.status==PitWindowStatus::NoStopNeeded && spare.rfind(L"+",0)==0 && shows(L"AT FINISH") && shows(L"laps spare") && shows(L"Spare ") && !shows(L"REFUEL TO FINISH");
        finishOk=FooterValue(StopsNeededMetric)==L"NO STOP \u00B7 "+spare && FooterValue(FuelAtFinishMetric)==L"At finish "+spare && finishOk;
        // 1.2 L short over 12.6 laps: saving 0.09 L a lap instead of a stop is shown under the refuel.
        app.frame.fuel=38; UpdateOverlays();
        finishOk=shows(L"REFUEL TO FINISH") && shows(L"or save 0.09 L/lap") && Export(fuel.window,L"build\\qa\\fuel-save.bmp") && finishOk;
        app.frame.fuel=50; UpdateOverlays();
        report<<"Fuel at the finish: card, tank bar, header pill and metric: "<<(finishOk?"PASS":"FAIL")<<"\n"; allOk=finishOk && allOk;
    }
    app.session.fuelCapacity=14; app.frame.fuel=12; UpdateOverlays();
    fuelSummary=CalculatePitWindow(app.session,app.frame,Plan().lapsToFinish,Plan().estimates[5].consumption);
    ok=fuelSummary.stops==3 && ok;
    ok=Export(First(2).window,L"build\\qa\\fuel-three-stops.bmp") && ok;
    app.session.fuelCapacity=-1; UpdateOverlays();
    fuelSummary=CalculatePitWindow(app.session,app.frame,Plan().lapsToFinish,Plan().estimates[5].consumption);
    ok=fuelSummary.status==PitWindowStatus::Unavailable && !fuelSummary.openNow && ok;
    ok=Export(First(2).window,L"build\\qa\\fuel-window-unknown.bmp") && ok;
    app.session.fuelCapacity=savedCapacity; app.frame.fuel=savedFuel; UpdateOverlays();
    report<<"Fuel time empty, signed finish fuel, open/closed text and three-stop UI: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
    for(int kind=0;kind<OverlayCount;++kind) {
        OpenOverlay(First(kind));
        ok=ui.page==Page::Overlay && ui.overlay==&First(kind) && ok;
        ok=Export(app.main,L"build\\qa\\settings-"+std::to_wstring(kind)+L".bmp")&&ok;
        if(kind==RelativeKind) {
            First(RelativeKind).table.rows=RelativeRowCount(6); SettingChanged();
            ok=First(RelativeKind).table.rows==7 && ok;
        } else if(kind==StandingsKind) {
            const int originalWidth=OverlayWidth(First(1)); First(StandingsKind).table.interval=false; Fit(First(1));
            SetColumnVisible(First(StandingsKind),IntervalColumn,true);
            ok=First(StandingsKind).table.interval && OverlayWidth(First(1))>=originalWidth && ok;
            First(StandingsKind).table.standings.liveGaps=true; SettingChanged();
            ok=First(StandingsKind).table.standings.liveGaps && ok; Save(); Load(); ok=First(StandingsKind).table.standings.liveGaps && ok;
            First(StandingsKind).table.standings.liveGaps=false; SettingChanged();
            ok=!First(StandingsKind).table.standings.liveGaps && ok;
            ok=Export(First(1).window,L"build\\qa\\standings-interval.bmp") && ok;
            First(StandingsKind).table.standings.leaders=2; First(StandingsKind).table.standings.ahead=1; First(StandingsKind).table.standings.behind=1; First(StandingsKind).table.standings.separateClasses=false; SettingChanged();
            const auto groups=SelectStandings(app.session,app.frame,First(StandingsKind).table.standings);
            ok=(!First(StandingsKind).table.standings.separateClasses && groups.size()==1 && groups[0].rows.size()==5 && First(RelativeKind).table.rows==7)&&ok;
            ok=Export(First(1).window,L"build\\qa\\standings-combined.bmp")&&ok;
            First(StandingsKind).table.standings.ownClass=true; SettingChanged();
            ok=First(StandingsKind).table.standings.ownClass && Rows(First(0)).size()<=7 && ok;
        } else if(kind==FuelKind) {
            First(FuelKind).fuel.figures[1]=false; SettingChanged(); ok=!First(FuelKind).fuel.figures[1] && ok;
            for(int i=0;i<FuelModuleCount;++i) { First(FuelKind).fuel.display[i]=false; SettingChanged(); }
            ok=HeightWithTitle(First(2))==32+40 && OverlayWidth(First(2))==FuelPanelWidth && ok;
            Save(); Load();
            ok=std::none_of(First(FuelKind).fuel.display.begin(),First(FuelKind).fuel.display.end(),[](bool value){return value;}) && ok;
            ok=Export(First(2).window,L"build\\qa\\fuel-compact.bmp") && ok;
            First(FuelKind).fuel.display.fill(true); SettingChanged();
            ok=HeightWithTitle(First(2))==32+112+52+104+104+46+16+4*24+4*32 && BaseHeight(First(2))==HeightWithTitle(First(2)) && ok; // The three cards share one row; four one-line modules.
            ok=Export(First(2).window,L"build\\qa\\fuel-all.bmp") && ok;
            First(FuelKind).fuel.strip=true; SettingChanged(); ok=Export(First(2).window,L"build\\qa\\fuel-strip.bmp") && ok;
            First(FuelKind).fuel.strip=false; SettingChanged();
            const auto savedFrame=app.frame; const double savedDistance=app.fuelPlan.lapsToFinish;
            app.frame.lapCompleted=7; app.frame.lapPct=.2; app.fuelPlan.lapsToFinish=12.02;
            ok=FuelFinishLap()==20 && ok;
            app.frame.lapPct=.99; ok=FuelFinishLap()==21 && ok;
            app.fuelPlan.lapsToFinish=0; ok=FuelFinishLap()==8 && ok;
            app.fuelPlan.lapsToFinish=-1; ok=FuelFinishLap()==-1 && ok;
            app.frame=savedFrame; app.fuelPlan.lapsToFinish=savedDistance;
        }
        if(IsTable(kind)) {
            SetColumnVisible(First(kind),PitStopColumn,true);
            ok=First(kind).table.driverColumns[5] && DriverValue(Rows(First(kind)).front(),5).find(L" s")!=std::wstring::npos && ok;
            ok=Export(First(kind).window,L"build\\qa\\pit-stop-"+std::to_wstring(kind)+L".bmp") && ok;
        }
    }
    ShowPage(Page::Overlays);
    OpenRaceControl(); UpdateRaceControl(true);
    ok=raceControl.window && !raceControl.rows.empty() && raceControl.events.size()==6 && ok;
    auto shown=[](int field){ return std::find(raceControl.columns.begin(),raceControl.columns.end(),field)!=raceControl.columns.end(); };
    ok=shown(5) && shown(8) && shown(RaceIncidentsField) && ok;
    for(const auto& row:raceControl.rows) {
        if(row.driver.index==1) ok=RaceCarStatus(row).text==L"Out" && ok;
        if(row.driver.index==2) ok=RaceCarStatus(row).text==L"Pit" && ok;
        if(row.driver.index==3) ok=RaceCarStatus(row).text.empty() && ok;
        if(row.driver.index==5) ok=RaceCarInactive(row) && RaceCarStatus(row).text==L"Inactive" && ok;
    }
    int chase=-1; for(int i=0;i<static_cast<int>(raceControl.cameras.size());++i) if(raceControl.cameras[i].name=="Far Chase") chase=i;
    SetRaceCamera(chase); ok=chase>=0 && RaceCameraGroup()==11 && ok;
    ok=Export(raceControl.window,L"build\\qa\\race-control.bmp") && ok;
    {
        bool splitOk=raceControl.splitter!=nullptr; const int savedSplit=raceControl.splitPermille;
        RECT savedBounds{}; GetWindowRect(raceControl.window,&savedBounds);
        const int dpi=GetDpiForWindow(raceControl.window); auto d=[&](int n){return MulDiv(n,dpi,96);};
        auto bounds=[&](HWND window) { RECT area{}; GetWindowRect(window,&area); MapWindowPoints(nullptr,raceControl.window,reinterpret_cast<POINT*>(&area),2); return area; };
        auto drag=[&](int target) {
            RECT grip{}; GetClientRect(raceControl.splitter,&grip);
            const int grab=grip.right/2;
            SendMessageW(raceControl.splitter,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(grab,10));
            splitOk=GetCapture()==raceControl.splitter && splitOk;
            RECT client{}; GetClientRect(raceControl.window,&client);
            POINT point{d(12)+MulDiv(client.right-3*d(12),target,1000)+grab,d(130)};
            MapWindowPoints(raceControl.window,raceControl.splitter,&point,1);
            SendMessageW(raceControl.splitter,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(point.x,point.y));
            SendMessageW(raceControl.splitter,WM_LBUTTONUP,0,0);
        };
        const int originalWidth=ListView_GetColumnWidth(raceControl.standings,0);
        ListView_SetColumnWidth(raceControl.standings,0,originalWidth+d(10));
        const auto originalRows=raceControl.rows; const auto originalEvents=raceControl.events;
        SetRaceSplit(560,false); drag(350);
        splitOk=std::abs(raceControl.splitPermille-350)<=1 && GetCapture()!=raceControl.splitter && !raceControl.splitDragging && splitOk;
        splitOk=ListView_GetColumnWidth(raceControl.standings,0)==originalWidth+d(10) && raceControl.rows.size()==originalRows.size() && raceControl.events.size()==originalEvents.size() && splitOk;
        const int dragged=raceControl.splitPermille; LoadRaceFields(); splitOk=raceControl.splitPermille==dragged && splitOk;
        CloseRaceControl(); OpenRaceControl(); splitOk=raceControl.splitPermille==dragged && splitOk;
        ok=Export(raceControl.window,L"build\\qa\\race-control-split-35.bmp") && ok;
        drag(700); splitOk=std::abs(raceControl.splitPermille-700)<=1 && splitOk;
        ok=Export(raceControl.window,L"build\\qa\\race-control-split-70.bmp") && ok;
        SendMessageW(raceControl.splitter,WM_LBUTTONDBLCLK,0,0); splitOk=raceControl.splitPermille==560 && splitOk;
        SendMessageW(raceControl.splitter,WM_KEYDOWN,VK_LEFT,0); splitOk=raceControl.splitPermille==550 && splitOk;
        SendMessageW(raceControl.splitter,WM_KEYDOWN,VK_HOME,0); splitOk=raceControl.splitPermille==560 && splitOk;
        SendMessageW(raceControl.splitter,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(2,10));
        SetRaceSplit(400,false); SendMessageW(raceControl.splitter,WM_KEYDOWN,VK_ESCAPE,0);
        splitOk=raceControl.splitPermille==560 && GetCapture()!=raceControl.splitter && splitOk;
        // Minimum window size, both drag limits and a visible car filter must keep the toolbar usable.
        SetWindowPos(raceControl.window,nullptr,0,0,d(900),d(520),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        SetRaceCarFilter(0);
        for(int target:{100,900}) {
            drag(target); const auto events=bounds(raceControl.feed), standings=bounds(raceControl.standings), separator=bounds(raceControl.splitter);
            splitOk=events.right-events.left>=d(240)-1 && standings.right-standings.left>=d(240)-1 && events.right<=separator.left && separator.right<=standings.left && splitOk;
            const auto filter=bounds(raceControl.filter.Handle()), camera=bounds(RaceItem(RaceCameraId)), pill=bounds(RaceItem(RaceCarPillId));
            const auto count=bounds(RaceItem(RaceCountId)), only=bounds(RaceItem(RaceOnlyCarId));
            splitOk=filter.right<=camera.left && pill.right<=count.left && count.right<=only.left && pill.bottom<=events.top && splitOk;
            const auto replay=bounds(raceControl.replay.Handle()), selected=bounds(RaceItem(RaceSelectedId)), watch=bounds(RaceItem(RaceWatchId));
            splitOk=replay.right<=selected.left && selected.right<=watch.left && splitOk;
        }
        ok=Export(raceControl.window,L"build\\qa\\race-control-split-narrow.bmp") && ok;
        SetRaceCarFilter(-1); SetRaceSplit(savedSplit,true);
        SetWindowPos(raceControl.window,nullptr,savedBounds.left,savedBounds.top,savedBounds.right-savedBounds.left,savedBounds.bottom-savedBounds.top,SWP_NOZORDER|SWP_NOACTIVATE);
        report<<"Race Control splitter: mouse, persisted ratio and reopen, minimum widths, stable columns, toolbar wrapping, keyboard, reset and cancel: "<<(splitOk?"PASS":"FAIL")<<"\n";
        allOk=splitOk && allOk;
    }
    if(raceControl.events.size()>0) {
        ReplayRaceEvent(0,5); ok=!raceControl.pendingNumber.empty() && raceControl.pendingGroup==11 && ok;
        KillTimer(raceControl.window,1); raceControl.pendingNumber.clear();
        SetRaceCamera(2);
        // Replay from 10 s, then a double-click on the selected event.
        SetRaceReplayMode(2); ListView_SetItemState(raceControl.feed,0,LVIS_SELECTED,LVIS_SELECTED);
        NMITEMACTIVATE open{}; open.hdr.hwndFrom=raceControl.feed; open.hdr.code=NM_DBLCLK; open.iItem=0;
        SendMessageW(raceControl.window,WM_NOTIFY,RaceFeedId,reinterpret_cast<LPARAM>(&open));
        ok=SelectedEventIndex()==0 && raceControl.pendingNumber==raceControl.events[0].number && raceControl.pendingGroup==12 && ok;
        KillTimer(raceControl.window,1); raceControl.pendingNumber.clear();
        CloseRaceControl(); OpenRaceControl(); ok=RaceCameraGroup()==12 && raceControl.replayMode==2 && raceControl.replay.Selected()==2 && ok;
        SetRaceReplayMode(1);
        SetRaceCamera(chase);
    }
    SetRaceEventFilter(1);
    ok=raceControl.events.size()==3 && std::all_of(raceControl.events.begin(),raceControl.events.end(),[](const RaceEvent& e){return EventCategory(e.type)==1;}) && ok;
    SetRaceEventFilter(3); ok=raceControl.events.size()==1 && raceControl.events.front().type==EventType::Overtake && ok;
    SetRaceEventFilter(0);
    {
        // Previous and Next walk the shown events in time order, whatever the sort, and replay each.
        bool stepOk=raceControl.events.size()>=3 && IsWindowEnabled(RaceItem(RacePreviousId)) && IsWindowEnabled(RaceItem(RaceNextId));
        std::vector<double> times; for(const auto& e:raceControl.events) times.push_back(e.time); std::sort(times.begin(),times.end());
        auto selectedTime=[]{ const int i=SelectedEventIndex(); return i<0?-1.0:raceControl.events[i].time; };
        ListView_SetItemState(raceControl.feed,-1,0,LVIS_SELECTED); raceControl.selectedEvent=0;
        SendMessageW(raceControl.window,WM_COMMAND,MAKEWPARAM(RaceNextId,BN_CLICKED),0); stepOk=selectedTime()==times.front() && !raceControl.pendingNumber.empty() && stepOk;
        SendMessageW(raceControl.window,WM_COMMAND,MAKEWPARAM(RaceNextId,BN_CLICKED),0); stepOk=selectedTime()==times[1] && stepOk;
        SendMessageW(raceControl.window,WM_COMMAND,MAKEWPARAM(RacePreviousId,BN_CLICKED),0); stepOk=selectedTime()==times.front() && stepOk;
        SendMessageW(raceControl.window,WM_COMMAND,MAKEWPARAM(RacePreviousId,BN_CLICKED),0); stepOk=selectedTime()==times.front() && raceControl.message.find(L"earliest")!=std::wstring::npos && stepOk;
        // A jump waits for iRacing; in the preview it has arrived at once and plays.
        SendMessageW(raceControl.window,WM_TIMER,1,0); stepOk=raceControl.pendingNumber.empty() && stepOk;
        // The shortcuts, Ctrl+Alt+Shift+Left / Right by default, do the same.
        stepOk=DefaultHotkeys[3]==(HotkeyAllModifiers|(HOTKEYF_EXT<<8)|VK_LEFT) && HotkeyText(DefaultHotkeys[4]).find(L"Ctrl+Alt+Shift+")==0 && stepOk;
        SendMessageW(app.main,WM_HOTKEY,5,0); stepOk=selectedTime()==times[1] && stepOk;
        SendMessageW(app.main,WM_HOTKEY,4,0); stepOk=selectedTime()==times.front() && stepOk;
        SendMessageW(raceControl.window,WM_TIMER,1,0);
        report<<"Race Control Previous / Next and their shortcuts step through events in time order: "<<(stepOk?"PASS":"FAIL")<<"\n"; allOk=stepOk && allOk;
    }
    SetRaceOnTop(true); ok=(GetWindowLongPtrW(raceControl.window,GWL_EXSTYLE)&WS_EX_TOPMOST) && ok;
    SetRaceOnTop(false); ok=!(GetWindowLongPtrW(raceControl.window,GWL_EXSTYLE)&WS_EX_TOPMOST) && ok;
    LoadRaceFields(); ok=!raceControl.onTop && ok;
    {
        // Watching live from outside the car is not a replay; behind live or another session is.
        Frame f; f.replay=true; f.session=f.replaySession=2; f.time=100; f.replayTime=99.5; ok=!ReviewingReplay(f) && ok;
        f.replayTime=90; ok=ReviewingReplay(f) && ok; f.replaySession=1; f.replayTime=99.5; ok=ReviewingReplay(f) && ok;
        // A paused replay may clear IsReplayPlaying; in the car is never a replay.
        f.replay=false; f.replaySession=2; f.replayTime=90; ok=ReviewingReplay(f) && ok;
        f.onTrack=true; f.replayTime=-1; ok=!ReviewingReplay(f) && ok;
    }
    // A DPI change swaps fonts; the segmented controls must follow instead of keeping a deleted one.
    RaceControlFonts(); ApplyRaceControlFonts();
    for(HWND segmented:{raceControl.filter.Handle(),raceControl.replay.Handle()}) ok=reinterpret_cast<HFONT>(SendMessageW(segmented,WM_GETFONT,0,0))==raceControl.font && ok;
    SendMessageW(raceControl.window,WM_CLOSE,0,0); ok=!IsWindowVisible(raceControl.window) && ok;
    OpenRaceControl(); ok=IsWindowVisible(raceControl.window) && ok;
    NMITEMACTIVATE click{}; click.hdr.hwndFrom=raceControl.standings; click.hdr.code=NM_DBLCLK; click.iItem=0;
    ListView_SetItemState(raceControl.standings,0,LVIS_SELECTED,LVIS_SELECTED);
    // A driver is always watched live, whatever Replay from says: camera only, no replay pending.
    SendMessageW(raceControl.window,WM_NOTIFY,RaceStandingsId,reinterpret_cast<LPARAM>(&click));
    ok=raceControl.pendingNumber.empty() && raceControl.message.find(L"camera action simulated")!=std::wstring::npos && ok;
    SetRaceReplayMode(0); SendMessageW(raceControl.window,WM_NOTIFY,RaceStandingsId,reinterpret_cast<LPARAM>(&click));
    ok=raceControl.pendingNumber.empty() && raceControl.message.find(L"camera action simulated")!=std::wstring::npos && ok;
    SetRaceReplayMode(1);
    report<<"Race Control banner, standings status, event filters, replay bar, keep on top and close/reopen: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
    {
        bool rcOk=true; const auto savedFields=raceControl.fields; const auto savedEvents=raceControl.eventFields; const auto savedOptions=First(StandingsKind).table.standings; const auto savedDrivers=app.session.drivers;
        First(StandingsKind).table.standings.ownClass=false; UpdateRaceControl(true);
        DWORD_PTR headerData=0; rcOk=GetWindowSubclass(ListView_GetHeader(raceControl.standings),RaceHeaderProc,1,&headerData) && rcOk;
        ShowRaceControlPage(); rcOk=ui.page==Page::RaceControl && rcOk;
        rcOk=SetRaceField(false,6,false) && SetRaceField(true,2,false) && !SetRaceField(true,0,true) && rcOk;
        rcOk=std::find(raceControl.columns.begin(),raceControl.columns.end(),6)==raceControl.columns.end() && raceControl.feedColumns.front()==3 && rcOk;
        {
            auto only=raceControl.fields; raceControl.fields.fill(false); raceControl.fields[2]=true;
            rcOk=!SetRaceField(false,2,false) && raceControl.fields[2] && rcOk; raceControl.fields=only; SaveRaceFields();
        }
        RefreshPage(); Export(app.main,L"build\\qa\\main-race-control.bmp"); ShowPage(Page::Overlays);
        LoadRaceFields(); rcOk=!raceControl.fields[6] && !raceControl.eventFields[2] && rcOk;
        SetRaceField(true,2,true);
        // Numeric iRating sorting, missing values last in either direction.
        for(auto& driver:app.session.drivers) driver.rating=driver.index==0?0:(driver.index==1?999:10000+driver.index);
        SetRaceSort(false,10,0); rcOk=raceControl.rows.front().driver.index==1 && raceControl.rows.back().driver.index==0 && rcOk;
        SetRaceSort(false,10,1); rcOk=raceControl.rows.front().driver.rating>=10000 && raceControl.rows.back().driver.index==0 && rcOk;
        // Actual column click toggles event order.
        NMLISTVIEW sort{}; sort.hdr.hwndFrom=raceControl.feed; sort.hdr.code=LVN_COLUMNCLICK; sort.iSubItem=static_cast<int>(std::find(raceControl.feedColumns.begin(),raceControl.feedColumns.end(),2)-raceControl.feedColumns.begin());
        SendMessageW(raceControl.window,WM_NOTIFY,RaceFeedId,reinterpret_cast<LPARAM>(&sort)); rcOk=raceControl.events.front().time<raceControl.events.back().time && rcOk;
        SendMessageW(raceControl.window,WM_NOTIFY,RaceFeedId,reinterpret_cast<LPARAM>(&sort)); rcOk=raceControl.events.front().time>raceControl.events.back().time && rcOk;
        // Car filter from a standings row and cleared from its pill.
        int carRow=-1; for(int i=0;i<static_cast<int>(raceControl.rows.size());++i) if(raceControl.rows[i].driver.index==2) carRow=i;
        ListView_SetItemState(raceControl.standings,carRow,LVIS_SELECTED,LVIS_SELECTED);
        SendMessageW(raceControl.window,WM_COMMAND,MAKEWPARAM(RaceCarEventsId,BN_CLICKED),0);
        rcOk=raceControl.car==2 && raceControl.events.size()==1 && raceControl.events.front().car==2 && IsWindowVisible(RaceItem(RaceCarPillId)) && rcOk;
        ReplayRaceEvent(0,5); rcOk=raceControl.pendingNumber==raceControl.events.front().number && rcOk;
        KillTimer(raceControl.window,1); raceControl.pendingNumber.clear();
        SetRaceEventFilter(3); rcOk=raceControl.events.empty() && rcOk;
        Export(raceControl.window,L"build\\qa\\race-control-filtered.bmp");
        SendMessageW(raceControl.window,WM_COMMAND,MAKEWPARAM(RaceCarPillId,BN_CLICKED),0); rcOk=raceControl.car<0 && !IsWindowVisible(RaceItem(RaceCarPillId)) && rcOk;
        raceControl.fields=savedFields; raceControl.eventFields=savedEvents; First(StandingsKind).table.standings=savedOptions; app.session.drivers=savedDrivers;
        raceControl.sortColumn=-1; raceControl.eventSortColumn=2; raceControl.eventSortDescending=true; SaveRaceFields();
        SetRaceEventFilter(0);
        report<<"Race Control field visibility, numeric sorting, missing values, event sorting, car/type filters and replay for the filtered event: "<<(rcOk?"PASS":"FAIL")<<"\n"; allOk=rcOk && allOk;
    }
    {
        bool extrasOk=true; const auto savedFields=raceControl.fields; const auto savedEvents=raceControl.eventFields;
        const auto savedInfo=raceControl.info; const auto savedSession=app.session; const auto savedFrame=app.frame;
        const int savedSplit=raceControl.splitPermille;
        const int savedSort=raceControl.sortColumn, savedEventSort=raceControl.eventSortColumn;
        const bool savedDescending=raceControl.sortDescending, savedEventDescending=raceControl.eventSortDescending;
        // Old configurations enable none of the newly added options.
        const bool savedShowSectors=raceControl.showSectors;
        WritePrivateProfileStringW(L"RaceControl",L"ShowSectors",nullptr,app.config.c_str());
        for(int i=RaceFuelField;i<RaceFieldCount;++i) WritePrivateProfileStringW(L"RaceControl",(L"Field"+std::to_wstring(i)).c_str(),nullptr,app.config.c_str());
        WritePrivateProfileStringW(L"RaceControl",L"EventField7",nullptr,app.config.c_str());
        for(const auto key:RaceInfoKeys) WritePrivateProfileStringW(L"RaceControl",key,nullptr,app.config.c_str());
        RememberSavedSettings(); // Deleted behind WriteSetting's back, so the keys are written again on restore.
        LoadRaceFields();
        for(int i=RaceFuelField;i<RaceFieldCount;++i) extrasOk=!raceControl.fields[i] && extrasOk;
        extrasOk=!raceControl.eventFields[RaceEventLapField] && !raceControl.info[0] && !raceControl.info[1] && extrasOk;
        // Disabled extras do not request the shared fuel or rating calculations.
        raceControl.fields.fill(false); raceControl.fields[0]=raceControl.fields[1]=raceControl.fields[2]=true; raceControl.sortColumn=-1;
        InvalidateModel(); app.ratingVersion=app.opponentFuelVersion=~app.modelVersion;
        UpdateRaceControl(true);
        extrasOk=app.ratingVersion!=app.modelVersion && app.opponentFuelVersion!=app.modelVersion && extrasOk;
        for(int i=RaceFuelField;i<RaceFieldCount;++i) SetRaceField(false,i,true);
        SetRaceField(true,RaceEventLapField,true);
        SetRaceInfo(RaceLeaderDistanceInfo,true); SetRaceInfo(RaceWhiteFlagInfo,true);
        SaveRaceFields(); LoadRaceFields();
        for(int i=RaceFuelField;i<RaceFieldCount;++i) extrasOk=raceControl.fields[i] && extrasOk;
        extrasOk=raceControl.eventFields[RaceEventLapField] && raceControl.info[0] && raceControl.info[1] && extrasOk;
        ShowRaceControlPage();
        const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
        auto* settings=reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA));
        int switches=0; if(settings) for(const auto& row:settings->Rows()) if(row.toggle>=0) ++switches;
        extrasOk=raceControl.showSectors && switches==RaceFieldCount+RaceEventFieldCount-FirstEventField+RaceInfoCount+1 && extrasOk;
        Export(app.main,L"build\\qa\\race-control-extra-settings.bmp"); ShowPage(Page::Overlays);
        Row leader{app.session.drivers[0],app.frame.cars[0]}, saver{app.session.drivers[4],app.frame.cars[4]}, unknown{app.session.drivers[6],app.frame.cars[6]};
        extrasOk=RaceStandingCell(leader,RaceFuelField)==L"END" && RaceStandingCell(saver,RaceFuelField)==L"SAVE" && RaceStandingCell(unknown,RaceFuelField).empty() && extrasOk;
        Cell overlay{{},Ink::White}; CellRenderers[FuelColumn](leader,First(RelativeKind),overlay);
        extrasOk=overlay.text==RaceStandingCell(leader,RaceFuelField) && extrasOk;
        leader.car.stintLaps=10; saver.car.stintLaps=2; unknown.car.stintLaps=-1;
        leader.car.stops=10; saver.car.stops=2; unknown.car.stops=-1;
        leader.driver.brand="BMW"; saver.driver.brand="Audi"; unknown.driver.brand.clear();
        leader.driver.team="Zeta Racing"; saver.driver.team="Alpha Motorsport"; unknown.driver.team.clear();
        extrasOk=RaceStandingCell(leader,RaceTeamField)==L"Zeta Racing" && RaceStandingCell(unknown,RaceTeamField)==L"\u2014" && extrasOk;
        overlay={{},Ink::White}; CellRenderers[TeamColumn](leader,First(RelativeKind),overlay); extrasOk=overlay.text==L"Zeta Racing" && extrasOk;
        // Top speed in km/h of the last lap or, saved per overlay, of the session; a dash while unknown.
        {
            Overlay& relative=First(RelativeKind); const bool savedTopSpeed=relative.table.topSpeedSession, savedTopLap=relative.table.topSpeedLap;
            leader.car.lapTopSpeed=60; leader.car.sessionTopSpeed=65; unknown.car.lapTopSpeed=unknown.car.sessionTopSpeed=-1;
            relative.table.topSpeedLap=true; relative.table.topSpeedSession=false; overlay={{},Ink::White}; CellRenderers[TopSpeedColumn](leader,relative,overlay); extrasOk=overlay.text==L"216" && extrasOk;
            relative.table.topSpeedLap=false; relative.table.topSpeedSession=true; Save(); relative.table.topSpeedLap=true; relative.table.topSpeedSession=false; Load();
            overlay={{},Ink::White}; CellRenderers[TopSpeedColumn](leader,relative,overlay); extrasOk=relative.table.topSpeedSession && overlay.text==L"234" && extrasOk;
            overlay={{},Ink::White}; CellRenderers[TopSpeedColumn](unknown,relative,overlay); extrasOk=overlay.text==L"—" && extrasOk;
            relative.table.topSpeedLap=savedTopLap; relative.table.topSpeedSession=savedTopSpeed; Save();
        }
        app.ratingChanges.fill(NoRatingChange); app.ratingVersion=app.modelVersion;
        app.ratingChanges[leader.driver.index]=12; app.ratingChanges[saver.driver.index]=-10;
        extrasOk=RaceStandingCell(leader,RaceRatingChangeField)==L"+12" && RaceStandingCell(saver,RaceRatingChangeField)==L"-10" && RaceStandingCell(unknown,RaceRatingChangeField)==L"\u2014" && extrasOk;
        extrasOk=RaceStandingCell(leader,RaceStintTimeField)==L"8:57" && RaceStandingCell(unknown,RaceStintTimeField)==L"\u2014" && extrasOk;
        extrasOk=RaceStandingCell(leader,RaceStopsField)==L"10" && RaceStandingCell(unknown,RaceStopsField)==L"\u2014" && extrasOk;
        for(int column:{RaceFuelField,RaceStintLapsField,RaceStintTimeField,RaceStopsField,RaceRatingChangeField,RaceBrandField,RaceTeamField}) {
            raceControl.sortColumn=column;
            for(bool descending:{false,true}) {
                raceControl.sortDescending=descending; std::vector<Row> rows{unknown,saver,leader}; SortRaceRows(rows);
                const bool leaderFirst=column==RaceFuelField?!descending:descending;
                extrasOk=rows.back().driver.index==unknown.driver.index && rows.front().driver.index==(leaderFirst?leader.driver.index:saver.driver.index) && extrasOk;
            }
        }
        raceControl.sortColumn=-1;
        // A live stint timer uses an observed timestamp; unknown, pit and replay stay unavailable.
        app.preview=false; app.frame.time=500; leader.car.stintStartTime=400;
        extrasOk=RaceStandingCell(leader,RaceStintTimeField)==L"1:40" && extrasOk;
        leader.car.stintStartTime=-1; extrasOk=RaceStandingCell(leader,RaceStintTimeField)==L"\u2014" && extrasOk;
        leader.car.stintStartTime=400; leader.car.pit=true; extrasOk=RaceStandingCell(leader,RaceStintTimeField)==L"\u2014" && extrasOk; leader.car.pit=false;
        app.frame.replay=true; extrasOk=RaceStandingCell(leader,RaceStintTimeField)==L"\u2014" && extrasOk;
        app.preview=true; app.frame=savedFrame; InvalidateModel();
        for(bool descending:{false,true}) {
            std::vector<RaceEvent> events(3); events[0].lap=-1; events[1].lap=2; events[2].lap=10;
            raceControl.eventSortColumn=RaceEventLapField; raceControl.eventSortDescending=descending; SortRaceEvents(events);
            extrasOk=events.back().lap==-1 && events.front().lap==(descending?10:2) && extrasOk;
        }
        SetRaceSort(true,RaceEventLapField,0); SaveRaceFields(); LoadRaceFields();
        extrasOk=raceControl.eventSortColumn==RaceEventLapField && extrasOk;
        const int lapColumn=static_cast<int>(std::find(raceControl.feedColumns.begin(),raceControl.feedColumns.end(),RaceEventLapField)-raceControl.feedColumns.begin());
        wchar_t lapText[32]{}; NMLVDISPINFOW item{}; item.hdr.hwndFrom=raceControl.feed; item.hdr.code=LVN_GETDISPINFOW;
        item.item.mask=LVIF_TEXT; item.item.iItem=0; item.item.iSubItem=lapColumn; item.item.pszText=lapText; item.item.cchTextMax=32;
        SendMessageW(raceControl.window,WM_NOTIFY,RaceFeedId,reinterpret_cast<LPARAM>(&item));
        extrasOk=std::wstring(lapText)==L"2" && extrasOk; // The earliest event, 100 s into the race.
        auto infoText=[] { wchar_t text[512]{}; GetWindowTextW(RaceItem(RaceInfoId),text,512); return std::wstring(text); };
        UpdateRaceControl(true); RECT withInfo{}; GetWindowRect(raceControl.feed,&withInfo);
        extrasOk=IsWindowVisible(RaceItem(RaceInfoId)) && infoText().find(LeaderDistanceValue())!=std::wstring::npos && infoText().find(WhiteFlagTimeValue())!=std::wstring::npos && extrasOk;
        SetRaceInfo(RaceLeaderDistanceInfo,false);
        extrasOk=infoText().find(L"Leader projection")==std::wstring::npos && infoText().find(L"Clock at leader")==0 && extrasOk;
        SetRaceInfo(RaceWhiteFlagInfo,false); RECT withoutInfo{}; GetWindowRect(raceControl.feed,&withoutInfo);
        extrasOk=!IsWindowVisible(RaceItem(RaceInfoId)) && withInfo.top-withoutInfo.top==MulDiv(30,GetDpiForWindow(raceControl.window),96) && extrasOk;
        SetRaceInfo(RaceLeaderDistanceInfo,true); SetRaceInfo(RaceWhiteFlagInfo,true); SetRaceSplit(270,true);
        CloseRaceControl(); OpenRaceControl();
        extrasOk=raceControl.info[0] && raceControl.info[1] && raceControl.fields[RaceFuelField] && raceControl.eventFields[RaceEventLapField] && extrasOk;
        Export(raceControl.window,L"build\\qa\\race-control-extra-fields.bmp");
        SetRaceField(false,RaceStopsField,false);
        extrasOk=std::find(raceControl.columns.begin(),raceControl.columns.end(),RaceStopsField)==raceControl.columns.end() && raceControl.fields[RaceFuelField] && extrasOk;
        SetRaceField(true,RaceEventLapField,false); extrasOk=raceControl.eventSortColumn==FirstEventField && extrasOk;
        {
            // Columns dragged in the settings: the table follows, and the order is stored.
            const auto fieldOrder=raceControl.fieldOrder,eventOrder=raceControl.eventOrder;
            SetRaceField(false,RaceIncidentsField,true); SetRaceField(true,6,true);
            MoveToPlace(raceControl.fieldOrder,RaceIncidentsField,raceControl.fieldOrder.front()); MoveToPlace(raceControl.eventOrder,6,raceControl.eventOrder.front());
            SaveRaceFields(); UpdateRaceControl(true);
            extrasOk=raceControl.columns.front()==RaceIncidentsField && raceControl.feedColumns.front()==6 && extrasOk;
            extrasOk=ReadOrder(L"RaceControl",L"FieldOrder",{})==std::vector<int>{} && extrasOk; // Unknown IDs are ignored.
            const std::vector<int> fields(std::begin(RaceFieldOrder),std::end(RaceFieldOrder)),events(std::begin(RaceEventOrder),std::end(RaceEventOrder));
            extrasOk=ReadOrder(L"RaceControl",L"FieldOrder",fields)==raceControl.fieldOrder && ReadOrder(L"RaceControl",L"EventOrder",events)==raceControl.eventOrder && extrasOk;
            // Dragging a heading in the window: the column lands there and the settings order follows.
            const int first=raceControl.columns[0],third=raceControl.columns[2];
            MoveRaceColumn(false,0,2); UpdateRaceControl(true);
            extrasOk=raceControl.columns[2]==first && raceControl.columns[1]==third && extrasOk;
            const auto at=[&](int id){ return std::find(raceControl.fieldOrder.begin(),raceControl.fieldOrder.end(),id)-raceControl.fieldOrder.begin(); };
            extrasOk=at(first)>at(third) && extrasOk;
            // A width dragged in the window survives the rebuild that sorting or reordering forces.
            const int wide=MulDiv(123,GetDpiForWindow(raceControl.window),96),lead=raceControl.columns[0];
            ListView_SetColumnWidth(raceControl.standings,0,wide); UpdateRaceControl(true);
            extrasOk=raceControl.columns[0]==lead && std::abs(ListView_GetColumnWidth(raceControl.standings,0)-wide)<=1 && extrasOk;
            raceControl.widths.clear();
            raceControl.fieldOrder=fieldOrder; raceControl.eventOrder=eventOrder; SaveRaceFields(); UpdateRaceControl(true);
            report<<"Race Control column order and widths: dragged rows and headings move the columns, stored; dragged widths kept: "<<(extrasOk?"PASS":"FAIL")<<"\n"; allOk=(extrasOk) && allOk;
        }
        app.session=savedSession; app.frame=savedFrame; InvalidateModel();
        raceControl.fields=savedFields; raceControl.eventFields=savedEvents; raceControl.info=savedInfo;
        raceControl.showSectors=savedShowSectors;
        raceControl.sortColumn=savedSort; raceControl.sortDescending=savedDescending; raceControl.eventSortColumn=savedEventSort; raceControl.eventSortDescending=savedEventDescending;
        SetRaceSplit(savedSplit,false); SaveRaceFields(); LayoutRaceControl(); UpdateRaceControl(true);
        report<<"Race Control extras: defaults off, independent settings, shared fuel badges and cache, stint time, signed rating, numeric/missing sorting, event lap, optional forecasts, persistence and the Top speed column: "<<(extrasOk?"PASS":"FAIL")<<"\n";
        allOk=extrasOk && allOk;
    }
    // Kept apart from ok, which later checks reuse for their own line; folded in at the end.
    bool listOk=true;
    {
        // The first click into a scrolled, unfocused list must hit the row under the mouse.
        RowList list; listOk=list.Create(app.instance,app.main,9990,ui.heading,ui.text);
        std::vector<RowList::Row> rows(30); for(size_t i=0;i<rows.size();++i) rows[i].title=L"Row "+std::to_wstring(i);
        list.SetRows(std::move(rows)); SetWindowPos(list.Handle(),HWND_TOP,0,0,400,240,SWP_NOACTIVATE);
        SetFocus(app.main); SendMessageW(list.Handle(),WM_VSCROLL,SB_BOTTOM,0);
        RECT client{}; GetClientRect(list.Handle(),&client); const LPARAM at=MAKELPARAM(20,client.bottom-20);
        SendMessageW(list.Handle(),WM_LBUTTONDOWN,MK_LBUTTON,at); SendMessageW(list.Handle(),WM_LBUTTONUP,0,at);
        listOk=GetFocus()==list.Handle() && list.NotifiedRow()==29 && listOk;
        DestroyWindow(list.Handle());
        report<<"First click into a scrolled list hits the row under the mouse: "<<(listOk?"PASS":"FAIL")<<"\n"; allOk=(listOk) && allOk;
    }
    {
        // Dragging a column row: it follows the mouse, the others slide aside, the open row's controls are a picture meanwhile.
        bool dragOk=true; auto step=[&](int number,bool passed) { if(!passed) { dragOk=false; report<<"  dragging rows: step "<<number<<"\n"; } };
        auto& o=First(StandingsKind); const auto savedTable=o.table; OpenOverlay(o);
        const HWND window=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr); auto* list=reinterpret_cast<RowList*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        std::vector<int> group; int open=-1;
        for(size_t i=0;i<list->Rows().size();++i) if(list->Rows()[i].dragGroup==1) { group.push_back(static_cast<int>(i)); if(list->Rows()[i].title==L"Sector times") open=static_cast<int>(i); }
        std::vector<int> order=o.table.columnOrder; std::erase(order,static_cast<int>(StatusColumn));
        auto now=[&] { std::vector<int> ids=o.table.columnOrder; std::erase(ids,static_cast<int>(StatusColumn)); return ids; };
        const int at=open-group.front(), scale=GetDpiForWindow(window); step(1,at>=2 && order.size()==group.size() && order[at]==SectorsColumn);
        if(dragOk) {
            list->PressIconButton(open,0); list->ScrollIntoView(open);
            auto press=[&](int row) { const RECT rect=list->RowRect(row); const int y=(rect.top+rect.bottom)/2; SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(MulDiv(18,scale,96),y)); return y; };
            auto to=[&](int y) { SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(MulDiv(18,scale,96),y)); };
            auto controls=[&] { int count=0; for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) if(IsWindowVisible(child)) ++count; return count; };
            const int visible=controls(), height=list->RowRect(open).bottom-list->RowRect(open).top; step(2,visible>0);
            // The open row two places up.
            int y=press(open); to(y-height); to(y-2*height-height/4); PumpFor(300);
            step(3,GetCapture()==window && !controls() && Export(app.main,L"build\\qa\\rows-drag.bmp"));
            SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM(MulDiv(18,scale,96),y-2*height-height/4)); PumpFor(500);
            auto expected=order; std::rotate(expected.begin()+at-2,expected.begin()+at,expected.begin()+at+1);
            step(4,now()==expected && controls()==visible && list->Rows()[open-2].expandHeight>0 && GetCapture()!=window);
            // Esc, and letting go at its own place, change nothing; the controls come back.
            y=press(open-2); to(y+height*2); PumpFor(100); SendMessageW(window,WM_KEYDOWN,VK_ESCAPE,0); PumpFor(500); step(5,now()==expected && controls()==visible);
            y=press(open-2); to(y+height/4); PumpFor(50); SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM(MulDiv(18,scale,96),y+height/4)); PumpFor(300); step(6,now()==expected && controls()==visible);
            // Past the group's end it takes the last place; the list scrolls along by itself.
            y=press(open-2); to(y+height); to(20000); PumpFor(1500); SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM(MulDiv(18,scale,96),20000)); PumpFor(500);
            step(7,now().back()==SectorsColumn);
        }
        o.table=savedTable; SettingChanged(); ShowPage(Page::Overlays);
        report<<"Dragging rows: follow the mouse, picture of open controls, drop, Esc, own place, scrolling to the end: "<<(dragOk?"PASS":"FAIL")<<"\n"; allOk=dragOk && allOk;
    }
    // Version tags compare numerically, a leading v is ignored, a suffix such as -beta sorts first; diagnostics never go online.
    bool updateOk=UpdateChecker::CurrentVersion()==Wide(RACEMATE_VERSION) && UpdateChecker::IsNewerVersion(L"v0.1.1",L"0.1.0") && UpdateChecker::IsNewerVersion(L"0.10.0",L"0.9.0")
        && !UpdateChecker::IsNewerVersion(L"v0.1.0",L"0.1.0") && !UpdateChecker::IsNewerVersion(L"0.0.9",L"0.1.0") && UpdateChecker::IsNewerVersion(L"0.1.0",L"0.1.0-beta");
    StartUpdateCheck(false); updateOk=!updates.check.Running() && updates.phase==Updates::Phase::Idle && updateOk;
    {
        // The Settings version row carries the whole update flow.
        updates.phase=Updates::Phase::Available; updates.release.versionDisplay=L"0.2.0";
        updates.release.assetDownloadUrl=L"https://example.invalid/RaceMate-0.2.0-windows-x64.exe"; updates.release.releasePageUrl=L"https://example.invalid/release";
        const auto available=UpdateVersionRow(); updateOk=available.button==L"Install update" && available.pill==L"Update available" && available.iconButtons.size()==1 && updateOk;
        updates.release.assetDownloadUrl.clear(); updateOk=UpdateVersionRow().button==L"Open release" && updateOk;
        updates.phase=Updates::Phase::Downloading; updateOk=!UpdateVersionRow().buttonEnabled && updateOk;
        updates.phase=Updates::Phase::Failed; updates.message=L"Offline"; updateOk=UpdateVersionRow().pill==L"Not updated" && UpdateVersionRow().detail==L"Offline" && updateOk;
        updates.phase=Updates::Phase::Idle; updates.release={}; updates.message.clear();
    }
    report<<"Update version comparison, version row states, no network in diagnostics: "<<(updateOk?"PASS":"FAIL")<<"\n"; allOk=(updateOk) && allOk;
    SetStartWithWindows(true); SetStartMinimized(true);
    Load();
    ok=First(0).table.driverColumns[5] && First(1).table.driverColumns[5] && First(StandingsKind).table.interval && First(RelativeKind).table.rows==7 && First(StandingsKind).table.standings.leaders==2 && First(StandingsKind).table.standings.ahead==1 && First(StandingsKind).table.standings.behind==1 && First(StandingsKind).table.standings.ownClass && !First(StandingsKind).table.standings.separateClasses && !First(FuelKind).fuel.figures[1] && app.startWithWindows && app.startMinimized && ok;
    ShowWindow(app.main,StartupShowCommand(true,SW_SHOW)); UpdateOverlays();
    ok=!IsWindowVisible(app.main) && IsWindowVisible(First(0).window) && ok;
    ShowWindow(app.main,StartupShowCommand(false,SW_SHOW)); ok=IsWindowVisible(app.main) && ok;
    const auto startup=StartupCommand(); ok=(!startup.empty() && startup.front()==L'"' && startup.back()==L'"') && ok;
    SendMessageW(app.main,WM_CLOSE,0,0); ok=!IsWindowVisible(app.main) && IsWindow(app.main) && ok;
    report<<"Overlay pages, independent options, class view switch, fuel rows, close-to-tray and persistence: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
    First(RelativeKind).table.rows=9; First(StandingsKind).table.standings={}; First(FuelKind).fuel.figures.fill(true); First(FuelKind).fuel.display.fill(true); app.startWithWindows=app.startMinimized=false;
    {
        const auto savedSession=app.session; const auto savedFrame=app.frame; const bool savedPreview=app.preview;
        app.preview=false; app.fuel.Reset(); app.predictor.Reset(); app.session.type="Race"; app.session.number=app.frame.session;
        std::erase_if(app.session.drivers,[](const Driver& driver){return driver.index!=app.frame.player;});
        app.frame.pit=app.frame.inStall=false; app.frame.onTrack=app.frame.connected=app.frame.fuelKnown=true;
        app.frame.flags=0; app.frame.time=0; app.frame.state=3; app.frame.fuel=50; app.frame.lapCompleted=0; app.frame.lapPct=0;
        app.fuel.Update(app.session,app.frame);
        app.frame.time=1; app.frame.state=4; app.fuel.Update(app.session,app.frame);
        app.frame.time=101; app.frame.lapCompleted=1; app.frame.fuel=46.8; app.frame.bestLap=app.frame.lastLap=100;
        auto& own=app.frame.cars[app.frame.player]; own.lap=2; own.completed=1; own.pct=0; own.estTime=0; own.best=own.last=100; own.position=own.classPosition=1; own.surface=3;
        app.fuel.Update(app.session,app.frame); UpdateOverlays();
        ok=Plan().estimates[0].samples==1 && std::abs(Plan().estimates[0].consumption-3.2)<.001 && Plan().estimates[5].samples==1 && ok;
        ok=Export(First(2).window,L"build\\qa\\fuel-first-race-lap.bmp") && ok;
        report<<"Fuel Last Lap and Average populated immediately after observed first race lap: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
        app.session=savedSession; app.frame=savedFrame; app.preview=savedPreview; app.fuel.Reset(); app.predictor.Reset(); UpdateOverlays();
    }
    {
        // Practice has no finish: the targets count the laps the fuel lasts at the average, then the most per lap for more.
        const auto savedSession=app.session; const auto savedFrame=app.frame; const bool savedPreview=app.preview;
        app.preview=false; app.fuel.Reset(); app.predictor.Reset(); app.session.type="Practice"; app.session.number=app.frame.session;
        app.frame.pit=app.frame.inStall=false; app.frame.onTrack=app.frame.connected=app.frame.fuelKnown=true;
        app.frame.flags=0; app.frame.state=4; auto& own=app.frame.cars[app.frame.player]; own.surface=3; own.position=own.classPosition=1;
        for(int lap=0;lap<=3;++lap) {
            app.frame.time=1+lap*100.0; app.frame.lapCompleted=lap; app.frame.lapPct=0; app.frame.fuel=50-lap*3.2;
            own.lap=lap+1; own.completed=lap; own.pct=0; own.estTime=0; if(lap) app.frame.bestLap=app.frame.lastLap=own.best=own.last=100;
            app.fuel.Update(app.session,app.frame);
        }
        InvalidateModel(); UpdateOverlays();
        // 40.4 L at 3.2 L/lap from the line: 12 laps, L4 to L15; 13 laps at most 3.11, 14 at most 2.89.
        auto shows=[](const std::wstring& text){ const auto& scene=First(FuelKind).scene; return std::any_of(scene.begin(),scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Text && c.text==text; }); };
        const bool practiceOk=shows(L"12 laps on fuel") && shows(L"L15") && shows(L"13 laps") && shows(L"max 3.11 L/lap") && shows(L"14 laps") && shows(L"max 2.89 L/lap") && shows(L"11 laps");
        const bool exported=Export(First(FuelKind).window,L"build\\qa\\fuel-practice-targets.bmp");
        report<<"Fuel targets in practice: laps on fuel at the average, most per lap for one and two laps more: "<<(practiceOk && exported?"PASS":"FAIL")<<"\n"; allOk=practiceOk && exported && allOk;
        app.session=savedSession; app.frame=savedFrame; app.preview=savedPreview; app.fuel.Reset(); app.predictor.Reset(); InvalidateModel(); UpdateOverlays();
    }
    const auto demoSession=app.session; const auto demoFrame=app.frame;
    app.preview=false; app.session.type="Practice"; app.session.number=app.frame.session;
    for(const auto& driver:app.session.drivers) {
        auto& result=app.session.results[driver.index];
        result.position=driver.index+1; result.classPosition=driver.index+1;
        result.best=120.5+driver.index*.4; result.last=121.2+driver.index*.5;
        auto& car=app.frame.cars[driver.index];
        car.best=car.last=car.f2Time=-1; car.position=car.classPosition=0;
    }
    const auto historicalRows=Rows(First(1));
    ok=historicalRows.size()==9 && ok;
    for(const auto& row:historicalRows) ok=row.car.best>0 && row.car.last>0 && ok;
    UpdateOverlays(); ok=Export(First(1).window,L"build\\qa\\standings-history.bmp")&&ok;
    report<<"Late-join standings populated from session results only: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
    {
        app.session.results={}; for(auto& car:app.frame.cars) { car.best=car.last=car.f2Time=-1; car.position=car.classPosition=0; car.surface=-1; }
        UpdateOverlays(); const auto practiceRows=Rows(First(1));
        ok=!practiceRows.empty() && std::none_of(practiceRows.begin(),practiceRows.end(),[](const Row& row){return row.car.best>0;}) && ok;
        ok=Export(First(1).window,L"build\\qa\\practice-no-times.bmp") && ok;
        app.frame.cars[9].best=125; UpdateOverlays();
        const auto rankedPractice=Standings(app.session,app.frame,MaxCars,false);
        ok=!rankedPractice.empty() && rankedPractice.front().driver.index==9 && ok;
        ok=Export(First(1).window,L"build\\qa\\practice-first-time.bmp") && ok;
        report<<"Untimed practice roster, car-number order and first timed lap: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
    }
    app.session=demoSession; app.frame=demoFrame; app.preview=true;
    {
        app.preview=false; app.session.type="Race"; app.session.number=app.frame.session; app.frame.state=3;
        app.frame.bestLap=app.frame.lastLap=-1; First(StandingsKind).table.standings.liveGaps=true;
        for(auto& driver:app.session.drivers) {
            driver.estimatedLapTime=140; app.session.results[driver.index]={};
            auto& car=app.frame.cars[driver.index]; car.position=car.classPosition=0; car.completed=-1; car.lap=0; car.best=car.last=car.f2Time=-1; car.estTime=car.pct*140;
        }
        UpdateOverlays();
        ok=!Rows(First(1)).empty() && ok;
        const auto earlyRows=Rows(First(0)); for(const auto& row:earlyRows) ok=std::isfinite(row.gap) && ok;
        ok=Export(First(0).window,L"build\\qa\\relative-formation.bmp") && ok;
        ok=Export(First(1).window,L"build\\qa\\standings-formation.bmp") && ok;
        app.frame.state=4; for(auto& car:app.frame.cars) if(car.surface>=0) { car.completed=0; car.lap=1; }
        UpdateOverlays(); ok=!Rows(First(1)).empty() && ok;
        ok=Export(First(1).window,L"build\\qa\\standings-first-lap.bmp") && ok;
        report<<"Formation / first-lap standings, early relative gaps and live-gap settings: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
        app.session=demoSession; app.frame=demoFrame; app.preview=true; First(StandingsKind).table.standings.liveGaps=false;
    }
    app.frame.limiter=false; ok=Export(First(3).window,L"build\\qa\\pit-red.bmp")&&ok;
    {
        const auto savedFrame=app.frame; const auto savedSession=app.session; const auto savedStandings=First(StandingsKind).table.standings;
        app.preview=false; app.session.type="Race"; app.frame.state=4; First(StandingsKind).table.standings={}; First(StandingsKind).table.standings.liveGaps=true;
        // Just past the leader on the same lap.
        app.frame.cars[app.frame.player].pct=app.frame.cars[0].pct+.02; app.frame.cars[app.frame.player].estTime=app.frame.cars[app.frame.player].pct*53.3;
        UpdateOverlays(); const auto liveRows=Rows(First(1)); const auto liveRelative=Rows(First(0));
        const auto player=std::find_if(liveRelative.begin(),liveRelative.end(),[](const Row& row){return row.player;});
        ok=player!=liveRelative.end() && player->car.position==1 && !liveRows.empty() && liveRows.front().player && liveRows.front().car.classPosition==1 && ok;
        ok=Export(First(0).window,L"build\\qa\\relative-live-overtake.bmp") && ok;
        ok=Export(First(1).window,L"build\\qa\\standings-live-overtake.bmp") && ok;
        app.frame=savedFrame; app.session=savedSession; First(StandingsKind).table.standings=savedStandings; app.preview=true;
        report<<"Live overtake updates Relative P and Standings row order / class P: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
    }
    app.pitVisibility.Reset();
    app.preview=false; app.hidden=false; app.frame.pit=false; UpdateOverlays();
    for(int i=0;i<OverlayCount;++i) ok=(static_cast<bool>(IsWindowVisible(First(i).window))==(i!=3 && i!=SideWarningKind && i!=RadarKind && i!=TrafficKind && i!=AdjustmentsKind && i!=StreamCoverKind && i!=IndicatorsKind && i!=RaceAlertsKind))&&ok;
    const auto originalSurface=app.frame.cars[app.frame.player].surface;
    app.frame.cars[app.frame.player].surface=2; UpdateOverlays(); ok=IsWindowVisible(First(3).window) && ok;
    ok=Export(First(3).window,L"build\\qa\\pit-approach.bmp") && ok;
    app.frame.cars[app.frame.player].surface=3; app.frame.pit=true; app.frame.time+=1; UpdateOverlays(); ok=IsWindowVisible(First(3).window) && ok;
    {
        // In the pit lane: an in-car adjustment changed after getting in is listed under the limiter, with the setup's value.
        auto text=[](const wchar_t* t){ return std::any_of(First(3).scene.begin(),First(3).scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Text && c.text==t; }); };
        auto client=[]{ RECT r{}; GetClientRect(First(3).window,&r); return r.bottom; };
        const auto savedSetup=app.session.setup; const int savedUpdate=app.session.setupUpdate;
        app.session.setup={{"BrakePressureBias","52.5%"},{"AbsSetting","5 (ABS)"}}; app.session.setupUpdate=7;
        app.frame.dialsKnown=1u<<BrakeBiasDial|1u<<AbsDial; app.frame.dials[BrakeBiasDial]=52.5; app.frame.dials[AbsDial]=5;
        app.setupDials.Reset(); UpdateOverlays(); const LONG plain=client();
        bool setupOk=!text(L"ABS") && First(3).setupChanges;
        app.frame.time+=3; app.frame.dials[AbsDial]=3; UpdateOverlays();
        setupOk=text(L"ABS") && text(L"3") && text(L"setup 5") && !text(L"Brake bias") && client()>plain && setupOk;
        setupOk=Export(First(3).window,L"build\\qa\\pit-setup-changes.bmp") && setupOk;
        First(3).setupChanges=false; UpdateOverlays(); setupOk=!text(L"ABS") && client()==plain && setupOk;
        First(3).setupChanges=true; app.session.setup=savedSetup; app.session.setupUpdate=savedUpdate; app.frame.dialsKnown=0; UpdateOverlays();
        report<<"Pit Assist lists in-car adjustments that differ from the setup, in the pit lane: "<<(setupOk?"PASS":"FAIL")<<"\n"; allOk=setupOk && allOk;
    }
    app.frame.pit=false; app.frame.limiter=true; app.frame.time+=1; UpdateOverlays(); ok=IsWindowVisible(First(3).window) && ok;
    {
        // The pit lane strip through a stop at Lime Rock: box 76 m past start/finish, entry 227 m before it, exit
        // 106 m after it, 56 km/h. Without a learned deceleration the car brakes at 10 m/s².
        const auto savedFrame=app.frame; const auto savedSession=app.session; auto& limiter=First(PitLimiterKind);
        auto& s=app.session; auto& f=app.frame;
        s.trackId=353; s.trackMeters=2470; s.pitStallPct=.032; s.pitSpeedLimit=56.33/3.6;
        app.pitEnds.Reset(); app.pitEnds.Seed(353,.94,.075); app.braking.Reset();
        auto phase=[&](double pct,double speed,bool pit,bool stall,int surface) {
            f.lapPct=pct; f.cars[f.player].pct=pct; f.cars[f.player].speed=speed; f.pit=f.cars[f.player].pit=pit; f.inStall=stall;
            f.cars[f.player].surface=surface; f.limiter=pit; f.time+=.1; InvalidateModel(); UpdateOverlays(); return PitStrip(limiter);
        };
        auto strip=phase(.85,50,false,false,2);
        bool stripOk=strip.shown && strip.text==L"Brake for pit entry in 110 m" && strip.speedInk==Ink::Orange && strip.speed==L"+124 km/h · 56";
        stripOk=Export(limiter.window,L"build\\qa\\pit-strip-approach.bmp") && stripOk;
        const double approachLeft=strip.left; limiter.pitSeconds=true;
        strip=phase(.85,50,false,false,2); stripOk=strip.text==L"Brake for pit entry in 2.2 s" && stripOk; limiter.pitSeconds=false;
        strip=phase(.90,50,false,false,2); stripOk=strip.text==L"BRAKE NOW" && strip.brakeNow && stripOk;
        // The strip keeps where it starts through the entry instead of jumping to the lane.
        strip=phase(.99,15.6,true,false,3); stripOk=strip.text==L"Box in 104 m  \u00B7  brake in 86 m" && strip.speedInk==Ink::Green && strip.left==approachLeft && stripOk;
        stripOk=Export(limiter.window,L"build\\qa\\pit-strip-lane.bmp") && stripOk;
        strip=phase(.032,0,true,true,1); stripOk=strip.text==L"In your box" && stripOk;
        strip=phase(.05,15,true,false,3); stripOk=strip.text==L"Limiter off in 62 m" && stripOk;
        stripOk=Export(limiter.window,L"build\\qa\\pit-strip-exit.bmp") && stripOk;
        // A learned deceleration counts with a small margin; switched off, the strip and its height go.
        app.braking.Seed(10); strip=phase(.85,50,false,false,2); stripOk=strip.text==L"Brake for pit entry in 104 m" && stripOk;
        const int withStrip=HeightWithTitle(limiter); limiter.pitStrip=false; stripOk=!PitStrip(limiter).shown && HeightWithTitle(limiter)==withStrip-PitStripHeight && stripOk;
        limiter.pitStrip=true; app.braking.Reset(); app.pitEnds.Reset();
        app.frame=savedFrame; app.session=savedSession; InvalidateModel(); UpdateOverlays();
        report<<"Pit Assist pit lane strip: approach, brake point, lane, box, exit and estimates: "<<(stripOk?"PASS":"FAIL")<<"\n"; allOk=stripOk && allOk;
    }
    {
        // Past pit exit with the limiter on: the flashing warning instead of the green bar.
        const bool warning=app.pitVisibility.Warning() && std::any_of(First(3).scene.begin(),First(3).scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::Text && c.text==L"TURN OFF PIT LIMITER"; });
        const bool exported=Export(First(3).window,L"build\\qa\\pit-turn-off-limiter.bmp");
        report<<"Pit Assist warns to turn off the limiter after pit exit: "<<(warning && exported?"PASS":"FAIL")<<"\n"; allOk=warning && exported && allOk;
    }
    app.frame.limiter=false; app.frame.time+=1; UpdateOverlays(); ok=!IsWindowVisible(First(3).window) && ok;
    app.frame.cars[app.frame.player].surface=2; app.frame.time+=1; UpdateOverlays(); ok=IsWindowVisible(First(3).window) && ok;
    app.frame.cars[app.frame.player].surface=originalSurface;
    app.frame.pit=true; UpdateOverlays(); ok=IsWindowVisible(First(3).window)&&ok;
    app.frame.onTrack=false; UpdateOverlays();
    for(int i=0;i<OverlayCount;++i) ok=(static_cast<bool>(IsWindowVisible(First(i).window))==(i!=3 && i!=SideWarningKind && i!=RadarKind && i!=TrafficKind && i!=AdjustmentsKind && i!=StreamCoverKind && i!=IndicatorsKind && i!=RaceAlertsKind))&&ok;
    app.frame.camera=4; app.frame.replay=true; UpdateOverlays();
    for(int i=0;i<OverlayCount;++i) ok=(static_cast<bool>(IsWindowVisible(First(i).window))==(i!=3 && i!=SideWarningKind && i!=RadarKind && i!=TrafficKind && i!=AdjustmentsKind && i!=StreamCoverKind && i!=IndicatorsKind && i!=RaceAlertsKind))&&ok;
    ok=ReferenceCar(app.frame)==4 && !Rows(First(0)).empty() && ok;
    ok=Export(First(0).window,L"build\\qa\\relative-replay.bmp")&&ok;
    app.frame.replay=false; UpdateOverlays();
    for(int i=0;i<OverlayCount;++i) ok=(static_cast<bool>(IsWindowVisible(First(i).window))==(i!=3 && i!=SideWarningKind && i!=RadarKind && i!=TrafficKind && i!=AdjustmentsKind && i!=StreamCoverKind && i!=IndicatorsKind && i!=RaceAlertsKind))&&ok;
    app.frame.connected=false; UpdateOverlays();
    for(auto& o:app.overlays) ok=!IsWindowVisible(o.window)&&ok;
    app.preview=true; app.hidden=true; UpdateOverlays();
    for(auto& o:app.overlays) ok=!IsWindowVisible(o.window)&&ok;
    // Hide all clears the screen only; Pause OBS output stops the sender.
    First(0).place.spout=true; app.obsPaused=true; UpdateOverlays();
    ok=!IsWindowVisible(First(0).window) && !First(0).spout && ok;
    First(0).place.spout=false; app.obsPaused=false; UpdateOverlays();
    First(0).place.x=123; First(0).place.scale=130; Save();
    First(0).place.x=0; First(0).place.scale=50; Load();
    ok=(First(0).place.x==123 && First(0).place.scale==130 && !app.settingsError)&&ok;
    report<<"Visibility in car, spotting, replay, pause, disconnect, pit lane, hide and saved placement: "<<(ok?"PASS":"FAIL")<<"\n"; allOk=ok && allOk; ok=true;
    {
        // Side by Side: a bar at each edge of the monitor, the right one mirrored; each shows while the spotter has a
        // car on its side, with a block where that car is.
        auto& side=First(SideWarningKind); const auto savedPlace=side.place; const auto savedFrame=app.frame; const auto savedSession=app.session; const bool savedHidden=app.hidden;
        app.preview=true; app.hidden=false; side.place.enabled=true; Fit(side); UpdateOverlays();
        bool sideOk=IsWindowVisible(side.window) && IsWindowVisible(side.mirror); // The preview: a car left, two right.
        RECT left{},right{}; GetWindowRect(side.window,&left); GetWindowRect(side.mirror,&right);
        MONITORINFO monitorInfo{sizeof(monitorInfo)}; GetMonitorInfoW(MonitorFromRect(&left,MONITOR_DEFAULTTONEAREST),&monitorInfo);
        sideOk=right.top==left.top && right.bottom==left.bottom && right.right-right.left==left.right-left.left
            && left.left-monitorInfo.rcMonitor.left==monitorInfo.rcMonitor.right-right.right && sideOk;
        sideOk=Export(side.window,L"build\\qa\\side-warning-left.bmp") && Export(side.mirror,L"build\\qa\\side-warning-right.bmp") && sideOk;
        // At 100 % apart the bars sit at the monitor's edges. Dragging moves them up or down together, never across.
        sideOk=left.left==monitorInfo.rcMonitor.left && right.right==monitorInfo.rcMonitor.right && sideOk;
        SetWindowPos(side.window,nullptr,left.left+40,left.top+60,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        RECT moved{}; GetWindowRect(side.window,&moved); GetWindowRect(side.mirror,&right);
        sideOk=moved.left==left.left && moved.top==left.top+60 && right.top==left.top+60 && right.right==monitorInfo.rcMonitor.right && sideOk;
        {
            // Dragging the right bar takes the left one along, onto the monitor under the mouse.
            POINT cursor{}; GetCursorPos(&cursor); MONITORINFO under{sizeof(under)}; GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),&under);
            side.mirrorDragging=true; SetWindowPos(side.mirror,nullptr,right.left-200,right.top+30,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE); side.mirrorDragging=false;
            RECT dragged{}; GetWindowRect(side.window,&moved); GetWindowRect(side.mirror,&dragged);
            sideOk=moved.top==right.top+30 && dragged.top==right.top+30 && moved.left==under.rcMonitor.left && dragged.right==under.rcMonitor.right && sideOk;
            SetWindowPos(side.window,nullptr,left.left,left.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }
        // 60 % apart: centred on the monitor, the outer edges 60 % of its width apart; kept when saved.
        side.sideApart=60; Fit(side); Save(); side.sideApart=100; Load(); Fit(side);
        GetWindowRect(side.window,&moved); GetWindowRect(side.mirror,&right);
        const int span=monitorInfo.rcMonitor.right-monitorInfo.rcMonitor.left;
        sideOk=side.sideApart==60 && std::abs((right.right-moved.left)-span*60/100)<=1 && moved.left-monitorInfo.rcMonitor.left==monitorInfo.rcMonitor.right-right.right && sideOk;
        side.sideApart=100; Fit(side); UpdateOverlays();
        auto block=[&](bool onRight) { return std::any_of(side.scene.begin(),side.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Fill && c.color==Ink::Orange && (c.r.left>=side.width/2)==onRight; }); };
        sideOk=block(false) && !block(true) && sideOk;
        // Live: a car 3 m ahead on the left, then on the right; each bar shows only for its side, 300 ms after it clears.
        app.preview=false; app.frame.connected=app.frame.onTrack=true; app.frame.replay=false;
        auto& car=app.frame.cars[(app.frame.player+1)%10]; car.pct=app.frame.cars[app.frame.player].pct+3/app.session.trackMeters; car.pit=false; car.surface=3;
        app.frame.spotter=2; app.now+=1000; UpdateOverlays();
        sideOk=IsWindowVisible(side.window) && !IsWindowVisible(side.mirror) && block(false) && sideOk;
        app.frame.spotter=3; app.now+=100; UpdateOverlays();
        sideOk=IsWindowVisible(side.window) && IsWindowVisible(side.mirror) && sideOk;
        app.now+=1000; UpdateOverlays();
        sideOk=!IsWindowVisible(side.window) && IsWindowVisible(side.mirror) && block(true) && !block(false) && sideOk;
        side.sideCar=false; UpdateOverlays(); sideOk=!block(true) && sideOk; side.sideCar=true;
        app.frame.spotter=1; app.now+=1000; UpdateOverlays();
        sideOk=!IsWindowVisible(side.window) && !IsWindowVisible(side.mirror) && sideOk;
        app.frame.spotter=2; app.frame.replay=true; app.now+=1000; UpdateOverlays();
        sideOk=!IsWindowVisible(side.window) && sideOk;
        app.frame=savedFrame; app.session=savedSession; side.place=savedPlace; app.hidden=savedHidden; app.preview=true; Fit(side); UpdateOverlays();
        report<<"Side by Side: mirrored bars, distance apart, dragging, each for its side, car position and hold: "<<(sideOk?"PASS":"FAIL")<<"\n"; allOk=sideOk && allOk;
    }
    {
        // Radar: the preview's cars around yours, with a panel and transparent; live it shows with a car in range,
        // until 2 s after, or always while you drive.
        auto& radar=First(RadarKind); const auto savedPlace=radar.place; const auto savedRadar=radar.radar; const auto savedFrame=app.frame; const auto savedSession=app.session; const bool savedHidden=app.hidden;
        app.preview=true; app.hidden=false; radar.place.enabled=true; Fit(radar); UpdateOverlays();
        auto count=[&](DrawCommand::Type type,COLORREF color) { return std::count_if(radar.scene.begin(),radar.scene.end(),[&](const DrawCommand& c){ return c.type==type && (color==CLR_INVALID || c.color==color); }); };
        auto text=[&](const wchar_t* t) { return std::any_of(radar.scene.begin(),radar.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Text && c.text==t; }); };
        bool radarOk=IsWindowVisible(radar.window) && count(DrawCommand::RoundFill,CLR_INVALID)==6 && count(DrawCommand::Outline,Ink::Yellow)==1;
        radarOk=text(L"6.4 m") && text(L"10 m") && text(L"20 m") && count(DrawCommand::Fill,Mix(Ink::Panel,Ink::SideRed,.35))==2 && radarOk;
        radarOk=Export(radar.window,L"build\\qa\\radar.bmp") && radarOk;
        radar.radar.background=false; Fit(radar); UpdateOverlays();
        radarOk=radar.layeredAlpha && radar.pixels && radar.pixels[0]==0 && Export(radar.window,L"build\\qa\\radar-transparent.bmp",true) && radarOk;
        const RECT own=std::find_if(radar.scene.begin(),radar.scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::Outline; })->r;
        radarOk=(radar.pixels[(own.top+own.bottom)/2*radar.width+(own.left+own.right)/2]>>24)==255 && radarOk; // GDI's pixels made opaque.
        radar.radar=savedRadar; radar.radar.range=10; Fit(radar); UpdateOverlays(); radarOk=text(L"10 m") && text(L"5 m") && !text(L"20 m") && radarOk;
        radar.radar.distances=false; UpdateOverlays(); radarOk=!text(L"6.4 m") && radarOk;
        radar.radar=savedRadar; Save(); Load(); radarOk=radar.radar.range==savedRadar.range && radar.radar.background && radarOk;
        // Live: no car in range hides it; a car 8 m ahead shows it, and it stays 2 s after the car left the range.
        app.preview=false; app.frame.connected=app.frame.onTrack=true; app.frame.replay=false; app.frame.spotter=1; radar.radarTracker.Reset();
        for(int i=0;i<MaxCars;++i) if(i!=app.frame.player) app.frame.cars[i].pct=-1;
        auto& car=app.frame.cars[(app.frame.player+1)%10]; const double own_pct=app.frame.cars[app.frame.player].pct;
        car.pit=false; car.surface=3; car.pct=own_pct+60/app.session.trackMeters;
        app.now+=5000; UpdateOverlays(); radarOk=!IsWindowVisible(radar.window) && radarOk;
        car.pct=own_pct+8/app.session.trackMeters; app.now+=100; UpdateOverlays(); radarOk=IsWindowVisible(radar.window) && radarOk;
        car.pct=own_pct+60/app.session.trackMeters; app.now+=1000; UpdateOverlays(); radarOk=IsWindowVisible(radar.window) && radarOk;
        app.now+=1500; UpdateOverlays(); radarOk=!IsWindowVisible(radar.window) && radarOk;
        radar.radar.always=true; UpdateOverlays(); radarOk=IsWindowVisible(radar.window) && radarOk;
        app.frame.replay=true; UpdateOverlays(); radarOk=!IsWindowVisible(radar.window) && radarOk;
        app.frame=savedFrame; app.session=savedSession; radar.place=savedPlace; radar.radar=savedRadar; app.hidden=savedHidden; app.preview=true; radar.radarTracker.Reset(); Fit(radar); UpdateOverlays();
        report<<"Radar: cars and lanes from above, distances, range, transparent, near-cars and always visibility: "<<(radarOk?"PASS":"FAIL")<<"\n"; allOk=radarOk && allOk;
    }
    {
        // Traffic: the preview's sample, with a panel and transparent; live the faster cars within the gap behind you.
        auto& traffic=First(TrafficKind); const auto savedPlace=traffic.place; const auto savedTraffic=traffic.traffic; const auto savedFrame=app.frame; const auto savedSession=app.session; const bool savedHidden=app.hidden;
        app.preview=true; app.hidden=false; traffic.place.enabled=true; traffic.traffic.cars=3; Fit(traffic); UpdateOverlays();
        auto text=[&](const std::wstring& t) { return std::any_of(traffic.scene.begin(),traffic.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Text && c.text==t; }); };
        auto boxes=[&] { return std::count_if(traffic.scene.begin(),traffic.scene.end(),[](const DrawCommand& c){ return c.type==DrawCommand::RoundFill; }); };
        bool trafficOk=IsWindowVisible(traffic.window) && boxes()==3 && text(L"#21  Luca Weber") && text(L"0.8 s") && text(L"2.6 s") && traffic.layeredAlpha;
        trafficOk=Export(traffic.window,L"build\\qa\\traffic.bmp",true) && trafficOk;
        traffic.traffic.background=true; Fit(traffic); UpdateOverlays(); trafficOk=!traffic.layeredAlpha && Export(traffic.window,L"build\\qa\\traffic-panel.bmp") && trafficOk;
        traffic.traffic.cars=1; Fit(traffic); UpdateOverlays(); trafficOk=boxes()==1 && !text(L"1.9 s") && trafficOk;
        // Live: you in a class lapping in 53 s; car 9, a GTP (45 s), 30 m behind on a 2470 m track: 0.55 s in its time.
        app.preview=false; app.frame.connected=app.frame.onTrack=true; app.frame.replay=false; app.frame.pit=false;
        for(auto& d:app.session.drivers) d.estimatedLapTime=53;
        auto& gtp=*std::find_if(app.session.drivers.begin(),app.session.drivers.end(),[](const Driver& d){ return d.index==9; });
        gtp.classId=9; gtp.className="GTP"; gtp.classColor=0xffda59; gtp.estimatedLapTime=45;
        auto& car=app.frame.cars[9]; const auto& own=app.frame.cars[app.frame.player];
        // Placed by lap distance alone, without iRacing's time estimates.
        car.pit=false; car.surface=3; car.estTime=app.frame.cars[app.frame.player].estTime=-1;
        car.pct=std::fmod(own.pct-30/app.session.trackMeters+1,1.);
        app.frame.cars[app.frame.player].pit=false; app.now+=5000; UpdateOverlays();
        trafficOk=IsWindowVisible(traffic.window) && boxes()==1 && text(L"#"+Wide(gtp.number)+L"  "+Wide(gtp.name)) && text(L"0.5 s") && trafficOk;
        // 300 m behind, 5.5 s: gone half a second later. 200 m, 3.6 s: back within a gap of 5 s.
        car.pct=std::fmod(own.pct-300/app.session.trackMeters+1,1.); app.now+=200; UpdateOverlays(); trafficOk=IsWindowVisible(traffic.window) && trafficOk;
        app.now+=500; UpdateOverlays(); trafficOk=!IsWindowVisible(traffic.window) && trafficOk;
        traffic.traffic.gap=5; Save(); Load(); trafficOk=traffic.traffic.gap==5 && traffic.traffic.background && trafficOk;
        car.pct=std::fmod(own.pct-200/app.session.trackMeters+1,1.); app.now+=100; UpdateOverlays(); trafficOk=IsWindowVisible(traffic.window) && text(L"3.6 s") && trafficOk;
        app.frame.replay=true; app.now+=1000; UpdateOverlays(); trafficOk=!IsWindowVisible(traffic.window) && trafficOk;
        app.frame=savedFrame; app.session=savedSession; traffic.place=savedPlace; traffic.traffic=savedTraffic; app.hidden=savedHidden; app.preview=true; Fit(traffic); UpdateOverlays();
        report<<"Traffic: faster cars behind with their gap, boxes and bar, transparent, gap and count settings, visibility: "<<(trafficOk?"PASS":"FAIL")<<"\n"; allOk=trafficOk && allOk;
    }
    {
        auto& o=First(IndicatorsKind);
        const auto place=o.place; const auto settings=o.indicators; const auto frame=app.frame;
        const bool hidden=app.hidden;
        app.hidden=false; app.preview=true; o.place.enabled=true; o.place.opacity=100; o.indicators={};
        Fit(o); UpdateOverlays();
        auto alpha=[&](int x,int y) { return o.pixels?int(o.pixels[(o.height*y/4)*o.width+o.width*x/4]>>24):-1; };
        bool lampsOk=IsWindowVisible(o.window) && o.layeredAlpha && alpha(1,2)==255 && alpha(3,2)==255 && !alpha(0,0);
        lampsOk=Export(o.window,L"build\\qa\\indicators.bmp",true) && lampsOk;
        OpenOverlay(o);
        const HWND list=FindWindowExW(ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr);
        auto* rows=list?reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)):nullptr;
        if(rows) {
            auto row=[&](const wchar_t* title) {
                for(int n=0;n<static_cast<int>(rows->Rows().size());++n) if(rows->Rows()[n].title==title) return n;
                return -1;
            };
            const int sensitivity=row(L"Wheelspin sensitivity");
            lampsOk=lampsOk && sensitivity>=0 && o.indicators.SpinThreshold()==6 && row(L"Wheelspin threshold")==-1;
            rows->PressChoice(sensitivity,SpinCustom);
            const int slider=row(L"Wheelspin threshold");
            rows->SlideTo(slider,20); lampsOk=lampsOk && o.indicators.SpinThreshold()==15;
            rows->SlideTo(slider,1); lampsOk=lampsOk && o.indicators.SpinThreshold()==2;
            rows->SlideTo(slider,8);
            rows->ScrollIntoView(row(L"Hold time"));
            // Opening an overlay while in the tray must still reserve room for its list.
            RECT pane{},host{};
            lampsOk=GetWindowRect(ui.pane,&pane) && GetWindowRect(ui.host.Handle(),&host) && pane.right<=host.left && lampsOk;
            // The close-to-tray test hides the main window. PrintWindow needs it visible.
            const bool wasVisible=IsWindowVisible(app.main);
            if(!wasVisible) ShowWindow(app.main,SW_SHOWNOACTIVATE);
            lampsOk=Export(app.main,L"build\\qa\\wheelspin-settings.bmp") && lampsOk;
            if(!wasVisible) ShowWindow(app.main,SW_HIDE);
            rows->PressChoice(sensitivity,SpinLow); lampsOk=lampsOk && o.indicators.SpinThreshold()==10 && row(L"Wheelspin threshold")==-1;
            rows->PressChoice(sensitivity,SpinHigh); lampsOk=lampsOk && o.indicators.SpinThreshold()==3;
            rows->PressChoice(sensitivity,SpinCustom); lampsOk=lampsOk && o.indicators.SpinThreshold()==8;
        } else lampsOk=false;
        ShowPage(Page::Overlays);
        app.preview=false; app.frame.connected=app.frame.onTrack=true; app.frame.replay=false;
        auto& signals=app.frame.indicators;
        signals.abs={true,false,0}; signals.slip.fill({true,false,0});
        UpdateOverlays(); lampsOk=!IsWindowVisible(o.window) && lampsOk;
        signals.abs={true,true,app.now}; UpdateOverlays(false);
        lampsOk=IsWindowVisible(o.window) && alpha(1,2)==255 && !alpha(3,2) && lampsOk;
        o.indicators.always=true; UpdateOverlays();
        lampsOk=alpha(1,2)==255 && alpha(3,2)==38 && Export(o.window,L"build\\qa\\indicators-dim.bmp",true) && lampsOk;
        signals.abs={true,false,0}; signals.slip[8-MinSpinPct]={true,true,app.now}; UpdateOverlays(false);
        lampsOk=alpha(1,2)==38 && alpha(3,2)==255 && lampsOk;
        o.indicators.vertical=true; o.indicators.holdMs=225; o.indicators.slipColor=3;
        Save(); o.indicators={}; Load(); Fit(o); UpdateOverlays();
        lampsOk=o.indicators.SpinThreshold()==8 && o.indicators.vertical && o.indicators.always && o.indicators.holdMs==225 && o.indicators.slipColor==3 &&
            alpha(2,1)==38 && alpha(2,3)==255 && Export(o.window,L"build\\qa\\indicators-vertical.bmp",true) && lampsOk;
        o.indicators.abs=false; o.indicators.background=true; Fit(o); UpdateOverlays();
        lampsOk=alpha(0,0)==255 && alpha(2,2)==255 && OverlayWidth(o)==LampWidth+2*LampGap && lampsOk;
        app.frame.replay=true; UpdateOverlays(); lampsOk=!IsWindowVisible(o.window) && lampsOk;
        app.frame=frame; o.place=place; o.indicators=settings; app.hidden=hidden; app.preview=true; Fit(o); UpdateOverlays();
        report<<"Driving Indicators: live ABS and SLIP, steady positions, opacity, orientation, background and settings: "<<(lampsOk?"PASS":"FAIL")<<"\n"; allOk=lampsOk && allOk;
    }
    {
        // Adjustments: a sample in its own window; live, the dial you change for its time, with the value before the
        // first change, and in place of the Relative and the Standings at their sizes.
        auto& adjust=First(AdjustmentsKind); auto& relative=First(RelativeKind); auto& standings=First(StandingsKind);
        const auto savedPlace=adjust.place; const auto savedAdjust=adjust.adjust; const auto savedFrame=app.frame; const bool savedHidden=app.hidden;
        app.preview=true; app.hidden=false; adjust.place.enabled=true; adjust.adjust=AdjustmentSettings{}; Fit(adjust); UpdateOverlays();
        auto text=[&](const Overlay& o,const std::wstring& t) { return std::any_of(o.scene.begin(),o.scene.end(),[&](const DrawCommand& c){ return c.type==DrawCommand::Text && c.text==t; }); };
        bool adjustOk=IsWindowVisible(adjust.window) && text(adjust,L"ABS") && text(adjust,L"4");
        adjustOk=Export(adjust.window,L"build\\qa\\adjustments.bmp") && adjustOk;
        // Live: 3 s in the car, then ABS from 3 down to 1 in two steps.
        app.preview=false; app.frame.connected=app.frame.onTrack=true; app.frame.replay=false; app.frame.time=100;
        app.frame.dialsKnown=1u<<AbsDial|1u<<AntiRollFrontDial; app.frame.dials[AbsDial]=3; app.frame.dials[AntiRollFrontDial]=4;
        app.dialWatcher.Reset(); app.now+=1000; UpdateOverlays(); adjustOk=!IsWindowVisible(adjust.window) && adjustOk;
        app.frame.time+=3; app.frame.dials[AbsDial]=2; app.now+=1000; UpdateOverlays();
        adjust.adjust.was=true; app.frame.time+=.5; app.frame.dials[AbsDial]=1; app.now+=500; UpdateOverlays();
        adjustOk=IsWindowVisible(adjust.window) && text(adjust,L"1") && text(adjust,L"was 3") && adjustOk;
        app.now+=3100; UpdateOverlays(); adjustOk=!IsWindowVisible(adjust.window) && adjustOk;
        // Preserve the driver row and gaps instead of replacing the Relative.
        auto& alert=First(RaceAlertsKind); const auto oldPlace=alert.place;
        alert.place.enabled=true; app.frame.pit=false;
        app.watch.group="GTP"; app.watch.remaining=2; app.watch.passed=true;
        InvalidateModel(); UpdateOverlays();
        adjustOk=text(relative,L"Still 2 GTP") && Export(relative.window,L"build\\qa\\relative-group.bmp") && adjustOk;
        // Even a legacy instance with GroupInfo enabled must stay hidden for a faster group.
        alert.alerts[FasterGroup]=true; UpdateOverlays();
        bool raceOk=!IsWindowVisible(alert.window) && RaceNotice(alert).type<0;
        app.watch.slowMetres=180; UpdateOverlays();
        raceOk=text(relative,L"SLOW · 180 m") && text(alert,L"SLOW · 180 m") && Export(alert.window,L"build\\qa\\race-alerts-slow.bmp") && raceOk;
        relative.alerts[SlowAhead]=false; alert.alerts={false,false,true}; UpdateOverlays();
        raceOk=text(relative,L"Still 2 GTP") && text(alert,L"SLOW · 180 m") && raceOk;
        app.watch.slowMetres=-1; UpdateOverlays();
        raceOk=!IsWindowVisible(alert.window) && text(relative,L"Still 2 GTP") && raceOk;
        alert.alerts.fill(true); relative.alerts.fill(true); app.watch={};
        app.watch.behind={"7",-.2,app.frame.time+3};
        UpdateOverlays();
        raceOk=text(relative,L"Behind #7 · Gained 0.2 s") && text(alert,L"GAINED IN TRAFFIC") && text(alert,L"Behind #7 · 0.2 s") && raceOk;
        app.watch.ahead={"14",.4,app.frame.time+4}; UpdateOverlays();
        raceOk=text(relative,L"Ahead #14 · Lost 0.4 s") && text(alert,L"Ahead #14 · Lost 0.4 s") &&
            text(alert,L"Behind #7 · Gained 0.2 s") && Export(alert.window,L"build\\qa\\race-alerts-after.bmp") && raceOk;
        app.watch.behind.showUntil=app.frame.time; UpdateOverlays();
        raceOk=text(alert,L"LOST IN TRAFFIC") && text(alert,L"Ahead #14 · 0.4 s") && raceOk;
        app.watch.ahead.showUntil=app.frame.time; UpdateOverlays();
        raceOk=!IsWindowVisible(alert.window) && raceOk;
        app.watch.slowMetres=20; app.stale=true; UpdateOverlays();
        raceOk=!IsWindowVisible(alert.window) && raceOk;
        report<<"Race Alerts: live priority, slow only, same text, exit and stale data: "<<(raceOk?"PASS":"FAIL")<<"\n";
        allOk=raceOk && allOk;
        app.watch={}; alert.place=oldPlace;
        adjustOk=text(relative,L"NO DATA") && adjustOk;
        app.stale=false;
        // In your row, then in place of the Standings with the time left.
        adjust.adjust.replace=RelativeKind; app.frame.time+=1; app.frame.dials[AntiRollFrontDial]=5; app.now+=100; UpdateOverlays();
        adjustOk=!IsWindowVisible(adjust.window) && text(relative,L"ARB front 5") && adjustOk;
        adjustOk=Export(relative.window,L"build\\qa\\adjustments-relative.bmp") && adjustOk;
        adjust.adjust.replace=StandingsKind; adjust.adjust.timer=true; app.frame.time+=1; app.frame.dials[AntiRollFrontDial]=6; app.now+=100; UpdateOverlays();
        adjustOk=text(standings,L"ARB front") && !text(relative,L"ARB front 5") && adjustOk;
        adjustOk=Export(standings.window,L"build\\qa\\adjustments-standings.bmp") && adjustOk;
        app.now+=3100; UpdateOverlays(); adjustOk=!text(standings,L"ARB front") && adjustOk;
        Save(); Load(); adjustOk=adjust.adjust.replace==StandingsKind && adjust.adjust.timer && adjust.adjust.was && adjustOk;
        app.frame=savedFrame; adjust.place=savedPlace; adjust.adjust=savedAdjust; app.hidden=savedHidden; app.preview=true; app.dialWatcher.Reset(); Fit(adjust); UpdateOverlays();
        report<<"Adjustments: sample, a changed dial with the value before, gone after its time, in place of the Relative and Standings, settings: "<<(adjustOk?"PASS":"FAIL")<<"\n"; allOk=adjustOk && allOk;
    }
    app.preview=true; PreviewData(0);
    bool orderOk=true;
    for(int kind=0;kind<2;++kind) {
        const auto original=First(kind).table.columnOrder; const auto other=First(1-kind).table.columnOrder;
        orderOk=!MoveInOrder(First(kind).table.columnOrder,original.front(),-1) && First(kind).table.columnOrder==original && orderOk;
        orderOk=MoveInOrder(First(kind).table.columnOrder,original.front(),1) && orderOk;
        orderOk=First(kind).table.columnOrder[0]==original[1] && First(1-kind).table.columnOrder==other && orderOk;
        First(kind).table.columnOrder=original;
        for(size_t i=1;i<original.size();++i) MoveInOrder(First(kind).table.columnOrder,original.back(),-1);
        const auto changed=First(kind).table.columnOrder; Load(); orderOk=First(kind).table.columnOrder==changed && changed.front()==original.back() && orderOk;
        OpenOverlay(First(kind)); ok=Export(app.main,L"build\\qa\\column-order-"+std::to_wstring(kind)+L".bmp") && ok;
        UpdateOverlays(); ok=Export(First(kind).window,L"build\\qa\\reordered-"+std::to_wstring(kind)+L".bmp") && ok;
        First(kind).table.columnOrder=original; SettingChanged();
    }
    ShowPage(Page::Overlays);
    allOk=orderOk && allOk; report<<"Independent column ordering, move boundaries, hidden-column positions and persistence: "<<(orderOk?"PASS":"FAIL")<<"\n";
    {
        // Dragging a row of a sortable list with the mouse: press on its grip, move past other rows' middles, release.
        bool dragOk=true;
        HWND listParent=nullptr; // The page's list unless set.
        auto rowList=[&]{ const HWND list=FindWindowExW(listParent?listParent:ui.host.Content(),nullptr,L"LaunchMateRowList",nullptr); return list?reinterpret_cast<RowList*>(GetWindowLongPtrW(list,GWLP_USERDATA)):nullptr; };
        auto drag=[&](int from,int to) {
            auto* list=rowList(); if(!list) return false;
            // Both rows in view, and the mouse released just past the middle of the row whose place it takes.
            list->ScrollIntoView(from); list->ScrollIntoView(to);
            const RECT a=list->RowRect(from), b=list->RowRect(to); const HWND w=list->Handle();
            const int x=a.left+MulDiv(19,GetDpiForWindow(w),96), y=(a.top+a.bottom)/2, target=(b.top+b.bottom)/2+(to>from?3:-3); // On the grip.
            SendMessageW(w,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
            for(int step=1;step<=4;++step) SendMessageW(w,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x,y+(target-y)*step/4));
            SendMessageW(w,WM_LBUTTONUP,0,MAKELPARAM(x,target)); PumpFor(450);
            return true;
        };
        auto rowOf=[&](const std::wstring& title) { auto* list=rowList(); if(list) for(size_t i=0;i<list->Rows().size();++i) if(list->Rows()[i].title==title) return static_cast<int>(i); return -1; };
        // Fuel: the first module dragged two places down.
        auto& fuel=First(FuelKind); const auto fuelOrder=fuel.fuel.order;
        OpenOverlay(fuel); UpdateWindow(app.main);
        const int first=rowOf(FuelModules[fuelOrder[0]].title), third=rowOf(FuelModules[fuelOrder[2]].title);
        dragOk=first>=0 && third>=0 && drag(first,third) && dragOk;
        dragOk=fuel.fuel.order[0]==fuelOrder[1] && fuel.fuel.order[1]==fuelOrder[2] && fuel.fuel.order[2]==fuelOrder[0] && dragOk;
        // And dragged back up to the top.
        const int moved=rowOf(FuelModules[fuelOrder[0]].title), top=rowOf(FuelModules[fuelOrder[1]].title);
        dragOk=drag(moved,top) && fuel.fuel.order==fuelOrder && dragOk;
        // Standings: the third column dragged to the top. The status badge has no row: it stays right after Driver.
        auto& standings=First(StandingsKind); const auto columns=standings.table.columnOrder;
        OpenOverlay(standings); UpdateWindow(app.main);
        // The columns are the list's one drag group, in their order.
        std::vector<int> group; if(auto* list=rowList()) for(size_t i=0;i<list->Rows().size();++i) if(list->Rows()[i].dragGroup) group.push_back(static_cast<int>(i));
        const int thirdColumn=group.size()>2?group[2]:-1, firstColumn=group.empty()?-1:group.front();
        std::vector<int> listed=columns; std::erase(listed,static_cast<int>(StatusColumn));
        dragOk=group.size()==listed.size() && drag(thirdColumn,firstColumn) && standings.table.columnOrder.front()==listed[2] && dragOk;
        auto statusAfterDriver=[&]{ const auto& order=standings.table.columnOrder; const auto driver=std::find(order.begin(),order.end(),static_cast<int>(DriverColumn)); return driver!=order.end() && driver+1!=order.end() && driver[1]==StatusColumn; };
        dragOk=statusAfterDriver() && dragOk;
        // Driver dragged three places down: the badge goes along.
        listed=standings.table.columnOrder; std::erase(listed,static_cast<int>(StatusColumn));
        const size_t driverRow=std::find(listed.begin(),listed.end(),static_cast<int>(DriverColumn))-listed.begin();
        dragOk=driverRow+3<group.size() && drag(group[driverRow],group[driverRow+3]) && dragOk;
        listed=standings.table.columnOrder; std::erase(listed,static_cast<int>(StatusColumn));
        dragOk=driverRow+3<listed.size() && listed[driverRow+3]==DriverColumn && statusAfterDriver() && dragOk;
        auto* list=rowList(); dragOk=list && std::none_of(list->Rows().begin(),list->Rows().end(),[](const RowList::Row& r){ return r.title==L"Status badge"; }) && dragOk;
        standings.table.columnOrder=columns; SettingChanged();
        // Layouts: their priority order.
        const auto layouts=app.layouts;
        AddLayout(true); AddLayout(true); ShowPage(Page::Overlays); UpdateWindow(app.main); listParent=ui.pane;
        const int lastLayout=rowOf(app.layouts.back().name), firstLayout=rowOf(app.layouts.front().name), lastId=app.layouts.back().id;
        dragOk=lastLayout>=0 && firstLayout>=0 && drag(lastLayout,firstLayout) && app.layouts.front().id==lastId && dragOk;
        while(app.layouts.size()>layouts.size()) { for(const auto& l:app.layouts) if(std::none_of(layouts.begin(),layouts.end(),[&](const Layout& k){return k.id==l.id;})) { RemoveLayout(l.id); break; } }
        app.layouts=layouts; SwitchLayout(layouts.front().id); Save(); ShowPage(Page::Overlays);
        report<<"Dragging rows: modules, columns and layouts reorder by mouse, the status badge goes with Driver: "<<(dragOk?"PASS":"FAIL")<<"\n"; allOk=dragOk && allOk;
    }
    {
        // Class laps stored between sessions: written and read back the same; another length, layout or resolution refused.
        Session s; s.trackId=353; s.trackName="limerock 2019 gp"; s.trackConfig="Grand Prix"; s.trackMeters=2400;
        std::vector<double> times(240); for(int i=0;i<240;++i) times[i]=i*.25+std::sin(i*.1);
        const auto file=std::filesystem::path(app.config).parent_path()/L"pace"/L"v1"/L"diagnostics.txt";
        const int savedWetness=app.frame.trackWetness; app.frame.trackWetness=1;
        bool paceOk=WritePaceFile(file,s,61.5,times,"formulavee formulavee2",1); // A car path with a space, as iRacing has them.
        double lap=0; std::vector<double> back;
        paceOk=ReadPaceFile(file,s,240,lap,back) && lap==61.5 && back.size()==times.size() && std::abs(back[100]-times[100])<1e-6 && paceOk;
        auto longer=s; longer.trackMeters=2500; auto renamed=s; renamed.trackConfig="Chicane";
        paceOk=!ReadPaceFile(file,longer,240,lap,back) && !ReadPaceFile(file,renamed,240,lap,back) && !ReadPaceFile(file,s,250,lap,back) && paceOk;
        app.frame.trackWetness=4; paceOk=!ReadPaceFile(file,s,240,lap,back) && paceOk;
        app.frame.trackWetness=savedWetness;
        std::error_code error; std::filesystem::remove(file,error);
        report<<"Stored class laps: written and read back, other track length, layout or resolution refused: "<<(paceOk?"PASS":"FAIL")<<"\n"; allOk=paceOk && allOk;
    }
    {
        // Copying the Standings' columns to the Relative: the shared columns in the Standings' order with their
        // options; the Relative's own Best/Last setting stays.
        auto& standings=First(StandingsKind); auto& relative=First(RelativeKind);
        const auto savedStandings=standings.table, savedRelative=relative.table;
        MoveToPlace(standings.table.columnOrder,BrandColumn,PositionColumn); standings.table.brandName=false; standings.table.driverColumns[0]=true; standings.table.nameFormat=2;
        standings.table.sectorGap=2; standings.table.topSpeedSession=true; standings.table.teamStatus=true;
        relative.table.sectorGap=0; relative.table.topSpeedSession=false; relative.table.teamStatus=false;
        relative.table.best=true; CopyColumns(standings,relative);
        std::vector<int> shared; for(int id:standings.table.columnOrder) if(std::find(savedRelative.columnOrder.begin(),savedRelative.columnOrder.end(),id)!=savedRelative.columnOrder.end()) shared.push_back(id);
        bool copyOk=relative.table.columnOrder==shared && relative.table.columnOrder.front()==BrandColumn && !relative.table.brandName && relative.table.driverColumns[0] && relative.table.nameFormat==2 && relative.table.best;
        Save(); Load(); copyOk=First(RelativeKind).table.columnOrder.front()==BrandColumn && relative.table.sectorGap==2
            && relative.table.topSpeedSession && relative.table.teamStatus && copyOk;
        First(StandingsKind).table=savedStandings; First(RelativeKind).table=savedRelative; SettingChanged();
        // Between two of a kind its own switches go too: Best, Last and Position between Relatives, Laps and Gained
        // between Standings; rows and gap decimals stay.
        auto& relative2=NewInstance(RelativeKind); auto& r1=First(RelativeKind);
        r1.table.best=true; r1.table.last=true; r1.table.classPositions=false; r1.table.gapDecimals=3; CopyColumns(r1,relative2);
        copyOk=relative2.table.best && relative2.table.last && !relative2.table.classPositions && relative2.table.gapDecimals==1 && copyOk;
        auto& standings2=NewInstance(StandingsKind); auto& s1=First(StandingsKind);
        s1.table.laps=true; s1.table.gained=true; CopyColumns(s1,standings2);
        copyOk=standings2.table.laps && standings2.table.gained && copyOk;
        RemoveInstance(relative2); RemoveInstance(standings2);
        First(StandingsKind).table=savedStandings; First(RelativeKind).table=savedRelative; SettingChanged();
        report<<"Copying columns between and within the Relative and Standings: order, visibility and options: "<<(copyOk?"PASS":"FAIL")<<"\n"; allOk=copyOk && allOk;
    }
    bool cornersOk=true;
    for(int kind=0;kind<OverlayCount;++kind) {
        if(kind==SideWarningKind) continue; // Its bars stay centred on their monitor; only their height is placed.
        auto& overlay=First(kind); const auto original=overlay.place;
        overlay.place.growLeft=overlay.place.growUp=false; overlay.place.scale=100;
        SetOverlayOrigin(overlay,monitor.rcWork.left+300,monitor.rcWork.top+250); Fit(overlay);
        for(int corner=0;corner<4;++corner) {
            RECT before{},grown{},shrunk{}; GetWindowRect(overlay.window,&before);
            SetOverlayCorner(First(kind),corner);
            GetWindowRect(overlay.window,&shrunk);
            cornersOk=EqualRect(&before,&shrunk) && cornersOk;
            overlay.place.scale=130; Fit(overlay); GetWindowRect(overlay.window,&grown);
            cornersOk=((corner&1)?grown.right==before.right:grown.left==before.left) && ((corner&2)?grown.bottom==before.bottom:grown.top==before.top) && cornersOk;
            cornersOk=grown.right-grown.left>before.right-before.left && grown.bottom-grown.top>before.bottom-before.top && cornersOk;
            overlay.place.scale=100; Fit(overlay); GetWindowRect(overlay.window,&shrunk);
            cornersOk=EqualRect(&before,&shrunk) && cornersOk;
        }
        ok=Export(First(kind).window,L"build\\qa\\fixed-corner-"+std::to_wstring(kind)+L".bmp") && ok;
        const int anchorX=overlay.place.x,anchorY=overlay.place.y; Save();
        overlay.place.growLeft=overlay.place.growUp=false; overlay.place.x=overlay.place.y=0; Load();
        cornersOk=overlay.place.growLeft && overlay.place.growUp && overlay.place.x==anchorX && overlay.place.y==anchorY && cornersOk;
        overlay.place=original; Fit(overlay); Save();
    }
    ok=cornersOk && ok;
    report<<"Anchor corner: all four corners on every overlay, resize/shrink, no jump on selection and persisted anchors: "<<(cornersOk?"PASS":"FAIL")<<"\n"; allOk=(cornersOk) && allOk;
    {
        // Deleting the original or last profile must survive a reload, without
        // deleting global settings or bringing old plain overlay sections back.
        Save(); const auto originalConfig=app.config;
        const auto deletionConfig=(std::filesystem::path(app.config).parent_path()/L"layout-deletion.ini").wstring();
        bool deletionOk=CopyFileW(originalConfig.c_str(),deletionConfig.c_str(),FALSE)!=FALSE;
        app.config=deletionConfig; Load(); ShowPage(Page::Overlays);
        auto& extra=NewInstance(RelativeKind); extra.customName=L"Old instance"; extra.place.x=539; Save();
        WritePrivateProfileStringW(L"General",L"DeletionProbe",L"keep",app.config.c_str());
        WritePrivateProfileStringW(L"Weather notes",L"Keep",L"yes",app.config.c_str());
        AddLayout(true); const int survivor=app.layout; SwitchLayout(1);
        RemoveLayout(1); Load(); ShowPage(Page::Overlays);
        wchar_t missing[32]{}, preserved[32]{};
        GetPrivateProfileStringW(L"Relative 2",L"DisplayName",L"",missing,32,app.config.c_str());
        GetPrivateProfileStringW(L"General",L"DeletionProbe",L"",preserved,32,app.config.c_str());
        deletionOk=app.layouts.size()==1 && app.layout==survivor && app.layouts.front().id==survivor && !missing[0] &&
            std::wstring(preserved)==L"keep" && InstanceCount(RelativeKind)==2 && deletionOk;
        GetPrivateProfileStringW(L"Weather notes",L"Keep",L"",preserved,32,app.config.c_str());
        deletionOk=std::wstring(preserved)==L"yes" && deletionOk;
        RemoveLayout(survivor); Load(); ShowPage(Page::Overlays); UpdateOverlays();
        deletionOk=app.layouts.empty() && app.overlays.empty() && app.activeLayouts.empty() && app.previewLayouts.empty() && app.layout==0 && ReadInt(L"Layouts",L"Count",-1)==0 && deletionOk;
        OpenRaceControl(); UpdateRaceControl(true); CloseRaceControl();
        deletionOk=app.overlays.empty() && deletionOk;
        AddLayout(false);
        deletionOk=app.layouts.size()==1 && app.overlays.size()==OverlayCount && First(RelativeKind).customName.empty() &&
            First(RelativeKind).place.x!=539 && InstanceCount(RelativeKind)==1 && deletionOk;
        ui.overlay=nullptr; app.config=originalConfig; Load(); ShowPage(Page::Overlays); UpdateOverlays();
        report<<"Layouts: delete Default and last layout, preserve globals, persist empty state, Race Control without layouts and fresh recreation: "<<(deletionOk?"PASS":"FAIL")<<"\n";
        allOk=deletionOk && allOk;
    }
    Frame liveFrame; Session liveSession; Telemetry liveTelemetry;
    if(liveTelemetry.Read(liveFrame,liveSession)) {
        app.preview=false; app.frame=liveFrame; app.session=liveSession; First(StandingsKind).table.standings={}; raceControl.message.clear();
        OpenRaceControl(); UpdateRaceControl(true); ok=Export(raceControl.window,L"build\\qa\\race-control-live.bmp") && ok;
        int counters=0; for(const auto& d:liveSession.drivers) counters+=d.incidentCount>=0;
        report<<"Live Race Control: rows="<<raceControl.rows.size()<<"; incident counters="<<counters<<"; track meters="<<liveSession.trackMeters<<"; camera group="<<liveFrame.cameraGroup<<"; replay session="<<liveFrame.replaySession<<"\n";
    }
    // Exercise the actual window procedure with no tray, still using only the QA config.
    app.diagnostics=false; app.trayAvailable=false;
    ShowWindow(app.main,SW_SHOWNOACTIVATE);
    SendMessageW(app.main,WM_SIZE,SIZE_MINIMIZED,0);
    bool trayFallbackOk=IsWindowVisible(app.main)!=FALSE;
    SendMessageW(app.main,WM_CLOSE,0,0);
    trayFallbackOk=!IsWindow(app.main) && trayFallbackOk;
    report<<"Missing tray icon keeps minimize accessible and closes the app on exit: "<<(trayFallbackOk?"PASS":"FAIL")<<"\n"; allOk=(trayFallbackOk) && allOk;
    ok=trayFallbackOk && listOk && updateOk && startupOk && ok;
    if(IsWindow(app.main)) DestroyWindow(app.main);
    DeleteObject(app.brush); return allOk && ok?0:2;
}
// Real-time, identical sample workload for external process CPU/GPU counter sampling.
#include "RendererBenchmark.inc"
#include "GdiAlphaDiagnostics.inc"
// This only uses QA settings, and never replaces a running RaceMate instance.
double QpcSeconds();
int RunSpoutBenchmark(bool output) {
    SetPriorityClass(GetCurrentProcess(),IDLE_PRIORITY_CLASS);
    PROCESS_POWER_THROTTLING_STATE throttling{PROCESS_POWER_THROTTLING_CURRENT_VERSION,PROCESS_POWER_THROTTLING_EXECUTION_SPEED,PROCESS_POWER_THROTTLING_EXECUTION_SPEED};
    SetProcessInformation(GetCurrentProcess(),ProcessPowerThrottling,&throttling,sizeof(throttling));
    app.diagnostics=false; // Animate preview data, unlike fixed diagnostic screenshots.
    app.preview=true; app.edit=false; app.hidden=false;
    const bool stress=GetEnvironmentVariableW(L"RACEMATE_SPOUT_STRESS",nullptr,0)!=0;
    const bool backgroundOnly=GetEnvironmentVariableW(L"RACEMATE_BENCH_BACKGROUND_ONLY",nullptr,0)!=0;
    for(auto& o:app.overlays) {
        o.place={}; o.place.spoutPremultiplied=spoutPremultiplied; o.place.rate=DefaultRates[o.kind]; o.place.opacity=90;
        o.place.backgroundOnly=backgroundOnly;
        o.place.enabled=o.number==1 && (o.kind==RelativeKind || o.kind==StandingsKind || o.kind==FuelKind ||
            (stress && (o.kind==RadarKind || o.kind==TrackMapKind)));
        o.place.spout=o.place.enabled && output;
        o.place.rounded=o.kind==RelativeKind;
        // Keep the initialized default columns/modules from Load(), rather than
        // zero-initialized TableSettings/FuelSettings (which would hide their contents).
        o.map.layout=CircleLayout;
        // Keep the tested desktop output active, but away from the user's visible desktop.
        o.place.x=-20000; o.place.y=-20000; Fit(o);
        SetWindowPos(o.window,nullptr,-20000,-20000,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    profiler.on=true; profiler.autoWrite=false;
    const auto root=std::filesystem::path(L"build/qa")/std::to_wstring(GetCurrentProcessId());
    const auto stop=root.wstring()+L".stop";
    const double start=QpcSeconds();
    while(QpcSeconds()-start<60 && GetFileAttributesW(stop.c_str())==INVALID_FILE_ATTRIBUTES) {
        app.now=GetTickCount64();
        const double time=QpcSeconds()-start;
        PreviewData(time);
        // The normal preview intentionally keeps constant gaps. Change them here
        // so Relative actually exports at 10 Hz, rather than timing an idle image.
        for(int i=0;i<10;++i) {
            auto& car=app.frame.cars[i];
            car.pct=std::fmod(car.pct+.005*std::sin(time*(.7+i*.13))+1,1.);
            car.estTime=car.pct*PreviewLeaderPace;
            car.f2Time+=.5*std::sin(time*(.9+i*.1));
            car.last+=.1*std::sin(time+i);
        }
        UpdateOverlays(false);
        for(const auto& o:app.overlays) if(o.place.enabled) {
            RECT position{}; GetWindowRect(o.window,&position);
            if(position.left>-10000) SetWindowPos(o.window,nullptr,-20000,-20000,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }
        MSG message{}; while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
            if(message.message!=WM_TIMER) { TranslateMessage(&message); DispatchMessageW(&message); }
        }
        Sleep(10);
    }
    std::ofstream report(root.wstring()+L".txt");
    report<<"Spout="<<output<<", stress="<<stress<<", backgroundOnly="<<backgroundOnly<<"\n";
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    for(auto& o:app.overlays) if(o.place.enabled) {
        report<<o.kind<<": "<<o.width<<"x"<<o.height<<" @ "<<o.place.rate<<" Hz\n";
        const auto& e=profiler.At(ProfileName(o,"Spout image preparation and queue"));
        report<<"  exports="<<e.calls<<", preparation us/export="<<(e.calls?e.ticks*1e6/frequency.QuadPart/e.calls:0)<<"\n";
        const auto& drawing=profiler.At(ProfileName(o,"  drawing"));
        report<<"  draws="<<drawing.calls<<", drawing us/frame="<<(drawing.calls?drawing.ticks*1e6/frequency.QuadPart/drawing.calls:0)<<"\n";
        if(backgroundOnly) {
            size_t opaque=0,background=0,invalid=0;
            for(size_t i=0;i<static_cast<size_t>(o.width)*o.height;++i) {
                const auto p=o.dibPixels[i],a=p>>24;
                opaque+=a==255; background+=a==229;
                invalid+=((p&255)>a || ((p>>8)&255)>a || ((p>>16)&255)>a);
            }
            report<<"  alpha validation: opaque="<<opaque<<", background="<<background<<", invalid premultiplied="<<invalid<<"\n";
            Export(o.window,root.wstring()+L"-"+std::to_wstring(o.kind)+L".bmp",true);
        }
    }
    for(auto& o:app.overlays) DestroyOverlay(o);
    return 0;
}
// Main-thread cost of one connected refresh with a 60-car multiclass race and every overlay visible.
int RunTickBenchmark() {
    // Move mode drops WS_EX_TRANSPARENT so UpdateWindow paints synchronously instead of deferring to the message loop.
    app.preview=false; app.edit=true; app.hidden=false;
    for(auto& o:app.overlays) { o.place.enabled=true; o.place.scale=100; o.place.rate=DefaultRates[o.kind]; }
    First(WeatherKind).weather.display.fill(true); First(FuelKind).fuel.display.fill(true); First(FuelKind).fuel.figures.fill(true);
    First(StandingsKind).table.interval=true; First(1).table.driverColumns[0]=First(1).table.driverColumns[1]=First(0).table.driverColumns[4]=true;
    Session session=DemoSession(); session.drivers.clear(); session.key="benchmark"; session.number=0; session.trackMeters=7004;
    const char* classes[]={"GTP","LMP2","GT3"}; const unsigned colors[]={0xffda59,0x33ceff,0xff5888};
    for(int i=0;i<60;++i) session.drivers.push_back({i,i%3+1,1500+i*37,colors[i%3],false,false,"Driver Number "+std::to_string(i),std::to_string(i+1),classes[i%3],"Car","car",0,"A 3.45"});
    session.player=7; app.session=session;
    // Include actual track-map rendering when the QA cache was prepared, without
    // fetching assets or timing initial SVG parsing as part of a connected refresh.
    bool mapPrepared=false; std::error_code mapError;
    if(std::filesystem::exists(TrackMapCache()/L"353"/L"source.txt",mapError)) {
        const std::atomic_bool cancelled=false; auto loaded=trackmap::Load(*trackmap::FindSource(353,"limerock 2019 gp"),TrackMapCache(),cancelled);
        if(loaded.map) {
            app.session.trackId=353; app.session.trackName="limerock 2019 gp";
            trackMap.task.Cancel(); trackMap.identity="353:limerock2019gp"; trackMap.id=353;
            trackMap.track=loaded.track; trackMap.geometry=std::move(loaded.map.geometry); trackMap.ready=trackMap.cached=true; ++trackMap.revision; mapPrepared=true;
        }
    }
    Frame frame=DemoFrame(0); frame.player=7; frame.session=0; frame.state=4; frame.pit=false; frame.timeLeft=3600; frame.cars={};
    double progress[60];
    for(int i=0;i<60;++i) progress[i]=10+(60-i)*.02;
    LARGE_INTEGER frequency{},start{},end{}; QueryPerformanceFrequency(&frequency);
    FILETIME created{},exited{},kernelBefore{},userBefore{},kernelAfter{},userAfter{};
    constexpr int iterations=3000; double phases[3]{},paints[OverlayCount]{}; int changes[OverlayCount]{};
    bool rated=false; // false: every overlay refreshes on every step; true: each at its own rate, steps 100 ms apart.
    auto step=[&](int t) {
        frame.time=1000+t*.1; frame.timeLeft=3600-t*.1;
        for(int i=0;i<60;++i) {
            progress[i]+=.1/(120+(i%3)*6+(i%7)*.3);
            auto& c=frame.cars[i]; c.completed=static_cast<int>(progress[i]); c.lap=c.completed+1; c.pct=progress[i]-c.completed;
            c.estTime=c.pct*120; c.best=119+i*.05; c.last=120+i*.05; c.surface=3; c.f2Time=(progress[0]-progress[i])*120+std::sin(t*.37+i)*.4;
            c.estTime+=std::sin(t*.29+i*1.7)*.3;
        }
        std::vector<int> order(60); for(int i=0;i<60;++i) order[i]=i;
        std::sort(order.begin(),order.end(),[&](int a,int b){return progress[a]>progress[b];});
        int classCount[4]{};
        for(int p=0;p<60;++p) { auto& c=frame.cars[order[p]]; c.position=p+1; c.classPosition=++classCount[order[p]%3+1]; }
        frame.lapCompleted=frame.cars[7].completed; frame.lapPct=frame.cars[7].pct; frame.fuel=60-frame.time*.02;
        std::array<std::vector<DrawCommand>,OverlayCount> previous; for(const auto& o:app.overlays) previous[o.kind]=o.scene;
        LARGE_INTEGER a{},b{},c{},d{};
        QueryPerformanceCounter(&a); app.frame=frame; ProcessFrame(true);
        QueryPerformanceCounter(&b); app.now=static_cast<ULONGLONG>(t)*100; app.timerMs=100; UpdateOverlays(!rated); UpdateRaceControl();
        for(const auto& o:app.overlays) changes[o.kind]+=!(o.scene==previous[o.kind]);
        QueryPerformanceCounter(&c);
        for(auto& o:app.overlays) { LARGE_INTEGER before{},after{}; QueryPerformanceCounter(&before); UpdateWindow(o.window); QueryPerformanceCounter(&after); paints[o.kind]+=after.QuadPart-before.QuadPart; }
        QueryPerformanceCounter(&d); phases[0]+=b.QuadPart-a.QuadPart; phases[1]+=c.QuadPart-b.QuadPart; phases[2]+=d.QuadPart-c.QuadPart;
    };
    for(int t=0;t<100;++t) step(t);
    for(double& phase:phases) phase=0;
    for(double& paint:paints) paint=0;
    for(int& change:changes) change=0;
    PROCESS_MEMORY_COUNTERS memoryBefore{sizeof(memoryBefore)},memoryAfter{sizeof(memoryAfter)};
    GetProcessMemoryInfo(GetCurrentProcess(),&memoryBefore,sizeof(memoryBefore));
    refreshTicks.fill(0);
    GetThreadTimes(GetCurrentThread(),&created,&exited,&kernelBefore,&userBefore); QueryPerformanceCounter(&start);
    for(int t=100;t<100+iterations;++t) step(t);
    QueryPerformanceCounter(&end); GetThreadTimes(GetCurrentThread(),&created,&exited,&kernelAfter,&userAfter);
    GetProcessMemoryInfo(GetCurrentProcess(),&memoryAfter,sizeof(memoryAfter));
    auto ticks=[](FILETIME a,FILETIME b){ return (ULARGE_INTEGER{{b.dwLowDateTime,b.dwHighDateTime}}.QuadPart-ULARGE_INTEGER{{a.dwLowDateTime,a.dwHighDateTime}}.QuadPart)/10.0; };
    const double cpu=(ticks(kernelBefore,kernelAfter)+ticks(userBefore,userAfter))/iterations;
    const double wall=(end.QuadPart-start.QuadPart)*1e6/frequency.QuadPart/iterations;
    std::ofstream report("build/qa/benchmark.txt");
    report<<"Official track-map geometry and 60 car markers included: "<<mapPrepared<<"\n";
    report<<"60-car race, all overlays visible, "<<iterations<<" refreshes: "<<wall<<" us wall, "<<cpu<<" us CPU per refresh\n";
    report<<"  model "<<phases[0]*1e6/frequency.QuadPart/iterations<<" us, overlay update "<<phases[1]*1e6/frequency.QuadPart/iterations<<" us, paint "<<phases[2]*1e6/frequency.QuadPart/iterations<<" us\n";
    // Update: scene, changed areas and drawing into the buffer. Screen: copying the buffer to the window.
    for(const auto& o:app.overlays) report<<"  overlay "<<o.kind<<": "<<changes[o.kind]<<" repaints, update "<<static_cast<double>(refreshTicks[o.kind])*1e6/frequency.QuadPart/iterations<<" us, screen "<<paints[o.kind]*1e6/frequency.QuadPart/iterations<<" us per refresh"<<std::endl;
    // Page faults (almost all soft: memory already in RAM) and the working set it ran in.
    report<<"  page faults "<<static_cast<double>(memoryAfter.PageFaultCount-memoryBefore.PageFaultCount)/iterations<<" per refresh, working set "
        <<memoryAfter.WorkingSetSize/1024<<" KB, peak "<<memoryAfter.PeakWorkingSetSize/1024<<" KB"<<std::endl;
    // The same race with each overlay at its default rate and telemetry at 10 Hz: CPU per second of racing.
    rated=true; for(auto& o:app.overlays) o.due=0;
    for(int t=0;t<100;++t) step(t);
    GetThreadTimes(GetCurrentThread(),&created,&exited,&kernelBefore,&userBefore);
    for(int t=100;t<100+iterations;++t) step(t);
    GetThreadTimes(GetCurrentThread(),&created,&exited,&kernelAfter,&userAfter);
    const double seconds=iterations/10.0;
    report<<"Default rates (";
    for(const auto& o:app.overlays) report<<(o.kind?", ":"")<<o.kind<<": "<<o.place.rate<<" Hz";
    report<<"), telemetry 10 Hz: "<<(ticks(kernelBefore,kernelAfter)+ticks(userBefore,userAfter))/1000/seconds<<" ms CPU per second"<<std::endl;
    // The same with the map transparent: per-pixel alpha, presented with UpdateLayeredWindow.
    First(TrackMapKind).map.background=false; Fit(First(TrackMapKind)); UpdateOverlays(); refreshTicks.fill(0); for(auto& o:app.overlays) o.due=0;
    for(int t=0;t<100;++t) step(t);
    refreshTicks.fill(0); GetThreadTimes(GetCurrentThread(),&created,&exited,&kernelBefore,&userBefore);
    for(int t=100;t<100+iterations;++t) step(t);
    GetThreadTimes(GetCurrentThread(),&created,&exited,&kernelAfter,&userAfter);
    report<<"Track map without background: "<<(ticks(kernelBefore,kernelAfter)+ticks(userBefore,userAfter))/1000/seconds<<" ms CPU per second, its update "<<static_cast<double>(refreshTicks[TrackMapKind])*1e6/frequency.QuadPart/iterations<<" us per refresh, presentation included"<<std::endl;
    {
        // The same at 140 %, a common size on a 4K screen: the update with its scene and drawing apart.
        auto& m=First(TrackMapKind); m.place.scale=140; Fit(m); UpdateOverlays(); for(auto& o:app.overlays) o.due=0;
        for(int t=0;t<100;++t) step(t);
        profiler.on=true; profiler.entries.clear();
        for(int t=100;t<100+iterations;++t) step(t);
        profiler.on=false;
        auto perCall=[&](const char* part){ const auto& e=profiler.At(ProfileName(m,part)); return e.calls?e.ticks*1e6/frequency.QuadPart/e.calls:0.; };
        report<<"Track map without background at 140 % ("<<m.width<<"x"<<m.height<<"): update "<<perCall("update (scene, changes, drawing, present)")<<" us per refresh: scene "<<perCall("  scene")
            <<" us, drawing "<<perCall("  drawing")<<" us, present "<<perCall("present (UpdateLayeredWindow)")<<" us"<<std::endl;
        m.place.scale=100; Fit(m);
    }
    First(TrackMapKind).map.background=true; Fit(First(TrackMapKind));
    // The same with the track map switched off, as it ships: nothing of it may remain.
    First(TrackMapKind).place.enabled=false; UpdateOverlays(); for(auto& o:app.overlays) o.due=0;
    for(int t=0;t<100;++t) step(t);
    GetThreadTimes(GetCurrentThread(),&created,&exited,&kernelBefore,&userBefore);
    for(int t=100;t<100+iterations;++t) step(t);
    GetThreadTimes(GetCurrentThread(),&created,&exited,&kernelAfter,&userAfter);
    report<<"Track map off, other rates as above: "<<(ticks(kernelBefore,kernelAfter)+ticks(userBefore,userAfter))/1000/seconds<<" ms CPU per second, SVG task "<<(trackMap.task.Running()?"running":"idle")<<std::endl;
    return 0;
}
// The pump reads the benchmark's stand-in for iRacing instead of iRacing.
void ConnectBenchmarkTelemetry(const wchar_t* mapping,const wchar_t* event) { app.pump.Rename(mapping,event); app.pump.Start(app.main,TelemetryMessage); }
#include "LiveBenchmark.inc"
