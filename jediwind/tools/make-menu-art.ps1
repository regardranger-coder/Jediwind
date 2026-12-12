<#
.SYNOPSIS
  Draws the main menu's artwork (Jediwind's own design) with ImageMagick 7:
  a terminal's display in the interface theme's blue, under scan lines.

.DESCRIPTION
  Everything is drawn from shapes, gradients, noise and system fonts; no image
  of any game is read. The layout is 1920x1080 and has to match the
  measurements in apps/openmw/mwgui/mainmenu.cpp (the button plates and the
  character's place).

  Output, in files/data/textures/jediwind:
    menu_backdrop.png   smoke, the frame, the wordmark and the five plates
    menu_fog.png        the smoke drawn over the character's legs
    menu_focus.png      a plate under the mouse or with the key focus
    menu_clear.png      a plate at rest (nothing: the backdrop shows it)
#>
param([string]$Out = (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'files\data\textures\jediwind'))
$ErrorActionPreference = 'Stop'
$tmp = Join-Path ([IO.Path]::GetTempPath()) ("jwmenu-" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $tmp, $Out | Out-Null
function M { & magick @args; if ($LASTEXITCODE -ne 0) { throw "magick failed: $args" } }

# A rectangle with its corners cut at 45 degrees, as the interface theme's frames have.
function Cut([int]$x0, [int]$y0, [int]$x1, [int]$y1, [int]$c) {
    "polygon $($x0+$c),$y0 $($x1-$c),$y0 $x1,$($y0+$c) $x1,$($y1-$c) $($x1-$c),$y1 $($x0+$c),$y1 $x0,$($y1-$c) $x0,$($y0+$c)"
}

$W = 1920; $H = 1080
$plateX0 = 850; $plateX1 = 1480; $plateH = 48; $plateStep = 55; $plateY = 502
$captions = 'NEW GAME', 'LOAD GAME', 'MOVIES', 'OPTIONS', 'QUIT'

# --- smoke -------------------------------------------------------------------
M -size 480x270 -seed 11 plasma:fractal -colorspace Gray -blur 0x7 -resize "${W}x${H}!" -auto-level `
    +level '0%,34%' "$tmp\smoke.png"
M -size "${W}x${H}" radial-gradient:white-black -sigmoidal-contrast 3x40% "$tmp\vignette.png"
M "$tmp\smoke.png" "$tmp\vignette.png" -compose Multiply -composite `
    -fill '#8a93b0' -tint 60 -modulate '100,40' "$tmp\base.png"
# Thicker smoke along the floor, where the character stands.
M -size 480x270 -seed 29 plasma:fractal -colorspace Gray -blur 0x9 -resize "${W}x${H}!" -auto-level `
    '(' -size "${W}x${H}" gradient:black-white -sigmoidal-contrast 7x72% ')' -compose Multiply -composite `
    +level '0%,32%' "$tmp\floor.png"
M "$tmp\base.png" "$tmp\floor.png" -compose Screen -composite "$tmp\base.png"

# --- frame -------------------------------------------------------------------
$frame = Cut 700 150 1640 812 64
$inner = Cut 714 164 1626 798 56
$well = Cut 822 486 1508 786 34
M -size "${W}x${H}" xc:none -fill '#000000c0' -draw $frame -blur 0x26 "$tmp\shadow.png"
M -size "${W}x${H}" xc:none -fill '#060a17' -stroke '#2f6fd0' -strokewidth 3 -draw $frame `
    -fill none -stroke '#7fc0ffa0' -strokewidth 1.5 -draw $inner "$tmp\frame.png"
# A cold light behind the wordmark and a darker well for the plates.
M -size "${W}x${H}" xc:none -fill '#2450a8' -draw 'ellipse 1170,320 300,90 0,360' -channel RGBA -blur 0x60 +channel `
    '(' -size "${W}x${H}" xc:none -fill white -draw $inner ')' -compose DstIn -composite "$tmp\light.png"
M -size "${W}x${H}" xc:none -fill '#02040c' -stroke '#27477c' -strokewidth 2 -draw $well "$tmp\well.png"
# Bronze ticks on the frame's long sides.
$ticks = foreach ($x in 860, 1000, 1340, 1480) { "rectangle $x,146 $($x+34),154 rectangle $x,808 $($x+34),816" }
M -size "${W}x${H}" xc:none -fill '#e6f4ff' -draw ($ticks -join ' ') "$tmp\ticks.png"

# --- wordmark ----------------------------------------------------------------
M -size "${W}x${H}" xc:black -font Bahnschrift -pointsize 150 -kerning 22 -fill white `
    -gravity North -annotate +210+222 'JEDIWIND' "$tmp\wordmask.png"
M -size "${W}x${H}" xc:none '(' -size "${W}x170" gradient:'#ffffff-#5aa8ff' ')' -geometry +0+232 -composite `
    '(' -size "${W}x60" gradient:'#5aa8ff-#bfe0ff' ')' -geometry +0+340 -composite `
    "$tmp\wordmask.png" -compose CopyOpacity -composite "$tmp\word.png"
M "$tmp\wordmask.png" -morphology Dilate Disk:3 -blur 0x2 -alpha copy -fill '#020814' -colorize 100 "$tmp\wordedge.png"
M "$tmp\wordmask.png" -blur 0x18 -alpha copy -fill '#3a8cff' -colorize 100 -channel A -evaluate Multiply 0.35 +channel `
    "$tmp\wordglow.png"
# The rule under the wordmark: two tapering lines and a diamond.
M -size "${W}x${H}" xc:none -fill '#7fc0ff' `
    -draw 'polygon 860,428 1140,425 1140,431' -draw 'polygon 1480,428 1200,425 1200,431' `
    -draw 'polygon 1170,414 1186,428 1170,442 1154,428' `
    -fill '#060a17' -draw 'polygon 1170,421 1178,428 1170,435 1162,428' "$tmp\rule.png"

# --- plates ------------------------------------------------------------------
$plates = @(); $edges = @()
for ($i = 0; $i -lt 5; $i++) {
    $y = $plateY + $i * $plateStep
    $plates += Cut $plateX0 $y $plateX1 ($y + $plateH) 14
    $edges += "line $($plateX0+16),$($y+2) $($plateX1-16),$($y+2)"
}
M -size "${W}x${H}" xc:black -fill white -draw ($plates -join ' ') "$tmp\platemask.png"
M -size "${W}x${plateStep}" gradient:'#0f4c86-#08294f' -write mpr:tile +delete -size "${W}x${H}" tile:mpr:tile `
    -roll "+0+$plateY" "$tmp\platefill.png"
M "$tmp\platefill.png" "$tmp\platemask.png" -compose CopyOpacity -composite `
    -stroke '#3d83c880' -strokewidth 1 -draw ($edges -join ' ') "$tmp\plates.png"
$text = @('-size', "${W}x${H}", 'xc:none', '-font', 'Bahnschrift', '-pointsize', '25', '-kerning', '4', '-fill', '#86c8ff')
for ($i = 0; $i -lt 5; $i++) {
    $text += '-gravity', 'North', '-annotate', "+$([int](($plateX0 + $plateX1) / 2 - $W / 2))+$($plateY + $i * $plateStep + 10)", $captions[$i]
}
M @text "$tmp\captions.png"

# Scan lines: every third row darker, as on the game's windows.
M -size "${W}x${H}" pattern:horizontal3 +level '76%,100%' "$tmp\scan.png"
M "$tmp\base.png" "$tmp\shadow.png" -composite "$tmp\frame.png" -composite "$tmp\light.png" -compose Screen -composite `
    -compose Over "$tmp\well.png" -composite "$tmp\ticks.png" -composite "$tmp\wordglow.png" -composite `
    "$tmp\wordedge.png" -composite "$tmp\word.png" -composite "$tmp\rule.png" -composite `
    "$tmp\plates.png" -composite "$tmp\captions.png" -composite "$tmp\scan.png" -compose Multiply -composite -alpha off -strip -define png:compression-level=9 `
    "$Out\menu_backdrop.png"

# --- fog over the character's legs: 1100x420, drawn at (40, 600) 1100x480 --------------------
M -size 275x105 -seed 43 plasma:fractal -colorspace Gray -blur 0x5 -resize '1100x420!' -auto-level `
    '(' -size 1100x420 gradient:black-white -sigmoidal-contrast 5x45% ')' -compose Multiply -composite `
    '(' -size 420x1100 gradient:black-white -rotate 90 -function Polynomial '-4,4,0' ')' -compose Multiply -composite `
    -level '0%,42%' "$tmp\fogalpha.png"
M -size 1100x420 xc:'#34373f' "$tmp\fogalpha.png" -compose CopyOpacity -composite -strip "PNG32:$Out\menu_fog.png"

# --- a plate with the focus --------------------------------------------------
$pw = $plateX1 - $plateX0
$shape = Cut 1 1 ($pw - 2) ($plateH - 2) 13
M -size "${pw}x${plateH}" xc:none -fill '#5fb4ff38' -stroke '#bfe4ffd0' -strokewidth 2 -draw $shape `
    -stroke none -fill '#ffffffe0' -draw "polygon 3,15 15,3 15,$($plateH-4) 3,$($plateH-16)" `
    -draw "polygon $($pw-4),15 $($pw-16),3 $($pw-16),$($plateH-4) $($pw-4),$($plateH-16)" -strip "PNG32:$Out\menu_focus.png"
M -size 8x8 xc:none -strip "PNG32:$Out\menu_clear.png"

Remove-Item -Recurse -Force $tmp
Get-ChildItem $Out -Filter 'menu_*.png' | Select-Object Name, Length
