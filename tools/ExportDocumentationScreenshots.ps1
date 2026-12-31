# Convert native diagnostic captures to the PNGs used by the Markdown guides.
# First run .\build.ps1 -Diagnostics -NoPackage from the repository root.
param()
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$repoRoot = Split-Path -Parent $PSScriptRoot
$captureRoot = Join-Path $repoRoot 'build/qa'
$destinationRoot = Join-Path $repoRoot 'docs/images'
# Each image: its source captures, side by side when there are several, and optionally the part of a
# main-window capture it shows (x, y, width, height in pixels of the 1980 x 1140 capture), without the
# sidebar and the preview banner around it. Whole windows leave out the invisible 11-pixel resize border on the left.
$images = [ordered]@{
    'main-overlays'         = @{ Sources = @('main-overlays'); Crop = @(11, 0, 1969, 1140) }
    'layouts'               = @{ Sources = @('main-layouts'); Crop = @(250, 180, 1730, 900) }
    'settings'              = @{ Sources = @('main-settings'); Crop = @(250, 180, 1730, 900) }
    'relative-settings'     = @{ Sources = @('main-0'); Crop = @(250, 180, 1730, 960) }
    'header-settings'       = @{ Sources = @('header-values-editor'); Crop = @(634, 800, 1316, 340) }
    'relative'              = @{ Sources = @('overlay-0') }
    'relative-group'        = @{ Sources = @('relative-group') }
    'race-alerts-settings'  = @{ Sources = @('race-alerts-settings'); Crop = @(634, 930, 1316, 210) }
    'race-alerts'           = @{ Sources = @('race-alerts-after', 'race-alerts-slow') }
    'standings'             = @{ Sources = @('standings-interval') }
    'standings-pit-exit'    = @{ Sources = @('standings-pit-exit-around') }
    'fuel-calculator'       = @{ Sources = @('fuel-open') }
    'fuel-save'             = @{ Sources = @('fuel-save') }
    'fuel-surplus'          = @{ Sources = @('fuel-surplus') }
    'fuel-strip'            = @{ Sources = @('fuel-strip') }
    'pit-stop-settings'     = @{ Sources = @('settings-pit-stop'); Crop = @(250, 860, 1730, 280) }
    'pit-assist'            = @{ Sources = @('pit-setup-changes', 'pit-turn-off-limiter') }
    'pit-lane-progress'     = @{ Sources = @('pit-strip-approach', 'pit-strip-lane', 'pit-strip-exit') }
    'weather'               = @{ Sources = @('weather-all') }
    'wind-rose'             = @{ Sources = @('weather-wind-rose') }
    'track-map'             = @{ Sources = @('trackmap-corner-labels-353') }
    'track-map-transparent' = @{ Sources = @('trackmap-transparent-353') }
    'track-map-circle'      = @{ Sources = @('trackmap-circle') }
    'track-map-line'        = @{ Sources = @('trackmap-line') }
    'race-control'          = @{ Sources = @('race-control'); Crop = @(11, 0, 1827, 964) }
    'race-control-fields'   = @{ Sources = @('race-control-extra-fields'); Crop = @(11, 0, 1827, 964) }
    'track-map-sectors'     = @{ Sources = @('sectors-0-1') }
    'standings-sectors'     = @{ Sources = @('sector-table-1-1') }
    'race-control-sectors'  = @{ Sources = @('race-control-sectors-1'); Crop = @(11, 0, 1827, 964) }
    'radar'                 = @{ Sources = @('radar') }
    'traffic'               = @{ Sources = @('traffic-panel') }
    'driving-indicators'    = @{ Sources = @('indicators-dim') }
    'wheelspin-settings'    = @{ Sources = @('wheelspin-settings'); Crop = @(634, 586, 1316, 396) }
    'side-warning'          = @{ Sources = @('side-warning-left') }
    'adjustments'           = @{ Sources = @('adjustments') }
    'lap-times'             = @{ Sources = @('lap-times') }
}
# Check every source first so a missing optional cached map does not leave a partial export.
foreach ($image in $images.Values) {
    foreach ($capture in $image.Sources) {
        $source = Join-Path $captureRoot "$capture.bmp"
        if (-not (Test-Path -LiteralPath $source)) {
            throw "Missing $source. Run the GUI diagnostics first; the Map captures also need cached Lime Rock GP assets and corner labels."
        }
    }
}
New-Item -ItemType Directory -Path $destinationRoot -Force | Out-Null
$gap = 24
foreach ($name in $images.Keys) {
    $image = $images[$name]
    $bitmaps = @($image.Sources | ForEach-Object { [System.Drawing.Bitmap]::new((Join-Path $captureRoot "$_.bmp")) })
    try {
        if ($image.Crop) { $x, $y, $width, $height = $image.Crop }
        else {
            $x = 0; $y = 0
            $width = ($bitmaps | Measure-Object -Property Width -Sum).Sum + $gap * ($bitmaps.Count - 1)
            $height = ($bitmaps | Measure-Object -Property Height -Maximum).Maximum
        }
        # A transparent canvas: the gap between side-by-side captures takes the page's own background.
        $result = [System.Drawing.Bitmap]::new($width, $height, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        try {
            $graphics = [System.Drawing.Graphics]::FromImage($result)
            try {
                $graphics.Clear([System.Drawing.Color]::Transparent)
                $left = 0
                foreach ($bitmap in $bitmaps) {
                    $source = [System.Drawing.Rectangle]::new($x, $y, [Math]::Min($width, $bitmap.Width - $x), [Math]::Min($height, $bitmap.Height - $y))
                    $graphics.DrawImage($bitmap, [System.Drawing.Rectangle]::new($left, 0, $source.Width, $source.Height), $source, [System.Drawing.GraphicsUnit]::Pixel)
                    $left += $source.Width + $gap
                }
            }
            finally { $graphics.Dispose() }
            $destination = Join-Path $destinationRoot "$name.png"
            $result.Save($destination, [System.Drawing.Imaging.ImageFormat]::Png)
            Write-Output $destination
        }
        finally { $result.Dispose() }
    }
    finally { $bitmaps | ForEach-Object { $_.Dispose() } }
}
# The README's title picture: the captures above on one dark canvas (x, y, width; the height follows).
$collage = @(
    @('standings-interval', 40, 40, 792), @('trackmap-corner-labels-353', 40, 582, 425),
    @('race-alerts-after', 489, 582, 343), @('traffic-panel', 489, 710, 343),
    @('fuel-open', 856, 40, 528), @('weather-all', 1408, 40, 304), @('lap-times', 1408, 454, 304))
$hero = [System.Drawing.Bitmap]::new(1752, 908, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$graphics = [System.Drawing.Graphics]::FromImage($hero)
$brush = [System.Drawing.Drawing2D.LinearGradientBrush]::new([System.Drawing.Rectangle]::new(0, 0, 1752, 908),
    [System.Drawing.Color]::FromArgb(44, 62, 92), [System.Drawing.Color]::FromArgb(20, 28, 44), 35)
try {
    $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $graphics.FillRectangle($brush, 0, 0, 1752, 908)
    foreach ($entry in $collage) {
        $name, $x, $y, $width = $entry
        $bitmap = [System.Drawing.Bitmap]::new((Join-Path $captureRoot "$name.bmp"))
        try { $graphics.DrawImage($bitmap, $x, $y, $width, [int][Math]::Round($bitmap.Height * $width / $bitmap.Width)) }
        finally { $bitmap.Dispose() }
    }
    $destination = Join-Path $destinationRoot 'hero.png'
    $hero.Save($destination, [System.Drawing.Imaging.ImageFormat]::Png)
    Write-Output $destination
}
finally { $brush.Dispose(); $graphics.Dispose(); $hero.Dispose() }
