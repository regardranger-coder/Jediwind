<#
.SYNOPSIS
  Makes a playtest folder for this computer: a frozen copy of a build, the
  launcher as "Jediwind Playtest.exe", the test menu mod and profiles of its own.

.DESCRIPTION
  The profiles are copied from existing ones (-Profile, -StarwindProfile: folders
  that hold openmw.cfg), so they use the same games and mods from where they are,
  but keep their own saves, settings and logs. Not for distribution: see
  package-windows.ps1 for releases.

  Run again on the same folder to update the game; profiles already there
  (saves and settings) are kept.

.EXAMPLE
  .\make-playtest.ps1 -Build J:\b -Out C:\Games\Jediwind\Jediwind-Playtest-0.3 -Profile C:\Games\Jediwind\morrowind-starwind\cfg
#>
param(
    [Parameter(Mandatory = $true)][string]$Build,
    [Parameter(Mandatory = $true)][string]$Out,
    [Parameter(Mandatory = $true)][string]$Profile,
    [string]$StarwindProfile = ''
)
$ErrorActionPreference = 'Stop'
$jediwind = Split-Path -Parent $PSScriptRoot
$utf8 = New-Object Text.UTF8Encoding $false
if (-not (Test-Path -LiteralPath (Join-Path $Build 'openmw.exe'))) { throw "openmw.exe is missing from $Build" }
$game = Join-Path $Out 'game'
$mod = Join-Path $Out 'mod'
New-Item -ItemType Directory -Force $game | Out-Null

function Copy-Tree([string]$from, [string]$to) {
    $null = robocopy $from $to /MIR /NFL /NDL /NJH /NJS /NP /R:1 /W:1
    if ($LASTEXITCODE -ge 8) { throw "Copying $from failed (robocopy code $LASTEXITCODE)." }
}
foreach ($file in 'openmw.exe', 'defaults.bin', 'gamecontrollerdb.txt', 'openmw.cfg') {
    Copy-Item -LiteralPath (Join-Path $Build $file) -Destination $game
}
Get-ChildItem -LiteralPath $Build -Filter *.dll | Copy-Item -Destination $game
Get-ChildItem -LiteralPath $Build -Directory -Filter 'osgPlugins-*' | ForEach-Object { Copy-Tree $_.FullName (Join-Path $game $_.Name) }
Copy-Tree (Join-Path $Build 'resources') (Join-Path $game 'resources')
Copy-Tree (Join-Path $jediwind 'playtest\mod') $mod

function New-Profile([string]$from, [string]$name) {
    $cfg = Join-Path $Out "$name\cfg"
    $data = Join-Path $Out "$name\data"
    if (Test-Path -LiteralPath (Join-Path $cfg 'openmw.cfg')) { return }
    New-Item -ItemType Directory -Force $cfg, $data | Out-Null
    $lines = [IO.File]::ReadAllLines((Join-Path $from 'openmw.cfg')) | ForEach-Object {
        if ($_ -match '^user-data=') { "user-data=`"$data`"" }
        elseif ($_ -match '^data=.*[\\/]jwplay"?$') { "data=`"$mod`"" }
        else { $_ }
    }
    if (-not ($lines -match '^user-data=')) { $lines += "user-data=`"$data`"" }
    if (-not ($lines -contains 'content=jwplay.omwscripts')) { $lines += "data=`"$mod`"", 'content=jwplay.omwscripts' }
    [IO.File]::WriteAllLines((Join-Path $cfg 'openmw.cfg'), [string[]]$lines, $utf8)
    foreach ($file in 'settings.cfg', 'input_v3.xml', 'player_storage.bin', 'shaders.yaml') {
        $source = Join-Path $from $file
        if (Test-Path -LiteralPath $source) { Copy-Item -LiteralPath $source -Destination $cfg }
    }
}
New-Profile $Profile 'profile'
if ($StarwindProfile) { New-Profile $StarwindProfile 'profile-starwind' }

$ini = @'
# Jediwind playtest launcher. See launcher.ini.example in the source for the format.
[launcher]
exe=game\openmw.exe
close_on_launch=1

[button1]
title=Saber Duels
subtitle=The arena: trained, saber in hand, pick an opponent
config=profile\cfg
args=--skip-menu --start "Vivec, Arena Pit"

[button2]
title=Jediwind
subtitle=Morrowind with every Jediwind feature: new character or save
feature=Lightsabers: styles, parries, locks, two sabers, House sabers
feature=Saber modification: crystals, lenses, colours (Saber tab)
feature=Blasters: eleven Jedi Academy guns in first person, gunners to fight
feature=Sith and light side Wind knights: road encounters and lairs
feature=Force powers, light and dark side, holocrons, training
feature=New classes Force User and Duelist; birthsign The Balance
feature=Acrobatics, kicks, ragdolls, kill cams, RPG or Duel Mode
feature=Dismemberment: a saber cuts a body where the blade went through
feature=Cinematic shaders (F2): anamorphic flare, depth of field, grade
feature=Test menu: Shift+F10
config=profile\cfg
'@
# (A Starwind profile made by an earlier run keeps its plate.)
if ($StarwindProfile -or (Test-Path -LiteralPath (Join-Path $Out 'profile-starwind\cfg\openmw.cfg'))) {
    $ini += "`r`n`r`n[button3]`r`ntitle=Starwind`r`nsubtitle=The Starwind total conversion`r`nconfig=profile-starwind\cfg`r`n"
}
[IO.File]::WriteAllText((Join-Path $Out 'launcher.ini'), ($ini -replace "`r?`n", "`r`n"), $utf8)
& (Join-Path $jediwind 'launcher\build-launcher.ps1') -Out $Out -Name 'Jediwind Playtest' | Out-Null
$readme = [IO.File]::ReadAllText((Join-Path $jediwind 'playtest\README.txt')) -replace "`r?`n", "`r`n"
$commit = (git -C $jediwind log -1 --format='%h %s').Trim()
[IO.File]::WriteAllText((Join-Path $Out 'README.txt'), "$readme`r`nMade $(Get-Date -Format 'yyyy-MM-dd HH:mm') on commit $commit`r`n", $utf8)
Get-ChildItem -LiteralPath $Out | Select-Object Name, Length
