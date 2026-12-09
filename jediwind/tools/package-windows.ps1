<#
.SYNOPSIS
  Assembles a Jediwind release for Windows from a build made by build-windows.ps1.

.DESCRIPTION
  Produces, in -Out:
    Jediwind-<version>-win64\         the release folder (also zipped)
    Jediwind-<version>-win64.zip      what players download
    Jediwind-<version>-source.zip     the corresponding source (git archive of HEAD)
    SHA256SUMS.txt
  The release holds the game client, OpenMW's Morrowind.ini importer, the
  libraries they use (with their licences), the Visual C++ runtime, the
  starter-kit mod and the installer. It holds no file of Morrowind, Jedi
  Academy or any mod: the installer points the game at the player's own
  installations.

.EXAMPLE
  .\jediwind\tools\package-windows.ps1 -Build D:\jw-build -Deps D:\openmw-deps\vcpkg -Out D:\jw-release
#>
param(
    [Parameter(Mandatory = $true)][string]$Build,
    [Parameter(Mandatory = $true)][string]$Deps,
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$Version = '0.1.0-alpha',
    [switch]$AllowDirty
)
$ErrorActionPreference = 'Stop'
$Source = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$Release = Join-Path $Source 'jediwind\release'

foreach ($exe in 'openmw.exe', 'openmw-iniimporter.exe') {
    if (-not (Test-Path -LiteralPath (Join-Path $Build $exe))) { throw "$exe is missing from ${Build}: build it first (build-windows.ps1 builds both)." }
}
$dirty = git -C $Source status --porcelain
if ($dirty -and -not $AllowDirty) { throw 'The source tree has uncommitted changes; the source archive would not match. Commit first, or pass -AllowDirty.' }
$commit = (git -C $Source rev-parse --short HEAD).Trim()

$name = "Jediwind-$Version-win64"
$stage = Join-Path $Out $name
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
$game = Join-Path $stage 'game'
New-Item -ItemType Directory -Force -Path $game, (Join-Path $stage 'setup'), (Join-Path $game 'licenses') | Out-Null

function Copy-Tree([string]$from, [string]$to) {
    $null = robocopy $from $to /E /NFL /NDL /NJH /NJS /NP /R:1 /W:1 /XF *.pdb *.ilk
    if ($LASTEXITCODE -ge 8) { throw "Copying $from failed (robocopy code $LASTEXITCODE)." }
}
function Write-Crlf([string]$from, [string]$to) {
    $text = [IO.File]::ReadAllText($from) -replace "`r?`n", "`r`n"
    [IO.File]::WriteAllText($to, $text, (New-Object Text.UTF8Encoding $false))
}

# The game.
foreach ($file in 'openmw.exe', 'openmw-iniimporter.exe', 'defaults.bin', 'gamecontrollerdb.txt', 'openmw.cfg') {
    Copy-Item -LiteralPath (Join-Path $Build $file) -Destination $game
}
Get-ChildItem -LiteralPath $Build -Filter *.dll | Copy-Item -Destination $game
Get-ChildItem -LiteralPath $Build -Directory -Filter 'osgPlugins-*' | ForEach-Object { Copy-Tree $_.FullName (Join-Path $game $_.Name) }
Copy-Tree (Join-Path $Build 'resources') (Join-Path $game 'resources')
Copy-Tree (Join-Path $Release 'mods') (Join-Path $game 'mods')

# The Visual C++ runtime, deployed next to the game as Microsoft permits.
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$crt = Get-ChildItem -Path (Join-Path $vs 'VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT') -Directory | Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { throw 'The Visual C++ runtime (VC\Redist\MSVC\...\x64\Microsoft.VC*.CRT) was not found.' }
Get-ChildItem -LiteralPath $crt.FullName -Filter *.dll | Copy-Item -Destination $game

# Licences: Jediwind and OpenMW, then every library from the dependency bundle.
Copy-Item -LiteralPath (Join-Path $Source 'LICENSE') -Destination (Join-Path $stage 'LICENSE.txt')
Copy-Item -LiteralPath (Join-Path $Source 'LICENSE') -Destination (Join-Path $game 'licenses\Jediwind-and-OpenMW-GPL-3.0.txt')
Copy-Item -LiteralPath (Join-Path $Source 'AUTHORS.md') -Destination (Join-Path $game 'licenses\OpenMW-AUTHORS.md')
$share = Join-Path $Deps 'installed\x64-windows\share'
foreach ($package in Get-ChildItem -LiteralPath $share -Directory) {
    $copyright = Join-Path $package.FullName 'copyright'
    if (Test-Path -LiteralPath $copyright) {
        Copy-Item -LiteralPath $copyright -Destination (Join-Path $game "licenses\$($package.Name).txt")
    }
}

# The installer and the player's README.
Write-Crlf (Join-Path $Release 'Install Jediwind.cmd') (Join-Path $stage 'Install Jediwind.cmd')
Write-Crlf (Join-Path $Release 'README.txt') (Join-Path $stage 'README.txt')
Write-Crlf (Join-Path $Release 'setup\Uninstall Jediwind.cmd') (Join-Path $stage 'setup\Uninstall Jediwind.cmd')
foreach ($script in 'install.ps1', 'uninstall.ps1') {
    Write-Crlf (Join-Path $Release "setup\$script") (Join-Path $stage "setup\$script")
}
Set-Content -LiteralPath (Join-Path $game 'version.txt') -Value "Jediwind $Version (commit $commit), OpenMW 0.51.0" -Encoding ascii

# Nothing of the games or of mods may ship.
$forbidden = Get-ChildItem -LiteralPath $stage -Recurse -File |
    Where-Object { $_.Extension -in '.pk3', '.esm', '.esp', '.bsa', '.gla', '.glm' }
if ($forbidden) { throw "Game or mod files found in the release: $($forbidden.FullName -join ', ')" }

# Archives and checksums.
$zip = Join-Path $Out "$name.zip"
$sourceZip = Join-Path $Out "Jediwind-$Version-source.zip"
foreach ($file in $zip, $sourceZip) { if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file -Force } }
$sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (Test-Path -LiteralPath $sevenZip) {
    & $sevenZip a -tzip -mx=7 $zip $stage | Out-Null
    if ($LASTEXITCODE -ne 0) { throw '7-Zip failed.' }
} else {
    Compress-Archive -Path $stage -DestinationPath $zip
}
git -C $Source archive --format=zip --prefix="Jediwind-$Version-source/" -o $sourceZip HEAD
if ($LASTEXITCODE -ne 0) { throw 'git archive failed.' }
$sums = foreach ($file in $zip, $sourceZip) {
    "$((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLower())  $(Split-Path -Leaf $file)"
}
Set-Content -LiteralPath (Join-Path $Out 'SHA256SUMS.txt') -Value $sums -Encoding ascii
Get-Item $zip, $sourceZip | Select-Object Name, @{ n = 'MB'; e = { [math]::Round($_.Length / 1MB, 1) } }
