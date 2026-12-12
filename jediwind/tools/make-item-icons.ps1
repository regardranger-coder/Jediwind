# Draws Jediwind's own inventory icons for holocrons, saber crystals, focusing
# lenses, blasters and their power cells, and the sabers of the new crystal
# colours (32 x 32, transparent), with
# System.Drawing: shapes and gradients only, no other picture is read.
#
#     jediwind\tools\make-item-icons.ps1 [-Out <files\data\icons\jediwind>]
#
# The crystal colours are those of files/data/scripts/jediwind/crystalrules.lua.
param(
    [string]$Out = (Join-Path $PSScriptRoot '..\..\files\data\icons\jediwind')
)

Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'

function New-Canvas {
    $bitmap = New-Object System.Drawing.Bitmap 32, 32, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $graphics.Clear([System.Drawing.Color]::Transparent)
    return @{ Bitmap = $bitmap; Graphics = $graphics }
}

function Save-Canvas($canvas, [string]$path) {
    $directory = Split-Path $path -Parent
    if (-not (Test-Path $directory)) { New-Item -ItemType Directory -Force $directory | Out-Null }
    $canvas.Graphics.Dispose()
    $canvas.Bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $canvas.Bitmap.Dispose()
}

function Get-Rgb([string]$hex, [int]$alpha = 255, [double]$scale = 1.0, [double]$white = 0.0) {
    $channels = 0, 2, 4 | ForEach-Object {
        $value = [Convert]::ToInt32($hex.Substring($_, 2), 16) * $scale
        $value = $value + (255 - $value) * $white
        [int][Math]::Max(0, [Math]::Min(255, $value))
    }
    return [System.Drawing.Color]::FromArgb($alpha, $channels[0], $channels[1], $channels[2])
}

function New-Points([double[]]$xy) {
    $points = New-Object 'System.Drawing.PointF[]' ($xy.Length / 2)
    for ($i = 0; $i -lt $points.Length; $i++) {
        $points[$i] = New-Object System.Drawing.PointF ([single]$xy[2 * $i]), ([single]$xy[2 * $i + 1])
    }
    return , $points
}

function Fill-Polygon($graphics, [System.Drawing.Color]$colour, [double[]]$xy) {
    $brush = New-Object System.Drawing.SolidBrush $colour
    $graphics.FillPolygon($brush, (New-Points $xy))
    $brush.Dispose()
}

function Draw-Line($graphics, [System.Drawing.Color]$colour, [double]$width, [double]$x0, [double]$y0, [double]$x1, [double]$y1) {
    $pen = New-Object System.Drawing.Pen $colour, ([single]$width)
    $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $graphics.DrawLine($pen, [single]$x0, [single]$y0, [single]$x1, [single]$y1)
    $pen.Dispose()
}

# A blade from one point to another: a soft glow of the colour and a core.
function Draw-Blade($graphics, [string]$hex, [bool]$void, $x0, $y0, $x1, $y1) {
    $glow = if ($void) { 'e6ecff' } else { $hex }
    Draw-Line $graphics (Get-Rgb $glow 70) 3.6 $x0 $y0 $x1 $y1
    Draw-Line $graphics (Get-Rgb $glow 150) 2.4 $x0 $y0 $x1 $y1
    Draw-Line $graphics (Get-Rgb $glow 235) 1.5 $x0 $y0 $x1 $y1
    if ($void) {
        Draw-Line $graphics ([System.Drawing.Color]::FromArgb(255, 0, 0, 0)) 0.9 $x0 $y0 $x1 $y1
    } else {
        Draw-Line $graphics ([System.Drawing.Color]::FromArgb(255, 255, 255, 255)) 0.6 $x0 $y0 $x1 $y1
    }
}

function Draw-Hilt($graphics, $x0, $y0, $x1, $y1) {
    Draw-Line $graphics ([System.Drawing.Color]::FromArgb(255, 30, 32, 38)) 2.6 $x0 $y0 $x1 $y1
    Draw-Line $graphics ([System.Drawing.Color]::FromArgb(255, 150, 156, 168)) 1.5 $x0 $y0 $x1 $y1
    Draw-Line $graphics ([System.Drawing.Color]::FromArgb(255, 228, 232, 240)) 0.5 ($x0 - 0.5) ($y0 - 0.5) ($x1 - 0.5) ($y1 - 0.5)
}

function New-SaberIcon([string]$path, [string]$hex, [bool]$staff, [bool]$void) {
    $canvas = New-Canvas
    $g = $canvas.Graphics
    if ($staff) {
        Draw-Blade $g $hex $void 19 13 29 3
        Draw-Blade $g $hex $void 13 19 3 29
        Draw-Hilt $g 13 19 19 13
    } else {
        Draw-Blade $g $hex $void 10 22 29 3
        Draw-Hilt $g 5 27 10 22
    }
    Save-Canvas $canvas $path
}

# A six-sided shard standing on its point, lit from the upper left.
function New-CrystalIcon([string]$path, [string]$hex, [bool]$dark) {
    $canvas = New-Canvas
    $g = $canvas.Graphics
    $brush = New-Object System.Drawing.Drawing2D.GraphicsPath
    $brush.AddEllipse(1, 3, 30, 26)
    $halo = New-Object System.Drawing.Drawing2D.PathGradientBrush $brush
    $halo.CenterColor = Get-Rgb $(if ($dark) { 'c8b8ff' } else { $hex }) 110
    $halo.SurroundColors = @((Get-Rgb $hex 0))
    $g.FillEllipse($halo, 1, 3, 30, 26)
    $halo.Dispose(); $brush.Dispose()
    # Facets: left (bright), middle, right (shaded); points at the top and the bottom.
    $top = 16, 2; $bottom = 15, 30
    Fill-Polygon $g (Get-Rgb $hex 255 1.0 0.45) @(16, 2, 9, 9, 9, 22, 15, 30, 13, 22, 13, 9)
    Fill-Polygon $g (Get-Rgb $hex 255 1.0 0.12) @(16, 2, 13, 9, 13, 22, 15, 30, 19, 22, 19, 9)
    Fill-Polygon $g (Get-Rgb $hex 255 0.62) @(16, 2, 19, 9, 19, 22, 15, 30, 23, 21, 23, 10)
    Draw-Line $g (Get-Rgb $hex 255 0.35) 1 16 2 9 9
    Draw-Line $g (Get-Rgb $hex 255 0.35) 1 9 9 9 22
    Draw-Line $g (Get-Rgb $hex 255 0.35) 1 9 22 15 30
    Draw-Line $g (Get-Rgb $hex 255 0.35) 1 15 30 23 21
    Draw-Line $g (Get-Rgb $hex 255 0.35) 1 23 21 23 10
    Draw-Line $g (Get-Rgb $hex 255 0.35) 1 23 10 16 2
    Draw-Line $g ([System.Drawing.Color]::FromArgb(210, 255, 255, 255)) 1 11.5 10 11.5 19
    Save-Canvas $canvas $path
}

# A ring of steel round a disc of light, seen at an angle.
function New-LensIcon([string]$path, [string]$hex) {
    $canvas = New-Canvas
    $g = $canvas.Graphics
    $steel = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 92, 98, 110))
    $rim = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 168, 176, 190))
    $g.FillEllipse($steel, 3, 9, 26, 18)
    $g.FillEllipse($rim, 3, 6, 26, 18)
    $light = New-Object System.Drawing.SolidBrush (Get-Rgb $hex 255 1.0 0.1)
    $g.FillEllipse($light, 7, 9, 18, 12)
    $core = New-Object System.Drawing.SolidBrush (Get-Rgb $hex 255 1.0 0.7)
    $g.FillEllipse($core, 11, 11.5, 10, 6)
    $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 40, 44, 52)), 1
    $g.DrawEllipse($pen, 3, 6, 26, 18)
    $g.DrawEllipse($pen, 7, 9, 18, 12)
    $steel.Dispose(); $rim.Dispose(); $light.Dispose(); $core.Dispose(); $pen.Dispose()
    Save-Canvas $canvas $path
}

# The light side's holocron: a cube of light in a bronze lattice.
function New-CubeIcon([string]$path, [string]$hex) {
    $canvas = New-Canvas
    $g = $canvas.Graphics
    # Top, left and right faces of a cube seen from a corner.
    Fill-Polygon $g (Get-Rgb $hex 255 1.0 0.55) @(16, 3, 28, 9, 16, 15, 4, 9)
    Fill-Polygon $g (Get-Rgb $hex 255 1.0 0.15) @(4, 9, 16, 15, 16, 29, 4, 23)
    Fill-Polygon $g (Get-Rgb $hex 255 0.6) @(16, 15, 28, 9, 28, 23, 16, 29)
    $bronze = [System.Drawing.Color]::FromArgb(255, 122, 98, 58)
    foreach ($edge in @(
            @(16, 3, 28, 9), @(28, 9, 16, 15), @(16, 15, 4, 9), @(4, 9, 16, 3),
            @(4, 9, 4, 23), @(16, 15, 16, 29), @(28, 9, 28, 23), @(4, 23, 16, 29), @(16, 29, 28, 23))) {
        Draw-Line $g $bronze 1.6 $edge[0] $edge[1] $edge[2] $edge[3]
    }
    # A diamond on each face.
    $gold = [System.Drawing.Color]::FromArgb(255, 214, 184, 120)
    foreach ($diamond in @(
            @(10, 12.5, 7, 16, 10, 25.5, 13, 21.5), @(22, 12.5, 25, 16, 22, 25.5, 19, 21.5), @(16, 5.5, 22, 9, 16, 12.5, 10, 9))) {
        for ($i = 0; $i -lt 4; $i++) {
            $j = ($i + 1) % 4
            Draw-Line $g $gold 0.9 $diamond[2 * $i] $diamond[2 * $i + 1] $diamond[2 * $j] $diamond[2 * $j + 1]
        }
    }
    Save-Canvas $canvas $path
}

# The dark side's holocron: a pyramid of light banded with black iron.
function New-PyramidIcon([string]$path, [string]$hex) {
    $canvas = New-Canvas
    $g = $canvas.Graphics
    Fill-Polygon $g (Get-Rgb $hex 255 1.0 0.22) @(16, 2, 3, 26, 18, 30)
    Fill-Polygon $g (Get-Rgb $hex 255 0.55) @(16, 2, 18, 30, 29, 24)
    $iron = [System.Drawing.Color]::FromArgb(255, 28, 24, 30)
    foreach ($edge in @(@(16, 2, 3, 26), @(16, 2, 18, 30), @(16, 2, 29, 24), @(3, 26, 18, 30), @(18, 30, 29, 24))) {
        Draw-Line $g $iron 1.7 $edge[0] $edge[1] $edge[2] $edge[3]
    }
    foreach ($t in 0.4, 0.7) {
        $lx = 16 + (3 - 16) * $t; $ly = 2 + (26 - 2) * $t
        $mx = 16 + (18 - 16) * $t; $my = 2 + (30 - 2) * $t
        $rx = 16 + (29 - 16) * $t; $ry = 2 + (24 - 2) * $t
        Draw-Line $g $iron 1.1 $lx $ly $mx $my
        Draw-Line $g $iron 1.1 $mx $my $rx $ry
    }
    Draw-Line $g ([System.Drawing.Color]::FromArgb(200, 255, 220, 200)) 0.9 15 7 9.5 20
    Save-Canvas $canvas $path
}

# A blaster seen from the side, muzzle to the left: a pistol, or a rifle with a stock and scope.
function New-BlasterIcon([string]$path, [bool]$rifle) {
    $canvas = New-Canvas
    $g = $canvas.Graphics
    $dark = [System.Drawing.Color]::FromArgb(255, 44, 46, 52)
    $mid = [System.Drawing.Color]::FromArgb(255, 92, 96, 106)
    $light = [System.Drawing.Color]::FromArgb(255, 150, 156, 168)
    $grip = [System.Drawing.Color]::FromArgb(255, 70, 50, 36)
    if ($rifle) {
        Fill-Polygon $g $dark @(2, 13, 20, 12, 20, 17, 2, 16)             # barrel
        Fill-Polygon $g $mid @(10, 11, 24, 10, 25, 19, 10, 18)            # body
        Fill-Polygon $g $dark @(24, 12, 30, 13, 30, 21, 26, 21, 24, 18)   # stock
        Fill-Polygon $g $grip @(17, 18, 22, 18, 23, 26, 19, 26)           # grip
        Fill-Polygon $g $light @(11, 6, 21, 6, 21, 9, 11, 9)              # scope
        Draw-Line $g $dark 1.4 13 9 13 11
        Draw-Line $g $dark 1.4 19 9 19 11
        Draw-Line $g $light 1.0 3 13.6 10 13.2
        Fill-Polygon $g ([System.Drawing.Color]::FromArgb(255, 255, 90, 40)) @(1, 13.4, 2.6, 13.2, 2.6, 16, 1, 15.8)
    }
    else {
        Fill-Polygon $g $dark @(3, 11, 18, 10, 18, 15, 3, 14.5)           # barrel
        Fill-Polygon $g $mid @(13, 8, 26, 8, 27, 17, 13, 17)              # body
        Fill-Polygon $g $grip @(20, 16, 26, 16, 28, 27, 22, 27)           # grip
        Fill-Polygon $g $light @(15, 5.5, 23, 5.5, 23, 8, 15, 8)          # sight
        Draw-Line $g $dark 1.2 17 17 19 21
        Draw-Line $g $dark 1.2 19 21 22 20
        Draw-Line $g $light 1.0 4 11.8 13 11.2
        Fill-Polygon $g ([System.Drawing.Color]::FromArgb(255, 255, 90, 40)) @(2, 11.2, 3.6, 11, 3.6, 14.4, 2, 14.2)
    }
    Save-Canvas $canvas $path
}

# A blaster's power cell: a gunmetal case with a strip of light.
function New-PowerCellIcon([string]$path, [string]$hex) {
    $canvas = New-Canvas
    $g = $canvas.Graphics
    Fill-Polygon $g ([System.Drawing.Color]::FromArgb(255, 48, 50, 56)) @(8, 9, 24, 5, 26, 23, 10, 27)
    Fill-Polygon $g ([System.Drawing.Color]::FromArgb(255, 104, 108, 118)) @(8, 9, 24, 5, 24.6, 8, 8.6, 12)
    Fill-Polygon $g (Get-Rgb $hex 255 1.0 0.0) @(12, 15, 21, 12.8, 21.8, 18.6, 12.8, 20.8)
    Fill-Polygon $g (Get-Rgb $hex 255 1.0 0.6) @(13.4, 16.4, 20, 14.8, 20.3, 16.6, 13.7, 18.2)
    Fill-Polygon $g ([System.Drawing.Color]::FromArgb(255, 160, 166, 178)) @(13, 4.5, 19, 3, 19.4, 5.8, 13.4, 7.3)
    Save-Canvas $canvas $path
}

$crystals = [ordered]@{
    clear = 'aab6c4'; blue = '2666ff'; green = '33ff33'; yellow = 'fff226'; purple = 'b233ff'
    orange = 'ff800d'; red = 'ff261a'; white = 'ffffff'; void = '30283c'
}
$lenses = [ordered]@{ cracked = 'ff5a2a'; needle = '9fe8ff'; wide = 'ffd060'; shoto = '8cffb0' }

foreach ($id in $crystals.Keys) {
    New-CrystalIcon (Join-Path $Out "items\crystal_$id.png") $crystals[$id] ($id -eq 'void')
}
foreach ($id in $lenses.Keys) {
    New-LensIcon (Join-Path $Out "items\lens_$id.png") $lenses[$id]
}
New-CubeIcon (Join-Path $Out 'items\holocron_jedi.png') '5ab4ff'
New-PyramidIcon (Join-Path $Out 'items\holocron_sith.png') 'ff2418'
# Sabers of the crystals that had no icon yet.
foreach ($id in 'clear', 'white', 'void') {
    New-SaberIcon (Join-Path $Out "sabers\single_$id.png") $crystals[$id] $false ($id -eq 'void')
    New-SaberIcon (Join-Path $Out "sabers\staff_$id.png") $crystals[$id] $true ($id -eq 'void')
}
New-BlasterIcon (Join-Path $Out 'items\blaster_pistol.png') $false
New-BlasterIcon (Join-Path $Out 'items\blaster_rifle.png') $true
New-PowerCellIcon (Join-Path $Out 'items\power_cell.png') 'ff401a'
Write-Host "Icons written to $Out"
