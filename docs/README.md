# RaceMate documentation

[Project home](../README.md) · [Download](https://github.com/gaggi/RaceMate/releases) · [What's new in 0.6.0](releases/0.6.0.md)

These guides describe **RaceMate 0.6.0**. Screenshots use sample data and show some optional features.

> [!TIP]
> New here? Follow [Getting started](getting-started.md), then adjust the overlays you use most in the [Overlay reference](overlays.md).

## User guides

| Guide | What you will learn |
| --- | --- |
| 🚀 [Getting started](getting-started.md) | Download, first launch, positioning, connecting and daily use |
| 🧩 [Overlay reference](overlays.md) | All 14 overlays, table columns, shared metrics and OBS output |
| 🎛️ [Layouts and settings](layouts-and-settings.md) | Automatic layouts, appearance, shortcuts, startup and backups |
| ⛽ [Fuel and pit strategy](fuel-and-pit-strategy.md) | Consumption, finish forecasts, opponent fuel and pit exit |
| 🗺️ [Track Map](track-map.md) | Map, Circle and Line, markers, labels and cached maps |
| ⏱️ [Sector timing](sector-timing.md) | Sector colours on the map and sector columns in every table |
| 🚩 [Race Control](race-control.md) | Events, bookmarks, standings, cameras and replays |
| 🛟 [Troubleshooting](troubleshooting.md) | Missing overlays or values, connection, maps and updates |

## I want to…

**…see more while racing**

- [Get warned about a slow car or see what traffic cost me](overlays.md#race-alerts)
- [Know how many faster cars are still coming](overlays.md#your-row-during-a-race)
- [See ABS activity and wheelspin](overlays.md#driving-indicators)
- [See a brake bias or traction control change](overlays.md#adjustments)

**…plan and review**

- [Find out how much extra fuel fits during a tire change](fuel-and-pit-strategy.md#planned-service)
- [Mark a moment from the wheel and replay it later](race-control.md#bookmarks)
- [Compare laps](overlays.md#lap-times) and [sectors](sector-timing.md)

**…make it mine**

- [Use other overlays in qualifying than in the race](layouts-and-settings.md#automatic-layouts)
- [Choose a font](layouts-and-settings.md#overlay-fonts) or [mark all estimates](layouts-and-settings.md#estimate-marker)
- [Show overlays on stream](overlays.md#obs-output-spout2) and [hide my garage setup](overlays.md#stream-cover)

## How to read these guides

| Display | Meaning |
| --- | --- |
| **Bold text** | A label or button in RaceMate |
| `≈` | Optional marker for estimates, off by default. A value without it can still be a forecast |
| `—` | The value is unavailable or does not apply |
| **Your car** | The car you drive, even while you watch somebody else |
| **Reference car** | Your car while driving; usually the camera car while spectating or replaying |

## Developer guides

| Guide | Contents |
| --- | --- |
| [Development](development.md) | Build, tests, diagnostics, benchmarks, screenshots and releases |
| [Architecture](architecture.md) | Source map, data flow, rendering, persistence and network access |
| [Track Map validation](track-map-validation.md) | Simulator checks for the experimental map projection |
| [Leader-stop scenarios](leader-stop-scenarios.md) | Design proposal, not a shipped feature |
| [Third-party notices](third-party.md) | Bundled fonts, Spout2, NanoSVG and official iRacing assets |
| [Screenshot provenance](images/README.md) | How the images were captured and how to refresh them |

RaceMate is an independent project and is not provided or endorsed by iRacing.
