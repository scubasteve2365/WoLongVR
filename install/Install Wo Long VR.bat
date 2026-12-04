<# : batch part. This file is both a bat file and a PowerShell script.
@echo off
setlocal
set "WLVR_BAT=%~f0"
set "WLVR_A1=%~1"
set "WLVR_A2=%~2"
powershell -NoProfile -ExecutionPolicy Bypass -Command "Invoke-Expression ([IO.File]::ReadAllText($env:WLVR_BAT))"
set "WLVR_CODE=%ERRORLEVEL%"
if not defined WLVR_NOPAUSE pause
exit /b %WLVR_CODE%
#>
# Wo Long VR installer (MIT, scubasteve2365; adapted from Rift Apart VR's installer). Copies the mod's files into the
# game's folder, or takes them out again. No game file is changed.
# Double-click and type 1 to install or 2 to uninstall. From a command prompt: uninstall, or the game folder in quotes.
$ErrorActionPreference = 'Stop'
$here = Split-Path -LiteralPath $env:WLVR_BAT
# The mod's files sit in a files folder beside this bat in the release zip, laid out like the game folder.
$filesDir = Join-Path $here 'files'
if (-not (Test-Path -LiteralPath $filesDir)) { $filesDir = $here }
$files = 'xinput1_4.dll', 'openxr_loader.dll', 'fonts\EBGaramond.ttf'
$proxy = 'xinput1_4.dll'           # the mod loads as this; a different one already there is kept as the chain file
$chain = 'xinput1_4_chain.dll'     # the mod loads it in turn, so the other mod keeps working
$appId = '1448440'
$exe = 'WoLong.exe'
$uninstall = $env:WLVR_A1 -ieq 'uninstall'
$given = if ($uninstall) { $env:WLVR_A2 } else { $env:WLVR_A1 }
if (-not $env:WLVR_A1) {
    Write-Host 'Wo Long VR'
    Write-Host ''
    Write-Host '  1  Install or update'
    Write-Host '  2  Uninstall'
    Write-Host ''
    $choice = Read-Host 'Type 1 or 2 and press Enter'
    if ($choice -eq '2') { $uninstall = $true } elseif ($choice -ne '1') { Write-Host 'Nothing done.'; exit 0 }
}

function Find-Game {
    $steam = $null
    foreach ($key in 'HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam', 'HKLM:\SOFTWARE\Valve\Steam') {
        $item = Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
        if ($item) {
            if ($item.SteamPath) { $steam = $item.SteamPath; break }
            if ($item.InstallPath) { $steam = $item.InstallPath; break }
        }
    }
    if (-not $steam) { return $null }
    $libraries = @($steam)
    $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
    if (Test-Path -LiteralPath $vdf) {
        foreach ($match in [regex]::Matches([IO.File]::ReadAllText($vdf), '"path"\s+"([^"]+)"')) {
            $libraries += $match.Groups[1].Value -replace '\\\\', '\'
        }
    }
    foreach ($library in $libraries) {
        $manifest = Join-Path $library "steamapps\appmanifest_$appId.acf"
        if (Test-Path -LiteralPath $manifest) {
            $name = [regex]::Match([IO.File]::ReadAllText($manifest), '"installdir"\s+"([^"]+)"').Groups[1].Value
            $folder = Join-Path $library "steamapps\common\$name"
            if (Test-Path -LiteralPath (Join-Path $folder $exe)) { return $folder }
        }
    }
    return $null
}

function Test-OpenXr {
    $rt = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Khronos\OpenXR\1' -ErrorAction SilentlyContinue
    if (-not $rt -or -not $rt.ActiveRuntime) {
        Write-Host ''
        Write-Host 'No OpenXR runtime is set on this PC. Open SteamVR settings, OpenXR, and set SteamVR as the OpenXR runtime,'
        Write-Host 'or use Virtual Desktop (it sets its own when you start a game from it).'
        return
    }
    Write-Host "OpenXR runtime: $($rt.ActiveRuntime)"
}

function Test-SmartAppControl {
    $sac = Get-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -ErrorAction SilentlyContinue
    if ($sac -and $sac.VerifiedAndReputablePolicyState -eq 1) {
        Write-Host ''
        Write-Host 'Windows Smart App Control is on. It can block mod files that are not signed, like this one.'
        Write-Host 'If the game stays flat, that is the likely cause.'
    }
}

try {
    Write-Host 'Wo Long VR'
    Write-Host ''
    $game = if ($given) { $given } else { Find-Game }
    if (-not $game -or -not (Test-Path -LiteralPath (Join-Path $game $exe))) {
        Write-Host 'Could not find Wo Long: Fallen Dynasty (Steam).'
        Write-Host 'Run this from a command prompt with the game folder in double quotes after its name.'
        exit 2
    }
    Write-Host "Game folder: $game"
    if (Get-Process -Name 'WoLong' -ErrorAction SilentlyContinue) {
        Write-Host 'The game is running. Close it and try again.'
        exit 3
    }
    $marker = Join-Path $game 'WoLongVR.installed'
    if ($uninstall) {
        foreach ($file in $files) {
            $target = Join-Path $game $file
            if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Force; Write-Host "Removed $file" }
        }
        $fonts = Join-Path $game 'fonts'
        if ((Test-Path -LiteralPath $fonts) -and -not (Get-ChildItem -LiteralPath $fonts -Force)) { Remove-Item -LiteralPath $fonts -Force }
        $kept = Join-Path $game $chain
        if ((Test-Path -LiteralPath $marker) -and (Test-Path -LiteralPath $kept)) {
            Move-Item -LiteralPath $kept (Join-Path $game $proxy) -Force
            Write-Host "Put back the earlier $proxy"
        }
        if (Test-Path -LiteralPath $marker) { Remove-Item -LiteralPath $marker -Force }
        Write-Host ''
        Write-Host 'Removed. Your settings file WoLongVR.ini and the log were left in place. Delete them if you want.'
        Write-Host "The game's own graphics settings stay as they are; a copy from before the mod is in Documents\KoeiTecmo\Wolong\Savedata\graphics_option.json.wolongvr_backup."
        exit 0
    }
    foreach ($file in $files) {
        if (-not (Test-Path -LiteralPath (Join-Path $filesDir $file))) {
            Write-Host "$file is missing. Keep this bat next to the files folder from the zip."
            exit 4
        }
    }
    # Another mod's xinput1_4.dll (not ours: no marker yet) is kept as the chain file, which the mod loads in turn.
    $proxyTarget = Join-Path $game $proxy
    if ((Test-Path -LiteralPath $proxyTarget) -and -not (Test-Path -LiteralPath $marker)) {
        Move-Item -LiteralPath $proxyTarget (Join-Path $game $chain) -Force
        Write-Host "Another mod's $proxy was found. It is kept as $chain and still loads."
    }
    foreach ($file in $files) {
        $source = Join-Path $filesDir $file
        $target = Join-Path $game $file
        New-Item -ItemType Directory -Force -Path (Split-Path -LiteralPath $target) | Out-Null
        Copy-Item -LiteralPath $source $target -Force
        Unblock-File -LiteralPath $target -ErrorAction SilentlyContinue
        if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash) {
            Write-Host "$file did not copy correctly."
            exit 5
        }
        Write-Host "Installed $file"
    }
    Set-Content -LiteralPath $marker -Value 'Wo Long VR is installed here.'
    Test-OpenXr
    Test-SmartAppControl
    Write-Host ''
    Write-Host 'Done. Start SteamVR or connect Virtual Desktop, then start the game from Steam. VR starts by itself.'
    Write-Host 'In the game, hold both thumbsticks in for half a second, or press Insert, for the VR menu.'
    exit 0
} catch {
    Write-Host "Something went wrong: $_"
    exit 1
}
