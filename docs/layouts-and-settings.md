# Layouts and settings

[Documentation](README.md) · [Overlay reference](overlays.md)

## Position and appearance

Open **Overlays**, select a layout and click an overlay in the list. The page title identifies both, for example **Layout 2 › Relative**. Selecting a layout for editing leaves its [activation rules](#automatic-layouts) in place.

Each switch is on when the overlay goes to your screen, OBS or both. The line under the name shows the destination. Switching an overlay off and on restores its previous destination. **Move**, **Hide** and **Pause OBS** in the status bar act on all overlays.

Expand **Name** to rename the overlay. Under **Output**, choose **Off**, **Screen**, **OBS** or **Both**. The **Window** section below controls appearance and placement. Each overlay has its own settings within its layout.

| Setting | Available choices | Effect |
| --- | --- | --- |
| Rounded corners | On or off | Square corners are the default |
| Size | Slider, 50–150% in 5% steps | Scales the overlay |
| Font | Default, a recommended family or **More fonts…** | Changes the typeface of this overlay, with a sample of the selected font |
| Opacity | Slider, 40–100% in 5% steps | Enable **Fade background only** to keep text, badges and markings fully visible while adjusting panel opacity. |
| Anchor corner | The four arrows: top left, top right, bottom left, bottom right | Keeps that corner in place when content changes size |
| Refresh rate | 1, 2, 5, 10, 15 or 20 Hz, side by side | How often that overlay redraws; lower uses less CPU |
| OBS alpha | Premultiplied or Straight; only while it goes to OBS | Matches OBS's alpha mode; see [OBS output](overlays.md#obs-output-spout2) |

[Driving Indicators](overlays.md#driving-indicators) updates when a lamp changes state. Its page offers **Inactive opacity**, **Hold time** and, with SLIP enabled, [Wheelspin sensitivity](overlays.md#wheelspin-sensitivity). The refresh rate and background-only opacity controls are hidden for this overlay. Side by Side centres its bars on the monitor and has no **Anchor corner** setting.

A setting with a few short values shows them side by side in its row; click one to choose it. Buttons such as **100 % ▾** show the current value and open a menu of the others.

For Standings near the right edge of your screen, try **Top right** as the anchor corner. Extra columns then extend to the left and new rows extend downwards. Changing the anchor keeps the overlay in its current position.

**Reset positions** returns overlays to their default places on the main monitor.

### Overlay fonts

Open **Settings → Appearance → Default overlay font** to choose a font across layouts. Existing layouts start with Segoe UI. To use a different font for a single overlay, open its **Window → Font** menu. Choose **Default** there to follow the global setting again. The settings window and Race Control keep their own typeface. Side by Side and Stream Cover have no text to configure.

The short list offers Segoe UI, Bahnschrift, Arial, Tahoma, Trebuchet MS, Consolas, Roboto Condensed, Rajdhani and Barlow Condensed. RaceMate includes the last three in the executable. Their notices are under **Settings → Licenses**.

Choose **More fonts…** to search installed fonts. Select a family to preview a driver, a lap time and a gap, then choose **Use font**. Cancel leaves the overlay unchanged. Vertical variants, symbols and fonts without basic letters and timing digits are unsuitable for overlays. Check wider or decorative fonts in your layout preview, especially at small sizes.

An exported layout stores the name of each override. If the family is missing on another PC, RaceMate uses Segoe UI and keeps the original name. Install the family and restart RaceMate to use it again.

## Automatic layouts

![Layout list with independent arrangements and activation conditions](images/layouts.png)

*Each layout has its own overlays and activation condition.*

A layout owns its overlays, their names, placement, size, opacity, refresh rates and content settings. Two Relatives in different layouts can look completely different. Click a layout in the list to open it: its overlays follow below it, and its page shows **Active when**, **Session**, **Preview**, **Reset positions**, **Export** and **Remove layout**. The layout you edit does not determine which layouts run.

### Creating a layout

1. Select **Add layout** and choose a copy of the open layout, default overlays, or a layout file.
2. On its page, give it a name under **Name** and set **Active when** and **Session**.
3. Configure its overlays below it in the list. Dragging layout rows changes their display order, not their activation priority.

| Active when | Applies |
| --- | --- |
| In car | While you drive your car |
| Out of car | While you spot other cars or watch a replay |
| Garage | While the garage screen is open |
| Always | Alongside every other matching layout |

Under **Session**, choose **Any** (the default), **Practice**, **Qualifying** or **Race**. Warmup and test drives count as practice, time trials as qualifying. A layout runs only when both conditions match, for example **In car · Race**. For different gap precision, columns or fuel displays in qualifying and the race, use **Add layout → Copy of …** and set a different session for each copy.

### Matching layouts

**Every layout whose condition currently matches is active at the same time.** An Always layout can therefore supply persistent OBS overlays while separate In car and Out of car layouts supply the driver's screen overlays. There is no first-match priority.

| Layouts | Driving | Spotting or replay | Garage |
| --- | --- | --- | --- |
| Always | Always | Always | Always |
| In car | In car | None | None |
| Garage, In car, Always | In car + Always | Always | Garage + Always |
| In car, Out of car | In car | Out of car | None |

When **no condition matches**, no layout is activated as a fallback. Overlay windows, rendering buffers and OBS channels for inactive layouts are released; their saved configuration remains available for editing.

Opening an overlay's page shows it on screen with a red editing frame. If it would otherwise be inactive or hidden, RaceMate uses sample data without activating its layout or publishing the preview to OBS. Closing the editor removes that temporary preview. Live overlays continue to use live data. A map preview uses a circle when no official map geometry is available.

Each layout has its own **Preview** / **Stop preview** on its page. Several layouts can be previewed independently, including layouts whose conditions do not currently match. Sample previews use a yellow **Preview** badge; the green **Active** badge is reserved for matching layouts using real SIM data. Previews remain on screen and never publish sample images to OBS. Live telemetry continues throughout. If a previewed layout becomes live, its live data takes priority; stopping its preview does not hide its live overlays.

**Move** in the status bar lets you arrange the currently displayed overlays. While you drag one, its edges and centre lines snap to those of the other overlays and of the screen within 8 px, shown by a magenta guide line; otherwise the corner it grows from snaps to a 10 px grid counted from the corner of the screen. Hold **Alt** while dragging to place it freely. **Settings → Snap to grid while moving** (expand it for the grid size, 2–100 px) and **Snap to other overlays** switch these off. Any layout can be removed, including Default and the last remaining layout. An empty layout list remains empty after restarting; no fallback layout is recreated. The original Default layout initially retains older settings, but its name gives it no special activation behavior.

## Sharing layouts

**Export** on a layout's page saves it to a `.racemate-layout` file: its name, both conditions and every overlay with its settings. **Add layout → From a file...** adds such a file as a new layout; your own layouts stay unchanged. RaceMate asks whether to place the overlays where they were when the layout was exported. On another monitor arrangement, choose **No** to start them at their default places. Only overlay settings are imported, never general settings such as shortcuts or pit stop times. OBS sources follow the overlays' names; select them again in OBS if needed.

## Multiple instances

**Add overlay** creates another overlay of any kind. Each has independent settings and placement, and an initial numbered name such as **Weather 2**. Expand **Name** at the top of its page to rename it. An empty name restores the default. Renaming preserves its settings but updates its Spout sender label; select the new sender name in OBS afterward. **Remove overlay** at the bottom of its page deletes it with its settings, the first of its kind too.

Useful arrangements include a second Weather overlay showing only the wind rose, a compact Relative beside a fuller Standings table, or an official Map alongside a wide Line map.

The bin button removes an added instance and its settings after confirmation. For original instances, use the visibility switch.

## Headers and footers

Relative, Standings, Lap Times, Fuel Calculator, Pit Assist, Weather and Track Map support a header and footer with up to **four metrics each**. They share the same metric list. The first slot is left aligned and the remaining slots are right aligned. Choose **None** for unused slots.

Footers are off by default. Pit Assist also starts without a header. **Settings → Headers on all overlays** switches headers globally; each overlay page also has its own header controls. A transparent Track Map hides its frame, captions, header and footer while retaining their settings.

See the [metric reference](overlays.md#header-and-footer-metrics) for which values describe the camera car, your own car or the overall leader.

## Global settings

![Settings with the default overlay font, startup options and grid size](images/settings.png)

*The sample uses the light theme and Segoe UI. Scroll down for strategy, shortcuts, updates and licences.*

| Setting | Behavior |
| --- | --- |
| Theme | **System** (as Windows sets its apps), **Light** or **Dark**, for the settings and Race Control windows; the overlays keep their own look. Race Control's column headings stay light |
| Default overlay font | Choose the [typeface](#overlay-fonts) for any overlay set to **Default** across all layouts |
| Start with Windows | Adds RaceMate to the current user's Windows Run key; administrator rights are not needed |
| Start minimized | Starts in the tray when the tray icon is available |
| Headers on all overlays | Changes header visibility across overlays |
| Snap to grid while moving | On by default; **Grid size** below it, a slider from 2 to 100 px, default 10 px |
| Snap to other overlays | On by default; edges and centre lines line up with other overlays and the screen |
| Fuel use per lap | Avg 10 by default, Avg 5 or Manual with its own slider; drives range, refuel, pit window and targets, see [Fuel and pit strategy](fuel-and-pit-strategy.md) |
| Reserve at the finish | Litres or laps, with the **Reserve** slider: none by default, also below zero; see [Fuel reserve](fuel-and-pit-strategy.md#fuel-reserve) |
| Extra laps from fuel saving | A slider from 0 to 10 laps, default 3; shared opponent SAVE allowance |
| Pit lane loss | Learned or manually fixed per track |
| Service times | Four-tire time and refuel rate per car and rule set |
| Check for updates on startup | Checks GitHub and reports availability in the interface |
| Bundled fonts | Under **Licenses**, choose **View licenses** to read the notices for the three included families |

RaceMate reads telemetry independently of the overlay refresh rates. At 60 telemetry frames per second, a 15 Hz overlay normally updates every fourth frame. Lowering its rate reduces rendering work. If the interface falls behind, it uses the newest available frame. Driving Indicators tracks short pulses separately.

## Keyboard shortcuts

| Default | Action |
| --- | --- |
| Ctrl + Alt + Shift + E | Move overlays |
| Ctrl + Alt + Shift + H | Hide/show overlays on your screen |
| Ctrl + Alt + Shift + S | Open settings |
| Ctrl + Alt + Shift + Left | Previous Race Control event |
| Ctrl + Alt + Shift + Right | Next Race Control event |
| Ctrl + Alt + Shift + O | Pause/resume OBS output |
| Ctrl + Alt + Shift + F | Set refuel in iRacing's pit menu, see [Refuel shortcut](fuel-and-pit-strategy.md#refuel-shortcut) |

To change a shortcut, click its button and press a combination containing **Ctrl or Alt**, or an **F key** on its own (F12 excepted), such as F6 for Hide. Pressing a **button on your wheel**, a button box or a gamepad instead assigns that button beside the keys: the shortcut then works from either, and its button reads, for example, `Ctrl+Alt+Shift+F, Button 12`. The button is kept by its device, so it stays assigned after a restart or on another USB port; two devices of the same model share their buttons. Unlike a key shortcut, iRacing still gets the button, so choose one that does nothing there. **Backspace** while waiting turns off keys and button; the reset arrow restores the default keys and removes the button. Shortcuts work in every program, so iRacing no longer receives an F key you assign; the shortcut's row says so. **Esc** cancels; **Backspace** disables it. The reset arrow restores a changed shortcut's default. A conflict appears as **In use**, and the main banner identifies unavailable shortcuts.

These shortcuts work while another application has focus. Race Control's own **F**, **Enter** and divider keys are local to that window; see [Race Control](race-control.md).

## Settings backup and reset

RaceMate writes settings as you change them and remembers the main window's size and position. Its normal configuration is:

```text
%LOCALAPPDATA%\RaceMate\settings.ini
```

To back up, quit through the tray menu and copy `settings.ini` somewhere safe. To restore or migrate, quit RaceMate, put the saved file in the same local-app-data path on the target machine, then launch it. Overlay coordinates may need adjustment on another monitor arrangement; use **Reset positions** if necessary.

To reset all preferences, quit and **rename** `settings.ini` to a backup name. RaceMate creates a fresh configuration on its next launch. The official map cache is separate, under `trackmaps/v1`, so resetting preferences does not remove downloaded maps.

The INI is an implementation format. Prefer the interface for edits; added overlays and layouts use separate numbered sections. GUI diagnostics and benchmarks use `build/qa/settings.ini` instead of personal settings.

## Removing RaceMate

Turn off **Start with Windows** before deleting or moving the executable, then quit using **Exit**. Delete the executable or extracted folder. If you also want to remove preferences, learned pit settings and cached maps, remove `%LOCALAPPDATA%\RaceMate` after making any backup you need.

The startup entry is the `RaceMate` value under `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run`. The application manages it through **Start with Windows**.
