#include "Telemetry.h"
#include "SpoutOutput.h"
#include "RaceControl.h"
#include "SectorTiming.h"
#include "PassingTimes.h"
#include "TrafficWatch.h"
#include "TrackMapLoader.h"
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shlwapi.h>
#include <hidsdi.h>
#include <hidusage.h>
#include "ui/BackgroundTask.h"
#include "ui/DragGrip.h"
#include "ui/NavBar.h"
#include "ui/PageWindow.h"
#include "ui/RowEditors.h"
#include "ui/RowList.h"
#include "ui/ScrollHost.h"
#include "ui/SegmentedControl.h"
#include "ui/StatusPanel.h"
#include "update/UpdateChecker.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <ctime>
#include <list>
#include <map>
#include <memory>
#ifdef WIN32_LEAN_AND_MEAN
#undef WIN32_LEAN_AND_MEAN
#endif
#include "third_party/spout/SpoutDX.h"
#include <emmintrin.h>
#ifdef RACEMATE_DIAGNOSTICS
#include <psapi.h>
#endif

namespace {
using namespace rm;
bool spoutPremultiplied=true;
// The settings windows' page and text colors, light or dark: the current theme's.
const COLORREF& Background=UiTheme::Background; const COLORREF& Text=UiTheme::Text;
constexpr UINT TrayMessage=WM_APP+1;
enum OverlayKind { RelativeKind, StandingsKind, FuelKind, PitLimiterKind, WeatherKind, TrackMapKind, SideWarningKind, RadarKind, TrafficKind, AdjustmentsKind, StreamCoverKind, LapTimesKind, IndicatorsKind, RaceAlertsKind };
constexpr int OverlayCount=RaceAlertsKind+1;
constexpr bool IsTable(int kind) { return kind==RelativeKind || kind==StandingsKind; }
const wchar_t* Titles[]={L"Relative",L"Standings",L"Fuel Calculator",L"Pit Assist",L"Weather",L"Track Map",L"Side by Side",L"Radar",L"Traffic",L"Adjustments",L"Stream Cover",L"Lap Times",L"Driving Indicators",L"Race Alerts"};
// Keep the original section names for settings and exported layouts across UI renames.
const wchar_t* Sections[]={L"Relative",L"Standings",L"Fuel Calculator",L"Pitlimiter",L"Weather",L"Track Map",L"Side Warning",L"Radar",L"Traffic",L"Adjustments",L"Stream Cover",L"Lap Times",L"Driving Indicators",L"Race Alerts"};
// The Side by Side's place is its left bar's, at the screen's left edge; the right bar mirrors it.
constexpr POINT DefaultPositions[]={{40,120},{480,120},{40,470},{40,720},{40,820},{960,120},{8,380},{860,560},{840,420},{840,240},{480,240},{1300,420},{876,850},{800,100}};
// Refresh rates an overlay can choose, and each overlay's default; telemetry is read at least as often as the fastest.
constexpr int OverlayRates[]={1,2,5,10,15,20};
constexpr int DefaultRates[]={10,1,1,10,1,20,20,20,10,20,5,2,20,TrafficWatch::SampleHz};
static_assert(std::size(Titles)==OverlayCount && std::size(Sections)==OverlayCount && std::size(DefaultPositions)==OverlayCount && std::size(DefaultRates)==OverlayCount);
// Relative and Standings columns. The values are stored in ColumnOrder.
enum Column {
    PositionColumn, NumberColumn, DriverColumn, GapColumn, IntervalColumn, BestColumn, LastColumn,
    LicenseColumn, IRatingColumn, TiresColumn, PitLapColumn, PitTimeColumn, PitStopColumn,
    LapsColumn, GainedColumn, StatusColumn, BrandColumn, RatingChangeColumn, StintColumn, StopsColumn, FuelColumn, CombinedRatingColumn, SectorsColumn, TeamColumn, TopSpeedColumn
};
constexpr int ColumnCount=TopSpeedColumn+1;
// License..PitStop are the optional driver columns, also used by Race Control; Brand..Stint came later with their own keys.
constexpr int DriverColumnCount=PitStopColumn-LicenseColumn+1, ExtraColumnCount=TopSpeedColumn-BrandColumn+1;
// Widths include the 8 px gap to the next column; Status is the badge after the driver's name, not a column.
struct ColumnInfo { const wchar_t* title; int width, compactWidth; UINT align=DT_RIGHT; };
constexpr ColumnInfo Columns[]={
    {L"P",36,32},{L"#",50,50,DT_CENTER},{L"DRIVER",180,170,DT_LEFT},{L"GAP",70,60},{L"INT",64,56},{L"BEST",80,72},{L"LAST",80,72},
    {L"LICENSE",70,58,DT_CENTER},{L"iRATING",66,48},{L"TIRES",54,30,DT_CENTER},{L"PIT LAP",64,48},{L"PIT TIME",74,66},{L"PIT STOP",80,72},
    {L"LAPS",50,42},{L"GAIN",50,42},{L"STATUS",0,0,DT_LEFT},{L"CAR",124,116,DT_LEFT},{L"iR ±",54,46},{L"STINT",58,46,DT_CENTER},{L"STOPS",56,32,DT_CENTER},{L"FUEL",62,58,DT_CENTER},{L"RATING",70,58,DT_CENTER},{L"SECTORS",240,240},{L"TEAM",160,150,DT_LEFT},{L"TOP",62,50}};
static_assert(std::size(Columns)==ColumnCount);
const wchar_t* DriverColumnKeys[]={L"ShowLicense",L"ShowIRating",L"ShowTires",L"ShowLastPitLap",L"ShowPitTime",L"ShowPitStopTime"};
const wchar_t* ExtraColumnKeys[]={L"ShowCar",L"ShowIRatingChange",L"ShowStint",L"ShowStops",L"ShowFuelFinish",L"ShowCombinedRating",L"ShowSectors",L"ShowTeam",L"ShowTopSpeed"};
// Saved orders keep their place; columns a file does not list yet go before their default successor.
const std::vector<int> DefaultColumns[]={
    {PositionColumn,NumberColumn,DriverColumn,StatusColumn,TeamColumn,BrandColumn,LicenseColumn,IRatingColumn,CombinedRatingColumn,RatingChangeColumn,StintColumn,StopsColumn,BestColumn,LastColumn,TopSpeedColumn,GapColumn,
     SectorsColumn,TiresColumn,PitLapColumn,PitTimeColumn,PitStopColumn,FuelColumn},
    {PositionColumn,GainedColumn,NumberColumn,DriverColumn,StatusColumn,TeamColumn,BrandColumn,GapColumn,IntervalColumn,BestColumn,LastColumn,TopSpeedColumn,StintColumn,StopsColumn,LapsColumn,
     SectorsColumn,LicenseColumn,IRatingColumn,CombinedRatingColumn,RatingChangeColumn,TiresColumn,PitLapColumn,PitTimeColumn,PitStopColumn,FuelColumn}};
// Header and footer metrics. The values are stored in the Header*/Footer* keys.
enum Metric {
    NoMetric, TrackMetric, IncidentsMetric, TrackTempMetric, AirTempMetric, TemperaturesMetric, TimeRemainingMetric, TimeElapsedMetric,
    CurrentLapMetric, FinalLapMetric, LapsRemainingMetric, LocalTimeMetric, SimTimeMetric, SessionTypeMetric, WetnessMetric, WindMetric,
    SofMetric, OverlayNameMetric, PositionMetric, BrakeBiasMetric, StopsNeededMetric, DeclaredWetMetric,
    LeaderDistanceMetric, WhiteFlagTimeMetric, LapLeaderDistanceMetric, TrackLayoutMetric, PitExitMetric, FuelAtFinishMetric, HumidityMetric, LastSectorMetric, ExtraFuelMetric
};
constexpr int MetricCount=ExtraFuelMetric+1;
const wchar_t* MetricTitles[]={L"None",L"Track",L"Incidents",L"Track Temperature",L"Air Temperature",L"Temperatures",L"Session Time Remaining",L"Session Time Elapsed",L"Current Lap",L"Current / Expected Final Lap",L"Estimated Laps Remaining",L"Local Time",L"Sim Time",L"Session Type",L"Track Wetness",L"Wind",L"Class SOF",L"Overlay Name",L"Position in Class",L"Brake Bias (your car)",L"Stops Needed (your car)",L"Declared Wet",L"Leader projected race distance",L"Time left at leader's final lap",L"Leader lap / Leader projected distance",L"Track and layout",L"Pit exit (your car)",L"Fuel at finish (your car)",L"Humidity",L"Last sector vs class best",L"Extra litres during tire service"};
static_assert(std::size(MetricTitles)==MetricCount);
// The values of a header or footer: left aligned and right aligned, each from left to right, as many as wanted.
struct Slots {
    std::vector<int> left, right;
    bool operator==(const Slots&) const=default;
};
constexpr int MaxSideValues=32; // Per side, far beyond what fits; bounds the editor's control IDs.
constexpr int RowContrastMin=20, RowContrastMax=300;
const wchar_t* HeaderKeys[]={L"HeaderValuesLeft",L"HeaderValuesRight"};
const wchar_t* FooterKeys[]={L"FooterValuesLeft",L"FooterValuesRight"};
// Up to 0.5.2: one value on the left and three on the right, 0 for none. Read until the lists above are saved.
const wchar_t* OldHeaderKeys[]={L"HeaderLeft",L"HeaderCenter",L"HeaderRight",L"HeaderFourth"};
const wchar_t* OldFooterKeys[]={L"FooterLeft",L"FooterCenter",L"FooterRight",L"FooterFourth"};
const Slots DefaultHeader{{OverlayNameMetric},{SofMetric,IncidentsMetric,TimeRemainingMetric}}, DefaultFooter{{TemperaturesMetric},{WetnessMetric,BrakeBiasMetric}};
// Fuel Calculator modules, top to bottom; each switch is stored under its key.
enum FuelModule {
    TankModule, FiguresModule, HistoryModule, CautionMarks, RefuelCard, WindowCard, TimelineModule,
    OneShorterRow, TargetRow, OneLongerRow, TwoLongerRow, LeaderDistanceModule, WhiteFlagTimeModule, PitExitModule, TargetRefuel, ShorterCard,
    OwnLapsModule, ClassLeaderOption
};
constexpr int FuelModuleCount=ClassLeaderOption+1;
struct ModuleInfo { const wchar_t* key; const wchar_t* title; const wchar_t* detail; bool on; };
constexpr ModuleInfo FuelModules[]={
    {L"ShowTank",L"Tank",L"Fuel, range in laps and a bar of the fuel to the finish",true},
    {L"ShowFigures",L"Consumption",L"",true},
    {L"ShowHistory",L"Last 10 laps",L"Fuel of each lap against the 10-lap average",true},
    // Switched in the expanded "Last 10 laps" row. A new key, so it starts off for earlier installs too.
    {L"MarkCautionLaps",L"Mark caution laps",L"In yellow; they never count toward consumption",false},
    {L"ShowRefuel",L"Refuel to finish",L"With your reserve from Settings; orange when it fits in the tank, red beyond it",true},
    {L"ShowPitWindow",L"Pit window",L"Earliest and latest lap to stop",true},
    {L"ShowTimeline",L"Pit window timeline",L"One block per lap of a full tank: window green, current lap yellow",true},
    {L"ShowOneShorter",L"One lap shorter",L"Most fuel per lap for one lap less",true},
    {L"ShowTarget",L"Target",L"Most fuel per lap to the latest stop or the finish",true},
    {L"ShowOneLonger",L"One lap longer",L"Most fuel per lap for one lap more",true},
    {L"ShowTwoLonger",L"Two laps longer",L"Most fuel per lap for two laps more",false},
    {L"ShowLeaderDistance",L"Leader projected race distance",L"The leader's laps when time runs out; no stops still to come assumed",false},
    {L"ShowFinalLapTime",L"Time left at leader's final lap",L"Race clock as the overall leader starts the final lap",false},
    {L"ShowPitExit",L"Pit exit",L"Your class position and the car ahead if you box now",false},
    // Switched in the expanded Target row: on each target row, the fuel to add when you stop on that lap.
    {L"ShowTargetRefuel",L"Fuel to add at the stop",L"For each target: stopping a lap later leaves a lap less to fuel for",true},
    // The forecast counts no stops still to come: before the leader's, the race may run a lap shorter.
    {L"ShowOneLapShorter",L"One lap shorter",L"Fuel to add if the race runs a lap shorter",true},
    {L"ShowOwnLaps",L"Your laps at finish",L"The lap you finish on; in orange, laps fewer than the leader",false},
    // Switched in the expanded leader-laps and own-laps rows, for both: P1 of your class instead of overall.
    {L"LeaderOfYourClass",L"Leader of your class",L"Leader laps and laps fewer than the leader count from P1 of your class",false}};
static_assert(std::size(FuelModules)==FuelModuleCount);
// Consumption figures in display order; app.fuelRows follows this order.
struct FigureInfo { int metric; const wchar_t* heading; const wchar_t* title; const wchar_t* key; bool on; };
constexpr FigureInfo FuelFigures[]={
    {0,L"LAST",L"Last lap",L"ShowLast",true},{6,L"AVG 3",L"Average of 3 laps",L"ShowAverage3",true},
    {1,L"AVG 10",L"Average of 10 laps",L"ShowAverage10",true},{2,L"AVG 5",L"Average of 5 laps",L"ShowAverage5",false},
    {5,L"RACE",L"Race average",L"ShowAverage",false},{4,L"MIN",L"Minimum",L"ShowMinimum",true},{3,L"MAX",L"Maximum",L"ShowMaximum",true},
    {7,L"QUALI",L"Qualifying maximum",L"ShowQualifyMaximum",true}};
static_assert(std::size(FuelFigures)==FuelMetricCount);
// The consumption that drives range, pit window, refuel and targets, chosen in Settings: the average of the
// last 10 or 5 counted laps, or one set by hand.
enum FuelBasisChoice { BasisAverage10, BasisAverage5, BasisManual };
constexpr int ManualBurnMin=50, ManualBurnMax=1000; // Hundredths of a litre per lap.
// The reserve at the finish: in tenths of a litre, or laps.
constexpr int ReserveMinTenths=-100, ReserveMaxTenths=100, ReserveMinLaps=-5, ReserveMaxLaps=5;
// Weather modules, top to bottom; the last two switch trend arrows and the wind relative to the car.
enum WeatherModule {
    ConditionModule, RainModule, TemperatureModule, TemperatureHistoryModule, WindModule, DetailsModule, UsageModule,
    TrendArrows, WindRelative, WindRose, WindText, TemperatureHumidity, HistoryAir, HistoryHumidity
};
constexpr int WeatherModuleCount=HistoryHumidity+1, WeatherPanelCount=UsageModule+1;
constexpr ModuleInfo WeatherModules[]={
    {L"ShowTrackWetness",L"Track condition",L"iRacing's seven levels from dry to extremely wet",true},
    {L"ShowPrecipitation",L"Precipitation",L"Rain at the start/finish line",true},
    {L"ShowTemperatures",L"Temperatures",L"Track and air",true},
    {L"ShowTemperatureHistory",L"Temperature history",L"The last 20 minutes",true},
    {L"ShowWind",L"Wind",L"Speed and compass direction around the wind ring",true},
    {L"ShowDetails",L"Details",L"Humidity, sky and fog",false},
    {L"ShowTrackUsage",L"Track usage",L"How much rubber is on the track",false},
    {L"ShowTrends",L"Trend arrows",L"Rising, falling or steady over the last 10 minutes",true},
    {L"ShowWindDirection",L"Wind relative to the car",L"Arrow on the ring and crosswind text, for the car you drive or watch",true},
    // Parts of the wind module, switched in its expanded row.
    {L"ShowWindRose",L"Wind rose",L"The ring with the speed inside",true},
    {L"ShowWindText",L"Wind text",L"Speed, compass direction and crosswind",true},
    // Switched in the expanded Temperatures and Temperature history rows.
    {L"ShowHumidity",L"Humidity",L"Beside track and air",false},
    {L"ShowAirTemperatureHistory",L"Air temperature",L"A second line in the history",true},
    {L"ShowHumidityHistory",L"Humidity",L"A dashed line on its own scale",false}};
static_assert(std::size(WeatherModules)==WeatherModuleCount);
// Modules in their default order; the page moves them, the rest are display options.
const std::vector<int> FuelOrder{TankModule,FiguresModule,LeaderDistanceModule,OwnLapsModule,WhiteFlagTimeModule,HistoryModule,RefuelCard,ShorterCard,WindowCard,TimelineModule,PitExitModule,OneShorterRow,TargetRow,OneLongerRow,TwoLongerRow};
const std::vector<int> WeatherOrder{ConditionModule,RainModule,TemperatureModule,TemperatureHistoryModule,WindModule,DetailsModule,UsageModule};
const wchar_t* WetnessNames[]={L"—",L"Dry",L"Mostly Dry",L"Very Lightly Wet",L"Lightly Wet",L"Moderately Wet",L"Very Wet",L"Extremely Wet"};
// lastShows: where it showed before it was switched off, a bit each for the screen (1) and OBS (2).
struct Placement {
    int x=40,y=120,scale=100,opacity=90,rate=10,lastShows=1;
    bool enabled=true, growLeft=false, growUp=false, rounded=false, spout=false, backgroundOnly=false, spoutPremultiplied=true;
    int font=-1; // Follow the global overlay font unless this instance has its own.
};
// Layouts: complete sets of overlays, each with its places and settings, and when it becomes active.
// Layout 1 keeps the plain section names, so settings from before layouts are its own.
enum LayoutCondition { AlwaysCondition, InCarCondition, OutOfCarCondition, GarageCondition, ConditionCount };
const wchar_t* ConditionNames[]={L"Always",L"In car",L"Out of car",L"Garage"};
const wchar_t* ConditionDetails[]={L"Alongside every other matching layout",L"While you drive",L"Spotting and replays",L"With the garage screen open"};
// The second condition: the kind of session. Warmup and testing count as practice, time trials as qualifying.
enum SessionCondition { AnySession, PracticeSession, QualifySession, RaceSession, SessionConditionCount };
const wchar_t* SessionNames[]={L"Any session",L"Practice",L"Qualifying",L"Race"};
const wchar_t* SessionPhrases[]={L"",L"in practice",L"in qualifying",L"in races"};
struct Layout { int id=1; std::wstring name=L"Default"; int condition=AlwaysCondition, session=AnySession; };
bool LayoutApplies(const Layout& layout,int situation,int session);
// iRacing's SessionType as a session condition; -1 without one.
int SessionKind(const std::string& type) {
    if(type.empty()) return -1;
    if(type.find("Race")!=std::string::npos) return RaceSession;
    if(type.find("Qualify")!=std::string::npos || type.find("Time Trial")!=std::string::npos) return QualifySession;
    return PracticeSession;
}
// DialTitle, DialValue and DialValueNarrow follow the overlay's size: the Adjustments' name and value, as big as fits.
enum FontId : unsigned char { Regular, Bold, Large, Small, Hero, SmallBold, DialTitle, DialValue, DialValueNarrow, FontCount };
struct DrawCommand {
    enum Type : unsigned char { Fill, Text, DottedLine, WindRing, Outline, RoundFill, Ring, Hatch, Sparkline, Logo, Map, MapCar, MapLabel, Picture };
    Type type=Fill; FontId font=Regular; UINT align=DT_LEFT; RECT r{}; COLORREF color=0;
    std::array<float,5> shape{}; // Wind ring: center x/y, radius, scale, bearing (negative without direction). Outline: corner radius, line width (1 when 0), dashed when 1. RoundFill: corner radius. Ring: stroke width. Hatch: background color. Sparkline: stroke width, dashed when 1; its text holds the points, 1 + 0..1000 from bottom to top. Logo: atlas cell.
    std::wstring text;
    bool background=false;
    bool operator==(const DrawCommand& o) const {
        return background==o.background && type==o.type && font==o.font && align==o.align && r.left==o.r.left && r.top==o.r.top && r.right==o.r.right && r.bottom==o.r.bottom
            && color==o.color && shape==o.shape && text==o.text;
    }
};
struct FooterSettings { bool enabled=true; Slots metrics=DefaultFooter; };
// What one Relative or Standings overlay shows; each kind ignores the other kind's part.
struct TableSettings {
    std::vector<int> columnOrder;
    std::array<bool,DriverColumnCount> driverColumns{};
    std::array<bool,ExtraColumnCount> extraColumns{};
    std::array<bool,3> driverShortView{}; // License, iRating, Safety and iRating.
    std::array<bool,3> driverFlags{true,true,true};
    bool showPosition=true, showNumber=true, showGap=true, showDriver=true, showStatus=true, columnHeaders=false, classColors=true, brandLogo=true, brandName=true;
    bool gapSigns=false; // + / - before gaps (and intervals in the Standings); off by default: the row order already tells.
    int nameFormat=0;
    bool teamStatus=false; // Independent of the driver's badge.
    int gapDecimals=1; // Gaps, and in the Standings intervals: per layout, so a qualifying layout can show thousandths.
    bool best=false, last=false; // Off in the Relative, on in the Standings unless switched off.
    int rows=7; bool hidePit=false, lapColors=true, classPositions=true; // Relative.
    // classPositions: the Position column counts within each car's class instead of overall (the Standings follow their class view).
    StandingsOptions standings; bool interval=false, laps=false, gained=false, progress=true, pitExit=false; // Standings.
    int pitExitAhead=2, pitExitBehind=2; // Cars shown around the pit exit row.
    int sectorParts=1; // Sector times: one column per SDK sector, or 3 mini-sectors each.
    int sectorGap=0; // Sector times as times, as the gap to the class's best, or as the gap to yours.
    bool topSpeedLap=true, topSpeedSession=false; // Top speed: of the last lap, over the session, or both side by side.
    // The class header in separate classes: cars, SOF, average iRating and the class's best lap.
    std::array<bool,4> classHeader{true,true,true,false};
};
// Every overlay uses the same selectable header/footer metrics.
struct Bands { bool header=false; Slots headerMetrics=DefaultHeader; FooterSettings footer; };
Bands DefaultBands(int kind) {
    if(kind==FuelKind) return {true,{{OverlayNameMetric},{FinalLapMetric,StopsNeededMetric}},{false,DefaultFooter}};
    if(kind==WeatherKind) return {true,{{OverlayNameMetric},{DeclaredWetMetric}},{false,DefaultFooter}};
    if(kind==PitLimiterKind) return {false,{{OverlayNameMetric},{}},{false,DefaultFooter}};
    if(kind==LapTimesKind) return {true,{{OverlayNameMetric},{}},{false,DefaultFooter}};
    if(kind==TrackMapKind) return {true,{{TrackLayoutMetric},{}},{false,DefaultFooter}};
    return {};
}
struct FuelSettings { std::array<bool,FuelModuleCount> display{}; std::array<bool,FuelMetricCount> figures{}; std::vector<int> order=FuelOrder; bool strip=false; };
struct WeatherSettings { std::array<bool,WeatherModuleCount> display{}; std::vector<int> order=WeatherOrder; bool strip=false; };
struct TrackMapSettings {
    bool numbers=true, reduceLabels=true, ownClass=false, pit=true, details=false, background=true, pitLane=true, startFinish=true;
    bool directionArrow=false; // An arrow beside the track past the line, in the driving direction.
    bool cornerNumbers=false, cornerNames=false, labelContrast=true, pitExit=true;
    int labelScale=100;
    int layout=0; // The official map, a circle, or a line for wide monitors; circle and line need no SVG.
    int markerText=0; // In the markers: car number, position in class, or overall position.
    bool whiteTrack=true; // White with a black edge, readable over any background; off: the grey of the panel.
    // iRacing's optional layers: the drawing around the track, and the track's other configurations.
    bool surroundings=false, allConfigs=false;
    bool northUp=false; // Turned so north points up, where iRacing turned the drawing to fit.
    bool sectors=false; // Optional observed sector/minisector comparison.
    int sectorParts=1; // 1: SDK sectors, 3: three mini-sectors each.
    bool sectorMarks=true, sectorLabels=true; // Dark split marks across the road; S1, S2 … beside it.
};
// The Radar: what it shows and when. range: metres ahead and behind, 10 to 40.
struct RadarSettings { bool background=true, always=false, distances=true; int range=20; };
constexpr int RadarWidth=180, RadarHeight=260;
// Traffic, after irdashies' faster cars from behind: the cars within gap seconds behind you, up to cars of them,
// faster classes only unless fasterOnly is off; transparent unless background.
struct TrafficSettings { int gap=3, cars=1; bool fasterOnly=true, background=false; };
constexpr int TrafficWidth=260, TrafficRow=38;
enum SpinSensitivity { SpinLow, SpinNormal, SpinHigh, SpinCustom };
constexpr int SpinPresets[]={10,NormalSpinPct,3};
struct IndicatorSettings {
    bool abs=true, slip=true, always=false, vertical=false, background=false;
    int inactive=15, holdMs=150, absColor=0, slipColor=1;
    int sensitivity=SpinNormal, customSpin=NormalSpinPct;
    int SpinThreshold() const { return sensitivity==SpinCustom?customSpin:SpinPresets[sensitivity]; }
    bool Both() const { return abs && slip; }
};
constexpr struct { const wchar_t* name; COLORREF ink; } IndicatorColors[]={
    {L"Amber",RGB(255,176,35)}, {L"Cyan",RGB(53,211,255)}, {L"Red",RGB(255,91,85)},
    {L"Green",RGB(80,230,141)}, {L"Yellow",RGB(255,229,76)}, {L"White",RGB(246,249,255)}
};
constexpr int LampWidth=76, LampHeight=38, LampGap=5;
// The Lap Times: how many of your last laps it lists, and what it shows besides each lap's time. sectors: none,
// their times, their gaps, or both; reference: what laps and sectors are compared with (LapReference).
struct LapTimesSettings {
    int laps=10; bool gap=true, stint=true, best=true; int sectors=0, reference=ReferenceOwnBest;
    bool showReference=true, columnHeaders=false;
};
enum LapSectorShow { SectorsOff, SectorTimes, SectorGaps, SectorTimesAndGaps };
constexpr int LapTimesRow=26, LapTimesTallRow=40, LapTimesSummary=48, LapTimesWidth=250, LapTimesNarrow=180, LapSectorWidth=66;
int LapRowHeight(const LapTimesSettings& l) { return l.sectors==SectorTimesAndGaps?LapTimesTallRow:LapTimesRow; }
int LapHeadingHeight(const LapTimesSettings& l) { return l.columnHeaders?23:0; }
bool HasLapGaps(const LapTimesSettings& l) { return l.gap || l.sectors==SectorGaps || l.sectors==SectorTimesAndGaps; }
constexpr const wchar_t* LapReferenceTitles[]={L"vs. Personal best",L"vs. Class best",L"vs. iRacing best",
    L"vs. iRacing optimal",L"vs. Session best",L"vs. Session optimal",L"vs. Last lap"};
static_assert(std::size(LapReferenceTitles)==ReferenceCount);
constexpr const wchar_t* LapReferenceNames[]={L"Your best lap",L"Class best",L"iRacing best lap",L"iRacing optimal lap",
    L"iRacing session best",L"iRacing session optimal",L"iRacing last lap"};
static_assert(std::size(LapReferenceNames)==ReferenceCount);
constexpr int TrafficGaps[]={1,2,3,5};
int TrafficGap(int seconds) { for(int choice:TrafficGaps) if(seconds<=choice) return choice; return 5; }
int RadarRange(int metres) { return ((std::clamp(metres,10,40)+5)/10)*10; }
// Adjustments: the in-car adjustment you make, big, for tenths/10 seconds after its last change. In its own window,
// or in place of every shown overlay of the kind replace names (-1: its own window). groups: which dials it shows,
// by DialGroup; was: the value before; timer: a bar running down the time left.
// The Stream Cover: a picture, or a dark panel with our lettering without one, that hides the garage screen from the stream. Its size is
// in logical pixels; fit shows the whole picture, else it fills the cover and is cut at the sides or top and bottom.
struct CoverSettings { std::wstring image; int width=1220, height=630; bool fit=false; };
constexpr int CoverMinWidth=160, CoverMaxWidth=3840, CoverMinHeight=90, CoverMaxHeight=2160;
struct AdjustmentSettings { int tenths=30, replace=-1; bool was=false, timer=false; std::array<bool,5> groups{true,true,true,true,true}; };
constexpr int AdjustmentsWidth=280, AdjustmentsHeight=160;
// The overlays it can take the place of.
constexpr int AdjustmentTargets[]={RelativeKind,StandingsKind,FuelKind,WeatherKind};
enum TrackMapLayout { MapLayout, CircleLayout, LineLayout };
constexpr int TrackMapWidth=440, TrackMapBodyHeight=264;
int TrackMapWidthOf(const TrackMapSettings& m) { return m.layout==CircleLayout?280:(m.layout==LineLayout?880:TrackMapWidth); }
// Body under the header, or the whole height without background; the line leaves a row for a note.
int TrackMapBody(const TrackMapSettings& m,bool mapOnly,bool note) {
    if(m.layout==LineLayout) return mapOnly?64:(note?68:52);
    return mapOnly?240:TrackMapBodyHeight;
}
constexpr const wchar_t* TrackMapPreviewName=L"Lime Rock Park · Grand Prix"; // The preview's map and sample cars.
// Background markers of a map without background: transparent, or a light veil while overlays can be moved,
// since fully transparent pixels let clicks through. They are written as alpha, never as these colours.
constexpr COLORREF TrackMapTransparentKey=RGB(1,2,3), TrackMapMoveKey=RGB(1,2,4);
struct MatteSurface {
    HDC dc=nullptr; HBITMAP bitmap=nullptr; HGDIOBJ original=nullptr; std::uint32_t* pixels=nullptr;
    int width=0,height=0;
    void Free() {
        if(dc) { if(original) SelectObject(dc,original); DeleteDC(dc); }
        if(bitmap) DeleteObject(bitmap);
        dc=nullptr; bitmap=nullptr; original=nullptr; pixels=nullptr; width=height=0;
    }
    ~MatteSurface() { Free(); }
    bool Ensure(int w,int h) {
        if(dc && width==w && height==h) return true;
        Free(); dc=CreateCompatibleDC(nullptr);
        BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB}; void* bits=nullptr;
        bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!dc || !bitmap) { Free(); return false; }
        original=SelectObject(dc,bitmap); pixels=static_cast<std::uint32_t*>(bits); width=w; height=h;
        SetBkMode(dc,TRANSPARENT); return true;
    }
};
// One overlay window. A kind can have several instances; the first keeps the kind's plain name and settings section.
enum AlertType { FasterGroup, AfterTraffic, SlowAhead, AlertCount };
constexpr bool SupportsRaceAlert(int kind,int type) {
    return type>=0 && type<AlertCount &&
        (kind==RelativeKind || (kind==RaceAlertsKind && type!=FasterGroup));
}
constexpr const wchar_t* AlertKeys[]={L"GroupInfo",L"TrafficDelta",L"SlowWarning"};
constexpr const wchar_t* AlertTitles[]={L"Faster groups",L"Traffic delta",L"Slow car ahead"};
struct Overlay {
    HWND window=nullptr; int layout=1, kind=0, number=1; Placement place;
    std::wstring customName;
    bool editorPreview=false;
    std::array<bool,AlertCount> alerts{true,true,true};
    int alertSample=-1; // Editor only. Never persisted or used on live frames.
    std::shared_ptr<rm::SpoutChannel> spout;
    std::string spoutName;
    std::vector<rm::SpoutRect> spoutDirty;
    bool spoutFull=true;
    rm::SpoutSettings spoutLastSettings{};
    std::uint64_t spoutSequence=0;
    std::uint32_t* dibPixels=nullptr;
    std::uint64_t renderRevision=0, spoutRevision=~std::uint64_t{0};
    MatteSurface blackMatte, whiteMatte;
    std::vector<std::uint8_t> textCover; // Background only: the text's coverage while composing, zero otherwise.
    bool foregroundMatte=false, backgroundComposed=false;
    mutable std::array<int,2> hiddenValues{}; // Values the last drawn header and footer had no room for.
    Bands bands; TableSettings table; FuelSettings fuel; WeatherSettings weather; TrackMapSettings map; RadarSettings radar; TrafficSettings traffic; AdjustmentSettings adjust; CoverSettings cover; LapTimesSettings lapTimes;
    bool coverFallback=false; HBITMAP coverBitmap=nullptr; std::wstring coverKey; // Stream Cover: the picture drawn at its size, and for what.
    RadarTracker radarTracker; std::vector<RadarCar> radarCars; ULONGLONG radarNear=0;
    std::array<double,MaxCars> radarAcross{}; std::array<bool,MaxCars> radarPresent{}; ULONGLONG radarGlided=0; unsigned radarResets=0;
    std::vector<CarBehind> trafficCars; ULONGLONG trafficNear=0;
    IndicatorSettings indicators;
    std::array<int,2> paintedLevels{};
    bool setupChanges=true; // Pit Assist: in the pit lane, list in-car adjustments that differ from the setup.
    bool pitStrip=true;     // Pit Assist: the pit lane with your car, your box, where to brake and where the limiter can go off.
    bool pitSeconds=false;  // Pit Assist: count down to the brake points, box and exit in seconds instead of metres.
    bool sideCar=true;      // Side by Side: where the car beside you is along your car, as a block on the bar.
    bool legacySideSender=false;
    int sideApart=100;      // Side by Side: how far apart the bars' outer edges are, in % of the monitor's width, centred on it.
    // Side by Side: the right bar, mirrored across the monitor's centre. It shows the right half of the buffer,
    // which holds both bars side by side.
    HWND mirror=nullptr;
    // Side by Side: a bar is being dragged, the left one or the mirror; then the monitor under the mouse holds them.
    bool dragging=false, mirrorDragging=false;
    HDC dc=nullptr; HBITMAP bitmap=nullptr; HGDIOBJ original=nullptr, originalFont=nullptr;
    HWND frame=nullptr; int frameState=-1; RECT frameRect{}; // The ring around it while edited or movable.
    HWND mirrorFrame=nullptr; int mirrorFrameState=-1; RECT mirrorFrameRect{}; // The Side by Side's right bar's ring.
    std::array<HFONT,FontCount> fonts{}; int width=0,height=0,dpi=0;
    int bufferFont=-1;
    std::vector<DrawCommand> scene;
    ULONGLONG due=0; // Next scheduled refresh, in app.now time.
    long long slot=-1; // While iRacing's frames set the pace: the last frame group this overlay refreshed in.
    struct Width { FontId font; std::wstring text; int width; };
    mutable std::vector<Width> widths; // Measured text widths for the current fonts.
    struct Logo { int index, size; HBITMAP bitmap; };
    std::vector<Logo> logos; // Car brand logos at this overlay's size, premultiplied for AlphaBlend.
    HBITMAP mapBitmap=nullptr; int mapWidth=0,mapHeight=0,mapStyle=-1; unsigned mapRevision=~0u;
    HBITMAP sectorBitmap=nullptr; std::uint32_t* sectorPixels=nullptr;
    uint64_t sectorLayout=~uint64_t{0};
    float sectorScene=-1; int sectorStyle=-1;
    std::vector<std::vector<Gdiplus::PointF>> sectorPaths;
    std::vector<COLORREF> sectorColors;
    struct SectorPixel { uint32_t offset; uint16_t segment; unsigned char alpha; };
    std::vector<SectorPixel> sectorMask;
    // A marker with the number on it, if any: one blend per car. used: the last pass that drew it.
    struct MapMarker { int width,height,stroke; COLORREF color; bool hollow; std::wstring text; COLORREF textColor; HBITMAP bitmap; const std::uint32_t* bits; unsigned used; };
    std::vector<MapMarker> mapMarkers; unsigned mapPass=0;
    // Other text on the map, such as PIT, drawn once like the markers. Both are blended in software.
    struct MapText { std::wstring text; COLORREF color; int width,height; HBITMAP bitmap; const std::uint32_t* bits; };
    std::vector<MapText> mapTexts;
    // The track map's buffer and static map are DIBs: when a pass repaints the whole map, map, cars and numbers
    // go straight into the pixels, without a device conversion or an extra copy.
    std::uint32_t* pixels=nullptr; const std::uint32_t* mapPixels=nullptr; bool direct=false;
    // Background only, while a matte is painted: its areas, where the map and its cars are blended in software.
    const std::vector<RECT>* matteAreas=nullptr;
    // A map without background has per-pixel alpha (UpdateLayeredWindow): edges blend smoothly with any background.
    mutable bool layeredAlpha=false;
    // Rows for the current model version.
    mutable unsigned rowsVersion=~0u; mutable std::vector<Row> relativeRows; mutable std::vector<StandingsGroup> standingsGroups;
    void Free() {
        blackMatte.Free(); whiteMatte.Free(); textCover.clear(); backgroundComposed=false; spoutFull=true; spoutDirty.clear();
        ++renderRevision;
        if(dc) { SelectObject(dc,originalFont); SelectObject(dc,original); DeleteObject(bitmap); DeleteDC(dc); }
        for(const auto& logo:logos) DeleteObject(logo.bitmap);
        logos.clear();
        if(mapBitmap) DeleteObject(mapBitmap);
        if(sectorBitmap) DeleteObject(sectorBitmap);
        sectorBitmap=nullptr; sectorPixels=nullptr; sectorPaths.clear(); sectorColors.clear(); sectorMask.clear(); sectorLayout=~uint64_t{0};
        mapBitmap=nullptr; mapWidth=mapHeight=0; mapStyle=-1; mapRevision=~0u;
        for(const auto& marker:mapMarkers) DeleteObject(marker.bitmap);
        mapMarkers.clear();
        for(const auto& text:mapTexts) DeleteObject(text.bitmap);
        mapTexts.clear(); dibPixels=nullptr; pixels=nullptr; mapPixels=nullptr; direct=false;
        for(HFONT& font:fonts) if(font) { DeleteObject(font); font=nullptr; }
        dc=nullptr; bitmap=nullptr; width=height=dpi=0; scene.clear(); widths.clear();
    }
};
// Global shortcuts, packed like the hotkey control: low byte virtual key, high byte HOTKEYF_* modifiers; 0 disables.
constexpr int HotkeyCount=8;
const wchar_t* HotkeyKeys[]={L"Move",L"Hide",L"Settings",L"PreviousEvent",L"NextEvent",L"PauseObs",L"Refuel",L"Bookmark"};
constexpr WORD HotkeyAllModifiers=(HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_SHIFT)<<8;
// The arrows are extended keys; the hotkey control shows them only with that flag.
constexpr WORD DefaultHotkeys[]={HotkeyAllModifiers|'E',HotkeyAllModifiers|'H',HotkeyAllModifiers|'S',HotkeyAllModifiers|(HOTKEYF_EXT<<8)|VK_LEFT,HotkeyAllModifiers|(HOTKEYF_EXT<<8)|VK_RIGHT,HotkeyAllModifiers|'O',HotkeyAllModifiers|'F',HotkeyAllModifiers|'B'};
static_assert(std::size(HotkeyKeys)==HotkeyCount && std::size(DefaultHotkeys)==HotkeyCount);
// A wheel's, button box's or gamepad's button for a shortcut, beside its keys: the device's vendor and product and
// the button's number, so it stays assigned after a restart or on another port. Two devices of one kind share their
// buttons. The name is the device's, for showing.
struct JoyButton {
    unsigned short vendor=0, product=0, button=0; std::wstring name;
    bool operator==(const JoyButton& other) const { return button && vendor==other.vendor && product==other.product && button==other.button; }
};
struct App {
    HINSTANCE instance=nullptr; HWND main=nullptr; HBRUSH brush=nullptr;
    int defaultFont=0;
    RECT windowRect{}; bool windowMaximized=false;
    std::list<Overlay> overlays; // Grouped by kind, in instance order; each stays at its address for its window.
    // layout is the configuration being edited; every matching layout runs independently.
    std::vector<Layout> layouts{Layout{}}; int layout=1;
    std::vector<int> activeLayouts{1};
    std::vector<int> previewLayouts;
    bool layoutsLive=false;
    std::vector<int> openLayoutGroups;
    Frame frame; Session session; TelemetryPump pump; FuelCalculator fuel;
    EventRecorder events; PitHistory pitHistory; TopSpeeds topSpeeds; LapTimes lapTimes; PitLimiterVisibility pitVisibility; SetupDials setupDials;
    std::wstring refuelText; ULONGLONG refuelSetAt=0; // The refuel shortcut's last result, shown for a moment.
    // The adjustment being made, and each dial's lowest and highest value seen in this car (CarPath), kept for its
    // next session: the Adjustments' steps.
    DialWatcher dialWatcher; std::wstring dialCar; std::array<double,DialCount> dialLow{}, dialHigh{}; unsigned dialRanges=0;
    ULONGLONG adjustSample=0; // When the Adjustments' settings asked for a sample.
    RacePredictor predictor; FuelPlan fuelPlan;
    SectorTiming sectors;
    TrafficWatch watch;
    PassingTimes passing; // Measured gaps for Relative, Standings, Race Control and Traffic.
    std::wstring config;
    unsigned classBestVersion=~0u; std::vector<std::pair<int,double>> classBest;
    WeatherHistory weatherHistory;
    // hidden clears your screen only; obsPaused stops the OBS output only.
    bool preview=false, edit=false, hidden=false, obsPaused=false, diagnostics=false;
    bool startWithWindows=false, startMinimized=false, showTitleBar=false, checkUpdates=true;
    // While overlays are dragged: snap to the grid (gridSize DIPs) and to the edges and centre lines of the others.
    bool traceGaps=false, markEstimates=false, stale=false;
    bool alternateRows=true; int rowContrast=100; // Lists: every other row lighter, by how much in percent of the usual.
    ULONGLONG bookmarked=0,lastTickAt=0;
    int pendingFuel=-1,exitEarly=-1,exitLate=-1;
    bool snapToGrid=true, snapToOverlays=true; int gridSize=10;
    bool settingsError=false, trayAvailable=false;
    // Values Save() last wrote, keyed "section\nkey"; Save() only writes what differs.
    std::map<std::wstring,std::wstring> savedSettings; unsigned settingsWrites=0;
    std::array<WORD,HotkeyCount> hotkeys{}; bool hotkeysEnabled=false; std::wstring hotkeyError;
    std::array<JoyButton,HotkeyCount> joyButtons{}; int joyCapture=-1; bool joyListening=false; // joyCapture: the shortcut awaiting a button.
    int timerMs=0; ULONGLONG now=0;
    // For the live benchmark: ticks, telemetry frames processed, and a call after each overlay refresh.
    unsigned long long ticks=0, framesProcessed=0; double lastFrameTime=-1; void(*refreshHook)(const Overlay&)=nullptr;
    int opponentFuelExtraLaps=3;
    // Fuel to keep at the finish, in tenths of a litre or of a lap: in refuel, needed, the pit window and the targets.
    int reserveTenths=0; bool reserveInLaps=false; // Below zero: arrive with that much less, as when saving fuel at the end.
    int fuelBasis=BasisAverage10, manualBurnHundredths=300;
    int theme=0; // The settings windows: 0 as Windows' apps are set, 1 light, 2 dark.
    // Pit stop estimate: lane loss learned per track or fixed by the user, service times per car (CarPath).
    PitLaneLoss pitLane; RefuelRate refuel; PitLaneEnds pitEnds; BrakingRate braking;
    // Whether Pit Assist shows, and where its strip starts while it does, so it stays put on the way in.
    bool pitVisible=false; double pitStripLeft=std::numeric_limits<double>::quiet_NaN();
    SideTraffic side; std::array<ULONGLONG,2> sideSeen{}; // The Side by Side's cars beside you, and when each side last had one.
    // The Radar's cars and their lanes, and when a car was last in its range.
    RadarTracker radar; std::vector<RadarCar> radarCars; ULONGLONG radarNear=0;
    // Where each car is drawn across, in lanes, as it glides to its lane; whether it was on the radar, and when.
    std::array<double,MaxCars> radarAcross{}; std::array<bool,MaxCars> radarPresent{}; ULONGLONG radarGlided=0; unsigned radarResets=0;
    // Traffic: the cars behind you within its gap, closest first, and when one last was.
    std::vector<CarBehind> traffic; ULONGLONG trafficNear=0;
    struct { int track=-1; std::wstring car; double fixedLane=-1, tires=-1, rate=-1; int samplesSaved=0, endsSaved=0, brakingSaved=0; } pitTimes;
    unsigned pitExitVersion=~0u; PitRejoin pitExit; bool pitExitPartial=false;
    unsigned modelVersion=0,planVersion=~0u,ratingVersion=~0u;
    std::array<int,MaxCars> ratingChanges{};
    unsigned opponentFuelVersion=~0u; int opponentFuelExtra=-1; bool opponentFuelPreview=false;
    std::array<OpponentFuelStatus,MaxCars> opponentFuelStatuses{};
    std::vector<DrawCommand> sceneBuffer; bool overlayClass=false;
    // When YawNorth last changed: within 3 s the heading belongs to a car that moves.
    double lastYaw=std::numeric_limits<double>::quiet_NaN(); ULONGLONG yawChanged=0;
    NOTIFYICONDATAW tray{};
} app;
// YawNorth changed within 3 s: the heading belongs to a car that moves, even one you watch.
bool HeadingLive() { return app.preview || app.now-app.yawChanged<3000; }
// --profile: where RaceMate spends its time while it runs, written every 10 s to profile.txt beside settings.ini.
// Off, each measured spot costs one check of a flag.
struct Profiler {
    struct Entry { std::string name; LONGLONG ticks=0; long long calls=0; };
    bool on=false, autoWrite=true; ULONGLONG start=0; ULONGLONG cpuStart=0; long long ticks=0; LONGLONG sessionStart=0; int parsesStart=0;
    std::deque<Entry> entries; // A deque keeps entries in place while nested scopes hold them.
    Entry& At(const std::string& name) { for(auto& e:entries) if(e.name==name) return e; entries.push_back({name}); return entries.back(); }
} profiler;
struct ProfileScope {
    Profiler::Entry* entry=nullptr; LARGE_INTEGER started{};
    explicit ProfileScope(const char* name) { if(profiler.on) { entry=&profiler.At(name); QueryPerformanceCounter(&started); } }
    template<class Name> explicit ProfileScope(bool,const Name& name) { if(profiler.on) { entry=&profiler.At(name()); QueryPerformanceCounter(&started); } }
    void Stop() { if(entry) { LARGE_INTEGER now{}; QueryPerformanceCounter(&now); entry->ticks+=now.QuadPart-started.QuadPart; ++entry->calls; entry=nullptr; } }
    ~ProfileScope() { Stop(); }
    ProfileScope(const ProfileScope&)=delete; ProfileScope& operator=(const ProfileScope&)=delete;
};
std::string ProfileName(const Overlay& o,const char* part);
ULONGLONG ProcessCpuMicroseconds() {
    FILETIME created{},exited{},kernel{},user{}; GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user);
    auto value=[](FILETIME t){ return (static_cast<ULONGLONG>(t.dwHighDateTime)<<32|t.dwLowDateTime)/10; };
    return value(kernel)+value(user);
}
std::wstring Numbered(const wchar_t* name,int number) { return number>1?std::wstring(name)+L" "+std::to_wstring(number):std::wstring(name); }
// A typed name without its outer spaces; none when that is the overlay's own default name anyway.
std::wstring CustomName(const Overlay& o,const std::wstring& text) {
    const auto first=text.find_first_not_of(L" \t\r\n");
    if(first==std::wstring::npos) return {};
    auto name=text.substr(first,text.find_last_not_of(L" \t\r\n")-first+1);
    return name==Numbered(Titles[o.kind],o.number)?std::wstring():name;
}
std::wstring Name(const Overlay& o) { return o.customName.empty()?Numbered(Titles[o.kind],o.number):o.customName; }
// Sections of the active layout: "Layout 3: Relative 2"; layout 1 keeps the plain names.
std::wstring LayoutPrefix(int id) { return id==1?std::wstring():L"Layout "+std::to_wstring(id)+L": "; }
std::wstring Section(const Overlay& o) { return LayoutPrefix(o.layout)+Numbered(Sections[o.kind],o.number); }
std::wstring KindSection(int kind,int layout=0) { return LayoutPrefix(layout?layout:app.layout)+Sections[kind]; }
const Layout* ActiveLayout() { for(const auto& l:app.layouts) if(l.id==app.layout) return &l; return nullptr; }
bool LayoutRunning(int id) { return std::find(app.activeLayouts.begin(),app.activeLayouts.end(),id)!=app.activeLayouts.end(); }
bool LayoutLive(int id) { return !app.preview && app.frame.connected && LayoutRunning(id); }
bool LayoutPreviewRequested(int id) { return std::find(app.previewLayouts.begin(),app.previewLayouts.end(),id)!=app.previewLayouts.end(); }
bool LayoutPreviewing(int id) { return app.preview?LayoutRunning(id):(LayoutPreviewRequested(id) && !LayoutLive(id)); }
// Race Control also works with no layouts. Its settings fallback owns no window,
// renderer or output and is never inserted into the overlay list.
Overlay& First(int kind) {
    const auto found=std::find_if(app.overlays.begin(),app.overlays.end(),[&](const Overlay& o){return o.layout==app.layout && o.kind==kind && o.number==1;});
    if(found!=app.overlays.end()) return *found;
    static std::array<Overlay,OverlayCount> defaults;
    auto& o=defaults[kind]; o.kind=kind;
    if(IsTable(kind) && o.table.columnOrder.empty()) o.table.columnOrder=DefaultColumns[kind];
    return o;
}
int InstanceCount(int kind,int layout=0) { return static_cast<int>(std::count_if(app.overlays.begin(),app.overlays.end(),[&](const Overlay& o){return o.layout==(layout?layout:app.layout) && o.kind==kind;})); }
void OpenRaceControl();
void UpdateRaceControl(bool force=false);
void CloseRaceControl();
std::wstring Wide(const std::string& s) {
    if(s.empty()) return {};
    UINT cp=CP_UTF8; DWORD flags=MB_ERR_INVALID_CHARS;
    int n=MultiByteToWideChar(cp,flags,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(!n) { cp=CP_ACP; flags=0; n=MultiByteToWideChar(cp,flags,s.data(),static_cast<int>(s.size()),nullptr,0); }
    std::wstring w(n,0); MultiByteToWideChar(cp,flags,s.data(),static_cast<int>(s.size()),w.data(),n); return w;
}
#include "OverlayFonts.inc"
double ReadNumber(const wchar_t* section,const std::wstring& key) {
    wchar_t text[32]{}; GetPrivateProfileStringW(section,key.c_str(),L"",text,32,app.config.c_str());
    wchar_t* end=nullptr; const double value=wcstod(text,&end);
    return end!=text && std::isfinite(value) && value>0?value:-1;
}
std::wstring Format(double x,int decimals=1) {
    if(!std::isfinite(x) || x<0) return L"—";
    wchar_t b[64]; swprintf_s(b,L"%.*f",decimals,x); return b;
}
std::wstring Lap(double x) {
    if(x<=0 || !std::isfinite(x)) return L"—";
    wchar_t b[64]; swprintf_s(b,L"%d:%06.3f",static_cast<int>(x)/60,std::fmod(x,60)); return b;
}
std::wstring EstimateMark() { return app.markEstimates?L"≈":L""; }
const wchar_t* ColumnTitle(int id) { return id==SectorsColumn && app.markEstimates?L"SECTORS ≈":Columns[id].title; }
// The status badge is drawn after the driver's name, so in the order it stands right after Driver.
void StatusAfterDriver(std::vector<int>& order) {
    std::erase(order,static_cast<int>(StatusColumn));
    const auto driver=std::find(order.begin(),order.end(),static_cast<int>(DriverColumn));
    order.insert(driver==order.end()?order.end():driver+1,StatusColumn);
}
bool ColumnVisible(const Overlay& o,int id) {
    const auto& t=o.table; const bool standings=o.kind==StandingsKind;
    switch(id) {
    case PositionColumn: return t.showPosition;
    case NumberColumn: return t.showNumber;
    case GapColumn: return t.showGap;
    case DriverColumn: return t.showDriver;
    case StatusColumn: return false; // Drawn as the badge after the name; showStatus switches it.
    case GainedColumn: return standings && t.gained;
    case LapsColumn: return standings && t.laps;
    case IntervalColumn: return t.interval;
    case BestColumn: return t.best;
    case LastColumn: return t.last;
    default:
        if(id>=BrandColumn) return t.extraColumns[id-BrandColumn];
        return id>=LicenseColumn?t.driverColumns[id-LicenseColumn]:true;
    }
}
// The last lap's and the session's top speed share the column, each with its own heading.
bool TopSpeedBoth(const TableSettings& t) { return t.topSpeedLap && t.topSpeedSession; }
// Without column headings, columns shrink to fit their values.
int ColumnWidth(const Overlay& o,int id) {
    const auto& t=o.table; const bool compact=!t.columnHeaders;
    // One sub-column per sector or mini-sector, each with its own heading.
    if(id==SectorsColumn) return std::clamp(app.preview?3:static_cast<int>(app.session.sectors.size()),1,SectorTiming::MaxSectors)*t.sectorParts*(t.sectorParts==3?54:62);
    if(id==TopSpeedColumn && TopSpeedBoth(t)) return compact?2*Columns[id].compactWidth:2*72;
    if(id==BrandColumn && !t.brandName) return compact?30:44;
    if(id==BrandColumn && !t.brandLogo) return compact?92:100;
    if(compact && id==DriverColumn && t.nameFormat!=0) return 150;
    if(compact && (id==LicenseColumn || id==IRatingColumn) && t.driverShortView[id-LicenseColumn]) return 50;
    if(compact && id==CombinedRatingColumn && t.driverShortView[2]) return 50;
    const int width=(compact?Columns[id].compactWidth:Columns[id].width)+((id==GapColumn || id==IntervalColumn) && app.markEstimates?16:0);
    if(o.place.font>0 || (o.place.font<0 && app.defaultFont>0)) {
        const auto& minimum=overlayFonts->faces[OverlayFont(o)].widths;
        if(id==BestColumn || id==LastColumn || id==PitTimeColumn) return std::max(width,minimum.time);
        if(id==NumberColumn) return std::max(width,minimum.number);
        if(id==GapColumn && o.kind==StandingsKind) return std::max(width,minimum.leader);
    }
    return width;
}
// Both names can carry a badge. A disabled column never takes the other one's badge.
bool TeamBadge(const Overlay& o) { return o.table.teamStatus && ColumnVisible(o,TeamColumn); }
std::vector<int> VisibleColumns(const Overlay& o) { std::vector<int> result; for(int id:o.table.columnOrder) if(ColumnVisible(o,id)) result.push_back(id); return result; }
int FuelFinishLap() {
    const auto& f=app.frame; const double distance=app.fuelPlan.lapsToFinish;
    return f.lapCompleted>=0 && std::isfinite(distance) && distance>=0?std::max(f.lapCompleted+1,f.lapCompleted+static_cast<int>(std::ceil(f.lapPct+distance-1e-6))):-1;
}
FuelEstimate BasisEstimate(const FuelPlan&);
int StintCellCount() {
    const double average=BasisEstimate(app.fuelPlan).consumption,capacity=app.session.fuelCapacity;
    return std::isfinite(average) && average>0 && std::isfinite(capacity) && capacity>0?static_cast<int>(std::clamp(std::ceil(capacity/average),1.0,10000.0)):0;
}
// Cells in the weather strip: condition, rain, both temperatures and wind (two cells wide).
int WeatherStripCount(const Overlay& o) { const auto& d=o.weather.display; return d[ConditionModule]+d[RainModule]+2*d[TemperatureModule]+(d[TemperatureModule] && d[TemperatureHumidity])+2*d[WindModule]; }
constexpr int WeatherPanelWidth=360, WeatherStripCell=112, WindRoseWidth=124;
// Only the wind rose: the overlay shrinks to the ring, small enough to sit in the middle of the screen.
bool WindRoseOnly(const Overlay& o) {
    const auto& d=o.weather.display;
    return d[WindModule] && d[WindRose] && !d[WindText] && std::count(d.begin(),d.begin()+WeatherPanelCount,true)==1 && !o.bands.header && !o.bands.footer.enabled;
}
int WeatherHeight(const Overlay& o) {
    if(o.weather.strip) return 50;
    const auto& d=o.weather.display; constexpr int heights[]={84,36,62,76,0,32,32};
    int h=0; for(int i=0;i<WeatherPanelCount;++i) if(d[i]) h+=heights[i];
    if(d[WindModule]) h+=d[WindRose]?108:(d[WindText]?76:0);
    return std::max(h,40);
}
// Values in the strip layout: each chosen consumption figure, and the two independent overall-leader forecasts.
int FuelStripCount(const Overlay& o) { const auto& d=o.fuel.display; return 2*d[TankModule]+(d[FiguresModule]?static_cast<int>(std::count(o.fuel.figures.begin(),o.fuel.figures.end(),true)):0)+d[RefuelCard]+d[WindowCard]+d[TargetRow]+d[OneLongerRow]+d[LeaderDistanceModule]+2*d[OwnLapsModule]+d[WhiteFlagTimeModule]+d[PitExitModule]; }
constexpr int FuelPanelWidth=440, FuelStripCell=86;
// Whether the strip layout shows a module or uses an option; the page marks the others "Panel only".
bool InStrip(int kind,int id) {
    if(kind==FuelKind) return id==TankModule || id==FiguresModule || id==RefuelCard || id==WindowCard || id==TargetRow || id==OneLongerRow || id==LeaderDistanceModule || id==OwnLapsModule || id==WhiteFlagTimeModule || id==PitExitModule;
    return id==ConditionModule || id==RainModule || id==TemperatureModule || id==WindModule || id==TrendArrows || id==WindRelative;
}
// The panel's modules that show, in their order. Refuel and pit window share a row when
// adjacent here; adjacent target rows share one band.
std::vector<int> FuelShown(const Overlay& o) {
    std::vector<int> shown;
    for(int id:o.fuel.order) if(o.fuel.display[id] && (id!=FiguresModule || std::count(o.fuel.figures.begin(),o.fuel.figures.end(),true))) shown.push_back(id);
    return shown;
}
bool IsCard(int id) { return id==RefuelCard || id==ShorterCard || id==WindowCard; }
bool IsTarget(int id) { return id>=OneShorterRow && id<=TwoLongerRow; }
int FuelHeight(const Overlay& o) {
    if(o.fuel.strip) return 50;
    // A row of cards is 104 high: 12 above and below an 80 high card. Up to three cards next to each other share it.
    constexpr int heights[]={112,52,104,0,104,104,46,24,24,24,24,32,32,32,0,104,32,0};
    static_assert(std::size(heights)==FuelModuleCount);
    const auto shown=FuelShown(o); int h=0;
    for(size_t k=0;k<shown.size();++k) {
        const int id=shown[k], next=k+1<shown.size()?shown[k+1]:-1;
        h+=heights[id];
        if(IsTarget(id)) h+=8*(!k || !IsTarget(shown[k-1]))+8*!IsTarget(next);
        for(int shared=1;IsCard(id) && shared<3 && k+1<shown.size() && IsCard(shown[k+1]);++shared) ++k;
    }
    return std::max(h,40);
}
// One Side by Side bar; the buffer holds two.
constexpr int SideBarWidth=14, SideBarHeight=320;
// The bars' distance apart: 100 % at the monitor's edges, down to 20 % in steps of 10.
int SideApart(int percent) { return ((std::clamp(percent,20,100)+5)/10)*10; }
// Where the left bar starts on a monitor, its outer edges this far apart; the right bar mirrors it.
int SideBarLeft(const RECT& monitor,int apart) { return monitor.left+static_cast<int>(std::lround((monitor.right-monitor.left)*(100-apart)/200.0)); }
int OverlayWidth(const Overlay& o) {
    if(o.kind==TrackMapKind) return TrackMapWidthOf(o.map);
    if(IsTable(o.kind)) { int width=16; for(int id:VisibleColumns(o)) width+=ColumnWidth(o,id); return std::max(120,width); }
    if(o.kind==WeatherKind) return o.weather.strip?std::max(1,WeatherStripCount(o))*WeatherStripCell:(WindRoseOnly(o)?WindRoseWidth:WeatherPanelWidth);
    if(o.kind==FuelKind) return o.fuel.strip?std::max(1,FuelStripCount(o))*FuelStripCell:FuelPanelWidth;
    if(o.kind==SideWarningKind) return SideBarWidth;
    if(o.kind==RadarKind) return RadarWidth;
    if(o.kind==RaceAlertsKind) return 320;
    if(o.kind==TrafficKind) return TrafficWidth;
    if(o.kind==IndicatorsKind) return LampGap+(LampWidth+LampGap)*(o.indicators.Both() && !o.indicators.vertical?2:1);
    if(o.kind==AdjustmentsKind) return AdjustmentsWidth;
    if(o.kind==StreamCoverKind) return o.cover.width;
    if(o.kind==LapTimesKind) {
        // A column per SDK sector beside the laps.
        const int sectors=o.lapTimes.sectors?std::clamp(app.preview?3:static_cast<int>(app.session.sectors.size()),0,SectorTiming::MaxSectors):0;
        return (o.lapTimes.gap?LapTimesWidth:LapTimesNarrow)+sectors*LapSectorWidth;
    }
    return 365;
}
COLORREF TireTextColor(const Row& row) {
    const auto label=TireLabel(row.driver,row.car.tireCompound);
    if(label=="Wet") return RGB(80,165,255);
    if(label=="Soft") return RGB(245,90,90);
    if(label=="Medium") return RGB(246,204,66);
    if(label=="Alternate") return row.driver.carPath.find("dw12")!=std::string::npos || row.driver.carName.find("DW12")!=std::string::npos?RGB(245,90,90):RGB(87,210,121);
    return RGB(232,234,237);
}
std::wstring CompletedLaps(const Row& row) {
    int completed=row.car.completed;
    if(completed<0 && row.car.lap>=0) completed=std::max(0,row.car.lap-1);
    const int index=row.driver.index;
    if(completed<0 && app.session.number==app.frame.session && index>=0 && index<MaxCars) completed=app.session.results[index].completed;
    return completed>=0?std::to_wstring(completed):L"—";
}
// All overlay kinds draw the same configurable metric bands.
bool MapOnly(const Overlay& o) { return o.kind==TrackMapKind && !o.map.background; }
// Per-pixel alpha over the game: a map, radar or traffic without background.
bool TransparentContent(const Overlay& o) { return MapOnly(o) || (o.kind==RadarKind && !o.radar.background) || (o.kind==TrafficKind && !o.traffic.background) || o.kind==IndicatorsKind; }
bool PerPixel(const Overlay& o) { return o.place.backgroundOnly || TransparentContent(o); }
int EffectiveOpacity(const Overlay& o) { return o.place.backgroundOnly && o.backgroundComposed?100:o.place.opacity; }
// The Side by Side's bars, the Radar, Traffic and Adjustments are instruments to glance at, without header or footer.
bool NoBands(const Overlay& o) { return o.kind==RaceAlertsKind || MapOnly(o) || o.kind==SideWarningKind || o.kind==RadarKind || o.kind==TrafficKind || o.kind==AdjustmentsKind || o.kind==StreamCoverKind || o.kind==IndicatorsKind; }
bool ShowOverlayHeader(const Overlay& o) { return o.bands.header && !NoBands(o); }
int FooterHeight(const Overlay& o) { return o.bands.footer.enabled && !NoBands(o)?28:0; }
double SessionProgress();
// The Standings' session progress bar, a row of its own under the header while the session has a known length.
int ProgressHeight(const Overlay& o) { return o.kind==StandingsKind && o.table.progress && SessionProgress()>=0?24:0; }
int TableRowsTop(const Overlay& o) { return 32+ProgressHeight(o)+(o.table.columnHeaders?27:0); }
std::wstring DriverName(const Row& row,const TableSettings& t) {
    auto name=Wide(row.driver.name); const auto first=name.find_first_not_of(L" \t\r\n");
    if(first==std::wstring::npos) return L"—"; name=name.substr(first,name.find_last_not_of(L" \t\r\n")-first+1);
    if(t.nameFormat==0) return name;
    const auto split=name.find_first_of(L" \t"); if(split==std::wstring::npos) return name;
    const auto last=name.find_first_not_of(L" \t",split); if(last==std::wstring::npos) return name;
    const size_t initial=(name[0]>=0xd800 && name[0]<=0xdbff && name.size()>1 && name[1]>=0xdc00 && name[1]<=0xdfff)?2:1;
    return name.substr(0,initial)+(t.nameFormat==1?L". ":L" ")+name.substr(last);
}
// Humans and AI in one field: only there does an AI badge tell them apart; in an AI race everyone else is AI.
bool MixedAiField() {
    bool ai=false,human=false;
    for(const auto& d:app.session.drivers) (d.ai?ai:human)=true;
    return ai && human;
}
std::wstring OverlayStatus(const Row& row,const TableSettings& t) {
    if(row.driver.paceCar) return L"PACE";
    if(row.car.pit) return L"PIT";
    if(row.car.towing) return L"TOW";
    if(t.driverFlags[0] && (row.car.sessionFlags&SessionFlag::Disqualify)) return L"DQ";
    if(t.driverFlags[0] && (row.car.sessionFlags&SessionFlag::Black)) return L"BLACK";
    if(t.driverFlags[2] && (row.car.sessionFlags&SessionFlag::Repair)) return L"REPAIR";
    if(t.driverFlags[1] && (row.car.sessionFlags&SessionFlag::Furled)) return L"SLOW";
    if(row.car.outLap) return L"OUT";
    return row.driver.ai && MixedAiField()?L"AI":L"";
}
// In full, or short in thousands: 2,4K.
std::wstring IRatingText(int rating,bool shortView) {
    if(rating<=0) return L"—";
    if(!shortView) return std::to_wstring(rating);
    auto value=Format(rating/1000.0,1); std::replace(value.begin(),value.end(),L'.',L','); return value+L"K";
}
// driverColumn counts from LicenseColumn; a table's settings select its short views, none gives full values.
std::wstring DriverValue(const Row& row,int driverColumn,const TableSettings* t=nullptr) {
    const int id=LicenseColumn+driverColumn;
    const bool shortView=t && (id==LicenseColumn || id==IRatingColumn) && t->driverShortView[driverColumn];
    switch(id) {
    case LicenseColumn: {
        if(!shortView) return row.driver.license.empty()?L"—":Wide(row.driver.license);
        const auto start=row.driver.license.find_first_of("0123456789");
        if(start==std::string::npos) return L"—";
        const auto end=row.driver.license.find_first_not_of("0123456789.,",start);
        auto value=Wide(row.driver.license.substr(start,end==std::string::npos?end:end-start));
        std::replace(value.begin(),value.end(),L'.',L','); return value;
    }
    case IRatingColumn: return row.driver.ai?L"AI":IRatingText(row.driver.rating,shortView);
    case TiresColumn: { const auto label=TireLabel(row.driver,row.car.tireCompound); return label.empty()?L"—":Wide(label); }
    case PitLapColumn: return row.car.lastPitLap<0?L"—":std::to_wstring(row.car.lastPitLap);
    case PitStopColumn: {
        const double duration=row.car.pit?row.car.pitStationary:row.car.lastPitStationary;
        return duration<0?L"—":EstimateMark()+Format(duration)+L" s";
    }
    default: return row.car.lastPitDuration<0?L"—":Format(row.car.lastPitDuration)+L" s";
    }
}
int ReadInt(const wchar_t* section,const wchar_t* key,int fallback) { return GetPrivateProfileIntW(section,key,fallback,app.config.c_str()); }
bool ReadBool(const wchar_t* section,const wchar_t* key,bool fallback) { return ReadInt(section,key,fallback)!=0; }
// Keeps valid, unique saved IDs; IDs the file does not mention yet go before their default successor.
std::vector<int> ReadOrder(const wchar_t* section,const wchar_t* key,const std::vector<int>& defaults) {
    wchar_t saved[256]{}; GetPrivateProfileStringW(section,key,L"",saved,256,app.config.c_str());
    std::vector<int> order;
    for(wchar_t* token=saved;*token;) {
        wchar_t* end=nullptr; const long id=wcstol(token,&end,10); if(end==token) break;
        if(std::find(defaults.begin(),defaults.end(),id)!=defaults.end() && std::find(order.begin(),order.end(),id)==order.end()) order.push_back(static_cast<int>(id));
        token=end; if(*token==L',') ++token; else if(*token) break;
    }
    for(size_t i=0;i<defaults.size();++i) if(std::find(order.begin(),order.end(),defaults[i])==order.end()) {
        auto next=order.end();
        for(size_t j=i+1;j<defaults.size() && next==order.end();++j) next=std::find(order.begin(),order.end(),defaults[j]);
        order.insert(next,defaults[i]);
    }
    return order;
}
// A saved side of a header or footer; an empty one is stored as 0, so a missing key stays recognizable.
bool ReadSide(const wchar_t* section,const wchar_t* key,std::vector<int>& side) {
    wchar_t saved[512]{}; GetPrivateProfileStringW(section,key,L"",saved,512,app.config.c_str());
    if(!*saved) return false;
    side.clear();
    for(wchar_t* token=saved;*token;) {
        wchar_t* end=nullptr; const long id=wcstol(token,&end,10); if(end==token) break;
        if(id>NoMetric && id<MetricCount && static_cast<int>(side.size())<MaxSideValues) side.push_back(static_cast<int>(id));
        token=end; if(*token==L',') ++token; else if(*token) break;
    }
    return true;
}
Slots ReadSlots(const wchar_t* section,const wchar_t* const keys[2],const wchar_t* const oldKeys[4],const Slots& defaults) {
    Slots slots; const bool left=ReadSide(section,keys[0],slots.left), right=ReadSide(section,keys[1],slots.right);
    if(left || right) return slots;
    slots=defaults;
    // An older file always holds all four values.
    if(ReadInt(section,oldKeys[0],-1)<0) return slots;
    slots={};
    for(int i=0;i<4;++i) if(const int id=std::clamp(ReadInt(section,oldKeys[i],NoMetric),0,MetricCount-1); id!=NoMetric) (i?slots.right:slots.left).push_back(id);
    return slots;
}
int NormalizeScale(int scale) { return ((std::clamp(scale,50,150)+5)/10)*10; }
void ReadTable(const wchar_t* section,int kind,TableSettings& t) {
    t.columnOrder=ReadOrder(section,L"ColumnOrder",DefaultColumns[kind]); StatusAfterDriver(t.columnOrder);
    for(int i=0;i<DriverColumnCount;++i) t.driverColumns[i]=ReadBool(section,DriverColumnKeys[i],false);
    t.driverShortView={ReadBool(section,L"ShortLicenseView",false),ReadBool(section,L"ShortIRatingView",false),ReadBool(section,L"ShortCombinedRatingView",false)};
    for(int i=0;i<ExtraColumnCount;++i) t.extraColumns[i]=ReadBool(section,ExtraColumnKeys[i],false);
    t.classColors=ReadBool(section,L"ShowClassColor",true);
    t.brandLogo=ReadBool(section,L"ShowCarLogo",true); t.brandName=ReadBool(section,L"ShowCarName",true);
    t.gapSigns=ReadBool(section,L"ShowGapSigns",false);
    t.sectorParts=ReadInt(section,L"SectorParts",1)==3?3:1; t.sectorGap=std::clamp(ReadInt(section,L"SectorGap",0),0,2);
    // Older files hold only the session's switch, which then replaced the last lap.
    t.topSpeedSession=ReadBool(section,L"TopSpeedSession",false); t.topSpeedLap=ReadBool(section,L"TopSpeedLap",!t.topSpeedSession);
    t.driverFlags={ReadBool(section,L"ShowBlackFlag",true),ReadBool(section,L"ShowSlowdown",true),ReadBool(section,L"ShowRequiredRepairs",true)};
    t.showPosition=ReadBool(section,L"ShowPosition",true); t.showNumber=ReadBool(section,L"ShowNumber",true); t.showGap=ReadBool(section,L"ShowGap",true);
    t.best=ReadBool(section,L"ShowBestLap",kind==StandingsKind); t.last=ReadBool(section,L"ShowLastLap",kind==StandingsKind);
    t.showDriver=ReadBool(section,L"ShowDriver",true);
    t.teamStatus=ReadBool(section,L"ShowTeamStatus",false);
    // Older layouts gave the visible Team column priority, even with both switches on.
    const bool legacyDriver=ReadBool(section,L"ShowStatus",true) && !(t.teamStatus && t.extraColumns[TeamColumn-BrandColumn]);
    t.showStatus=ReadBool(section,L"ShowDriverStatus",legacyDriver);
    t.nameFormat=std::clamp(ReadInt(section,L"DriverNameFormat",0),0,2);
    t.columnHeaders=ReadBool(section,L"ShowColumnHeaders",false);
    t.interval=ReadBool(section,L"ShowInterval",false);
    t.gapDecimals=std::clamp(ReadInt(section,L"GapDecimals",1),0,3);
    if(kind==RelativeKind) {
        t.rows=RelativeRowCount(ReadInt(section,L"Rows",7));
        t.hidePit=ReadBool(section,L"HideDriversInPit",false);
        t.lapColors=ReadBool(section,L"ShowLapColors",true);
        t.classPositions=ReadBool(section,L"ClassPositions",true);
    } else {
        auto& standings=t.standings;
        standings.separateClasses=ReadBool(section,L"SeparateClasses",true);
        standings.ownClass=ReadBool(section,L"OwnClass",false);
        standings.liveGaps=ReadBool(section,L"LiveGaps",false);
        standings.fallbackByRating=ReadBool(section,L"FallbackByIRating",false);
        standings.leaders=std::clamp(ReadInt(section,L"Leaders",3),0,MaxCars);
        standings.ahead=std::clamp(ReadInt(section,L"Ahead",2),0,MaxCars);
        standings.behind=std::clamp(ReadInt(section,L"Behind",2),0,MaxCars);
        standings.otherClasses=std::clamp(ReadInt(section,L"OtherClasses",3),0,MaxCars);
        t.classHeader={ReadBool(section,L"ClassHeaderCars",true),ReadBool(section,L"ClassHeaderSof",true),ReadBool(section,L"ClassHeaderAverageIRating",true),ReadBool(section,L"ClassHeaderBestLap",false)};
        t.progress=ReadBool(section,L"ShowProgress",true); t.pitExit=ReadBool(section,L"ShowPitExitRow",false);
        t.pitExitAhead=std::clamp(ReadInt(section,L"PitExitAhead",2),0,MaxCars); t.pitExitBehind=std::clamp(ReadInt(section,L"PitExitBehind",2),0,MaxCars);
        t.laps=ReadBool(section,L"ShowLaps",false);
        t.gained=ReadBool(section,L"ShowPositionsGained",false);
    }
}
void CreateOverlayWindow(Overlay& o);
void Fit(Overlay& o,bool recover=false);
void DestroyOverlay(Overlay& o) {
    o.spout.reset(); if(o.window) DestroyWindow(o.window); o.window=nullptr;
    if(o.coverBitmap) { DeleteObject(o.coverBitmap); o.coverBitmap=nullptr; o.coverKey.clear(); }
}
// Adds instance number of a kind after the kind's other instances, without settings or window yet.
Overlay& AddInstance(int kind,int number,int layout=0) {
    if(!layout) layout=app.layout;
    auto next=std::find_if(app.overlays.begin(),app.overlays.end(),[&](const Overlay& o){return o.layout>layout || (o.layout==layout && (o.kind>kind || (o.kind==kind && o.number>number)));});
    auto& o=*app.overlays.emplace(next); o.layout=layout; o.kind=kind; o.number=number;
    return o;
}
// Where an overlay starts; later instances a little below and to the right. The Stream Cover covers the
// middle of the main monitor, so its place follows that monitor's size and scaling and its own size.
POINT DefaultOrigin(const Overlay& o) {
    const int offset=(o.number-1)*30;
    if(o.kind!=StreamCoverKind) return {DefaultPositions[o.kind].x+offset,DefaultPositions[o.kind].y+offset};
    const int factor=static_cast<int>(GetDpiForSystem())*o.place.scale;
    return {(GetSystemMetrics(SM_CXSCREEN)-MulDiv(o.cover.width,factor,9600))/2+offset,(GetSystemMetrics(SM_CYSCREEN)-MulDiv(o.cover.height,factor,9600))/2+offset};
}
void ReadInstance(Overlay& o) {
    const auto section=Section(o); const int kind=o.kind;
    wchar_t displayName[128]{}; GetPrivateProfileStringW(section.c_str(),L"DisplayName",L"",displayName,128,app.config.c_str()); o.customName=CustomName(o,displayName);
    auto& p=o.place; const int offset=(o.number-1)*30; // Later instances start a little below and to the right.
    p.font=ReadFont(section.c_str(),L"Font",-1);
    p.x=ReadInt(section.c_str(),L"X",DefaultPositions[kind].x+offset); p.y=ReadInt(section.c_str(),L"Y",DefaultPositions[kind].y+offset);
    p.scale=NormalizeScale(ReadInt(section.c_str(),L"Scale",100)); p.opacity=std::clamp(ReadInt(section.c_str(),L"Opacity",kind==StreamCoverKind || kind==IndicatorsKind?100:90),40,100);
    const int rate=ReadInt(section.c_str(),L"RefreshHz",DefaultRates[kind]);
    p.rate=*std::find_if(std::begin(OverlayRates),std::end(OverlayRates)-1,[&](int choice){return choice>=rate;});
    p.enabled=ReadBool(section.c_str(),L"Enabled",kind!=TrackMapKind && kind!=SideWarningKind && kind!=RadarKind && kind!=TrafficKind && kind!=AdjustmentsKind && kind!=StreamCoverKind && kind!=LapTimesKind && kind!=IndicatorsKind && kind!=RaceAlertsKind); p.growLeft=ReadBool(section.c_str(),L"GrowLeft",false); p.growUp=ReadBool(section.c_str(),L"GrowUp",false);
    p.lastShows=std::clamp(ReadInt(section.c_str(),L"LastShows",kind==StreamCoverKind?2:1),1,3); // The cover is for OBS.
    p.rounded=ReadBool(section.c_str(),L"RoundedCorners",false);
    p.spout=ReadBool(section.c_str(),L"SpoutOutput",false);
    wchar_t mode[32]{},overrideMode[32]{};
    GetPrivateProfileStringW(section.c_str(),L"SpoutAlphaMode",L"premultiplied",mode,32,app.config.c_str());
    if(GetEnvironmentVariableW(L"RACEMATE_SPOUT_ALPHA",overrideMode,32)) wcscpy_s(mode,overrideMode);
    p.spoutPremultiplied=_wcsicmp(mode,L"straight")!=0;
    p.backgroundOnly=kind!=IndicatorsKind && ReadBool(section.c_str(),L"BackgroundOpacityOnly",false);
    const Bands defaults=DefaultBands(kind); auto& b=o.bands;
    b.header=ReadBool(section.c_str(),L"ShowHeader",kind==PitLimiterKind?ReadBool(L"General",L"ShowTitleBar",false):defaults.header); b.headerMetrics=ReadSlots(section.c_str(),HeaderKeys,OldHeaderKeys,defaults.headerMetrics);
    b.footer.enabled=ReadBool(section.c_str(),L"ShowFooter",defaults.footer.enabled); b.footer.metrics=ReadSlots(section.c_str(),FooterKeys,OldFooterKeys,defaults.footer.metrics);
    if(IsTable(kind)) ReadTable(section.c_str(),kind,o.table);
    if(kind==RelativeKind || kind==RaceAlertsKind) for(int i=0;i<AlertCount;++i) {
        if(!SupportsRaceAlert(kind,i)) { o.alerts[i]=false; continue; }
        const bool fallback=kind!=RelativeKind || ReadBool(L"General",AlertKeys[i],true);
        o.alerts[i]=ReadBool(section.c_str(),AlertKeys[i],fallback);
    }
    for(int i=0;i<FuelModuleCount;++i) o.fuel.display[i]=ReadBool(section.c_str(),FuelModules[i].key,FuelModules[i].on);
    for(int i=0;i<FuelMetricCount;++i) o.fuel.figures[i]=ReadBool(section.c_str(),FuelFigures[i].key,FuelFigures[i].on);
    o.fuel.strip=ReadInt(section.c_str(),L"Layout",0)==1;
    if(kind==FuelKind) o.fuel.order=ReadOrder(section.c_str(),L"ModuleOrder",FuelOrder);
    if(kind==WeatherKind) o.weather.order=ReadOrder(section.c_str(),L"ModuleOrder",WeatherOrder);
    for(int i=0;i<WeatherModuleCount;++i) o.weather.display[i]=ReadBool(section.c_str(),WeatherModules[i].key,WeatherModules[i].on);
    o.weather.strip=o.fuel.strip;
    if(kind==TrafficKind) {
        auto& t=o.traffic; t.gap=TrafficGap(ReadInt(section.c_str(),L"GapSeconds",3)); t.cars=std::clamp(ReadInt(section.c_str(),L"Cars",1),1,3);
        t.fasterOnly=ReadBool(section.c_str(),L"FasterClassesOnly",true); t.background=ReadBool(section.c_str(),L"ShowBackground",false);
    }
    if(kind==IndicatorsKind) {
        auto& i=o.indicators;
        i.abs=ReadBool(section.c_str(),L"ShowABS",true); i.slip=ReadBool(section.c_str(),L"ShowSlip",true);
        i.always=ReadBool(section.c_str(),L"AlwaysVisible",false); i.vertical=ReadBool(section.c_str(),L"Vertical",false);
        i.background=ReadBool(section.c_str(),L"ShowBackground",false);
        i.inactive=std::clamp(ReadInt(section.c_str(),L"InactiveOpacity",15),0,100);
        i.holdMs=std::clamp(ReadInt(section.c_str(),L"HoldMs",150),0,500);
        const int sensitivity=ReadInt(section.c_str(),L"WheelspinSensitivity",SpinNormal);
        i.sensitivity=sensitivity>=SpinLow && sensitivity<=SpinCustom?sensitivity:SpinNormal;
        i.customSpin=std::clamp(ReadInt(section.c_str(),L"CustomWheelspinPct",NormalSpinPct),MinSpinPct,MaxSpinPct);
        constexpr int last=static_cast<int>(std::size(IndicatorColors))-1;
        i.absColor=std::clamp(ReadInt(section.c_str(),L"ABSColor",0),0,last);
        i.slipColor=std::clamp(ReadInt(section.c_str(),L"SlipColor",1),0,last);
    }
    if(kind==AdjustmentsKind) {
        auto& a=o.adjust; a.tenths=std::clamp(ReadInt(section.c_str(),L"ShowTenths",30),10,100);
        const int replace=ReadInt(section.c_str(),L"InPlaceOf",-1);
        a.replace=std::find(std::begin(AdjustmentTargets),std::end(AdjustmentTargets),replace)!=std::end(AdjustmentTargets)?replace:-1;
        a.was=ReadBool(section.c_str(),L"ShowPrevious",false); a.timer=ReadBool(section.c_str(),L"ShowTimer",false);
        for(int g=0;g<static_cast<int>(a.groups.size());++g) a.groups[g]=ReadBool(section.c_str(),(L"Group"+std::to_wstring(g)).c_str(),true);
    }
    if(kind==LapTimesKind) {
        auto& l=o.lapTimes; l.laps=std::clamp(ReadInt(section.c_str(),L"Laps",10),3,LapTimes::Size);
        l.gap=ReadBool(section.c_str(),L"ShowGap",true); l.stint=ReadBool(section.c_str(),L"ShowStintAverage",true); l.best=ReadBool(section.c_str(),L"ShowBest",true);
        l.showReference=ReadBool(section.c_str(),L"ShowReference",true);
        l.columnHeaders=ReadBool(section.c_str(),L"ShowColumnHeaders",false);
        l.sectors=std::clamp(ReadInt(section.c_str(),L"Sectors",SectorsOff),0,static_cast<int>(SectorTimesAndGaps)); l.reference=std::clamp(ReadInt(section.c_str(),L"Reference",ReferenceOwnBest),0,ReferenceCount-1);
    }
    if(kind==StreamCoverKind) {
        auto& c=o.cover; wchar_t image[MAX_PATH]{}; GetPrivateProfileStringW(section.c_str(),L"Picture",L"",image,MAX_PATH,app.config.c_str()); c.image=image;
        c.width=std::clamp(ReadInt(section.c_str(),L"Width",1220),CoverMinWidth,CoverMaxWidth); c.height=std::clamp(ReadInt(section.c_str(),L"Height",630),CoverMinHeight,CoverMaxHeight);
        c.fit=ReadBool(section.c_str(),L"FitPicture",false);
        const POINT middle=DefaultOrigin(o); p.x=ReadInt(section.c_str(),L"X",middle.x); p.y=ReadInt(section.c_str(),L"Y",middle.y);
    }
    if(kind==RadarKind) {
        auto& r=o.radar; r.background=ReadBool(section.c_str(),L"ShowBackground",true); r.always=ReadBool(section.c_str(),L"AlwaysWhileDriving",false);
        r.distances=ReadBool(section.c_str(),L"ShowDistances",true); r.range=RadarRange(ReadInt(section.c_str(),L"Range",20));
    }
    if(kind==SideWarningKind) {
        o.sideCar=ReadBool(section.c_str(),L"ShowCarPosition",true);
        o.sideApart=SideApart(ReadInt(section.c_str(),L"BarsApart",100));
        // Old OBS scenes reference the original default name, even if output is temporarily off.
        const bool usedDefaultSender=!displayName[0] && (p.spout || (p.lastShows&2));
        o.legacySideSender=ReadBool(section.c_str(),L"LegacySpoutName",usedDefaultSender);
    }
    if(kind==PitLimiterKind) { o.setupChanges=ReadBool(section.c_str(),L"ShowSetupChanges",true); o.pitStrip=ReadBool(section.c_str(),L"ShowPitLaneProgress",true); o.pitSeconds=ReadBool(section.c_str(),L"CountdownInSeconds",false); }
    if(kind==TrackMapKind) {
        o.map.reduceLabels=ReadBool(section.c_str(),L"ReduceLabels",true);
        o.map.numbers=ReadBool(section.c_str(),L"ShowCarNumbers",true); o.map.ownClass=ReadBool(section.c_str(),L"OwnClass",false);
        o.map.markerText=std::clamp(ReadInt(section.c_str(),L"MarkerText",0),0,2); o.map.whiteTrack=ReadBool(section.c_str(),L"WhiteTrack",true);
        o.map.surroundings=ReadBool(section.c_str(),L"ShowMapBackground",false); o.map.allConfigs=ReadBool(section.c_str(),L"ShowAllConfigs",false);
        o.map.northUp=ReadBool(section.c_str(),L"NorthUp",false);
        o.map.sectors=ReadBool(section.c_str(),L"ShowSectors",false);
        // Older versions kept one mini-sector choice for every map in General.
        o.map.sectorParts=ReadInt(section.c_str(),L"SectorParts",ReadInt(L"General",L"SectorParts",1))==3?3:1;
        o.map.sectorMarks=ReadBool(section.c_str(),L"ShowSectorMarks",true); o.map.sectorLabels=ReadBool(section.c_str(),L"ShowSectorLabels",true);
        o.map.pit=ReadBool(section.c_str(),L"ShowPitCars",true); o.map.details=ReadBool(section.c_str(),L"ShowMapDetails",false);
        o.map.background=ReadBool(section.c_str(),L"ShowBackground",true); o.map.pitLane=ReadBool(section.c_str(),L"ShowPitLane",true);
        o.map.startFinish=ReadBool(section.c_str(),L"ShowStartFinish",true); o.map.directionArrow=ReadBool(section.c_str(),L"ShowDirectionArrow",false);
        o.map.cornerNumbers=ReadBool(section.c_str(),L"ShowCornerNumbers",false); o.map.cornerNames=ReadBool(section.c_str(),L"ShowCornerNames",false);
        o.map.labelContrast=ReadBool(section.c_str(),L"CornerLabelContrast",true); o.map.pitExit=ReadBool(section.c_str(),L"ShowPitExit",true);
        o.map.layout=std::clamp(ReadInt(section.c_str(),L"MapLayout",MapLayout),0,static_cast<int>(LineLayout));
        o.map.labelScale=((std::clamp(ReadInt(section.c_str(),L"CornerLabelScale",100),75,200)+12)/25)*25;
    }
}
void LoadLayouts() {
    app.layouts.clear();
    const bool explicitlyEmpty=ReadInt(L"Layouts",L"Count",-1)==0;
    wchar_t order[512]{}; GetPrivateProfileStringW(L"Layouts",L"Order",explicitlyEmpty?L"":L"1",order,512,app.config.c_str());
    if(explicitlyEmpty) order[0]=0;
    for(wchar_t* token=order;*token;) {
        wchar_t* end=nullptr; const long id=wcstol(token,&end,10); if(end==token) break;
        if(id>=1 && id<=999 && std::none_of(app.layouts.begin(),app.layouts.end(),[&](const Layout& l){return l.id==id;})) {
            const auto section=L"Layout "+std::to_wstring(id); wchar_t name[128]{};
            GetPrivateProfileStringW(section.c_str(),L"Name",id==1?L"Default":section.c_str(),name,128,app.config.c_str());
            app.layouts.push_back({static_cast<int>(id),name,std::clamp(ReadInt(section.c_str(),L"Condition",AlwaysCondition),0,ConditionCount-1),
                std::clamp(ReadInt(section.c_str(),L"Session",AnySession),0,SessionConditionCount-1)});
        }
        token=end; if(*token==L',') ++token; else if(*token) break;
    }
    app.layout=ReadInt(L"Layouts",L"Active",1);
    if(!ActiveLayout()) app.layout=app.layouts.empty()?0:app.layouts.front().id;
    app.activeLayouts.clear();
    const int situation=app.frame.connected?CurrentSituation(app.frame):-1;
    const int session=app.frame.connected?SessionKind(app.session.type):-1;
    for(const auto& layout:app.layouts) if(LayoutApplies(layout,situation,session)) app.activeLayouts.push_back(layout.id);
}
// The active layout's overlays: instances added or dropped to its counts, then its settings.
void LoadOverlays() {
    // Each kind's section counts its instances, none when all were removed.
    for(auto it=app.overlays.begin();it!=app.overlays.end();) {
        if(std::none_of(app.layouts.begin(),app.layouts.end(),[&](const Layout& l){return l.id==it->layout;})) { DestroyOverlay(*it); it=app.overlays.erase(it); } else ++it;
    }
    for(const auto& layout:app.layouts) for(int kind=0;kind<OverlayCount;++kind) {
        const int count=std::clamp(ReadInt(KindSection(kind,layout.id).c_str(),L"Instances",1),0,99);
        for(int number=1;number<=count;++number)
            if(std::none_of(app.overlays.begin(),app.overlays.end(),[&](const Overlay& o){return o.layout==layout.id && o.kind==kind && o.number==number;})) AddInstance(kind,number,layout.id);
        for(auto it=app.overlays.begin();it!=app.overlays.end();) {
            if(it->layout==layout.id && it->kind==kind && it->number>count) { DestroyOverlay(*it); it=app.overlays.erase(it); } else ++it;
        }
    }
    for(auto& o:app.overlays) {
        ReadInstance(o);
        if(!LayoutRunning(o.layout) && !LayoutPreviewing(o.layout)) DestroyOverlay(o);
        else if(app.overlayClass) { if(!o.window) CreateOverlayWindow(o); else o.due=0; }
    }
}
// The keys of a section as GetPrivateProfileSection lists them ("key=value", each ended by a zero), remembered as written.
void RememberSection(const std::wstring& section,const wchar_t* lines,size_t length) {
    for(const wchar_t* line=lines;line<lines+length && *line;line+=wcslen(line)+1) {
        const wchar_t* equals=wcschr(line,L'='); if(!equals || equals==line) continue;
        app.savedSettings[section+L"\n"+std::wstring(line,equals)]=equals+1;
    }
}
// What the file holds, so the first Save() after loading writes only what changed: each key written costs a
// rewrite of the whole file, and all of them took seconds, with the window blocked.
void RememberSavedSettings() {
    app.savedSettings.clear();
    std::vector<wchar_t> names(4096);
    for(DWORD length;(length=GetPrivateProfileSectionNamesW(names.data(),static_cast<DWORD>(names.size()),app.config.c_str()))>=names.size()-2 && names.size()<(1u<<22);) names.resize(names.size()*4);
    std::vector<wchar_t> lines(16384);
    for(const wchar_t* section=names.data();*section;section+=wcslen(section)+1) {
        DWORD length=0;
        while((length=GetPrivateProfileSectionW(section,lines.data(),static_cast<DWORD>(lines.size()),app.config.c_str()))>=lines.size()-2 && lines.size()<(1u<<22)) lines.resize(lines.size()*4);
        RememberSection(section,lines.data(),length);
    }
}
// One setting, written only when the file holds another value. Every write to settings.ini goes through here,
// so what is remembered stays what the file holds.
bool WriteSetting(const wchar_t* section,const wchar_t* key,const std::wstring& value) {
    const auto id=std::wstring(section)+L"\n"+key;
    if(const auto saved=app.savedSettings.find(id); saved!=app.savedSettings.end() && saved->second==value) return true;
    ++app.settingsWrites;
    if(!WritePrivateProfileStringW(section,key,value.c_str(),app.config.c_str())) return false;
    app.savedSettings[id]=value; return true;
}
void Load() {
    wchar_t alphaOverride[32]{};
    GetEnvironmentVariableW(L"RACEMATE_SPOUT_ALPHA",alphaOverride,32);
    spoutPremultiplied=_wcsicmp(alphaOverride,L"straight")!=0;
    RememberSavedSettings();
    app.defaultFont=ReadFont(L"General",L"DefaultOverlayFont",0);
    LoadLayouts(); LoadOverlays();
    app.showTitleBar=ReadBool(L"General",L"ShowTitleBar",false);
    app.checkUpdates=ReadBool(L"General",L"CheckForUpdates",true);
    app.traceGaps=ReadBool(L"General",L"TraceGaps",false);
    app.markEstimates=ReadBool(L"General",L"MarkEstimates",false);
    app.alternateRows=ReadBool(L"General",L"AlternateRows",true); app.rowContrast=std::clamp(ReadInt(L"General",L"AlternateRowContrast",100),RowContrastMin,RowContrastMax);
    app.snapToGrid=ReadBool(L"General",L"SnapToGrid",true); app.snapToOverlays=ReadBool(L"General",L"SnapToOverlays",true);
    app.gridSize=std::clamp(ReadInt(L"General",L"GridSize",10),2,100);
    app.opponentFuelExtraLaps=std::clamp(ReadInt(L"General",L"OpponentFuelExtraLaps",3),0,10);
    // Litres in half litres, laps whole; earlier values in between are rounded.
    app.reserveInLaps=ReadBool(L"General",L"FuelReserveInLaps",false); const int reserve=ReadInt(L"General",L"FuelReserveTenths",0);
    app.reserveTenths=app.reserveInLaps?std::clamp(static_cast<int>(std::lround(reserve/10.0))*10,ReserveMinLaps*10,ReserveMaxLaps*10):std::clamp(static_cast<int>(std::lround(reserve/5.0))*5,ReserveMinTenths,ReserveMaxTenths);
    app.fuelBasis=std::clamp(ReadInt(L"General",L"FuelBasis",BasisAverage10),0,static_cast<int>(BasisManual));
    app.manualBurnHundredths=std::clamp(ReadInt(L"General",L"ManualConsumption",300),ManualBurnMin,ManualBurnMax);
    app.startWithWindows=ReadBool(L"General",L"StartWithWindows",false);
    app.startMinimized=ReadBool(L"General",L"StartMinimized",false);
    app.theme=std::clamp(ReadInt(L"General",L"Theme",0),0,2);
    app.windowRect={ReadInt(L"General",L"WindowLeft",0),ReadInt(L"General",L"WindowTop",0),ReadInt(L"General",L"WindowRight",0),ReadInt(L"General",L"WindowBottom",0)};
    app.windowMaximized=ReadBool(L"General",L"WindowMaximized",false);
    for(int i=0;i<HotkeyCount;++i) { const WORD hotkey=static_cast<WORD>(ReadInt(L"Hotkeys",HotkeyKeys[i],DefaultHotkeys[i])); app.hotkeys[i]=LOBYTE(hotkey)?hotkey:0; }
    // A button as "vendor:product:button:name", the numbers in hexadecimal and decimal.
    for(int i=0;i<HotkeyCount;++i) {
        wchar_t text[200]{}; GetPrivateProfileStringW(L"Hotkeys",(std::wstring(HotkeyKeys[i])+L"Button").c_str(),L"",text,200,app.config.c_str());
        JoyButton b; unsigned vendor=0,product=0,button=0; int used=0;
        if(swscanf_s(text,L"%x:%x:%u:%n",&vendor,&product,&button,&used)==3 && button && button<=0xffff) {
            b.vendor=static_cast<unsigned short>(vendor); b.product=static_cast<unsigned short>(product); b.button=static_cast<unsigned short>(button);
            if(used) b.name=text+used;
        }
        app.joyButtons[i]=b;
    }
}
// Each WritePrivateProfileString call rewrites the file; all keys take seconds, so only keys whose value
// differs from the file go out. A missing file gets all.
void Save() {
    bool success=true;
    if(GetFileAttributesW(app.config.c_str())==INVALID_FILE_ATTRIBUTES) app.savedSettings.clear();
    auto write=[&](const wchar_t* section,const wchar_t* key,const std::wstring& value) { if(!WriteSetting(section,key,value)) success=false; };
    auto number=[&](const wchar_t* section,const wchar_t* key,int value) { write(section,key,std::to_wstring(value)); };
    auto order=[&](const wchar_t* section,const wchar_t* key,const std::vector<int>& ids) {
        std::wstring text; for(int id:ids) { if(!text.empty()) text+=L","; text+=std::to_wstring(id); } write(section,key,text);
    };
    {
        std::wstring ids; for(const auto& l:app.layouts) ids+=(ids.empty()?L"":L",")+std::to_wstring(l.id);
        write(L"Layouts",L"Order",ids); number(L"Layouts",L"Count",static_cast<int>(app.layouts.size())); number(L"Layouts",L"Active",app.layout);
        for(const auto& l:app.layouts) { const auto section=L"Layout "+std::to_wstring(l.id); write(section.c_str(),L"Name",l.name); number(section.c_str(),L"Condition",l.condition); number(section.c_str(),L"Session",l.session); }
    }
    for(const auto& layout:app.layouts) for(int kind=0;kind<OverlayCount;++kind) number(KindSection(kind,layout.id).c_str(),L"Instances",InstanceCount(kind,layout.id));
    for(const auto& o:app.overlays) {
        const auto name=Section(o); const auto* section=name.c_str(); const auto& p=o.place;
        write(section,L"DisplayName",o.customName);
        if(o.kind==RelativeKind || o.kind==RaceAlertsKind)
            for(int i=0;i<AlertCount;++i) if(SupportsRaceAlert(o.kind,i)) number(section,AlertKeys[i],o.alerts[i]);
        write(section,L"Font",p.font<0?L"Default":overlayFonts->faces[p.font].name);
        number(section,L"BackgroundOpacityOnly",p.backgroundOnly);
        write(section,L"SpoutAlphaMode",p.spoutPremultiplied?L"premultiplied":L"straight");
        number(section,L"X",p.x); number(section,L"Y",p.y); number(section,L"Scale",p.scale); number(section,L"Opacity",p.opacity);
        number(section,L"RefreshHz",p.rate); number(section,L"Enabled",p.enabled); number(section,L"GrowLeft",p.growLeft); number(section,L"GrowUp",p.growUp); number(section,L"RoundedCorners",p.rounded); number(section,L"SpoutOutput",p.spout); number(section,L"LastShows",p.lastShows);
        {
            const auto& b=o.bands; number(section,L"ShowHeader",b.header); number(section,L"ShowFooter",b.footer.enabled);
            auto side=[&](const wchar_t* key,const std::vector<int>& ids) { if(ids.empty()) number(section,key,NoMetric); else order(section,key,ids); };
            side(HeaderKeys[0],b.headerMetrics.left); side(HeaderKeys[1],b.headerMetrics.right);
            side(FooterKeys[0],b.footer.metrics.left); side(FooterKeys[1],b.footer.metrics.right);
        }
        if(IsTable(o.kind)) {
            const auto& t=o.table;
            order(section,L"ColumnOrder",t.columnOrder);
            for(int i=0;i<DriverColumnCount;++i) number(section,DriverColumnKeys[i],t.driverColumns[i]);
            number(section,L"ShortLicenseView",t.driverShortView[0]); number(section,L"ShortIRatingView",t.driverShortView[1]); number(section,L"ShortCombinedRatingView",t.driverShortView[2]);
            for(int i=0;i<ExtraColumnCount;++i) number(section,ExtraColumnKeys[i],t.extraColumns[i]);
            number(section,L"ShowClassColor",t.classColors); number(section,L"ShowCarLogo",t.brandLogo); number(section,L"ShowCarName",t.brandName);
            number(section,L"ShowBlackFlag",t.driverFlags[0]); number(section,L"ShowSlowdown",t.driverFlags[1]); number(section,L"ShowRequiredRepairs",t.driverFlags[2]);
            number(section,L"ShowPosition",t.showPosition); number(section,L"ShowNumber",t.showNumber); number(section,L"ShowGap",t.showGap);
            number(section,L"ShowBestLap",t.best); number(section,L"ShowLastLap",t.last);
            number(section,L"ShowDriver",t.showDriver); number(section,L"ShowDriverStatus",t.showStatus); number(section,L"ShowTeamStatus",t.teamStatus); number(section,L"DriverNameFormat",t.nameFormat);
            number(section,L"ShowColumnHeaders",t.columnHeaders); number(section,L"ShowGapSigns",t.gapSigns); number(section,L"SectorParts",t.sectorParts); number(section,L"SectorGap",t.sectorGap); number(section,L"TopSpeedLap",t.topSpeedLap); number(section,L"TopSpeedSession",t.topSpeedSession);
            number(section,L"ShowInterval",t.interval); number(section,L"GapDecimals",t.gapDecimals);
            if(o.kind==RelativeKind) {
                number(section,L"Rows",t.rows); number(section,L"HideDriversInPit",t.hidePit);
                number(section,L"ShowLapColors",t.lapColors);
                number(section,L"ClassPositions",t.classPositions);
            } else {
                const auto& standings=t.standings;
                number(section,L"SeparateClasses",standings.separateClasses); number(section,L"OwnClass",standings.ownClass);
                number(section,L"LiveGaps",standings.liveGaps); number(section,L"FallbackByIRating",standings.fallbackByRating);
                number(section,L"Leaders",standings.leaders); number(section,L"Ahead",standings.ahead); number(section,L"Behind",standings.behind);
                number(section,L"OtherClasses",standings.otherClasses);
                number(section,L"ClassHeaderCars",t.classHeader[0]); number(section,L"ClassHeaderSof",t.classHeader[1]);
                number(section,L"ClassHeaderAverageIRating",t.classHeader[2]); number(section,L"ClassHeaderBestLap",t.classHeader[3]);
                number(section,L"ShowProgress",t.progress); number(section,L"ShowPitExitRow",t.pitExit);
                number(section,L"PitExitAhead",t.pitExitAhead); number(section,L"PitExitBehind",t.pitExitBehind); number(section,L"ShowLaps",t.laps); number(section,L"ShowPositionsGained",t.gained);
            }
        }
        if(o.kind==FuelKind) {
            for(int i=0;i<FuelModuleCount;++i) number(section,FuelModules[i].key,o.fuel.display[i]);
            for(int i=0;i<FuelMetricCount;++i) number(section,FuelFigures[i].key,o.fuel.figures[i]);
            number(section,L"Layout",o.fuel.strip); order(section,L"ModuleOrder",o.fuel.order);
        }
        if(o.kind==WeatherKind) {
            for(int i=0;i<WeatherModuleCount;++i) number(section,WeatherModules[i].key,o.weather.display[i]);
            number(section,L"Layout",o.weather.strip); order(section,L"ModuleOrder",o.weather.order);
        }
        if(o.kind==TrafficKind) { const auto& t=o.traffic; number(section,L"GapSeconds",t.gap); number(section,L"Cars",t.cars); number(section,L"FasterClassesOnly",t.fasterOnly); number(section,L"ShowBackground",t.background); }
        if(o.kind==IndicatorsKind) {
            const auto& i=o.indicators;
            number(section,L"ShowABS",i.abs); number(section,L"ShowSlip",i.slip); number(section,L"AlwaysVisible",i.always);
            number(section,L"Vertical",i.vertical); number(section,L"ShowBackground",i.background);
            number(section,L"InactiveOpacity",i.inactive); number(section,L"HoldMs",i.holdMs);
            number(section,L"WheelspinSensitivity",i.sensitivity); number(section,L"CustomWheelspinPct",i.customSpin);
            number(section,L"ABSColor",i.absColor); number(section,L"SlipColor",i.slipColor);
        }
        if(o.kind==AdjustmentsKind) {
            const auto& a=o.adjust; number(section,L"ShowTenths",a.tenths); number(section,L"InPlaceOf",a.replace); number(section,L"ShowPrevious",a.was); number(section,L"ShowTimer",a.timer);
            for(int g=0;g<static_cast<int>(a.groups.size());++g) number(section,(L"Group"+std::to_wstring(g)).c_str(),a.groups[g]);
        }
        if(o.kind==LapTimesKind) {
            const auto& l=o.lapTimes; number(section,L"Laps",l.laps); number(section,L"ShowGap",l.gap);
            number(section,L"ShowStintAverage",l.stint); number(section,L"ShowBest",l.best);
            number(section,L"Sectors",l.sectors); number(section,L"Reference",l.reference);
            number(section,L"ShowReference",l.showReference); number(section,L"ShowColumnHeaders",l.columnHeaders);
        }
        if(o.kind==StreamCoverKind) { const auto& c=o.cover; write(section,L"Picture",c.image); number(section,L"Width",c.width); number(section,L"Height",c.height); number(section,L"FitPicture",c.fit); }
        if(o.kind==RadarKind) { const auto& r=o.radar; number(section,L"ShowBackground",r.background); number(section,L"AlwaysWhileDriving",r.always); number(section,L"ShowDistances",r.distances); number(section,L"Range",r.range); }
        if(o.kind==SideWarningKind) {
            number(section,L"ShowCarPosition",o.sideCar); number(section,L"BarsApart",o.sideApart);
            number(section,L"LegacySpoutName",o.legacySideSender);
        }
        if(o.kind==PitLimiterKind) { number(section,L"ShowSetupChanges",o.setupChanges); number(section,L"ShowPitLaneProgress",o.pitStrip); number(section,L"CountdownInSeconds",o.pitSeconds); }
        if(o.kind==TrackMapKind) {
            number(section,L"ReduceLabels",o.map.reduceLabels);
            number(section,L"ShowCarNumbers",o.map.numbers); number(section,L"OwnClass",o.map.ownClass); number(section,L"MarkerText",o.map.markerText); number(section,L"WhiteTrack",o.map.whiteTrack);
            number(section,L"ShowMapBackground",o.map.surroundings); number(section,L"ShowAllConfigs",o.map.allConfigs); number(section,L"NorthUp",o.map.northUp);
            number(section,L"ShowSectors",o.map.sectors); number(section,L"SectorParts",o.map.sectorParts);
            number(section,L"ShowSectorMarks",o.map.sectorMarks); number(section,L"ShowSectorLabels",o.map.sectorLabels);
            number(section,L"ShowPitCars",o.map.pit); number(section,L"ShowMapDetails",o.map.details);
            number(section,L"ShowBackground",o.map.background); number(section,L"ShowPitLane",o.map.pitLane); number(section,L"ShowStartFinish",o.map.startFinish); number(section,L"ShowDirectionArrow",o.map.directionArrow);
            number(section,L"ShowCornerNumbers",o.map.cornerNumbers); number(section,L"ShowCornerNames",o.map.cornerNames);
            number(section,L"CornerLabelContrast",o.map.labelContrast); number(section,L"CornerLabelScale",o.map.labelScale); number(section,L"ShowPitExit",o.map.pitExit); number(section,L"MapLayout",o.map.layout);
        }
    }
    number(L"General",L"ShowTitleBar",app.showTitleBar);
    write(L"General",L"DefaultOverlayFont",overlayFonts->faces[app.defaultFont].name);
    number(L"General",L"OpponentFuelExtraLaps",app.opponentFuelExtraLaps);
    number(L"General",L"FuelReserveTenths",app.reserveTenths); number(L"General",L"FuelReserveInLaps",app.reserveInLaps);
    number(L"General",L"FuelBasis",app.fuelBasis); number(L"General",L"ManualConsumption",app.manualBurnHundredths);
    number(L"General",L"StartWithWindows",app.startWithWindows); number(L"General",L"StartMinimized",app.startMinimized); number(L"General",L"Theme",app.theme); number(L"General",L"CheckForUpdates",app.checkUpdates);
    number(L"General",L"TraceGaps",app.traceGaps);
    number(L"General",L"MarkEstimates",app.markEstimates);
    number(L"General",L"AlternateRows",app.alternateRows); number(L"General",L"AlternateRowContrast",app.rowContrast);
    number(L"General",L"SnapToGrid",app.snapToGrid); number(L"General",L"SnapToOverlays",app.snapToOverlays); number(L"General",L"GridSize",app.gridSize);
    if(app.windowRect.right>app.windowRect.left) {
        number(L"General",L"WindowLeft",app.windowRect.left); number(L"General",L"WindowTop",app.windowRect.top);
        number(L"General",L"WindowRight",app.windowRect.right); number(L"General",L"WindowBottom",app.windowRect.bottom);
        number(L"General",L"WindowMaximized",app.windowMaximized);
    }
    for(int i=0;i<HotkeyCount;++i) number(L"Hotkeys",HotkeyKeys[i],app.hotkeys[i]);
    for(int i=0;i<HotkeyCount;++i) {
        const auto& b=app.joyButtons[i]; wchar_t text[32]{};
        if(b.button) swprintf_s(text,L"%04X:%04X:%u:",b.vendor,b.product,static_cast<unsigned>(b.button));
        write(L"Hotkeys",(std::wstring(HotkeyKeys[i])+L"Button").c_str(),b.button?text+b.name:std::wstring());
    }
    if(!success && !app.settingsError) { app.settingsError=true; MessageBoxW(app.main,L"Could not save settings. Please check write access to the RaceMate configuration folder.",L"RaceMate",MB_OK|MB_ICONWARNING); }
}
// Deletes a settings section, and what Save() remembers of it so it is written again when needed.
void DeleteSection(const std::wstring& section) {
    WritePrivateProfileStringW(section.c_str(),nullptr,nullptr,app.config.c_str());
    std::erase_if(app.savedSettings,[&](const auto& item){ return item.first.starts_with(section+L"\n"); });
}
// Removes an added instance with its settings section; the first instance of a kind stays.
void RemoveInstance(Overlay& o) {
    DeleteSection(Section(o));
    // Later instances move up a number, so their sections are written again under the new names.
    const int layout=o.layout, kind=o.kind, number=o.number;
    DestroyOverlay(o); app.overlays.remove_if([&](const Overlay& other){return &other==&o;});
    for(auto& other:app.overlays) if(other.layout==layout && other.kind==kind && other.number>number) {
        DeleteSection(Section(other));
        --other.number;
        other.spout.reset();
    }
    Save();
}
UINT HotkeyModifiers(WORD hotkey) {
    const BYTE flags=HIBYTE(hotkey); UINT modifiers=MOD_NOREPEAT;
    if(flags&HOTKEYF_CONTROL) modifiers|=MOD_CONTROL;
    if(flags&HOTKEYF_ALT) modifiers|=MOD_ALT;
    if(flags&HOTKEYF_SHIFT) modifiers|=MOD_SHIFT;
    return modifiers;
}
void UnregisterHotkeys() { for(int i=0;i<HotkeyCount;++i) UnregisterHotKey(app.main,i+1); }
void ListenToButtons();
// Records shortcuts that another application (or a duplicate assignment) already owns.
void RegisterHotkeys() {
    if(!app.hotkeysEnabled) return;
    UnregisterHotkeys(); app.hotkeyError.clear();
    for(int i=0;i<HotkeyCount;++i) {
        const WORD hotkey=app.hotkeys[i];
        if(LOBYTE(hotkey) && !RegisterHotKey(app.main,i+1,HotkeyModifiers(hotkey),LOBYTE(hotkey)))
            app.hotkeyError+=(app.hotkeyError.empty()?L"":L", ")+std::wstring(HotkeyKeys[i]);
    }
}
// Derived data is cached per model version, so nothing is computed for overlays or footers that are not shown.
void InvalidateModel() { ++app.modelVersion; }
// The preview's race at Lime Rock Park: GT3 laps of about 53 s, the leader's and your pace.
constexpr double PreviewLeaderPace=53.3, PreviewOwnPace=53.7;
FuelPlan PreviewPlan() {
    // You finish on lap 20: the laps to go follow your place on the lap.
    FuelPlan p; p.samples=12; p.stintStartLap=4; p.lapsToFinish=std::max(0.0,20-(app.frame.lapCompleted+app.frame.lapPct));
    auto& race=p.prediction; race.status=PredictionStatus::Racing; race.leader=0; race.leaderPace=PreviewLeaderPace; race.ownPace=PreviewOwnPace;
    // The leader at 7.5 laps with 630 s left: 11.8 laps to go, the final lap starting 17 s before the clock runs out.
    auto& finish=race.finish; finish.valid=true; finish.winner=0; finish.leaderTotalDistance=19+17/race.leaderPace; finish.leaderDistance=finish.leaderTotalDistance-7.5; finish.finalLapTimeLeft=17;
    finish.ownDistance=p.lapsToFinish; finish.leaderLaps=finish.ownLaps=20;
    // The last value is the qualifying maximum, from four counted qualifying laps.
    const double burns[]={3.09,3.12,3.10,3.21,2.98,3.11,3.13,3.24}; const int counts[]={1,10,5,12,12,12,3,4};
    static_assert(std::size(burns)==FuelMetricCount && std::size(counts)==FuelMetricCount);
    for(int i=0;i<FuelMetricCount;++i) p.estimates[i]={burns[i],std::max(0.0,finish.ownDistance*burns[i]-app.frame.fuel),counts[i]};
    // Whole laps so far, one of them under caution.
    const double laps[]={3.06,3.11,3.02,3.09,3.10,3.12,3.04,3.12,3.07,3.09};
    p.historyCount=std::clamp(app.frame.lapCompleted,0,10);
    for(int i=0;i<p.historyCount;++i) { const bool caution=i==p.historyCount-3; p.history[i]={app.frame.lapCompleted-p.historyCount+1+i,laps[10-p.historyCount+i]-(caution?.7:0),!caution,caution}; }
    return p;
}
// The reserve in litres, or in laps at a consumption; the other unit needs a consumption, without one nothing.
double ReserveLitres(double burn) { const double amount=app.reserveTenths/10.0; return app.reserveInLaps?(burn>0?amount*burn:0):amount; }
double ReserveLaps(double burn) { const double amount=app.reserveTenths/10.0; return app.reserveInLaps?amount:(burn>0?amount/burn:0); }
std::wstring ReserveText() {
    const int amount=std::abs(app.reserveTenths); if(!amount) return L"None";
    const std::wstring sign=app.reserveTenths>0?L"+":L"\u2212";
    return sign+(app.reserveInLaps?std::to_wstring(amount/10)+(amount==10?L" lap":L" laps"):Format(amount/10.0,1)+L" L");
}
// The consumption the plan uses, with the fuel to add for it. By hand it counts as soon as the finish is known.
FuelEstimate BasisEstimate(const FuelPlan& p) {
    if(app.fuelBasis!=BasisManual) return p.estimates[static_cast<int>(app.fuelBasis==BasisAverage5?FuelMetric::Average5:FuelMetric::Average10)];
    if(app.frame.replay && !app.preview) return {};
    FuelEstimate e{app.manualBurnHundredths/100.0,-1,1};
    if(p.lapsToFinish>=0 && (app.frame.fuelKnown || app.preview)) e.add=std::max(0.0,p.lapsToFinish*e.consumption+ReserveLitres(e.consumption)-app.frame.fuel);
    return e;
}
// Fuel at the finish as shown: above a reserve you keep; with one below zero the fuel actually left, so that a
// planned shortfall shows as fuel to save and never as spare.
double FuelAtFinish(const PitWindow& window,double burn) {
    return app.reserveTenths<0 && std::isfinite(window.fuelAtEnd)?window.fuelAtEnd+ReserveLitres(burn):window.fuelAtEnd;
}
// The consumption figure the plan uses, highlighted among the others; none by hand.
int BasisMetric() { return app.fuelBasis==BasisManual?-1:static_cast<int>(app.fuelBasis==BasisAverage5?FuelMetric::Average5:FuelMetric::Average10); }
const FuelPlan& Plan() {
    if(app.planVersion!=app.modelVersion) {
        if(app.preview) app.fuelPlan=PreviewPlan();
        else {
            const auto prediction=app.predictor.Predict(app.session,app.frame); const double amount=app.reserveTenths/10.0;
            app.fuelPlan=app.fuel.Plan(app.frame,&prediction,app.reserveInLaps?0:amount,app.reserveInLaps?amount:0);
        }
        app.planVersion=app.modelVersion;
    }
    return app.fuelPlan;
}
OpponentFuelStatus FuelFinishStatus(int index) {
    if(index<0 || index>=MaxCars) return OpponentFuelStatus::None;
    if(app.opponentFuelVersion!=app.modelVersion || app.opponentFuelExtra!=app.opponentFuelExtraLaps || app.opponentFuelPreview!=app.preview) {
        app.opponentFuelStatuses.fill(OpponentFuelStatus::None);
        if(app.preview) { app.opponentFuelStatuses[0]=OpponentFuelStatus::End; app.opponentFuelStatuses[4]=OpponentFuelStatus::Save; }
        else {
            const auto& plan=Plan();
            for(const auto& driver:app.session.drivers) if(driver.index>=0 && driver.index<MaxCars)
                app.opponentFuelStatuses[driver.index]=OpponentFuel(app.session,app.frame,plan,driver.index,app.opponentFuelExtraLaps);
        }
        app.opponentFuelVersion=app.modelVersion; app.opponentFuelExtra=app.opponentFuelExtraLaps; app.opponentFuelPreview=app.preview;
    }
    return app.opponentFuelStatuses[index];
}
const std::vector<Row>& RelativeRows(const Overlay& o) {
    if(o.rowsVersion!=app.modelVersion) { o.relativeRows=Relative(app.session,app.frame,o.table.rows,false,o.table.hidePit,&app.passing); o.rowsVersion=app.modelVersion; }
    return o.relativeRows;
}
const PitRejoin& PitExit();
// The pit exit as a row of its own, right behind the car that would then be just ahead, with the chosen number of
// cars around it, added from the full standings where the usual selection leaves them out.
void AddPitExitRow(const Overlay& o) {
    const auto& rejoin=PitExit(); if(!rejoin.valid) return;
    auto everyone=o.table.standings; everyone.leaders=MaxCars; everyone.ahead=everyone.behind=0;
    const auto full=SelectStandings(app.session,app.frame,everyone,&app.passing);
    const bool byClass=o.table.standings.separateClasses; const int ahead=byClass?rejoin.classAhead:rejoin.overallAhead;
    for(const auto& source:full) {
        const auto own=std::find_if(source.rows.begin(),source.rows.end(),[](const Row& r){ return r.player; });
        if(own==source.rows.end()) continue;
        const auto target=std::find_if(o.standingsGroups.begin(),o.standingsGroups.end(),[&](const StandingsGroup& g){ return g.classId==source.classId; });
        if(target==o.standingsGroups.end()) return;
        // The other cars in race order; the pit exit follows the car just ahead after the stop, else it leads.
        std::vector<const Row*> others; for(const auto& r:source.rows) if(!r.player) others.push_back(&r);
        // The neighbour this view orders by; with only one class shown it may be the class neighbour instead.
        int at=0; bool found=false;
        for(int candidate:{ahead,rejoin.classAhead,rejoin.overallAhead}) for(int i=0;i<static_cast<int>(others.size()) && !found;++i)
            if(candidate>=0 && others[i]->driver.index==candidate) { at=i+1; found=true; }
        auto& rows=target->rows;
        auto shown=[&](int index){ return std::any_of(rows.begin(),rows.end(),[&](const Row& r){ return r.driver.index==index; }); };
        for(int i=std::max(0,at-o.table.pitExitAhead);i<std::min(static_cast<int>(others.size()),at+o.table.pitExitBehind);++i)
            if(!shown(others[i]->driver.index)) rows.push_back(*others[i]);
        // Back into race order, then the row itself before the first other car from that point on.
        auto order=[&](const Row& r){ for(size_t i=0;i<source.rows.size();++i) if(source.rows[i].driver.index==r.driver.index) return static_cast<int>(i); return MaxCars; };
        std::stable_sort(rows.begin(),rows.end(),[&](const Row& a,const Row& b){ return order(a)<order(b); });
        auto rank=[&](const Row& r){ for(int i=0;i<static_cast<int>(others.size());++i) if(others[i]->driver.index==r.driver.index) return i; return -1; };
        const auto before=std::find_if(rows.begin(),rows.end(),[&](const Row& r){ return !r.player && rank(r)>=at; });
        Row row=*own; row.player=false; row.pitExit=true; row.car.position=rejoin.position; row.car.classPosition=rejoin.classPosition;
        rows.insert(before,row);
        return;
    }
}
const std::vector<StandingsGroup>& StandingsGroups(const Overlay& o) {
    if(o.rowsVersion!=app.modelVersion) {
        o.standingsGroups=SelectStandings(app.session,app.frame,o.table.standings,&app.passing); o.rowsVersion=app.modelVersion;
        if(o.table.pitExit) AddPitExitRow(o);
    }
    return o.standingsGroups;
}
std::vector<Row> Rows(const Overlay& o) {
    if(o.kind==RelativeKind) return RelativeRows(o);
    std::vector<Row> rows;
    for(const auto& group:StandingsGroups(o)) rows.insert(rows.end(),group.rows.begin(),group.rows.end());
    return rows;
}
// Overlay palette. Translucent fills of the design are pre-blended over the panel, since the window has one alpha.
namespace Ink {
constexpr COLORREF Panel=RGB(12,15,19), Band=RGB(22,25,28), Line=RGB(27,29,33), Border=RGB(32,34,38), ClassBand=RGB(24,27,31), OwnRow=RGB(22,39,57), OwnRowStrong=RGB(29,68,110), PitExitRow=RGB(16,27,38), Divider=RGB(64,67,71);
constexpr COLORREF White=RGB(232,237,242), Muted=RGB(154,166,178), Label=RGB(135,148,161), Accent=RGB(77,163,255), OwnAccent=RGB(125,188,255);
constexpr COLORREF Yellow=RGB(232,184,58), Orange=RGB(255,176,103), Red=RGB(255,122,107), Green=RGB(61,220,132), Purple=RGB(192,132,252), Wet=RGB(111,182,255);
constexpr COLORREF LapsAhead=RGB(255,138,125), LapsBehind=RGB(127,191,255);
constexpr COLORREF AirLine=RGB(255,176,103), HumidityLine=RGB(118,214,186); // Temperature history beside the track's Wet blue.
constexpr COLORREF Value=RGB(195,204,213), Frame=RGB(46,49,53), IconBack=RGB(36,38,42), NeutralBadge=RGB(37,40,44), Brand=RGB(170,181,192);
constexpr COLORREF BarBack=RGB(29,31,35), HatchFore=RGB(131,96,66), HatchBack=RGB(52,45,42), HatchGrey=RGB(78,82,88), Missing=RGB(158,111,69);
constexpr COLORREF SideRed=RGB(255,90,82); // The Side by Side: brighter than Red, seen from the corner of the eye.
constexpr COLORREF ChartBar=RGB(80,82,85), CautionBar=RGB(122,99,38), PitBar=RGB(40,43,47), WindowOpen=RGB(46,160,92), LapAhead=RGB(34,37,40), LapDone=RGB(52,55,60);
}
// Every other row of a list: the panel lightened as chosen in Settings.
COLORREF AlternateRowInk() {
    const auto lift=[](int shift,int by){ return static_cast<int>(Ink::Panel>>shift&255)+by*app.rowContrast/100; };
    return RGB(lift(0,15),lift(8,16),lift(16,17));
}
bool SurfaceInk(COLORREF color) {
    return color==Ink::Panel || color==Ink::Band || color==Ink::Line || color==Ink::Border ||
        color==Ink::ClassBand || color==Ink::OwnRow || color==AlternateRowInk() || color==Ink::OwnRowStrong || color==Ink::PitExitRow;
}
// A translucent ink pre-blended over a background.
COLORREF Mix(COLORREF base,COLORREF ink,double alpha) {
    auto channel=[&](int b,int i){ return static_cast<int>(std::lround(b+(i-b)*alpha)); };
    return RGB(channel(GetRValue(base),GetRValue(ink)),channel(GetGValue(base),GetGValue(ink)),channel(GetBValue(base),GetBValue(ink)));
}
// Litres with their sign: +10.8 L spare, −4.2 L missing.
// Seconds faster (-) or slower (+), and its color: green faster, red slower.
std::wstring SignedSeconds(double value,int decimals) { return std::isfinite(value)?(value>=0?L"+":L"\u2212")+Format(std::abs(value),decimals):std::wstring(L"\u2014"); }
COLORREF GapInk(double value) { return !std::isfinite(value)?Ink::Muted:(value<-5e-4?Ink::Green:(value>5e-4?Ink::Red:Ink::Value)); }
std::wstring SignedLitres(double value) { return std::isfinite(value)?(value>=0?L"+":L"\u2212")+Format(std::abs(value),1)+L" L":std::wstring(L"\u2014"); }
// The pit window at the consumption the plan uses and the own pace, as the Fuel Calculator and the Stops Needed metric show it.
// Writes a positive value, or removes the key.
void WriteNumber(const wchar_t* section,const std::wstring& key,double value) {
    const auto text=Format(value,2); WritePrivateProfileStringW(section,key.c_str(),value>0?text.c_str():nullptr,app.config.c_str());
}
const Driver* PlayerDriver() {
    const auto it=std::find_if(app.session.drivers.begin(),app.session.drivers.end(),[](const Driver& d){ return d.index==app.frame.player; });
    return it==app.session.drivers.end()?nullptr:&*it;
}
// The braking learned in this session, kept for the car's next one: written once when you leave the car, the sim
// disconnects or RaceMate quits, not after every braking zone.
void SaveBraking() {
    auto& t=app.pitTimes;
    if(app.braking.Measured()!=t.brakingSaved && app.braking.Samples()>0 && app.braking.Rate()>0 && !t.car.empty()) { t.brakingSaved=app.braking.Measured(); WriteNumber(L"PitStop",L"Braking "+t.car,app.braking.Rate()); }
}
void LoadPitTimes() {
    auto& t=app.pitTimes; const auto track=std::to_wstring(app.session.trackId);
    if(app.session.trackId>=0 && app.pitLane.Track()!=app.session.trackId) { app.pitLane.Seed(app.session.trackId,ReadNumber(L"PitStop",L"Lane "+track)); t.samplesSaved=0; }
    if(app.session.trackId>=0 && app.pitEnds.Track()!=app.session.trackId) { app.pitEnds.Seed(app.session.trackId,ReadNumber(L"PitStop",L"PitEntry "+track),ReadNumber(L"PitStop",L"PitExit "+track)); t.endsSaved=0; }
    if(t.track!=app.session.trackId) { t.track=app.session.trackId; t.fixedLane=t.track>=0?ReadNumber(L"PitStop",L"LaneFixed "+track):-1; }
    // Times depend on the car and on the server's rule set (DTM tires, NEC fuel rate), so they are kept per both.
    const auto* own=PlayerDriver(); const bool rules=!app.session.ruleSet.empty() && app.session.ruleSet!="None";
    const std::wstring car=own?Wide(own->carPath+(rules?" "+app.session.ruleSet:"")):L"";
    if(car!=t.car) { SaveBraking(); t.car=car; t.tires=car.empty()?-1:ReadNumber(L"PitStop",L"Tires "+car); t.rate=car.empty()?-1:ReadNumber(L"PitStop",L"FuelRate "+car); app.refuel.Reset();
        app.braking.Reset(); app.braking.Seed(car.empty()?-1:ReadNumber(L"PitStop",L"Braking "+car)); t.brakingSaved=0; }
}
// Learns from every frame; a new lane loss or a measured refuel rate is kept for the next session, the braking when it ends.
void UpdatePitStop() {
    LoadPitTimes();
    app.pitLane.Update(app.session,app.frame); app.refuel.Update(app.frame); app.pitEnds.Update(app.session,app.frame); app.braking.Update(app.frame);
    auto& t=app.pitTimes;
    if(app.pitLane.Samples()!=t.samplesSaved && app.pitLane.Samples()>0 && t.track>=0) { t.samplesSaved=app.pitLane.Samples(); WriteNumber(L"PitStop",L"Lane "+std::to_wstring(t.track),app.pitLane.Loss()); }
    if(app.refuel.Rate()>0 && std::abs(app.refuel.Rate()-t.rate)>.01 && !t.car.empty()) { t.rate=app.refuel.Rate(); WriteNumber(L"PitStop",L"FuelRate "+t.car,t.rate); }
    if(app.pitEnds.Samples()!=t.endsSaved && t.track>=0) {
        t.endsSaved=app.pitEnds.Samples(); const auto track=std::to_wstring(t.track);
        if(app.pitEnds.Entry()>=0) WriteNumber(L"PitStop",L"PitEntry "+track,app.pitEnds.Entry());
        if(app.pitEnds.Exit()>=0) WriteNumber(L"PitStop",L"PitExit "+track,app.pitEnds.Exit());
    }
    if(!app.frame.onTrack) SaveBraking(); // Out of the car, in the garage or the menus.
}
double PitLaneSeconds() { return app.pitTimes.fixedLane>0?app.pitTimes.fixedLane:app.pitLane.Loss(); }
// The measured or typed refuel rate; until then 3 l/s, half under the NEC rules, which fuel at 50 % of the usual rate.
constexpr double AssumedRefuelRate=3;
double RefuelRateLitres() {
    if(app.pitTimes.rate>0) return app.pitTimes.rate;
    std::string rules=app.session.ruleSet; for(char& c:rules) c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return rules.find("NEC")!=std::string::npos?AssumedRefuelRate/2:AssumedRefuelRate;
}
// The user's four-tire time, else iRacing's value for the class.
double TireChangeSeconds() {
    if(app.pitTimes.tires>0) return app.pitTimes.tires;
    const auto* own=PlayerDriver(); return own?DefaultTireChange(app.session,*own):-1;
}
// Where the own car rejoins if it boxes now. Service parts without a known time count as zero and mark it partial.
const PitRejoin& PitExit() {
    if(app.pitExitVersion==app.modelVersion) return app.pitExit;
    app.pitExitVersion=app.modelVersion; app.pitExit={}; app.pitExitPartial=false; app.exitEarly=app.exitLate=-1;
    const auto& f=app.frame;
    if(app.session.type!="Race" || f.pit || View(f)!=ViewMode::InCar) return app.pitExit;
    const double lane=app.preview?22:PitLaneSeconds();
    if(lane<=0) return app.pitExit;
    auto service=PlannedService(app.session,f); const double tires=TireChangeSeconds();
    if(service.tires>0 && tires<=0) { service.tires=0; app.pitExitPartial=true; }
    const double stop=app.preview?20:std::max(0.0,ServiceTime(service,RefuelRateLitres(),tires,SimultaneousService(app.session)));
    double pace=Plan().prediction.ownPace; if(!(pace>0)) pace=f.lastLap>0?f.lastLap:f.bestLap;
    const double loss=lane+stop;
    app.pitExit=PredictRejoin(app.session,f,loss,pace,&app.passing);
    if(app.pitExit.valid && !app.pitExitPartial && loss>2) {
        app.exitEarly=PredictRejoin(app.session,f,loss-2,pace,&app.passing).classPosition;
        app.exitLate=PredictRejoin(app.session,f,loss+2,pace,&app.passing).classPosition;
    }
    return app.pitExit;
}
std::wstring PitRange() {
    if(app.exitEarly<=0 || app.exitLate<=app.exitEarly) return {};
    return L"P"+std::to_wstring(app.exitEarly)+L"–P"+std::to_wstring(app.exitLate)+L" (±2 s)";
}
std::wstring ExtraFuel() {
    if(!app.frame.pitMenuKnown || View(app.frame)!=ViewMode::InCar) return {};
    const int litres=SpareServiceLitres(app.session,app.frame,app.pitTimes.rate,TireChangeSeconds());
    return litres>0?EstimateMark()+L"+"+std::to_wstring(litres)+L" L · +0 s":L"";
}
std::wstring PitExitAhead() {
    const auto& r=PitExit(); if(!r.valid || r.classAhead<0) return {};
    for(const auto& d:app.session.drivers) if(d.index==r.classAhead) return Format(r.classAheadGap,1)+L" s behind #"+Wide(d.number);
    return {};
}
PitWindow FuelWindow() {
    const auto& p=Plan(); const auto& f=app.frame; const auto basis=BasisEstimate(p);
    double pace=p.prediction.ownPace; if(pace<=0) pace=f.lastLap>0?f.lastLap:f.bestLap;
    const double burn=basis.samples?basis.consumption:-1;
    return CalculatePitWindow(app.session,f,p.lapsToFinish,burn,pace,ReserveLaps(burn));
}
#include "Footer.inc"
#include "BrandLogos.inc"
#include "CoverLogo.h"
int BrandLogo(const std::string& brand) {
    for(int i=0;i<static_cast<int>(std::size(BrandLogoNames));++i) if(brand==BrandLogoNames[i]) return i;
    return -1;
}
// In-car adjustments that differ from the setup, while the Pit Assist shows them: in the pit lane; an example in preview.
std::vector<DialChange> ShownSetupChanges(const Overlay& o) {
    if(o.kind!=PitLimiterKind || !o.setupChanges) return {};
    if(app.preview) return {{AbsDial,5,3,0,false},{BrakeBiasDial,52.5,53.5,1,true}};
    return app.pitVisibility.InPits()?app.setupDials.Changes():std::vector<DialChange>{};
}
constexpr int SetupChangeRow=28;
// The Pit Assist's pit lane strip: entry, your box and exit in metres from your box, your car on the way, where to
// brake for the entry's speed limit and for the box, and what comes next.
struct PitStripModel {
    bool shown=false, brakeNow=false, inLane=false;
    double car=0, entry=std::numeric_limits<double>::quiet_NaN(), exit=std::numeric_limits<double>::quiet_NaN(), brake=std::numeric_limits<double>::quiet_NaN();
    double left=-210, right=130;
    std::wstring text, speed; COLORREF speedInk=Ink::Value;
};
constexpr int PitStripHeight=64;
// Slowing into the box is gentle; for the entry, the car's learned braking with a small margin, else 10 m/s².
// The countdown shows the brake point ahead, so no reaction time is added.
constexpr double StallDeceleration=7, AssumedDeceleration=10, LearnedBrakingShare=.95;
double PitEntryDeceleration() { const double learned=app.braking.Rate(); return learned>0?LearnedBrakingShare*learned:AssumedDeceleration; }
// The preview's pass through the pit lane, from where the strip starts: on at racing speed, braking to the
// limit for the entry, at the limit to the box, four seconds in it, then out past the exit. Metres from the box.
struct PitPass { double car=0, speed=0; bool pit=false, stall=false; };
PitPass PreviewPitPass(double time,double entry,double exit,double limit) {
    const double v0=46, a=PitEntryDeceleration(), start=entry-260, brake=entry-(v0*v0-limit*limit)/(2*a), slow=-limit*limit/(2*StallDeceleration);
    const double accelerate=4, out=exit+40;
    // Each phase: its length in seconds; the pass then repeats.
    const double phases[]={(brake-start)/v0,(v0-limit)/a,(slow-entry)/limit,limit/StallDeceleration,4,limit/accelerate,(out-limit*limit/(2*accelerate))/limit};
    double total=0; for(double length:phases) total+=length;
    double t=std::fmod(std::max(0.0,time),total);
    PitPass p; int phase=0; while(phase<6 && t>phases[phase]) t-=phases[phase++];
    switch(phase) {
    case 0: p={start+v0*t,v0}; break;
    case 1: p={brake+v0*t-a*t*t/2,v0-a*t}; break;
    case 2: p={entry+limit*t,limit,true}; break;
    case 3: p={slow+limit*t-StallDeceleration*t*t/2,limit-StallDeceleration*t,true}; break;
    case 4: p={0,0,true,true}; break;
    case 5: p={accelerate*t*t/2,accelerate*t,true}; break;
    default: p={limit*limit/(2*accelerate)+limit*t,limit,true}; break;
    }
    p.pit=p.car>=entry && p.car<=exit;
    return p;
}
PitStripModel PitStrip(const Overlay& o) {
    PitStripModel m; const auto& s=app.session; const auto& f=app.frame;
    if(o.kind!=PitLimiterKind || !o.pitStrip || s.pitStallPct<0 || !(s.trackMeters>0) || f.player<0 || f.player>=MaxCars) return m;
    auto metres=[&](double pct){ double d=pct-s.pitStallPct; d-=std::round(d); return d*s.trackMeters; };
    const double entryPct=app.preview?.94:app.pitEnds.Entry(), exitPct=app.preview?.075:app.pitEnds.Exit();
    m.shown=true; m.car=metres(f.lapPct);
    if(entryPct>=0) m.entry=metres(entryPct);
    if(exitPct>=0) m.exit=metres(exitPct);
    const double limit=s.pitSpeedLimit; double v=f.cars[f.player].speed; bool pit=f.pit, stall=f.inStall;
    if(app.preview && limit>0) {
        const auto pass=PreviewPitPass(app.diagnostics?0:app.now/1000.0,m.entry,m.exit,limit);
        m.car=pass.car; v=pass.speed; pit=pass.pit; stall=pass.stall;
    }
    // Counting down in metres, or in tenths of a second at the current speed; metres again when nearly stopped.
    auto distance=[&](double d){
        d=std::max(0.0,d);
        if(o.pitSeconds && v>=2) return Format(d/v,1)+L" s";
        return std::to_wstring(static_cast<long long>(std::lround(d)))+L" m";
    };
    m.inLane=pit || (std::isfinite(m.entry) && std::isfinite(m.exit) && m.car>=m.entry && m.car<=m.exit);
    if(std::isfinite(m.entry) && m.car<m.entry) {
        const double brake=limit>0 && v>=0?BrakingDistance(v,limit,PitEntryDeceleration(),0):0;
        if(brake>0) {
            m.brake=m.entry-brake;
            if(m.brake>m.car) m.text=L"Brake for pit entry in "+distance(m.brake-m.car); else { m.text=L"BRAKE NOW"; m.brakeNow=true; }
        } else m.text=L"Pit entry in "+distance(m.entry-m.car);
    } else if(stall || (std::abs(m.car)<=4 && v>=0 && v<1)) m.text=L"In your box";
    else if(m.car<0) {
        m.text=L"Box in "+distance(-m.car);
        if(v>1) {
            m.brake=-BrakingDistance(v,0,StallDeceleration,0);
            if(m.brake>m.car) m.text+=L"  ·  brake in "+distance(m.brake-m.car); else { m.text+=L"  ·  BRAKE NOW"; m.brakeNow=true; }
        }
    } else if(std::isfinite(m.exit) && m.car<m.exit) m.text=L"Limiter off in "+distance(m.exit-m.car);
    else m.text=std::isfinite(m.exit)?L"Past pit exit":L"Pit exit ahead";
    if(limit>0 && v>=0) {
        m.speed=std::to_wstring(std::lround(v*3.6))+L" / "+std::to_wstring(std::lround(limit*3.6))+L" km/h";
        m.speedInk=v>limit+.3?Ink::Orange:(m.inLane?Ink::Green:Ink::Value);
        if(v>limit+.3 && (pit || m.car<m.entry))
            m.speed=L"+"+Format((v-limit)*3.6,0)+L" km/h · "+Format(limit*3.6,0);
    }
    // From before the entry to past the exit; on the way in far enough back for your car and the brake point. Once
    // shown the start only moves further back, so the strip doesn't jump when the car reaches the entry.
    const double start=std::isfinite(m.entry)?m.entry:-150;
    double left=std::max(start-450,std::min({start-60,std::isfinite(m.brake)?m.brake-30:start,m.car-15}));
    if(app.preview) left=start-275;
    else if(app.pitVisible && std::isfinite(app.pitStripLeft)) left=std::min(left,app.pitStripLeft);
    if(!app.preview) app.pitStripLeft=app.pitVisible?left:std::numeric_limits<double>::quiet_NaN();
    m.left=left; m.right=(std::isfinite(m.exit)?m.exit:100)+30;
    return m;
}
int HeightWithTitle(const Overlay& o) {
    if(o.kind==TrackMapKind) return 32+TrackMapBody(o.map,MapOnly(o),o.map.details || o.map.sectors)+FooterHeight(o);
    if(o.kind==SideWarningKind) return 32+SideBarHeight;
    if(o.kind==RadarKind) return 32+RadarHeight;
    if(o.kind==RaceAlertsKind) return 32+74;
    if(o.kind==TrafficKind) return 32+6+o.traffic.cars*TrafficRow;
    if(o.kind==IndicatorsKind) return 32+LampGap+(LampHeight+LampGap)*(o.indicators.Both() && o.indicators.vertical?2:1);
    if(o.kind==AdjustmentsKind) return 32+AdjustmentsHeight;
    if(o.kind==StreamCoverKind) return 32+o.cover.height;
    if(o.kind==LapTimesKind) return 32+LapHeadingHeight(o.lapTimes)+o.lapTimes.laps*LapRowHeight(o.lapTimes)+(o.lapTimes.stint || o.lapTimes.best?LapTimesSummary:0)+FooterHeight(o);
    const auto& t=o.table;
    if(o.kind==RelativeKind) return TableRowsTop(o)+t.rows*27+FooterHeight(o);
    if(o.kind==StandingsKind) {
        int height=TableRowsTop(o)+FooterHeight(o),count=0;
        for(const auto& group:StandingsGroups(o)) {
            height+=static_cast<int>(group.rows.size())*27+(t.standings.separateClasses?25:0); count+=static_cast<int>(group.rows.size());
        }
        return height+(count==0?54:0);
    }
    if(o.kind==FuelKind) return 32+FuelHeight(o)+FooterHeight(o);
    if(o.kind==PitLimiterKind) { const int rows=static_cast<int>(ShownSetupChanges(o).size()); return 90+(PitStrip(o).shown?PitStripHeight:0)+(rows?rows*SetupChangeRow+8:0)+FooterHeight(o); }
    return o.kind==WeatherKind?32+WeatherHeight(o)+FooterHeight(o):90+FooterHeight(o);
}
int BaseHeight(const Overlay& o) { return HeightWithTitle(o)-(ShowOverlayHeader(o)?0:32); }
std::wstring Gap(const Row& r,const Overlay& o) {
    const auto& t=o.table;
    if(o.kind==RelativeKind) {
        if(r.player) return Format(0,t.gapDecimals);
        if(!std::isfinite(r.gap)) return L"—";
        const std::wstring sign=t.gapSigns?(r.gap>0?L"+":L"−"):L"";
        const bool rough=r.ApproximateGap();
        return (rough?EstimateMark():L"")+sign+Format(std::abs(r.gap),t.gapDecimals);
    }
    const std::wstring plus=t.gapSigns?L"+":L"";
    if((t.standings.separateClasses?r.car.classPosition:r.car.position)==1) return app.session.type!="Race" && !(r.car.best>0)?L"—":L"LEADER";
    if(r.lapDifference>0) return plus+std::to_wstring(r.lapDifference)+L" L";
    return std::isfinite(r.gap)?(r.ApproximateGap()?EstimateMark():L"")+plus+Format(r.gap,t.gapDecimals):L"—";
}
std::wstring Interval(const Row& row,const TableSettings& t) {
    const std::wstring plus=t.gapSigns?L"+":L"";
    if((t.standings.separateClasses?row.car.classPosition:row.car.position)==1) return L"—";
    if(row.intervalLaps>0) return plus+std::to_wstring(row.intervalLaps)+L" L";
    return std::isfinite(row.interval)?(row.intervalSource==Row::GapSource::Estimate?EstimateMark():L"")+plus+Format(row.interval,t.gapDecimals):L"—";
}
// The refuel shortcut's result on the refuel card, for 5 s.
std::wstring RefuelNote() { return app.refuelSetAt && GetTickCount64()-app.refuelSetAt<5000?L"pit menu: "+app.refuelText:std::wstring(); }
// Fuel to add at the next stop: a final stop covers the shortfall, an intermediate stop fills the tank.
double PlannedStopFuel(const PitWindow& window,const FuelPlan& p) {
    const auto& f=app.frame; const double capacity=app.session.fuelCapacity;
    if(window.status!=PitWindowStatus::Open || !f.fuelKnown || !std::isfinite(f.fuel) || f.fuel<0 || !std::isfinite(capacity) || capacity<=0 || !std::isfinite(window.fuelAtEnd)) return -1;
    if(window.stops<=1) return std::min(capacity,std::max(0.0,-window.fuelAtEnd));
    const double untilStop=window.openNow?0:std::max(0.0,window.firstLap-(f.lapCompleted+f.lapPct));
    return std::max(0.0,capacity-std::max(0.0,f.fuel-untilStop*BasisEstimate(p).consumption));
}
COLORREF ColorOf(unsigned rgb) { return RGB((rgb>>16)&255,(rgb>>8)&255,rgb&255); }
constexpr int CornerRadius=10;
// License pill colors by class letter, as on iRacing's license cards; other strings keep the SDK color.
COLORREF LicenseFill(const Driver& d) {
    switch(d.license.empty()?0:d.license[0]) {
    case 'A': return RGB(31,111,209); case 'B': return RGB(47,154,74); case 'C': return RGB(184,135,15); case 'D': return RGB(208,102,29);
    case 'R': return RGB(194,58,50); case 'P': return RGB(40,44,50);
    default: return ColorOf(d.licenseColor);
    }
}
// Fastest lap of each class, live or from the session results.
double ClassBest(int classId) {
    if(app.classBestVersion!=app.modelVersion) {
        app.classBest.clear();
        for(const auto& d:app.session.drivers) {
            if(d.index<0 || d.index>=MaxCars) continue;
            double best=app.frame.cars[d.index].best;
            if(!(best>0) && app.session.number==app.frame.session) best=app.session.results[d.index].best;
            if(!(best>0)) continue;
            const auto known=std::find_if(app.classBest.begin(),app.classBest.end(),[&](const auto& entry){return entry.first==d.classId;});
            if(known==app.classBest.end()) app.classBest.push_back({d.classId,best}); else known->second=std::min(known->second,best);
        }
        app.classBestVersion=app.modelVersion;
    }
    const auto known=std::find_if(app.classBest.begin(),app.classBest.end(),[&](const auto& entry){return entry.first==classId;});
    return known==app.classBest.end()?-1:known->second;
}
// Laps or time done of the session, 0 to 1; -1 for unlimited sessions.
double SessionProgress() {
    const auto& f=app.frame;
    if(f.lapsTotal>0 && f.lapsTotal<32767 && f.lapCompleted>=0) return std::clamp((f.lapCompleted+f.lapPct)/f.lapsTotal,0.0,1.0);
    if(f.timeTotal>0 && f.timeTotal<604800 && f.timeLeftKnown) return std::clamp(1-f.timeLeft/f.timeTotal,0.0,1.0);
    return -1;
}
const std::array<int,MaxCars>& RatingChanges() {
    if(app.ratingVersion!=app.modelVersion) { app.ratingChanges=IRatingChanges(app.session,app.frame); app.ratingVersion=app.modelVersion; }
    return app.ratingChanges;
}
// A table cell. Text, ink and font start from the row's defaults; a box (filled pill or frame) fills the column,
// an icon square goes before the text and a badge (the status) after it.
struct Cell {
    enum Box : unsigned char { Plain, Filled, Framed, Ringed };
    std::wstring text; COLORREF ink; FontId font=Regular; Box box=Plain; COLORREF boxColor=0;
    std::wstring icon, badge; COLORREF badgeFill=0, badgeInk=0; int logo=-1;
};
void SetBadge(Cell& c,std::wstring status) {
    c.badgeFill=Ink::Yellow; c.badgeInk=Ink::Panel;
    if(status==L"OUT" || status==L"AI") { c.badgeFill=RGB(70,78,88); c.badgeInk=Ink::White; }
    else if(status==L"TOW" || status==L"REPAIR" || status==L"SLOW") c.badgeFill=RGB(245,140,60);
    else if(status==L"BLACK" || status==L"DQ") { c.badgeFill=RGB(214,64,56); c.badgeInk=RGB(255,255,255); }
    c.badge=std::move(status);
}
// In km/h, a dash while unknown.
void TopSpeedCell(const Row& r,bool session,Cell& c) {
    const double speed=session?r.car.sessionTopSpeed:r.car.lapTopSpeed;
    if(speed<=0 || r.driver.paceCar) { c.text=L"—"; c.ink=Ink::Muted; return; }
    c.text=std::to_wstring(std::lround(speed*3.6)); c.ink=Ink::Value;
}
using CellRenderer=void(*)(const Row&,const Overlay&,Cell&);
// Indexed by Column, shared by Relative and Standings.
const CellRenderer CellRenderers[]={
    +[](const Row& r,const Overlay& o,Cell& c) {
        const bool inClass=o.kind==StandingsKind?o.table.standings.separateClasses:o.table.classPositions;
        const int position=inClass?r.car.classPosition:r.car.position;
        c.text=position>0?std::to_wstring(position):L"—"; c.ink=Ink::Muted; },
    +[](const Row& r,const Overlay& o,Cell& c) {
        c.box=Cell::Filled; c.font=Bold; c.text=L"#"+Wide(r.driver.number);
        if(!o.table.classColors) { c.boxColor=Ink::NeutralBadge; c.ink=Ink::White; return; }
        const unsigned col=r.driver.classColor; c.boxColor=ColorOf(col);
        c.ink=(299*((col>>16)&255)+587*((col>>8)&255)+114*(col&255)>100000)?Ink::Panel:RGB(255,255,255); },
    +[](const Row& r,const Overlay& o,Cell& c) {
        c.text=DriverName(r,o.table); if(r.player) c.font=Bold;
        if(o.table.showStatus) if(auto status=OverlayStatus(r,o.table); !status.empty()) SetBadge(c,std::move(status)); },
    +[](const Row& r,const Overlay& o,Cell& c) { c.text=Gap(r,o); if(o.kind==RelativeKind) { c.font=Bold; if(r.player) c.ink=Ink::Accent; } },
    +[](const Row& r,const Overlay& o,Cell& c) { c.text=Interval(r,o.table);
        c.ink=r.player?Ink::Accent:Ink::Value; if(r.player) c.font=Bold; },
    +[](const Row& r,const Overlay&,Cell& c) { c.text=Lap(r.car.best); c.ink=r.car.best>0 && r.car.best<=ClassBest(r.driver.classId)+1e-4?Ink::Purple:Ink::Value; },
    // A last lap equal to the car's best is a personal best.
    +[](const Row& r,const Overlay&,Cell& c) { c.text=Lap(r.car.last); c.ink=r.car.last>0 && r.car.best>0 && r.car.last<=r.car.best+1e-4?Ink::Green:Ink::Value; },
    +[](const Row& r,const Overlay& o,Cell& c) {
        c.text=DriverValue(r,0,&o.table); if(c.text==L"—") { c.ink=Ink::Muted; return; }
        c.box=Cell::Filled; c.boxColor=LicenseFill(r.driver); c.ink=RGB(255,255,255); c.font=SmallBold; },
    +[](const Row& r,const Overlay& o,Cell& c) { c.text=DriverValue(r,IRatingColumn-LicenseColumn,&o.table); c.ink=Ink::Value; },
    +[](const Row& r,const Overlay&,Cell& c) {
        // The compound's initial in a ring: D dry, W wet, or S/M/H, P/A where a car has several dry compounds.
        const auto label=TireLabel(r.driver,r.car.tireCompound);
        if(label.empty()) { c.text=L"—"; c.ink=Ink::Muted; return; }
        c.box=Cell::Ringed; c.font=SmallBold; c.text=std::wstring(1,static_cast<wchar_t>(label[0]));
        c.ink=label=="Wet"?Ink::Wet:(label=="Soft"?Ink::Red:(label=="Medium"?Ink::Yellow:Ink::Value));
        if(label=="Alternate") c.ink=r.driver.carPath.find("dw12")!=std::string::npos || r.driver.carName.find("DW12")!=std::string::npos?Ink::Red:Ink::Green; },
    +[](const Row& r,const Overlay& o,Cell& c) { c.text=DriverValue(r,PitLapColumn-LicenseColumn,&o.table); c.ink=Ink::Value; },
    +[](const Row& r,const Overlay& o,Cell& c) { c.text=DriverValue(r,PitTimeColumn-LicenseColumn,&o.table); c.ink=Ink::Value; },
    +[](const Row& r,const Overlay& o,Cell& c) { c.text=DriverValue(r,PitStopColumn-LicenseColumn,&o.table); c.ink=Ink::Value; },
    +[](const Row& r,const Overlay&,Cell& c) { c.text=CompletedLaps(r); c.ink=Ink::Value; },
    +[](const Row& r,const Overlay& o,Cell& c) {
        const int gained=PositionsGained(app.session,r,o.table.standings.separateClasses);
        c.text=gained==-MaxCars?L"—":(gained==0?L"–":(gained>0?L"\u25B2":L"\u25BC")+std::to_wstring(std::abs(gained)));
        c.ink=gained==-MaxCars || gained==0?Ink::Muted:(gained>0?Ink::Green:Ink::Red); },
    +[](const Row& r,const Overlay& o,Cell& c) {
        c.text=OverlayStatus(r,o.table);
        c.ink=c.text==L"BLACK" || c.text==L"DQ"?Ink::Red:(c.text==L"TOW" || c.text==L"REPAIR" || c.text==L"SLOW"?RGB(245,163,65):Ink::Yellow); },
    +[](const Row& r,const Overlay& o,Cell& c) {
        // The brand's logo (its initial where there is none) and name, each with its own switch.
        auto brand=Wide(r.driver.brand); if(brand.empty()) { c.text=L"—"; c.ink=Ink::Muted; return; }
        CharUpperBuffW(brand.data(),static_cast<DWORD>(brand.size()));
        if(o.table.brandLogo) { c.logo=BrandLogo(r.driver.brand); if(c.logo<0) c.icon=brand.substr(0,1); }
        if(o.table.brandName) c.text=std::move(brand);
        c.font=SmallBold; c.ink=Ink::Brand; },
    +[](const Row& r,const Overlay&,Cell& c) {
        const int index=r.driver.index, change=index>=0 && index<MaxCars?RatingChanges()[index]:NoRatingChange;
        if(change==NoRatingChange) { c.text=L"—"; c.ink=Ink::Muted; return; }
        c.text=change>0?L"+"+std::to_wstring(change):(change<0?L"\u2212"+std::to_wstring(-change):L"0");
        c.ink=change>0?Ink::Green:(change<0?Ink::Red:Ink::Muted); },
    +[](const Row& r,const Overlay&,Cell& c) {
        c.box=Cell::Framed; c.boxColor=Ink::Frame; c.font=Small; c.ink=Ink::Value;
        c.text=r.car.stintLaps>=0?L"L"+std::to_wstring(r.car.stintLaps):L"L-"; },
    +[](const Row& r,const Overlay&,Cell& c) { c.text=r.car.stops>=0?std::to_wstring(r.car.stops):L"?"; c.ink=r.car.stops>=0?Ink::Value:Ink::Muted; },
    +[](const Row& r,const Overlay&,Cell& c) {
        const auto status=FuelFinishStatus(r.driver.index);
        if(status==OpponentFuelStatus::None) return;
        c.text=EstimateMark()+(status==OpponentFuelStatus::End?L"END":L"SAVE");
        c.box=Cell::Filled; c.boxColor=status==OpponentFuelStatus::End?Ink::Green:Ink::Yellow; c.ink=Ink::Panel; c.font=SmallBold; },
    // iRating on the license color: safety class and rating in one badge, with its own short view.
    +[](const Row& r,const Overlay& o,Cell& c) {
        c.text=r.driver.ai?L"AI":IRatingText(r.driver.rating,o.table.driverShortView[2]); if(c.text==L"—") { c.ink=Ink::Muted; return; }
        if(r.driver.ai) { c.box=Cell::Filled; c.boxColor=Ink::NeutralBadge; c.ink=RGB(255,255,255); c.font=SmallBold; return; }
        c.box=Cell::Filled; c.boxColor=r.driver.license.empty()?Ink::NeutralBadge:LicenseFill(r.driver); c.ink=RGB(255,255,255); c.font=SmallBold; },
    +[](const Row&,const Overlay&,Cell&) {}, // Sector cells are drawn individually in BuildScene.
    +[](const Row& r,const Overlay& o,Cell& c) {
        if(r.driver.team.empty()) { c.text=L"—"; c.ink=Ink::Muted; } else { c.text=Wide(r.driver.team); c.ink=Ink::Value; }
        if(TeamBadge(o)) if(auto status=OverlayStatus(r,o.table); !status.empty()) SetBadge(c,std::move(status)); },
    // Top speed over the last lap or the session; both together are drawn individually in BuildScene.
    +[](const Row& r,const Overlay& o,Cell& c) { if(o.table.topSpeedLap || o.table.topSpeedSession) TopSpeedCell(r,!o.table.topSpeedLap,c); }
};
static_assert(std::size(CellRenderers)==ColumnCount);
// The pace car's row has its name with a PACE badge and its distance; it has no number, position, rating or laps.
void RenderCell(int id,const Row& r,const Overlay& o,Cell& c) {
    if(!r.driver.paceCar) { CellRenderers[id](r,o,c); return; }
    if(id==DriverColumn || (id==TeamColumn && TeamBadge(o))) { c.text=L"Pace Car"; c.ink=Ink::Yellow; if(id==TeamColumn || o.table.showStatus || !TeamBadge(o)) SetBadge(c,L"PACE"); }
    if(id==GapColumn) CellRenderers[id](r,o,c);
}
bool Editing(const Overlay& o); // Its own page is open in the visible main window.
#ifdef RACEMATE_DIAGNOSTICS
// Time per draw command type and overlay kind, GDI flushed after each so batched work lands on its command.
constexpr int CommandTypes=DrawCommand::Picture+1;
std::array<std::array<LONGLONG,CommandTypes>,OverlayCount> commandTicks{};
std::array<std::array<long long,CommandTypes>,OverlayCount> commandCalls{};
bool commandTiming=false;
struct RepaintStats { long long full=0, partial=0; double pixels=0, area=0; std::array<long long,CommandTypes> changed{}; };
std::array<RepaintStats,OverlayCount> repaintStats{};
// The screen copy in its steps, with the area BeginPaint hands over.
struct CopyStats { LONGLONG begin=0, blit=0, end=0; long long calls=0; double pixels=0, region=0; };
std::array<CopyStats,OverlayCount> copyStats{};
// Track map markers: finding the cached bitmap, drawing a new one, blending it.
struct MarkerStats { LONGLONG lookup=0, create=0, blend=0; long long calls=0, created=0, compared=0, direct=0; double pixels=0; } markerStats;
LONGLONG DiagnosticTicks() { LARGE_INTEGER now{}; QueryPerformanceCounter(&now); return now.QuadPart; }
#endif
// Describes an overlay in physical pixels. Comparing it with the previous scene yields the exact changed areas.
#include "SectorUi.inc"
#include "TrackMap.inc"
#include "PaceProfiles.inc"
// A dial's value as the car steps it: whole steps without decimals, brake bias in percent with the decimals it has.
std::wstring DialText(int dial,double value) {
    const bool whole=std::abs(value-std::round(value))<1e-4, tenths=std::abs(value*10-std::round(value*10))<1e-3;
    std::wstring text=Format(value,whole?0:(tenths?1:2));
    if((dial==BrakeBiasDial || dial==PeakBrakeBiasDial) && value>25) text+=L"%";
    return text;
}
// The Adjustments' color for each DialGroup: brakes, traction, chassis, engine, hybrid.
constexpr COLORREF DialInks[]={Ink::Red,Ink::Yellow,Ink::Purple,RGB(118,214,186),Ink::Accent};
const wchar_t* DialGroupNames[]={L"Brakes",L"Traction",L"Chassis",L"Engine",L"Hybrid"};
// What the Adjustments show now: the dial changed last, or the sample its settings page shows on request.
// left: the share of the time still to go. Steps from low to high, when the car's range is known and in whole steps.
// A message instead of a dial, such as the refuel shortcut's, has a name and text of its own.
struct ShownAdjustment {
    int dial=-1; double value=0, was=0, left=0, low=0, high=0; bool steps=false; std::wstring name, text;
    bool Shown() const { return dial>=0 || !text.empty(); }
};
ShownAdjustment CurrentAdjustment(const AdjustmentSettings& a) {
    const unsigned long long hold=a.tenths*100ull;
    ShownAdjustment s;
    if(app.adjustSample && app.now-app.adjustSample<hold) {
        s={AbsDial,4,6,1-static_cast<double>(app.now-app.adjustSample)/hold,1,12,true}; return s;
    }
    // The refuel shortcut's result, while newer than the dial changed last.
    if(app.refuelSetAt && app.now>=app.refuelSetAt && app.now-app.refuelSetAt<hold && app.refuelSetAt>=app.dialWatcher.ChangedAt()) {
        s.name=L"Refuel"; s.text=app.refuelText; s.left=1-static_cast<double>(app.now-app.refuelSetAt)/hold; return s;
    }
    const int dial=app.dialWatcher.Shown();
    if(dial<0 || !(app.frame.dialsKnown>>dial&1) || !a.groups[GroupOf(dial)] || app.now-app.dialWatcher.ChangedAt()>=hold) return s;
    s.dial=dial; s.value=app.frame.dials[dial]; s.was=app.dialWatcher.Was();
    s.left=std::clamp(1-static_cast<double>(app.now-app.dialWatcher.ChangedAt())/hold,0.,1.);
    if(app.dialRanges>>dial&1) {
        s.low=app.dialLow[dial]; s.high=app.dialHigh[dial];
        auto whole=[](double v){ return std::abs(v-std::round(v))<1e-4; };
        s.steps=whole(s.low) && whole(s.high) && whole(s.value) && s.high-s.low>=2 && s.high-s.low<=15;
    }
    return s;
}
// The Adjustments overlay when enabled, else null.
const Overlay* AdjustmentsOverlay(int layout=0) {
    for(const auto& o:app.overlays) if((!layout || o.layout==layout) && LayoutRunning(o.layout) && o.kind==AdjustmentsKind && (o.place.enabled || o.place.spout)) return &o;
    return nullptr;
}
// The settings for an adjustment shown in place of o now, else null.
const AdjustmentSettings* AdjustmentInPlaceOf(const Overlay& o) {
    const auto* a=AdjustmentsOverlay(o.layout);
    return a && a->adjust.replace==o.kind && CurrentAdjustment(a->adjust).Shown()?&a->adjust:nullptr;
}
// The preview's laps: a stint since your stop on lap 4, laps of about 53.7 s, the best on lap 13.
LapSummary MakePreviewLaps() {
    LapSummary s; const double times[]={53.902,53.611,54.884,53.725,53.412,53.688,53.804,53.590,53.951,53.677};
    const double splits[]={.34,.37,.29};
    for(int i=0;i<10;++i) {
        TimedLap lap{9+i,times[i],i!=2,false,i==2,1};
        for(int k=0;k<3;++k) lap.sectors.push_back(times[i]*splits[k]+((i+k)%3-1)*.06);
        for(int r=0;r<ReferenceCount;++r) {
            lap.gap[r]=times[i]-53.55+r*.04;
            for(int k=0;k<3;++k) lap.sectorGaps[r].push_back(lap.gap[r]/3+((i+k+r)%3-1)*.05);
        }
        s.laps.push_back(std::move(lap));
    }
    s.bestSectors.assign(3,-1);
    for(const auto& lap:s.laps) for(int k=0;k<3;++k) if(lap.counted && (s.bestSectors[k]<0 || lap.sectors[k]<s.bestSectors[k])) s.bestSectors[k]=lap.sectors[k];
    s.stintLaps=13; s.stintAverage=53.734; s.best=53.412;
    return s;
}
const LapSummary& PreviewLaps() {
    static const LapSummary sample=MakePreviewLaps();
    return sample;
}
std::array<int,2> LampLevels(const Overlay& o) {
    const auto& i=o.indicators;
    const auto& signals=app.frame.indicators;
    const int dim=i.always?i.inactive:0;
    auto level=[&](bool enabled,const IndicatorLamp& lamp,bool sample) {
        if(!enabled) return 0;
        if(app.edit) return 100;
        if(app.preview) return sample?100:dim;
        if(!lamp.available) return 0;
        return lamp.Lit(app.now,i.holdMs)?100:dim;
    };
    return {level(i.abs,signals.abs,true),level(i.slip,signals.Slip(i.SpinThreshold()),!i.always || !i.abs)};
}
// A single wording and priority for both destinations. Sample values never touch the live watch.
struct RaceMessage {
    int type=-1;
    std::wstring text;
    COLORREF ink=Ink::Muted;
    int count=0;
    std::wstring second;
    COLORREF secondInk=Ink::Muted;
    const wchar_t* heading=L"RACE ALERTS";
};
RaceMessage RaceNotice(const Overlay& o) {
    const auto& w=app.watch;
    const bool demo=app.preview;
    int sample=demo && Editing(o)?o.alertSample:-1;
    if(demo && o.kind==RaceAlertsKind && sample<0)
        for(int i:{SlowAhead,AfterTraffic}) if(o.alerts[i]) { sample=i; break; }
    if(!demo && (app.stale || View(app.frame)!=ViewMode::InCar || !app.frame.connected || app.frame.pit || app.frame.replay)) return {};
    if(o.alerts[SlowAhead] && (demo?sample==SlowAhead:w.slowMetres>=0))
        return {SlowAhead,L"SLOW · "+EstimateMark()+std::to_wstring(demo?180:w.slowMetres)+L" m",Ink::Orange};
    if(SupportsRaceAlert(o.kind,FasterGroup) && o.alerts[FasterGroup] && (demo?sample==FasterGroup:w.remaining>0)) {
        const int n=demo?2:w.remaining;
        const bool passed=demo || w.passed;
        return {FasterGroup,(passed?L"Still ":L"")+std::to_wstring(n)+L" "+(demo?L"GTP":Wide(w.group))+(passed?L"":L" behind"),Ink::Accent,n};
    }
    if(o.alerts[AfterTraffic] && (!demo || sample==AfterTraffic)) {
        const bool front=demo || app.frame.time<w.ahead.showUntil;
        const bool rear=demo || app.frame.time<w.behind.showUntil;
        if(!front && !rear) return {};
        const auto line=[&](bool ahead,bool compact) {
            const auto& delta=ahead?w.ahead:w.behind;
            const double change=demo?(ahead?.4:-.2):delta.change;
            const auto number=demo?(ahead?L"14":L"7"):Wide(delta.number);
            const auto who=std::wstring(ahead?L"Ahead":L"Behind")+(number.empty()?L"":L" #"+number);
            const auto seconds=Format(std::abs(change),1)+L" s";
            RaceMessage msg;
            msg.type=AfterTraffic;
            msg.ink=change>0?Ink::Orange:Ink::Green;
            msg.heading=change>0?L"LOST IN TRAFFIC":L"GAINED IN TRAFFIC";
            msg.text=who+L" · "+(compact?(change>0?L"Lost ":L"Gained "):L"")+seconds;
            return msg;
        };
        // Relative has one line. Prefer the latest result. In the standalone
        // window both comparisons remain visible until their own expiry.
        if(o.kind==RelativeKind)
            return line(front && (!rear || demo || w.ahead.showUntil>=w.behind.showUntil),true);
        if(!front || !rear) return line(front,false);
        auto msg=line(true,true);
        const auto other=line(false,true);
        msg.heading=L"TRAFFIC DELTA";
        msg.second=other.text; msg.secondInk=other.ink;
        return msg;
    }
    return {};
}
void BuildScene(const Overlay& o,int width,int height,int dpi,std::vector<DrawCommand>& out) {
    out.clear();
    auto px=[&](int v){return MulDiv(v,dpi*o.place.scale,9600);};
    auto rect=[&](int x,int y,int w,int h){return RECT{px(x),px(y),px(x+w),px(y+h)};};
    const int titleOffset=ShowOverlayHeader(o)?0:px(32);
    auto fill=[&](RECT r,COLORREF color) { r.top-=titleOffset; r.bottom-=titleOffset; out.push_back({DrawCommand::Fill,Regular,0,r,color}); out.back().background=SurfaceInk(color); };
    auto label=[&](std::wstring text,RECT r,COLORREF color,FontId font,UINT align=DT_LEFT) {
        r.top-=titleOffset; r.bottom-=titleOffset; out.push_back({DrawCommand::Text,font,align,r,color,{},std::move(text)});
    };
    auto shape=[&](DrawCommand::Type type,RECT r,COLORREF color,int radius=3) {
        r.top-=titleOffset; r.bottom-=titleOffset; out.push_back({type,Regular,0,r,color,{static_cast<float>(px(radius))}});
        out.back().background=(type==DrawCommand::Fill || type==DrawCommand::RoundFill) && SurfaceInk(color);
    };
    // Bars like the fuel tank: 12 px of a dark track with square ends; a mark on one is 2 px wide and stands 4 px over both edges.
    constexpr int BarHeight=12;
    auto barMark=[&](int x,int top,COLORREF ink) { fill(rect(x-1,top-4,2,BarHeight+8),ink); };
    const COLORREF white=Ink::White, muted=Ink::Muted;
    out.push_back({DrawCommand::Fill,Regular,0,{0,0,width,height},TransparentContent(o)?(app.edit?TrackMapMoveKey:TrackMapTransparentKey):Ink::Panel});
    out.back().background=true;
    if(app.stale && !app.preview && o.kind!=StreamCoverKind) {
        if(o.kind==RelativeKind || o.kind==FuelKind || o.kind==PitLimiterKind || o.kind==StandingsKind)
            out.push_back({DrawCommand::Text,Bold,DT_CENTER,{0,0,width,height},Ink::Orange,{},L"NO DATA"});
        return;
    }
    if(o.kind==IndicatorsKind) {
        const auto& i=o.indicators;
        const auto levels=LampLevels(o);
        if(!levels[0] && !levels[1]) return;
        if(i.background) out.front().color=Ink::Panel;
        for(int lamp=0;lamp<2;++lamp) {
            if(!levels[lamp]) continue;
            // Reserve each enabled lamp's position even when the other is dark.
            const int slot=lamp && i.abs?1:0;
            const RECT area=rect(LampGap+(i.vertical?0:slot*(LampWidth+LampGap)),
                32+LampGap+(i.vertical?slot*(LampHeight+LampGap):0),LampWidth,LampHeight);
            const COLORREF color=IndicatorColors[lamp?i.slipColor:i.absColor].ink;
            auto ink=[&](COLORREF c) { return i.background?Mix(Ink::Panel,c,levels[lamp]/100.):c; };
            shape(DrawCommand::RoundFill,area,ink(color),6);
            label(lamp?EstimateMark()+L"SLIP":L"ABS",area,ink(RGB(12,18,26)),lamp && app.markEstimates?Bold:Hero,DT_CENTER);
        }
        return;
    }
    // Width in physical pixels, measured with the overlay's fonts exactly as DrawLabel will.
    // Most metric texts repeat between refreshes, so widths are kept until the fonts change.
    auto measure=[&](const std::wstring& text,FontId font) {
        if(!o.dc || text.empty()) return 0;
        for(const auto& [cachedFont,cachedText,width]:o.widths) if(cachedFont==font && cachedText==text) return width;
        SIZE size{}; SelectObject(o.dc,o.fonts[font]); GetTextExtentPoint32W(o.dc,text.c_str(),static_cast<int>(text.size()),&size);
        // Room for a number or name per car on the map and in the tables: with fewer, a full field pushes out the
        // widths of the previous refresh and every one is measured again.
        if(o.widths.size()>=(o.kind==TrackMapKind || IsTable(o.kind)?MaxCars+32:32)) o.widths.erase(o.widths.begin());
        o.widths.push_back({font,text,static_cast<int>(size.cx)}); return static_cast<int>(size.cx);
    };
    if(o.kind==RaceAlertsKind) {
        const auto notice=RaceNotice(o);
        const int type=notice.type;
        const auto caption=type==SlowAhead?L"SLOW CAR AHEAD":notice.heading;
        const std::wstring value=type>=0?notice.text:L"No active alerts";
        const FontId size=measure(value,Large)<=width-px(28)?Large:(measure(value,Hero)<=width-px(28)?Hero:Bold);
        if(!notice.second.empty()) {
            fill(rect(0,32,5,37),notice.ink);
            fill(rect(0,69,5,37),notice.secondInk);
            label(caption,rect(10,33,300,18),Ink::Value,SmallBold,DT_CENTER);
            label(value,rect(10,51,300,26),notice.ink,Bold,DT_CENTER);
            label(notice.second,rect(10,77,300,26),notice.secondInk,Bold,DT_CENTER);
            return;
        }
        fill(rect(0,32,5,74),notice.ink);
        label(caption,rect(10,38,300,18),Ink::Value,SmallBold,DT_CENTER);
        label(value,rect(10,54,300,45),notice.ink,size,DT_CENTER);
        return;
    }
    // Header and footer values: the left ones from the left edge, the right ones up to the right edge; labels muted,
    // values bright. Without room for all, the innermost goes first, from the side with more of them.
    o.hiddenValues={};
    auto slots=[&](const Slots& metrics,RECT band,bool header=false) {
        struct Item { int metric=0, width=0; MetricText text; std::array<int,4> parts{}; };
        const int margin=px(14),gap=px(14);
        auto collect=[&](const std::vector<int>& ids) {
            std::vector<Item> items;
            for(int id:ids) {
                Item item{id,0,Metric(id,&o)};
                if(item.text.pill!=CLR_INVALID && !item.text.parts[1].empty()) item.width=measure(item.text.parts[1],SmallBold)+px(18);
                else for(int part=0;part<4;++part) item.width+=item.parts[part]=measure(item.text.parts[part],part%2?Bold:Regular);
                if(item.width) items.push_back(std::move(item)); // Nothing to say, such as a declared wet track in the dry.
            }
            return items;
        };
        auto left=collect(metrics.left), right=collect(metrics.right);
        auto total=[&] { int sum=0; for(const auto* side:{&left,&right}) for(const auto& item:*side) sum+=item.width+gap; return sum-gap; };
        while(left.size()+right.size()>1 && total()>width-2*margin) {
            if(left.size()>=right.size()) left.pop_back(); else right.erase(right.begin());
            ++o.hiddenValues[header?0:1];
        }
        auto draw=[&](Item& item,int x) {
            auto& text=item.text;
            if(const COLORREF pill=text.pill; pill!=CLR_INVALID) {
                // A status as a pill in its color: stops needed, declared wet.
                const int middle=(band.top+band.bottom)/2; const RECT area{x,middle-px(9),x+item.width,middle+px(9)};
                shape(DrawCommand::RoundFill,{area.left,area.top+titleOffset,area.right,area.bottom+titleOffset},Mix(Ink::Band,pill,.16),9);
                label(std::move(text.parts[1]),{area.left,area.top+titleOffset,area.right,area.bottom+titleOffset},pill,SmallBold,DT_CENTER);
                return;
            }
            for(int part=0;part<4;++part) {
                if(text.parts[part].empty()) continue;
                const int w=item.parts[part];
                const COLORREF ink=part%2?(item.metric==IncidentsMetric?Ink::Orange:white):Ink::Label;
                label(std::move(text.parts[part]),{x,band.top,std::min(x+w+1,width-margin),band.bottom},ink,part%2?Bold:Regular); x+=w;
            }
        };
        int end=width-margin;
        if(header && o.kind==LapTimesKind && o.lapTimes.showReference && HasLapGaps(o.lapTimes)) {
            const std::wstring reference=LapReferenceTitles[o.lapTimes.reference];
            const int w=measure(reference,SmallBold);
            // Keep the user's configured header values intact on narrow layouts.
            if(end-w>=margin+total()+gap) {
                label(reference,{end-w,band.top,end,band.bottom},Ink::Label,SmallBold,DT_RIGHT);
                end-=w+gap;
            }
        }
        int x=margin;
        for(auto& item:left) { draw(item,x); x+=item.width+gap; }
        for(const auto& item:right) end-=item.width;
        x=std::max(margin,end-gap*std::max(0,static_cast<int>(right.size())-1));
        for(auto& item:right) { draw(item,x); x+=item.width+gap; }
    };
    // The Adjustments, in their own window or for a moment in place of this overlay, on their group's color: the
    // dial's name in that color, its value big beneath, the car's steps under it; the value before and a bar running
    // down the time left when chosen. Sizes follow the overlay's, so it fills a wide Relative as a tall Standings.
    // The Stream Cover: its picture over the whole overlay, or without one the lettering on the panel.
    if(o.kind==StreamCoverKind) {
        out.push_back({DrawCommand::Picture,Regular,o.cover.fit?1u:0u,{0,0,width,height},0,{},o.cover.image});
        return;
    }
    const auto* replacement=o.kind==AdjustmentsKind?nullptr:AdjustmentInPlaceOf(o);
    const bool inlineDial=replacement && o.kind==RelativeKind && ColumnVisible(o,DriverColumn);
    const AdjustmentSettings* inPlace=inlineDial?nullptr:replacement;
    if(o.kind==AdjustmentsKind || inPlace) {
        const auto& a=inPlace?*inPlace:o.adjust; auto s=CurrentAdjustment(a);
        // Its own window shows a sample in the preview and while overlays are moved.
        if(!s.Shown() && !inPlace && (app.preview || app.edit)) s={AbsDial,4,6,.6,1,12,true};
        if(!s.Shown()) {
            out.push_back({DrawCommand::Text,Regular,DT_CENTER,{0,0,width,height},Ink::Muted,{},L"In-car adjustments"});
        } else {
            const COLORREF ink=s.dial>=0?DialInks[GroupOf(s.dial)]:Ink::Accent;
            out[0].color=Mix(Ink::Panel,ink,inPlace?.22:.08);
            out.push_back({DrawCommand::Fill,Regular,0,{0,0,width,std::max(2,px(4))},ink});
            const std::wstring value=s.dial>=0?DialText(s.dial,s.value):s.text, was=s.dial>=0 && a.was && s.was!=s.value?L"was "+DialText(s.dial,s.was):L"";
            const int margin=width*7/100, inner=width-2*margin;
            const FontId valueFont=measure(value,DialValue)<=inner?DialValue:DialValueNarrow;
            auto lineHeight=[&](FontId font){ TEXTMETRICW m{}; if(o.dc) { SelectObject(o.dc,o.fonts[font]); GetTextMetricsW(o.dc,&m); } return static_cast<int>(m.tmHeight); };
            const int titleHeight=lineHeight(DialTitle), valueHeight=lineHeight(valueFont)*86/100, wasHeight=was.empty()?0:lineHeight(Bold);
            const int stepHeight=s.steps?std::max(px(6),height*3/100):0, gap=height*3/100;
            const int total=titleHeight+gap+valueHeight+(wasHeight?gap/2+wasHeight:0)+(stepHeight?2*gap+stepHeight:0);
            int y=std::max(px(6),(height-total)/2);
            out.push_back({DrawCommand::Text,DialTitle,DT_CENTER,{margin,y,width-margin,y+titleHeight},ink,{},s.dial>=0?std::wstring(DialName(s.dial)):s.name}); y+=titleHeight+gap;
            // The value's line has room above its digits; drawn a little higher, they sit under the name.
            const int valueTop=y-lineHeight(valueFont)*8/100;
            out.push_back({DrawCommand::Text,valueFont,DT_CENTER,{margin,valueTop,width-margin,valueTop+lineHeight(valueFont)},Ink::White,{},value}); y+=valueHeight;
            if(wasHeight) { y+=gap/2; out.push_back({DrawCommand::Text,Bold,DT_CENTER,{margin,y,width-margin,y+wasHeight},Ink::Muted,{},was}); y+=wasHeight; }
            if(stepHeight) {
                y+=2*gap; const int count=static_cast<int>(std::lround(s.high-s.low))+1, at=static_cast<int>(std::lround(s.value-s.low));
                const int space=std::max(1,px(4)), step=(inner-(count-1)*space)/count, start=(width-(count*step+(count-1)*space))/2;
                for(int i=0;i<count;++i) {
                    const int x=start+i*(step+space);
                    out.push_back({DrawCommand::RoundFill,Regular,0,{x,y,x+step,y+stepHeight},i<=at?ink:Mix(Ink::Panel,Ink::White,.14),{static_cast<float>(px(2))}});
                }
            }
            if(a.timer) {
                const int bar=std::max(2,px(3));
                out.push_back({DrawCommand::Fill,Regular,0,{0,height-bar,width,height},Mix(Ink::Panel,Ink::White,.1)});
                out.push_back({DrawCommand::Fill,Regular,0,{0,height-bar,static_cast<int>(std::lround(width*s.left)),height},ink});
            }
        }
        out.push_back({DrawCommand::Outline,Regular,0,{0,0,width,height},Ink::Border,{static_cast<float>(o.place.rounded?px(CornerRadius):0)}});
        return;
    }
    if(ShowOverlayHeader(o)) {
        fill({0,0,width,px(32)},Ink::Band);
        fill({0,px(31),width,px(32)},Ink::Line);
        slots(o.bands.headerMetrics,{0,0,width,px(31)},true);
    }
    // The footer from logical y down to the bottom.
    auto footer=[&](int y) {
        if(!FooterHeight(o)) return;
        fill({0,px(y),width,height+titleOffset},Ink::Band); fill({0,px(y),width,px(y)+std::max(1,px(1))},Ink::Line);
        slots(o.bands.footer.metrics,{0,px(y),width,height+titleOffset});
    };
    if(o.kind==TrafficKind) {
        // After irdashies' faster cars from behind: a box per car in its class colour, closest first, with its number,
        // name and gap; under it a bar that fills and turns from green to red as it closes in. Within 1.5 s the box
        // pulses. The preview shows a sample.
        const auto& t=o.traffic;
        struct Shown { std::wstring name; COLORREF color; double gap; bool closing=true,rough=false; };
        std::vector<Shown> cars;
        if(app.preview) cars={{L"#21  Luca Weber",RGB(255,218,89),.8},{L"#7  Sofia Laurent",RGB(51,206,255),1.9},{L"#14  Ben Clarke",RGB(255,218,89),2.6}};
        else for(const auto& c:o.trafficCars) {
            const auto d=std::find_if(app.session.drivers.begin(),app.session.drivers.end(),[&](const Driver& x){ return x.index==c.index; });
            if(d!=app.session.drivers.end()) cars.push_back({L"#"+Wide(d->number)+L"  "+Wide(d->name),ColorOf(d->classColor),c.gap,app.watch.Closing(c.index),c.rough});
        }
        if(cars.size()>static_cast<size_t>(t.cars)) cars.resize(t.cars);
        if(cars.empty() && app.edit) out.push_back({DrawCommand::Text,Regular,DT_CENTER,{0,px(4),width,px(32)},Ink::Muted,{},L"Faster cars behind"});
        const bool pulse=app.now/300%2==0;
        for(size_t i=0;i<cars.size();++i) {
            const auto& c=cars[i]; const int top=px(4+static_cast<int>(i)*TrafficRow);
            const RECT box{px(4),top,width-px(4),top+px(28)};
            out.push_back({DrawCommand::RoundFill,Regular,0,box,c.closing && c.gap<1.5 && pulse?Mix(c.color,Ink::White,.45):c.color,{static_cast<float>(px(4))}});
            out.push_back({DrawCommand::Text,Bold,DT_LEFT,{box.left+px(8),box.top,box.right-px(66),box.bottom},Ink::Panel,{},c.name});
            out.push_back({DrawCommand::Text,Bold,DT_RIGHT,{box.right-px(66),box.top,box.right-px(8),box.bottom},Ink::Panel,{},(c.rough?EstimateMark():L"")+Format(c.gap,1)+L" s"});
            const double share=std::clamp(1-c.gap/t.gap,0.,1.);
            out.push_back({DrawCommand::Fill,Regular,0,{box.left,box.bottom+px(2),box.left+static_cast<int>(std::lround((box.right-box.left)*share)),box.bottom+px(6)},
                RGB(static_cast<int>(std::lround(255*share)),static_cast<int>(std::lround(255*(1-share))),0)});
        }
    } else if(o.kind==RadarKind) {
        // From above, your car in the middle: metres along the lap up the radar, lanes across; guides every quarter of
        // the range. Lanes 3.4 m apart, cars 1.9 m by 4.6 m, all smaller when five lanes would not fit.
        const auto& r=o.radar; const double middle=height/2.0, perMetre=(height/2.0-px(12))/r.range;
        const double lane=std::min(3.4*perMetre,(width-px(16))/5.0), scale=std::min(1.,lane/(3.4*perMetre));
        const int centre=width/2, carWidth=std::max(px(4),static_cast<int>(std::lround(1.9*perMetre*scale))), carLength=std::max(px(8),static_cast<int>(std::lround(4.6*perMetre*scale)));
        auto along=[&](double metres) { return static_cast<int>(std::lround(middle-metres*perMetre)); };
        auto across=[&](int laneIndex) { return centre+static_cast<int>(std::lround(laneIndex*lane)); };
        for(int quarter=-4;quarter<=4;++quarter) if(quarter) {
            const int at=along(r.range*quarter/4.0);
            out.push_back({DrawCommand::DottedLine,Regular,0,{px(8),at,width-px(8),at+1},Ink::Divider});
            if(quarter==2 || quarter==4) out.push_back({DrawCommand::Text,Small,DT_RIGHT,{width-px(48),at+px(1),width-px(8),at+px(15)},Ink::Label,{},Format(r.range*quarter/4.0,0)+L" m"});
        }
        // Where the spotter has cars beside you, in red behind them.
        for(int side:{-1,1}) if(const int count=side<0?app.side.left:app.side.right) {
            const int a=across(side), b=across(side*count);
            out.push_back({DrawCommand::Fill,Regular,0,{std::min(a,b)-static_cast<int>(lane/2),along(RadarTracker::Overlap),std::max(a,b)+static_cast<int>(lane/2),along(-RadarTracker::Overlap)},Mix(Ink::Panel,Ink::SideRed,.35)});
        }
        auto car=[&](int laneIndex,double metres,double offset=0) {
            const int x=across(laneIndex)+static_cast<int>(std::lround(offset*lane)), y=along(metres);
            return RECT{x-carWidth/2,y-carLength/2,x-carWidth/2+carWidth,y-carLength/2+carLength};
        };
        const RadarCar* nearest[2]{};
        for(const auto& c:o.radarCars) {
            if(std::abs(c.metres)>r.range+2.3) continue;
            const auto driver=std::find_if(app.session.drivers.begin(),app.session.drivers.end(),[&](const Driver& d){ return d.index==c.index; });
            const COLORREF color=driver!=app.session.drivers.end()?ColorOf(driver->classColor):Ink::Muted;
            out.push_back({DrawCommand::RoundFill,Regular,0,car(c.lane,c.metres,c.offset),color,{static_cast<float>(px(2))}});
            // The nearest ahead and behind in any lane, also one that has just passed you or you it, not one beside you.
            if(std::abs(c.metres)>RadarTracker::CarLength) { auto& n=nearest[c.metres<0]; if(!n || std::abs(c.metres)<std::abs(n->metres)) n=&c; }
        }
        // Your car, outlined in yellow as on the track map.
        const RECT own=car(0,0);
        out.push_back({DrawCommand::RoundFill,Regular,0,own,Mix(Ink::Panel,Ink::Yellow,.3),{static_cast<float>(px(2))}});
        out.push_back({DrawCommand::Outline,Regular,0,own,Ink::Yellow,{static_cast<float>(px(2)),static_cast<float>(std::max(1,px(2)))}});
        // The gap to the nearest car ahead and behind, bumper to bumper, beside it on the outer side: the lap distance
        // is between the cars' middles, a car's length more.
        if(r.distances) for(const auto* n:nearest) if(n && std::abs(n->metres)<=r.range) {
            const RECT at=car(n->lane,n->metres,n->offset); const double gap=std::max(0.,std::abs(n->metres)-RadarTracker::CarLength);
            const bool left=n->lane+n->offset<0; const int level=(at.top+at.bottom)/2;
            const RECT box=left?RECT{at.left-px(60),level-px(8),at.left-px(4),level+px(8)}:RECT{at.right+px(4),level-px(8),at.right+px(60),level+px(8)};
            out.push_back({DrawCommand::Text,SmallBold,static_cast<UINT>(left?DT_RIGHT:DT_LEFT),box,Ink::White,{},EstimateMark()+Format(gap,gap<10?1:0)+L" m"});
        }
    } else if(o.kind==SideWarningKind) {
        // Both bars side by side, the left one first. A car beside you turns its side red, two cars make two stripes;
        // an amber block shows where the car is along yours, higher when it is ahead. Grey while there is none,
        // which shows only while overlays are placed or previewed.
        const auto& side=app.side; const int bar=width/2;
        for(int s=0;s<2;++s) {
            const int count=s?side.right:side.left; const double at=s?side.rightAt:side.leftAt;
            const RECT r{s*bar,0,(s+1)*bar,height};
            if(!count) { out.push_back({DrawCommand::Fill,Regular,0,r,Ink::HatchGrey}); continue; }
            if(count==1) out.push_back({DrawCommand::Fill,Regular,0,r,Ink::SideRed});
            else {
                const int stripe=(bar-std::max(1,bar/7))/2;
                out.push_back({DrawCommand::Fill,Regular,0,{r.left,0,r.left+stripe,height},Ink::SideRed});
                out.push_back({DrawCommand::Fill,Regular,0,{r.right-stripe,0,r.right,height},Ink::SideRed});
            }
            if(o.sideCar && std::isfinite(at)) {
                // The bar spans 7 m ahead to 7 m behind the middle of your car; the block is a car's 4.5 m long.
                const int middle=height/2-static_cast<int>(std::lround(std::clamp(at,-7.,7.)/7*height/2)), half=static_cast<int>(std::lround(height*4.5/28));
                out.push_back({DrawCommand::Fill,Regular,0,{r.left,std::max(0,middle-half),r.right,std::min(height,middle+half)},Ink::Orange});
            }
        }
    } else if(o.kind==TrackMapKind) {
#include "TrackMapScene.inc"
    } else if(IsTable(o.kind)) {
        const auto columns=VisibleColumns(o); int headerX=12;
        if(ProgressHeight(o)) {
            // Like the fuel tank: the session done in the accent color on a dark track, the percentage after it.
            const double progress=SessionProgress(); const int left=px(14), right=width-px(58), top=px(39);
            // The part still to drive is hatched, in neutral grey since it isn't a warning like missing fuel.
            const int done=left+static_cast<int>((right-left)*progress);
            fill({left,top,done,top+px(10)},Ink::Accent);
            if(done<right) out.push_back({DrawCommand::Hatch,Regular,0,{done,top-titleOffset,right,top+px(10)-titleOffset},Ink::HatchGrey,{static_cast<float>(Ink::BarBack)}});
            label(Format(progress*100,0)+L" %",{right,px(32),width-px(14),px(56)},Ink::Muted,Small,DT_RIGHT);
        }
        if(o.table.columnHeaders) for(int id:columns) {
            if(id==SectorsColumn && SectorCount()) {
                for(int i=0;i<SectorCount()*o.table.sectorParts;++i) label(SectorColumnTitle(i,o.table.sectorParts),rect(headerX+i*(o.table.sectorParts==3?54:62),34+ProgressHeight(o),(o.table.sectorParts==3?54:62)-8,24),Ink::Label,Regular,DT_RIGHT);
                headerX+=ColumnWidth(o,id); continue;
            }
            if(id==TopSpeedColumn && TopSpeedBoth(o.table)) {
                const int step=ColumnWidth(o,id)/2;
                for(int i=0;i<2;++i) label(i?L"TOP SES":L"TOP LAP",rect(headerX+i*step,34+ProgressHeight(o),step-8,24),Ink::Label,Regular,DT_RIGHT);
                headerX+=2*step; continue;
            }
            label(ColumnTitle(id),rect(headerX,34+ProgressHeight(o),ColumnWidth(o,id)-8,24),Ink::Label,Regular,Columns[id].align); headerX+=ColumnWidth(o,id); }
        int y=TableRowsTop(o);
        static const std::vector<Row> noRows; static const std::vector<StandingsGroup> noGroups;
        const auto& rows=o.kind==RelativeKind?RelativeRows(o):noRows;
        const auto& groups=o.kind==StandingsKind?StandingsGroups(o):noGroups;
        const bool rowsEmpty=o.kind==RelativeKind?rows.empty():std::none_of(groups.begin(),groups.end(),[](const StandingsGroup& group){return !group.rows.empty();});
        // In the compact layout, let the group use our normally empty gap and the end of our name.
        const auto driverCol=std::find(columns.begin(),columns.end(),DriverColumn);
        const bool adjacentGap=driverCol!=columns.end() && driverCol+1!=columns.end() && driverCol[1]==GapColumn;
        const auto notice=o.kind==RelativeKind?RaceNotice(o):RaceMessage{};
        const bool bookmark=!app.preview && app.bookmarked && GetTickCount64()-app.bookmarked<1400;
        // Every other row a little lighter; the own row then takes a stronger blue, and lighter text where it was dim.
        const bool alternate=app.alternateRows; const COLORREF lighter=AlternateRowInk();
        auto drawRow=[&](const Row& r,bool shaded) {
            auto onRow=[&](COLORREF ink) {
                if(!alternate || !r.player) return ink;
                return ink==Ink::Accent?Ink::OwnAccent:(ink==Ink::Muted || ink==Ink::Label?Ink::Value:ink);
            };
            if(r.pitExit) {
                // The own row's highlight, faded: no position, as later stops can still change it; its place in the list says
                // where you rejoin, the text what the stop costs and the gaps to the cars around it.
                const auto& rejoin=PitExit(); int x=12;
                fill({0,px(y),width,px(y+27)},Ink::PitExitRow);
                if(o.table.classColors) fill(rect(0,y,3,27),ColorOf(r.driver.classColor));
                if(std::find(columns.begin(),columns.end(),PositionColumn)!=columns.end()) x+=ColumnWidth(o,PositionColumn);
                // The cars above and below are the neighbours; the row gives the gaps to them.
                const bool byClass=o.table.standings.separateClasses;
                const double front=byClass?(rejoin.classAhead>=0?rejoin.classAheadGap:-1):(rejoin.overallAhead>=0?rejoin.overallAheadGap:-1);
                const double back=byClass?(rejoin.classBehind>=0?rejoin.classBehindGap:-1):(rejoin.overallBehind>=0?rejoin.overallBehindGap:-1);
                std::wstring text=L"PIT EXIT  ·  "+EstimateMark()+Format(rejoin.loss,0)+L" s"+(app.pitExitPartial?L"?":L"");
                if(byClass && !PitRange().empty()) text+=L"  ·  "+PitRange();
                if(front>=0) text+=L"  ·  "+Format(front,1)+L" s to the car ahead";
                if(back>=0) text+=L"  ·  "+Format(back,1)+L" s to the car behind";
                label(std::move(text),rect(x,y,OverlayWidth(o)-x-12,27),Ink::Accent,Regular);
                y+=27; return;
            }
            fill({0,px(y),width,px(y+27)},r.player?(alternate?Ink::OwnRowStrong:Ink::OwnRow):(shaded?lighter:Ink::Panel));
            if(o.table.classColors) fill(rect(0,y,3,27),ColorOf(r.driver.classColor));
            COLORREF color=white;
            const bool lapColors=o.kind==RelativeKind && o.table.lapColors && app.session.type=="Race" && !r.player;
            if(lapColors && r.lapDifference>0) color=Ink::LapsAhead;
            if(lapColors && r.lapDifference<0) color=Ink::LapsBehind;
            int x=12;
            for(int id:columns) {
                const int w=ColumnWidth(o,id), inner=w-8; Cell cell{{},color};
                if(id==SectorsColumn && r.driver.paceCar) { x+=w; continue; }
                if(id==SectorsColumn) {
                    const int count=SectorCount();
                    if(!count) label(L"No SDK splits",rect(x,y,inner,27),onRow(Ink::Muted),Small);
                    const int parts=o.table.sectorParts,step=parts==3?54:62;
                    const int reference=ReferenceCar(app.frame);
                    for(int i=0;i<count*parts;++i) {
                        const double value=SectorColumnTime(r.driver.index,i,parts); const RECT box=rect(x+i*step,y,step-8,27);
                        std::wstring text=Format(value,2); COLORREF ink=SectorColumnColor(r.driver.index,i,parts);
                        if(value>0 && o.table.sectorGap==1) {
                            // The class's best in purple; everyone else by how far off it.
                            const double best=SectorColumnClassBest(r.driver.index,i,parts);
                            ApplyClassGap(value,best,app.preview,text,ink);
                        } else if(value>0 && o.table.sectorGap==2 && r.driver.index!=reference) {
                            // Against yours: green where they were slower, red where faster.
                            const double mine=SectorColumnTime(reference,i,parts);
                            if(mine>0) { text=SignedSeconds(value-mine,2); ink=value-mine>5e-4?Ink::Green:(value-mine<-5e-4?Ink::Red:Ink::Value); }
                        }
                        label(std::move(text),box,onRow(ink),SmallBold,DT_RIGHT);
                    }
                    x+=w; continue;
                }
                if(id==TopSpeedColumn && TopSpeedBoth(o.table)) {
                    if(!r.driver.paceCar) for(int i=0;i<2;++i) {
                        Cell speed{{},color}; TopSpeedCell(r,i==1,speed);
                        label(std::move(speed.text),rect(x+i*w/2,y,w/2-8,27),onRow(speed.ink),speed.font,DT_RIGHT);
                    }
                    x+=w; continue;
                }
                RenderCell(id,r,o,cell);
                if(o.kind==RelativeKind && r.player && id==GapColumn && notice.type>=0) {
                    if(!o.table.showDriver && notice.type==FasterGroup) cell.text=std::to_wstring(notice.count)+L"×";
                    else if(o.table.showDriver && (!bookmark || notice.type==SlowAhead) && (adjacentGap || notice.type==FasterGroup)) cell.text.clear();
                }
                if(o.kind==RelativeKind && r.player && id==DriverColumn) {
                    if(bookmark && notice.type!=SlowAhead) {
                        cell.text=L"BOOKMARKED"; cell.ink=Ink::Accent;
                    } else if(notice.type>=0) {
                        if(adjacentGap && cell.badge.empty()) {
                            const int right=x+inner+ColumnWidth(o,GapColumn);
                            RECT box=rect(x,y,right-x,27);
                            const int room=box.right-measure(notice.text,Bold)-px(10);
                            const bool keepName=room>box.left+px(32);
                            if(keepName) {
                                RECT name=box; name.right=room;
                                label(std::move(cell.text),name,onRow(cell.ink),cell.font);
                                box.left=room+px(8);
                            }
                            label(notice.text,box,onRow(notice.ink),Bold,DT_RIGHT);
                            x+=w; continue;
                        }
                        cell.text=notice.text; cell.ink=notice.ink;
                        if(measure(cell.text,Bold)>px(inner)) cell.font=SmallBold;
                    } else if(!app.preview && r.driver.index==app.frame.player && inlineDial) {
                        const auto a=CurrentAdjustment(*replacement);
                        cell.text=a.dial>=0?std::wstring(DialName(a.dial))+L" "+DialText(a.dial,a.value):a.text;
                        cell.ink=Ink::Accent; cell.font=SmallBold;
                    }
                }
                if(cell.box==Cell::Ringed) {
                    const int left=x+(inner-19)/2;
                    out.push_back({DrawCommand::Ring,cell.font,0,{px(left),px(y+4)-titleOffset,px(left+19),px(y+23)-titleOffset},cell.ink,{std::max(1.f,1.6f*px(100)/100.f)},std::move(cell.text)});
                } else if(cell.box!=Cell::Plain) {
                    const RECT area=rect(x,y+5,inner,17);
                    shape(cell.box==Cell::Filled?DrawCommand::RoundFill:DrawCommand::Outline,area,cell.boxColor);
                    label(std::move(cell.text),area,cell.ink,cell.font,DT_CENTER);
                } else {
                    int left=x;
                    if(cell.logo>=0) { const RECT icon=rect(x,y+4,19,19); out.push_back({DrawCommand::Logo,Regular,0,{icon.left,icon.top-titleOffset,icon.left+icon.bottom-icon.top,icon.bottom-titleOffset},Ink::Brand,{static_cast<float>(cell.logo)}}); left+=25; }
                    else if(!cell.icon.empty()) { const RECT icon=rect(x,y+5,17,17); shape(DrawCommand::RoundFill,icon,Ink::IconBack); label(std::move(cell.icon),icon,Ink::Label,SmallBold,DT_CENTER); left+=23; }
                    RECT text=rect(left,y,x+inner-left,27);
                    if(!cell.badge.empty()) {
                        // The name shrinks (with an ellipsis) so the badge always fits behind it.
                        const int badgeWidth=measure(cell.badge,SmallBold)+px(10), gap=px(6);
                        text.right=std::min(text.left+measure(cell.text,cell.font)+1,text.right-badgeWidth-gap);
                        const RECT badge{text.right+gap,px(y+6),text.right+gap+badgeWidth,px(y+21)};
                        shape(DrawCommand::RoundFill,badge,cell.badgeFill); label(std::move(cell.badge),badge,cell.badgeInk,SmallBold,DT_CENTER);
                    }
                    label(std::move(cell.text),text,onRow(cell.ink),cell.font,Columns[id].align);
                }
                x+=w;
            }
            y+=27;
        };
        if(o.kind==RelativeKind) {
            const auto reference=std::find_if(rows.begin(),rows.end(),[](const Row& row){return row.player;});
            if(reference!=rows.end()) y+=(o.table.rows/2-static_cast<int>(reference-rows.begin()))*27;
            // Counted from the own row in the middle, empty places too, so the pattern keeps still as cars come and go.
            const int top=TableRowsTop(o), middle=o.table.rows/2;
            auto shaded=[&](int place) { return alternate && std::abs(place-middle)%2==1; };
            const int first=(y-top)/27, last=first+static_cast<int>(rows.size());
            if(!rowsEmpty) for(int place=0;place<o.table.rows;++place) if(shaded(place) && (place<first || place>=last)) fill({0,px(top+place*27),width,px(top+place*27+27)},lighter);
            for(const auto& row:rows) drawRow(row,shaded((y-top)/27));
        }
        else for(const auto& group:groups) {
            if(o.table.standings.separateClasses) {
                // A band in the darkened class color; the class name on the full color, then the chosen values.
                const COLORREF color=ColorOf(group.color);
                auto mix=[](COLORREF a,COLORREF b,double t){ return RGB(std::lround(GetRValue(a)*(1-t)+GetRValue(b)*t),std::lround(GetGValue(a)*(1-t)+GetGValue(b)*t),std::lround(GetBValue(a)*(1-t)+GetBValue(b)*t)); };
                fill({0,px(y),width,px(y+25)},mix(Ink::Panel,color,.18)); out.back().background=true;
                auto name=Wide(group.name); const int tagWidth=std::min(measure(name,Bold)+px(24),width/2);
                fill({0,px(y),tagWidth,px(y+25)},color);
                const bool light=299*GetRValue(color)+587*GetGValue(color)+114*GetBValue(color)>140000;
                label(std::move(name),{px(12),px(y),tagWidth-px(6),px(y+25)},light?Ink::Panel:RGB(255,255,255),Bold);
                int cars=0; const int sof=ClassSof(group.classId,cars), average=ClassAverageRating(group.classId);
                std::vector<std::pair<std::wstring,std::wstring>> values; // Label and value, either may be empty.
                const auto& show=o.table.classHeader;
                if(app.session.type=="Race" && (o.table.showGap || o.table.interval))
                    values.push_back({L"",o.table.standings.liveGaps?L"LIVE":L"LINE"});
                if(show[0]) values.push_back({L"",std::to_wstring(cars)+(cars==1?L" car":L" cars")});
                if(show[1] && sof>0) values.push_back({L"SOF ",std::to_wstring(sof)});
                if(show[2] && average>0) values.push_back({L"\u00D8 iR ",std::to_wstring(average)});
                if(show[3] && group.best>0) values.push_back({L"Best ",Lap(group.best)});
                int x=tagWidth+px(12);
                for(size_t i=0;i<values.size() && x<width-px(12);++i) {
                    if(i) { const std::wstring dot=L"  \u00B7  "; const int w=measure(dot,Small); label(dot,{x,px(y),std::min(x+w+1,width-px(12)),px(y+25)},Ink::Label,Small); x+=w; }
                    if(!values[i].first.empty()) { const int w=measure(values[i].first,Small); label(values[i].first,{x,px(y),std::min(x+w+1,width-px(12)),px(y+25)},Ink::Label,Small); x+=w; }
                    const int w=measure(values[i].second,SmallBold); label(values[i].second,{x,px(y),std::min(x+w+1,width-px(12)),px(y+25)},Ink::White,SmallBold); x+=w;
                }
                y+=25;
            }
            int previous=0, place=0; // Starts anew under each class header.
            for(const auto& row:group.rows) {
                // The pit exit row is not a place: skipped places are counted between real cars only.
                if(row.pitExit) { drawRow(row,false); continue; }
                const int position=o.table.standings.separateClasses?row.car.classPosition:row.car.position;
                const bool skipped=previous && position>previous+1;
                drawRow(row,alternate && place++%2==1);
                if(skipped) out.push_back({DrawCommand::DottedLine,Regular,0,{px(12),px(y-27)-titleOffset,width-px(12),px(y-27)-titleOffset+1},Ink::Divider});
                previous=position;
            }
        }
        if(rowsEmpty) label(L"Waiting for driver and position data …",rect(12,TableRowsTop(o)+16,335,28),muted,Regular);
        footer(o.kind==RelativeKind?TableRowsTop(o)+o.table.rows*27:y+(rowsEmpty?54:0));
    } else if(o.kind==FuelKind) {
        const auto& p=Plan(); const auto& f=app.frame; const auto& on=o.fuel.display;
        const auto basis=BasisEstimate(p); const double burn=basis.samples?basis.consumption:-1;
        const auto window=FuelWindow();
        // A chosen consumption figure as the panel and the strip show it: its heading, with the laps it has while
        // short of them, and its value in the figure's colour; the one the plan uses in the accent.
        struct FigureCell { std::wstring heading, value; COLORREF ink; };
        auto figureCell=[&](int i) {
            const auto& figure=FuelFigures[i]; const auto& estimate=p.estimates[figure.metric];
            const COLORREF ink=figure.metric==BasisMetric()?Ink::Accent:(figure.metric==static_cast<int>(FuelMetric::Minimum)?Ink::Green:(figure.metric==static_cast<int>(FuelMetric::Maximum)?Ink::Red:(figure.metric==static_cast<int>(FuelMetric::QualifyMaximum)?Ink::Orange:Ink::White)));
            static constexpr int laps[]={0,10,5,0,0,0,3,0};
            static_assert(std::size(laps)==FuelMetricCount);
            const bool partial=estimate.samples>0 && estimate.samples<laps[figure.metric];
            return FigureCell{partial?std::wstring(figure.heading)+L" ("+std::to_wstring(estimate.samples)+L")":figure.heading,estimate.samples?Format(estimate.consumption,2):L"—",partial?Ink::Muted:ink};
        };
        const bool open=window.status==PitWindowStatus::Open, noStop=window.status==PitWindowStatus::NoStopNeeded, extraStop=window.status==PitWindowStatus::ExtraStopNeeded;
        const bool tankKnown=f.fuelKnown && std::isfinite(f.fuel) && f.fuel>=0;
        const double capacity=app.session.fuelCapacity; const bool capacityKnown=std::isfinite(capacity) && capacity>0;
        // Needed and refuel keep the reserve at the finish; so do the targets to the finish, not those to a stop.
        const double reserve=ReserveLitres(burn);
        const double range=tankKnown && burn>0?f.fuel/burn:-1, refuel=burn>0?basis.add:-1, needed=burn>0 && p.lapsToFinish>=0?burn*p.lapsToFinish+reserve:-1;
        const bool refuelFits=refuel>=0 && (!capacityKnown || refuel<=capacity);
        // Fuel still to add is a stop to make: orange while it fits in the tank, red beyond it, green with nothing to add.
        const COLORREF refuelInk=refuel<0?Ink::Muted:(refuel==0?Ink::Green:(refuelFits?Ink::Orange:Ink::Red));
        // At the finish at the current consumption: spare when no stop is needed any more, else missing; a small
        // shortfall can be saved instead, up to a tenth of the average.
        const double atFinish=tankKnown && burn>0?window.fuelAtEnd:std::numeric_limits<double>::quiet_NaN();
        // With a reserve below zero, no stop needed can still mean arriving short: that much to save on the way.
        const double planned=tankKnown && burn>0?FuelAtFinish(window,burn):std::numeric_limits<double>::quiet_NaN();
        const bool toSave=std::isfinite(atFinish) && atFinish>=0 && planned<0;
        const bool spare=std::isfinite(atFinish) && atFinish>=0 && !toSave;
        const double save=std::isfinite(atFinish) && atFinish<0 && p.lapsToFinish>0?-atFinish/p.lapsToFinish:-1;
        const bool saveable=save>0 && save<=.1*burn;
        const int current=f.lapCompleted>=0?f.lapCompleted+1:-1, finishLap=FuelFinishLap();
        auto lap=[](int number){ return number>0?L"L"+std::to_wstring(number):std::wstring(L"—"); };
        // Targets: the most fuel per lap that still reaches the latest stop, or the finish when no stop is needed.
        // Outside races, as in practice or testing, the laps the fuel lasts at the average, counted at the line, and
        // the most fuel per lap for laps more or less than that.
        const bool onFuel=!app.preview && !app.session.type.empty() && app.session.type!="Race";
        const int fuelLaps=onFuel && range>=0?static_cast<int>(std::floor(range+f.lapPct+1e-9)):-1;
        const int targetLap=onFuel?(fuelLaps>0 && current>0?current+fuelLaps-1:-1):(open?window.lastLap:(noStop?finishLap:-1));
        const double targetDistance=onFuel?(fuelLaps>=0?fuelLaps-f.lapPct:-1):(open?window.lastLap-(f.lapCompleted+f.lapPct):(noStop?p.lapsToFinish:-1));
        const double kept=!onFuel && !open && noStop?reserve:0;
        auto target=[&](int extra){ const double distance=targetDistance+extra; return tankKnown && (onFuel?fuelLaps>=0:targetDistance>0) && distance>.05 && f.fuel>kept?(f.fuel-kept)/distance:-1.0; };
        auto lapsOnFuel=[&](int extra,bool main) {
            const int laps=std::max(0,fuelLaps+extra);
            return std::to_wstring(laps)+(laps==1?L" lap":L" laps")+(main?L" on fuel":L"");
        };
        auto targetInk=[&](double value){ return value<0 || burn<=0?Ink::Muted:(value>=burn?Ink::Green:(value>=.9*burn?Ink::Yellow:Ink::Red)); };
        auto litres=[](double value,bool plus=false){ return value<0?std::wstring(L"—"):(plus?L"+":L"")+Format(value,1)+L" L"; };
        const int W=OverlayWidth(o); int y=32;
        const bool classLeader=on[ClassLeaderOption];
        if(o.fuel.strip) {
            int n=0;
            auto item=[&](const wchar_t* head,std::wstring value,COLORREF ink) {
                const int x=n++*FuelStripCell; if(x) fill(rect(x,y+1,1,48),Ink::Line);
                label(head,rect(x+12,y+6,FuelStripCell-16,16),Ink::Label,Small); label(std::move(value),rect(x+12,y+21,FuelStripCell-16,24),ink,Bold);
            };
            for(int id:o.fuel.order) if(on[id]) switch(id) {
            case TankModule: item(L"TANK",litres(tankKnown?f.fuel:-1),white); item(L"RANGE",range>=0?Format(range,1)+L" laps":L"—",Ink::Accent); break;
            case FiguresModule:
                for(int i=0;i<FuelMetricCount;++i) if(o.fuel.figures[i]) { auto cell=figureCell(i); item(cell.heading.c_str(),std::move(cell.value),cell.ink); }
                break;
            case RefuelCard:
                if(toSave) item(L"TO SAVE",litres(-planned),Ink::Orange);
                else if(spare) item(L"AT FINISH",SignedLitres(planned),Ink::Green);
                else item(L"REFUEL",litres(refuel,true),refuelInk);
                break;
            case WindowCard: item(L"BOX BY",open?lap(window.lastLap):L"—",white); break;
            case TargetRow:
                if(onFuel) item(L"ON FUEL",fuelLaps>=0?lapsOnFuel(0,false):L"—",Ink::Accent);
                else item(L"TARGET",target(0)>=0?Format(target(0),2):L"—",targetInk(target(0)));
                break;
            case OneLongerRow: item(L"+1 LAP",target(1)>=0?Format(target(1),2):L"—",targetInk(target(1))); break;
            case LeaderDistanceModule: item(classLeader?L"CLASS P1":L"LEADER LAPS",LeaderDistanceValue(classLeader),Ink::Accent); break;
            case OwnLapsModule: {
                // Your own finishing lap first; how many laps fewer than the leader in its own labelled cell.
                const int laps=OwnFinishLaps(), fewer=OwnLapsFewer(classLeader);
                item(L"YOUR LAPS",laps<0?L"—":std::to_wstring(laps),Ink::Accent);
                item(classLeader?L"VS CLASS P1":L"VS LEADER",fewer<0?L"—":(fewer>0?L"−"+std::to_wstring(fewer)+(fewer==1?L" lap":L" laps"):L"lead lap"),fewer<0?Ink::Muted:(fewer>0?Ink::Orange:Ink::Green));
                break;
            }
            case WhiteFlagTimeModule: item(L"FINAL LAP",WhiteFlagTimeValue(),white); break;
            case PitExitModule: item(L"PIT EXIT",PitExit().valid?EstimateMark()+L"P"+std::to_wstring(PitExit().classPosition):L"—",Ink::Accent); break;
            default: break;
            }
            y+=50;
        } else {
            const auto shown=FuelShown(o); const int figures=static_cast<int>(std::count(o.fuel.figures.begin(),o.fuel.figures.end(),true));
            for(size_t k=0;k<shown.size();++k) {
                const int id=shown[k], next=k+1<shown.size()?shown[k+1]:-1;
                // A line above each module that has none of its own; the consumption figures close with one.
                auto separator=[&]{ if(y>32 && (!k || shown[k-1]!=FiguresModule)) fill(rect(0,y,W,1),Ink::Line); };
                if(id==PitExitModule) {
                    // Box now: class position and the car ahead at the rejoin point, with the time lost.
                    separator();
                    const auto& r=PitExit();
                    label(r.valid?L"PIT EXIT  ·  "+EstimateMark()+Format(r.loss,0)+L" s"+(app.pitExitPartial?L"?":L""):L"PIT EXIT",rect(16,y,W/2,32),Ink::Label,Small);
                    const std::wstring position=r.valid?L"P"+std::to_wstring(r.classPosition):L"—", ahead=PitRange().empty()?PitExitAhead():PitRange();
                    const int w=measure(position,Bold);
                    label(position,{px(W-16)-w,px(y),px(W-16),px(y+32)},Ink::Accent,Bold);
                    if(!ahead.empty()) label(ahead,{px(W/2),px(y),px(W-16)-w-px(8),px(y+32)},Ink::Muted,Small,DT_RIGHT);
                    y+=32;
                }
                if(id==LeaderDistanceModule || id==WhiteFlagTimeModule) {
                    // One value row each, like Weather's precipitation.
                    separator();
                    label(id==LeaderDistanceModule?(classLeader?L"CLASS LEADER LAPS AT FINISH":L"LEADER LAPS AT FINISH"):L"TIME LEFT AT LEADER'S FINAL LAP",rect(16,y,W-150,32),Ink::Label,Small);
                    label(id==LeaderDistanceModule?LeaderDistanceValue(classLeader)+L" laps":WhiteFlagTimeValue(),rect(W-142,y,126,32),id==LeaderDistanceModule?Ink::Accent:white,Bold,DT_RIGHT);
                    y+=32;
                }
                if(id==OwnLapsModule) {
                    // Lapped: how many laps fewer than the leader, so the fuel needed is not read off the leader's laps.
                    separator();
                    const int laps=OwnFinishLaps(), fewer=OwnLapsFewer(classLeader);
                    const std::wstring value=laps>=0?std::to_wstring(laps)+L" laps":L"—";
                    label(L"YOUR LAPS AT FINISH",rect(16,y,W-150,32),Ink::Label,Small);
                    label(value,rect(W-142,y,126,32),Ink::Accent,Bold,DT_RIGHT);
                    if(fewer>0) label(std::to_wstring(fewer)+(fewer==1?L" lap":L" laps")+(classLeader?L" fewer than class leader":L" fewer than leader"),
                        {px(16)+measure(L"YOUR LAPS AT FINISH",Small)+px(12),px(y),px(W-16)-measure(value,Bold)-px(10),px(y+32)},Ink::Orange,Small,DT_RIGHT);
                    y+=32;
                }
                if(id==TankModule) {
                    separator();
                    label(L"IN TANK",rect(16,y+10,150,16),Ink::Label,Small); label(L"RANGE",rect(W-166,y+10,150,16),Ink::Label,Small,DT_RIGHT);
                    const std::wstring fuel=tankKnown?Format(f.fuel,1):L"—", laps=range>=0?Format(range,1):L"—";
                    const int fuelWidth=measure(fuel,Large), unitWidth=measure(L"laps",Regular), lapsWidth=measure(laps,Large), end=px(W-16);
                    label(fuel,{px(16),px(y+24),px(16)+fuelWidth+1,px(y+68)},white,Large);
                    label(L"L",{px(21)+fuelWidth,px(y+38),px(60)+fuelWidth,px(y+64)},Ink::Label,Regular);
                    label(L"laps",{end-unitWidth,px(y+38),end,px(y+64)},Ink::Label,Regular);
                    label(laps,{end-unitWidth-px(5)-lapsWidth,px(y+24),end-unitWidth-px(5)+1,px(y+68)},Ink::Accent,Large);
                    // The bar spans the tank (or more fuel when the finish needs more): fuel in it, fuel missing to the finish, and the finish mark.
                    const int left=16,span=W-32,top=y+74; const double scale=std::max({capacityKnown?capacity:0.0,needed,tankKnown?f.fuel:0.0});
                    fill(rect(left,top,span,BarHeight),Ink::BarBack);
                    auto at=[&](double value){ return left+static_cast<int>(span*std::clamp(value/scale,0.0,1.0)); };
                    if(scale>0 && tankKnown) fill(rect(left,top,at(f.fuel)-left,BarHeight),Ink::Accent);
                    if(scale>0 && spare && needed>=0) fill(rect(at(needed),top,at(f.fuel)-at(needed),BarHeight),Ink::Green);
                    if(scale>0 && tankKnown && needed>f.fuel) out.push_back({DrawCommand::Hatch,Regular,0,{px(at(f.fuel)),px(top)-titleOffset,px(at(needed)),px(top+BarHeight)-titleOffset},Ink::HatchFore,{static_cast<float>(Ink::HatchBack)}});
                    if(scale>0 && needed>=0) barMark(at(needed),top,RGB(255,255,255));
                    // Legend: in tank on the left, missing or spare in the middle, needed on the right, like the bar reads.
                    auto key=[&](int x,COLORREF ink,bool mark,std::wstring text,int width) {
                        if(mark) fill({x,px(y+96),x+px(2),px(y+106)},ink); else fill({x,px(y+97),x+px(8),px(y+105)},ink);
                        const int left=x+px(mark?7:13); label(std::move(text),{left,px(y+92),left+width+1,px(y+110)},Ink::Muted,Small);
                    };
                    key(px(16),Ink::Accent,false,L"In tank",measure(L"In tank",Small));
                    std::wstring middle; COLORREF middleInk=Ink::Missing;
                    if(tankKnown && needed>f.fuel) middle=L"Missing "+litres(needed-f.fuel);
                    if(spare) { middle=L"Spare "+litres(planned); middleInk=Ink::Green; }
                    if(toSave) { middle=L"Save "+litres(-planned); middleInk=Ink::Orange; }
                    if(!middle.empty()) { const int size=measure(middle,Small); key((px(W)-size-px(13))/2,middleInk,false,std::move(middle),size); }
                    if(needed>=0) {
                        std::wstring text=L"Needed "+litres(needed)+L" · "+(reserve!=0?L"reserve "+SignedLitres(reserve):Format(p.lapsToFinish,1)+L" laps"); const int size=measure(text,Small);
                        key(px(W-16)-size-px(7),RGB(255,255,255),true,std::move(text),size);
                    }
                    y+=112;
                }
                if(id==FiguresModule) {
                    fill(rect(0,y,W,1),Ink::Line);
                    for(int i=0,index=0;i<FuelMetricCount;++i) if(o.fuel.figures[i]) {
                        const int left=W*index/figures,cell=W*(index+1)/figures-left; ++index;
                        if(left) fill(rect(left,y+1,1,50),Ink::Line);
                        auto figure=figureCell(i);
                        label(std::move(figure.heading),rect(left,y+7,cell,16),Ink::Label,Small,DT_CENTER);
                        label(std::move(figure.value),rect(left,y+23,cell,22),figure.ink,Bold,DT_CENTER);
                    }
                    fill(rect(0,y+51,W,1),Ink::Line); y+=52;
                }
                if(id==HistoryModule) {
                    separator();
                    label(L"CONSUMPTION  ·  LAST 10 LAPS",rect(16,y+8,W/2,16),Ink::Label,Small);
                    const int n=p.historyCount,top=y+30,chart=56,gap=6,bar=(W-32-9*gap)/10;
                    if(!n) label(L"Waiting for complete laps",rect(16,top,W-32,chart),Ink::Muted,Regular,DT_CENTER);
                    else {
                        // The scale starts a little below the lowest lap, so differences of a few percent stay visible.
                        double low=burn>0?burn:p.history[0].burn,high=low; int lastCounted=-1; const FuelLap* caution=nullptr;
                        for(int i=0;i<n;++i) { low=std::min(low,p.history[i].burn); high=std::max(high,p.history[i].burn); if(p.history[i].counted) lastCounted=i; }
                        low=std::max(0.0,low-std::max(.2*(high-low),.04*high)); high*=1.02;
                        auto barTop=[&](double value){ return top+chart-std::max(2,static_cast<int>(chart*(value-low)/(high-low))); };
                        for(int i=0;i<n;++i) {
                            const auto& l=p.history[i]; const int x=16+(10-n+i)*(bar+gap), barY=barTop(l.burn);
                            fill(rect(x,barY,bar,top+chart-barY),l.counted?(i==lastCounted?Ink::Accent:Ink::ChartBar):(l.caution && on[CautionMarks]?Ink::CautionBar:Ink::PitBar));
                            if(l.caution && !caution) caution=&l;
                        }
                        if(burn>0) {
                            const int average=barTop(burn);
                            out.push_back({DrawCommand::DottedLine,Regular,0,{px(16),px(average)-titleOffset,px(W-16),px(average)+1-titleOffset},Ink::Muted});
                            label(L"Ø "+Format(burn,2),rect(W-80,average-16,64,14),Ink::Value,Small,DT_RIGHT);
                        }
                        label(lap(p.history[0].lap),rect(16+(10-n)*(bar+gap),top+chart+2,60,16),Ink::Label,Small);
                        label(lap(p.history[n-1].lap),rect(W-76,top+chart+2,60,16),Ink::Label,Small,DT_RIGHT);
                        if(caution && on[CautionMarks]) label(lap(caution->lap)+L" caution · not averaged",rect(W/2,y+8,W/2-16,16),Ink::Yellow,Small,DT_RIGHT);
                    }
                    y+=104;
                }
                if(IsCard(id)) {
                    // Cards next to each other in the order share a row, up to three; 12 above and below them.
                    std::vector<int> cards{id}; while(cards.size()<3 && k+cards.size()<shown.size() && IsCard(shown[k+cards.size()])) cards.push_back(shown[k+cards.size()]);
                    const int count=static_cast<int>(cards.size()), cardWidth=(W-32-10*(count-1))/count; int x=16; y+=12;
                    auto card=[&](const wchar_t* title,std::wstring value,COLORREF ink,std::wstring note) {
                        shape(DrawCommand::RoundFill,rect(x,y,cardWidth,80),Ink::Band,6);
                        label(title,rect(x+12,y+8,cardWidth-24,16),Ink::Label,Small);
                        label(std::move(value),rect(x+12,y+24,cardWidth-24,32),ink,Hero);
                        label(std::move(note),rect(x+12,y+56,cardWidth-24,16),Ink::Muted,Small); x+=cardWidth+10;
                    };
                    // At the finish with a lap less to drive: the forecast counts no stops still to come, so before the
                    // leader's stop the race may run a lap shorter than it says.
                    const double shorter=std::isfinite(atFinish)?atFinish+burn:std::numeric_limits<double>::quiet_NaN();
                    const auto refuelNote=RefuelNote(), extra=ExtraFuel();
                    const auto serviceNote=!refuelNote.empty()?app.refuelText:extra;
                    for(int which:cards) if(which==RefuelCard && toSave) card(L"TO SAVE",litres(-planned),Ink::Orange,p.lapsToFinish>0?Format(-planned/p.lapsToFinish,2)+L" L/lap, as planned":L"as planned");
                    else if(which==RefuelCard && spare) card(L"AT FINISH",SignedLitres(planned),Ink::Green,serviceNote.empty()?EstimateMark()+Format(planned/burn,1)+L" laps spare":serviceNote);
                    else if(which==RefuelCard) card(L"REFUEL TO FINISH",litres(refuel,true),refuelInk,
                        !serviceNote.empty()?serviceNote:refuel<0?L"waiting for laps":(saveable?L"or save "+Format(save,2)+L" L/lap":(refuel==0?L"enough fuel to finish":(!refuelFits?L"more than one tank":(reserve!=0?L"incl. "+SignedLitres(reserve)+L" reserve":L"fits in the tank")))));
                    else if(which==ShorterCard) {
                        if(!std::isfinite(shorter) || p.lapsToFinish<1) card(L"ONE LAP SHORTER",L"\u2014",Ink::Muted,L"waiting for laps");
                        else if(shorter>=0) card(L"ONE LAP SHORTER",SignedLitres(shorter),Ink::Green,L"spare at the finish");
                        else card(L"ONE LAP SHORTER",litres(-shorter,true),!capacityKnown || -shorter<=capacity?Ink::Orange:Ink::Red,L"to add then");
                    }
                    // Three in a row leave too little room for the long note.
                    else if(which==WindowCard) card(L"PIT WINDOW",open?lap(window.firstLap)+L"\u2013"+std::to_wstring(window.lastLap):L"\u2014",white,
                        open&&count==3?(window.openNow?L"open until "+lap(window.lastLap):L"opens "+lap(window.firstLap))
                        :open?(window.openNow?std::wstring(L"open now"):L"opens "+lap(window.firstLap))+L" \u00B7 latest "+lap(window.lastLap)
                            :(noStop?L"no stop needed":(extraStop?L"an extra stop is needed":L"waiting for laps")));
                    k+=cards.size()-1;
                    y+=92;
                }
                if(id==TimelineModule) {
                    // One block per lap of a full tank from the stint's first lap, capped at the finish.
                    fill(rect(0,y,W,1),Ink::Line);
                    const int first=p.stintStartLap>0?p.stintStartLap:std::max(1,current);
                    const int count=finishLap>0?std::max(0,std::min(StintCellCount(),finishLap-first+1)):StintCellCount();
                    for(int i=0;i<count;++i) {
                        const int number=first+i,left=16+i*(W-32)/count,blockWidth=std::max(1,16+(i+1)*(W-32)/count-2-left);
                        const bool inWindow=open && number>=window.firstLap && number<=window.lastLap;
                        if(number==current) fill(rect(left,y+9,blockWidth,18),Ink::Yellow);
                        else fill(rect(left,y+12,blockWidth,12),inWindow?Ink::WindowOpen:(number<current?Ink::LapDone:Ink::LapAhead));
                    }
                    if(count) { label(lap(first),rect(16,y+27,60,16),Ink::Label,Small); label(lap(first+count-1),rect(W-76,y+27,60,16),Ink::Label,Small,DT_RIGHT); }
                    std::wstring box=L"—"; COLORREF boxInk=Ink::Muted;
                    if(open) {
                        const double add=PlannedStopFuel(window,p);
                        box=window.openNow?(app.frame.lapCompleted+1>=window.lastLap?std::wstring(L"BOX NOW"):L"OPEN · BY "+lap(window.lastLap))
                            :L"BOX "+lap(window.firstLap)+L"–"+std::to_wstring(window.lastLap);
                        if(add>=0) box+=L" · "+litres(add,true);
                        if(window.stops>1) box+=L" · "+std::to_wstring(window.stops)+L" STOPS";
                        boxInk=window.openNow?(current>=window.lastLap?Ink::Orange:Ink::Green):white;
                    }
                    else if(noStop) { box=L"NO STOP NEEDED"; boxInk=Ink::Green; }
                    else if(extraStop) box=L"NO PIT WINDOW";
                    label(std::move(box),rect(76,y+27,W-152,16),boxInk,SmallBold,DT_CENTER);
                    y+=46;
                }
                if(IsTarget(id)) {
                    // The first of adjacent target rows draws their shared band.
                    if(!k || !IsTarget(shown[k-1])) {
                        int rows=0; for(size_t j=k;j<shown.size() && IsTarget(shown[j]);++j) ++rows;
                        fill(rect(0,y,W,16+24*rows),Ink::Band); fill(rect(0,y,W,1),Ink::Line); y+=8;
                    }
                    static constexpr const wchar_t* names[]={L"One lap shorter",L"Target",L"One lap longer",L"Two laps longer"};
                    static constexpr const wchar_t* onFuelNames[]={L"One lap less",L"Laps on fuel",L"One lap more",L"Two laps more"};
                    const int extra=id-TargetRow; const double value=target(extra); const bool main=extra==0;
                    label(onFuel?(fuelLaps>=0?lapsOnFuel(extra,main):onFuelNames[id-OneShorterRow]):names[id-OneShorterRow],rect(16,y,134,24),main?white:Ink::Muted,main?Bold:Regular);
                    label(targetLap>0 && (!onFuel || value>=0)?lap(targetLap+extra):L"",rect(150,y,44,24),Ink::Label,Small);
                    // Stopping on that lap with the tank empty, what it takes to the finish: a lap later, a lap less.
                    if(on[TargetRefuel] && open && value>=0 && burn>0 && p.lapsToFinish>=0) {
                        double add=std::max(0.0,(p.lapsToFinish-targetDistance-extra)*burn); if(capacityKnown) add=std::min(add,capacity);
                        label(litres(add,true),rect(194,y,70,24),Ink::Orange,Small);
                    }
                    label(value>=0?L"max "+Format(value,2)+L" L/lap":L"—",rect(256,y,110,24),targetInk(value),main?Bold:Regular,DT_RIGHT);
                    label(value>=0 && burn>0?(value>=burn?L"+":L"−")+Format(std::abs(value/burn-1)*100,0)+L" %":L"",rect(366,y,W-382,24),Ink::Label,Small,DT_RIGHT);
                    y+=24;
                    if(!IsTarget(next)) y+=8;
                }
            }
        }
        footer(y);
    } else if(o.kind==WeatherKind) {
        const auto& f=app.frame; const auto& on=o.weather.display; const auto& history=app.weatherHistory;
        const int W=OverlayWidth(o), wet=f.trackWetness>=0 && f.trackWetness<8?f.trackWetness:0; int y=32;
        const COLORREF wetInk=RGB(140,198,255);
        auto degrees=[](double value){ if(!std::isfinite(value)) return std::wstring(L"—"); wchar_t text[24]; swprintf_s(text,L"%.1f°",value); return std::wstring(text); };
        auto percent=[](double fraction){ return std::isfinite(fraction) && fraction>=0?Format(fraction*100,0)+L" %":std::wstring(L"—"); };
        // Trend arrows over the last ten minutes; nothing while unknown, switched off or while old
        // footage plays, as the history is the live session's.
        const bool trends=on[TrendArrows] && View(f)!=ViewMode::Replay;
        using Trend=std::pair<std::wstring,COLORREF>;
        auto trend=[&](double change,double steady,int decimals,const wchar_t* unit,COLORREF rising,COLORREF falling) {
            if(!trends || !std::isfinite(change)) return Trend{};
            if(std::abs(change)<steady) return Trend{L"→",Ink::Muted};
            return Trend{(change>0?L"↑ +":L"↓ −")+Format(std::abs(change),decimals)+unit,change>0?rising:falling};
        };
        const double wetChange=history.Change(&WeatherHistory::Sample::wetness);
        const Trend wetTrend=!trends || !std::isfinite(wetChange)?Trend{}:(wetChange>=1?Trend{L"↗ getting wetter",wetInk}:(wetChange<=-1?Trend{L"↘ drying",Ink::Value}:Trend{L"→ steady",Ink::Muted}));
        const Trend rainTrend=trend(history.Change(&WeatherHistory::Sample::rain)*100,2,0,L" %",wetInk,Ink::Muted);
        const Trend trackTrend=trend(history.Change(&WeatherHistory::Sample::track),.3,1,L"",Ink::Orange,Ink::Wet), airTrend=trend(history.Change(&WeatherHistory::Sample::air),.3,1,L"",Ink::Orange,Ink::Wet);
        const Trend humidityTrend=trend(history.Change(&WeatherHistory::Sample::humidity)*100,2,0,L" %",wetInk,Ink::Muted);
        auto arrowOnly=[](const Trend& t){ return t.first.empty()?Trend{}:Trend{t.first.substr(0,1),t.second}; };
        // Wind: compass direction it comes from, and where it hits the car.
        static constexpr const wchar_t* Compass[]={L"N",L"NE",L"E",L"SE",L"S",L"SW",L"W",L"NW"};
        static constexpr const wchar_t* Sides[]={L"Headwind",L"From front right",L"Crosswind from the right",L"From rear right",L"Tailwind",L"From rear left",L"Crosswind from the left",L"From front left"};
        constexpr double pi=3.141592653589793;
        const double angle=on[WindRelative]?RelativeWindAngle(f,HeadingLive(),MapHeading()):std::numeric_limits<double>::quiet_NaN();
        auto octant=[&](double radians){ return static_cast<int>(std::lround(std::fmod(std::fmod(radians,2*pi)+2*pi,2*pi)/(pi/4)))%8; };
        const std::wstring speed=f.windSpeed>=0?Format(f.windSpeed*3.6,0):L"—", from=std::isfinite(f.windDirection)?Compass[octant(f.windDirection)]:L"";
        const std::wstring side=std::isfinite(angle)?Sides[octant(angle)]:L"";
        if(o.weather.strip) {
            int n=0;
            auto item=[&](const wchar_t* head,std::wstring value,COLORREF ink,Trend extra,int cells=1) {
                const int x=n*WeatherStripCell, cell=cells*WeatherStripCell; n+=cells; if(x) fill(rect(x,y+1,1,48),Ink::Line);
                label(head,rect(x+12,y+6,cell-16,16),Ink::Label,Small);
                const int w=measure(value,Bold); label(std::move(value),{px(x+12),px(y+21),std::min(px(x+12)+w+1,px(x+cell-4)),px(y+45)},ink,Bold);
                if(!extra.first.empty()) label(std::move(extra.first),{px(x+12)+w+px(4),px(y+21),px(x+cell-4),px(y+45)},extra.second,Small);
            };
            for(int id:o.weather.order) if(on[id]) switch(id) {
            case ConditionModule: item(L"TRACK",WetnessNames[wet],wet>=3?wetInk:white,wetTrend.first.empty()?Trend{}:Trend{wetTrend.first.substr(0,1),wetTrend.second}); break;
            case RainModule: item(L"RAIN",percent(f.precipitation),white,rainTrend.first.empty()?Trend{}:Trend{rainTrend.first.substr(0,1),rainTrend.second}); break;
            case TemperatureModule:
                item(L"TRACK °C",degrees(f.trackTemperature),white,trackTrend.first.empty()?Trend{}:Trend{trackTrend.first.substr(0,1),trackTrend.second});
                item(L"AIR °C",degrees(f.airTemperature),white,airTrend.first.empty()?Trend{}:Trend{airTrend.first.substr(0,1),airTrend.second});
                if(on[TemperatureHumidity]) item(L"HUMIDITY",percent(f.humidity),white,arrowOnly(humidityTrend));
                break;
            case WindModule: item(L"WIND",speed+L" km/h"+(side.empty()?(from.empty()?L"":L" from "+from):L" · "+side),Ink::Yellow,{},2); break;
            default: break;
            }
            y+=50;
        } else {
            // A value with its trend right after it.
            auto valueWithTrend=[&](int x,int top,int h,std::wstring value,FontId font,COLORREF ink,Trend extra,int right) {
                const int w=measure(value,font); label(std::move(value),{px(x),px(top),std::min(px(x)+w+1,px(right)),px(top+h)},ink,font);
                if(!extra.first.empty()) label(std::move(extra.first),{px(x)+w+px(6),px(top),px(right),px(top+h)},extra.second,Small);
            };
            for(int id:o.weather.order) if(on[id]) {
                if(id==ConditionModule) {
                    if(y>32) fill(rect(0,y,W,1),Ink::Line);
                    label(f.declaredWet?L"TRACK · DECLARED WET":L"TRACK CONDITION",rect(16,y+10,W/2,16),f.declaredWet?wetInk:Ink::Label,SmallBold);
                    if(!wetTrend.first.empty()) label(wetTrend.first,rect(W/2,y+10,W/2-16,16),wetTrend.second,Small,DT_RIGHT);
                    label(WetnessNames[wet],rect(16,y+26,W-32,30),wet>=3?wetInk:white,Hero);
                    // iRacing's seven levels; the track is wet from "very lightly wet" on.
                    const int segment=(W-32-6*3)/7;
                    for(int i=0;i<7;++i) fill(rect(16+i*(segment+3),y+58,segment,7),i<wet?(wet>=3?RGB(79,155,232):Ink::Value):Ink::LapAhead);
                    label(L"Dry",rect(16,y+66,100,16),Ink::Label,Small); label(L"Extremely wet",rect(W-116,y+66,100,16),Ink::Label,Small,DT_RIGHT);
                    y+=84;
                }
                if(id==RainModule) {
                    fill(rect(0,y,W,1),Ink::Line);
                    label(L"RAIN AT LINE",rect(16,y,W/2,36),Ink::Label,Small);
                    // Right-aligned: the value, then its trend.
                    const std::wstring value=percent(f.precipitation); const int valueWidth=measure(value,Bold), trendWidth=rainTrend.first.empty()?0:measure(rainTrend.first,Small)+px(6);
                    const int left=px(W-16)-trendWidth-valueWidth;
                    label(value,{left,px(y),left+valueWidth+1,px(y+36)},white,Bold);
                    if(trendWidth) label(rainTrend.first,{left+valueWidth+px(6),px(y),px(W-16),px(y+36)},rainTrend.second,Small);
                    y+=36;
                }
                if(id==TemperatureModule) {
                    fill(rect(0,y,W,1),Ink::Line);
                    // Two halves, or thirds with humidity; in thirds the trends keep only their arrows.
                    const bool humidity=on[TemperatureHumidity]; const int cells=humidity?3:2, cell=W/cells;
                    const std::pair<const wchar_t*,std::pair<std::wstring,Trend>> values[]={{L"TRACK",{degrees(f.trackTemperature),trackTrend}},{L"AIR",{degrees(f.airTemperature),airTrend}},{L"HUMIDITY",{percent(f.humidity),humidityTrend}}};
                    for(int i=0;i<cells;++i) {
                        const int x=i*cell; if(i) fill(rect(x,y,1,62),Ink::Line);
                        label(values[i].first,rect(x+16,y+9,cell-32,16),Ink::Label,Small);
                        valueWithTrend(x+16,y+26,28,values[i].second.first,Hero,white,humidity?arrowOnly(values[i].second.second):values[i].second.second,x+cell-8);
                    }
                    y+=62;
                }
                if(id==TemperatureHistoryModule) {
                    fill(rect(0,y,W,1),Ink::Line);
                    const int minutes=history.Count()>1?static_cast<int>(std::lround((history.At(history.Count()-1).time-history.At(0).time)/60)):0;
                    const bool air=on[HistoryAir], humid=on[HistoryHumidity];
                    using Sample=WeatherHistory::Sample;
                    struct Range { double low=1e9, high=-1e9; int count=0; };
                    auto range=[&](double Sample::* value) { Range r; for(int i=0;i<history.Count();++i) if(const double v=history.At(i).*value; std::isfinite(v)) { r.low=std::min(r.low,v); r.high=std::max(r.high,v); ++r.count; } return r; };
                    const Range track=range(&Sample::track), airRange=air?range(&Sample::air):Range{}, humidRange=humid?range(&Sample::humidity):Range{};
                    // The title is the legend, each name in its line's color.
                    std::vector<std::pair<const wchar_t*,COLORREF>> legend{{L"TRACK",Ink::Wet}};
                    if(air) legend.push_back({L"AIR",Ink::AirLine});
                    if(humid) legend.push_back({L"HUMIDITY",Ink::HumidityLine});
                    int lx=px(16);
                    for(size_t i=0;i<legend.size();++i) {
                        if(i) { const std::wstring dot=L"  ·  "; const int w=measure(dot,Small); label(dot,{lx,px(y+8),lx+w+1,px(y+24)},Ink::Label,Small); lx+=w; }
                        const std::wstring name=legend[i].first; const int w=measure(name,Small); label(name,{lx,px(y+8),std::min(lx+w+1,px(W-16)),px(y+24)},legend[i].second,Small); lx+=w;
                    }
                    label(L"LAST "+std::to_wstring(std::clamp(minutes,1,20))+L" MIN",rect(W/2,y+8,W/2-16,16),Ink::Label,Small,DT_RIGHT);
                    if(track.count<2) label(L"Collecting the first minutes …",rect(16,y+28,W-32,36),Ink::Muted,Regular,DT_CENTER);
                    else {
                        // Every line over the same samples, so the minutes line up; a missing value repeats its neighbour.
                        // Returns where the line ends, 0 at the bottom to 1 at the top.
                        constexpr int top=30, bottom=64;
                        auto line=[&](double Sample::* value,double base,double span,double scale,COLORREF ink,bool dashed) {
                            double last=std::numeric_limits<double>::quiet_NaN();
                            for(int i=0;i<history.Count() && !std::isfinite(last);++i) last=history.At(i).*value;
                            std::wstring points; long level=0;
                            for(int i=0;i<history.Count();++i) {
                                if(const double v=history.At(i).*value; std::isfinite(v)) last=v;
                                level=std::clamp(std::lround(1000*(last*scale-base)/span),0L,1000L); points+=static_cast<wchar_t>(1+level);
                            }
                            out.push_back({DrawCommand::Sparkline,Regular,0,{px(18),px(y+top)-titleOffset,px(W-64),px(y+bottom)-titleOffset},ink,{std::max(1.f,2.f*px(100)/100.f),dashed?1.f:0.f},std::move(points)});
                            return level/1000.0;
                        };
                        // At least 1 °C and 5 % of height, so sensor noise stays flat.
                        auto scaled=[](const Range& r,double scale,double least) { const double span=std::max(least,(r.high-r.low)*scale); return std::pair{(r.low+r.high)*scale/2-span/2,span}; };
                        if(airRange.count<2 && humidRange.count<2) {
                            // One line: its highest and lowest value beside it.
                            const auto [base,span]=scaled(track,1,1);
                            line(&Sample::track,base,span,1,Ink::Wet,false);
                            label(degrees(base+span),rect(W-60,y+24,44,16),Ink::Label,Small,DT_RIGHT); label(degrees(base),rect(W-60,y+54,44,16),Ink::Label,Small,DT_RIGHT);
                        } else {
                            // Several lines, each on its own scale so each shows its trend; the current values sit at the line ends.
                            struct End { double at; std::wstring text; COLORREF ink; };
                            std::vector<End> ends;
                            if(humidRange.count>=2) { const auto [base,span]=scaled(humidRange,100,5); ends.push_back({line(&Sample::humidity,base,span,100,Ink::HumidityLine,true),percent(history.At(history.Count()-1).humidity),Ink::HumidityLine}); }
                            if(airRange.count>=2) { const auto [base,span]=scaled(airRange,1,1); ends.push_back({line(&Sample::air,base,span,1,Ink::AirLine,false),degrees(history.At(history.Count()-1).air),Ink::AirLine}); }
                            { const auto [base,span]=scaled(track,1,1); ends.push_back({line(&Sample::track,base,span,1,Ink::Wet,false),degrees(history.At(history.Count()-1).track),Ink::Wet}); }
                            // Labels in line order from the top, at least a line of text apart and inside the chart.
                            constexpr int textHeight=13; const int count=static_cast<int>(ends.size());
                            std::sort(ends.begin(),ends.end(),[](const End& a,const End& b){ return a.at>b.at; });
                            std::vector<int> centers(count);
                            for(int i=0;i<count;++i) centers[i]=std::max(static_cast<int>(std::lround(y+bottom-(bottom-top)*ends[i].at)),i?centers[i-1]+textHeight:y+top-4);
                            for(int i=count-1;i>=0;--i) centers[i]=std::min(centers[i],i<count-1?centers[i+1]-textHeight:y+bottom+4);
                            for(int i=0;i<count;++i) label(ends[i].text,rect(W-60,centers[i]-8,44,16),ends[i].ink,Small,DT_RIGHT);
                        }
                    }
                    y+=76;
                }
                if(id==WindModule && (on[WindRose] || on[WindText])) {
                    if(y>32) fill(rect(0,y,W,1),Ink::Line);
                    int text=16, top=y+10;
                    if(on[WindRose]) {
                        // Today's wind ring at 40 px radius: the arrow shows where the wind comes from relative to the car.
                        const float scale=static_cast<float>(dpi*o.place.scale)/9600, ring=scale*40/65, centerX=62*scale, centerY=(y+54)*scale-titleOffset, radius=40*scale;
                        const RECT bounds{static_cast<LONG>(centerX-radius-8*ring)-1,static_cast<LONG>(centerY-radius-8*ring)-1,static_cast<LONG>(centerX+radius+8*ring)+2,static_cast<LONG>(centerY+radius+8*ring)+2};
                        // Whole degrees: the arrow moves under a pixel per degree, and the ring repaints only when it does.
                        const float bearing=std::isfinite(angle)?static_cast<float>(std::fmod(std::round(angle*180/pi)+360,360.)*pi/180):-1.f;
                        out.push_back({DrawCommand::WindRing,Regular,0,bounds,0,{centerX,centerY,radius,ring,bearing}});
                        label(speed,rect(22,y+32,80,30),white,Hero,DT_CENTER); label(L"km/h",rect(22,y+60,80,14),Ink::Label,Small,DT_CENTER);
                        text=124; top=y+20;
                    }
                    if(on[WindText]) {
                        label(L"WIND",rect(text,top,W-text-16,16),Ink::Label,Small);
                        valueWithTrend(text,top+18,26,speed+L" km/h",Bold,white,from.empty()?Trend{}:Trend{L"from "+from,Ink::Muted},W-16);
                        if(!side.empty()) label(side,rect(text,top+44,W-text-16,22),Ink::Yellow,Regular);
                    }
                    y+=on[WindRose]?108:76;
                }
                if(id==DetailsModule) {
                    fill(rect(0,y,W,32),Ink::Band); fill(rect(0,y,W,1),Ink::Line);
                    static constexpr const wchar_t* Skies[]={L"clear",L"partly cloudy",L"mostly cloudy",L"overcast"};
                    const std::wstring parts[]={L"Humidity ",percent(f.humidity),L"Sky ",f.skies>=0 && f.skies<4?Skies[f.skies]:L"—",L"Fog ",percent(f.fog)};
                    int x=px(16);
                    for(int i=0;i<6;++i) { const FontId font=i%2?Bold:Regular; const int w=measure(parts[i],font); label(parts[i],{x,px(y),std::min(x+w+1,px(W-8)),px(y+32)},i%2?white:Ink::Label,font); x+=w+(i%2?px(18):0); }
                    y+=32;
                }
                if(id==UsageModule) {
                    fill(rect(0,y,W,1),Ink::Line);
                    std::wstring usage=Wide(app.session.trackUsage); if(usage.empty()) usage=L"—"; else usage[0]=static_cast<wchar_t>(towupper(usage[0]));
                    label(L"TRACK USAGE",rect(16,y,W/2,32),Ink::Label,Small); label(std::move(usage),rect(W/2,y,W/2-16,32),white,Regular,DT_RIGHT);
                    y+=32;
                }
            }
        }
        footer(y);
    } else if(o.kind==LapTimesKind) {
        // Newest first. Keep the reason for an uncounted lap even with the gap column hidden.
        // Under them the average of the stint's counted laps and your best lap of the session.
        const auto& t=o.lapTimes; const int W=OverlayWidth(o); int y=32; const int rowH=LapRowHeight(t);
        const auto& sum=app.preview?PreviewLaps():app.lapTimes.Summary();
        const int sectors=t.sectors?(W-(t.gap?LapTimesWidth:LapTimesNarrow))/LapSectorWidth:0, sectorsLeft=(t.gap?LapTimesWidth:LapTimesNarrow)-16;
        if(t.columnHeaders) {
            const int h=LapHeadingHeight(t);
            label(L"LAP",rect(t.gap?16:10,y,40,h),Ink::Label,SmallBold);
            label(L"TIME",rect(t.gap?64:88,y,76,h),Ink::Label,SmallBold,t.gap?DT_LEFT:DT_RIGHT);
            if(t.gap) label(L"GAP",rect(sectorsLeft-80,y,80,h),Ink::Label,SmallBold,DT_RIGHT);
            for(int k=0;k<sectors;++k)
                label(SectorColumnTitle(k,1),rect(sectorsLeft+k*LapSectorWidth+8,y,LapSectorWidth-8,h),Ink::Label,SmallBold,DT_RIGHT);
            y+=h; fill(rect(10,y-1,W-20,1),Ink::Line);
        }
        const int count=std::min(t.laps,static_cast<int>(sum.laps.size()));
        if(!count) label(L"Your laps appear as you complete them",rect(16,y,W-32,LapTimesRow),Ink::Muted,Small);
        for(int i=0;i<count;++i) {
            const auto& l=sum.laps[sum.laps.size()-1-i]; const int top=y+i*rowH;
            if(app.alternateRows) { if(i%2) fill({0,px(top),width,px(top+rowH)},AlternateRowInk()); }
            else if(i) fill(rect(16,top,W-32,1),Ink::Line);
            const bool best=l.counted && sum.best>0 && std::abs(l.time-sum.best)<1e-6;
            const auto reason=l.invalid?L"INVALID":l.pit?L"PIT":(l.caution?L"CAUTION":(l.interrupted?L"RESET":L""));
            const auto timeText=Lap(l.time);
            label(L"L"+std::to_wstring(l.lap),rect(t.gap?16:10,top,t.gap?48:32,rowH),Ink::Label,Small);
            const bool compact=!t.gap && *reason;
            if(compact) label(reason,rect(42,top,54,rowH),Ink::Muted,Small,DT_CENTER);
            const int timeX=t.gap?64:(compact?98:48);
            label(timeText,rect(timeX,top,164-timeX,rowH),!l.counted?Ink::Muted:(best?Ink::Purple:white),
                compact && measure(timeText,Bold)>px(164-timeX)?SmallBold:Bold,t.gap?DT_LEFT:DT_RIGHT);
            if(t.gap) {
                // Against the chosen reference; laps that do not count say why instead.
                const double gap=l.gap[t.reference];
                std::wstring text=*reason?reason:(std::isfinite(gap)?SignedSeconds(gap,3):L"");
                label(std::move(text),rect(sectorsLeft-80,top,80,rowH),!l.counted?Ink::Muted:GapInk(gap),Small,DT_RIGHT);
            }
            for(int k=0;k<sectors;++k) {
                const double time=k<static_cast<int>(l.sectors.size())?l.sectors[k]:-1;
                const auto& gaps=l.sectorGaps[t.reference]; const double gap=k<static_cast<int>(gaps.size())?gaps[k]:std::numeric_limits<double>::quiet_NaN();
                const bool bestSector=l.counted && time>0 && k<static_cast<int>(sum.bestSectors.size()) && std::abs(time-sum.bestSectors[k])<1e-6;
                const COLORREF timeInk=!l.counted || time<=0?Ink::Muted:(bestSector?Ink::Purple:white), gapInk=!l.counted?Ink::Muted:GapInk(gap);
                const int left=sectorsLeft+k*LapSectorWidth+8, w=LapSectorWidth-8;
                if(t.sectors==SectorTimes) label(Format(time,3),rect(left,top,w,rowH),timeInk,Small,DT_RIGHT);
                else if(t.sectors==SectorGaps) label(SignedSeconds(gap,3),rect(left,top,w,rowH),gapInk,Small,DT_RIGHT);
                else {
                    label(Format(time,3),rect(left,top+3,w,18),timeInk,Small,DT_RIGHT);
                    label(SignedSeconds(gap,3),rect(left,top+20,w,17),gapInk,Small,DT_RIGHT);
                }
            }
        }
        y+=t.laps*rowH;
        if(t.stint || t.best) {
            fill(rect(0,y,W,1),Ink::Line);
            if(t.stint) {
                label(L"STINT AVG"+(sum.stintLaps?L" ("+std::to_wstring(sum.stintLaps)+L")":std::wstring()),rect(16,y+6,W-32,16),Ink::Label,Small);
                label(Lap(sum.stintAverage),rect(16,y+21,W/2,22),sum.stintLaps?Ink::Accent:Ink::Muted,Bold);
            }
            if(t.best) {
                const UINT align=t.stint?DT_RIGHT:DT_LEFT;
                label(L"BEST",rect(16,y+6,W-32,16),Ink::Label,Small,align);
                label(Lap(sum.best),rect(t.stint?W/2:16,y+21,t.stint?W/2-16:W-32,22),sum.best>0?Ink::Purple:Ink::Muted,Bold,align);
            }
            y+=LapTimesSummary;
        }
        footer(y);
    } else {
        const bool known=app.frame.limiterKnown;
        if(!app.preview && app.pitVisibility.Warning()) {
            // Past pit exit with the limiter still on: flashing red, three times a second, so it can't be missed.
            fill({0,px(32),width,px(90)},(app.now/167)%2?RGB(90,10,12):RGB(230,32,36));
            label(L"TURN OFF PIT LIMITER",{px(12),px(38),width-px(12),px(84)},RGB(255,255,255),Bold,DT_CENTER);
        } else {
            fill({0,px(32),width,px(90)},!known?RGB(95,100,110):(app.frame.limiter?RGB(27,135,68):RGB(182,41,44)));
            label(!known?L"PIT LIMITER STATUS UNKNOWN":(app.frame.limiter?L"PIT LIMITER ACTIVE":L"PIT LIMITER NOT ACTIVE"),{px(12),px(38),width-px(12),px(84)},RGB(255,255,255),Bold,DT_CENTER);
        }
        int y=90;
        if(const auto strip=PitStrip(o); strip.shown) {
            // The lap from before the entry to past the exit; your car, your box in yellow, where to brake in orange.
            // The bar, its marks and their names below it as on the fuel tank; the lane a shade lighter, driven in the accent color.
            const int W=OverlayWidth(o), left=16, span=W-32, top=y+12;
            auto x=[&](double metres){ return left+static_cast<int>(std::lround(span*std::clamp((metres-strip.left)/(strip.right-strip.left),0.0,1.0))); };
            fill(rect(left,top,span,BarHeight),Ink::BarBack);
            if(std::isfinite(strip.entry) && std::isfinite(strip.exit)) fill(rect(x(strip.entry),top,x(strip.exit)-x(strip.entry),BarHeight),Ink::LapDone);
            const double from=std::isfinite(strip.entry)?strip.entry:strip.left;
            if(strip.inLane && strip.car>from) fill(rect(x(from),top,x(strip.car)-x(from),BarHeight),Ink::Accent);
            auto mark=[&](double metres,COLORREF ink,const wchar_t* name) {
                barMark(x(metres),top,ink);
                if(name) label(name,rect(x(metres)-30,top+18,60,16),ink==RGB(255,255,255)?muted:ink,Small,DT_CENTER);
            };
            if(std::isfinite(strip.entry)) mark(strip.entry,RGB(255,255,255),L"entry");
            if(std::isfinite(strip.exit)) mark(strip.exit,strip.car>0?Ink::Green:RGB(255,255,255),L"exit");
            if(std::isfinite(strip.brake)) mark(strip.brake,Ink::Orange,nullptr);
            mark(0,Ink::Yellow,L"box");
            shape(DrawCommand::RoundFill,rect(x(strip.car)-7,top-1,14,14),RGB(255,255,255),7);
            shape(DrawCommand::RoundFill,rect(x(strip.car)-6,top,12,12),Ink::Yellow,6);
            label(strip.text,rect(16,y+46,W-140,18),strip.brakeNow?Ink::Orange:white,strip.brakeNow?Bold:Regular);
            if(!strip.speed.empty()) label(strip.speed,rect(W-136,y+46,120,18),strip.speedInk,strip.speedInk==Ink::Orange?Bold:Regular,DT_RIGHT);
            y+=PitStripHeight;
        }
        // Adjustments made in the car since the setup was loaded: the dial, now in yellow, then the setup's value.
        const auto changes=ShownSetupChanges(o);
        for(const auto& change:changes) {
            auto value=[&](double v){ wchar_t b[32]; swprintf_s(b,L"%.*f%s",change.decimals,v,change.percent?L" %":L""); return std::wstring(b); };
            std::wstring setup=L"setup "+value(change.setup), now=value(change.current);
            const int right=width-px(14), setupWidth=measure(setup,Regular), nowWidth=measure(now,Bold);
            label(DialName(change.dial),{px(14),px(y+4),right-setupWidth-nowWidth-px(12),px(y+4+SetupChangeRow)},Ink::Label,Regular);
            label(std::move(now),{right-setupWidth-nowWidth-px(12),px(y+4),right-setupWidth-px(12)+1,px(y+4+SetupChangeRow)},Ink::Yellow,Bold);
            label(std::move(setup),{right-setupWidth,px(y+4),right+1,px(y+4+SetupChangeRow)},muted,Regular);
            y+=SetupChangeRow;
        }
        footer(changes.empty()?y:y+8);
    }
    // The 1 px border, last so it stays on top; the window region rounds the same corners. The Pit Assist's color needs none.
    if(o.kind!=PitLimiterKind && o.kind!=SideWarningKind && !TransparentContent(o)) {
        out.push_back({DrawCommand::Outline,Regular,0,{0,0,width,height},Ink::Border,{static_cast<float>(o.place.rounded?px(CornerRadius):0)}});
        out.back().background=true;
    }
}
// DrawTextW costs about three times as much as measuring and ExtTextOutW; it remains only for ellipsis.
void DrawLabel(HDC dc,const DrawCommand& c,const Overlay& o) {
    if(c.text.empty()) return;
    SetTextColor(dc,c.color);
    const int length=static_cast<int>(c.text.size()); RECT r=c.r; SIZE size{};
    GetTextExtentPoint32W(dc,c.text.c_str(),length,&size);
    // Keep a full timing value in a tight cell when a wider face is selected.
    // Reuse the smaller fonts already in the buffer, including on the matte pass.
    HGDIOBJ original=nullptr;
    if(o.bufferFont>0 && size.cx>r.right-r.left && (c.font==Regular || c.font==Bold) &&
       c.text.find_first_of(L"0123456789")!=std::wstring::npos &&
       c.text.find_first_not_of(L"0123456789:.# +-\u2212%") == std::wstring::npos) {
        original=SelectObject(dc,o.fonts[c.font==Bold?SmallBold:Small]);
        GetTextExtentPoint32W(dc,c.text.c_str(),length,&size);
    }
    if(size.cx>r.right-r.left) DrawTextW(dc,c.text.c_str(),length,&r,c.align|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    else {
        const int x=c.align==DT_CENTER?(r.left+r.right-size.cx)/2:(c.align==DT_RIGHT?r.right-size.cx:r.left);
        ExtTextOutW(dc,x,(r.top+r.bottom-size.cy)/2,ETO_CLIPPED,&r,c.text.c_str(),length,nullptr);
    }
    if(original) SelectObject(dc,original);
}
// The closed wind ring, antialiased once per size and sub-pixel position: rasterizing it took three quarters of the
// ring's time, and the bearing changes it on nearly every refresh. Only its few hundred covered pixels are kept,
// premultiplied, each with its bearing from the center so the gap at the arrow can be left out.
struct WindRingPixel { int x, y; std::uint32_t color; float bearing; };
struct WindRingTile { float radius=0, scale=0, fractionX=0, fractionY=0; std::vector<WindRingPixel> pixels; };
std::array<WindRingTile,2> windRingTiles; // Two sizes cover a second Weather overlay at another scale.
const WindRingTile& WindRing(float centerX,float centerY,float radius,float scale) {
    const float fractionX=centerX-std::floor(centerX), fractionY=centerY-std::floor(centerY);
    for(const auto& t:windRingTiles) if(!t.pixels.empty() && t.radius==radius && t.scale==scale && t.fractionX==fractionX && t.fractionY==fractionY) return t;
    auto& t=windRingTiles[windRingTiles[0].pixels.empty()?0:1];
    t={radius,scale,fractionX,fractionY};
    // The tile's corner sits on whole pixels, offsets relative to the center's pixel; the fractions keep the ring where it was.
    const int half=static_cast<int>(std::ceil(radius+2*scale))+2, size=2*half+1;
    Gdiplus::Bitmap target(size,size,PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics graphics(&target); graphics.Clear(Gdiplus::Color(0,0,0,0));
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        Gdiplus::Pen ring(Gdiplus::Color(255,232,234,237),4*scale);
        graphics.DrawEllipse(&ring,half+fractionX-radius,half+fractionY-radius,2*radius,2*radius);
    }
    Gdiplus::BitmapData data{}; const Gdiplus::Rect all(0,0,size,size);
    if(target.LockBits(&all,Gdiplus::ImageLockModeRead,PixelFormat32bppPARGB,&data)!=Gdiplus::Ok) return t;
    for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
        const std::uint32_t color=static_cast<const std::uint32_t*>(data.Scan0)[y*data.Stride/4+x];
        if(color>>24) t.pixels.push_back({x-half,y-half,color,static_cast<float>(std::atan2(x+.5-half-fractionX,half+fractionY-y-.5))});
    }
    target.UnlockBits(&data);
    return t;
}
// Blends the cached ring straight into the overlay's DIB, leaving out the gap. False when the DC is no DIB or
// the clip region cuts into the ring: blending again over pixels not repainted would darken their edges.
// Overlay DIBs are top-down (EnsureBuffer); GetObject reports a positive height for those too, so it cannot tell.
bool BlendWindRing(HDC dc,const DrawCommand& c,const WindRingTile& tile) {
    const auto [centerX,centerY,radius,scale,angle]=c.shape;
    DIBSECTION dib{};
    if(tile.pixels.empty() || GetObjectW(GetCurrentObject(dc,OBJ_BITMAP),sizeof(dib),&dib)!=sizeof(dib) || !dib.dsBm.bmBits || dib.dsBm.bmBitsPixel!=32) return false;
    HRGN clip=CreateRectRgn(0,0,0,0); bool whole=true;
    if(GetClipRgn(dc,clip)==1) { HRGN outside=CreateRectRgnIndirect(&c.r); whole=CombineRgn(outside,outside,clip,RGN_DIFF)==NULLREGION; DeleteObject(outside); }
    DeleteObject(clip);
    if(!whole) return false;
    GdiFlush();
    constexpr double turn=6.283185307179586;
    const int originX=static_cast<int>(std::floor(centerX)), originY=static_cast<int>(std::floor(centerY)), width=dib.dsBm.bmWidth, height=dib.dsBm.bmHeight;
    auto* bits=static_cast<std::uint32_t*>(dib.dsBm.bmBits);
    for(const auto& p:tile.pixels) {
        const int x=originX+p.x, y=originY+p.y;
        if(x<0 || y<0 || x>=width || y>=height) continue;
        if(angle>=0) { double off=std::fmod(p.bearing-angle,turn); if(off<-turn/2) off+=turn; else if(off>turn/2) off-=turn; if(std::abs(off)<.3) continue; }
        std::uint32_t& to=bits[y*width+x]; const std::uint32_t keep=255-(p.color>>24);
        std::uint32_t mixed=0;
        for(int shift=0;shift<32;shift+=8) mixed|=std::min<std::uint32_t>(255,((p.color>>shift)&255)+((to>>shift)&255)*keep/255)<<shift;
        to=mixed;
    }
    return true;
}
void DrawWind(HDC dc,const DrawCommand& c) {
    const auto [centerX,centerY,radius,scale,angle]=c.shape;
    constexpr double pi=3.141592653589793;
    // The cached ring less the gap at the arrow; two round caps close the cut ends as the arc's round caps did.
    const bool cached=BlendWindRing(dc,c,WindRing(centerX,centerY,radius,scale));
    if(cached && angle<0) return;
    Gdiplus::Graphics graphics(dc); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    const Gdiplus::Color ringInk(255,232,234,237);
    if(!cached) {
        Gdiplus::Pen ring(ringInk,4*scale); ring.SetStartCap(Gdiplus::LineCapRound); ring.SetEndCap(Gdiplus::LineCapRound);
        if(angle<0) { graphics.DrawEllipse(&ring,centerX-radius,centerY-radius,2*radius,2*radius); return; }
        graphics.DrawArc(&ring,centerX-radius,centerY-radius,2*radius,2*radius,static_cast<float>((angle+.3)*180/pi-90),static_cast<float>(360-.6*180/pi));
    } else {
        Gdiplus::SolidBrush cap(ringInk); const float r=2*scale;
        for(double end:{angle-.3,angle+.3}) graphics.FillEllipse(&cap,centerX+static_cast<float>(std::sin(end)*radius)-r,centerY-static_cast<float>(std::cos(end)*radius)-r,2*r,2*r);
    }
    auto point=[&](double bearing,double r) {return Gdiplus::PointF(centerX+static_cast<float>(std::sin(bearing)*r)*scale,centerY-static_cast<float>(std::cos(bearing)*r)*scale);};
    Gdiplus::PointF arrow[]={point(angle-.15,71),point(angle,56),point(angle+.15,71)};
    Gdiplus::Pen pen(Gdiplus::Color(255,246,204,66),4*scale); pen.SetStartCap(Gdiplus::LineCapRound); pen.SetEndCap(Gdiplus::LineCapRound); pen.SetLineJoin(Gdiplus::LineJoinRound);
    graphics.DrawLines(&pen,arrow,3);
}
// Replays the scene into the back buffer, limited to the dirty region when one is given.
// The logo atlas (resource 102) is decoded only while logos are missing at some overlay's size, then released.
// The Stream Cover's picture drawn at w x h: filling it and cut to it, or whole and centred (fit) on a transparent
// rest that shows the panel. Kept until the picture, the size or the fitting changes; none for a missing file.
// An SVG path's commands as figures of a GDI+ path, in the file's coordinates.
void AddSvgPath(Gdiplus::GraphicsPath& path,const char* d) {
    double x=0,y=0,startX=0,startY=0,controlX=0,controlY=0; char command=0;
    auto skip=[&]{ while(*d==' ' || *d==',') ++d; };
    auto number=[&]{ skip(); char* end=nullptr; const double value=std::strtod(d,&end); d=end; return value; };
    auto point=[](double px,double py){ return Gdiplus::PointF(static_cast<float>(px),static_cast<float>(py)); };
    for(skip();*d;skip()) {
        if(std::isalpha(static_cast<unsigned char>(*d))) command=*d++;
        const bool relative=std::islower(static_cast<unsigned char>(command))!=0;
        const double ox=relative?x:0, oy=relative?y:0, fromX=x, fromY=y;
        switch(std::tolower(static_cast<unsigned char>(command))) {
        case 'm': x=ox+number(); y=oy+number(); startX=x; startY=y; path.StartFigure(); command=relative?'l':'L'; controlX=x; controlY=y; continue;
        case 'l': x=ox+number(); y=oy+number(); break;
        case 'h': x=ox+number(); break;
        case 'v': y=oy+number(); break;
        case 'z': path.CloseFigure(); x=startX; y=startY; controlX=x; controlY=y; continue;
        case 'c': case 's': {
            const bool smooth=std::tolower(static_cast<unsigned char>(command))=='s';
            const double x1=smooth?2*x-controlX:ox+number(), y1=smooth?2*y-controlY:oy+number();
            const double x2=ox+number(), y2=oy+number(); x=ox+number(); y=oy+number();
            path.AddBezier(point(fromX,fromY),point(x1,y1),point(x2,y2),point(x,y));
            controlX=x2; controlY=y2; continue;
        }
        default: return;
        }
        path.AddLine(point(fromX,fromY),point(x,y)); controlX=x; controlY=y;
    }
}
// The lettering in the middle of the cover, over at most 60 % of its width and height.
void DrawCoverLogo(Gdiplus::Graphics& graphics,int w,int h) {
    const float scale=std::min(w*.6f/CoverLogoWidth,h*.6f/CoverLogoHeight);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    graphics.TranslateTransform((w-CoverLogoWidth*scale)/2,(h-CoverLogoHeight*scale)/2); graphics.ScaleTransform(scale,scale);
    for(const auto& part:CoverLogoParts) {
        Gdiplus::GraphicsPath path(Gdiplus::FillModeWinding); AddSvgPath(path,part.path);
        if(part.fill) { Gdiplus::SolidBrush brush{Gdiplus::Color(part.fill)}; graphics.FillPath(&brush,&path); }
        Gdiplus::Pen pen{Gdiplus::Color(part.stroke),part.strokeWidth}; pen.SetMiterLimit(10); graphics.DrawPath(&pen,&path);
    }
}
HBITMAP CoverBitmap(const Overlay& constOverlay,const std::wstring& path,int w,int h,bool fit) {
    auto& o=const_cast<Overlay&>(constOverlay);
    const std::wstring key=path+L"|"+std::to_wstring(w)+L"x"+std::to_wstring(h)+(fit?L"|fit":L"|fill");
    if(key==o.coverKey) return o.coverBitmap;
    if(o.coverBitmap) { DeleteObject(o.coverBitmap); o.coverBitmap=nullptr; }
    o.coverKey=key; o.coverFallback=false;
    if(w<=0 || h<=0) return nullptr;
    std::unique_ptr<Gdiplus::Bitmap> image;
    if(!path.empty()) {
        image.reset(Gdiplus::Bitmap::FromFile(path.c_str()));
        if(!image || image->GetLastStatus()!=Gdiplus::Ok || !image->GetWidth() || !image->GetHeight()) { image.reset(); o.coverFallback=true; }
    }
    BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    void* bits=nullptr; HBITMAP bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!bitmap) return nullptr;
    {
        Gdiplus::Bitmap target(w,h,w*4,PixelFormat32bppPARGB,static_cast<BYTE*>(bits));
        Gdiplus::Graphics graphics(&target);
        graphics.Clear(Gdiplus::Color(0,0,0,0));
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic); graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        if(image) {
            const double iw=image->GetWidth(), ih=image->GetHeight();
            const double scale=fit?std::min(w/iw,h/ih):std::max(w/iw,h/ih);
            const float dw=static_cast<float>(iw*scale), dh=static_cast<float>(ih*scale);
            Gdiplus::ImageAttributes clamp; clamp.SetWrapMode(Gdiplus::WrapModeTileFlipXY); // No light seam at the edges.
            graphics.DrawImage(image.get(),Gdiplus::RectF((w-dw)/2,(h-dh)/2,dw,dh),0,0,static_cast<Gdiplus::REAL>(iw),static_cast<Gdiplus::REAL>(ih),Gdiplus::UnitPixel,&clamp);
        } else DrawCoverLogo(graphics,w,h);
    }
    o.coverBitmap=bitmap; return bitmap;
}
struct LogoAtlas { IStream* stream=nullptr; Gdiplus::Bitmap* bitmap=nullptr; } logoAtlas;
void ReleaseLogoAtlas() { delete logoAtlas.bitmap; if(logoAtlas.stream) logoAtlas.stream->Release(); logoAtlas={}; }
HBITMAP LogoBitmap(Overlay& o,int index,int size,COLORREF tint) {
    for(const auto& logo:o.logos) if(logo.index==index && logo.size==size) return logo.bitmap;
    if(!logoAtlas.bitmap) {
        const HRSRC resource=FindResourceW(app.instance,MAKEINTRESOURCEW(102),RT_RCDATA);
        const HGLOBAL data=resource?LoadResource(app.instance,resource):nullptr;
        if(!data) return nullptr;
        logoAtlas.stream=SHCreateMemStream(static_cast<const BYTE*>(LockResource(data)),SizeofResource(app.instance,resource));
        if(logoAtlas.stream) logoAtlas.bitmap=Gdiplus::Bitmap::FromStream(logoAtlas.stream);
        if(!logoAtlas.bitmap || logoAtlas.bitmap->GetLastStatus()!=Gdiplus::Ok) { ReleaseLogoAtlas(); return nullptr; }
    }
    BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),size,-size,1,32,BI_RGB};
    void* bits=nullptr; HBITMAP bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!bitmap) return nullptr;
    {
        Gdiplus::Bitmap target(size,size,size*4,PixelFormat32bppPARGB,static_cast<BYTE*>(bits));
        Gdiplus::Graphics graphics(&target); graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic); graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        graphics.DrawImage(logoAtlas.bitmap,Gdiplus::Rect(0,0,size,size),index%BrandLogoColumns*BrandLogoCell,index/BrandLogoColumns*BrandLogoCell,BrandLogoCell,BrandLogoCell,Gdiplus::UnitPixel);
    }
    // The logos are white: their alpha alone, premultiplied with the tint.
    auto* pixel=static_cast<uint32_t*>(bits);
    for(int i=0;i<size*size;++i) { const uint32_t a=pixel[i]>>24; pixel[i]=a<<24|(GetRValue(tint)*a/255)<<16|(GetGValue(tint)*a/255)<<8|GetBValue(tint)*a/255; }
    o.logos.push_back({index,size,bitmap}); return bitmap;
}
// Background only: the dim inks are made for the dark panel. Behind a faded panel the page shows through and can be as
// light as they are; lifted toward white as the panel fades, they keep their distance from it.
COLORREF ForegroundInk(const Overlay& o,COLORREF color) {
    if(!o.place.backgroundOnly || o.place.opacity>=100 || (color!=Ink::Muted && color!=Ink::Label && color!=Ink::Brand)) return color;
    return Mix(color,Ink::White,(100-o.place.opacity)/100.0);
}
void PaintScene(Overlay& o,HRGN dirty) {
    ++o.renderRevision;
    HDC dc=o.dc;
    SelectClipRgn(dc,dirty); o.direct=false; ++o.mapPass;
    int font=-1; bool numbered=false;
    for(const auto& c:o.scene) {
        if(dirty && !RectInRegion(dirty,&c.r)) continue;
#ifdef RACEMATE_DIAGNOSTICS
        LARGE_INTEGER commandStart{}; if(commandTiming) { GdiFlush(); QueryPerformanceCounter(&commandStart); }
        struct CommandTimer { const Overlay& o; const DrawCommand& c; LARGE_INTEGER start; ~CommandTimer() { if(!commandTiming) return; GdiFlush(); LARGE_INTEGER now{}; QueryPerformanceCounter(&now); commandTicks[o.kind][c.type]+=now.QuadPart-start.QuadPart; ++commandCalls[o.kind][c.type]; } } commandTimer{o,c,commandStart};
#endif
        switch(c.type) {
        case DrawCommand::Fill:
            if(o.pixels && (c.color==TrackMapTransparentKey || c.color==TrackMapMoveKey)) {
                // Premultiplied: nothing, or the panel colour at a quarter so the map can be grabbed.
                // Where the map's own pixels follow in this full pass, they replace it: the fill skips them.
                GdiFlush(); const std::uint32_t value=c.color==TrackMapMoveKey?0x40030405u:0;
                if(dirty) {
                    // Direct DIB writes do not inherit SelectClipRgn. Respect the
                    // dirty spans explicitly, particularly on transparent maps.
                    std::vector<BYTE> data(GetRegionData(dirty,0,nullptr));
                    if(!data.empty() && GetRegionData(dirty,static_cast<DWORD>(data.size()),reinterpret_cast<RGNDATA*>(data.data()))) {
                        const auto* region=reinterpret_cast<const RGNDATA*>(data.data()); const auto* rects=reinterpret_cast<const RECT*>(region->Buffer);
                        for(DWORD i=0;i<region->rdh.nCount;++i) {
                            RECT area{}; if(!IntersectRect(&area,&c.r,&rects[i])) continue;
                            const LONG left=std::max(0L,area.left),right=std::min(static_cast<LONG>(o.width),area.right);
                            if(right<=left) continue;
                            for(LONG y=std::max(0L,area.top);y<std::min(static_cast<LONG>(o.height),area.bottom);++y) std::fill(o.pixels+y*o.width+left,o.pixels+y*o.width+right,value);
                        }
                    }
                    break;
                }
                RECT skip{};
                if(!dirty && o.mapBitmap) for(const auto& m:o.scene) if(m.type==DrawCommand::Map && m.r.right-m.r.left==o.mapWidth && m.r.bottom-m.r.top==o.mapHeight) skip=m.r;
                const LONG left=std::max(0L,c.r.left),right=std::min(static_cast<LONG>(o.width),c.r.right);
                for(LONG y=std::max(0L,c.r.top);y<std::min(static_cast<LONG>(o.height),c.r.bottom);++y) {
                    std::uint32_t* row=o.pixels+y*o.width;
                    if(y<skip.top || y>=skip.bottom) { std::fill(row+left,row+right,value); continue; }
                    std::fill(row+left,row+std::clamp(skip.left,left,right),value); std::fill(row+std::clamp(skip.right,left,right),row+right,value);
                }
                break;
            }
            SetDCBrushColor(dc,c.color); FillRect(dc,&c.r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH))); break;
        case DrawCommand::Text: {
            if(font!=c.font) { SelectObject(dc,o.fonts[c.font]); font=c.font; }
            const COLORREF ink=ForegroundInk(o,c.color);
            if(ink==c.color) DrawLabel(dc,c,o); else { DrawCommand lifted=c; lifted.color=ink; DrawLabel(dc,lifted,o); }
            break;
        }
        case DrawCommand::DottedLine: {
            HPEN pen=CreatePen(PS_DASH,1,c.color); const auto old=SelectObject(dc,pen);
            MoveToEx(dc,c.r.left,c.r.top,nullptr); LineTo(dc,c.r.right,c.r.top); SelectObject(dc,old); DeleteObject(pen); break;
        }
        case DrawCommand::WindRing: DrawWind(dc,c); break;
        case DrawCommand::Map: PaintMap(o,c,dirty); break;
        case DrawCommand::MapCar: {
            // The number that follows on the same spot goes into the marker's bitmap.
            const DrawCommand* next=&c+1<o.scene.data()+o.scene.size()?&c+1:nullptr;
            numbered=next && next->type==DrawCommand::MapLabel && EqualRect(&next->r,&c.r);
            PaintMapCar(o,c,numbered?next:nullptr); break;
        }
        case DrawCommand::MapLabel: if(numbered) numbered=false; else PaintMapLabel(o,c); break;
        case DrawCommand::Ring: {
            // An antialiased ring around a letter centered on its ink: cap height and glyph box, not the text cell.
            const float stroke=c.shape[0], w=static_cast<float>(c.r.right-c.r.left), h=static_cast<float>(c.r.bottom-c.r.top);
            {
                Gdiplus::Graphics graphics(dc); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                Gdiplus::Pen pen(Gdiplus::Color(255,GetRValue(c.color),GetGValue(c.color),GetBValue(c.color)),stroke);
                graphics.DrawEllipse(&pen,c.r.left+stroke/2,c.r.top+stroke/2,w-stroke,h-stroke);
            }
            if(c.text.empty()) break;
            if(font!=c.font) { SelectObject(dc,o.fonts[c.font]); font=c.font; }
            OUTLINETEXTMETRICW metrics{}; metrics.otmSize=sizeof(metrics); GetOutlineTextMetricsW(dc,sizeof(metrics),&metrics);
            ABC glyph{}; GetCharABCWidthsW(dc,c.text[0],c.text[0],&glyph);
            const int x=static_cast<int>(std::lround(c.r.left+w/2-glyph.abcB/2.f-glyph.abcA));
            const int y=static_cast<int>(std::lround(c.r.top+h/2-(metrics.otmTextMetrics.tmAscent-metrics.otmsCapEmHeight/2.f)));
            SetTextColor(dc,c.color); ExtTextOutW(dc,x,y,0,nullptr,c.text.c_str(),1,nullptr); break;
        }
        case DrawCommand::Picture: {
            const int w=c.r.right-c.r.left, h=c.r.bottom-c.r.top;
            if(HBITMAP picture=CoverBitmap(o,c.text,w,h,c.align!=0)) {
                HDC source=CreateCompatibleDC(dc); const auto old=SelectObject(source,picture);
                AlphaBlend(dc,c.r.left,c.r.top,w,h,source,0,0,w,h,{AC_SRC_OVER,0,255,AC_SRC_ALPHA});
                SelectObject(source,old); DeleteDC(source);
            }
            break;
        }
        case DrawCommand::Logo: {
            const int size=c.r.right-c.r.left;
            if(HBITMAP logo=LogoBitmap(o,static_cast<int>(c.shape[0]),size,c.color)) {
                HDC source=CreateCompatibleDC(dc); const auto old=SelectObject(source,logo);
                AlphaBlend(dc,c.r.left,c.r.top,size,size,source,0,0,size,size,{AC_SRC_OVER,0,255,AC_SRC_ALPHA});
                SelectObject(source,old); DeleteDC(source);
            }
            break;
        }
        case DrawCommand::Sparkline: {
            const int count=static_cast<int>(c.text.size()); if(count<2) break;
            std::vector<Gdiplus::PointF> points(count); const float w=static_cast<float>(c.r.right-c.r.left), h=static_cast<float>(c.r.bottom-c.r.top);
            for(int i=0;i<count;++i) points[i]={c.r.left+w*i/(count-1),c.r.bottom-h*(c.text[i]-1)/1000.f};
            Gdiplus::Graphics graphics(dc); graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            const Gdiplus::Color ink(255,GetRValue(c.color),GetGValue(c.color),GetBValue(c.color));
            Gdiplus::Pen pen(ink,c.shape[0]); pen.SetLineJoin(Gdiplus::LineJoinRound); if(c.shape[1]>0) pen.SetDashStyle(Gdiplus::DashStyleDash);
            graphics.DrawLines(&pen,points.data(),count);
            Gdiplus::SolidBrush dot(ink); const float r=c.shape[0]*1.5f; graphics.FillEllipse(&dot,points.back().X-r,points.back().Y-r,2*r,2*r); break;
        }
        case DrawCommand::Hatch: {
            HBRUSH brush=CreateHatchBrush(HS_BDIAGONAL,c.color);
            SetBkMode(dc,OPAQUE); SetBkColor(dc,static_cast<COLORREF>(c.shape[0])); FillRect(dc,&c.r,brush); SetBkMode(dc,TRANSPARENT); DeleteObject(brush); break;
        }
        case DrawCommand::RoundFill: {
            const int diameter=2*static_cast<int>(c.shape[0]);
            SelectObject(dc,GetStockObject(NULL_PEN)); SelectObject(dc,GetStockObject(DC_BRUSH)); SetDCBrushColor(dc,c.color);
            RoundRect(dc,c.r.left,c.r.top,c.r.right+1,c.r.bottom+1,diameter,diameter); break;
        }
        case DrawCommand::Outline: {
            const int diameter=2*static_cast<int>(c.shape[0]), thick=std::max(1,static_cast<int>(c.shape[1]));
            const auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
            if(thick==1 && c.shape[2]==0) {
                SelectObject(dc,GetStockObject(DC_PEN)); SetDCPenColor(dc,c.color);
                RoundRect(dc,c.r.left,c.r.top,c.r.right,c.r.bottom,diameter,diameter);
            } else {
                // A wider line runs inside the edge; dashes are three line widths long.
                LOGBRUSH ink{BS_SOLID,c.color,0}; const DWORD dashes[]={static_cast<DWORD>(3*thick),static_cast<DWORD>(2*thick)};
                HPEN pen=ExtCreatePen(PS_GEOMETRIC|(c.shape[2]!=0?PS_USERSTYLE:PS_SOLID)|PS_ENDCAP_FLAT|PS_JOIN_ROUND,thick,&ink,c.shape[2]!=0?2:0,c.shape[2]!=0?dashes:nullptr);
                const auto old=SelectObject(dc,pen); const int inset=thick/2;
                RoundRect(dc,c.r.left+inset,c.r.top+inset,c.r.right-inset+(thick%2?0:1),c.r.bottom-inset+(thick%2?0:1),diameter,diameter);
                SelectObject(dc,old); DeleteObject(pen);
            }
            SelectObject(dc,brush); break;
        }
        }
    }
    SelectClipRgn(dc,nullptr);
    if(logoAtlas.bitmap) ReleaseLogoAtlas();
}
bool EnsureBuffer(Overlay& o,int width,int height,int dpi) {
    const int face=OverlayFont(o);
    if(o.dc && o.width==width && o.height==height && o.dpi==dpi && o.bufferFont==face) return false;
    ProfileScope creation(true,[&]{ return ProfileName(o,"buffer/fonts create"); });
    o.Free();
    HDC screen=GetDC(o.window);
    o.dc=CreateCompatibleDC(screen);
    // A DIB for every overlay: GDI+ antialiasing on a device bitmap takes about twice as long, GDI text the same.
    // Overlays that compose transparent pixels directly always need a DIB.
    const bool direct=o.kind==TrackMapKind || o.kind==RadarKind || o.kind==TrafficKind || o.kind==IndicatorsKind;
    bool dib=true;
#ifdef RACEMATE_DIAGNOSTICS
    // RACEMATE_DDB=1: the other overlays draw into a device bitmap again, for comparison.
    if(!direct && GetEnvironmentVariableW(L"RACEMATE_DDB",nullptr,0)) dib=false;
#endif
    if(dib) {
        BITMAPINFO info{}; info.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB}; void* bits=nullptr;
        o.bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0); o.dibPixels=static_cast<std::uint32_t*>(bits); o.pixels=direct?o.dibPixels:nullptr;
    }
    if(!o.bitmap) { o.bitmap=CreateCompatibleBitmap(screen,width,height); o.pixels=nullptr; }
    o.original=SelectObject(o.dc,o.bitmap);
    ReleaseDC(o.window,screen);
    const int size=std::max(8,MulDiv(14,dpi*o.place.scale,9600));
    o.bufferFont=face;
    auto font=[&](int pixels,int weight){ return MakeOverlayFont(face,pixels,weight); };
    auto scaled=[&](int pixels){ return MulDiv(pixels,dpi*o.place.scale,9600); };
    // The Adjustments' name in about an eighth of the height; the value in two fifths of it, or in a size that fits
    // six characters across a narrow overlay.
    const int title=std::clamp(std::min(height*13/100,width*2/17),std::max(7,scaled(11)),height),value=std::max(title,height*42/100);
    o.fonts={font(size,FW_NORMAL),font(size,FW_SEMIBOLD),font(scaled(32),FW_SEMIBOLD),font(std::max(7,scaled(11)),FW_NORMAL),font(scaled(22),FW_SEMIBOLD),font(std::max(7,scaled(11)),FW_BOLD),
        font(title,FW_SEMIBOLD),font(value,FW_SEMIBOLD),font(std::clamp(width*6/25,title,value),FW_SEMIBOLD)};
    o.originalFont=SelectObject(o.dc,o.fonts[Regular]);
    SetBkMode(o.dc,TRANSPARENT);
    o.width=width; o.height=height; o.dpi=dpi;
    return true;
}
// Rebuilds the scene and redraws only the commands that changed since the last refresh.
// An overlay's part of the profile, named after it.
std::string ProfileName(const Overlay& o,const char* part) { std::string name="overlay "; for(wchar_t c:Name(o)) name+=static_cast<char>(c<128?c:'?'); return name+": "+part; }
// The buffer with its alpha as the window's content, at the overlay's opacity.
void PresentLayered(const Overlay& o,HRGN dirty=nullptr) {
    if(!o.dc || !o.window) return;
    ProfileScope profile(true,[&]{ return ProfileName(o,"present (UpdateLayeredWindow)"); });
    auto present=[&](HWND window,LONG offset) {
        RECT r{}; GetWindowRect(window,&r); POINT position{r.left,r.top},source{offset,0}; SIZE size{o.mirror?o.width/2:o.width,o.height};
        BLENDFUNCTION blend{AC_SRC_OVER,0,static_cast<BYTE>(EffectiveOpacity(o)*255/100),AC_SRC_ALPHA};
        if(dirty) {
            RECT changed{}; GetRgnBox(dirty,&changed); RECT clip{offset,0,offset+size.cx,size.cy};
            if(!IntersectRect(&changed,&changed,&clip)) return;
            OffsetRect(&changed,-offset,0);
            UPDATELAYEREDWINDOWINFO info{sizeof(info)}; info.pptDst=&position; info.psize=&size; info.hdcSrc=o.dc; info.pptSrc=&source; info.pblend=&blend; info.dwFlags=ULW_ALPHA; info.prcDirty=&changed;
            UpdateLayeredWindowIndirect(window,&info);
        } else UpdateLayeredWindow(window,nullptr,&position,&size,o.dc,&source,0,&blend,ULW_ALPHA);
    };
    present(o.window,0); if(o.mirror) present(o.mirror,o.width/2);
}
// The outline reaches a pixel past the text's strokes, and a pixel's outline depends on the strokes beside it: a
// changed area grows by that pixel, and takes in the whole of every text it comes near, until no more join.
// The caller's region is replaced, so presenting and the Spout export cover the same pixels.
void GrowForOutline(const Overlay& o,HRGN& dirty) {
    if(!dirty || o.place.opacity>=100) return;
    HRGN grown=CreateRectRgn(0,0,0,0), part=CreateRectRgn(0,0,0,0), rest=CreateRectRgn(0,0,0,0);
    auto add=[&](RECT r) { InflateRect(&r,1,1); SetRectRgn(part,r.left,r.top,r.right,r.bottom); const bool fresh=CombineRgn(rest,part,grown,RGN_DIFF)!=NULLREGION; if(fresh) CombineRgn(grown,grown,part,RGN_OR); return fresh; };
    // Every rectangle a pixel wider all round: the region with itself a pixel to either side, then that with
    // itself a pixel above and below. A few region operations, however many rectangles the cars leave.
    CombineRgn(grown,dirty,nullptr,RGN_COPY);
    for(const bool across:{true,false}) {
        CombineRgn(part,grown,nullptr,RGN_COPY);
        for(const int step:{-1,2}) { OffsetRgn(part,across?step:0,across?0:step); CombineRgn(grown,grown,part,RGN_OR); }
    }
    for(bool joined=true;joined;) {
        joined=false;
        for(const auto& c:o.scene) if(c.type==DrawCommand::Text && !c.background) {
            RECT around=c.r; InflateRect(&around,1,1);
            if(RectInRegion(grown,&around) && add(c.r)) joined=true;
        }
    }
    DeleteObject(part); DeleteObject(rest); DeleteObject(dirty); dirty=grown;
}
// The union of rectangles, overlapping or not, in one call: a region object and a combination per rectangle cost
// about a microsecond each. Null without any.
HRGN UnionOf(const std::vector<RECT>& rects) {
    if(rects.empty()) return nullptr;
    std::vector<BYTE> data(sizeof(RGNDATAHEADER)+rects.size()*sizeof(RECT));
    auto* region=reinterpret_cast<RGNDATA*>(data.data());
    region->rdh={sizeof(RGNDATAHEADER),RDH_RECTANGLES,static_cast<DWORD>(rects.size()),static_cast<DWORD>(rects.size()*sizeof(RECT)),{}};
    RECT bounds{}; for(const RECT& r:rects) UnionRect(&bounds,&bounds,&r);
    region->rdh.rcBound=bounds; std::memcpy(region->Buffer,rects.data(),rects.size()*sizeof(RECT));
    return ExtCreateRegion(nullptr,static_cast<DWORD>(data.size()),region);
}
// A region's rectangles; without a region, the whole buffer.
std::vector<RECT> RegionRects(HRGN region,int width,int height) {
    if(!region) return {{0,0,width,height}};
    std::vector<BYTE> data(GetRegionData(region,0,nullptr));
    if(data.empty() || !GetRegionData(region,static_cast<DWORD>(data.size()),reinterpret_cast<RGNDATA*>(data.data()))) return {};
    const auto* header=reinterpret_cast<const RGNDATA*>(data.data()); const auto* rects=reinterpret_cast<const RECT*>(header->Buffer);
    return {rects,rects+header->rdh.nCount};
}
bool PaintBackgroundOpacity(Overlay& o,HRGN& dirty) {
    if(!o.dibPixels || !o.blackMatte.Ensure(o.width,o.height) || !o.whiteMatte.Ensure(o.width,o.height)) return false;
    GrowForOutline(o,dirty);
    ProfileScope passes(true,[&]{ return ProfileName(o,"alpha passes"); });
    auto full=std::move(o.scene);
    o.scene.clear();
    for(const auto& c:full) if(c.background) o.scene.push_back(c);
    const size_t count=static_cast<size_t>(o.width)*o.height;
    const std::vector<RECT> rectangles=RegionRects(dirty,o.width,o.height);
    // Each row of each rectangle within the buffer: its first pixel and its length.
    auto spans=[&](const std::vector<RECT>& list,auto action) {
        for(const auto& r:list) {
            const LONG left=std::max(0L,r.left),right=std::min(static_cast<LONG>(o.width),r.right);
            if(right>left) for(LONG y=std::max(0L,r.top);y<std::min(static_cast<LONG>(o.height),r.bottom);++y) action(static_cast<size_t>(y)*o.width+left,static_cast<size_t>(right-left));
        }
    };
    auto* dib=o.dibPixels;
    ProfileScope backgroundPass(true,[&]{ return ProfileName(o,"  alpha background"); });
    spans(rectangles,[&](size_t at,size_t n){ std::fill(dib+at,dib+at+n,0u); });
    PaintScene(o,dirty); GdiFlush();
    backgroundPass.Stop();
    // Text is left to its own ClearType pass below; the mattes take the other foreground. Only inkedRects it can they be
    // other than plain black and white: elsewhere the pixel is the background's alone, and the mattes are left out.
    // The margin takes in what reaches past its box, such as a rounded fill's extra pixel or a sparkline's dot.
    o.scene.clear(); for(const auto& c:full) if(!c.background && c.type!=DrawCommand::Text) o.scene.push_back(c);
    const int reach=std::max(4,MulDiv(8,o.dpi*o.place.scale,9600));
    ProfileScope areas(true,[&]{ return ProfileName(o,"  alpha foreground areas"); });
    // Only what reaches the repainted area counts; one that covers all of it, such as the map, makes it all foreground.
    HRGN rest=CreateRectRgn(0,0,o.width,o.height);
    if(dirty) CombineRgn(rest,rest,dirty,RGN_AND);
    RECT box{}; GetRgnBox(rest,&box); bool covered=false;
    std::vector<RECT> reached; reached.reserve(o.scene.size());
    for(const auto& c:o.scene) {
        RECT r=c.r,overlap{}; InflateRect(&r,reach,reach);
        if(!IntersectRect(&overlap,&r,&box)) continue;
        if(EqualRect(&overlap,&box)) { covered=true; break; }
        reached.push_back(r);
    }
    HRGN inked=CreateRectRgn(0,0,0,0);
    if(covered) std::swap(inked,rest);
    else if(!reached.empty()) { DeleteObject(inked); inked=UnionOf(reached); CombineRgn(inked,inked,rest,RGN_AND); CombineRgn(rest,rest,inked,RGN_DIFF); }
    const std::vector<RECT> inkedRects=RegionRects(inked,0,0), plain=RegionRects(rest,0,0);
    DeleteObject(rest);
    areas.Stop();
    ProfileScope mattes(true,[&]{ return ProfileName(o,"  alpha mattes"); });
    if(!inkedRects.empty()) {
        const auto dc=o.dc; auto* pixels=o.pixels;
        o.foregroundMatte=true; o.pixels=nullptr;
        for(auto* matte:{&o.blackMatte,&o.whiteMatte}) {
            const std::uint32_t ground=matte==&o.whiteMatte?0xffffffffu:0xff000000u;
            spans(inkedRects,[&](size_t at,size_t n){ std::fill(matte->pixels+at,matte->pixels+at+n,ground); });
            o.dc=matte->dc; o.dibPixels=matte->pixels; o.matteAreas=&inkedRects;
            PaintScene(o,inked); GdiFlush();
        }
        o.dc=dc; o.pixels=pixels; o.dibPixels=dib; o.foregroundMatte=false; o.matteAreas=nullptr;
    }
    mattes.Stop();
    DeleteObject(inked);
    passes.Stop();
    ProfileScope compose(true,[&]{ return ProfileName(o,"alpha composition"); });
    const bool transparent=TransparentContent(o);
    const unsigned baseAlpha=transparent?(app.edit?64u:0u):255u;
    const unsigned backgroundAlpha=baseAlpha*o.place.opacity/100;
    // The composed image goes into the black matte; the same scene opaque, as the text will be drawn on, into the
    // white one and the buffer. Without foreground, no ink and none of its alpha: per channel a value from a table.
    std::uint32_t faded[3][256],solid[3][256];
    for(unsigned v=0;v<256;++v) {
        const unsigned b=transparent && baseAlpha?std::min(255u,(v*255+baseAlpha/2)/baseAlpha):v, f=std::min(255u,(b*backgroundAlpha*255+32512)/65025);
        for(unsigned k=0;k<3;++k) { faded[k][v]=f<<(8*k); solid[k][v]=b<<(8*k); }
    }
    const std::uint32_t backgroundBits=backgroundAlpha<<24;
    auto background=[&](size_t i) {
        const auto back=dib[i]; const unsigned b=back&255,g=(back>>8)&255,r=(back>>16)&255;
        o.blackMatte.pixels[i]=backgroundBits|faded[0][b]|faded[1][g]|faded[2][r];
        o.whiteMatte.pixels[i]=dib[i]=solid[0][b]|solid[1][g]|solid[2][r];
    };
    spans(inkedRects,[&](size_t at,size_t n){ for(size_t i=at;i<at+n;++i) {
        const auto black=o.blackMatte.pixels[i],white=o.whiteMatte.pixels[i],back=dib[i];
        unsigned foregroundAlpha=0;
        for(unsigned shift:{0u,8u,16u}) foregroundAlpha=std::max(foregroundAlpha,255u-static_cast<unsigned>(std::clamp(static_cast<int>((white>>shift)&255)-static_cast<int>((black>>shift)&255),0,255)));
        // Most pixels near the foreground have none of it, or nothing but it: the ink alone, opaque.
        if(!foregroundAlpha) { background(i); continue; }
        if(foregroundAlpha==255) { o.blackMatte.pixels[i]=0xff000000u|(black&0xffffffu); o.whiteMatte.pixels[i]=dib[i]=black&0xffffffu; continue; }
        const unsigned alpha=foregroundAlpha+(backgroundAlpha*(255-foregroundAlpha)+127)/255;
        std::uint32_t result=alpha<<24, opaque=0;
        for(unsigned shift:{0u,8u,16u}) {
            unsigned b=(back>>shift)&255;
            if(transparent && baseAlpha) b=std::min(255u,(b*255+baseAlpha/2)/baseAlpha);
            const unsigned ink=(black>>shift)&255;
            result|=std::min(255u,ink+(b*backgroundAlpha*(255-foregroundAlpha)+32512)/65025)<<shift;
            opaque|=std::min(255u,ink+(b*(255-foregroundAlpha)+127)/255)<<shift;
        }
        o.blackMatte.pixels[i]=result; o.whiteMatte.pixels[i]=dib[i]=opaque;
    } });
    spans(plain,[&](size_t at,size_t n){ for(size_t i=at;i<at+n;++i) background(i); });
    // ClearType text over the opaque scene, as without background opacity. Each channel's share of the text color
    // there is its coverage; laid with it over the composed image, the text keeps its ClearType weight and stays
    // opaque, while the faded background shows between its strokes. The coverage and text color wait in textCover
    // and the white matte, for the outline around the strokes.
    compose.Stop();
    if(o.textCover.size()!=count) o.textCover.assign(count,0);
    o.scene.clear(); for(const auto& c:full) if(c.type==DrawCommand::Text && !c.background) o.scene.push_back(c);
    // Where each text's strokes are, a pixel wider for the outline: only there does the composed image change again.
    std::vector<RECT> lettered;
    if(!o.scene.empty()) {
        ProfileScope text(true,[&]{ return ProfileName(o,"alpha text"); });
        PaintScene(o,dirty); GdiFlush();
        for(const auto& c:o.scene) {
            const COLORREF color=ForegroundInk(o,c.color);
            const int ink[3]={GetBValue(color),GetGValue(color),GetRValue(color)};
            RECT stroked{o.width,o.height,0,0};
            for(const auto& area:rectangles) {
                RECT r{}; if(!IntersectRect(&r,&area,&c.r)) continue;
                for(LONG y=std::max(0L,r.top);y<std::min(static_cast<LONG>(o.height),r.bottom);++y) for(LONG x=std::max(0L,r.left);x<std::min(static_cast<LONG>(o.width),r.right);++x) {
                    const size_t i=static_cast<size_t>(y)*o.width+x;
                    const auto drawn=dib[i],under=o.whiteMatte.pixels[i];
                    if(o.textCover[i] || ((drawn^under)&0xffffffu)==0) continue;
                    // One coverage for the pixel, the mean of the channels': per channel, ClearType's color fringes
                    // would need an alpha of their own, and the channels short of the pixel's alpha turn dark at
                    // the stroke edges. A channel where text and ground hardly differ only counts when none differ more.
                    int sum=0,channels=0,steepest=0,widest=0;
                    for(int k=0;k<3;++k) {
                        const int span=ink[k]-static_cast<int>((under>>(8*k))&255);
                        const int cover=span?std::clamp((static_cast<int>((drawn>>(8*k))&255)-static_cast<int>((under>>(8*k))&255))*255/span,0,255):0;
                        if(std::abs(span)>widest) { widest=std::abs(span); steepest=cover; }
                        if(std::abs(span)>=24) { sum+=cover; ++channels; }
                    }
                    if(!widest) continue;
                    o.textCover[i]=static_cast<std::uint8_t>(channels?(sum+channels/2)/channels:steepest);
                    o.whiteMatte.pixels[i]=color;
                    stroked={std::min(stroked.left,x),std::min(stroked.top,y),std::max(stroked.right,x+1),std::max(stroked.bottom,y+1)};
                }
            }
            if(stroked.right<=stroked.left) continue;
            InflateRect(&stroked,1,1);
            for(const auto& area:rectangles) { RECT r{}; if(IntersectRect(&r,&stroked,&area)) lettered.push_back(r); }
        }
    }
    o.scene=std::move(full);
    ProfileScope finish(true,[&]{ return ProfileName(o,"alpha outline"); });
    spans(rectangles,[&](size_t at,size_t n){ std::memcpy(dib+at,o.blackMatte.pixels+at,n*sizeof(std::uint32_t)); });
    // Around the strokes, a dark outline in the panel's color, only where the faded background shows: the strokes
    // keep their weight, and light text stays readable over a light game. It fades in as the opacity goes down.
    // A pixel taken twice, where texts overlap, comes out the same: it starts again from the composed image.
    const unsigned outline=static_cast<unsigned>(std::clamp((100-o.place.opacity)*153/60,0,153));
    const auto coverAt=[&](LONG x,LONG y)->unsigned { return x<0 || y<0 || x>=o.width || y>=o.height?0u:o.textCover[static_cast<size_t>(y)*o.width+x]; };
    for(const auto& r:lettered) for(LONG y=std::max(0L,r.top);y<std::min(static_cast<LONG>(o.height),r.bottom);++y) for(LONG x=std::max(0L,r.left);x<std::min(static_cast<LONG>(o.width),r.right);++x) {
        const size_t i=static_cast<size_t>(y)*o.width+x;
        std::uint32_t composed=o.blackMatte.pixels[i];
        if(outline && (composed>>24)<255) {
            const unsigned edge=std::max({coverAt(x-1,y),coverAt(x+1,y),coverAt(x,y-1),coverAt(x,y+1)});
            const unsigned corner=std::max({coverAt(x-1,y-1),coverAt(x+1,y-1),coverAt(x-1,y+1),coverAt(x+1,y+1)})*181/255;
            if(const unsigned shade=std::max(edge,corner)*outline/255) {
                std::uint32_t shaded=(shade+(((composed>>24)*(255-shade))+127)/255)<<24;
                constexpr unsigned panel=Ink::Panel, ground[3]={(panel>>16)&255,(panel>>8)&255,panel&255};
                for(int k=0;k<3;++k) shaded|=((shade*ground[k]+(255-shade)*((composed>>(8*k))&255)+127)/255)<<(8*k);
                composed=shaded;
            }
        }
        if(const unsigned cover=o.textCover[i]) {
            const COLORREF color=o.whiteMatte.pixels[i]; const unsigned ink[3]={GetBValue(color),GetGValue(color),GetRValue(color)};
            const unsigned alpha=cover+(((composed>>24)*(255-cover))+127)/255;
            std::uint32_t result=alpha<<24;
            for(int k=0;k<3;++k) result|=std::min(alpha,(cover*ink[k]+(255-cover)*((composed>>(8*k))&255)+127)/255)<<(8*k);
            composed=result;
        }
        dib[i]=composed;
    }
    spans(lettered,[&](size_t at,size_t n){ std::fill(o.textCover.begin()+at,o.textCover.begin()+at+n,std::uint8_t{0}); });
    o.backgroundComposed=true; return true;
}
bool PaintBackgroundOpacity(Overlay& o) { HRGN whole=nullptr; return PaintBackgroundOpacity(o,whole); }
#ifdef RACEMATE_DIAGNOSTICS
std::array<LONGLONG,OverlayCount> refreshTicks{}; // Scene, changed areas and drawing into the buffer, per kind.
#endif
// Apply opacity to the whole lamp, including text, in premultiplied BGRA.
// The optional solid panel is already blended in BuildScene.
void ComposeIndicators(Overlay& o) {
    const auto& i=o.indicators;
    const int first=o.paintedLevels[i.abs?0:1], second=o.paintedLevels[1];
    GdiFlush();
    for(int y=0;y<o.height;++y) for(int x=0;x<o.width;++x) {
        auto& p=o.pixels[y*o.width+x];
        if(!p || p>>24) continue; // Transparent space or the move-mode backdrop.
        const bool last=i.Both() && (i.vertical?y>=o.height/2:x>=o.width/2);
        const int alpha=i.background?255:((last?second:first)*255+50)/100;
        if(alpha==255) p|=0xff000000u;
        else p=(std::uint32_t(alpha)<<24) | (((p>>16)*alpha/255)<<16) |
            ((((p>>8)&255)*alpha/255)<<8) | ((p&255)*alpha/255);
    }
}
void RefreshOverlay(Overlay& o) {
    ProfileScope profile(true,[&]{ return ProfileName(o,"update (scene, changes, drawing, present)"); });
#ifdef RACEMATE_DIAGNOSTICS
    LARGE_INTEGER started{}; QueryPerformanceCounter(&started);
    struct Timer { LONGLONG& total; LARGE_INTEGER start; ~Timer() { LARGE_INTEGER now{}; QueryPerformanceCounter(&now); total+=now.QuadPart-start.QuadPart; } } timer{refreshTicks[o.kind],started};
#endif
    RECT client{}; GetClientRect(o.window,&client);
    if(client.right<=0 || client.bottom<=0) return;
    const int dpi=GetDpiForWindow(o.window);
    // The buffer comes first: building the scene measures text with its fonts.
    // The Side by Side's buffer holds both bars: its window shows the left half, the mirror the right.
    const int width=client.right*(o.kind==SideWarningKind?2:1);
    const bool resized=EnsureBuffer(o,width,client.bottom,dpi);
    if(o.kind==IndicatorsKind) {
        const auto levels=LampLevels(o);
        if(levels!=o.paintedLevels) { o.paintedLevels=levels; o.scene.clear(); }
    }
    { ProfileScope p(true,[&]{ return ProfileName(o,"  scene"); }); BuildScene(o,width,client.bottom,dpi,app.sceneBuffer); }
    // A transparent window keeps what it was last given: an unchanged scene needs neither drawing nor presenting.
    // Opacity changes present on their own (ApplyOpacity); size and DPI changes come as a new buffer.
    if(o.layeredAlpha && !resized && app.sceneBuffer==o.scene) return;
    const bool full=resized || app.sceneBuffer.size()!=o.scene.size() || (o.layeredAlpha && !o.place.backgroundOnly);
    HRGN dirty=nullptr;
    if(!full) {
        ProfileScope changes(true,[&]{ return ProfileName(o,"  changed areas"); });
        // The old and new areas of what changed. Many small areas, such as cars moving on the track map,
        // cost more to combine and to clip against than repainting the whole scene once.
        // Past the limit, one rectangle around everything that changed: unchanged header and footer stay.
        // Measured on the track map: only the cars' own places as the copied region (ExtCreateRegion) quartered
        // the area copied, but building it and the clipped copy cost more than the larger copy saved.
        // With background only, every pixel painted is composed in software at many times the cost of copying it:
        // there the changed areas stay apart up to every car on the map, and the map is not repainted whole.
        constexpr size_t MaxChanges=24, MaxComposedChanges=4*MaxCars; size_t changed[MaxComposedChanges]; size_t count=0; bool many=false; RECT bounds{};
        const size_t most=o.place.backgroundOnly?MaxComposedChanges:MaxChanges;
        for(size_t i=0;i<app.sceneBuffer.size();++i) if(!(app.sceneBuffer[i]==o.scene[i])) {
            UnionRect(&bounds,&bounds,&app.sceneBuffer[i].r); UnionRect(&bounds,&bounds,&o.scene[i].r);
            if(count==most) many=true; else changed[count++]=i;
        }
        if(!count) return;
        if(many) {
            // A map it touches is repainted whole, which lets the track map write its cars straight into the pixels.
            for(const auto& c:app.sceneBuffer) { RECT overlap{}; if(c.type==DrawCommand::Map && IntersectRect(&overlap,&bounds,&c.r)) UnionRect(&bounds,&bounds,&c.r); }
            dirty=CreateRectRgnIndirect(&bounds);
        }
        else {
            std::vector<RECT> areas; areas.reserve(2*count);
            for(size_t n=0;n<count;++n) { areas.push_back(app.sceneBuffer[changed[n]].r); areas.push_back(o.scene[changed[n]].r); }
            dirty=UnionOf(areas);
        }
    }
#ifdef RACEMATE_DIAGNOSTICS
    if(commandTiming) {
        // Repaints whole or in part, the area painted, and which command types changed.
        auto& s=repaintStats[o.kind]; ++(full?s.full:s.partial);
        RECT box{0,0,width,client.bottom}; if(dirty) GetRgnBox(dirty,&box);
        s.pixels+=static_cast<double>(box.right-box.left)*(box.bottom-box.top); s.area+=static_cast<double>(width)*client.bottom;
        if(!full) for(size_t i=0;i<app.sceneBuffer.size();++i) if(!(app.sceneBuffer[i]==o.scene[i])) ++s.changed[app.sceneBuffer[i].type];
    }
#endif
    std::swap(o.scene,app.sceneBuffer);
    { ProfileScope p(true,[&]{ return ProfileName(o,"  drawing"); });
        o.backgroundComposed=false;
        if(!o.place.backgroundOnly || !PaintBackgroundOpacity(o,dirty)) {
            PaintScene(o,dirty);
            if(o.place.backgroundOnly && !TransparentContent(o) && o.dibPixels) {
                GdiFlush(); for(size_t i=0;i<static_cast<size_t>(o.width)*o.height;++i) o.dibPixels[i]|=0xff000000u;
            }
        }
    }
    // Keep the accumulated source regions until the next publication, including
    // multiple paints between exports. The worker has its own persistent image.
    if(!o.place.spout) { o.spoutFull=true; o.spoutDirty.clear(); }
    else if(!dirty) { o.spoutFull=true; o.spoutDirty.clear(); }
    else if(!o.spoutFull) {
        std::vector<BYTE> data(GetRegionData(dirty,0,nullptr));
        if(!data.empty() && GetRegionData(dirty,static_cast<DWORD>(data.size()),reinterpret_cast<RGNDATA*>(data.data()))) {
            const auto* region=reinterpret_cast<const RGNDATA*>(data.data()); const auto* rects=reinterpret_cast<const RECT*>(region->Buffer);
            for(DWORD i=0;i<region->rdh.nCount;++i) o.spoutDirty.push_back({static_cast<unsigned>(std::max(0L,rects[i].left)),static_cast<unsigned>(std::max(0L,rects[i].top)),static_cast<unsigned>(std::max(0L,rects[i].right)),static_cast<unsigned>(std::max(0L,rects[i].bottom))});
        }
    }
    if(o.layeredAlpha && o.kind==IndicatorsKind && o.pixels) ComposeIndicators(o);
    if(o.layeredAlpha && (o.kind==RadarKind || o.kind==TrafficKind) && o.pixels) {
        // GDI leaves its pixels without alpha: all but the transparent background become opaque.
        GdiFlush(); for(std::uint32_t* p=o.pixels,*end=p+static_cast<size_t>(o.width)*o.height;p<end;++p) if(*p && !(*p>>24)) *p|=0xff000000u;
    }
    if(o.layeredAlpha) { PresentLayered(o,dirty); if(dirty) DeleteObject(dirty); return; }
#ifdef RACEMATE_DIAGNOSTICS
    // RACEMATE_FULL_COPY=1: every refresh copies the whole window, to separate the copy's fixed cost from its area.
    if(dirty && GetEnvironmentVariableW(L"RACEMATE_FULL_COPY",nullptr,0)) { DeleteObject(dirty); dirty=nullptr; }
#endif
    if(o.mirror) InvalidateRect(o.mirror,nullptr,FALSE);
    if(dirty) { InvalidateRgn(o.window,dirty,FALSE); DeleteObject(dirty); }
    else InvalidateRect(o.window,nullptr,FALSE);
}
// X/Y store the anchor corner, rather than the changing top-left origin.
void CaptureOverlayCorner(Overlay& o) {
    if(!o.window) return;
    RECT r{}; GetWindowRect(o.window,&r);
    o.place.x=o.place.growLeft?r.right:r.left; o.place.y=o.place.growUp?r.bottom:r.top;
}
void SetOverlayOrigin(Overlay& o,int x,int y) {
    const int dpi=o.window?GetDpiForWindow(o.window):GetDpiForSystem();
    o.place.x=x+(o.place.growLeft?MulDiv(OverlayWidth(o),dpi*o.place.scale,9600):0);
    o.place.y=y+(o.place.growUp?MulDiv(BaseHeight(o),dpi*o.place.scale,9600):0);
}
// Opacity for the whole window, or per pixel for a map without background. Switching between the two needs the
// layered style set anew: a window given SetLayeredWindowAttributes refuses UpdateLayeredWindow until then.
void ApplyOpacity(const Overlay& o) {
    if(!o.window) return;
    const bool perPixel=PerPixel(o);
    if(perPixel!=o.layeredAlpha) {
        const auto style=GetWindowLongPtrW(o.window,GWL_EXSTYLE);
        SetWindowLongPtrW(o.window,GWL_EXSTYLE,style&~WS_EX_LAYERED); SetWindowLongPtrW(o.window,GWL_EXSTYLE,style|WS_EX_LAYERED);
        if(o.mirror) {
            const auto mirror=GetWindowLongPtrW(o.mirror,GWL_EXSTYLE);
            SetWindowLongPtrW(o.mirror,GWL_EXSTYLE,mirror&~WS_EX_LAYERED); SetWindowLongPtrW(o.mirror,GWL_EXSTYLE,mirror|WS_EX_LAYERED);
        }
        o.layeredAlpha=perPixel;
    }
    if(perPixel) PresentLayered(o);
    else {
        SetLayeredWindowAttributes(o.window,0,static_cast<BYTE>(o.place.opacity*255/100),LWA_ALPHA);
        if(o.mirror) SetLayeredWindowAttributes(o.mirror,0,static_cast<BYTE>(o.place.opacity*255/100),LWA_ALPHA);
    }
}
// The monitor the Side by Side's bars go on: while one is dragged, the one under the mouse, so they move over as
// soon as it gets there; otherwise the one where they are.
HMONITOR SideMonitor(const Overlay& o,const RECT& at) {
    POINT cursor{};
    return (o.dragging || o.mirrorDragging) && GetCursorPos(&cursor)?MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST):MonitorFromRect(&at,MONITOR_DEFAULTTONEAREST);
}
// The Side by Side's right bar: as far from the right edge of the monitor as the left bar is from its left edge.
void PlaceMirror(const Overlay& o) {
    RECT r{}; GetWindowRect(o.window,&r); MONITORINFO info{sizeof(info)};
    if(!GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&info)) return;
    SetWindowPos(o.mirror,HWND_TOPMOST,info.rcMonitor.left+info.rcMonitor.right-r.right,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE);
    InvalidateRect(o.mirror,nullptr,FALSE);
}
void Fit(Overlay& o,bool recover) {
    if(!o.window) return;
    InvalidateModel();
    const int dpi=GetDpiForWindow(o.window);
    const int w=MulDiv(OverlayWidth(o),dpi*o.place.scale,9600),h=MulDiv(BaseHeight(o),dpi*o.place.scale,9600);
    int x=o.place.x-(o.place.growLeft?w:0),y=o.place.y-(o.place.growUp?h:0);
    RECT r{x,y,x+w,y+h};
    HMONITOR monitor=MonitorFromRect(&r,MONITOR_DEFAULTTONULL);
    if(recover || !monitor) {
        if(!monitor) { monitor=MonitorFromWindow(app.main,MONITOR_DEFAULTTONEAREST); MONITORINFO info{sizeof(info)}; GetMonitorInfoW(monitor,&info); x=info.rcWork.left+30; y=info.rcWork.top+50; }
        MONITORINFO info{sizeof(info)}; GetMonitorInfoW(monitor,&info);
        // Kept on the monitor, not off the taskbar: overlays may cover it, as iRacing does. The Fuel Calculator stays whole.
        x=static_cast<int>(std::clamp<LONG>(x,info.rcMonitor.left-w+60,info.rcMonitor.right-60));
        const LONG maxY=o.kind==FuelKind?std::max(info.rcMonitor.top,info.rcMonitor.bottom-h):info.rcMonitor.bottom-32;
        y=static_cast<int>(std::clamp<LONG>(y,info.rcMonitor.top,maxY));
        o.place.x=x+(o.place.growLeft?w:0); o.place.y=y+(o.place.growUp?h:0);
    }
    if(o.kind==SideWarningKind) {
        // Only its height is placed by hand; across, the bars stay centred on their monitor.
        const RECT at{x,y,x+w,y+h}; MONITORINFO info{sizeof(info)}; GetMonitorInfoW(MonitorFromRect(&at,MONITOR_DEFAULTTONEAREST),&info);
        x=SideBarLeft(info.rcMonitor,o.sideApart); o.place.x=x+(o.place.growLeft?w:0);
    }
    SetWindowPos(o.window,HWND_TOPMOST,x,y,w,h,SWP_NOACTIVATE);
    o.Free(); InvalidateRect(o.window,nullptr,FALSE);
    ApplyOpacity(o);
    const int diameter=2*MulDiv(CornerRadius,dpi*o.place.scale,9600);
    SetWindowRgn(o.window,o.place.rounded?CreateRoundRectRgn(0,0,w+1,h+1,diameter,diameter):nullptr,TRUE);
    if(o.mirror) { SetWindowRgn(o.mirror,o.place.rounded?CreateRoundRectRgn(0,0,w+1,h+1,diameter,diameter):nullptr,TRUE); PlaceMirror(o); }
}
void CreateOverlayWindow(Overlay& o) {
    CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_LAYERED,L"RaceMate.Overlay",Name(o).c_str(),WS_POPUP,o.place.x,o.place.y,365,200,nullptr,nullptr,app.instance,&o);
    if(o.kind==SideWarningKind) {
        o.mirror=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,L"RaceMate.Mirror",Name(o).c_str(),WS_POPUP,0,0,0,0,nullptr,nullptr,app.instance,nullptr);
        SetWindowLongPtrW(o.mirror,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&o));
    }
    Fit(o,true);
}
void UpdateFrame(Overlay& o);
// The Side by Side's right bar shows the right half of its overlay's buffer. Dragged while overlays are moved, it
// takes the left bar along, which keeps the place.
LRESULT CALLBACK MirrorProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    auto* o=reinterpret_cast<Overlay*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(!o) return DefWindowProcW(w,m,wp,lp);
    switch(m) {
    case WM_ENTERSIZEMOVE: o->mirrorDragging=true; break;
    case WM_EXITSIZEMOVE: o->mirrorDragging=false; CaptureOverlayCorner(*o); Save(); UpdateFrame(*o); return 0;
    case WM_WINDOWPOSCHANGING:
        // Mirrored on the monitor under the mouse, at the height it is dragged to; the left bar goes to the other side.
        if(auto* p=reinterpret_cast<WINDOWPOS*>(lp); o->mirrorDragging && !(p->flags&SWP_NOMOVE)) {
            RECT now{}; GetWindowRect(w,&now); const int width=now.right-now.left; MONITORINFO info{sizeof(info)};
            if(GetMonitorInfoW(SideMonitor(*o,now),&info)) {
                const int left=SideBarLeft(info.rcMonitor,o->sideApart);
                p->x=info.rcMonitor.left+info.rcMonitor.right-left-width;
                SetWindowPos(o->window,nullptr,left,p->y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            }
        }
        break;
    case WM_WINDOWPOSCHANGED: if(o->mirrorDragging) UpdateFrame(*o); break;
    case WM_PAINT: {
        PAINTSTRUCT p{}; HDC dc=BeginPaint(w,&p); const RECT& r=p.rcPaint;
        if(o->dc) BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,o->dc,o->width/2+r.left,r.top,SRCCOPY);
        EndPaint(w,&p); return 0;
    }
    case WM_PRINTCLIENT: if(o->dc) BitBlt(reinterpret_cast<HDC>(wp),0,0,o->width/2,o->height,o->dc,o->width/2,0,SRCCOPY); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: return (app.edit || Editing(*o))?HTCAPTION:HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(w,m,wp,lp);
}
// A ring just outside an overlay marks it: red while its settings are open, dashed yellow while overlays can be moved.
// It is a window of its own, so the overlay keeps its size and content.
enum FrameStyle { NoFrame, EditingFrame, MovingFrame };
constexpr int FrameWidth=3;
int FrameStyleOf(const Overlay& o) { return !o.window || !IsWindowVisible(o.window)?NoFrame:(Editing(o)?EditingFrame:(app.edit?MovingFrame:NoFrame)); }
void PaintFrame(HWND w,HDC dc) {
    const auto* o=reinterpret_cast<const Overlay*>(GetWindowLongPtrW(w,GWLP_USERDATA)); if(!o) return;
    RECT r{}; GetClientRect(w,&r); const int thick=MulDiv(FrameWidth,GetDpiForWindow(w),96), style=(w==o->mirrorFrame?o->mirrorFrameState:o->frameState)/2;
    const int diameter=o->place.rounded?2*(MulDiv(CornerRadius,GetDpiForWindow(o->window)*o->place.scale,9600)+thick):0;
    SetDCBrushColor(dc,Ink::Panel); FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH))); // The gaps between dashes.
    LOGBRUSH ink{BS_SOLID,style==EditingFrame?RGB(235,64,52):Ink::Yellow,0}; const DWORD dashes[]={static_cast<DWORD>(3*thick),static_cast<DWORD>(2*thick)};
    const bool dashed=style==MovingFrame;
    HPEN pen=ExtCreatePen(PS_GEOMETRIC|(dashed?PS_USERSTYLE:PS_SOLID)|PS_ENDCAP_FLAT|PS_JOIN_ROUND,thick,&ink,dashed?2:0,dashed?dashes:nullptr);
    const auto oldPen=SelectObject(dc,pen); const auto oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH)); const int inset=thick/2;
    RoundRect(dc,r.left+inset,r.top+inset,r.right-inset+(thick%2?0:1),r.bottom-inset+(thick%2?0:1),diameter,diameter);
    SelectObject(dc,oldBrush); SelectObject(dc,oldPen); DeleteObject(pen);
}
LRESULT CALLBACK FrameProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    switch(m) {
    case WM_PAINT: { PAINTSTRUCT p{}; HDC dc=BeginPaint(w,&p); PaintFrame(w,dc); EndPaint(w,&p); return 0; }
    case WM_PRINTCLIENT: PaintFrame(w,reinterpret_cast<HDC>(wp)); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(w,m,wp,lp);
}
// Shows, moves or hides the ring around one of an overlay's windows to match its state, place, size and corners.
void UpdateRing(Overlay& o,HWND window,int style,HWND& frame,int& frameState,RECT& frameRect) {
    if(style==NoFrame) { if(frame && IsWindowVisible(frame)) ShowWindow(frame,SW_HIDE); frameState=-1; return; }
    if(!frame) {
        frame=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,L"RaceMate.Frame",L"",WS_POPUP,0,0,0,0,nullptr,nullptr,app.instance,nullptr);
        SetWindowLongPtrW(frame,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&o)); SetLayeredWindowAttributes(frame,0,255,LWA_ALPHA);
    }
    RECT r{}; GetWindowRect(window,&r); const int thick=MulDiv(FrameWidth,GetDpiForWindow(window),96); InflateRect(&r,thick,thick);
    const int state=style*2+o.place.rounded;
    if(state==frameState && EqualRect(&r,&frameRect) && IsWindowVisible(frame)) return;
    // Only the ring between the overlay's edge and the frame's outer edge belongs to the window.
    const int w=r.right-r.left, h=r.bottom-r.top, inner=o.place.rounded?2*MulDiv(CornerRadius,GetDpiForWindow(window)*o.place.scale,9600):0;
    HRGN ring=CreateRoundRectRgn(0,0,w+1,h+1,inner?inner+2*thick:0,inner?inner+2*thick:0), hole=CreateRoundRectRgn(thick,thick,w-thick+1,h-thick+1,inner,inner);
    CombineRgn(ring,ring,hole,RGN_DIFF); DeleteObject(hole); SetWindowRgn(frame,ring,FALSE);
    frameState=state; frameRect=r;
    SetWindowPos(frame,HWND_TOPMOST,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW); InvalidateRect(frame,nullptr,FALSE);
}
// The overlay's ring, and the Side by Side's right bar its own alike: both bars look the same while placed or edited.
void UpdateFrame(Overlay& o) {
    UpdateRing(o,o.window,FrameStyleOf(o),o.frame,o.frameState,o.frameRect);
    if(!o.mirror) return;
    const int style=!IsWindowVisible(o.mirror)?NoFrame:(Editing(o)?EditingFrame:(app.edit?MovingFrame:NoFrame));
    UpdateRing(o,o.mirror,style,o.mirrorFrame,o.mirrorFrameState,o.mirrorFrameRect);
}
// Whether a refresh is due on a timer tick at now. The deadline moves on by whole periods, so the rate
// holds on any timer: an earlier deadline from the tick time would drift (10 Hz on a 66 ms timer gave
// 7.6 Hz). Half a timer period of slack keeps an overlay at the timer's rate from skipping ticks;
// after a pause longer than a period the phase restarts instead of catching up.
bool RefreshDue(ULONGLONG& due,ULONGLONG now,int period,int slack) {
    if(now+slack<due) return false;
    due=due+period>now?due+period:now+period;
    return true;
}
// The overlay's rate, raised to 10 Hz while it shows something that moves fast: the pit limiter warning,
// or the wind arrow, which turns with the car while the Weather overlay otherwise refreshes once a second.
int RefreshRate(const Overlay& o) {
    const auto& d=o.weather.display;
    const bool windArrow=o.kind==WeatherKind && d[WindModule] && d[WindRose] && d[WindRelative] && std::isfinite(RelativeWindAngle(app.frame,HeadingLive(),MapHeading()));
    // In place of the Adjustments, at their pace, so the time left runs down smoothly.
    if(o.kind!=AdjustmentsKind && AdjustmentInPlaceOf(o)) { const auto* a=AdjustmentsOverlay(o.layout); return std::max(o.place.rate,a->place.rate); }
    return (o.kind==PitLimiterKind && app.pitVisibility.Warning()) || windArrow?std::max(o.place.rate,10):o.place.rate;
}
// While iRacing's frames set the pace, an overlay refreshes on every n-th frame (n = 60 / rate), so 15 Hz is
// every 66.7 ms exactly; in the preview, by the timer.
bool OverlayDue(Overlay& o,int rate) {
    const auto& f=app.frame;
    if(!app.preview && f.connected && f.tick>=0 && f.tickRate>0 && f.tickRate%rate==0) {
        const long long slot=f.tick/(f.tickRate/rate);
        if(o.due!=0 && slot==o.slot) return false;
        o.slot=slot; o.due=1; return true;
    }
    return RefreshDue(o.due,app.now,1000/rate,app.timerMs/2);
}
// The spotter's report for the Side by Side. A side stays lit 300 ms after it clears, so its bar does not flicker
// when iRacing's report wavers. The preview has a car 1.5 m ahead on the left and two cars on the right.
void UpdateSide() {
    if(app.preview) { app.side={1,2,1.5,std::numeric_limits<double>::quiet_NaN()}; app.sideSeen={}; return; }
    const auto now=SideTrafficOf(app.session,app.frame);
    auto hold=[&](int count,double at,int& shown,double& shownAt,ULONGLONG& seen) {
        if(count) { shown=count; shownAt=at; seen=app.now; }
        else if(app.now-seen>=300) { shown=0; shownAt=std::numeric_limits<double>::quiet_NaN(); }
    };
    hold(now.left,now.leftAt,app.side.left,app.side.leftAt,app.sideSeen[0]);
    hold(now.right,now.rightAt,app.side.right,app.side.rightAt,app.sideSeen[1]);
}
// The Radar's cars within its range; the preview has a car beside you on the left, two on the right (you are at the
// edge of three wide, as the Side by Side shows), one ahead and one behind.
void UpdateRadar(Overlay& o) {
    if(app.preview) {
        constexpr int left=1,beside=2,outside=4,ahead=0,behind=6;
        o.radarCars={{beside,.5,1},{left,1.5,-1},{outside,-3,2},{ahead,11,0},{behind,-15,0}}; return;
    }
    o.radarTracker.Update(app.session,app.frame,o.radar.range); o.radarCars=o.radarTracker.Cars();
    // Lanes forgotten (another session or car): no car glides on from where it was drawn before.
    if(o.radarTracker.Resets()!=o.radarResets) { o.radarResets=o.radarTracker.Resets(); o.radarPresent={}; o.radarNear=0; }
    if(!o.radarCars.empty()) o.radarNear=app.now;
    // Across, a car glides to its new lane in about a quarter of a second rather than jumping; one new on the radar
    // starts in its lane.
    const double seconds=(app.now-o.radarGlided)/1000.0; o.radarGlided=app.now;
    std::array<bool,MaxCars> present{};
    for(auto& c:o.radarCars) {
        const double target=c.lane+c.offset; double& at=o.radarAcross[c.index];
        if(!o.radarPresent[c.index] || seconds>1) at=target; else at+=(target-at)*(1-std::exp(-seconds/.07));
        if(std::abs(target-at)<.02) at=target;
        c.offset=at-c.lane; present[c.index]=true;
    }
    o.radarPresent=present;
}
// The cars behind you within Traffic's gap; the preview draws a sample of its own.
void UpdateTraffic(Overlay& o) {
    if(app.preview) { o.trafficCars.clear(); return; }
    o.trafficCars=CarsBehind(app.session,app.frame,o.traffic.gap,o.traffic.fasterOnly,&app.passing);
    if(!o.trafficCars.empty()) o.trafficNear=app.now;
}
bool Driving();
// Each dial's range in this car, read on getting into another car and written as a value goes beyond it.
void UpdateDialRanges() {
    const auto* own=PlayerDriver(); const std::wstring car=own?Wide(own->carPath):L"";
    if(car!=app.dialCar) {
        app.dialCar=car; app.dialRanges=0;
        if(!car.empty()) for(int d=0;d<DialCount;++d) {
            wchar_t text[64]{}; GetPrivateProfileStringW(L"Dial ranges",(car+L" "+std::to_wstring(d)).c_str(),L"",text,64,app.config.c_str());
            double low=0,high=0;
            if(swscanf_s(text,L"%lf %lf",&low,&high)==2 && low<=high) { app.dialLow[d]=low; app.dialHigh[d]=high; app.dialRanges|=1u<<d; }
        }
    }
    const auto& f=app.frame;
    if(car.empty() || !Driving()) return;
    for(int d=0;d<DialCount;++d) if(f.dialsKnown>>d&1 && std::isfinite(f.dials[d])) {
        const double v=f.dials[d]; const bool known=app.dialRanges>>d&1;
        if(known && v>=app.dialLow[d] && v<=app.dialHigh[d]) continue;
        app.dialLow[d]=known?std::min(app.dialLow[d],v):v; app.dialHigh[d]=known?std::max(app.dialHigh[d],v):v; app.dialRanges|=1u<<d;
        wchar_t text[64]{}; swprintf_s(text,L"%g %g",app.dialLow[d],app.dialHigh[d]);
        WritePrivateProfileStringW(L"Dial ranges",(car+L" "+std::to_wstring(d)).c_str(),text,app.config.c_str());
    }
}
// The adjustment being made. While one shows in place of other overlays, they refresh at once as it comes and goes.
void UpdateAdjustments() {
    const auto* overlay=AdjustmentsOverlay();
    if(!overlay) { app.dialWatcher.Reset(); return; }
    unsigned shown=0; unsigned long long hold=0;
    for(const auto& o:app.overlays) if(o.kind==AdjustmentsKind && LayoutRunning(o.layout) && (o.place.enabled || o.place.spout)) {
        hold=std::max(hold,o.adjust.tenths*100ull);
        for(int d=0;d<DialCount;++d) if(o.adjust.groups[GroupOf(d)]) shown|=1u<<d;
    }
    UpdateDialRanges();
    const int before=app.dialWatcher.Shown();
    app.dialWatcher.Update(app.frame,app.now,hold,shown);
    if(app.dialWatcher.Shown()!=before || app.dialWatcher.ChangedAt()==app.now)
        for(auto& o:app.overlays) o.due=0;
}
// Export the existing image. OBS's default Spout input uses straight alpha;
// the per-pixel Windows buffers contain premultiplied alpha.
std::string SpoutSenderName(const Overlay& o) {
    const auto layout=std::find_if(app.layouts.begin(),app.layouts.end(),[&](const Layout& l){return l.id==o.layout;});
    const auto sender=o.legacySideSender && o.customName.empty()?Numbered(Sections[o.kind],o.number):Name(o);
    const std::wstring wide=L"RaceMate - "+(layout!=app.layouts.end()?layout->name:L"Layout "+std::to_wstring(o.layout))+L" - "+sender;
    const int bytes=WideCharToMultiByte(CP_UTF8,0,wide.data(),static_cast<int>(wide.size()),nullptr,0,nullptr,nullptr);
    std::string name(static_cast<size_t>(bytes),'\0');
    WideCharToMultiByte(CP_UTF8,0,wide.data(),static_cast<int>(wide.size()),name.data(),bytes,nullptr,nullptr);
    // Spout's sender registry permits 255 UTF-8 bytes, excluding the terminator.
    if(name.size()>255) {
        size_t end=255; while(end && (static_cast<unsigned char>(name[end])&0xc0)==0x80) --end;
        name.resize(end);
    }
    return name;
}
void PublishSpout(Overlay& o) {
    if(!o.dibPixels || o.width<=0 || o.height<=0) return;
    const auto name=SpoutSenderName(o);
    if(o.spout && o.spoutName!=name) o.spout.reset();
    rm::SpoutSettings settings;
    settings.perPixel=PerPixel(o); settings.premultiplied=o.place.spoutPremultiplied; settings.opacity=EffectiveOpacity(o);
    settings.radius=o.place.rounded?MulDiv(CornerRadius,o.dpi*o.place.scale,9600):0;
    settings.panels=o.kind==SideWarningKind?2:1;
    settings.visiblePanels=o.kind==SideWarningKind && !app.edit?static_cast<unsigned>(app.side.left)+2u*app.side.right:3u;
    if(o.spout && o.spoutRevision==o.renderRevision && settings==o.spoutLastSettings && !o.spoutFull && o.spoutDirty.empty()) return;
    ProfileScope profile(true,[&]{ return ProfileName(o,"Spout image preparation and queue"); });
    const bool fresh=!o.spout;
    if(fresh) { o.spoutName=name; o.spout=std::make_shared<rm::SpoutChannel>(name); }
    GdiFlush();
    o.spoutSequence=o.spout->SubmitRegions(o.width,o.height,o.dibPixels,o.spoutDirty,settings,o.spoutFull || fresh);
    o.spoutFull=false; o.spoutDirty.clear(); o.spoutLastSettings=settings; o.spoutRevision=o.renderRevision;
}
// Your own car on track, live: the Radar's condition, near cars or not.
bool Driving() { const auto& f=app.frame; return f.connected && f.onTrack && !f.replay && f.player>=0 && f.player<MaxCars && ReferenceCar(f)==f.player; }
void PreviewData(double time);
void RenderEditorPreview(Overlay& o,bool force) {
    const int rate=RefreshRate(o);
    if(!force && o.dc && !OverlayDue(o,rate)) return;
    o.due=app.now+1000/rate;
    // Only this draw sees sample data. Restore the live model before touching
    // another overlay or its OBS source; no telemetry/analysis state is advanced.
    auto frame=app.frame; auto session=app.session; auto weather=app.weatherHistory;
    const bool preview=app.preview; const auto side=app.side;
    const double pitStripLeft=app.pitStripLeft;
    const int mapLayout=o.map.layout;
    app.preview=true; app.weatherHistory.Reset(); PreviewData(app.now/1000.0); UpdateSide();
    if(o.kind==TrackMapKind && !trackMap.ready) o.map.layout=CircleLayout;
    if(o.kind==RadarKind) UpdateRadar(o);
    if(o.kind==TrafficKind) UpdateTraffic(o);
    InvalidateModel();
    const int dpi=GetDpiForWindow(o.window);
    RECT client{}; GetClientRect(o.window,&client);
    if(client.bottom!=MulDiv(BaseHeight(o),dpi*o.place.scale,9600) || client.right!=MulDiv(OverlayWidth(o),dpi*o.place.scale,9600)) Fit(o);
    RefreshOverlay(o);
    o.map.layout=mapLayout;
    app.frame=std::move(frame); app.session=std::move(session); app.weatherHistory=std::move(weather);
    app.preview=preview; app.side=side; app.pitStripLeft=pitStripLeft;
    InvalidateModel();
}
// Ticks refresh each overlay at its own rate; everything else (settings, hide, diagnostics) forces a refresh.
void UpdateOverlays(bool force=true) {
    if(!app.overlayClass) return;
    for(auto& o:app.overlays) {
        if(!LayoutRunning(o.layout) && !LayoutPreviewing(o.layout) && !Editing(o)) { if(o.window || o.spout) DestroyOverlay(o); o.editorPreview=false; }
        else if(!o.window) CreateOverlayWindow(o);
    }
    UpdateTrackMap();
    InvalidateModel();
    const bool pitVisible=app.pitVisible=app.pitVisibility.Update(app.session,app.frame);
    app.setupDials.Update(app.session,app.frame);
    UpdateAdjustments();
    UpdateSide();
    for(auto& o:app.overlays) {
        if(!o.window) continue;
        // On your screen and to OBS each have their own switch, and Hide all and Pause OBS output act on one each.
        const bool onScreen=o.place.enabled && !app.hidden, toObs=o.place.spout && !app.obsPaused;
        bool visible=LayoutRunning(o.layout) && (onScreen || toObs) && (o.kind!=WeatherKind || std::any_of(o.weather.display.begin(),o.weather.display.begin()+WeatherPanelCount,[](bool value){return value;})) && (app.preview || (app.frame.connected && (o.kind!=PitLimiterKind || pitVisible)));
        auto style=GetWindowLongPtrW(o.window,GWL_EXSTYLE);
        const auto desired=(app.edit || Editing(o))?(style&~WS_EX_TRANSPARENT):(style|WS_EX_TRANSPARENT);
        if(style!=desired) SetWindowLongPtrW(o.window,GWL_EXSTYLE,desired);
        if(o.mirror) {
            const auto mirror=GetWindowLongPtrW(o.mirror,GWL_EXSTYLE), wanted=app.edit?(mirror&~WS_EX_TRANSPARENT):(mirror|WS_EX_TRANSPARENT);
            if(mirror!=wanted) SetWindowLongPtrW(o.mirror,GWL_EXSTYLE,wanted);
        }
        // The Side by Side shows a bar while a car is beside you on its side, both while overlays are moved.
        bool shown=visible, mirrored=false;
        bool lampsChanged=false;
        if(visible && o.kind==IndicatorsKind) {
            const auto levels=LampLevels(o);
            lampsChanged=levels!=o.paintedLevels;
            shown=app.preview || app.edit || (Driving() && (levels[0] || levels[1]));
            // Keep the OBS sender alive with a transparent frame between pulses.
            visible=shown || (Driving() && (toObs || Editing(o)));
        }
        if(o.kind==RaceAlertsKind) {
            shown=visible=visible && (app.preview || (Driving() && RaceNotice(o).type>=0));
        }
        if(o.kind==TrafficKind) {
            // While you drive with a car within the gap, and half a second after, so it doesn't flicker at its edge.
            if(visible) UpdateTraffic(o);
            shown=visible=visible && (app.preview || app.edit || (Driving() && app.now-o.trafficNear<500));
        }
        if(o.kind==AdjustmentsKind) {
            // Its own window: for a moment after you change a dial; never while it shows in place of other overlays.
            shown=visible=visible && o.adjust.replace<0 && (app.preview || app.edit || CurrentAdjustment(o.adjust).Shown());
        }
        if(o.kind==StreamCoverKind) {
            // While the garage screen is open, where the setup is, and for placing it.
            shown=visible=visible && (app.preview || app.edit || app.frame.garage);
        }
        if(o.kind==RadarKind) {
            // While you drive: with a car in range and 2 s after the last one left it, or always if so chosen.
            if(visible) UpdateRadar(o);
            shown=visible=visible && (app.preview || app.edit || (Driving() && (o.radar.always || app.now-o.radarNear<2000)));
        }
        if(app.stale && !app.preview && o.kind!=StreamCoverKind && o.kind!=RelativeKind && o.kind!=StandingsKind &&
           o.kind!=FuelKind && o.kind!=PitLimiterKind) visible=shown=false;
        if(o.kind==SideWarningKind) {
            shown=visible && (app.edit || app.side.left); mirrored=visible && (app.edit || app.side.right); visible=shown || mirrored;
            if(!onScreen) mirrored=false;
            if(mirrored!=static_cast<bool>(IsWindowVisible(o.mirror))) { ShowWindow(o.mirror,mirrored?SW_SHOWNOACTIVATE:SW_HIDE); if(mirrored) o.due=0; }
        }
        const bool layoutPreview=LayoutPreviewing(o.layout) && !app.preview && !app.hidden && (o.place.enabled || o.place.spout);
        const bool previewIdle=o.kind==RaceAlertsKind && !visible && !app.hidden &&
            ((Editing(o) && (app.preview || !Driving())) || (app.edit && onScreen && LayoutRunning(o.layout) && !app.stale));
        const bool editorPreview=(o.kind==RaceAlertsKind?previewIdle:Editing(o) && !visible) || layoutPreview;
        if(editorPreview!=o.editorPreview) { o.editorPreview=editorPreview; o.due=0; if(!editorPreview) Fit(o); }
        if(editorPreview) {
            o.spout.reset();
            // A window coming into view is drawn and handed over whole: what it was given while hidden may be gone.
            if(!IsWindowVisible(o.window)) { o.scene.clear(); ShowWindow(o.window,SW_SHOWNOACTIVATE); }
            if(o.mirror) ShowWindow(o.mirror,SW_SHOWNOACTIVATE);
            RenderEditorPreview(o,force); UpdateFrame(o); continue;
        }
        if(!onScreen && !Editing(o)) shown=false;
        if(shown && !IsWindowVisible(o.window)) { o.scene.clear(); ShowWindow(o.window,SW_SHOWNOACTIVATE); o.due=0; }
        if(!shown && IsWindowVisible(o.window)) ShowWindow(o.window,SW_HIDE);
        if(!visible || !toObs) o.spout.reset();
        UpdateFrame(o);
        if(visible) {
            // A lamp has no moving parts. A state change is immediate, and a
            // steady display needs no scene rebuild. OBS can still retry a send.
            if(o.kind==IndicatorsKind && !force && !lampsChanged && o.due && !o.scene.empty() && !toObs) continue;
            const int dpi=GetDpiForWindow(o.window);
            RECT client{}; GetClientRect(o.window,&client);
            const int rate=RefreshRate(o);
            if(force || lampsChanged) o.due=app.now+1000/rate;
            else if(!OverlayDue(o,rate)) continue;
            if(client.bottom!=MulDiv(BaseHeight(o),dpi*o.place.scale,9600) || client.right!=MulDiv(OverlayWidth(o),dpi*o.place.scale,9600)) { Fit(o); InvalidateModel(); }
            RefreshOverlay(o);
            if(toObs) PublishSpout(o);
            if(app.refreshHook) app.refreshHook(o);
        }
    }
}
// The preview's pace: the fastest enabled overlay, at least 10 Hz. Live, iRacing's frames set it.
int ReadRate() {
    int rate=10;
    for(const auto& o:app.overlays) if(Editing(o) || ((LayoutRunning(o.layout) || LayoutPreviewing(o.layout)) && (o.place.enabled || o.place.spout))) rate=std::max(rate,RefreshRate(o));
    return rate;
}
void Timer() {
    // Live, every iRacing frame ticks; the timer only keeps the window current when frames pause.
    const bool editorPreview=std::any_of(app.overlays.begin(),app.overlays.end(),[](const Overlay& o){return o.editorPreview;});
    const int ms=(app.preview || editorPreview)?1000/ReadRate():(app.frame.connected?250:1000);
    if(app.timerMs!=ms) { KillTimer(app.main,1); SetTimer(app.main,1,ms,nullptr); app.timerMs=ms; }
}
// Sample weather for the preview and diagnostics: light rain, the track cooling over the last 20 minutes.
void PreviewWeather() {
    auto& f=app.frame; f.trackWetness=4; f.precipitation=.35; f.humidity=.82; f.fog=0; f.skies=3; f.declaredWet=true;
    if(app.weatherHistory.Count()) return;
    Frame sample=f; sample.replay=false; sample.connected=true;
    for(int i=0;i<WeatherHistory::Size;++i) {
        sample.time=f.time-1170+i*30; sample.trackTemperature=34.3-1.9*i/39; sample.precipitation=.25+.1*i/39; sample.trackWetness=i<24?3:4;
        sample.airTemperature=21.9-.6*i/39; sample.humidity=.74+.08*i/39;
        app.weatherHistory.Update(app.session,sample);
    }
}
// Sample data for the preview: one race that every overlay shows alike. Lime Rock Park, as on the track map, 18 minutes;
// it starts with you on lap 8 and 630 s left and runs five minutes before it starts over. The cars keep their gaps
// and move on together: laps, clock, fuel and stints with them.
void PreviewData(double time) {
    app.session=DemoSession(); app.frame=DemoFrame(time); app.frame.pit=false;
    auto& s=app.session; auto& f=app.frame;
    s.track="Lime Rock Park"; s.trackName="limerock 2019 gp"; s.trackConfig="Grand Prix"; s.trackId=353; s.trackMeters=2470;
    s.pitStallPct=.032; s.pitSpeedLimit=56.33/3.6;
    // The limiter goes on with the pass through the pit lane that Pit Assist shows.
    f.limiterKnown=true; f.limiter=PreviewPitPass(time,(.94-1-s.pitStallPct)*s.trackMeters,(.075-s.pitStallPct)*s.trackMeters,s.pitSpeedLimit).pit;
    const double run=std::fmod(std::max(0.0,time),300.), laps=run/PreviewLeaderPace;
    f.timeTotal=1080; f.timeLeft=630-run; f.bestLap=52.9+3*.07; f.lastLap=PreviewOwnPace;
    const char* licenses[]={"A 4.21","A 3.45","B 3.88","B 2.94","A 2.67","C 3.12","B 4.05","C 2.38","D 2.71","B 1.96"};
    for(int i=0;i<10;++i) {
        auto& d=s.drivers[i]; auto& c=f.cars[i]; d.license=licenses[i];
        // 2.6 s apart on track as in the gaps, the last car a lap down behind you; laps of about 53 s.
        const double progress=(i==9?6.57:7.45+(3-i)*2.6/PreviewLeaderPace)+laps;
        c.completed=static_cast<int>(progress); c.lap=c.completed+1; c.pct=progress-c.completed; c.estTime=c.pct*PreviewLeaderPace;
        c.best=52.9+i*.07; c.last=53.4+i*.09; c.speed=s.trackMeters/PreviewLeaderPace; c.tireCompound=i%2; c.lastPitDuration=42.3; c.lastPitStationary=21.6;
        // A stop each one to six laps before lap 8, the third car in the pits now; one car joined late.
        const int stint=i==2?0:(i==6?-1:1+(i*3)%6);
        c.lastPitLap=stint>=0?8-stint:-1; c.stintLaps=stint>=0?c.lap-c.lastPitLap:-1; c.stops=i==6?-1:1;
        c.lapTopSpeed=(231.4-i*1.3-(i%3)*.8)/3.6; c.sessionTopSpeed=c.lapTopSpeed+(2.2+i%4*.6)/3.6;
    }
    const auto& own=f.cars[3]; f.lapCompleted=own.completed; f.lapPct=own.pct; f.fuel=27.4-3.12*laps;
    f.cars[1].outLap=true; f.cars[2].pit=true; f.cars[2].pitStationary=8.4; f.cars[5].surface=-1;
    PreviewWeather();
    for(auto& driver:app.session.drivers) if(driver.index>=6) {
        driver.classId=2; driver.className="GT4"; driver.classColor=0x67b7ff;
        app.frame.cars[driver.index].classPosition=driver.index-5;
    }
}
void UpdateStatus();
void RefreshPage();
void PollUpdates();
// Posted to the main window when the banner and the current page should show new state.
constexpr UINT RefreshUiMessage=WM_APP+2, RemoveOverlayMessage=WM_APP+4; // lParam: the Overlay*
// Posted by the telemetry thread when iRacing has a new frame.
constexpr UINT TelemetryMessage=WM_APP+3;
// Your class's best lap (iRacing's) and best sectors (observed), before this frame's own: the Lap Times compare with them.
struct LiveClassBests final : ClassBests {
    mutable size_t playerSlot=0;
    double Lap() const override {
        const auto& drivers=app.session.drivers;
        const int me=app.frame.player;
        if(me<0 || me>=MaxCars) return -1;
        // Validate the cached slot on each crossing, including driver swaps and roster changes.
        if(playerSlot>=drivers.size() || drivers[playerSlot].index!=me) {
            const auto it=std::find_if(drivers.begin(),drivers.end(),[&](const Driver& d){return d.index==me;});
            if(it==drivers.end()) return -1;
            playerSlot=it-drivers.begin();
        }
        double result=-1;
        for(const auto& d:drivers) {
            if(d.index<0 || d.index>=MaxCars || d.paceCar || d.spectator || d.classId!=drivers[playerSlot].classId) continue;
            const double best=app.frame.cars[d.index].best;
            if(best>0 && (result<0 || best<result)) result=best;
        }
        return result;
    }
    double Sector(int index) const override { return app.sectors.ClassBest(app.frame.player,index); }
} liveClassBests;
#include "GapTrace.inc"
void ProcessFrame(bool connected) {
    if(!connected && app.sectors.Count()) app.sectors.Reset();
    if(!connected) { app.passing.Update(app.session,Frame{}); app.watch={}; app.pendingFuel=-1; app.bookmarked=0; }
    if(app.frame.yawNorth!=app.lastYaw && std::isfinite(app.frame.yawNorth)) { app.lastYaw=app.frame.yawNorth; app.yawChanged=app.now; }
    if(!connected) { SaveBraking(); app.frame={}; app.events.Update(app.session,app.frame); app.session={}; app.pitLane.Reset(); app.refuel.Reset(); app.fuel.Reset(); app.predictor.Reset(); app.pitHistory.Reset(); app.topSpeeds.Reset(); app.lapTimes.Reset(); app.weatherHistory.Reset(); }
    else {
        if(app.frame.time!=app.lastFrameTime) { app.lastFrameTime=app.frame.time; ++app.framesProcessed; }
        { ProfileScope p("analysis: pit history"); app.pitHistory.Update(app.session,app.frame); }
        { ProfileScope p("analysis: top speeds"); app.topSpeeds.Update(app.session,app.frame); }
        { ProfileScope p("analysis: lap times"); app.lapTimes.Update(app.session,app.frame,&liveClassBests); }
        // Always, about 2 us a frame: records stay complete when a sector view is opened mid-session.
        { ProfileScope p("analysis: sector timing"); app.sectors.Update(app.session,app.frame); }
        { ProfileScope p("analysis: passing times"); app.passing.Update(app.session,app.frame); LoadPaceProfiles(app.session); SavePaceProfiles(app.session); }
        app.watch.Update(app.session,app.frame,app.passing);
        { ProfileScope p("analysis: pit stop estimate"); UpdatePitStop(); }
        { ProfileScope p("analysis: race control events"); app.events.Update(app.session,app.frame); }
        { ProfileScope p("analysis: fuel"); app.fuel.Update(app.session,app.frame,true); }
        { ProfileScope p("analysis: weather history"); app.weatherHistory.Update(app.session,app.frame); }
        { ProfileScope p("analysis: finish prediction"); app.predictor.Update(app.session,app.frame); }
    }
}
void WriteProfile();
void AutoLayout();
void Tick() {
    {
        ProfileScope total("tick (everything below)");
        app.now=GetTickCount64(); ++app.ticks;
        const bool wasStale=app.stale;
        if(app.preview) { app.stale=false; PreviewData(app.diagnostics?0:app.now/1000.0); AutoLayout(); }
        else {
            Frame frame; Session session; bool sessionChanged=false;
            bool fresh=false;
            { ProfileScope p("telemetry take (read on its own thread)"); fresh=app.pump.Take(frame,session,sessionChanged); }
            if(fresh) {
                const bool was=app.frame.connected;
                if(!was || frame.tick!=app.frame.tick || frame.session!=app.frame.session || frame.tick<0) app.lastTickAt=app.now;
                if(frame.session!=app.frame.session || !frame.connected || frame.replay) app.pendingFuel=-1;
                app.frame=frame; if(sessionChanged) { KeepIncidents(session,app.session); app.session=std::move(session); }
                if(frame.connected || was) ProcessFrame(frame.connected);
            }
            const auto& live=app.frame;
            app.stale=live.connected && View(live)==ViewMode::InCar && app.lastTickAt && app.now-app.lastTickAt>=750;
            if(app.traceGaps) {
                if(!live.connected || live.replay || View(live)!=ViewMode::InCar) {
                    if(!gapTrace.recent.empty() || !gapTrace.clips.empty()) gapTrace.Flush(app.config);
                } else if(fresh) gapTrace.Update(app.session,live,app.passing,app.now-app.lastTickAt);
            }
            if(app.stale) { app.pendingFuel=-1; app.watch={}; app.side={}; app.sideSeen={}; }
            if(app.pendingFuel>=0 && app.now>=app.refuelSetAt+250) {
                const double menu=(live.pitSvFlags&PitServiceFlag::Fuel)?live.pitSvFuel:0;
                if(live.pitMenuKnown && std::abs(menu-app.pendingFuel)<.1) {
                    app.refuelText=Format(menu,0)+L" L set"; app.pendingFuel=-1;
                } else if(app.now-app.refuelSetAt>1500) {
                    app.refuelText=live.pitMenuKnown?Format(menu,1)+L" L in menu":L"not confirmed"; app.pendingFuel=-1;
                }
            }
            AutoLayout();
        }
        { ProfileScope p("status"); UpdateStatus(); }
        { ProfileScope p("overlays (all, update and present)"); UpdateOverlays(wasStale!=app.stale); }
        { ProfileScope p("race control window"); UpdateRaceControl(); }
        PollUpdates(); Timer();
    }
    if(profiler.on) { ++profiler.ticks; if(profiler.autoWrite && app.now-profiler.start>=10000) WriteProfile(); }
}
// The last 10 s: process CPU against what was measured, then each part per second and per call.
void WriteProfile() {
    const double seconds=(app.now-profiler.start)/1000.0; if(seconds<=0) return;
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    auto ms=[&](LONGLONG ticks){ return ticks*1000.0/frequency.QuadPart/seconds; };
    const double cpu=(ProcessCpuMicroseconds()-profiler.cpuStart)/1000.0/seconds;
    std::ofstream out(std::filesystem::path(app.config).parent_path()/L"profile.txt",std::ios::trunc);
    char line[256];
    std::snprintf(line,sizeof(line),"RaceMate %s profile, last %.1f s, %.1f ticks/s, timer %d ms\n",RACEMATE_VERSION,seconds,profiler.ticks/seconds,app.timerMs); out<<line;
    std::snprintf(line,sizeof(line),"Process CPU (all threads): %.2f ms/s = %.2f %% of one core\n\n",cpu,cpu/10); out<<line;
    out<<"  ms/s     us/call   calls/s  part\n";
    auto row=[&](double perSecond,double perCall,double calls,const std::string& name){ std::snprintf(line,sizeof(line),"%7.3f  %9.1f  %8.1f  %s\n",perSecond,perCall,calls,name.c_str()); out<<line; };
    for(const auto& e:profiler.entries) row(ms(e.ticks),e.calls?e.ticks*1e6/frequency.QuadPart/e.calls:0,e.calls/seconds,e.name);
    const int parses=app.pump.Parses()-profiler.parsesStart; const LONGLONG parseTicks=app.pump.ParseTicks()-profiler.sessionStart;
    row(ms(parseTicks),parses?parseTicks*1e6/frequency.QuadPart/parses:0,parses/seconds,"session YAML parsing, on the telemetry thread");
    // The next window.
    for(auto& e:profiler.entries) { e.ticks=0; e.calls=0; }
    profiler.start=app.now; profiler.cpuStart=ProcessCpuMicroseconds(); profiler.ticks=0;
    profiler.sessionStart=app.pump.ParseTicks(); profiler.parsesStart=app.pump.Parses();
}
void ShowSettings() { ShowWindow(app.main,IsIconic(app.main)?SW_RESTORE:SW_SHOW); SetForegroundWindow(app.main); UpdateOverlays(); }
// Each also lights its button in the status bar.
void ToggleEdit() { app.edit=!app.edit; Tick(); UpdateOverlays(); RefreshPage(); UpdateStatus(); }
void ToggleHidden() { app.hidden=!app.hidden; UpdateOverlays(); RefreshPage(); UpdateStatus(); }
void ToggleObsPaused() { app.obsPaused=!app.obsPaused; UpdateOverlays(); RefreshPage(); UpdateStatus(); }
#include "Snapping.inc"
LRESULT CALLBACK OverlayProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    auto* o=reinterpret_cast<Overlay*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(m==WM_NCCREATE) { o=static_cast<Overlay*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams); o->window=w; SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(o)); }
    if(!o) return DefWindowProcW(w,m,wp,lp);
    switch(m) {
    case WM_PAINT: {
        if(!o->dc) RefreshOverlay(*o);
        ProfileScope profile(true,[&]{ return ProfileName(*o,"screen copy (WM_PAINT)"); });
#ifdef RACEMATE_DIAGNOSTICS
        if(commandTiming) {
            auto& s=copyStats[o->kind];
            // The update region's own area, which may be far less than its bounding rectangle.
            if(HRGN update=CreateRectRgn(0,0,0,0)) {
                if(GetUpdateRgn(w,update,FALSE)>NULLREGION) {
                    std::vector<BYTE> data(GetRegionData(update,0,nullptr));
                    if(!data.empty() && GetRegionData(update,static_cast<DWORD>(data.size()),reinterpret_cast<RGNDATA*>(data.data()))) {
                        const auto* header=reinterpret_cast<const RGNDATA*>(data.data()); const auto* rects=reinterpret_cast<const RECT*>(header->Buffer);
                        for(DWORD i=0;i<header->rdh.nCount;++i) s.region+=static_cast<double>(rects[i].right-rects[i].left)*(rects[i].bottom-rects[i].top);
                    }
                }
                DeleteObject(update);
            }
            const LONGLONG t0=DiagnosticTicks();
            PAINTSTRUCT p{}; HDC dc=BeginPaint(w,&p); const RECT& r=p.rcPaint; const LONGLONG t1=DiagnosticTicks();
            if(o->dc) BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,o->dc,r.left,r.top,SRCCOPY);
            GdiFlush(); const LONGLONG t2=DiagnosticTicks();
            EndPaint(w,&p); const LONGLONG t3=DiagnosticTicks();
            s.begin+=t1-t0; s.blit+=t2-t1; s.end+=t3-t2; ++s.calls; s.pixels+=static_cast<double>(r.right-r.left)*(r.bottom-r.top);
            return 0;
        }
#endif
        PAINTSTRUCT p{}; HDC dc=BeginPaint(w,&p); const RECT& r=p.rcPaint;
        if(o->dc) BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,o->dc,r.left,r.top,SRCCOPY);
        EndPaint(w,&p); return 0;
    }
    case WM_PRINTCLIENT: InvalidateModel(); RefreshOverlay(*o); if(o->dc) BitBlt(reinterpret_cast<HDC>(wp),0,0,o->width,o->height,o->dc,0,0,SRCCOPY); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: return (app.edit || Editing(*o))?HTCAPTION:HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ENTERSIZEMOVE: o->dragging=true; break;
    case WM_EXITSIZEMOVE: o->dragging=false; HideGuides(); CaptureOverlayCorner(*o); Save(); return 0;
    case WM_WINDOWPOSCHANGING:
        if(auto* p=reinterpret_cast<WINDOWPOS*>(lp); o->dragging && !(p->flags&SWP_NOMOVE)) SnapDrag(*o,*p);
        // The Side by Side's bars are dragged up or down, or onto another monitor; across they keep their distance apart.
        if(auto* p=reinterpret_cast<WINDOWPOS*>(lp); o->kind==SideWarningKind && !(p->flags&SWP_NOMOVE)) {
            RECT now{}; GetWindowRect(w,&now); const int width=p->flags&SWP_NOSIZE?now.right-now.left:p->cx, height=p->flags&SWP_NOSIZE?now.bottom-now.top:p->cy;
            const RECT at{p->x,p->y,p->x+width,p->y+height}; MONITORINFO info{sizeof(info)};
            if(GetMonitorInfoW(SideMonitor(*o,at),&info)) p->x=SideBarLeft(info.rcMonitor,o->sideApart);
        }
        break;
    case WM_WINDOWPOSCHANGED: if(o->mirror && !o->mirrorDragging) PlaceMirror(*o); UpdateFrame(*o); break; // The mirror and the rings follow while it is dragged or resized.
    case WM_DPICHANGED: Fit(*o); return 0;
    case WM_DISPLAYCHANGE: Fit(*o,true); return 0;
    case WM_DESTROY: o->spout.reset(); o->Free(); for(HWND window:{o->frame,o->mirror,o->mirrorFrame}) if(window) DestroyWindow(window); o->frame=o->mirror=o->mirrorFrame=nullptr; return 0;
    }
    return DefWindowProcW(w,m,wp,lp);
}
// Global shortcuts would swallow the keys being assigned, so release them while a shortcut field has focus.
#include "Settings.inc"
#include "RaceControl.inc"
#include "MainWindow.inc"
#include "Updates.inc"
#include "FontPicker.inc"
#include "Bands.inc"
#include "OverlaysPage.inc"
#include "OverlayPane.inc"
#include "RaceAlertRows.inc"
#include "TablePage.inc"
#include "ElementsPage.inc"
#include "TrackMapPage.inc"
#include "RaceControlPage.inc"
#include "GeneralPage.inc"
void TrayMenu() {
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,1,L"Open settings"); SetMenuDefaultItem(menu,1,FALSE); // Bold, like TPMate.
    AppendMenuW(menu,MF_STRING|(app.edit?MF_CHECKED:0),2,L"Move overlays");
    AppendMenuW(menu,MF_STRING,3,app.hidden?L"Show overlays":L"Hide overlays");
    AppendMenuW(menu,MF_STRING|(app.obsPaused?MF_CHECKED:0),7,L"Pause OBS output");
    AppendMenuW(menu,MF_STRING,6,L"Race Control");
    if(app.layouts.size()>1) {
        HMENU layouts=CreatePopupMenu();
        for(size_t i=0;i<app.layouts.size();++i) AppendMenuW(layouts,MF_STRING|(app.layouts[i].id==app.layout?MF_CHECKED:0),100+i,app.layouts[i].name.c_str());
        AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(layouts),L"Layout");
    }
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr); AppendMenuW(menu,MF_STRING,5,L"Exit");
    POINT p{}; GetCursorPos(&p); SetForegroundWindow(app.main);
    int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,app.main,nullptr);
    DestroyMenu(menu); PostMessageW(app.main,WM_NULL,0,0);
    if(choice>=100 && choice<100+static_cast<int>(app.layouts.size())) SwitchLayout(app.layouts[choice-100].id);
    if(choice==6) OpenRaceControl(); if(choice==1) ShowSettings(); if(choice==2) ToggleEdit(); if(choice==3) ToggleHidden(); if(choice==7) ToggleObsPaused(); if(choice==5) DestroyWindow(app.main);
}
// The refuel shortcut: the fuel the Fuel Calculator plans to add, rounded up to whole litres, entered in iRacing's
// pit menu: a full tank while more stops are to come, else the shortfall to the finish with your reserve.
// Nothing needed unticks the fuel. What was set shows for a moment on the Fuel Calculator and the Adjustments.
void SetRefuel() {
    const auto& f=app.frame; std::wstring text;
    app.pendingFuel=-1;
    if(app.stale) text=L"no data";
    else if(!app.preview && (!f.connected || f.replay || !f.onTrack)) text=L"not in the car";
    else {
        // A stop with more to come fills the tank: asked for in full, so it does whenever you come in. The last stop's
        // shortfall to the finish stays the same while you drive on, the fuel used meanwhile counting on both sides.
        const auto& p=Plan(); const auto window=FuelWindow(); double stop=PlannedStopFuel(window,p);
        if(stop>=0 && window.stops>1) stop=app.session.fuelCapacity;
        const double add=stop>=0?stop:BasisEstimate(p).add;
        if(add<0) text=L"waiting for laps";
        else {
            // irsdk_BroadcastPitCommand with irsdk_PitCommand_Fuel and its litres, or irsdk_PitCommand_ClearFuel.
            const unsigned litres=static_cast<unsigned>(std::ceil(add-1e-6));
            const bool sent=app.preview || (litres?SendSimMessage({9,2,litres}):SendSimMessage({9,11,0}));
            text=!sent?L"not sent":std::to_wstring(litres)+(app.preview?L" L preview":L" L sent");
            if(sent && !app.preview) app.pendingFuel=static_cast<int>(litres);
        }
    }
    app.refuelText=text; app.refuelSetAt=GetTickCount64();
    for(auto& o:app.overlays) o.due=0;
    UpdateOverlays();
}
// A shortcut's action, by its number from 1, from its keys or its button.
void RunShortcut(WPARAM which) {
    if(which==1) ToggleEdit(); if(which==2) ToggleHidden(); if(which==3) ShowSettings(); if(which==4 || which==5) StepRaceEventByHotkey(which==5?1:-1);
    if(which==6) ToggleObsPaused(); if(which==7) SetRefuel();
    if(which==8 && !app.preview && !app.stale && app.events.Bookmark(app.session,app.frame)) {
        if(app.traceGaps && View(app.frame)==ViewMode::InCar) gapTrace.Capture(true);
        app.bookmarked=GetTickCount64(); UpdateRaceControl(true); UpdateOverlays();
    }
}
#include "JoystickButtons.inc"
LRESULT CALLBACK MainProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    static const UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    if(m==taskbarCreated) {
        app.trayAvailable=Shell_NotifyIconW(NIM_ADD,&app.tray)!=FALSE;
        if(!app.trayAvailable) ShowSettings();
        return 0;
    }
    switch(m) {
    case WM_TIMER: if(wp==2) DestroyWindow(w); else Tick(); return 0;
    case WM_CLOSE:
        if(!app.trayAvailable && !app.diagnostics) { DestroyWindow(w); return 0; }
        ShowWindow(w,SW_HIDE); UpdateOverlays(); return 0;
    case WM_SIZE:
        // The edited overlay's red border shows only while the window does.
        if(wp==SIZE_MINIMIZED) { if(app.trayAvailable || app.diagnostics) ShowWindow(w,SW_HIDE); UpdateOverlays(); }
        else { LayoutMain(); if(wp==SIZE_MAXIMIZED) { RememberWindowPlacement(); Save(); } }
        return 0;
    case WM_EXITSIZEMOVE: RememberWindowPlacement(); Save(); return 0;
    case WM_GETMINMAXINFO: {
        const UINT dpi=GetDpiForWindow(w); RECT minimum{0,0,MulDiv(1000,dpi,96),MulDiv(600,dpi,96)};
        AdjustWindowRectExForDpi(&minimum,WS_OVERLAPPEDWINDOW,FALSE,WS_EX_CONTROLPARENT,dpi);
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={minimum.right-minimum.left,minimum.bottom-minimum.top}; return 0;
    }
    case TrayMessage: if(lp==WM_LBUTTONDBLCLK || lp==WM_LBUTTONUP) ShowSettings(); else if(lp==WM_RBUTTONUP || lp==WM_CONTEXTMENU) TrayMenu(); return 0;
    case WM_HOTKEY: RunShortcut(wp); return 0;
    case WM_INPUT: OnJoystickInput(reinterpret_cast<HRAWINPUT>(lp)); break; // DefWindowProc releases what came in the foreground.
    case WM_INPUT_DEVICE_CHANGE: if(wp==GIDC_REMOVAL) joyDevices.erase(reinterpret_cast<HANDLE>(lp)); return 0;
    case RefreshUiMessage: UpdateStatus(); RefreshPage(); return 0;
    case RemoveOverlayMessage: RemoveOverlayNow(reinterpret_cast<Overlay*>(lp)); return 0;
    case TelemetryMessage: Tick(); return 0;
    case WM_COMMAND:
        switch(LOWORD(wp)) {
        case NavOverlaysId: OpenOverlays(); break;
        case NavSettingsId: ShowPage(Page::Settings); break;
        case NavRaceControlId: ShowPage(Page::RaceControl); break;
        case StatusButtonId: StatusButton(HIWORD(wp)); break;
        }
        return 0;
    case WM_CTLCOLORSTATIC: {
        const HDC dc=reinterpret_cast<HDC>(wp);
        SetBkColor(dc,Background); SetTextColor(dc,reinterpret_cast<HWND>(lp)==ui.hint?UiTheme::Colors.muted:Text); return reinterpret_cast<LRESULT>(app.brush);
    }
    case WM_ERASEBKGND: { RECT r{}; GetClientRect(w,&r); FillRect(reinterpret_cast<HDC>(wp),&r,app.brush); return 1; }
    // Windows' own app mode changed: followed when the theme is left to Windows.
    case WM_SETTINGCHANGE: if(app.theme==0 && lp && !lstrcmpiW(reinterpret_cast<const wchar_t*>(lp),L"ImmersiveColorSet")) ApplyTheme(); break;
    case WM_DPICHANGED: {
        const auto* r=reinterpret_cast<RECT*>(lp); SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        ApplyUiDpi(); return 0;
    }
    case WM_DESTROY:
        trackMap.task.Cancel(); trackMap.calibration.Cancel(); app.pump.Stop();
        if(!app.diagnostics) { gapTrace.Flush(app.config); RememberWindowPlacement(); Save(); SaveBraking(); }
        CloseRaceControl();
        KillTimer(w,1); Shell_NotifyIconW(NIM_DELETE,&app.tray);
        UnregisterHotkeys(); app.hotkeysEnabled=false;
        for(auto& o:app.overlays) if(o.window) DestroyWindow(o.window);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w,m,wp,lp);
}
#ifdef RACEMATE_DIAGNOSTICS
#include "Diagnostics.inc"
#endif
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int show) {
    // A copy of RaceMate started by the updater swaps in the new version and exits.
    if(const int update=UpdateChecker::HandleSelfUpdateCommandLine(); update>=0) return update;
    struct DrawingRuntime {
        ULONG_PTR token=0;
        DrawingRuntime() { Gdiplus::GdiplusStartupInput input; input.SuppressExternalCodecs=TRUE; if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) token=0; }
        ~DrawingRuntime() { if(token) Gdiplus::GdiplusShutdown(token); }
    } drawing;
    if(!drawing.token) return 1;
#ifdef RACEMATE_DIAGNOSTICS
    const bool diagnostics=wcsstr(args,L"--diagnostics")!=nullptr;
#else
    constexpr bool diagnostics=false;
#endif
    const bool benchmark=wcsstr(args,L"--benchmark")!=nullptr || wcsstr(args,L"--verify-alpha")!=nullptr || wcsstr(args,L"--verify-editor")!=nullptr;
    app.instance=instance; app.diagnostics=diagnostics || benchmark;
    profiler.on=wcsstr(args,L"--profile")!=nullptr; profiler.start=GetTickCount64(); profiler.cpuStart=ProcessCpuMicroseconds();
    HANDLE mutex=nullptr;
    if(!app.diagnostics) {
        mutex=CreateMutexW(nullptr,FALSE,L"Local\\RaceMate.SingleInstance");
        if(mutex && GetLastError()==ERROR_ALREADY_EXISTS) { HWND existing=FindWindowW(L"RaceMate.Settings",nullptr); if(existing) { ShowWindow(existing,SW_RESTORE); SetForegroundWindow(existing); } CloseHandle(mutex); return 0; }
    }
    OverlayFontStore fonts;
    overlayFonts=&fonts;
    if(!app.diagnostics) {
        // Same as Task Manager's efficiency mode: the simulator always wins CPU time, and Windows may
        // run RaceMate on efficient cores at low clock speeds. A refresh takes well under a millisecond.
        SetPriorityClass(GetCurrentProcess(),IDLE_PRIORITY_CLASS);
        PROCESS_POWER_THROTTLING_STATE throttling{PROCESS_POWER_THROTTLING_CURRENT_VERSION,PROCESS_POWER_THROTTLING_EXECUTION_SPEED,PROCESS_POWER_THROTTLING_EXECUTION_SPEED};
        SetProcessInformation(GetCurrentProcess(),ProcessPowerThrottling,&throttling,sizeof(throttling));
    }
    PWSTR data=nullptr;
    if(app.diagnostics) {
        wchar_t current[32768]{}; GetCurrentDirectoryW(32768,current);
        app.config=std::wstring(current)+L"\\build\\qa\\settings.ini"; CreateDirectoryW(L"build\\qa",nullptr);
        if(wcsstr(args,L"--benchmark-spout")) app.config=std::wstring(current)+L"\\build\\qa\\spout-benchmark-defaults.ini";
        if(wcsstr(args,L"--benchmark-renderers")) { app.config=std::wstring(current)+L"\\build\\qa\\renderer-benchmark.ini"; DeleteFileW(app.config.c_str()); }
        if(wcsstr(args,L"--verify-editor")) app.config=std::wstring(current)+L"\\build\\qa\\editor-settings.ini";
        // Every run starts from the defaults: no check may depend on what an earlier run left behind.
        if(diagnostics) DeleteFileW(app.config.c_str());
    }
    else if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&data))) { app.config=std::wstring(data)+L"\\RaceMate"; CoTaskMemFree(data); CreateDirectoryW(app.config.c_str(),nullptr); app.config+=L"\\settings.ini"; }
    else { MessageBoxW(nullptr,L"Could not open the configuration folder.",L"RaceMate",MB_OK|MB_ICONERROR); if(mutex) CloseHandle(mutex); return 1; }
    Load();
    // Every layout's group starts open: the overlays are the first thing on the page.
    for(const auto& l:app.layouts) app.openLayoutGroups.push_back(l.id);
    if(diagnostics) {
        // One instance per kind with known settings, as the checks expect.
        for(auto it=app.overlays.begin();it!=app.overlays.end();) it=it->number>1?app.overlays.erase(it):std::next(it);
        app.startWithWindows=app.startMinimized=false;
        for(auto& o:app.overlays) {
            o.weather.display.fill(true); o.bands=DefaultBands(o.kind); o.table.columnHeaders=false; o.table.rows=9; o.table.standings={}; o.fuel.figures.fill(true); o.fuel.display.fill(true);
            auto& p=o.place; p={}; p.x=DefaultPositions[o.kind].x; p.y=DefaultPositions[o.kind].y;
            // Adjustments only in their own check: elsewhere dials change and would show it among the overlays checked.
            if(o.kind==AdjustmentsKind) p.enabled=false;
        }
    }
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES|ICC_LISTVIEW_CLASSES|ICC_HOTKEY_CLASS}; InitCommonControlsEx(&controls);
    app.brush=UiTheme::BackgroundBrush();
    WNDCLASSEXW cls{sizeof(cls)}; cls.lpfnWndProc=MainProc; cls.hInstance=instance; cls.hCursor=LoadCursorW(nullptr,IDC_ARROW); cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101)); cls.hbrBackground=app.brush; cls.lpszClassName=L"RaceMate.Settings"; RegisterClassExW(&cls);
    constexpr DWORD style=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN;
    const UINT dpi=GetDpiForSystem(); RECT size{0,0,MulDiv(1320,dpi,96),MulDiv(760,dpi,96)}; AdjustWindowRectExForDpi(&size,style,FALSE,WS_EX_CONTROLPARENT,dpi);
    app.main=CreateWindowExW(WS_EX_CONTROLPARENT,cls.lpszClassName,L"RaceMate",style,CW_USEDEFAULT,CW_USEDEFAULT,size.right-size.left,size.bottom-size.top,nullptr,nullptr,instance,nullptr);
    if(!app.main) { DeleteObject(app.brush); if(mutex) CloseHandle(mutex); return 1; }
    CreateMainUi();
    // Diagnostics compare their captures in the light theme, whatever Windows is set to.
    if(app.diagnostics) app.theme=1;
    ApplyTheme(false);
    cls.lpfnWndProc=OverlayProc; cls.hbrBackground=nullptr; cls.lpszClassName=L"RaceMate.Overlay"; RegisterClassExW(&cls);
    cls.lpfnWndProc=FrameProc; cls.lpszClassName=L"RaceMate.Frame"; RegisterClassExW(&cls);
    cls.lpfnWndProc=MirrorProc; cls.lpszClassName=L"RaceMate.Mirror"; RegisterClassExW(&cls);
    cls.lpfnWndProc=DefWindowProcW; cls.hbrBackground=CreateSolidBrush(GuideInk); cls.lpszClassName=L"RaceMate.Guide"; RegisterClassExW(&cls);
    app.overlayClass=true;
    for(auto& o:app.overlays) if(LayoutRunning(o.layout)) CreateOverlayWindow(o);
#ifdef RACEMATE_DIAGNOSTICS
    if(wcsstr(args,L"--verify-alpha")) return RunAlphaRegression();
    if(wcsstr(args,L"--verify-editor")) return RunEditorCheck();
    if(wcsstr(args,L"--benchmark-renderers")) return RunRendererBenchmark();
    if(wcsstr(args,L"--benchmark-spout")) return RunSpoutBenchmark(wcsstr(args,L"--benchmark-spout-on")!=nullptr);
    if(diagnostics) return RunDiagnostics(wcsstr(args,L"--fonts-only")!=nullptr,wcsstr(args,L"--options-only")!=nullptr);
    if(wcsstr(args,L"--benchmark-tick")) return RunTickBenchmark();
    if(wcsstr(args,L"--benchmark-live")) return RunLiveBenchmark();
#endif
    if(benchmark) {
        app.pump.Start(app.main,TelemetryMessage);
        app.hidden=app.obsPaused=true; Tick(); SetTimer(app.main,2,10000,nullptr);
        MSG message{};
        while(GetMessageW(&message,nullptr,0,0)>0) { TranslateMessage(&message); DispatchMessageW(&message); }
        DeleteObject(app.brush); return 0;
    }
    app.tray.cbSize=sizeof(app.tray); app.tray.hWnd=app.main; app.tray.uID=1; app.tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP; app.tray.uCallbackMessage=TrayMessage; app.tray.hIcon=cls.hIcon; wcscpy_s(app.tray.szTip,L"RaceMate");
    app.trayAvailable=Shell_NotifyIconW(NIM_ADD,&app.tray)!=FALSE;
    if(app.startWithWindows && !RegisterStartup(true)) MessageBoxW(app.main,L"Could not refresh the Windows startup path. Select Start with Windows again to retry.",L"RaceMate",MB_OK|MB_ICONWARNING);
    app.hotkeysEnabled=true; RegisterHotkeys(); ListenToButtons();
    app.pump.Start(app.main,TelemetryMessage);
    Tick(); RestoreWindowPlacement(StartupShowCommand(app.trayAvailable,show)); UpdateWindow(app.main);
    if(!app.hotkeyError.empty()) ShowPage(Page::Settings);
    if(app.checkUpdates) StartUpdateCheck(true);
    MSG message{}; while(GetMessageW(&message,nullptr,0,0)>0) if(!IsDialogMessageW(app.main,&message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    DeleteObject(app.brush); if(mutex) CloseHandle(mutex); return 0;
}
