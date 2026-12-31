# Overlay reference

[Documentation](README.md) · [Layouts and settings](layouts-and-settings.md) · [Fuel and pit strategy](fuel-and-pit-strategy.md)

Click an overlay in the list on the **Overlays** page to customize it. Appearance, placement and refresh rates are explained in [Layouts and settings](layouts-and-settings.md).

## Overview

| Overlay | What it shows | Default rate |
| --- | --- | ---: |
| **On track** | | |
| [Relative](#relative) | Cars around the reference car | 10 Hz |
| [Standings](#standings) | Class or overall race order and lap times | 1 Hz |
| [Track Map](track-map.md) | Car locations on a Map, Circle or Line | 20 Hz |
| [Lap Times](#lap-times) | Your last laps, stint average and best lap | 2 Hz |
| [Weather](#weather) | Current conditions, history and wind | 1 Hz |
| **Traffic and awareness** | | |
| [Race Alerts](#race-alerts) | A slow car ahead, time gained and lost in traffic | 5 Hz |
| [Traffic](#traffic) | Faster cars close behind you | 10 Hz |
| [Radar](#radar) | Cars around yours from above, lanes estimated | 20 Hz |
| [Side by Side](#side-by-side) | Bars at the screen edges while a car is beside you | 20 Hz |
| **Strategy and car** | | |
| [Fuel Calculator](#fuel-calculator) | Consumption, range, refueling and pit windows | 1 Hz |
| [Pit Assist](#pit-assist) | Limiter, pit lane progress and setup changes | 10 Hz |
| [Adjustments](#adjustments) | An in-car adjustment you make, big for a moment | 20 Hz |
| [Driving Indicators](#driving-indicators) | ABS intervention and estimated slip | On change |
| **Streaming** | | |
| [Stream Cover](#stream-cover) | Your picture over the garage screen in OBS | 5 Hz |

**Shared by several overlays:** [Table columns](#table-columns) · [Status badges](#status-badges) · [Header and footer metrics](#header-and-footer-metrics) · [OBS output](#obs-output-spout2)

## Relative

<p align="center">
  <img src="images/relative.png" alt="Relative overlay with nearby drivers centered on the reference car" width="328">
</p>

The Relative lists the cars **physically closest to you on track**, whatever their race position: cars just ahead of you on the road above your row, cars just behind below it. While you drive, the reference car is your own; while you watch, it is the car the camera follows. Your row always stays in the middle, even when one side has fewer cars.

> [!NOTE]
> The **gap** is an estimated driving time: how long the car behind needs to get to where the car ahead is **now**. For cars ahead of you that is your time, for cars behind you theirs. It is not a catch-up time, because the car ahead keeps driving meanwhile, and no promise of room to rejoin.

<details>
<summary><b>How the gap is calculated</b></summary>

- **How it is worked out.** RaceMate notes when every car passes points about every 10 m of the lap and keeps each car's last clean lap of them. Each pair is timed on the lap of the car that has to cover the distance. So a faster class behind shows when it would be where you are, a car beside you reads 0.0 in any class, and a car ahead that stopped or crawls comes closer as the distance to it shrinks.
- **Clean laps.** Watched from line to line, on track, out of the pits, without a full-course caution, without standing still, and not more than a quarter slower than the car's previous clean lap. A lap with a spin and a stop, or one crawled back with damage, never sets the pace; a little slower for tyres still does, and a second far slower lap as quick as the first (rain) becomes the new pace. The first racing lap after a rolling start counts; after a standing start it does not, as it begins by getting up to speed from the grid (nor does any lap begun within 30 s of standing still). Another car on the same entry starts afresh; a driver swap in the pits keeps the car's lap.
- **Current pace.** The lap gives the shape of the track (where it is slow, where fast); how the car drives now gives the level. Its actual time over its last 30 s of driving, divided by the time the lap takes for exactly those stretches, scales the result: rain, worn tyres or a slower driver on a class lap show within half a minute, not after a new clean lap. Standing still, the pits and telemetry gaps end that window; slow driving does not. The ratio always belongs to the lap it is measured against, so a new reference never applies it twice.
- **Stored laps.** RaceMate saves clean laps from live sessions only. The fastest clean lap of each class is kept between sessions, per layout, beside the settings (`pace\v1`), and rewritten only when a faster one is driven. In a new session it is the start reference until the session has laps of its own; the current pace scales it. A file for another track length, layout or point spacing is not used.
- **Before a car has its own clean lap**, RaceMate tries a class reference, then the previous session’s stored reference. Wet conditions from Very Lightly Wet onward have a separate file. Session changes and rewinds reload matching profiles. Before a reference is available, the measured passage is scaled by the ratio of class lap times for different classes. Where passage timing is unavailable, the fallback uses compatible SDK estimates or lap distance and pace. Ordering and time always use the current endpoints, including small backward movements.
- **Order.** The rows, and whether a car is ahead or behind, always come from positions on track. The seconds behind you therefore need not grow row by row: a faster car further back can be there sooner.

</details>

### Your row during a race

<p align="center">
  <img src="images/relative-group.png" alt="Relative with Still 2 GTP in the driver’s own gap space" width="520"><br>
  <sub>The sample notification shows where the group count appears. The surrounding rows use independent demo data.</sub>
</p>

Your own row can carry a short message:

| Message | Meaning |
| --- | --- |
| `SLOW · 180 m` | An unusually slow car on track within 350 m ahead. Pit traffic is excluded. Until RaceMate knows the normal pace there, only nearly stationary cars count. |
| `Still 2 GTP` | Two cars of a faster class within five seconds behind you are still to pass. Before the first one has passed it reads `2 GTP behind`. |
| `Ahead #14 · Lost 0.4 s` | Traffic cost you four tenths to the class rival ahead. |
| `Behind #7 · Gained 0.2 s` | You extended your lead over #7 by two tenths. |
| `BOOKMARKED` | Your [bookmark](race-control.md#bookmarks) was saved. |
| A dial and its value | An in-car change, if [Adjustments](#adjustments) is set to appear here. |

Switch **Faster groups**, **Traffic delta** and **Slow car ahead** under **Overlays → Relative → Race alerts in your row**. All three start on, and each Relative has its own choices. When several apply, the slow car comes first, then a bookmark, then the group, then the traffic delta.

- Keep the **Driver** column enabled for full messages. With only **Gap** visible, the group count appears as `2×`.
- The row has room for one traffic comparison and shows the latest. The separate [Race Alerts](#race-alerts) window can show both.
- For individual cars behind you, enable [Traffic](#traffic).

> [!WARNING]
> An empty row does not mean the track behind is clear. Always check before you change lines.

### Relative settings

<p align="center">
  <img src="images/relative-settings.png" alt="Relative settings with screen and OBS output, size, font, opacity, anchor corner and refresh rate" width="820"><br>
  <sub>Each Relative has its own settings. The current page starts with Name, Output and Window. Scroll down for Rows, Markings, Columns, Header and footer.</sub>
</p>

| Setting | What it does |
| --- | --- |
| Drivers ahead and behind | A slider from 0 to 15: how many cars the table shows on each side of your car, which stays in the middle. The default 3 shows seven rows. |
| Gap decimals | Decimal places of the gap, 0 to 3; default 1 (`1.4`). |
| Show + and − before gaps | Off by default, because the row order already tells: rows above you are ahead, rows below are behind. |
| Hide drivers in the pit lane | Leaves out cars in the pit lane; your own row always stays. |
| Class colors | Colors the stripe on the left and the car number box in each car's class color. Off: a neutral number box. |
| Lap colors | In races, names in red are at least a lap ahead of you, names in blue at least a lap behind. |

### Position in the Relative

The **P** column shows each car's race position. In a multiclass race there are two ways to count it. Choose one by expanding the **Position** row in the column list (arrow on the right):

| Choice | Meaning | Example |
| --- | --- | --- |
| In class (default) | Place within the car's own class | A GT3 car running 12th overall but 3rd among the GT3 cars shows **3** |
| Overall | Place in the whole field, across all classes | The same car shows **12** |

In a race with only one class, both give the same number. The Standings have no such choice: their position always follows their **Classes** view (see below).

## Standings

<p align="center">
  <img src="images/standings.png" alt="Standings overlay with class groups, gaps, intervals and lap times" width="528">
</p>

The Standings show the race order. In races, cars are ranked by their progress; in practice and qualifying by their best lap. Drivers without a valid lap time come last, ordered by car number or, if you choose, by iRating. Best and last laps combine live telemetry with the session results, so laps set before RaceMate was started still appear.

In a race, each class header shows the timing mode when **Gap** or **Interval** is visible. **LIVE** uses the latest track positions and observed passages. **LINE** uses the timing at the line. The bold interval in your row compares you with the car immediately ahead in the standings.

### Standings settings

| Setting | What it does |
| --- | --- |
| Leaders, Drivers ahead, Drivers behind | Three sliders: how many cars from the top of your class (0 to 10), and how many directly ahead of and behind the reference car (0 to 20 each), are listed. In the combined view the same numbers apply to the whole field. A dotted line marks where positions are skipped, so a short table still shows the leaders and your surroundings. |
| Other classes | A slider, with separate classes: how many cars every other class shows from its leader, at least; default 3. With 0 a class shows only its header, so you still see how many cars it has. |
| Classes | **Separate** groups cars by class with class positions and a header for each group. **Combined** lists the whole field in overall order. |
| My class only | Show only cars in your class or the class of the car you are watching. |
| Gap decimals | Decimal places of the gap and the interval, 0 to 3; default 1. For thousandths in qualifying and tenths in races, use a layout for each [session](layouts-and-settings.md#automatic-layouts). |
| Live positions and gaps | Updates positions, gaps and intervals continuously from track position, with measured gaps: how long ago the car ahead was where the car behind is now, as on Formula 1 timing screens; a lapped car adds whole laps at the leader's pace. Off: they change only when cars cross the start/finish line, as iRacing reports them. |
| Show + before gaps and intervals | Off by default; both always count behind the leader or the car ahead. |
| Drivers without a lap time | Ordered by car number (default) or by iRating, highest first. |
| Class header | With separate classes, each class starts with a band in its darkened color, the class name on the full color. Where the session leaves a class without a name, as hosted and league sessions can, RaceMate takes iRacing's short name for its class ID, else a name from its cars, else **Class** and its number; classes always stay apart by their ID. Expand to choose the values beside it: **Cars**, **SOF**, **Average iRating** (on by default) and **Class best lap** (off). SOF is iRacing's weighted strength of field, which counts strong drivers more; the average is the plain mean of the class's iRatings. |
| Class colors | As in the Relative. |
| Session progress | A thin bar under the header that fills by elapsed time or completed laps. |
| Pit exit row | Off by default. In races, a faded copy of your row where you would rejoin if you pitted now. |

The fastest lap in each class is shown in purple. A last lap that equals that car's own best is green.

<p align="center">
  <img src="images/standings-pit-exit.png" alt="Standings with a faded pit exit prediction and surrounding cars" width="472">
</p>

The sliders **Drivers ahead of the pit exit row** and **Drivers behind the pit exit row** below it choose how many cars around the rejoin position stay visible, even cars the normal row selection would leave out; the default is two each. How the rejoin position is estimated, and its limits, is explained under [Pit exit estimate](fuel-and-pit-strategy.md#pit-exit-estimate).

## Table columns

Relative and Standings each have their own column selection, order and formats. Every column has a switch, including Position and Gap. Drag the six dots on the left to reorder a column. Hidden columns keep their place. Expand the arrow on the right for additional options.

Use **Columns → Copy to another table → Copy to...** to copy shared columns, their order and formatting. When copying between Relative and Standings, each keeps its own Best and Last switches. Relative also keeps its Position option and Standings keeps Laps and Gained. Two tables of the same kind copy those settings too. Row counts and gap decimals stay unchanged.

**Header and footer → Column headings** controls the labels above the rows. Turn it off to let columns shrink to the width of their values.

| Column (heading) | What it shows | Options when expanded |
| --- | --- | --- |
| Position (P) | Race position. | Relative: **In class** (default) or **Overall**, see [Position in the Relative](#position-in-the-relative). Standings: follows the **Classes** view. |
| Car number (#) | Car number in a box in the class color. | – |
| Driver | The driver's name, optionally followed by a [status badge](#status-badges). | Choose **First name Last name**, **F. Last name** or **F Last name**. |
| Gap (GAP) | Relative: time to the reference car. Standings: time behind the class leader, or laps (`1 L`) when lapped. Decimals under **Gap decimals** on each table's page. | – |
| Interval (INT) | Time to the car directly ahead, also when that car is not listed. Standings only; decimals as for the gap. | – |
| Best lap / Last lap | Fastest lap of this session and the most recent lap. | – |
| Top speed (TOP) | Each car's top speed in km/h. iRacing reports only your own car's speed, so the others' is worked out from how far they get around the track in half a second; expect it a few km/h off. A lap counts only when RaceMate saw all of it, so after joining, a tow or a reset it shows `—` until the next whole lap. Off by default. | **Last lap** (default), **Session** or both side by side, the last lap on the left. With column headings: `TOP LAP` and `TOP SES`. |
| License | License class and safety rating, for example `A 3.45`. | Short view: safety rating only (`3,45`). |
| iRating | The driver's iRating. | Short view in thousands (`2,4K`). |
| Safety and iRating (RATING) | iRating in a badge colored like the license class. | Short view in thousands. |
| iRating change (iR ±) | Estimated iRating gain or loss if the race ended in the current order. | – |
| Car brand (CAR) | Manufacturer logo, name, or both; the first letter where no logo exists. | **Show logo**, **Show name**. |
| Team name (TEAM) | The car's team in team events. iRacing repeats the driver's name in solo events. Off by default. | Set the [status badge](#status-badges) under **Markings**. |
| Tires | D for dry, W for wet, or the compound initial such as S/M/H for cars with several compounds. | – |
| Laps since stop (STINT) | Laps since the last stop or the start, for example `L12`; `L-` until RaceMate has seen one. | – |
| Pit stops (STOPS) | Stops observed in this race; `?` when RaceMate joined late and may have missed some. | – |
| Last pit lap (PIT LAP) | Lap of the last observed pit entry. | – |
| Pit lane time (PIT TIME) | Time from pit entry to pit exit. | – |
| Pit stop time (PIT STOP) | Estimated time standing in the pit stall, optionally marked `≈`. | – |
| Sector times (S1, S2 … or S1.1, S1.2 …) | One column per sector or mini-sector. A new S1 clears the previous lap's later sectors. | **Sector detail** selects the number of splits. **Show** selects **Times**, **Gap to the class best** or **Gap to you**. See [sector comparisons and colours](sector-timing.md#relative-and-standings). |
| Fuel to finish (FUEL) | For cars of your class: green **END** if they can reach the finish at normal consumption, yellow **SAVE** if only with fuel saving; see the [strategy guide](fuel-and-pit-strategy.md#opponent-fuel-end-and-save). | – |
| Completed laps (LAPS) | Laps completed instead of the current lap number. Standings only. | – |
| Positions gained (GAIN) | ▲/▼ places won or lost against the starting grid. Standings only. | – |

### Status badges

Under **Markings → Status badges**, select **After driver name**, **After team name**, both or neither. Each badge follows its column. **Black flag**, **Slowdown** and **Required repairs** apply to both badges. Older layouts that showed a badge only after the team name keep that appearance.

Both badges show the same status in this order of priority.

```text
PIT > TOW > DQ > BLACK > REPAIR > SLOW > OUT > AI
```

**AI** marks a computer-controlled driver when the field includes both human and AI drivers. A higher-priority status such as **PIT** temporarily replaces the badge. The iRating column shows **AI** for these drivers. They are excluded from SOF, average iRating and iRating changes.

**Pace car.** While the pace car is out on the circuit, the Relative lists it as **Pace Car** with a yellow **PACE** badge and its distance, without a position, number or other values. In the pits it is not shown; the Standings never list it.

**OUT** lasts from an observed pit exit until the next line crossing. Towing is taken from the SDK for your car and inferred for others from a direct return to the stall. An inferred status is limited by what RaceMate has actually observed.

## Fuel Calculator

<p align="center">
  <img src="images/fuel-calculator.png" alt="Fuel Calculator panel with tank, consumption, pit window and targets" width="440">
</p>

The Fuel Calculator groups information into switchable, reorderable modules: drag a module up or down by the six dots at its left in the settings list. Choose **Panel** for stacked modules or **Strip** for a horizontal arrangement. Options unsupported by the strip are labeled **Panel only** in settings.

| Module | Shows |
| --- | --- |
| Tank | Current fuel, range in laps and a finish requirement/spare marker |
| Consumption | Last lap; averages of 3, 10 and 5 laps; race average; minimum and maximum; the qualifying maximum |
| Last 10 laps | Whole-lap consumption history against the 10-lap average |
| Refuel to finish | Additional fuel required, including your reserve, or fuel left at the finish above it |
| One lap shorter | The same if the race runs a lap shorter than forecast, as when the leader still has to stop |
| Pit window | Earliest and latest stop lap |
| Pit window timeline | Full-tank stint blocks, window in green and current lap in yellow |
| Pit exit | Predicted class position, car ahead and pit loss; off by default |
| Target and adjacent rows | Maximum per-lap burn for the normal target and one fewer, one extra or two extra laps, with the fuel to add when you stop on that lap; outside races the laps the fuel lasts at the average, and the most per lap for one fewer or more |
| Leader forecasts | Fractional leader distance and projected final-lap start clock; off by default |

Expand **Consumption** to select its individual figures; the strip shows the same figures, one cell each, the one you plan with in blue (see [consumption learning](fuel-and-pit-strategy.md#consumption-learning)), **Last 10 laps** to enable yellow caution markers, and **Target** to switch the fuel to add on the target rows. Caution laps still do not contribute to the consumption average. Adjacent card modules (refuel, one lap shorter, pit window) share a row, up to three, and adjacent target modules share a band.

<p align="center">
  <img src="images/fuel-strip.png" alt="Fuel Calculator in a horizontal strip" width="820">
</p>

Fuel learning, finish projections, surplus colors and pit assumptions are described in [Fuel and pit strategy](fuel-and-pit-strategy.md).

## Pit Assist

<p align="center">
  <img src="images/pit-assist.png" alt="Pit Assist in the pit lane with an ABS adjustment that differs from the loaded setup, and the warning after pit exit with the limiter still on" width="747"><br>
  <sub>Left: in the pit lane with the limiter off and ABS changed since the setup. Right: past pit exit with the limiter still on.</sub>
</p>

Pit Assist appears on pit approach and in the pit lane **while driving your own car**. It is not a general spectator overlay.

| Appearance | Meaning |
| --- | --- |
| Green | Limiter active |
| Red | Limiter not active |
| Gray | The car's limiter status is unavailable |
| Flashing red after pit exit | Limiter still active; **TURN OFF PIT LIMITER** |

When you exceed the limit on approach or in the lane, the speed field shows how much you need to slow down. For example, `+12 km/h · 80` means you are 12 km/h over an 80 km/h limit.

After pit exit it hides when the limiter is off. If the limiter remains on, the warning continues until you disable it.

### Pit lane progress

<p align="center">
  <img src="images/pit-lane-progress.png" alt="Pit lane strip on the way in, in the lane and towards the exit" width="820"><br>
  <sub>Left to right: braking for the pit entry, in the lane towards your box, past the box towards the exit.</sub>
</p>

**Pit lane progress** is enabled by default. A strip under the limiter bar shows the pit lane from before the entry to past the exit: your car, **your box** in yellow, the entry and exit lines, and an orange **brake point**. The line below says what comes next, with your speed against the pit speed limit. The strip keeps its start from the moment it appears, so it doesn't shift when you reach the entry.

**Countdown in** defaults to **Metres** along the lap. Choose **Seconds** for tenths of a second at your current speed. When you are nearly stopped, the display switches back to metres.

| Phase | Text |
| --- | --- |
| Approaching above the limit | **Brake for pit entry in 110 m** (or **2.2 s**), then **BRAKE NOW**; speed in orange while above the limit |
| Approaching at or below the limit | **Pit entry in … m** |
| In the lane before your box | **Box in 104 m · brake in 86 m** |
| Stopped in your box | **In your box** |
| Towards the exit | **Limiter off in 62 m**; the exit line turns green |

Your box position and the speed limit come from iRacing's session information. The entry and exit lines are learned from any car that drives into or out of the pit lane, then kept per track; until then the strip shows your box and its brake point only. Distances are along the lap, so the box is placed by its distance from start/finish rather than its side of the lane.

The entry brake point uses your car's deceleration, measured from your own braking zones with the pedal well down and kept per car, with a 5 % margin. Until it is learned, RaceMate assumes 10 m/s². The countdown shows the brake point coming, so no reaction time is added. Braking into the box assumes 7 m/s². Neither is learned in Preview, where a car drives through the pit lane at the limit, stops in its box and leaves again.

**Setup changes** is enabled by default. In the pit lane it lists supported adjustments that differ from the loaded setup, showing current and setup values: brake bias, ABS, traction control, throttle map, fuel mixture and engine braking where available. If a dial already differs when you enter the car, RaceMate treats it as not comparable for that car and leaves it out.

## Side by Side

<p align="center">
  <img src="images/side-warning.png" alt="Side by Side bar at the left screen edge while a car is beside you" width="14">
</p>

Enable **Side by Side** under **Overlays**. It starts off by default. When iRacing's spotter reports a car alongside you (`CarLeftRight`), a narrow bar lights up on the corresponding edge of your screen. The bars work **only while you drive your own car**. Each stays lit for 300 ms after its side clears to prevent flicker.

| Appearance | Meaning |
| --- | --- |
| Red bar | A car beside you on that side |
| Two red stripes | Two cars on that side |
| Amber block | The estimated position of the car beside you. The block moves up when the car is ahead and down when it is behind. The bar spans 7 m in each direction. |

The spotter tells the side, but not which car is there. RaceMate takes the nearest car within 10 m along the lap as the one beside you. With cars on both sides their lap distance cannot tell which is where, so neither bar shows a block then. Turn off **Show car position** to hide the block and keep the warning bars.

**Distance between the bars** centres the pair on your monitor. At 100% the bars sit at the screen edges. Reduce it to bring them towards the centre, down to 20% of the screen width. Drag either bar up, down or onto another monitor and the other follows at the same height. Size, opacity and rounded corners apply to both. In Move mode, both bars are visible and turn grey on a clear side. Side by Side has no header or footer.

## Radar

<p align="center">
  <img src="images/radar.png" alt="Radar with the cars around yours from above and their distances" width="180">
</p>

The cars around yours from above: your car in the middle, outlined in yellow, the others in their class colour, how far ahead or behind they are up and down the radar. Dashed guides mark every quarter of the range, labelled at half and full range. Where the spotter reports cars beside you, the lanes there are shaded red. The Radar is off by default; switch it on under **Overlays**.

| Setting | Choices |
| --- | --- |
| Background and frame | On: a panel like the other overlays. Off: transparent, only cars, guides and distances over the game |
| Range | 10, 20 (default), 30 or 40 m ahead and behind |
| While you drive | **Cars near** (default) shows the radar until 2 s after the last car leaves its range. **Always** keeps it visible even with no nearby cars. |
| Distances | The gap bumper to bumper to the nearest car ahead and behind, in any lane, beside it on the outer side; with one decimal under 10 m |

Both visibility settings under **On the radar** apply while you drive your own car. The radar stays visible in Move and Preview.

<details>
<summary><b>How lanes are estimated</b></summary>

**Lanes are estimated.** iRacing reports where every car is along the lap, but not across the track. Distances ahead and behind come from each car's share of the lap (`CarIdxLapDistPct`) times the track length, and the bumper-to-bumper gaps take every car as 4.6 m long: estimates along the racing line, not measured spacing or real car lengths. Lanes come from the spotter (`CarLeftRight`):

- The cars beside you, as many as it reports, take the side it reports: a car within 5.5 m that had that side keeps it, otherwise the nearest within 8 m. Two cars on one side are in two lanes, since you are then at the edge of three wide.
- A car that clearly overlaps yours (within 3.5 m) is beside you even when the spotter doesn't report it, as when you stand beside the track or a car has only just come alongside: on the one side the spotter reports, else the side it was last on, else the free side.
- A car keeps its lane for 3 s after it was last beside you, and as long as it is within 8 m of you or beside another car. Only then does it count as in your lane, so cars don't jump into your lane while overtaking or being overtaken.
- Two cars in your lane, ahead or behind, that overlap each other must be side by side: they are drawn half a lane to either side, and stay so until they no longer overlap at all. Each keeps the side it was last on, beside you or beside another car; otherwise the one ahead goes left. A third car in such a row goes beside its neighbour.

</details>

A car that changes lane glides across in about a quarter of a second. Cars in the pit lane appear only while you are in it too. Like Side by Side, the Radar has no header or footer.

## Race Alerts

<p align="center">
  <img src="images/race-alerts.png" alt="Race Alerts: time lost to the car ahead and gained on the car behind, and a slow car 180 m ahead" width="656"><br>
  <sub>Left: Traffic delta with both rivals. Right: Slow car ahead.</sub>
</p>

Race Alerts is a small window of its own. While you drive it appears only when there is something to report. It starts off; switch it on under **Overlays**. Both messages are selected at first. **Slow car ahead** takes priority over **Traffic delta**.

| Message | When it appears |
| --- | --- |
| Traffic delta | Compares your gaps to the class positions immediately ahead and behind independently. Each result requires the same traffic car to pass both of you or both of you to pass that car. Same-class lapping counts. An ordinary battle for position does not. |
| Slow car ahead | Shows the changing distance along the track to the nearest confirmed unusually slow car within 350 m. Cars in the pit lane are excluded. The preview stays at 180 m. |

**When a GTP passes your group**, RaceMate starts measuring before the first pass in each pair. Once the GTP has passed the car behind and then you, you see the rear result. Once it also clears the car ahead, you see the front result. **When you pass a slower car**, the order reverses. The front comparison finishes when you pass it, the rear comparison when your pursuer also passes it.

| Example | Gap before | Gap after | Your result |
| --- | ---: | ---: | --- |
| Ahead #14 | 1.2 s | 1.6 s | Lost 0.4 s |
| Behind #7 | 0.8 s | 1.0 s | Gained 0.2 s |

Each result lasts four seconds. A single result shows **Lost in traffic** or **Gained in traffic**. If the two overlap, **Traffic delta** shows both, with the car ahead on top. The latest result for each side replaces its previous one. The change includes everything that happened during the measured interval, including driving mistakes and pace differences. Check **Relative** for the current gap. Changes under 0.05 s and comparisons without reliable measurements are omitted.

**Window → Refresh rate** defaults to 5 Hz for Race Alerts. The traffic analysis samples at most five times a second, independently of the display rates of Relative and Traffic. Saved rates remain configurable per window.

For a **slow warning only**, leave **Slow car ahead** on and turn off **Traffic delta**. If you want it only in the separate window, turn off **Slow car ahead** under **Relative** as well. You can use different settings per layout.

To see an example, open the overlay's settings outside live driving and click **Preview** beside an enabled message. **Reset** returns to the default preview.

<p align="center"><img src="images/race-alerts-settings.png" alt="Race Alerts settings with a switch and preview button for each message" width="820"></p>

## Traffic

<p align="center">
  <img src="images/traffic.png" alt="Traffic listing faster cars close behind with their gaps" width="260">
</p>

The cars of faster classes close behind you, one box each, closest first. A box shows the car's number and driver in its class colour and its gap, such as **1.4 s**. Under it a bar fills and turns from green to red as the car closes in; within 1.5 s the box pulses while closing. Traffic is off by default; switch it on under **Overlays**.

| Setting | Choices |
| --- | --- |
| Background and frame | Off (default): transparent, only the boxes over the game. On: a panel like the other overlays |
| Cars | 1 (default), 2 or 3 boxes, the closest ones |
| Gap behind | Show cars within 1, 2, 3 (default) or 5 seconds behind you |
| Faster classes only | On (default): only classes whose estimated lap (`CarClassEstLapTime`) is at least 2 % quicker than yours. Off: every car behind you |

Under **Traffic filters**, choose **Gap behind** and **Faster classes only**. A car counts as behind by its position on track. Traffic uses the [Relative gap calculation](#relative), including the same fallback when a clean lap is unavailable. The gap is the time the trailing car needs to reach your current position. Traffic takes no car length off. Cars in the pits are left out, and nothing shows while you are in them.

It shows while you drive your own car and a car is within the gap, and half a second after, so it doesn't flicker at the edge. While overlays are moved or previewed it always shows. Like Side by Side and the Radar, Traffic has no header or footer.

## Driving Indicators

<p align="center">
  <img src="images/driving-indicators.png" alt="ABS active and SLIP dimmed to 15% over a checkerboard that represents the game" width="167">
</p>

Enable **Driving Indicators** under **Overlays**. It starts off in each layout. Each lamp has a fixed position, so you can tell which one lit up at a glance. To place them separately, add a second instance and enable one lamp in each.

- **ABS** lights up in amber when iRacing reports `BrakeABSactive`. Changing the ABS setting does not trigger it.
- **SLIP** lights up in cyan for estimated loss of grip under power. RaceMate checks sideways motion relative to forward speed and yaw rate. It also learns the normal relationship between engine RPM and ground speed in each gear to detect wheelspin on straights. This estimate cannot confirm a traction control intervention.

**Only when active** hides the lamps between events. **Always visible** keeps them dim while you drive. **Inactive opacity** sets their brightness relative to the active lamp, initially 15%. A lamp stays hidden if its telemetry is unavailable. **Hold time** keeps a pulse visible for another 150 ms by default, adjustable from 0 to 500 ms. You can change each colour, stack the lamps vertically and add a dark background. Preview and Move show sample lamps for positioning.

With **SLIP** enabled, check **Learned gears** on the Driving Indicators settings page to see which gears have a reference for slip detection. **Waiting for steady driving** means RaceMate still needs a stable sample.

### Wheelspin sensitivity

Open **Overlays → Driving Indicators**, enable **SLIP** and start with **Normal 6%**. If the lamp comes on too often, choose **Low 10%**. For an earlier warning, try **High 3%**. Each instance has its own setting.

<p align="center">
  <img src="images/wheelspin-settings.png" alt="Driving Indicators settings with SLIP enabled and the custom wheelspin threshold set to 8%" width="820">
</p>

RaceMate learns the usual engine RPM for your speed in each gear. The percentage is how far the engine can rev above that value before SLIP lights up on a straight. **A smaller percentage gives an earlier warning.** The percentage describes excess RPM. It does not measure tyre slip or the strength of a traction control intervention.

| Wheelspin sensitivity | RPM above the learned value | When to use it |
| --- | --- | --- |
| Low | 10% | Show more pronounced wheelspin. This matches the previous fixed threshold. |
| Normal | 6% | Start here. This is also the default for layouts without a saved sensitivity. |
| High | 3% | Pick up smaller changes. Kerbs and drivetrain movement may trigger extra flashes. |
| Custom | 2–15% | Adjust **Wheelspin threshold** in steps of one percentage point. Switching to a preset keeps your custom value. |

For example, at a speed where RaceMate expects 4,000 RPM in third gear, 4,280 RPM is 7% higher. If that difference lasts at least 30 ms, **Normal** and **High** light up. **Low** stays dark. Traction control can cut power before the engine reaches the threshold, so a TC intervention may produce no flash.

SLIP needs at least 25% throttle and about 25 km/h. Braking, ABS activity, a disengaged clutch and pit lane suppress the estimate. The RPM check pauses for 200 ms after a shift and needs about 150 ms of steady running to learn a new gear. Very brief events and wheelspin before that gear has been learned can go undetected.

The sensitivity affects only the RPM check. **Sideways slides** can still light SLIP at any setting, and **ABS** works independently. To make a short flash easier to see, increase **Hold time**. See [SLIP troubleshooting](troubleshooting.md#slip-stays-dark-or-flashes-too-often).

## Adjustments

<p align="center">
  <img src="images/adjustments.png" alt="Adjustments showing an ABS change large for a moment" width="280">
</p>

When you change an in-car adjustment while you drive, such as ABS, traction control, brake bias or an anti-roll bar, Adjustments shows it big for a moment: the dial's name in its group's color and its new value in the middle. Under the value, the dial's steps light up to where it now stands, such as 4 of 12. Another change starts the time again; a change to another dial takes its place. Adjustments is off by default; switch it on under **Overlays**.

| Setting | Choices |
| --- | --- |
| Placement and duration | Its own window (default), placed and sized like the other overlays and hidden until you change a dial. Or in your **Relative** driver cell if visible, or in place of the **Standings**, **Fuel Calculator** or **Weather**: every one of them that is shown shows it instead for that moment, at its own size, on the dial's color |
| Display duration | 1, 2, 3 (default), 4 or 5 s after your last change |
| Preview | **Show** displays ABS 4 for that long, as a change would |
| Previous value | Off (default). On: **was 3** under the value. It is the value before your first change, so two steps from 3 down to 1 read **1**, **was 3** |
| Countdown bar | Off (default). On: a bar along the bottom shrinks until the overlay hides |
| Brakes, Traction, Chassis, Engine, Hybrid | Which dials it shows, all by default |

| Group | Color | Dials (iRacing's `dc` variables; each car has only some) |
| --- | --- | --- |
| Brakes | Red | Brake bias, ABS, peak brake bias |
| Traction | Yellow | TC, TC 2 to TC 4 |
| Chassis | Violet | ARB front and rear, weight jackers, differential entry, middle and exit |
| Engine | Teal | Throttle map, fuel mixture, engine braking, engine power, boost |
| Hybrid | Blue | MGU-K deploy mode and fixed deploy, regen gain |

iRacing reports a dial's value but not its lowest and highest step. RaceMate learns them per car as you drive and keeps them for its next session. The steps appear once three or more of them have been seen, so the first sessions in a new car may show the value without them. Brake bias shows no steps.

For the first 2 s after you get in, the dials settle to the setup and nothing shows. Nothing shows in replays or while you watch another car. Like Traffic, Adjustments has no header or footer.

## Lap Times

<p align="center">
  <img src="images/lap-times.png" alt="Lap Times with ten laps, a caution lap, the best lap in purple and the stint average" width="250">
</p>

Lap Times lists your most recent laps first. A green gap means you were faster than the selected reference, red means slower, and purple marks your best time. With **Sectors** enabled, each sector has a column for its time, gap or both.

Only whole laps at racing speed contribute to **BEST** and **STINT AVG**. BEST is your fastest counted lap of the session. STINT AVG shows the average and number of counted laps since leaving the pits. Grey rows stay visible with a reason, even when **Gap** is off.

| Mark | Why the lap was excluded |
| --- | --- |
| INVALID | An off-track or an increase in reported incident points. This lap stays in the history and cannot set a best time or enter the stint average. |
| PIT | Pit lane, including the in-lap and out-lap |
| CAUTION | Full-course caution |
| RESET | Active reset, tow or replay interruption |

An interrupted lap without a reported time shows a dash. Rewinding with an active reset removes later laps from the list until you drive them again.

| Setting | Effect |
| --- | --- |
| Laps shown | 3 to 10 |
| Gap | Show the difference beside each lap. Switching it off makes the overlay narrower and keeps **INVALID**, **PIT**, **CAUTION** and **RESET** beside the lap number. |
| Show reference in header | Show the reference for lap or sector gaps on the right of the header when space allows. On by default. |
| Column headings | Label the lap, time, gap and visible sectors. Off by default. |
| Sectors | **Off**, **Times**, **Gaps** or **Both**; a column per iRacing sector |
| Lap reference | What the gaps of laps and sectors are against: **Your best lap** or the **Class best** of this session as they stood before the lap, or one of iRacing's delta bar references: **best lap** and **optimal lap** from any session, **session best**, **session optimal** and **last lap** |
| Stint average, Best lap | The two values under the laps |

<details>
<summary><b>Where the times and gaps come from</b></summary>

Times are iRacing's own lap times; until iRacing reports one, about a second after the line, the time RaceMate measured from line to line, which also stays when iRacing reports none. Gaps against an iRacing reference come from iRacing's delta: a sector's gap is how much the delta changed over it, the lap's the delta at the line; without a valid reference, as before your first lap on a car and track, they stay empty. Sector times are measured between the frames around each split.

</details>

A new session, driver or event starts the list again. Lap Times is off in a new layout: add it with **Add overlay**, or switch it on in the list.

## Stream Cover

Stream Cover hides your setup from viewers while iRacing's garage screen is open. It also appears in Move and Preview for positioning. A new Stream Cover defaults to **OBS** so you can still see the setup. Choose **Both** under **Output** to cover your screen as well. **Screen** alone stops sending the cover to OBS.

| Setting | Effect |
| --- | --- |
| Picture | **Choose...** a PNG, JPG, BMP or GIF; the cover then takes its proportions at its width. The cross removes it. Without a picture the cover shows the Switch-It Racing lettering on a dark panel. If the file is moved or deleted, the lettering takes its place. |
| Image fit | **Fill** covers the whole area and cuts the picture at the edges where the shapes differ; **Whole** shows all of it on the dark panel. |
| Width, Height | Set the size in pixels, 160 to 3840 by 90 to 2160. It starts at 1220 by 630 in the middle of your main monitor. **Size** under Window scales it further. |
| Aspect ratio | With a picture selected, choose **Match** to restore its aspect ratio at the current width. |

In OBS, add its Spout2 source (see [OBS output](#obs-output-spout2)) above your game capture, then move and size it there over whatever the setup shows. While the garage screen is closed the source sends nothing, so the game shows through.

Under **Status**, **Cover source** tells you whether your picture loaded, and **Spout output** shows the sender. Check the active scene in OBS separately.

## Weather

<p align="center">
  <img src="images/weather.png" alt="Weather panel with track condition, rain, temperatures, wind and history" width="360">
</p>

Weather shows current observations and locally collected history. Each module can be switched and reordered.

| Module | Details |
| --- | --- |
| Track condition | Dry, Mostly Dry, Very Lightly Wet, Lightly Wet, Moderately Wet, Very Wet, Extremely Wet |
| Precipitation | Current reported rain at start/finish |
| Temperatures | Track and air temperature; expand to add humidity as a third value |
| Temperature history | Track temperature over up to the last 20 minutes, with air temperature as a second line; expand to switch the air line and add humidity as a dashed line. The panel reports how much history is available |
| Wind | Speed, compass direction, a wind rose and relative direction when heading is available |
| Details | Humidity, sky and fog |
| Track usage | Track rubber/usage information |

**RAIN AT LINE** reports precipitation at start/finish. **TRACK · DECLARED WET** indicates iRacing’s official wet declaration. Track wetness can still change after the rain stops.

RaceMate samples weather every 30 seconds. Trend arrows compare with ten minutes earlier once at least five minutes of history are available. Historical replay does not advance the live weather history. Precipitation is an observation; iRacing does not provide a weather forecast for RaceMate to show.

**Wind** can be relative to your car, or the car you watch live or in replay. iRacing reports the heading of the car you drive, and of the replayed car while it moves; for a car you watch live it reports none, so RaceMate takes its direction of travel from the official track map at its lap position, turned to north as described under [Track Map](track-map.md#north). Text such as **Crosswind from the left** describes the source relative to that heading. Without a heading, car-relative information is unavailable.

**Temperature history.** With a single line, the history shows its highest and lowest value on the right. With several lines, each line has its own scale, so track, air and humidity each show their own trend even though they lie far apart; the right side then shows each line's current value in its color. The legend in the title names the lines in the same colors.

Expand **Wind** to choose the wind rose, wind text or both. With only the wind rose enabled, the overlay shrinks to the ring; a second Weather instance is useful for this arrangement.

<p align="center">
  <img src="images/wind-rose.png" alt="Standalone wind rose" width="124">
</p>

**Panel** stacks the modules. **Strip** puts track condition, rain, temperatures (with humidity, when chosen) and wind in one line; other modules remain labeled **Panel only**. The header can show **DECLARED WET** when rain tires are allowed.

## Header and footer metrics

Every header and footer offers the same values, for its left and its right side. [Headers and footers](layouts-and-settings.md#headers-and-footers) explains how to add and arrange them. These are the available metrics grouped by purpose:

| Purpose | Choices |
| --- | --- |
| Identity | Overlay Name, Track, Track and layout, Session Type |
| Conditions | Track Temperature, Air Temperature, Temperatures, Humidity, Track Wetness, Wind, Declared Wet |
| Clocks | Session Time Remaining, Session Time Elapsed, Local Time, Sim Time |
| Car/session context | Incidents, Class SOF, Position in Class, Current Lap |
| Reference-car forecasts | Current / Expected Final Lap, Estimated Laps Remaining |
| Reference-car timing | Last sector vs class best |
| Overall-leader forecasts | Leader projected race distance, Time left at leader's final lap |
| Combined lap context | Leader lap / Leader projected distance |
| Your-car values | Brake Bias (your car), Stops Needed (your car), Pit exit (your car), Fuel at finish (your car), Extra litres during tire service |

Incidents include the race warning/disqualification limits when provided. The leader forecasts always describe the **overall leader**, even when you are watching another class. Fuel and pit metrics explicitly labeled **your car** continue to use player data.

For example, `Leader lap 8 / 19.32` combines the overall leader's current lap with its fractional projection. For your own laps choose **Current / Expected Final Lap**, for example `Lap 68 / 85`. **Mark estimates on all overlays** optionally adds `≈` to forecasts and approximate values. It starts off. Unavailable values show `—`.

**Last sector vs class best** compares the latest completed sector with the class record. It shows a dash if that sector was excluded, the comparison is unavailable or you are watching a replay. **Extra litres during tire service** shows the additional whole litres that fit during the current tire service.

## OBS output (Spout2)

RaceMate can send every overlay to OBS as its own transparent source, on the same Windows PC.

1. Install the [OBS Spout2 plugin](https://github.com/Off-World-Live/obs-spout2-plugin) that matches your OBS version and restart OBS.
2. In RaceMate, click an overlay in the list and set **Output** to **OBS** or **Both**. The sender name appears below it.
3. In OBS, add a **Spout2 Capture** source and select that name, for example **RaceMate - Default - Relative**. Set the source to the **premultiplied** composite mode.
4. Position and scale the source in OBS as you like.

> [!NOTE]
> OBS receives live data only. A layout preview stays on your screen.

| I want to… | How |
| --- | --- |
| Show an overlay only on stream | Set **Output** to **OBS** |
| Show different content on stream | Add a second instance, configure it and set its **Output** to **OBS** |
| Clear only my screen | **Hide** in the status bar |
| Stop every OBS source | **Pause OBS** in the status bar or tray menu, or <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>O</kbd> |
| Fix dark edges or wrong opacity | Match **Window → OBS alpha** to OBS: **Premultiplied**, or **Straight** for OBS's **Default** mode. **Opaque** in OBS ignores transparency |

Each source shares size, opacity, refresh rate and visibility conditions with its overlay, so conditional overlays disappear on stream too. All matching layouts send their sources, whichever layout you are editing. Renaming a layout or overlay changes the sender name; select the new one in OBS afterwards.

**Side by Side** exports both bars next to each other. Duplicate the source in OBS and crop each copy to place the bars separately. Existing OBS sources can keep the earlier **Side Warning** name so saved scenes continue to work. New sources use **Side by Side**. Check **Output** for the exact sender name.

**RaceMate and OBS must use the same GPU.** With two GPUs, RaceMate picks the fastest one, where OBS normally runs. If OBS lists the source but shows nothing, see [troubleshooting](troubleshooting.md#obs-lists-the-source-but-shows-nothing). A second streaming PC is not supported.

---

← [Getting started](getting-started.md) · [All guides](README.md) · [Layouts and settings](layouts-and-settings.md) →
