<#
.SYNOPSIS
  Builds the logo film's renderer and makes the film (files/data/video/jediwind_logo.mp4).

.DESCRIPTION
  LogoFilm.cs draws every frame and makes the sound (the ignition and shut-off are the files given with -IgniteSound and -OffSound; the rest is synthesized); FFmpeg (a build with
  libx264 and aac, given with -Ffmpeg) encodes them. The renderer is compiled
  with the C# compiler that comes with Windows.

  -Stills 0.5,1.2,3  writes single frames (PNG) to -StillsTo instead, for checking.
#>
param(
    [string]$Ffmpeg,
    # The saber's ignition and shut-off sounds (any format FFmpeg reads). They are
    # not kept in the repository: give your own. Without them those moments are silent.
    [string]$IgniteSound,
    [string]$OffSound,
    # The blade's hum, a loop, played while the blade is held (optional).
    [string]$HumSound,
    [string]$Out = (Join-Path (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))) 'files\data\video\jediwind_logo.mp4'),
    [double[]]$Stills,
    [string]$StillsTo = (Join-Path ([IO.Path]::GetTempPath()) 'jediwind-logo-film'),
    [string]$Crf = '18'
)
$ErrorActionPreference = 'Stop'
$work = Join-Path ([IO.Path]::GetTempPath()) 'jediwind-logo-film'
New-Item -ItemType Directory -Force $work, $StillsTo, (Split-Path -Parent $Out) | Out-Null
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$exe = Join-Path $work 'LogoFilm.exe'
& $csc /nologo /optimize+ /platform:x64 /target:exe "/out:$exe" /r:System.Drawing.dll (Join-Path $PSScriptRoot 'LogoFilm.cs')
if ($LASTEXITCODE -ne 0) { throw 'The renderer did not compile.' }
$backdrop = Join-Path (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))) 'files\data\textures\jediwind\menu_backdrop.png'

if ($Stills) {
    $stillArgs = foreach ($t in $Stills) { '--still'; $t.ToString([Globalization.CultureInfo]::InvariantCulture); (Join-Path $StillsTo ("still-{0:00.00}.png" -f $t)) }
    & $exe --backdrop $backdrop @stillArgs
    if ($LASTEXITCODE -ne 0) { throw 'The renderer failed.' }
    Get-ChildItem $StillsTo -Filter 'still-*.png' | Select-Object Name, Length
    return
}
if (-not $Ffmpeg -or -not (Test-Path $Ffmpeg)) { throw 'Give FFmpeg with -Ffmpeg <path to ffmpeg.exe>.' }
$wav = Join-Path $work 'film.wav'
$sounds = @()
if ($IgniteSound -and $OffSound) {
    $on = Join-Path $work 'ignite.wav'; $off = Join-Path $work 'off.wav'
    & $Ffmpeg -hide_banner -loglevel error -y -i $IgniteSound -vn -ac 2 -ar 48000 -c:a pcm_s16le $on
    & $Ffmpeg -hide_banner -loglevel error -y -i $OffSound -vn -ac 2 -ar 48000 -c:a pcm_s16le $off
    $sounds = '--sounds', $on, $off
}
if ($HumSound) {
    $humWav = Join-Path $work 'hum.wav'
    & $Ffmpeg -hide_banner -loglevel error -y -i $HumSound -vn -ac 2 -ar 48000 -c:a pcm_s16le $humWav
    $sounds += '--hum', $humWav
}
& $exe @sounds --wav $wav
& $exe --backdrop $backdrop --crf $Crf --encode $Ffmpeg $wav $Out
if ($LASTEXITCODE -ne 0) { throw 'Encoding failed.' }
Get-Item $Out | Select-Object Name, Length
