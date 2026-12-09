<#
.SYNOPSIS
  Reproducible Windows x64 build of the Jediwind OpenMW client.

.DESCRIPTION
  Uses OpenMW's official prebuilt vcpkg dependency bundle (the same one
  CI/before_script.msvc.sh uses) and builds with Ninja + MSVC.
  Qt-based tools (launcher, wizard, OpenMW-CS) are disabled because Jediwind
  does not need them; the game client, the Morrowind.ini importer (used by the
  installer), components and their tests are built.

  Nothing in this script knows where Morrowind or Jedi Academy are installed.

.PARAMETER Deps
  Directory holding the extracted bundle "vcpkg-x64-windows-2022-<tag>".
  Download: see CI/before_script.msvc.sh (DEPS_BASE_URL / VCPKG_TAG) and verify
  the SHA-512 listed in the manifest before extracting.

.EXAMPLE
  .\jediwind\tools\build-windows.ps1 -Deps D:\openmw-deps\vcpkg -Build D:\jw-build
#>
param(
    [Parameter(Mandatory = $true)][string]$Deps,
    [string]$Build = (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'build'),
    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')][string]$Config = 'RelWithDebInfo',
    [switch]$ConfigureOnly,
    [string[]]$Targets = @()
)
$ErrorActionPreference = 'Stop'
$Source = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'No Visual Studio installation with the x64 C++ toolset was found.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'

$triplet = Join-Path $Deps 'installed\x64-windows'
$cmakeArgs = @(
    '-S', $Source, '-B', $Build, '-G', 'Ninja',
    "-DCMAKE_BUILD_TYPE=$Config",
    "-DCMAKE_TOOLCHAIN_FILE=$Deps\scripts\buildsystems\vcpkg.cmake",
    "-DLuaJit_INCLUDE_DIR=$triplet\include\luajit",
    "-DLuaJit_LIBRARY=$triplet\lib\lua51.lib",
    '-DOPENMW_USE_SYSTEM_SQLITE3=OFF', '-DOPENMW_USE_SYSTEM_YAML_CPP=OFF',
    '-DBUILD_LAUNCHER=OFF', '-DBUILD_WIZARD=OFF', '-DBUILD_OPENCS=OFF',
    '-DBUILD_MWINIIMPORTER=ON', '-DBUILD_ESSIMPORTER=OFF',
    '-DBUILD_NAVMESHTOOL=OFF', '-DBUILD_BULLETOBJECTTOOL=OFF',
    '-DBUILD_COMPONENTS_TESTS=ON', '-DBUILD_OPENMW_TESTS=ON'
) | ForEach-Object { if ($_ -match ' ') { "`"$_`"" } else { $_ } }

$cmd = "call `"$vcvars`" >nul && cmake $($cmakeArgs -join ' ')"
if (-not $ConfigureOnly) {
    $t = if ($Targets.Count) { '--target ' + ($Targets -join ' ') } else { '' }
    $cmd += " && cmake --build `"$Build`" $t"
}
$env:PATH = "$(Split-Path -Parent $vswhere);$env:PATH"
$ErrorActionPreference = 'Continue'   # native tools write progress to stderr
cmd /c "$cmd 2>&1"
$code = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
if ($code -ne 0) { throw "Build failed with exit code $code" }
if ($ConfigureOnly) { return }

# Runtime DLLs for the built executables.
$bin = Join-Path $triplet ($(if ($Config -eq 'Debug') { 'debug\bin' } else { 'bin' }))
Copy-Item "$bin\*.dll" $Build -Force
# MyGUI is kept in a per-configuration subfolder of the bundle.
$mygui = Join-Path $bin ($(if ($Config -eq 'Debug') { 'Debug' } else { 'Release' }))
if (Test-Path $mygui) { Copy-Item "$mygui\*.dll" $Build -Force }
New-Item -ItemType Directory -Force (Join-Path $Build 'osgPlugins-3.6.5') | Out-Null
Copy-Item "$bin\osgPlugins-3.6.5\*.dll" (Join-Path $Build 'osgPlugins-3.6.5') -Force
