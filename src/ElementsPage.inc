// Pages that list what an overlay shows: Fuel Calculator and Weather choose a layout,
// switch and order modules (the fuel consumption module expands to its values) and set
// header and footer. Pit Assist shares the bands and explains when and how it shows; the Side by Side and the
// Radar have no bands, only their layout, when they show and what is on them.
class ElementsPage : public PageWindow {
public:
    explicit ElementsPage(Overlay& o) : PageWindow(ui.heading,ui.text), o_(o) {}
private:
    enum class Key { None, Window, Layout, Rounded, Module, Band, Info, SetupChanges, PitStrip, Countdown, SideCar, SideApart, RadarBackground, RadarRange, RadarShows, RadarDistances, TrafficBackground, TrafficCars, TrafficGapKey, TrafficFaster,
        AdjustPlace, AdjustTime, AdjustWas, AdjustTimer, AdjustGroup, AdjustSample, CoverPicture, CoverFit, CoverWidth, CoverHeight, CoverPictureSize,
        LapCount, LapGap, LapStint, LapBest, LapSectors, LapReferenceKey, LapShowReference, LapColumnHeadings,
        LampEnabled, WheelspinSensitivity, WheelspinThreshold, LampMode, LampDim, LampHold, LampLayout, LampColor, LampBackground };
    static constexpr int ListId=100, FuelRowEditId=200, WindPartEditId=210, HumidityEditId=212, HistoryPartEditId=213, CautionEditId=220, TargetRefuelEditId=221, ClassLeaderEditId=222, SlotEditId=230, HeaderRow=1000, FooterRow=1001, NameRow=1002;

    void OnCreate() override {
        list_.Create(Instance(),Handle(),ListId,HeadingFont(),TextFont());
        editors_.Attach(list_,Instance(),TextFont());
        Refresh();
    }
    void OnSize(int width,int height) override { Place(list_.Handle(),0,0,width,height); }

    bool Fuel() const { return o_.kind==FuelKind; }
    const ModuleInfo* Modules() const { return Fuel()?FuelModules:WeatherModules; }
    std::vector<int>& Order() { return Fuel()?o_.fuel.order:o_.weather.order; }
    // Display options stay in place; wind rose and wind text are switched in the wind module's expanded row.
    // Caution marks are switched in the expanded "Last 10 laps" row.
    std::vector<int> Options() const { return Fuel()?std::vector<int>{}:std::vector<int>{TrendArrows,WindRelative}; }
    bool Expandable(int id) const { return Fuel()?id==FiguresModule || id==HistoryModule || id==TargetRow || id==LeaderDistanceModule || id==OwnLapsModule:id==WindModule || id==TemperatureModule || id==TemperatureHistoryModule; }
    bool& Shown(int id) { return Fuel()?o_.fuel.display[id]:o_.weather.display[id]; }
    bool& Strip() { return Fuel()?o_.fuel.strip:o_.weather.strip; }
    std::wstring FiguresDetail() const {
        std::wstring text;
        for(int i=0;i<FuelMetricCount;++i) if(o_.fuel.figures[i]) text+=(text.empty()?L"":L", ")+std::wstring(FuelFigures[i].title);
        return text.empty()?L"No values, so the row is hidden":text;
    }
    void Refresh() {
        std::vector<RowList::Row> rows; keys_.clear(); ids_.clear();
        auto push=[&](RowList::Row row,Key key,int id=-1) { rows.push_back(std::move(row)); keys_.push_back(key); ids_.push_back(id); };
        auto header=[&](const wchar_t* title) { RowList::Row row; row.header=true; row.title=title; push(std::move(row),Key::None); };
        auto info=[&](const wchar_t* title,const wchar_t* detail,const wchar_t* pill=L"",RowList::Tone tone=RowList::Tone::Neutral) {
            RowList::Row row; row.title=title; row.detail=detail; row.pill=pill; row.pillTone=tone; push(std::move(row),Key::Info);
        };
        // Removing it comes last, whichever kind's rows come before.
        auto done=[&] { header(L"Overlay"); push(RemoveOverlayRow(),Key::Window,WindowRemove); list_.SetRows(std::move(rows)); };
        auto bands=[&] {
            header(L"Header and footer");
            for(int id:{HeaderRow,FooterRow}) {
                RowList::Row row=BandRow(o_,id==FooterRow); const bool open=expanded_==id;
                row.iconButtons={open?Glyph::Collapse:Glyph::Expand}; row.expandHeight=open?BandEditorHeight:0;
                push(std::move(row),Key::Band,id);
            }
        };
        // Where it shows first, its window right under it, then what it shows.
        push(OverlayNameRow(o_,expanded_==NameRow),Key::Window,WindowName);
        push(ShowsRow(o_),Key::Window,WindowShows);
        header(L"Window"); for(auto& [item,row]:WindowRows(o_)) push(std::move(row),Key::Window,item);
        if(o_.kind==IndicatorsKind) {
            const auto& i=o_.indicators;
            header(L"Driving indicators");
            RowList::Row abs; abs.title=L"ABS"; abs.toggle=i.abs;
            abs.detail=L"Lights up when iRacing reports ABS intervention";
            push(std::move(abs),Key::LampEnabled,0);
            RowList::Row slip; slip.title=L"SLIP"; slip.toggle=i.slip;
            slip.detail=L"Estimated loss of grip under power from motion and RPM";
            push(std::move(slip),Key::LampEnabled,1);
            if(i.slip) {
                RowList::Row sensitivity; sensitivity.title=L"Wheelspin sensitivity";
                constexpr const wchar_t* levels[]={L"Low",L"Normal",L"High"};
                static_assert(std::size(levels)==std::size(SpinPresets) && std::size(levels)==SpinCustom);
                for(int n=0;n<SpinCustom;++n)
                    sensitivity.choices.push_back(std::wstring(levels[n])+L" "+std::to_wstring(SpinPresets[n])+L"%");
                sensitivity.choices.push_back(L"Custom"); sensitivity.choice=i.sensitivity;
                push(std::move(sensitivity),Key::WheelspinSensitivity);
                if(i.sensitivity==SpinCustom) {
                    RowList::Row threshold; threshold.title=L"Wheelspin threshold";
                    threshold.slider=i.customSpin; threshold.sliderMin=MinSpinPct; threshold.sliderMax=MaxSpinPct;
                    threshold.sliderStep=1; threshold.sliderUnit=L" %";
                    push(std::move(threshold),Key::WheelspinThreshold);
                }
            }
            if(!i.abs && !i.slip) info(L"Both indicators are off",L"Turn on ABS or SLIP to see the overlay.");
            RowList::Row mode; mode.title=L"Visibility"; mode.choices={L"Only when active",L"Always visible"}; mode.choice=i.always;
            mode.detail=L"While driving with telemetry available";
            push(std::move(mode),Key::LampMode);
            if(i.always) {
                RowList::Row dim; dim.title=L"Inactive opacity"; dim.detail=L"Relative to the active lamp";
                dim.slider=i.inactive; dim.sliderMin=0; dim.sliderMax=100; dim.sliderStep=5; dim.sliderUnit=L" %";
                push(std::move(dim),Key::LampDim);
            }
            RowList::Row hold; hold.title=L"Hold time"; hold.detail=L"Keep short pulses visible after they end";
            hold.slider=i.holdMs; hold.sliderMin=0; hold.sliderMax=500; hold.sliderStep=25; hold.sliderUnit=L" ms";
            push(std::move(hold),Key::LampHold);
            header(L"Appearance");
            if(i.Both()) {
                RowList::Row layout; layout.title=L"Layout"; layout.choices={L"Horizontal",L"Vertical"}; layout.choice=i.vertical;
                push(std::move(layout),Key::LampLayout);
            }
            for(int lamp=0;lamp<2;++lamp) {
                if(!(lamp?i.slip:i.abs)) continue;
                RowList::Row color; color.title=lamp?L"SLIP color":L"ABS color";
                color.button=IndicatorColors[lamp?i.slipColor:i.absColor].name;
                push(std::move(color),Key::LampColor,lamp);
            }
            RowList::Row bg; bg.title=L"Background"; bg.detail=L"Dark panel behind the indicators"; bg.toggle=i.background;
            push(std::move(bg),Key::LampBackground);
            done(); return;
        }
        if(o_.kind==AdjustmentsKind) {
            const auto& a=o_.adjust;
            header(L"Where it shows");
            RowList::Row place; place.title=a.replace<0?L"Its own window":L"In place of the "+std::wstring(Titles[a.replace]); place.button=L"Choose...";
            place.detail=a.replace<0?L"Placed and sized like the other overlays; hidden until you change a dial."
                :L"Every shown "+std::wstring(Titles[a.replace])+L" shows it instead for a moment, at its size, on the dial's color.";
            push(std::move(place),Key::AdjustPlace);
            RowList::Row time; time.title=L"Display duration"; time.choices={L"1 s",L"2 s",L"3 s",L"4 s",L"5 s"}; time.choice=std::clamp(a.tenths/10-1,0,4);
            time.detail=L"After your last change; another change starts it again.";
            push(std::move(time),Key::AdjustTime);
            RowList::Row sample; sample.title=L"Preview"; sample.button=L"Show";
            sample.detail=L"Shows a sample change, ABS 4, for the time set above.";
            push(std::move(sample),Key::AdjustSample);
            header(L"On the overlay");
            RowList::Row was; was.title=L"Previous value"; was.toggle=a.was?1:0;
            was.detail=L"“was 3” under the new value: the value before you started changing it.";
            push(std::move(was),Key::AdjustWas);
            RowList::Row timer; timer.title=L"Countdown bar"; timer.toggle=a.timer?1:0;
            timer.detail=L"A bar along the bottom that shrinks until the overlay hides.";
            push(std::move(timer),Key::AdjustTimer);
            info(L"Steps",L"Under the value, once the lowest and highest steps of the dial have been seen in this car");
            header(L"Dials");
            const wchar_t* members[]={L"Brake bias, ABS, peak brake bias",L"TC 1 to 4",L"Anti-roll bars, weight jackers, differential",
                L"Throttle map, fuel mixture, engine braking, power, boost",L"MGU-K deploy mode and fixed, regen gain"};
            for(int g=0;g<static_cast<int>(a.groups.size());++g) {
                RowList::Row group; group.title=DialGroupNames[g]; group.toggle=a.groups[g]?1:0;
                group.detail=std::wstring(members[g])+L"; in "+(g==0?L"red":g==1?L"yellow":g==2?L"violet":g==3?L"teal":L"blue")+L". Each car has only some.";
                push(std::move(group),Key::AdjustGroup,g);
            }
            done(); return;
        }
        if(o_.kind==TrafficKind) {
            const auto& t=o_.traffic;
            header(L"Style");
            RowList::Row background; background.title=L"Background and frame"; background.toggle=t.background?1:0;
            background.detail=L"Off: transparent, only the boxes over the game.";
            push(std::move(background),Key::TrafficBackground);
            RowList::Row count; count.title=L"Cars"; count.choices={L"1",L"2",L"3"}; count.choice=t.cars-1;
            count.detail=L"The closest ones, one box each.";
            push(std::move(count),Key::TrafficCars);
            auto rounded=RoundedRow(o_); rounded.muted=!t.background; rounded.toggleEnabled=t.background; push(std::move(rounded),Key::Rounded);
            header(L"When it shows");
            RowList::Row gap; gap.title=L"Gap behind"; gap.choices={L"1 s",L"2 s",L"3 s",L"5 s"};
            gap.choice=static_cast<int>(std::find(std::begin(TrafficGaps),std::end(TrafficGaps),t.gap)-std::begin(TrafficGaps));
            gap.detail=L"Shows while a car is this close behind you";
            push(std::move(gap),Key::TrafficGapKey);
            RowList::Row faster; faster.title=L"Faster classes only"; faster.toggle=t.fasterOnly?1:0;
            faster.detail=L"Their estimated lap at least 2 % quicker than your class's. Off: every car behind you.";
            push(std::move(faster),Key::TrafficFaster);
            header(L"Colors");
            info(L"Box",L"The car's class colour; it pulses within 1.5 s",L"Class");
            info(L"Bar",L"Fills as the car closes in, from green to red",L"Green to red");
            done(); return;
        }
        if(o_.kind==RadarKind) {
            const auto& r=o_.radar;
            header(L"Style");
            RowList::Row background; background.title=L"Background and frame"; background.toggle=r.background?1:0;
            background.detail=L"Off: transparent, only the cars, guides and distances over the game.";
            push(std::move(background),Key::RadarBackground);
            RowList::Row range; range.title=L"Range"; range.choices={L"10 m",L"20 m",L"30 m",L"40 m"}; range.choice=r.range/10-1;
            range.detail=L"Ahead and behind; guides every "+Format(r.range/4.0,r.range%4?1:0)+L" m";
            push(std::move(range),Key::RadarRange);
            auto rounded=RoundedRow(o_); rounded.muted=!r.background; rounded.toggleEnabled=r.background; push(std::move(rounded),Key::Rounded);
            header(L"When it shows");
            RowList::Row shows; shows.title=L"While you drive"; shows.choices={L"Cars near",L"Always"}; shows.choice=r.always?1:0;
            shows.detail=r.always?L"Also without cars in range":L"Until 2 s after the last car left the range";
            push(std::move(shows),Key::RadarShows);
            header(L"On the radar");
            RowList::Row distances; distances.title=L"Distances"; distances.toggle=r.distances?1:0;
            distances.detail=L"Bumper to bumper, to the nearest car ahead and behind, also on the lanes beside yours.";
            push(std::move(distances),Key::RadarDistances);
            info(L"Lanes",L"Estimated: iRacing reports cars along the lap only. Beside you the spotter tells the side; a car keeps it 3 s.");
            header(L"Colors");
            info(L"Cars",L"In their class color; yours outlined",L"Class");
            info(L"Spotter",L"Where it reports cars beside you",L"Red",RowList::Tone::Warning);
            done(); return;
        }
        if(o_.kind==LapTimesKind) {
            const auto& l=o_.lapTimes;
            header(L"Laps");
            RowList::Row count; count.title=L"Laps shown"; count.detail=L"Your last laps, newest at the top";
            count.slider=l.laps; count.sliderMin=3; count.sliderMax=LapTimes::Size; push(std::move(count),Key::LapCount);
            RowList::Row gap; gap.title=L"Gap"; gap.toggle=l.gap?1:0;
            gap.detail=L"Green means faster, red means slower. PIT, CAUTION and RESET stay visible with gaps off."; push(std::move(gap),Key::LapGap);
            RowList::Row sectors; sectors.title=L"Sectors"; sectors.choices={L"Off",L"Times",L"Gaps",L"Both"}; sectors.choice=l.sectors;
            static constexpr const wchar_t* SectorDetails[]={L"A column per sector of the track beside each lap",L"Each sector's time; your best of each in purple",
                L"Each sector against the comparison below: green faster, red slower",L"Time and gap, one above the other; the rows grow taller"};
            sectors.detail=SectorDetails[l.sectors]; push(std::move(sectors),Key::LapSectors);
            RowList::Row reference; reference.title=L"Lap reference"; reference.button=LapReferenceNames[l.reference];
            static constexpr const wchar_t* ReferenceDetails[]={L"Your best lap and sectors of this session, as they stood before each lap",
                L"Your class's best lap and sectors of this session, as they stood before each lap",
                L"iRacing's delta to your best lap on this car and track, from any session",
                L"iRacing's delta to your optimal lap, your best sectors from any session combined",
                L"iRacing's delta to your best lap of this session",L"iRacing's delta to your optimal lap of this session",
                L"iRacing's delta to your previous lap"};
            reference.detail=ReferenceDetails[l.reference]; reference.muted=!HasLapGaps(l);
            push(std::move(reference),Key::LapReferenceKey);
            RowList::Row title; title.title=L"Show reference in header"; title.toggle=l.showReference?1:0;
            title.detail=L"Show the reference in the header when lap or sector gaps are visible and space allows.";
            title.muted=!HasLapGaps(l) || !ShowOverlayHeader(o_); push(std::move(title),Key::LapShowReference);
            RowList::Row headings; headings.title=L"Column headings"; headings.toggle=l.columnHeaders?1:0;
            headings.detail=L"Label the visible columns above the first lap."; push(std::move(headings),Key::LapColumnHeadings);
            header(L"Under the laps");
            RowList::Row stint; stint.title=L"Stint average"; stint.toggle=l.stint?1:0;
            stint.detail=L"Of the counted laps since you last left the pits"; push(std::move(stint),Key::LapStint);
            RowList::Row best; best.title=L"Best lap"; best.toggle=l.best?1:0;
            best.detail=L"Your fastest counted lap of the session, in purple"; push(std::move(best),Key::LapBest);
            header(L"Which laps count");
            info(L"Whole laps at racing speed",L"Pit laps, laps under a full-course caution and laps with a reset, a tow or a replay are listed in grey and left out.");
            bands(); done(); return;
        }
        if(o_.kind==StreamCoverKind) {
            const auto& c=o_.cover;
            header(L"Picture");
            RowList::Row picture; picture.title=L"Picture"; picture.button=L"Choose...";
            picture.detail=c.image.empty()?L"None: our lettering on a dark panel":std::filesystem::path(c.image).filename().wstring();
            if(!c.image.empty()) { picture.iconButtons={Glyph::Remove}; if(GetFileAttributesW(c.image.c_str())==INVALID_FILE_ATTRIBUTES) { picture.pill=L"Not found"; picture.pillTone=RowList::Tone::Warning; } }
            push(std::move(picture),Key::CoverPicture);
            RowList::Row fit; fit.title=L"Image fit"; fit.choices={L"Fill",L"Whole"}; fit.choice=c.fit?1:0; fit.muted=c.image.empty();
            fit.detail=c.fit?L"The whole picture, on the panel where it is narrower":L"Fills the cover, cut at the edges where the shapes differ";
            push(std::move(fit),Key::CoverFit);
            header(L"Size");
            auto size=[&](const wchar_t* title,int value,int from,int to,Key key) {
                RowList::Row row; row.title=title; row.slider=value; row.sliderMin=from; row.sliderMax=to; row.sliderStep=10; row.sliderUnit=L" px"; push(std::move(row),key);
            };
            size(L"Width",c.width,CoverMinWidth,CoverMaxWidth,Key::CoverWidth);
            size(L"Height",c.height,CoverMinHeight,CoverMaxHeight,Key::CoverHeight);
            if(!c.image.empty()) { RowList::Row own; own.title=L"Aspect ratio"; own.detail=L"Height to the picture's proportions at this width"; own.button=L"Match"; push(std::move(own),Key::CoverPictureSize); }
            header(L"When it shows");
            info(L"On the garage screen",L"While the setup screen is open, and while overlays are moved or previewed.");
            info(L"In OBS",L"Add its Spout2 source over your game capture, then place and size it there to cover the setup.");
            done(); return;
        }
        if(o_.kind==SideWarningKind) {
            header(L"Style");
            RowList::Row apart; apart.title=L"Distance between the bars"; apart.slider=o_.sideApart; apart.sliderMin=20; apart.sliderMax=100; apart.sliderStep=10; apart.sliderUnit=L" %";
            apart.detail=o_.sideApart==100?L"Of the screen width: at its edges":L"Of the screen width, centred on it";
            push(std::move(apart),Key::SideApart);
            push(RoundedRow(o_),Key::Rounded);
            info(L"Placement",L"Drag either bar up or down, or onto another monitor; they stay centred on the one under the mouse. Size and opacity under Window.");
            header(L"When it shows");
            info(L"A car beside you",L"While you drive and iRacing's spotter reports a car on that side. Both bars show while overlays are moved.");
            header(L"On the bars");
            RowList::Row car; car.title=L"Show car position"; car.toggle=o_.sideCar?1:0;
            car.detail=L"A block at its place along your car, higher when it is ahead; the bar spans 7 m either way.";
            push(std::move(car),Key::SideCar);
            header(L"Colors");
            info(L"One car beside you",L"The whole bar",L"Red",RowList::Tone::Warning);
            info(L"Two cars on one side",L"Two stripes",L"Red",RowList::Tone::Warning);
            info(L"Where the car is",L"The block on the bar",L"Amber");
            done(); return;
        }
        if(o_.kind==PitLimiterKind) {
            header(L"Style");
            push(RoundedRow(o_),Key::Rounded);
            bands();
            header(L"When it shows");
            info(L"On pit approach and in the pit lane",L"Only while you drive your own car, not while spotting or in replays.");
            info(L"After pit exit",L"With the limiter still on it flashes TURN OFF PIT LIMITER until you switch it off; with the limiter off it hides at pit exit.");
            header(L"In the pit lane");
            RowList::Row strip; strip.title=L"Pit lane progress"; strip.toggle=o_.pitStrip?1:0;
            strip.detail=L"Entry, your box and exit with your car on the way: where to brake for the speed limit and for your box, and when the limiter can go off.";
            push(std::move(strip),Key::PitStrip);
            RowList::Row countdown; countdown.title=L"Countdown in"; countdown.choices={L"Metres",L"Seconds"}; countdown.choice=o_.pitSeconds?1:0;
            countdown.detail=o_.pitSeconds?L"To the brake points, your box and the exit at your current speed, in tenths of a second":L"To the brake points, your box and the exit along the lap";
            countdown.muted=!o_.pitStrip; push(std::move(countdown),Key::Countdown);
            RowList::Row setup; setup.title=L"Setup changes"; setup.toggle=o_.setupChanges?1:0;
            setup.detail=L"Lists brake bias, ABS, TC and other in-car adjustments that no longer match the loaded setup, as long as you're in the pit lane.";
            push(std::move(setup),Key::SetupChanges);
            header(L"Colors");
            info(L"Limiter on",L"PIT LIMITER ACTIVE",L"Green",RowList::Tone::Active);
            info(L"Limiter off",L"PIT LIMITER NOT ACTIVE",L"Red",RowList::Tone::Warning);
            info(L"Limiter on after pit exit",L"TURN OFF PIT LIMITER",L"Flashing red",RowList::Tone::Warning);
            info(L"Status unknown",L"iRacing doesn't report the limiter",L"Gray");
            done(); return;
        }
        header(L"Style");
        RowList::Row layout; layout.title=L"Arrangement"; layout.choices={L"Panel",L"Strip"}; layout.choice=Strip()?1:0;
        layout.detail=!Strip()?L"The modules below, one under the other"
            :(Fuel()?L"Tank, range, average, refuel, latest stop and targets in one line":L"Track condition, rain, temperatures and wind in one line");
        push(std::move(layout),Key::Layout);
        push(RoundedRow(o_),Key::Rounded);
        auto module=[&](int id,bool movable) {
            RowList::Row row; row.title=Modules()[id].title; row.detail=Fuel() && id==FiguresModule?FiguresDetail():Modules()[id].detail;
            if(Fuel() && id==HistoryModule && o_.fuel.display[CautionMarks]) row.detail+=L"; caution laps marked";
            if(Fuel() && id==TargetRow && o_.fuel.display[TargetRefuel]) row.detail=L"Most fuel per lap to reach the latest stop, and the fuel to add there; to the finish without a stop";
            if(Fuel() && (id==LeaderDistanceModule || id==OwnLapsModule) && o_.fuel.display[ClassLeaderOption]) row.detail+=L"; leader: P1 of your class";
            if(!Fuel() && id==TemperatureModule) row.detail=o_.weather.display[TemperatureHumidity]?L"Track, air and humidity":L"Track and air";
            if(!Fuel() && id==TemperatureHistoryModule) {
                const auto& d=o_.weather.display;
                row.detail=std::wstring(L"Track")+(d[HistoryAir] && d[HistoryHumidity]?L", air and humidity":(d[HistoryAir]?L" and air":(d[HistoryHumidity]?L" and humidity":L"")))+L" over the last 20 minutes";
            }
            if(!Fuel() && id==WindModule) row.detail=o_.weather.display[WindRose] && o_.weather.display[WindText]?L"Wind rose and text":(o_.weather.display[WindRose]?L"Wind rose":(o_.weather.display[WindText]?L"Wind text":L"Nothing chosen"));
            row.toggle=Shown(id)?1:0; row.muted=!Shown(id) || (Strip() && !InStrip(o_.kind,id));
            if(Strip() && !InStrip(o_.kind,id)) row.pill=L"Panel only";
            // Same column for every row's button: the expand arrow or an empty slot.
            const bool open=expanded_==id;
            row.iconButtons={Expandable(id)?(open?Glyph::Collapse:Glyph::Expand):wchar_t{0}}; row.expandHeight=Expandable(id) && open?(id==FiguresModule?120:48):0;
            if(movable) row.dragGroup=1; // Reordered by dragging its grip.
            push(std::move(row),Key::Module,id);
        };
        // Refuel and pit window share a row while they stand next to each other here.
        header(L"Modules  \u00B7  top to bottom");
        for(int id:Order()) module(id,true);
        if(!Options().empty()) header(L"Display");
        for(int id:Options()) module(id,false);
        bands();
        if(Fuel()) {
            header(L"Learning");
            info(L"Which laps count",L"Whole laps at racing speed: caution laps, pit and out laps, refuels and the first partial lap never count. The consumption chosen in Settings, the 10-lap average unless changed, drives range, pit window, refuel and targets.");
        }
        done();
    }
    // A picture file for the Stream Cover; the cover takes its proportions at its width.
    void ChooseCoverPicture() {
        wchar_t file[MAX_PATH]{};
        OPENFILENAMEW dialog{sizeof(dialog)}; dialog.hwndOwner=app.main; dialog.lpstrFile=file; dialog.nMaxFile=MAX_PATH;
        dialog.lpstrFilter=L"Pictures (*.png;*.jpg;*.jpeg;*.bmp;*.gif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0All files\0*.*\0";
        dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST;
        if(!GetOpenFileNameW(&dialog)) return;
        o_.cover.image=file;
        if(!MatchPictureShape()) MessageBoxW(app.main,L"This file could not be read as a picture.",L"RaceMate",MB_OK|MB_ICONWARNING);
        Fit(o_); Changed();
    }
    // The height for the picture's proportions at the cover's width; false when it cannot be read.
    bool MatchPictureShape() {
        std::unique_ptr<Gdiplus::Bitmap> image(Gdiplus::Bitmap::FromFile(o_.cover.image.c_str()));
        if(!image || image->GetLastStatus()!=Gdiplus::Ok || !image->GetWidth() || !image->GetHeight()) return false;
        const int height=static_cast<int>(std::lround(o_.cover.width*static_cast<double>(image->GetHeight())/image->GetWidth()/10.0))*10;
        o_.cover.height=std::clamp(height,CoverMinHeight,CoverMaxHeight);
        return true;
    }
    int ExpandedRow() const {
        for(size_t i=0;i<keys_.size();++i) {
            if((keys_[i]==Key::Module || keys_[i]==Key::Band) && ids_[i]==expanded_) return static_cast<int>(i);
            if(keys_[i]==Key::Window && ids_[i]==WindowName && expanded_==NameRow) return static_cast<int>(i);
        }
        return -1;
    }
    void BuildEditors() {
        editors_.Clear();
        const int row=ExpandedRow(); if(row<0) return;
        syncing_=true; editors_.Begin(row);
        if(expanded_==NameRow) WindowNameEditor(editors_,o_);
        else if(expanded_==HeaderRow || expanded_==FooterRow) BandEditors(editors_,o_,expanded_==FooterRow,SlotEditId);
        else if(Fuel() && expanded_==HistoryModule) editors_.Check(CautionEditId,FuelModules[CautionMarks].title,o_.fuel.display[CautionMarks],0,10,360);
        else if(Fuel() && expanded_==TargetRow) editors_.Check(TargetRefuelEditId,FuelModules[TargetRefuel].title,o_.fuel.display[TargetRefuel],0,10,360);
        else if(Fuel() && (expanded_==LeaderDistanceModule || expanded_==OwnLapsModule)) editors_.Check(ClassLeaderEditId,FuelModules[ClassLeaderOption].title,o_.fuel.display[ClassLeaderOption],0,10,360);
        else if(Fuel()) for(int i=0;i<FuelMetricCount;++i) editors_.Check(FuelRowEditId+i,FuelFigures[i].title,o_.fuel.figures[i],(i%2)*260,4+(i/2)*28,250);
        else if(expanded_==TemperatureModule) editors_.Check(HumidityEditId,L"Show humidity",o_.weather.display[TemperatureHumidity],0,10,360);
        else if(expanded_==TemperatureHistoryModule) for(int i=0;i<2;++i) editors_.Check(HistoryPartEditId+i,i?L"Humidity line":L"Air temperature line",o_.weather.display[HistoryAir+i],i*200,10,190);
        else for(int i=0;i<2;++i) editors_.Check(WindPartEditId+i,WeatherModules[WindRose+i].title,o_.weather.display[WindRose+i],i*200,10,190);
        syncing_=false; editors_.Position();
    }
    void Expand(int id) {
        expanded_=expanded_==id?-1:id;
        Refresh(); BuildEditors();
        if(const int row=ExpandedRow(); row>=0) list_.ScrollIntoView(row);
    }
    void Changed() { SettingChanged(); Refresh(); }
    bool OnCommand(int id,int code,HWND) override {
        if(id==PageRefreshId) { Refresh(); return true; }
        if(id==WindowNameEditId) { if(!syncing_ && WindowNameCommand(o_,editors_,code)) Refresh(); return true; }
        if(id>=SlotEditId && id<SlotEditId+SlotCount) {
            if(!syncing_ && code==CBN_SELCHANGE) { ApplyBandEditor(editors_,o_,expanded_==FooterRow,id,SlotEditId); Changed(); }
            return true;
        }
        if(id==CautionEditId || id==TargetRefuelEditId || id==ClassLeaderEditId) {
            if(!syncing_ && code==BN_CLICKED) { o_.fuel.display[id==CautionEditId?CautionMarks:(id==ClassLeaderEditId?ClassLeaderOption:TargetRefuel)]=editors_.Checked(id); Changed(); }
            return true;
        }
        if(id==HumidityEditId || id==HistoryPartEditId || id==HistoryPartEditId+1) {
            if(!syncing_ && code==BN_CLICKED) { o_.weather.display[id==HumidityEditId?TemperatureHumidity:HistoryAir+id-HistoryPartEditId]=editors_.Checked(id); Changed(); }
            return true;
        }
        if(id==WindPartEditId || id==WindPartEditId+1) {
            if(!syncing_ && code==BN_CLICKED) { o_.weather.display[WindRose+id-WindPartEditId]=editors_.Checked(id); Changed(); }
            return true;
        }
        if(id>=FuelRowEditId && id<FuelRowEditId+FuelMetricCount) {
            if(syncing_ || code!=BN_CLICKED) return true;
            o_.fuel.figures[id-FuelRowEditId]=editors_.Checked(id); Changed(); return true;
        }
        if(id!=ListId) return false;
        if(code==RowList::kLayoutChanged) { editors_.Position(); return true; }
        const int row=list_.NotifiedRow();
        if(row<0 || static_cast<size_t>(row)>=keys_.size()) return true;
        const bool on=list_.Rows()[row].toggle==1, pressed=code==RowList::kButton || code==RowList::kActivated;
        const int icon=code==RowList::kIconButton?list_.NotifiedIconButton():-1;
        const wchar_t glyph=icon>=0 && icon<static_cast<int>(list_.Rows()[row].iconButtons.size())?list_.Rows()[row].iconButtons[icon]:0;
        const int element=ids_[row], picked=code==RowList::kChoice?list_.NotifiedChoice():(code==RowList::kSlider?list_.Rows()[row].slider:-1);
        switch(keys_[row]) {
        case Key::Window:
            if(element==WindowName) { if(glyph==Glyph::Expand || glyph==Glyph::Collapse || code==RowList::kActivated) Expand(NameRow); }
            else { WindowCommand(o_,element,code,on,picked,[this](const std::vector<std::wstring>& items,int checked){ return ChooseFromMenu(items,checked); }); Refresh(); }
            break;
        case Key::Module:
            if(code==RowList::kMoved) { if(MoveToPlace(Order(),element,ids_[list_.DropRow()])) { Refresh(); BuildEditors(); } }
            else if(code==RowList::kToggled) { Shown(element)=on; Changed(); }
            else if(Expandable(element) && (glyph==Glyph::Expand || glyph==Glyph::Collapse || code==RowList::kActivated)) Expand(element);
            break;
        case Key::Band:
            if(code==RowList::kToggled) { SetBand(o_,element==FooterRow,on); Changed(); }
            else if(glyph==Glyph::Expand || glyph==Glyph::Collapse || code==RowList::kActivated) Expand(element);
            break;
        case Key::Rounded: if(code==RowList::kToggled) { SetRounded(o_,on); Changed(); } break;
        case Key::SetupChanges: if(code==RowList::kToggled) { o_.setupChanges=on; Fit(o_); Changed(); } break;
        case Key::PitStrip: if(code==RowList::kToggled) { o_.pitStrip=on; Fit(o_); Changed(); } break;
        case Key::SideCar: if(code==RowList::kToggled) { o_.sideCar=on; Changed(); } break;
        case Key::AdjustWas: if(code==RowList::kToggled) { o_.adjust.was=on; Changed(); } break;
        case Key::AdjustTimer: if(code==RowList::kToggled) { o_.adjust.timer=on; Changed(); } break;
        case Key::AdjustGroup: if(code==RowList::kToggled) { o_.adjust.groups[element]=on; Changed(); } break;
        case Key::AdjustSample: if(pressed) { app.now=GetTickCount64(); app.adjustSample=app.now; Changed(); } break;
        case Key::AdjustTime:
            if(code==RowList::kChoice) { o_.adjust.tenths=10*(picked+1); Changed(); }
            break;
        case Key::AdjustPlace:
            if(pressed) {
                std::vector<std::wstring> items{L"Its own window"}; for(int kind:AdjustmentTargets) items.push_back(L"In place of the "+std::wstring(Titles[kind]));
                const int current=o_.adjust.replace<0?0:static_cast<int>(std::find(std::begin(AdjustmentTargets),std::end(AdjustmentTargets),o_.adjust.replace)-std::begin(AdjustmentTargets))+1;
                const int choice=ChooseFromMenu(items,current);
                if(choice>=0) { o_.adjust.replace=choice?AdjustmentTargets[choice-1]:-1; Changed(); }
            }
            break;
        case Key::LapCount: if(code==RowList::kSlider) { o_.lapTimes.laps=list_.Rows()[row].slider; Fit(o_); Changed(); } break;
        case Key::LapGap: if(code==RowList::kToggled) { o_.lapTimes.gap=on; Fit(o_); Changed(); } break;
        case Key::LapShowReference: if(code==RowList::kToggled) { o_.lapTimes.showReference=on; Changed(); } break;
        case Key::LapColumnHeadings: if(code==RowList::kToggled) { o_.lapTimes.columnHeaders=on; Fit(o_); Changed(); } break;
        case Key::LapStint: if(code==RowList::kToggled) { o_.lapTimes.stint=on; Fit(o_); Changed(); } break;
        case Key::LapBest: if(code==RowList::kToggled) { o_.lapTimes.best=on; Fit(o_); Changed(); } break;
        case Key::LapSectors: if(code==RowList::kChoice) { o_.lapTimes.sectors=picked; Fit(o_); Changed(); } break;
        case Key::LapReferenceKey:
            if(pressed) {
                const int choice=ChooseFromMenu(std::vector<std::wstring>(std::begin(LapReferenceNames),std::end(LapReferenceNames)),o_.lapTimes.reference);
                if(choice>=0) { o_.lapTimes.reference=choice; Changed(); }
            }
            break;
        case Key::LampEnabled:
            if(code==RowList::kToggled) { (element?o_.indicators.slip:o_.indicators.abs)=on; Fit(o_); Changed(); }
            break;
        case Key::WheelspinSensitivity:
            if(code==RowList::kChoice && picked>=SpinLow && picked<=SpinCustom) { o_.indicators.sensitivity=picked; Changed(); }
            break;
        case Key::WheelspinThreshold:
            if(code==RowList::kSlider) { o_.indicators.customSpin=std::clamp(picked,MinSpinPct,MaxSpinPct); Changed(); }
            break;
        case Key::LampMode: if(code==RowList::kChoice) { o_.indicators.always=picked==1; Changed(); } break;
        case Key::LampDim: if(code==RowList::kSlider) { o_.indicators.inactive=picked; Changed(); } break;
        case Key::LampHold: if(code==RowList::kSlider) { o_.indicators.holdMs=picked; Changed(); } break;
        case Key::LampLayout: if(code==RowList::kChoice) { o_.indicators.vertical=picked==1; Fit(o_); Changed(); } break;
        case Key::LampBackground: if(code==RowList::kToggled) { o_.indicators.background=on; Changed(); } break;
        case Key::LampColor:
            if(pressed) {
                std::vector<std::wstring> items; for(const auto& color:IndicatorColors) items.emplace_back(color.name);
                auto& index=element?o_.indicators.slipColor:o_.indicators.absColor;
                const int choice=ChooseFromMenu(items,index);
                if(choice>=0) { index=choice; Changed(); }
            }
            break;
        case Key::TrafficBackground: if(code==RowList::kToggled) { o_.traffic.background=on; Fit(o_); Changed(); } break;
        case Key::TrafficFaster: if(code==RowList::kToggled) { o_.traffic.fasterOnly=on; Changed(); } break;
        case Key::TrafficCars:
            if(code==RowList::kChoice) { o_.traffic.cars=picked+1; Fit(o_); Changed(); }
            break;
        case Key::TrafficGapKey:
            if(code==RowList::kChoice) { o_.traffic.gap=TrafficGaps[picked]; Changed(); }
            break;
        case Key::RadarBackground: if(code==RowList::kToggled) { o_.radar.background=on; Fit(o_); Changed(); } break;
        case Key::RadarDistances: if(code==RowList::kToggled) { o_.radar.distances=on; Changed(); } break;
        case Key::RadarRange:
            if(code==RowList::kChoice) { o_.radar.range=10*(picked+1); Changed(); }
            break;
        case Key::RadarShows:
            if(code==RowList::kChoice) { o_.radar.always=picked==1; Changed(); }
            break;
        case Key::SideApart: if(code==RowList::kSlider) { o_.sideApart=picked; Fit(o_); Changed(); } break;
        case Key::CoverPicture:
            if(code==RowList::kIconButton) { o_.cover.image.clear(); Fit(o_); Changed(); }
            else if(pressed) ChooseCoverPicture();
            break;
        case Key::CoverFit: if(code==RowList::kChoice) { o_.cover.fit=picked==1; Changed(); } break;
        case Key::CoverWidth: if(code==RowList::kSlider) { o_.cover.width=picked; Fit(o_); Changed(); } break;
        case Key::CoverHeight: if(code==RowList::kSlider) { o_.cover.height=picked; Fit(o_); Changed(); } break;
        case Key::CoverPictureSize: if(pressed) { MatchPictureShape(); Fit(o_); Changed(); } break;
        case Key::Countdown:
            if(code==RowList::kChoice) { o_.pitSeconds=picked==1; Changed(); }
            break;
        case Key::Layout:
            if(code==RowList::kChoice) { Strip()=picked==1; Changed(); }
            break;
        default: break;
        }
        return true;
    }

    Overlay& o_;
    RowList list_; RowEditors editors_;
    std::vector<Key> keys_; std::vector<int> ids_;
    int expanded_=-1; bool syncing_=false;
};
HWND CreateElementsPage(HWND parent,Overlay& overlay) { return PageWindow::Show(std::make_unique<ElementsPage>(overlay),app.instance,parent,560,360); }
