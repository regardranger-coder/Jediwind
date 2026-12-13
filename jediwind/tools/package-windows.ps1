<#
.SYNOPSIS
  Assembles a Jediwind release for Windows from a build made by build-windows.ps1.

.DESCRIPTION
  Produces, in -Out:
    Jediwind-Alpha v<version>\        the release folder (also zipped)
    Jediwind-Alpha v<version>.zip     what players download, the source in it
    SHA256SUMS.txt
  The release holds "Jediwind Setup.exe", the game client and launcher, OpenMW's
  Morrowind.ini importer, the libraries they use (with their licences), the
  Visual C++ runtime, the starter-kit and saber-duels mods, and the
  corresponding source. Uncommitted changes go into the source archive too
  (nothing is committed for it), and version.txt says that there were some. It holds no file of Morrowind, Jedi
  Academy or any mod: the installer points the game at the player's own
  installations.

.EXAMPLE
  .\jediwind\tools\package-windows.ps1 -Build D:\jw-build -Deps D:\openmw-deps\vcpkg -Out D:\jw-release
#>
param(
    [Parameter(Mandatory = $true)][string]$Build,
    [Parameter(Mandatory = $true)][string]$Deps,
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$Version = '0.4.0'
)
$ErrorActionPreference = 'Stop'
$Source = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$Release = Join-Path $Source 'jediwind\release'

foreach ($exe in 'openmw.exe', 'openmw-iniimporter.exe') {
    if (-not (Test-Path -LiteralPath (Join-Path $Build $exe))) { throw "$exe is missing from ${Build}: build it first (build-windows.ps1 builds both)." }
}
$commit = (git -C $Source rev-parse --short HEAD).Trim()
$tree = 'HEAD'
if (git -C $Source status --porcelain) {
    # The files as they are now, through an index of its own: the repository's is left alone.
    $commit += ' with changes'
    $index = Join-Path ([IO.Path]::GetTempPath()) ("jwindex-" + [Guid]::NewGuid().ToString('N'))
    $env:GIT_INDEX_FILE = $index
    try {
        git -C $Source read-tree HEAD
        git -C $Source -c core.safecrlf=false add -A
        $tree = (git -C $Source write-tree).Trim()
        if ($LASTEXITCODE -ne 0) { throw 'git write-tree failed.' }
    } finally {
        Remove-Item Env:GIT_INDEX_FILE
        Remove-Item -LiteralPath $index -Force -ErrorAction SilentlyContinue
    }
}

$name = "Jediwind-Alpha v$Version"
$stage = Join-Path $Out $name
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
$game = Join-Path $stage 'game'
New-Item -ItemType Directory -Force -Path $game, (Join-Path $stage 'source'), (Join-Path $game 'licenses') | Out-Null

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
Copy-Tree (Join-Path $Source 'jediwind\playtest\mod') (Join-Path $game 'mods\jediwind-duels')
Write-Crlf (Join-Path $Release 'launcher.ini') (Join-Path $game 'launcher.ini')
$build = Join-Path $Source 'jediwind\launcher\build-launcher.ps1'
& $build -Out $game -Name 'Jediwind' | Out-Null
& $build -Out $stage -Name 'Jediwind Setup' -Setup | Out-Null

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

# The player's README (beside setup, and installed with the game) and the version (setup reads the first line).
foreach ($to in $stage, $game) { Write-Crlf (Join-Path $Release 'README.txt') (Join-Path $to 'README.txt') }
Set-Content -LiteralPath (Join-Path $game 'version.txt') -Value $name, "Commit $commit, OpenMW 0.51.0" -Encoding ascii

# The corresponding source, as the GPL asks.
git -C $Source archive --format=zip --prefix="Jediwind-$Version-source/" -o (Join-Path $stage "source\Jediwind-$Version-source.zip") $tree
if ($LASTEXITCODE -ne 0) { throw 'git archive failed.' }

# Nothing of the games or of mods may ship.
$forbidden = Get-ChildItem -LiteralPath $stage -Recurse -File |
    Where-Object { $_.Extension -in '.pk3', '.esm', '.esp', '.bsa', '.gla', '.glm' }
if ($forbidden) { throw "Game or mod files found in the release: $($forbidden.FullName -join ', ')" }

# Nor anything of the computer it was made on.
$personal = Get-ChildItem -LiteralPath $stage -Recurse -File -Include *.cfg, *.ini, *.txt, *.lua, *.omwscripts |
    Select-String -SimpleMatch -Pattern $env:USERPROFILE, "\$env:USERNAME\" -List
if ($personal) { throw "This computer's paths found in the release: $($personal.Path -join ', ')" }

# The archive and its checksum.
$zip = Join-Path $Out "$name.zip"
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
$sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (Test-Path -LiteralPath $sevenZip) {
    & $sevenZip a -tzip -mx=7 $zip $stage | Out-Null
    if ($LASTEXITCODE -ne 0) { throw '7-Zip failed.' }
} else {
    Compress-Archive -Path $stage -DestinationPath $zip
}
Set-Content -LiteralPath (Join-Path $Out 'SHA256SUMS.txt') -Value "$((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLower())  $name.zip" -Encoding ascii
Get-Item -LiteralPath $zip | Select-Object Name, @{ n = 'MB'; e = { [math]::Round($_.Length / 1MB, 1) } }
