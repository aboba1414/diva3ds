[CmdletBinding()]
param(
    [string]$Sd = "",
    [string]$Afs = "",
    [ValidateSet("", "n3ds", "o3ds", "both")]
    [string]$Model = "",
    [string]$Extras = "",
    [switch]$SkipCpk,
    [switch]$Yes
)

$ErrorActionPreference = "Stop"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$CpkFiles = @(
    "diva2exdata.cpk",
    "diva2exscript.cpk",
    "diva2exsound.cpk",
    "diva2exstarting.cpk",
    "diva2exumddata.cpk"
)

function Locate-3dsx([string]$Name) {
    foreach ($cand in @(
        (Join-Path $ScriptDir "3ds\diva3ds\$Name"),
        (Join-Path $ScriptDir $Name),
        (Join-Path $ScriptDir "..\$Name")
    )) {
        if (Test-Path -LiteralPath $cand -PathType Leaf) {
            return (Resolve-Path -LiteralPath $cand).Path
        }
    }
    return $null
}

function Find-FileCI([string]$Dir, [string]$TargetName) {
    if (-not (Test-Path -LiteralPath $Dir -PathType Container)) { return $null }
    $match = Get-ChildItem -LiteralPath $Dir -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Name.Equals($TargetName, [System.StringComparison]::OrdinalIgnoreCase) } |
        Select-Object -First 1
    if ($match) { return $match.FullName }
    return $null
}

function Resolve-AfsDir([string]$BaseDir) {
    if (-not (Test-Path -LiteralPath $BaseDir -PathType Container)) { return $null }
    if (Find-FileCI $BaseDir "diva2exdata.cpk") { return $BaseDir }
    $cur = $BaseDir
    foreach ($part in @("psp_game", "usrdir", "media", "afs")) {
        $next = Get-ChildItem -LiteralPath $cur -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name.Equals($part, [System.StringComparison]::OrdinalIgnoreCase) } |
            Select-Object -First 1
        if (-not $next) { return $null }
        $cur = $next.FullName
    }
    if (Find-FileCI $cur "diva2exdata.cpk") { return $cur }
    return $null
}

function Detect-SdCards {
    $found = @()
    $drives = Get-PSDrive -PSProvider FileSystem -ErrorAction SilentlyContinue
    foreach ($d in $drives) {
        $root = $d.Root
        if (-not $root -or -not (Test-Path -LiteralPath $root)) { continue }
        $hasN3 = Test-Path -LiteralPath (Join-Path $root "Nintendo 3DS") -PathType Container
        $has3 = Test-Path -LiteralPath (Join-Path $root "3ds") -PathType Container
        if ($hasN3 -or $has3) {
            $found += $root
        }
    }
    return $found
}

Write-Host "=== Project DIVA extend 3DS Installer (Windows) ===" -ForegroundColor Cyan

# 1. Select SD card path
if ([string]::IsNullOrWhiteSpace($Sd)) {
    $candidates = @(Detect-SdCards)
    if ($candidates.Count -eq 1 -and $Yes) {
        $Sd = $candidates[0]
    } elseif ($candidates.Count -ge 1) {
        Write-Host "Detected 3DS SD card(s):"
        for ($i = 0; $i -lt $candidates.Count; $i++) {
            Write-Host "  [$($i+1)] $($candidates[$i])"
        }
        if ($Yes) {
            throw "Multiple 3DS SD cards detected; pass -Sd <path>."
        }
        $ans = Read-Host "Choose number or enter SD card path [1]"
        if ([string]::IsNullOrWhiteSpace($ans)) {
            $Sd = $candidates[0]
        } elseif ($ans -match '^\d+$' -and [int]$ans -ge 1 -and [int]$ans -le $candidates.Count) {
            $Sd = $candidates[[int]$ans - 1]
        } else {
            $Sd = $ans
        }
    } else {
        if ($Yes) {
            throw "No 3DS SD card detected; pass -Sd <path>."
        }
        $Sd = Read-Host "Enter path to mounted 3DS SD card root (e.g. E:\)"
    }
}

if ([string]::IsNullOrWhiteSpace($Sd) -or -not (Test-Path -LiteralPath $Sd -PathType Container)) {
    throw "SD card directory not found: '$Sd'"
}
Write-Host "Target SD: $Sd"

# 2. Select model build
if ([string]::IsNullOrWhiteSpace($Model)) {
    if ($Yes) {
        $Model = "both"
    } else {
        Write-Host "Select 3DS model build:"
        Write-Host "  [1] Old 3DS / Old 2DS (diva3ds_o3ds.3dsx, GPU_RGBA4)"
        Write-Host "  [2] New 3DS / New 2DS XL (diva3ds.3dsx)"
        Write-Host "  [3] Both (recommended)"
        $mAns = Read-Host "Choice [3]"
        switch ($mAns) {
            "1" { $Model = "o3ds" }
            "2" { $Model = "n3ds" }
            ""  { $Model = "both" }
            "3" { $Model = "both" }
            default { throw "Invalid choice: $mAns" }
        }
    }
}

# 3. Copy .3dsx binaries
$AppDir = Join-Path $Sd "3ds\diva3ds"
New-Item -ItemType Directory -Force -Path $AppDir | Out-Null

function Copy-3dsx([string]$Name) {
    $src = Locate-3dsx $Name
    if (-not $src) {
        throw "Cannot find $Name near $ScriptDir"
    }
    $dst = Join-Path $AppDir $Name
    Copy-Item -LiteralPath $src -Destination $dst -Force
    Write-Host "Installed $dst"
}

if ($Model -eq "o3ds" -or $Model -eq "both") { Copy-3dsx "diva3ds_o3ds.3dsx" }
if ($Model -eq "n3ds" -or $Model -eq "both") { Copy-3dsx "diva3ds.3dsx" }

$Cia = $null
foreach ($c in @((Join-Path $ScriptDir "cias/diva3ds.cia"), (Join-Path $ScriptDir "diva3ds.cia"), (Join-Path $ScriptDir "..\diva3ds.cia"))) {
    if (Test-Path -LiteralPath $c -PathType Leaf) { $Cia = $c; break }
}
if ($Cia) {
    $CiaDir = Join-Path $Sd "cias"
    New-Item -ItemType Directory -Force -Path $CiaDir | Out-Null
    Copy-Item -LiteralPath $Cia -Destination $CiaDir -Force
    Write-Host "Copied CIA to $(Join-Path $CiaDir 'diva3ds.cia')"
}

# 4. Copy CPK assets
$DstAfs = Join-Path $Sd "miku3ds\data\psp_game\usrdir\media\afs"
$LocalInputs = @("game.iso","english.iso","english.xdelta") | Where-Object { Test-Path -LiteralPath (Join-Path $ScriptDir "input/$_") }
if (-not $SkipCpk -and -not $Afs -and $LocalInputs) {
    $Python = if (Get-Command py -ErrorAction SilentlyContinue) { "py" } else { "python" }
    & $Python (Join-Path $ScriptDir "import_iso.py") $Sd
    if ($LASTEXITCODE -ne 0) { throw "ISO import failed" }
} elseif (-not $SkipCpk) {
    $alreadyOk = $true
    foreach ($cpk in $CpkFiles) {
        $p = Join-Path $DstAfs $cpk
        if (-not (Test-Path -LiteralPath $p -PathType Leaf) -or (Get-Item -LiteralPath $p).Length -le 0) {
            $alreadyOk = $false
            break
        }
    }

    if ($alreadyOk -and [string]::IsNullOrWhiteSpace($Afs)) {
        Write-Host "All 5 CPK archives already exist in $DstAfs (skipping copy)."
    } else {
        if ([string]::IsNullOrWhiteSpace($Afs)) {
            $bundledAfs = Join-Path $ScriptDir "miku3ds\data\psp_game\usrdir\media\afs"
            $defaultAfs = Join-Path $env:APPDATA "Azahar\sdmc\miku3ds\data\psp_game\usrdir\media\afs"
            if ((Test-Path -LiteralPath $bundledAfs -PathType Container) -and (Resolve-AfsDir $bundledAfs)) {
                $Afs = $bundledAfs
                Write-Host "Using bundled CPK archives: $Afs"
            } elseif ((Test-Path -LiteralPath $defaultAfs -PathType Container) -and (Resolve-AfsDir $defaultAfs)) {
                if ($Yes) {
                    $Afs = $defaultAfs
                } else {
                    $ansAfs = Read-Host "Path to PSP AFS folder [$defaultAfs]"
                    $Afs = if ([string]::IsNullOrWhiteSpace($ansAfs)) { $defaultAfs } else { $ansAfs }
                }
            } elseif ($Yes) {
                throw "No CPK source provided; pass -Afs <path> or -SkipCpk."
            } else {
                $Afs = Read-Host "Enter path to PSP AFS folder (or extracted ISO root)"
            }
        }

        $resolvedAfs = Resolve-AfsDir $Afs
        if (-not $resolvedAfs) {
            throw "Could not find diva2exdata.cpk in '$Afs' or its PSP_GAME\USRDIR\media\afs subfolder."
        }

        New-Item -ItemType Directory -Force -Path $DstAfs | Out-Null
        Write-Host "Copying 5 CPK archives from $resolvedAfs ..."
        foreach ($cpk in $CpkFiles) {
            $srcCpk = Find-FileCI $resolvedAfs $cpk
            if (-not $srcCpk) {
                throw "Missing required archive '$cpk' in '$resolvedAfs'"
            }
            $dstCpk = Join-Path $DstAfs $cpk
            Copy-Item -LiteralPath $srcCpk -Destination $dstCpk -Force
            if (-not (Test-Path -LiteralPath $dstCpk -PathType Leaf) -or (Get-Item -LiteralPath $dstCpk).Length -le 0) {
                throw "Copied file is empty: $dstCpk"
            }
            Write-Host "  OK: $cpk"
        }
    }
} else {
    Write-Host "Skipping CPK copy (-SkipCpk)."
}

# 5. Optional extras & clean test marker
$DataDir = Join-Path $Sd "diva3ds"
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null
$TestMarker = Join-Path $DataDir "m10_test"
if (Test-Path -LiteralPath $TestMarker -PathType Leaf) {
    Remove-Item -LiteralPath $TestMarker -Force
    Write-Host "Removed autotest marker: $TestMarker"
}

if ([string]::IsNullOrWhiteSpace($Extras)) {
    $bundledExtras = Join-Path $ScriptDir "diva3ds"
    $azExtras = Join-Path $env:APPDATA "Azahar\sdmc\diva3ds"
    if (Test-Path -LiteralPath $bundledExtras -PathType Container) {
        $Extras = $bundledExtras
    } elseif (Test-Path -LiteralPath $azExtras -PathType Container) {
        $Extras = $azExtras
    }
}

if (-not [string]::IsNullOrWhiteSpace($Extras) -and (Test-Path -LiteralPath $Extras -PathType Container)) {
    foreach ($opt in @("lyrics.bin", "opening.dvf")) {
        $srcOpt = Find-FileCI $Extras $opt
        if ($srcOpt) {
            $dstOpt = Join-Path $DataDir $opt
            if (-not (Test-Path -LiteralPath $dstOpt) -or $Yes) {
                Copy-Item -LiteralPath $srcOpt -Destination $dstOpt -Force
                Write-Host "Installed optional $dstOpt"
            } else {
                $ow = Read-Host "Overwrite existing $opt? [y/N]"
                if ($ow -match '^(y|yes)$') {
                    Copy-Item -LiteralPath $srcOpt -Destination $dstOpt -Force
                    Write-Host "Installed optional $dstOpt"
                }
            }
        }
    }
}

# 6. Verify dspfirm.cdc
$DspPath = Join-Path $Sd "3ds\dspfirm.cdc"
if ((Test-Path -LiteralPath $DspPath -PathType Leaf) -and (Get-Item -LiteralPath $DspPath).Length -gt 0) {
    Write-Host "OK: Found $DspPath (DSP audio firmware)." -ForegroundColor Green
} else {
    Write-Host ""
    Write-Host "[!] WARNING: Missing <SD>\3ds\dspfirm.cdc (required for audio on real 3DS!)" -ForegroundColor Yellow
    Write-Host "    On your 3DS console:"
    Write-Host "      1. Press L + Down + SELECT to open the Rosalina menu"
    Write-Host "      2. Go to 'Miscellaneous options' -> 'Dump DSP firmware'"
    Write-Host "      3. Press B to exit Rosalina"
}

Write-Host ""
Write-Host "Done! Safely eject your SD card and launch from Homebrew Launcher." -ForegroundColor Green
Write-Host "Controls: Language JP/EN -> HOME -> OPTIONS -> LANGUAGE | Exit -> SELECT + START"
