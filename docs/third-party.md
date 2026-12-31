# Third-party sources

[Documentation](README.md) · [Track Map](track-map.md) · [Architecture](architecture.md)

## Overlay fonts

These unmodified font files from Google Fonts are embedded in RaceMate for private use by the application. Each family includes its original copyright notice and SIL Open Font License 1.1. Open **Settings → Licenses** to read them in the executable.

| Family | Authors | Source and license |
| --- | --- | --- |
| Roboto Condensed | The Roboto Project Authors | [Variable weight font](https://github.com/google/fonts/tree/main/ofl/robotocondensed) · [License](../resources/fonts/robotocondensed/OFL.txt) |
| Rajdhani | Indian Type Foundry | [Regular and Bold](https://github.com/google/fonts/tree/main/ofl/rajdhani) · [License](../resources/fonts/rajdhani/OFL.txt) |
| Barlow Condensed | The Barlow Project Authors | [Regular and Bold](https://github.com/google/fonts/tree/main/ofl/barlowcondensed) · [License](../resources/fonts/barlowcondensed/OFL.txt) |

## Other sources

- **NanoSVG** by Mikko Mononen and contributors: SVG parsing in `src/third_party/nanosvg/nanosvg.h`, retrieved from [the upstream project](https://github.com/memononen/nanosvg) on 2026-10-16. The unmodified source retains its license notice; the [full zlib-style license](../src/third_party/nanosvg/LICENSE.txt) is included. RaceMate uses the path parser and its own native rendering and position projection.
- **Track map test fixtures** (used only by the tests) cover factual layout IDs, internal path names and official CDN addresses extracted from the 2026-05-05 [metadata snapshot](https://github.com/meowmachine/racing-track-maps-vector/blob/main/from-iracing/iracing-tracks-metadata.json). The generator supplements this snapshot with the four Road America 2026 layouts (IDs 596–599) verified against the official iRacing asset server. Refresh the test data using `tools/UpdateTrackMapIndex.ps1`. No SVG files, descriptions, or third-party derived track geometries are copied into RaceMate.
- **Official iRacing SVGs:** fetched directly from `https://members-assets.iracing.com/public/track-maps/` and cached locally at runtime. These assets remain the property of iRacing; they are not bundled in this repository or executable.

- **Spout2 / SpoutDX** by Lynn Jarvis and contributors: the unmodified DirectX-only source subset in `src/third_party/spout`, pinned to upstream commit `6b68a5b4fdeca6130b851e5f9366467a844860e5` of [Spout2](https://github.com/leadedge/Spout2). BSD 2-Clause license; see `src/third_party/spout/LICENSE` and the retained source headers. Statically linked; no Spout DLL installation is needed for RaceMate. OBS requires its separate Spout2 input plugin.
