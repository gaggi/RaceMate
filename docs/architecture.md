# Architecture

[Documentation](README.md) · [Development](development.md)

RaceMate is a native Windows application. The production program combines a telemetry-independent analysis library with a Win32 UI, overlay renderer, shared-memory reader and small HTTPS workers. It uses C++20 and statically links the MSVC runtime.

## Data flow

```mermaid
flowchart TD
    IR[iRacing shared memory] --> T[Telemetry reader]
    T --> S[Session metadata and frame]
    T --> I[ABS and SLIP pulse tracking]
    I --> S
    S --> C[Core tables and histories]
    S --> P[Race and fuel prediction]
    S --> H[Pit loss and service model]
    S --> E[Event recorder]
    C --> M[Shared cached display results]
    P --> M
    H --> M
    E --> RC[Race Control window]
    M --> RC
    M --> O[Per-overlay draw commands]
    O --> G[Native GDI rendering]
    G --> OBS[Optional Spout2 output]
    CDN[Official iRacing SVG assets] --> W[Background map loader]
    W --> CACHE[Local asset cache and prepared geometry]
    CACHE --> O
```

RaceMate opens shared memory for reading. Race Control uses iRacing's Windows broadcast messages for requested camera and replay actions. The [refuel shortcut](fuel-and-pit-strategy.md#refuel-shortcut) uses a pit command to set the requested fuel quantity.

## Source map

| File or directory | Responsibility |
| --- | --- |
| [`src/Core.h`](../src/Core.h), [`src/Core.cpp`](../src/Core.cpp) | Session/frame types, metadata parsing, table selection, histories, fuel model and shared helpers |
| [`src/SectorTiming.cpp`](../src/SectorTiming.cpp), [`src/SectorUi.inc`](../src/SectorUi.inc), [`src/TrackMapSectors.inc`](../src/TrackMapSectors.inc) | Observed splits, sector comparisons and map colouring |
| [`src/OverlayFonts.inc`](../src/OverlayFonts.inc), [`src/FontPicker.inc`](../src/FontPicker.inc) | Bundled font loading, installed families, width measurements, previews and fallback |
| [`src/SpoutOutput.cpp`](../src/SpoutOutput.cpp), [`src/SpoutPixels.cpp`](../src/SpoutPixels.cpp) | Per-overlay Spout2 senders and pixel conversion for OBS |
| [`src/Telemetry.h`](../src/Telemetry.h), [`src/Telemetry.cpp`](../src/Telemetry.cpp) | Shared-memory protocol, connection, variable lookup, stable frame copy and session parsing |
| [`src/Prediction.cpp`](../src/Prediction.cpp) | Race finish projection and opponent fuel status |
| [`src/PassingTimes.cpp`](../src/PassingTimes.cpp), [`src/PaceProfiles.inc`](../src/PaceProfiles.inc) | Passage times, current pace and stored class references by track layout and wetness |
| [`src/TrafficWatch.cpp`](../src/TrafficWatch.cpp) | Faster-class groups, measured rival intervals and local slow-car detection shared by Relative instances |
| [`src/GapTrace.inc`](../src/GapTrace.inc) | Optional in-memory history and CSV export for sudden changes and bookmarks |
| [`src/PitStop.cpp`](../src/PitStop.cpp) | Learned pit loss, refuel rate, planned service and rejoin predictions |
| [`src/RaceControl.h`](../src/RaceControl.h), [`src/RaceControl.cpp`](../src/RaceControl.cpp) | Event recording and camera/replay message construction |
| [`src/main.cpp`](../src/main.cpp) | Application state, overlay settings, model caches, rendering, telemetry tick and process/window lifecycle |
| [`src/MainWindow.inc`](../src/MainWindow.inc), [`src/OverlaysPage.inc`](../src/OverlaysPage.inc) | Main shell, navigation, layout/instance and placement controls |
| [`src/TablePage.inc`](../src/TablePage.inc), [`src/ElementsPage.inc`](../src/ElementsPage.inc), [`src/Bands.inc`](../src/Bands.inc), [`src/Footer.inc`](../src/Footer.inc) | Overlay content pages and shared header/footer rendering |
| [`src/RaceControl.inc`](../src/RaceControl.inc), [`src/RaceControlFields.inc`](../src/RaceControlFields.inc), [`src/RaceControlPage.inc`](../src/RaceControlPage.inc) | Race Control window, fields, sorting, filters and replay interaction |
| [`src/GeneralPage.inc`](../src/GeneralPage.inc), [`src/Settings.inc`](../src/Settings.inc) | Global settings, shortcut editing and Windows startup registration |
| [`src/TrackMap.cpp`](../src/TrackMap.cpp), [`src/TrackMap.h`](../src/TrackMap.h) | SVG interpretation and geometric projection |
| [`src/TrackMapLoader.cpp`](../src/TrackMapLoader.cpp) | Official asset retrieval, alternate year folders and per-layout cache handling |
| [`src/TrackMap.inc`](../src/TrackMap.inc), [`src/TrackMapScene.inc`](../src/TrackMapScene.inc), [`src/TrackMapLabels.inc`](../src/TrackMapLabels.inc), [`src/TrackMapPage.inc`](../src/TrackMapPage.inc) | Map runtime, scenes, labels and user controls |
| [`src/update`](../src/update), [`src/Updates.inc`](../src/Updates.inc) | GitHub release parsing, downloads, executable replacement and update UI |
| [`src/ui`](../src/ui) | Native reusable list, page, navigation, editor and background-task components |
| [`src/Diagnostics.inc`](../src/Diagnostics.inc) | Native render captures and GUI regression checks, compiled only for diagnostics |
| [`tests`](../tests) | Core, telemetry, prediction, event, service, update and map regression tests |
| [`resources`](../resources) | Windows resources, icons, logo sources and packed atlas |

The `.inc` files are included into the application translation unit, often within its private namespace. They are organized source fragments, not independent libraries or separate CMake targets. Consult the include order in `main.cpp` when changing shared UI helpers.

## Telemetry lifecycle

`Telemetry` reads `Local\IRSDKMemMapFileName`. It resolves needed variables once per connection instead of looking up names every frame, validates buffer ranges and copies a frame before interpreting it. The wire structures have explicit size checks. Missing variables use model fallbacks or unknown values.

Session YAML is parsed only when its update marker or relevant session identity changes. Live telemetry and session results are combined for lap data, which lets standings display known laps from before RaceMate joined.

`IndicatorTracker` processes the player's ABS signal, motion and RPM before the UI receives a frame. It learns one RPM-to-speed ratio per gear. The 14 whole-percent thresholds from 2% to 15% have independent timers, so two overlays can use different sensitivities without duplicating the gear model. A rise must persist for 30 ms. Once active, the RPM signal clears at 60% of the trigger threshold to reduce flicker. Lateral slide detection is shared. Each overlay applies its own hold time to the last active timestamp.

The application tick updates shared histories and invalidates/caches derived results. Optional calculations, such as opponent fuel and rating changes, are requested when a displayed field needs them. This avoids recomputing the same field model for multiple overlays and Race Control.

Model histories distinguish driving, live spectating and historical replay. Fuel consumption and opponent stint evidence do not learn from replay movement. Weather collection pauses for historical footage. Incident points arriving through live session info remain associated with live session time.

### Timing and traffic

Relative orders cars and evaluates driving times using current positions. The passage history filters small backward movements separately. Its generation changes when timing resets, so matching stored references load again after a session change, reconnect or rewind. A change across the **Very Lightly Wet** threshold also resets the history. Replay laps cannot update the stored files.

TrafficWatch samples at about 5 Hz. For a slow car it checks multiple positions on the racing surface and compares speed with 38% of the reference speed over a local 30 m section. Without a usable profile the threshold is 3 m/s. Group tracking uses the full set of approaching cars before display limits.

Traffic delta tracks each traffic car separately against the direct class neighbour ahead and behind. Each pair starts with a measured passage gap on approach. The traffic car must clear both cars by over five metres in the corresponding order. The front delta is the increase in the gap to the leader of the pair. The rear delta reverses the sign so a shrinking lead is a loss. Both measurements use the same rival. Comparisons expire after 45 seconds or on a break in continuity. The display retains the most recent qualifying change on each side for four seconds.

Race Alerts and Relative consume the same watch. Relative stores three switches. Race Alerts stores only `TrafficDelta` and `SlowWarning` and ignores legacy `GroupInfo` values. `RaceNotice` selects the highest-priority enabled message for each window. Editor samples do not write to the watch.

## Rendering and scheduling

`TelemetryPump` reads iRacing on a thread of its own. It waits for iRacing's data-valid event (`Local\IRSDKDataValidEvent`), so it reads each of iRacing's 60 frames a second as it appears, copies it and posts a message to the main window; the main thread takes the newest frame, never a queue, and runs the analyses on it. Session YAML is parsed on that thread too. A window timer would only fire in steps of about 15.6 ms: a 50 ms timer gave 16 ticks a second, not 20.

Rate-limited overlays target a refresh every `60 / rate` telemetry frames. At 15 Hz that is normally every fourth frame. Driving Indicators redraws when a lamp changes state or a pulse expires. Preview uses a window timer. Without iRacing, the thread looks for it about once a second. When frames pause, a 250 ms timer keeps the window current.

Overlay content becomes a list of draw commands. RaceMate compares scenes, retains buffers and repaints changed areas. Windows handles normal click-through overlay windows without activation; Move mode changes hit testing so the user can drag them. Separate borders identify content selection and movement.

Maps additionally cache static map bitmaps by overlay/size/style, prepared geometry, marker graphics and label text. Moving cars are blended into a copy of the map area. Transparent-map mode uses per-pixel alpha, while the framed panel uses normal overlay opacity.

Normal startup requests idle process priority and execution-speed power throttling (EcoQoS). This is a scheduling preference, not a fixed CPU or latency guarantee. Use the profiler and benchmarks to measure a specific workload.

### OBS output

OBS output reuses the image drawn for the screen. Only changed images are submitted, at the overlay's configured update rate. The UI copies changed source spans into a reusable pending canvas. A worker converts those spans into a persistent export buffer, updates its persistent Direct3D texture, and sends it through Spout. Pending updates retain all dirty regions even when several frames are merged. Uploads use the bounding rectangle of those regions; the rectangle can include unchanged pixels between them.

Premultiplied background-only output at full export opacity requires no alpha conversion. Other modes use opacity and reciprocal lookup tables. Rounded-corner masks are cached until geometry changes. Export preparation still has a CPU cost; it is not a zero-copy path. With no OBS output enabled at startup, no worker or DirectX device is created. Closing all sources releases their GPU resources. The selected alpha mode is saved as `SpoutAlphaMode` in the overlay's INI section; the diagnostic environment variable `RACEMATE_SPOUT_ALPHA` accepts `premultiplied` or `straight` and overrides it.

## Persistence and layout selection

The normal configuration is `%LOCALAPPDATA%\RaceMate\settings.ini`. Saving updates changed keys and persists placement, layout order, content choices, global preferences and learned/manual pit timing data.

`DefaultOverlayFont` in `General` stores a family name. Each instance's `Font` stores a family or `Default` to inherit it. Driving Indicators saves `WheelspinSensitivity` (Low, Normal, High or Custom as 0–3) separately from `CustomWheelspinPct`. A missing or invalid mode selects Normal. The custom value is clamped to 2–15%.

The original layout uses the original plain section names. Additional layouts use prefixes such as `Layout 3:`, and extra instances use numbered names such as `Weather 2`. Keeping the original layout compatible allows earlier settings to migrate without a separate import wizard.

Side by Side keeps the `Side Warning` settings section in local and exported layouts. On first load, an unnamed instance with OBS enabled or remembered as an output keeps its previous sender name. The per-instance `LegacySpoutName` flag preserves that choice. Explicit overlay names always take precedence.

Every layout whose condition matches the current situation runs at the same time; there is no first-match priority. With none matching, no overlays show. Choosing a layout in the editor only selects what is edited and never overrides the conditions. GUI diagnostics and benchmarks redirect their configuration to `build/qa/settings.ini`.

## Local files and external access

| Location or integration | Used for |
| --- | --- |
| `%LOCALAPPDATA%\RaceMate\settings.ini` | User preferences, layouts, placements and pit timing values |
| `%LOCALAPPDATA%\RaceMate\pace\v1` | Stored clean lap profiles for Relative gap estimates |
| `%LOCALAPPDATA%\RaceMate\trackmaps\v1\<TrackID>` | Official downloaded map layers and cache metadata |
| `%LOCALAPPDATA%\RaceMate\gap-trace.csv` | Latest batch of [optional gap diagnostics](layouts-and-settings.md#gap-diagnostics) |
| `%LOCALAPPDATA%\RaceMate\profile.txt` | Latest profiling interval when `--profile` is enabled |
| Temporary `RaceMate-updates/<process-id>` directory | Downloaded update and helper files |
| Current-user Windows Run key | Optional launch at sign-in |
| GitHub API and release downloads | Optional version checks and explicitly initiated updates |
| `members-assets.iracing.com/public/track-maps/` | Official map layers for the Map layout |

Telemetry is processed locally; the implemented network paths retrieve releases and map assets. RaceMate does not require an application account or iRacing credentials for these downloads. Assets remain subject to their owners' terms; see [Third-party notices](third-party.md).

The updater downloads an architecture-specific Windows executable, checks its executable signature bytes and verifies the release asset SHA-256 digest **when metadata provides one**. A helper waits for the application to exit, replaces it and restarts it. Write-protected locations require manual replacement instead.

## Testing boundaries

Core tests can construct sessions and frames without running the simulator. GUI diagnostics exercise native rendering and persistence using sample data. Asset tests validate geometry from local SVG folders. Those checks cannot establish that every schematic marker matches the real simulator at every point; use [in-simulator map validation](track-map-validation.md) for that.

The future assumption model in [Leader-stop scenarios](leader-stop-scenarios.md) is a design proposal. The shipped predictor includes remaining loss for an active pit visit, but does not infer a competitor's future stop as a certain event.
