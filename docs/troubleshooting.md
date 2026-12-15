# Troubleshooting

[Documentation](README.md) · [Getting started](getting-started.md)

## Overlays are missing

1. Turn on **Preview**. If sample overlays appear, the application can render; check the simulator connection and the conditions below.
2. Make sure the overlay's switch is enabled in the **active layout**.
3. Check **Hide** in the status bar, including its global shortcut and tray-menu state. For missing OBS sources, check **Pause OBS** the same way.
4. Check the layout conditions. Every layout whose condition matches runs; if none matches the current situation, no overlays show. A running layout has a green **Active** badge. Add an **Always** layout for overlays that should always run. See [Matching layouts](layouts-and-settings.md#matching-layouts).
5. Run iRacing in **borderless windowed** mode.
6. Turn on **Move** in the status bar to find the frames. After a monitor change, use **Reset positions** on the layout's page.
7. Check the overlay's content choices. A Weather panel with all modules hidden has nothing to display; Pit Assist appears only under its driving/pit conditions.

After Preview is off, disconnected overlays hide automatically. A transparent Track Map intentionally hides its panel, header and footer.

## Side by Side, Radar or Traffic do not show

| Check | Why |
| --- | --- |
| The overlay's switch under **Overlays** | All three are off by default |
| You drive your own car | Not while spotting, in replays or in the garage; in the pits Traffic shows nothing and the Radar only cars in the pit lane |
| A car is near | Side by Side needs a spotter report. Radar needs a car within range unless **While you drive → Always** is selected. Traffic needs a car within **Gap behind**. |
| Traffic's **Faster classes only** | On by default: only classes at least 2 % quicker by iRacing's class lap estimate. In a one-class race nothing qualifies; switch it off to see every car behind |
| Preview or **Move** | All three show then, so you can see them and place them |

Radar lanes and Side by Side come from iRacing's spotter; without it (off the track, or just joined) lanes are guessed from overlapping cars. See [Overlays](overlays.md#radar).

## SLIP stays dark or flashes too often

- **No lamps at all.** Enable **Driving Indicators** and the individual lamps in the active layout. Use **Move** to check placement. **Always visible** with **Inactive opacity** above 0% shows a dim lamp while driving with the required data. Replay, the garage and towing suppress live indications.
- **No flash on a straight.** Drive steadily in the selected gear first. The estimate needs RPM, gear and ground speed. Test above 25 km/h with at least 25% throttle, clutch engaged and brakes released. TC may catch the slip before RPM rises enough. Try **High 3%** for smaller rises.
- **Too many flashes on kerbs.** Try **Low 10%** or raise the **Custom** threshold. Sideways motion can still trigger SLIP in corners. See [Wheelspin sensitivity](overlays.md#wheelspin-sensitivity).
- **A flash is too short to see.** Increase **Hold time**. This changes how long a pulse stays visible without changing its trigger.
- **Changing ABS or TC does nothing.** [Adjustments](overlays.md#adjustments) displays dial changes. The ABS lamp needs an active ABS signal from the car.

## An overlay uses an unexpected font

Check **Window → Font** on that instance. Choose **Default** to follow **Settings → Appearance → Default overlay font**. A saved font missing on this PC falls back to Segoe UI. Install the original family and restart RaceMate, or choose another under **More fonts…**. The picker filters out unsuitable families. Side by Side and Stream Cover have no font setting. See [Overlay fonts](layouts-and-settings.md#overlay-fonts).

## RaceMate is not connected

Start iRacing on the same machine and join a session. RaceMate reads the local shared-memory interface and retries a disconnected connection about once per second. There is no account or server configuration to enter.

Layout previews do not stop live telemetry. A yellow **Preview** badge identifies sample overlays; a green **Active** badge identifies a layout using live SIM data. If necessary, quit RaceMate via the tray menu and launch it again after entering the session.

Starting the executable twice normally brings the existing settings window forward; it does not create a second live instance.

## I cannot click or drag an overlay

Overlays are click-through outside Move mode. Enable it with the Overlays page, tray menu or Ctrl + Alt + Shift + E, drag the overlay, then finish Move mode.

A red border means that overlay's settings page is open. The dashed yellow border means Move mode. The red selection border alone does not enable dragging.

## A layout keeps changing or the wrong one is active

Check **Active when** and **Session** on each layout. [All matching layouts](layouts-and-settings.md#matching-layouts) run together, regardless of list order. If an overlay appears twice, check both **Always** and the layout for your current situation. Selecting a layout opens it for editing. A yellow **Preview** badge identifies sample data.

Each layout owns its content settings. If a column or module seems to revert, confirm that you are editing the intended layout and instance.

## A shortcut is marked In use

Another application or Windows already owns that global key combination. Click the shortcut under **Settings** and choose another combination containing Ctrl or Alt, or an F key on its own. Esc cancels, Backspace disables the binding, and the reset arrow restores its default.

Check the status banner for the conflicting shortcut names. Local Race Control keys apply only in that window.

## Fuel and strategy values are missing

| Symptom | What to check |
| --- | --- |
| No consumption average | Complete whole green laps; partial, pit, out, caution and refueling laps are excluded |
| AVG 10 has a smaller count | Fewer than ten valid samples have been learned; the displayed count is intentional |
| Missing finish projection | Race state, usable leader/field progress and pace are required |
| Blank opponent FUEL | Same class, supported observed stint start/refill and at least three clean consumption samples are required |
| STOPS has a question mark | The session was joined late or the history is incomplete |
| Unknown stint age | A start/exit was not observed, telemetry was interrupted, or replay/pit state invalidates it |
| No pit exit estimate | Your car must be racing on track outside the pits, with enough timing information |
| Pit loss includes `?` | A requested service component has an unknown duration |

Blank opponent fuel does not mean the opponent certainly needs a stop. The estimate assumes a full tank and your car's range; it cannot read an opponent's actual fuel. See [Fuel and pit strategy](fuel-and-pit-strategy.md).

Fuel history resets for a session/car change, except the qualifying maximum (**QUALI**), which stays for the race of the same event and car while RaceMate runs; it is not saved across a restart. Watching historical replay does not train new live fuel or stint evidence.

## Weather trends or wind direction are missing

Weather history starts when RaceMate observes the session. Trend arrows require at least five minutes of history and compare against ten minutes earlier when possible. The temperature graph covers up to twenty minutes and labels its available duration.

Car-relative wind needs a heading for the car being driven or watched. If iRacing does not report one, that information stays unavailable. Current precipitation is not a forecast of rain elsewhere on the circuit or later in the session.

## Track Map is blank or misaligned

1. Enable Track Map, which starts disabled, and choose the intended **Map/Circle/Line** layout.
2. For the official Map, inspect its track/load status and try **Retry**. An uncached layout needs access to iRacing's public asset server.
3. Confirm the exact TrackID/layout is supported. The official Map intentionally leaves unknown layouts empty.
4. If the track draws without markers, its direction may be unresolved or car positions may be unavailable.
5. If labels are missing, enable Corner numbers/names. Some circuits have numbers only. Retry bypasses the six-hour wait after a failed label request.
6. Use Circle or Line when you want a lap-position display without SVG downloads.

Misalignment in particular corners can result from schematic SVG distance differing from simulator distance. Report the TrackID, layout, direction and locations of the error, including whether start/finish aligns. Follow the [validation checklist](track-map-validation.md).

**Surroundings** is the official surroundings layer; **Background and frame** is the overlay panel. **Pit lane** toggles the drawing; **Cars in the pits** separately toggles markers.

## Race Control cannot replay an event

Get out of the car before using camera/replay controls. Check **Replay from** and the chosen camera group. Layout previews do not simulate Race Control commands: when connected, camera and replay controls still act on iRacing. In a live session, old footage may no longer exist in iRacing's replay buffer; RaceMate stops waiting after twelve seconds and explains the limitation.

Previous/Next follow filtered events chronologically, not the visible sort order. Clear the car/category filters if expected events seem absent. The feed contains only observed events from the current session, up to its 2,000-event limit.

## Update check or installation fails

Use **Settings → Updates → Check now** to see an explicit result. Startup failures are intentionally quiet. Check that the machine can reach GitHub; availability and network errors are shown in the settings row.

If RaceMate cannot replace its executable in the current folder, download the matching architecture from [releases](https://github.com/gaggi/RaceMate/releases), quit via **Exit**, then replace the executable manually in a user-writable location. Keep `settings.ini`; it lives separately. If no compatible direct asset exists, the button opens the release page instead.

After moving the executable, turn **Start with Windows** off and on from the new location to update the startup path.

## Closing the window did not stop RaceMate

That is normal when a tray icon is available. Choose **Exit** in the tray menu to stop it. Without a working tray icon, closing the main window exits. **Start minimized** also depends on a working tray icon.

## Unexpected CPU usage

Check per-overlay rates. Drawing costs far more than reading iRacing, which happens 60 times a second regardless, and more visible instances mean more rendering work. Try lower rates for slowly changing panels, and disable unused instances.

To record a short profile, quit RaceMate and start its executable with:

```powershell
.\RaceMate.exe --profile
```

Every ten seconds it overwrites `%LOCALAPPDATA%\RaceMate\profile.txt` with the preceding interval's timings. Capture the issue, then quit and restart normally to disable profiling. See [Development](development.md#profiling-and-benchmarks).

## Reporting a reproducible issue

Include the RaceMate version/architecture, Windows version, monitor arrangement/scaling, iRacing display mode, session type, track/layout and car. Describe the steps, expected result and actual result; mention driving, live spectating or replay and whether Preview reproduces it.

A screenshot and the relevant setting names are often enough. A profile is useful for performance reports. Developers can use `--live-summary` or `--dump-vars` as described in [Development](development.md#live-telemetry-inspection); inspect telemetry dumps before sharing because session information can contain driver and session identifiers.

## OBS lists the source but shows nothing

OBS and RaceMate run on different GPUs. OBS's log (**Help → Log Files → View Current Log**) then reports that it *could not open the shared texture* of the sender. RaceMate makes its OBS images on the fastest GPU, where OBS usually runs. If OBS runs on the other one, check the adapter OBS reports at the top of its log, and in Windows **Settings → System → Display → Graphics** set OBS to **High performance**. Then restart OBS.

## OBS output has black corners or dark edges

Match the overlay's **OBS alpha**, under **Window** on its page, to the Spout2 Capture
source's composite mode. **Premultiplied**, the default, needs OBS's corresponding
premultiplied mode. For OBS **Default** (straight alpha), choose **Straight**
in RaceMate. **Opaque** discards transparency, including rounded corners. A mismatch
between straight and premultiplied alpha can cause dark edges or incorrect
brightness. RaceMate and OBS should run on the same GPU.
