<h1 align="center">RaceMate</h1>

<p align="center">
  <b>Native iRacing overlays, fuel strategy and race monitoring for Windows.</b><br>
  One small executable. No installer, no browser engine, no account.
</p>

<p align="center">
  <a href="https://github.com/gaggi/RaceMate/releases/latest"><img src="https://img.shields.io/github/v/release/gaggi/RaceMate?label=download&color=2f81f7" alt="Download the latest release"></a>
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078d4" alt="Windows 10 and 11">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599c" alt="C++20">
</p>

<p align="center">
  <a href="https://github.com/gaggi/RaceMate/releases"><b>Download</b></a> ·
  <a href="docs/getting-started.md"><b>First setup</b></a> ·
  <a href="docs/README.md"><b>Documentation</b></a> ·
  <a href="docs/releases/0.6.0.md"><b>What's new in 0.6.0</b></a>
</p>

<p align="center">
  <img src="docs/images/hero.png" alt="RaceMate overlays: standings, track map, race alerts, traffic, fuel calculator, weather and lap times" width="876">
</p>

<p align="center"><sub>Sample data with some optional features enabled. Reading this in a release ZIP? Open the <a href="https://github.com/gaggi/RaceMate/tree/main/docs">documentation on GitHub</a>.</sub></p>

## Get started

1. **Download** the x64 executable from [Releases](https://github.com/gaggi/RaceMate/releases) and put it in a folder you can write to.
2. **Preview** the overlays with sample data. iRacing does not need to run.
3. **Move** them into place, then choose **Output**, **Size** and **Opacity** for each one.
4. **Drive.** Run iRacing in **borderless windowed** mode and join a session. RaceMate connects by itself.

The illustrated [Getting started guide](docs/getting-started.md) walks you through it.

## What you get

### On track

| Overlay | What it tells you |
| --- | --- |
| [**Relative**](docs/overlays.md#relative) | Who is around you, how long until you meet, and what traffic just cost you |
| [**Standings**](docs/overlays.md#standings) | Class or overall order with gaps, intervals, lap times and pit information |
| [**Track Map**](docs/track-map.md) | Every car on the official circuit, a circle or a line. *Experimental* |
| [**Lap Times**](docs/overlays.md#lap-times) | Your last laps and sectors against your best, the class best or an iRacing reference |
| [**Weather**](docs/overlays.md#weather) | Track condition, rain, temperature trends and wind relative to your car |

### Traffic and awareness

| Overlay | What it tells you |
| --- | --- |
| [**Race Alerts**](docs/overlays.md#race-alerts) | A slow car ahead, and time gained or lost to your rivals in traffic |
| [**Traffic**](docs/overlays.md#traffic) | Faster cars closing in from behind |
| [**Radar**](docs/overlays.md#radar) | The cars around you from above, with estimated lanes |
| [**Side by Side**](docs/overlays.md#side-by-side) | Bars at the screen edges while a car is beside you |

### Strategy and car

| Overlay | What it tells you |
| --- | --- |
| [**Fuel Calculator**](docs/fuel-and-pit-strategy.md) | Consumption, range, pit window, saving targets and where you would rejoin |
| [**Pit Assist**](docs/overlays.md#pit-assist) | Limiter, brake points, your box, and changes to the loaded setup |
| [**Adjustments**](docs/overlays.md#adjustments) | Brake bias, ABS, TC and other dials, big for a moment when you change them |
| [**Driving Indicators**](docs/overlays.md#driving-indicators) | ABS intervention and estimated wheelspin |

### Beyond the cockpit

| Feature | What it does |
| --- | --- |
| [**Race Control**](docs/race-control.md) | A separate window with events, your bookmarks, standings, cameras and replay jumps |
| [**OBS output**](docs/overlays.md#obs-output-spout2) | Sends each overlay to OBS as its own transparent source |
| [**Stream Cover**](docs/overlays.md#stream-cover) | Hides your setup from viewers while the garage is open |
| [**Layouts**](docs/layouts-and-settings.md#automatic-layouts) | Different overlays for driving, spectating, the garage, practice or the race, switched automatically |

## Race Control

<p align="center">
  <img src="docs/images/race-control.png" alt="Race Control with an event feed, standings, camera selector and replay controls" width="820">
</p>

Mark a moment with <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>B</kbd> or a wheel button while you drive. Later, jump to 5 or 10 seconds before any bookmark, incident, pit stop or pass. [More about Race Control](docs/race-control.md)

## Good to know

- **Forecasts are estimates.** Finish distance, pit exit position, opponent fuel and iRating changes depend on [assumptions](docs/fuel-and-pit-strategy.md#limits-to-keep-in-view). iRacing does not share your competitors' fuel.
- **Your data stays local.** RaceMate reads iRacing's shared memory on your PC. It goes online only for updates from GitHub and official maps from iRacing's server.
- **It stays out of the way.** Overlays let mouse clicks through and never take focus. Closing the window keeps RaceMate in the tray; choose **Exit** there to quit.

Something not working? See [Troubleshooting](docs/troubleshooting.md).

## Build from source

Install Visual Studio 2022 Build Tools with **Desktop development with C++**, a Windows SDK and CMake support. Then run this from the repository root:

```powershell
.\build.ps1                         # x64 Release, tests and dist/x64 package
.\build.ps1 -Architecture Win32     # x86 build and tests
.\build.ps1 -Diagnostics            # Also run native GUI diagnostics
```

RaceMate is written in C++20 with Win32 and GDI/GDI+. See [Development](docs/development.md) and [Architecture](docs/architecture.md).

## Credits

- [Third-party notices](docs/third-party.md) cover the bundled fonts, NanoSVG, Spout2 and official iRacing assets.
- [iRacing shared-memory definitions](https://github.com/vipoo/irsdk/blob/master/irsdk_defines.h), the [session YAML reference](https://sajax.github.io/irsdkdocs/yaml/sessioninfo.html) and the [YawNorth documentation](https://sajax.github.io/irsdkdocs/telemetry/yawnorth.html) provide protocol background.
- [Slipstream](https://github.com/antonholovko-cloud/Slipstream) served as a functional reference; no code was copied.

RaceMate is an independent project and is not provided or endorsed by iRacing.
