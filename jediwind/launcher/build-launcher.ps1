<#
.SYNOPSIS
  Builds "Jediwind Launcher.exe", or the setup program (-Setup), with the C# compiler that ships with Windows.

.DESCRIPTION
  Draws the launcher's icon (a blade on a dark plate; shapes only), compiles
  JediwindLauncher.cs and puts the program in -Out. launcher.ini is written
  from launcher.ini.example only if -Out has none, so local edits are kept.
  With -Setup it compiles JediwindSetup.cs instead, which has no launcher.ini.
  Both share Terminal.cs, the look.

.EXAMPLE
  .\build-launcher.ps1 -Out C:\Games\Jediwind
#>
param(
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$Name = 'Jediwind Launcher', # the program's name, e.g. 'Jediwind Playtest'
    [switch]$Setup
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) { throw "C# compiler not found: $csc" }
New-Item -ItemType Directory -Force $Out | Out-Null
$obj = Join-Path ([IO.Path]::GetTempPath()) ("jwlauncher-" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $obj | Out-Null

# --- icon: PNG images inside an .ico ---------------------------------------
function New-IconPng([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.ScaleTransform($size / 64.0, $size / 64.0)
    $c = 12
    $plate = [System.Drawing.PointF[]]@(
        (New-Object System.Drawing.PointF (2 + $c), 2), (New-Object System.Drawing.PointF (62 - $c), 2),
        (New-Object System.Drawing.PointF 62, (2 + $c)), (New-Object System.Drawing.PointF 62, (62 - $c)),
        (New-Object System.Drawing.PointF (62 - $c), 62), (New-Object System.Drawing.PointF (2 + $c), 62),
        (New-Object System.Drawing.PointF 2, (62 - $c)), (New-Object System.Drawing.PointF 2, (2 + $c)))
    $fill = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(3, 9, 24))
    $g.FillPolygon($fill, $plate)
    $rim = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(107, 189, 255)), 3
    $g.DrawPolygon($rim, $plate)
    # The blade: a wide soft glow, a bright core, then the hilt.
    foreach ($layer in @(@(11, 70, 60, 150, 255), @(7, 150, 110, 190, 255), @(3.2, 255, 235, 248, 255))) {
        $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb($layer[1], $layer[2], $layer[3], $layer[4])), $layer[0]
        $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
        $g.DrawLine($pen, 27, 37, 49, 15)
        $pen.Dispose()
    }
    $hilt = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(205, 205, 212)), 5.5
    $g.DrawLine($hilt, 14, 50, 25, 39)
    $band = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(107, 189, 255)), 6.5
    $g.DrawLine($band, 22.5, 41.5, 24.5, 39.5)
    $g.Dispose()
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    , $ms.ToArray()
}
$sizes = 16, 24, 32, 48, 64, 256
$images = foreach ($s in $sizes) { , (New-IconPng $s) }
$ico = Join-Path $obj 'launcher.ico'
$w = New-Object System.IO.BinaryWriter ([System.IO.File]::Create($ico))
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $dim = [byte]($sizes[$i] % 256)     # 256 is stored as 0
    $w.Write($dim); $w.Write($dim); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([uint16]1); $w.Write([uint16]32)
    $w.Write([uint32]$images[$i].Length); $w.Write([uint32]$offset)
    $offset += $images[$i].Length
}
foreach ($img in $images) { $w.Write([byte[]]$img) }
$w.Close()

# --- compile ----------------------------------------------------------------
$exe = Join-Path $Out "$Name.exe"
# Runs as whoever starts it (Windows guesses from a name like "Setup" otherwise).
$manifest = Join-Path $obj 'app.manifest'
[IO.File]::WriteAllText($manifest, @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <assemblyIdentity version="1.0.0.0" name="Jediwind"/>
  <trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges>
    <requestedExecutionLevel level="asInvoker" uiAccess="false"/>
  </requestedPrivileges></security></trustInfo>
  <compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application>
    <supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/>
  </application></compatibility>
</assembly>
'@)
$main = if ($Setup) { 'JediwindSetup.cs' } else { 'JediwindLauncher.cs' }
& $csc /nologo /target:winexe /optimize+ /platform:anycpu "/win32icon:$ico" "/win32manifest:$manifest" "/out:$exe" `
    /r:System.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll (Join-Path $PSScriptRoot 'Terminal.cs') (Join-Path $PSScriptRoot $main)
if ($LASTEXITCODE -ne 0) { throw "csc failed ($LASTEXITCODE)" }

if ($Setup) { Remove-Item -Recurse -Force $obj; Get-Item $exe | Select-Object Name, Length, LastWriteTime; return }
$ini = Join-Path $Out 'launcher.ini'
if (-not (Test-Path $ini)) { Copy-Item (Join-Path $PSScriptRoot 'launcher.ini.example') $ini }
Remove-Item -Recurse -Force $obj
Get-Item $exe, $ini | Select-Object Name, Length, LastWriteTime
