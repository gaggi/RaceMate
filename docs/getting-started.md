# Getting started

[Documentation](README.md) · [Overlay reference](overlays.md) · [Troubleshooting](troubleshooting.md)

## Requirements

| Requirement | Details |
| --- | --- |
| Operating system | Windows 10 or Windows 11 |
| Simulator | iRacing running on the same Windows machine for live telemetry |
| Display mode | Borderless windowed mode so Windows overlays can appear above the simulator |
| Runtime | A standalone native executable with the C++ runtime linked statically; no browser engine |
| Network | Used for update checks/downloads and uncached official Track Map assets |

You can configure and preview RaceMate without an active iRacing session. Circle and Line maps do not need a map download.

## Download and launch

1. Open the [GitHub releases page](https://github.com/gaggi/RaceMate/releases).
2. Choose the Windows **x64** executable for a 64-bit installation, or the **x86** asset if you need the 32-bit build. A ZIP is also provided for each architecture.
3. Place the executable in a folder you can write to, such as a dedicated RaceMate folder under your user account. Extract the ZIP first if you chose it.
4. Launch RaceMate. There is no installer wizard.

The file is named after its version, for example `RaceMate-v0.6.0-windows-x64.exe`.

> [!TIP]
> Keep the executable in a stable location if you enable **Start with Windows**. In-app updates need permission to replace that file; a user-writable folder avoids a manual replacement step.

## First setup with Preview

<p align="center">
  <img src="images/main-overlays.png" alt="RaceMate Overlays page with preview controls and overlay rows" width="820"><br>
  <sub>The main window contains the Overlays, Race Control and Settings pages. This capture uses sample data.</sub>
</p>

1. Click the layout you want to arrange in the list, then **Preview** on its page. Its yellow **Preview** badge identifies sample data; each layout can be previewed independently.
2. Enable the overlay types you want to use. **Track Map** is disabled by default.
3. Click **Move** in the status bar at the top. Drag the overlays into position; a dashed yellow border identifies Move mode.
4. Click an overlay in the list. **Output** near the top sends it to your screen, to OBS or both; its columns, modules, header and footer follow. A red border identifies the overlay whose page is open. OBS needs the [OBS Spout2 plugin](https://github.com/Off-World-Live/obs-spout2-plugin) to receive it; see [OBS output](overlays.md#obs-output-spout2).
5. Under **Window**, adjust **Size**, **Opacity**, **Anchor corner** and, where available, **Font** and **Refresh rate**. To set one typeface for all layouts, use [Default overlay font](layouts-and-settings.md#overlay-fonts).
6. Click **Move** again when placement is complete.
7. Click **Stop preview** on the layout's page when finished. Live telemetry continues during previews, and live data takes priority when the layout's condition matches.

Outside Move mode, the overlays pass mouse clicks through and do not take focus. Changes are saved automatically.

For an ABS or wheelspin warning, enable [Driving Indicators](overlays.md#driving-indicators) in your driving layout. Preview shows sample lamps so you can position them. During a drive the lamps appear only when triggered unless you choose **Always visible**.

Map previews use sample car locations. When official map geometry is unavailable, the preview uses a circle and requires no asset download.

## Connect to iRacing

1. Run iRacing in borderless windowed mode.
2. Join a session. RaceMate connects automatically; no manual server address or account login is required.
3. Confirm that the status banner shows the track and session instead of Preview or the disconnected state.
4. Drive complete laps to let fuel consumption and pace history accumulate.

Most overlays remain available while spotting, watching replays or pausing playback. The reference car follows the camera when you are not driving. Fuel and weather history apply additional live-data checks, and **Pit Assist** and [Race Alerts](overlays.md#race-alerts) are for driving your own car.

When iRacing disconnects, the overlays hide unless Preview is enabled. If you need different arrangements for driving and spotting, create [automatic layouts](layouts-and-settings.md#automatic-layouts).

## Everyday controls

Global shortcuts move and hide the overlays, open the settings, step through Race Control events and enter your refuel in iRacing's pit menu, also while iRacing has the focus; <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>E</kbd> toggles Move mode. See [keyboard shortcuts](layouts-and-settings.md#keyboard-shortcuts) for the full list and how to change them. In settings lists, **Space** toggles a row and **Enter** opens its settings or expands it.

## Closing, minimizing and quitting

Closing the main window normally keeps RaceMate running in the Windows notification area. Open it again from the tray icon or the settings shortcut. Right-click the tray icon to move or hide overlays, pause OBS output, open Race Control or choose a layout when several exist. Start **Preview** on the layout's page.

Choose **Exit** in the tray menu to quit completely. If Windows could not create a tray icon, closing the main window exits instead, and minimizing remains accessible.

## Updating and keeping your setup

Under **Settings → Updates**, use **Check now**, then **Install update** when a compatible release is available. RaceMate downloads the executable, replaces it and restarts. **Check for updates on startup** only updates the interface; installation requires your action.

Your preferences are stored separately from the executable:

```text
%LOCALAPPDATA%\RaceMate\settings.ini
```

For backup, migration and removal, see [Layouts and settings](layouts-and-settings.md#settings-backup-and-reset). If something is missing on screen, start with [Troubleshooting](troubleshooting.md).

---

[All guides](README.md) · [Overlay reference](overlays.md) →
