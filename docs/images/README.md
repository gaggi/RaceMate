# Documentation screenshots

[Documentation](../README.md) · [Development](../development.md#documentation-screenshots)

All images show **RaceMate 0.6.0** and were exported from its Windows interface on **31 December 2026**. The group example uses a simulated notification on the diagnostic driver list. The diagnostic target supplies sample drivers, fuel, weather, events and lamp states. Camera and replay actions in Preview are simulated. Several captures enable optional columns or modules.

The images are native render captures converted losslessly from BMP to PNG. They are not interface mockups. `hero.png` arranges several of them on one dark canvas. The transparent map's checkerboard is supplied by the diagnostic exporter to reveal transparency; it is not part of the live overlay.

Official circuit artwork visible within map screenshots belongs to iRacing and was loaded through RaceMate's runtime cache. The underlying SVG/cache files are not included with these documentation images. See [third-party notices](../third-party.md).

## Refresh procedure

From the repository root:

```powershell
.\build.ps1 -Diagnostics -NoPackage
.\tools\ExportDocumentationScreenshots.ps1
```

The first command builds, runs CTest and runs the native GUI diagnostics. If CTest fails, the script stops before diagnostics. After investigating/reporting that failure, the already built GUI target can also be run explicitly to obtain render captures:

```powershell
& .\build\x64\Release\RaceMateDiagnostics.exe --diagnostics | Out-Host
```

Confirm an exit code of zero and inspect `build/qa/controls.txt`. Official-map checks require Lime Rock GP assets and `turns.svg` in the separate **`build/qa/trackmaps/v1/353`** cache, and the report must show that cached SVG rendering was exercised. Use normal Preview to populate `%LOCALAPPDATA%\RaceMate\trackmaps\v1\353`, then copy that complete folder and its metadata files into the QA cache before diagnostics. Layouts without a cached source marker are skipped; an incomplete existing cache can cause the normal loader to retrieve optional layers. Verify timestamps so an old optional BMP is not mistaken for a newly rendered capture.

The exporter checks for all source files before writing. Overlay captures keep their size. Main-window excerpts for layouts, settings, Relative, wheelspin and pit stop estimates use fixed pixel coordinates checked against 1980 × 1140 captures. Check the crop rectangles again if the DPI or window size changes. The Pit Assist states and the two Race Alerts examples appear side by side on a transparent background. Inspect refreshed PNGs for readable text, missing content and clipping. Commit only the curated images under `docs/images`.

## Capture mapping

| Committed PNG | Diagnostic BMP basename |
| --- | --- |
| `hero.png` | Collage of `standings-interval`, `trackmap-corner-labels-353`, `race-alerts-after`, `traffic-panel`, `fuel-open`, `weather-all` and `lap-times` |
| `header-settings.png` | `header-values-editor`, cropped to the Header row |
| `main-overlays.png` | `main-overlays` |
| `layouts.png` | `main-layouts` |
| `settings.png` | `main-settings` |
| `relative-settings.png` | `main-0` |
| `relative.png` | `overlay-0` |
| `relative-group.png` | `relative-group` |
| `race-alerts-settings.png` | `race-alerts-settings` |
| `race-alerts.png` | `race-alerts-after`, `race-alerts-slow` |
| `standings.png` | `standings-interval` |
| `standings-pit-exit.png` | `standings-pit-exit-around` |
| `fuel-calculator.png` | `fuel-open` |
| `fuel-save.png` | `fuel-save` |
| `fuel-surplus.png` | `fuel-surplus` |
| `fuel-strip.png` | `fuel-strip` |
| `lap-times.png` | `lap-times` |
| `driving-indicators.png` | `indicators-dim` (sample ABS pulse and dimmed SLIP on the exporter's checkerboard) |
| `wheelspin-settings.png` | `wheelspin-settings` with Custom set to 8% |
| `adjustments.png` | `adjustments` |
| `side-warning.png` | `side-warning-left` |
| `radar.png` | `radar` |
| `traffic.png` | `traffic-panel` |
| `pit-stop-settings.png` | `settings-pit-stop` |
| `pit-assist.png` | `pit-setup-changes` and `pit-turn-off-limiter`, side by side |
| `pit-lane-progress.png` | `pit-strip-approach`, `pit-strip-lane` and `pit-strip-exit`, side by side |
| `weather.png` | `weather-all` |
| `wind-rose.png` | `weather-wind-rose` |
| `track-map.png` | `trackmap-corner-labels-353` |
| `track-map-transparent.png` | `trackmap-transparent-353` |
| `track-map-circle.png` | `trackmap-circle` |
| `track-map-line.png` | `trackmap-line` |
| `race-control.png` | `race-control` |
| `race-control-fields.png` | `race-control-extra-fields` |
| `track-map-sectors.png` | `sectors-0-1` |
| `standings-sectors.png` | `sector-table-1-1` |
| `race-control-sectors.png` | `race-control-sectors-1` |
