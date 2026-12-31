# Track Map

[Documentation](README.md) · [Overlay reference](overlays.md) · [Simulator validation](track-map-validation.md)

> [!NOTE]
> The official map is experimental. Markers can drift in some corners because the drawing is schematic; see [the limits](#projection-and-experimental-limits).

Track Map starts disabled. Enable it under **Overlays**, then click **Track Map** in the list. Under **Display → Map type**, choose the official track shape or a schematic layout based on lap position.

## Choose a layout

| Layout | Display | Download required? |
| --- | --- | --- |
| Map | Official iRacing drawing for the exact track layout | Yes, on first use unless cached |
| Circle | Lap progress clockwise around a ring, with 0% at the top | No |
| Line | Lap progress from left to right on a bar | No |

Circle and Line work on every track without preparing SVG geometry. The Line layout suits wide 21:9 and 32:9 monitor arrangements. These are alternative displays, not fallback geometry substituted for an unsupported official Map.

<p align="center">
  <img src="images/track-map.png" alt="Official Lime Rock Grand Prix map with corner labels and sample cars" width="440"><br>
  <sub>Map layout with optional official corner names and numbers enabled. Sample car positions are rendered by RaceMate.</sub>
</p>

<p align="center">
  <img src="images/track-map-circle.png" alt="Circle layout with cars distributed by lap position" width="280">
</p>

<p align="center">
  <img src="images/track-map-line.png" alt="Wide Line layout with lap-position markers" width="820">
</p>

### Colour the track by sector

Optional [sectors and mini-sectors](sector-timing.md) colour the full track width by the latest completed splits of your car (or the car watched live): green personal best, purple best observed in the car's class this session, yellow slower. Enable **Show sectors** to reveal its options.

## Identity and downloads

**Track detection** builds the official iRacing map path from the session's **TrackID** and internal **TrackName**. New layouts following iRacing's naming conventions work without updating RaceMate. For example, ID `596` and `roadamerica 2026 full` give `tracks_roadamerica/596-roadamerica-2026-full`.

RaceMate checks the matching cache first. Some tracks have a year in the parent folder, such as `tracks_limerock_2019`. Older Daytona layouts (26–29) use `tracks_daytona_2011`. Nürburgring layouts use separate GP, Nordschleife and Combined folders. The ID and layout stay the same for every lookup.

If the session has no valid ID or name, RaceMate waits for them. If iRacing has no usable map at either path, try **Retry** or choose **Overlays → Track Map → Map type → Circle** or **Line**. Both work without an SVG.

RaceMate downloads assets directly from iRacing's public asset server on a worker thread. A login is not required. The important layers are:

| Asset | Purpose |
| --- | --- |
| `active.svg` | Active circuit shape and position-path preparation |
| `start-finish.svg` | Start/finish position and driving direction |
| `pitroad.svg` | Optional pit lane drawing |
| `turns.svg` | Optional official corner labels, requested when labels are enabled |

Additional surroundings/configuration layers support **Surroundings** and **All configurations**. Assets are stored per layout:

```text
%LOCALAPPDATA%\RaceMate\trackmaps\v1\<TrackID>
```

After a successful download, valid cached assets can be used offline. RaceMate measures [north](#north), [lap start and driving direction](#startfinish) from your car. The drawing itself comes from iRacing. Preview uses **Lime Rock Park Grand Prix** with sample cars when the geometry is available.

Use **Map cache → Open folder** to inspect the cache. **Retry loading this map → Retry** retries a failed load and missing labels immediately; it can reuse valid cached geometry.

## Cars and markers

| Marker | Meaning |
| --- | --- |
| Yellow with a white ring | The reference car you drive or watch |
| Class-colored marker | Another car |
| Hollow marker | Car in the pits |
| Blue PIT ring | Your predicted pit exit position, if available and enabled |

Under **Marker labels**, choose **Number**, **Class** or **Overall** to show car numbers, class positions or overall positions. Turn off the labels for smaller dots where numbers overlap. **My class only** uses the reference car's class. **Cars in the pits** controls whether pit markers appear.

With **Pit lane** enabled, pit markers sit on the drawn pit lane beside their lap position; otherwise they sit on the circuit. This is an approximate placement, not a measured position along the physical pit lane.

With numbers enabled, **Reduce overlapping labels** starts on. Crowded markers shrink to dots. The class rivals one position ahead and behind are drawn above the other cars. Switch it off for numbered markers drawn from the back of the race to the front. The focused car is drawn last. Invalid positions, spectators and the pace car are omitted.

The PIT ring uses the [pit exit model](fuel-and-pit-strategy.md#pit-exit-estimate) for **your car**, even if the map follows another reference car.

## Appearance and layers

| Setting | Effect |
| --- | --- |
| White track | White track with black edging; off uses gray |
| Background and frame | Panel, captions, frame, header and footer; off leaves only map content with transparency |
| Pit lane | Toggles the official pit-road drawing independently of pit-car visibility |
| Background | Adds iRacing's drawing around the circuit; Map layout only |
| All configurations | Adds other layouts in gray and expands the view to fit; Map layout only |
| North up | Turns the map so north points up; iRacing turns some drawings to fit the screen. North comes from iRacing's TrackNorthOffset and is checked by your car in the pit box the first time on a track (see below); Map layout only |
| Start/finish marking | A checkered bar across the road where the lap starts (0 %, the start of S1), drawn by RaceMate rather than the SVG stripe, which can lie outside the map's tight bounds and be cut off. Position calculations keep using the official stripe. |
| Direction arrow | Off by default. An arrow in the driving direction beside the track just past the line, at the first spot clear of the road, the pit lane and the map's edge. |
| Map info line | Adds track ID, cache source, update rate and the projection notice below the map |

**Surroundings** and **Background and frame** are different controls: one is an official drawing layer, the other the overlay panel itself. Surroundings and other configurations are off by default. The panel, pit-lane drawing and start/finish marking default to on.

<p align="center">
  <img src="images/track-map-transparent.png" alt="Track map rendered without its panel over a checkerboard transparency preview" width="440"><br>
  <sub>The checkerboard is a diagnostic backdrop that makes transparency visible. It is not drawn over the simulator.</sub>
</p>

Turning **Background and frame** off hides captions, the frame, header/footer and projection details while preserving their choices for the framed mode. The independent layer controls do not alter the prepared position path.

## North

Turn on **North up** to point the map north. RaceMate takes the direction from iRacing and checks it once per track while your car stands in its pit box. **Map data › North** shows the source; **Measure again** repeats the check.

<details>
<summary><b>How RaceMate finds north</b></summary>

iRacing draws some maps turned to fit the screen. **North up** turns them back, and the wind arrow uses the same north while you watch another car live, where iRacing reports no heading. North comes from the session info: iRacing's `TrackNorthOffset` plus three quarter turns, which fits most tracks to within a degree.

Where it does not (Lime Rock is a quarter turn off), your car settles it: when it sits in its pit stall, it stands along the pit lane, so its compass heading (`YawNorth`) against the drawn pit lane beside the stall gives the map's turn exactly, also for pit boxes behind a bend. Without a pit drawing, the track beside the stall is used. A result more than 2° from the session info replaces it. It is stored per track, for all its layouts, in `measured.ini` in the map cache, and nothing is measured on that track again. (Earlier versions kept it in `north.ini`; its entries move over once.) **Map data › North** shows where the current north comes from; **Measure again** forgets it, and the next time in the pit box measures anew.

</details>

## Start/finish

Some drawings place the start line somewhere other than iRacing does. RaceMate measures the real lap start and driving direction once per layout, within about one lap. **Map data › Start/finish** shows the result; **Measure again** repeats it.

<details>
<summary><b>How RaceMate finds the lap start</b></summary>

Some drawings place the start line where iRacing does not start the lap. On COTA it lies about 5 % of a lap before iRacing's line, so every car appeared that far ahead. Where iRacing starts the lap is therefore measured once per layout: while you drive on track, RaceMate collects your car's compass heading (`YawNorth`) in 500 parts of the lap and finds the shift at which the drawing's direction of travel, turned by one common angle, lines up with it. North does not need to be known for this.

The same lap checks the driving direction taken from the arrow in `start-finish.svg`. If the drawing fits your car's headings clearly better the other way around, or the SVG has no readable arrow, the measured direction replaces it, and car markers and the direction arrow follow it. It is stored per layout in the `[Direction]` section of `measured.ini`; **Measure again** forgets it together with the start. A lap start that was measured with the old direction is discarded and measured again.

The result is used only when nearly the whole lap is covered, the headings agree with the drawing and no other shift fits nearly as well. A track that looks alike half a lap on, such as an oval, therefore keeps the drawn line. Until it is settled, which takes about one lap, the drawn line counts. It is stored per layout in `measured.ini` in the map cache, and nothing more is measured on that layout. **Map data › Start/finish** shows the shift; **Measure again** forgets it and measures on the next lap. The drawn start/finish marking stays where iRacing drew it.

</details>

## Corner labels

**Corner numbers** and **Corner names** are independent and disabled by default. **Label size** is a slider from 75% to 200% of the official text size, in steps of 25%, then follows overlay scaling. **Outline around labels** adds a dark outline.

Labels use official SVG positions and remain available in transparent mode. Missing names are not invented: some circuits provide only numbers. Label download failures do not disable the map. Failed label requests are cached for six hours; **Retry** bypasses that wait.

## Projection and experimental limits

Start/finish and driving direction are extracted from the official SVG, with the lap start measured as described under [Start/finish](#startfinish). `CarIdxLapDistPct` is placed along a prepared path between track boundaries. The schematic drawing's arc length can differ from the simulator's distance around the lap, so a marker may align at start/finish and drift in particular corners.

Bridge layouts such as Suzuka receive a prepared centerline. A small gap with consistent endpoint directions can be closed for the position path while the original bridge gap remains in the drawing. Ambiguous branches and incompatible open paths are rejected.

If start/finish cannot be resolved, RaceMate reports an error. If direction cannot be resolved from the SVG, it displays the map without car markers until your car has driven about one lap and the direction is measured (see [Start/finish](#startfinish)). It does not guess a direction or silently replace the layout.

RaceMate caches the static map for each overlay and size, then blends markers into a copy at each refresh. Lowering the default **20 Hz** refresh rate reduces map drawing work. Telemetry and sector timing continue independently.

Use the [validation checklist](track-map-validation.md) to report alignment problems, and consult [third-party notices](third-party.md) for asset provenance.

---

← [Fuel and pit strategy](fuel-and-pit-strategy.md) · [All guides](README.md) · [Sector timing](sector-timing.md) →
