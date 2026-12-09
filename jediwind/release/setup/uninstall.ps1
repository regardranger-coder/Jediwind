<#
.SYNOPSIS
  Removes Jediwind for the current user. Settings and saved games are kept
  unless -RemoveSaves is given. Morrowind and Jedi Academy are not touched.
#>
param([switch]$Silent, [switch]$RemoveSaves)
$ErrorActionPreference = 'Stop'
$installDir = $PSScriptRoot
$infoFile = Join-Path $installDir 'install-info.json'
if (-not (Test-Path -LiteralPath $infoFile)) { throw "This folder is not a Jediwind installation: $installDir" }
$info = Get-Content -LiteralPath $infoFile -Raw | ConvertFrom-Json

if (-not $Silent) {
    Add-Type -AssemblyName System.Windows.Forms
    $answer = [Windows.Forms.MessageBox]::Show(
        "Remove Jediwind from $installDir?`n`nYour settings and saved games in $($info.profileDir) are kept. Morrowind and Jedi Academy are not changed.",
        'Uninstall Jediwind', 'OKCancel', 'Question')
    if ($answer -ne 'OK') { exit 1 }
}

foreach ($link in $info.shortcuts) {
    if ($link -and (Test-Path -LiteralPath $link)) { Remove-Item -LiteralPath $link -Force }
}
if ($info.registered) {
    Remove-Item -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Jediwind' -Recurse -Force -ErrorAction SilentlyContinue
}
if ($RemoveSaves -and $info.profileDir -and (Test-Path -LiteralPath (Join-Path $info.profileDir 'openmw.cfg'))) {
    Remove-Item -LiteralPath $info.profileDir -Recurse -Force
}
# Only the files the installer put there, then the folders they leave empty.
foreach ($file in $info.files) {
    $path = Join-Path $installDir $file
    if (Test-Path -LiteralPath $path -PathType Leaf) { Remove-Item -LiteralPath $path -Force }
}
Get-ChildItem -LiteralPath $installDir -Recurse -Directory | Sort-Object { $_.FullName.Length } -Descending |
    Where-Object { -not (Get-ChildItem -LiteralPath $_.FullName -Force) } | ForEach-Object { Remove-Item -LiteralPath $_.FullName }
# This script is still running from the folder: remove it and the folder once it exits.
Start-Process -FilePath 'cmd.exe' -WindowStyle Hidden -ArgumentList "/c ping -n 3 127.0.0.1 >nul & del /q `"$installDir\uninstall.ps1`" & rmdir `"$installDir`""
if (-not $Silent) {
    [Windows.Forms.MessageBox]::Show('Jediwind was removed.', 'Uninstall Jediwind') | Out-Null
}
