<#
.SYNOPSIS
  Installs Jediwind for the current Windows user (no administrator rights).

.DESCRIPTION
  Copies the game next to this setup folder into the install folder, finds the
  player's own Morrowind and Jedi Academy installations (Steam, GOG or a
  retail install, or folders the player picks), imports Morrowind.ini with
  openmw-iniimporter, and writes the configuration. Jediwind reads both games'
  files from where they are installed; nothing is copied out of them.

  Run it through "Install Jediwind.cmd", or from PowerShell. Without -Silent a
  window shows what was found and lets the player change it.

.PARAMETER InstallDir
  Where the game goes. Default: %LOCALAPPDATA%\Programs\Jediwind.
.PARAMETER ProfileDir
  Settings, saves, screenshots and the log. Default: Documents\My Games\Jediwind.
.PARAMETER MorrowindDir
  Morrowind's installation folder (the one holding "Data Files").
.PARAMETER JediAcademyDir
  Jedi Academy's installation folder (the one holding GameData).
.PARAMETER Silent
  No window: use the parameters and what is detected; fail if a game is missing.
.PARAMETER NoShortcuts
  Do not create Start menu and desktop shortcuts.
.PARAMETER NoRegister
  Do not add Jediwind to Windows' list of installed apps.
#>
param(
    [string]$InstallDir,
    [string]$ProfileDir,
    [string]$MorrowindDir,
    [string]$JediAcademyDir,
    [switch]$Silent,
    [switch]$NoShortcuts,
    [switch]$NoRegister,
    [switch]$NoDesktopShortcut
)
$ErrorActionPreference = 'Stop'
$Version = '0.1.0-alpha'
$Package = Split-Path -Parent $PSScriptRoot
$GameSource = Join-Path $Package 'game'

# --- Finding the games -------------------------------------------------------

function Get-SteamLibraries {
    $roots = @()
    foreach ($key in 'HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam', 'HKLM:\SOFTWARE\Valve\Steam') {
        try {
            $item = Get-ItemProperty -Path $key -ErrorAction Stop
            foreach ($name in 'SteamPath', 'InstallPath') {
                if ($item.$name) { $roots += ($item.$name -replace '/', '\') }
            }
        } catch {}
    }
    $libraries = @()
    foreach ($root in ($roots | Select-Object -Unique)) {
        $libraries += $root
        $vdf = Join-Path $root 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $vdf) {
            foreach ($m in [regex]::Matches((Get-Content -LiteralPath $vdf -Raw), '"path"\s+"([^"]+)"')) {
                $libraries += ($m.Groups[1].Value -replace '\\\\', '\')
            }
        }
    }
    return $libraries | Select-Object -Unique
}

function Get-GogGames {
    $games = @()
    foreach ($key in 'HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games', 'HKLM:\SOFTWARE\GOG.com\Games') {
        if (Test-Path $key) {
            foreach ($child in Get-ChildItem $key -ErrorAction SilentlyContinue) {
                try {
                    $p = Get-ItemProperty $child.PSPath
                    if ($p.path) { $games += [pscustomobject]@{ Name = [string]$p.gameName; Path = [string]$p.path } }
                } catch {}
            }
        }
    }
    return $games
}

function Resolve-Morrowind([string]$dir) {
    if (-not $dir) { return $null }
    $dir = $dir.TrimEnd('\')
    if ((Split-Path -Leaf $dir) -eq 'Data Files') { $dir = Split-Path -Parent $dir }
    if (Test-Path -LiteralPath (Join-Path $dir 'Data Files\Morrowind.esm')) { return $dir }
    return $null
}

function Resolve-JediAcademy([string]$dir) {
    if (-not $dir) { return $null }
    $dir = $dir.TrimEnd('\')
    foreach ($candidate in @($dir, (Split-Path -Parent $dir), (Split-Path -Parent (Split-Path -Parent $dir)))) {
        if (-not $candidate) { continue }
        if (Test-Path -LiteralPath (Join-Path $candidate 'GameData\base\assets0.pk3')) { return $candidate }
        if (Test-Path -LiteralPath (Join-Path $candidate 'base\assets0.pk3')) { return $candidate }
    }
    return $null
}

function Find-Morrowind {
    foreach ($library in Get-SteamLibraries) {
        $found = Resolve-Morrowind (Join-Path $library 'steamapps\common\Morrowind')
        if ($found) { return $found }
    }
    foreach ($game in Get-GogGames) {
        if ($game.Name -match 'Morrowind') {
            $found = Resolve-Morrowind $game.Path
            if ($found) { return $found }
        }
    }
    foreach ($key in 'HKLM:\SOFTWARE\WOW6432Node\Bethesda Softworks\Morrowind', 'HKLM:\SOFTWARE\Bethesda Softworks\Morrowind') {
        try {
            $found = Resolve-Morrowind (Get-ItemProperty -Path $key -ErrorAction Stop).'Installed Path'
            if ($found) { return $found }
        } catch {}
    }
    return $null
}

function Find-JediAcademy {
    foreach ($library in Get-SteamLibraries) {
        $found = Resolve-JediAcademy (Join-Path $library 'steamapps\common\Jedi Academy')
        if ($found) { return $found }
    }
    foreach ($game in Get-GogGames) {
        if ($game.Name -match 'Jedi Academy') {
            $found = Resolve-JediAcademy $game.Path
            if ($found) { return $found }
        }
    }
    # Disc installs record their folder under the publisher's key.
    foreach ($key in 'HKLM:\SOFTWARE\WOW6432Node\LucasArts', 'HKLM:\SOFTWARE\LucasArts') {
        if (-not (Test-Path $key)) { continue }
        foreach ($child in Get-ChildItem $key -Recurse -ErrorAction SilentlyContinue) {
            if ($child.PSPath -notmatch 'Jedi Academy') { continue }
            try {
                $found = Resolve-JediAcademy (Get-ItemProperty $child.PSPath -ErrorAction Stop).'Install Path'
                if ($found) { return $found }
            } catch {}
        }
    }
    return $null
}

# --- Installing --------------------------------------------------------------

function Write-Utf8([string]$path, [string]$text) {
    [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding $false))
}

function Install-Jediwind($settings, [scriptblock]$report) {
    $installDir = $settings.InstallDir
    $profileDir = $settings.ProfileDir
    $mw = $settings.MorrowindDir
    $ja = $settings.JediAcademyDir
    if (-not (Test-Path -LiteralPath (Join-Path $GameSource 'openmw.exe'))) {
        throw "The game files are missing next to the installer (expected $GameSource). Extract the whole download first."
    }
    if (-not $mw) { throw 'Morrowind was not found. Pick the folder that holds "Data Files".' }
    if (-not $ja) { throw 'Jedi Academy was not found. Pick the folder that holds GameData.' }

    # Only an empty folder or an earlier Jediwind install: uninstalling removes what is listed here.
    $occupied = (Test-Path -LiteralPath $installDir) -and (Get-ChildItem -LiteralPath $installDir -Force | Select-Object -First 1)
    if ($occupied -and -not (Test-Path -LiteralPath (Join-Path $installDir 'install-info.json'))) {
        throw "$installDir already holds other files. Pick an empty folder, or a new one such as $(Join-Path $installDir 'Jediwind')."
    }
    & $report 'Copying the game...'
    New-Item -ItemType Directory -Force -Path $installDir | Out-Null
    $null = robocopy $GameSource $installDir /E /NFL /NDL /NJH /NJS /NP /R:1 /W:1
    if ($LASTEXITCODE -ge 8) { throw "Copying the game failed (robocopy code $LASTEXITCODE)." }
    foreach ($file in 'uninstall.ps1', 'Uninstall Jediwind.cmd') {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $installDir -Force
    }

    & $report 'Writing the configuration...'
    New-Item -ItemType Directory -Force -Path $profileDir, (Join-Path $profileDir 'data') | Out-Null
    # The game's own openmw.cfg: where the profile is. The rest of the template stays.
    $template = Get-Content -LiteralPath (Join-Path $GameSource 'openmw.cfg')
    $local = foreach ($line in $template) {
        if ($line -match '^data-local=') { "data-local=`"$profileDir\data\data`"" }
        elseif ($line -match '^user-data=') { "user-data=`"$profileDir\data`"" }
        elseif ($line -match '^config=') { "config=`"$profileDir`"" }
        elseif ($line -match '^resources=') { 'resources="?local?resources"' }
        elseif ($line -match '^data=\./resources/vfs-mw') { 'data="?local?resources/vfs-mw"' }
        else { $line }
    }
    Write-Utf8 (Join-Path $installDir 'openmw.cfg') (($local -join "`r`n") + "`r`n")

    # The player's openmw.cfg: Morrowind's settings, data and add-ons, then Jediwind's.
    $userCfg = Join-Path $profileDir 'openmw.cfg'
    if (Test-Path -LiteralPath $userCfg) {
        Copy-Item -LiteralPath $userCfg -Destination "$userCfg.before-jediwind-$Version" -Force
    }
    Write-Utf8 $userCfg "# Jediwind $Version player configuration, written by the installer.`r`n"
    $ini = Join-Path $mw 'Morrowind.ini'
    $imported = $false
    if (Test-Path -LiteralPath $ini) {
        & $report 'Importing Morrowind.ini...'
        $out = & (Join-Path $installDir 'openmw-iniimporter.exe') -i $ini -c $userCfg -g -e win1252 2>&1
        if ($LASTEXITCODE -eq 0) { $imported = $true }
        else { & $report "Morrowind.ini could not be imported ($($out | Select-Object -Last 1)); using defaults." }
    }
    $lines = [Collections.Generic.List[string]]::new()
    $lines.Add("# Jediwind $Version player configuration, written by the installer from Morrowind.ini.")
    $lines.Add("# Running setup again rewrites it; the previous file is kept as openmw.cfg.before-jediwind-$Version.")
    foreach ($line in (Get-Content -LiteralPath $userCfg)) {
        if ($line -match '^# Jediwind ') { continue }
        if ($line -match '^content=') { continue } # re-added below, after the data folder
        $lines.Add($line)
    }
    $dataFiles = Join-Path $mw 'Data Files'
    $lines.Add('')
    $lines.Add('# Morrowind')
    $lines.Add("data=`"$dataFiles`"")
    $content = @('Morrowind.esm', 'Tribunal.esm', 'Bloodmoon.esm') | Where-Object { Test-Path -LiteralPath (Join-Path $dataFiles $_) }
    foreach ($c in $content) { $lines.Add("content=$c") }
    if (-not $imported) {
        foreach ($bsa in 'Morrowind.bsa', 'Tribunal.bsa', 'Bloodmoon.bsa') {
            if (Test-Path -LiteralPath (Join-Path $dataFiles $bsa)) { $lines.Add("fallback-archive=$bsa") }
        }
    }
    $lines.Add('')
    $lines.Add('# Jediwind: Jedi Academy is read from its installation; nothing is copied.')
    $lines.Add("jedi-academy=`"$ja`"")
    $lines.Add('# Jedi Academy mods (PK3 files) can be added, one per line, later ones winning:')
    $lines.Add('#   jedi-academy-archive="C:\path\to\a-mod.pk3"')
    $lines.Add('# Starter kit: sabers in the inventory of a new game. Remove both lines to turn it off.')
    $lines.Add("data=`"$installDir\mods\jediwind-starter`"")
    $lines.Add('content=jediwind-starter.omwscripts')
    Write-Utf8 $userCfg (($lines -join "`r`n") + "`r`n")

    $files = @(Get-ChildItem -LiteralPath $GameSource -Recurse -File | ForEach-Object { $_.FullName.Substring($GameSource.Length + 1) })
    $files += 'Uninstall Jediwind.cmd', 'install-info.json'
    $info = [ordered]@{
        version = $Version; installDir = $installDir; profileDir = $profileDir
        morrowind = $mw; jediAcademy = $ja; shortcuts = @(); registered = $false; files = $files
    }
    if (-not $settings.NoShortcuts) {
        & $report 'Creating shortcuts...'
        $shell = New-Object -ComObject WScript.Shell
        $targets = @(Join-Path ([Environment]::GetFolderPath('Programs')) 'Jediwind.lnk')
        if ($settings.DesktopShortcut) { $targets += Join-Path ([Environment]::GetFolderPath('Desktop')) 'Jediwind.lnk' }
        foreach ($target in $targets) {
            $link = $shell.CreateShortcut($target)
            $link.TargetPath = Join-Path $installDir 'openmw.exe'
            $link.WorkingDirectory = $installDir
            $link.Description = 'Jediwind'
            $link.Save()
            $info.shortcuts += $target
        }
    }
    if (-not $settings.NoRegister) {
        $key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Jediwind'
        New-Item -Path $key -Force | Out-Null
        $uninstall = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$installDir\uninstall.ps1`""
        foreach ($pair in @(
                @('DisplayName', 'Jediwind'), @('DisplayVersion', $Version), @('Publisher', 'Jediwind'),
                @('InstallLocation', $installDir), @('UninstallString', $uninstall),
                @('DisplayIcon', (Join-Path $installDir 'openmw.exe')))) {
            New-ItemProperty -Path $key -Name $pair[0] -Value $pair[1] -PropertyType String -Force | Out-Null
        }
        New-ItemProperty -Path $key -Name 'NoModify' -Value 1 -PropertyType DWord -Force | Out-Null
        New-ItemProperty -Path $key -Name 'NoRepair' -Value 1 -PropertyType DWord -Force | Out-Null
        $info.registered = $true
    }
    Write-Utf8 (Join-Path $installDir 'install-info.json') ($info | ConvertTo-Json)
    & $report "Installed Jediwind $Version."
}

# --- Defaults and the window -------------------------------------------------

$settings = [ordered]@{
    InstallDir = if ($InstallDir) { $InstallDir } else { Join-Path $env:LOCALAPPDATA 'Programs\Jediwind' }
    ProfileDir = if ($ProfileDir) { $ProfileDir } else { Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games\Jediwind' }
    MorrowindDir = if ($MorrowindDir) { Resolve-Morrowind $MorrowindDir } else { Find-Morrowind }
    JediAcademyDir = if ($JediAcademyDir) { Resolve-JediAcademy $JediAcademyDir } else { Find-JediAcademy }
    NoShortcuts = [bool]$NoShortcuts
    NoRegister = [bool]$NoRegister
    DesktopShortcut = -not $NoDesktopShortcut
}
if ($MorrowindDir -and -not $settings.MorrowindDir) { throw "No Morrowind installation (Data Files\Morrowind.esm) in $MorrowindDir" }
if ($JediAcademyDir -and -not $settings.JediAcademyDir) { throw "No Jedi Academy installation (GameData\base\assets0.pk3) in $JediAcademyDir" }

if ($Silent) {
    Install-Jediwind $settings { param($m) Write-Host $m }
    exit 0
}

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$form = New-Object Windows.Forms.Form
$form.Text = "Jediwind $Version setup"
$form.ClientSize = New-Object Drawing.Size(640, 330)
$form.FormBorderStyle = 'FixedDialog'
$form.MaximizeBox = $false
$form.StartPosition = 'CenterScreen'
$font = New-Object Drawing.Font('Segoe UI', 9)
$form.Font = $font

$intro = New-Object Windows.Forms.Label
$intro.Text = "Jediwind needs your own copies of Morrowind and Jedi Academy. It reads them where they are installed and changes nothing in them."
$intro.SetBounds(12, 10, 616, 36)
$form.Controls.Add($intro)

$rows = @(
    @{ Key = 'InstallDir'; Label = 'Install Jediwind to'; Check = { param($p) $p } },
    @{ Key = 'ProfileDir'; Label = 'Settings and saves'; Check = { param($p) $p } },
    @{ Key = 'MorrowindDir'; Label = 'Morrowind'; Check = { param($p) Resolve-Morrowind $p } },
    @{ Key = 'JediAcademyDir'; Label = 'Jedi Academy'; Check = { param($p) Resolve-JediAcademy $p } }
)
$boxes = @{}
$y = 52
foreach ($row in $rows) {
    $label = New-Object Windows.Forms.Label
    $label.Text = $row.Label
    $label.SetBounds(12, $y + 4, 130, 20)
    $form.Controls.Add($label)
    $box = New-Object Windows.Forms.TextBox
    $box.SetBounds(145, $y, 400, 24)
    $box.Text = [string]$settings[$row.Key]
    $form.Controls.Add($box)
    $boxes[$row.Key] = $box
    $browse = New-Object Windows.Forms.Button
    $browse.Text = 'Browse...'
    $browse.SetBounds(552, $y - 1, 76, 26)
    $browse.Tag = $row.Key
    $browse.Add_Click({
            $dialog = New-Object Windows.Forms.FolderBrowserDialog
            $dialog.SelectedPath = $boxes[$this.Tag].Text
            if ($dialog.ShowDialog() -eq 'OK') { $boxes[$this.Tag].Text = $dialog.SelectedPath }
        })
    $form.Controls.Add($browse)
    $y += 34
}

$desktop = New-Object Windows.Forms.CheckBox
$desktop.Text = 'Desktop shortcut'
$desktop.Checked = $settings.DesktopShortcut
$desktop.SetBounds(145, $y, 200, 24)
$form.Controls.Add($desktop)
$y += 30

$status = New-Object Windows.Forms.Label
$status.SetBounds(12, $y, 616, 60)
$missing = @()
if (-not $settings.MorrowindDir) { $missing += 'Morrowind' }
if (-not $settings.JediAcademyDir) { $missing += 'Jedi Academy' }
$status.Text = if ($missing) { "Not found: $($missing -join ' and '). Use Browse to pick the installation folder." } else { 'Both games were found. Check the folders and press Install.' }
$form.Controls.Add($status)

$install = New-Object Windows.Forms.Button
$install.Text = 'Install'
$install.SetBounds(452, 290, 84, 28)
$form.Controls.Add($install)
$form.AcceptButton = $install
$close = New-Object Windows.Forms.Button
$close.Text = 'Cancel'
$close.SetBounds(544, 290, 84, 28)
$close.Add_Click({ $form.Close() })
$form.Controls.Add($close)
$play = New-Object Windows.Forms.Button
$play.Text = 'Play now'
$play.SetBounds(360, 290, 84, 28)
$play.Visible = $false
$form.Controls.Add($play)

$install.Add_Click({
        try {
            $settings.InstallDir = $boxes['InstallDir'].Text.Trim()
            $settings.ProfileDir = $boxes['ProfileDir'].Text.Trim()
            $settings.MorrowindDir = Resolve-Morrowind $boxes['MorrowindDir'].Text.Trim()
            $settings.JediAcademyDir = Resolve-JediAcademy $boxes['JediAcademyDir'].Text.Trim()
            $settings.DesktopShortcut = $desktop.Checked
            $install.Enabled = $false
            Install-Jediwind $settings { param($m) $status.Text = $m; $form.Refresh() }
            $status.Text = "Installed. Start Jediwind from the Start menu$(if ($desktop.Checked) { ' or the desktop' }). Settings and saves are in $($settings.ProfileDir)."
            $close.Text = 'Close'
            $play.Visible = $true
        } catch {
            $status.Text = "Not installed: $($_.Exception.Message)"
            $install.Enabled = $true
        }
    })
$play.Add_Click({
        Start-Process -FilePath (Join-Path $settings.InstallDir 'openmw.exe') -WorkingDirectory $settings.InstallDir
        $form.Close()
    })
[void]$form.ShowDialog()
