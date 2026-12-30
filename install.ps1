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

$InstallArgs = @((Join-Path $ScriptDir "import_iso.py"), $Sd, "--model", $Model.ToLowerInvariant())
if ($Afs) { $InstallArgs += @("--afs", $Afs) }
if ($Extras) { $InstallArgs += @("--extras", $Extras) }
if ($SkipCpk) { $InstallArgs += "--skip-cpk" }
if ($Yes) { $InstallArgs += "--yes" }
if (Get-Command py -ErrorAction SilentlyContinue) {
    & py -3 @InstallArgs
} elseif (Get-Command python -ErrorAction SilentlyContinue) {
    & python @InstallArgs
} else {
    throw "Install Python 3.9 or later."
}
exit $LASTEXITCODE
