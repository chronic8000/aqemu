#Requires -Version 5.1
<#
.SYNOPSIS
  Stage build_win payload and build AQEMU-*-win64.msix (Desktop Bridge / runFullTrust).

.NOTES
  Use this package for Microsoft Store paid submissions (Store commerce / price tiers).
  Keep the MSI for website / Stripe sales.
#>
[CmdletBinding()]
param(
    [string] $RepoRoot = "",
    [string] $BuildDir = "",
    [string] $Version = "",
    [string] $Architecture = "x64",
    [string] $OutDir = "",
    # Optional override for the large staging tree (use a drive with free space).
    [string] $LayoutDir = "",
    [string] $MsysLocation = "",
    # Must match Partner Center Product identity Publisher (CN=...)
    [string] $Publisher = "CN=16318CB3-C262-4B44-BCCF-310B0DDA3950",
    # Must match Partner Center Product identity Package/Identity name
    [string] $IdentityName = "30932PhilipSempers.AQEMUVMManager",
    # Must match Partner Center publisher display name (account name)
    [string] $PublisherDisplayName = "Philip Sempers",
    [switch] $SkipSign,
    # Optional: plaintext for local test signing only. Prefer env AQEMU_MSIX_PFX_PASSWORD.
    [string] $PfxPassword = ""
)

$ErrorActionPreference = "Stop"

$scriptDir = $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($scriptDir)) {
    $scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
}

if (-not $RepoRoot) {
    $RepoRoot = (Resolve-Path (Join-Path $scriptDir "..")).Path
}
. (Join-Path $RepoRoot "scripts\msys_prefix.ps1")
if (-not $BuildDir) {
    $BuildDir = Join-Path $RepoRoot "build_win"
}
if (-not $OutDir) {
    $OutDir = Join-Path $RepoRoot "installer\out"
}

# Auto-detect version from single-source-of-truth VERSION file if not passed
if (-not $Version) {
    $versionFile = Join-Path $RepoRoot "VERSION.txt"
    if (Test-Path $versionFile) {
        $raw = (Get-Content $versionFile -Raw).Trim()
        if ($raw -match '^\d+\.\d+\.\d+$') {
            $Version = "$raw.0"
        } else {
            $Version = $raw
        }
    } else {
        $Version = "1.7.3.0"
    }
}

# MSIX version must be four-part
if ($Version -notmatch '^\d+\.\d+\.\d+\.\d+$') {
    if ($Version -match '^(\d+)\.(\d+)\.(\d+)$') {
        $Version = "$Version.0"
    } else {
        Write-Error "Version must be like 1.0.0.0 (got '$Version')"
    }
}

$arch = $Architecture.ToLowerInvariant().Trim()
if ($arch -eq "arm64" -or $arch -eq "aarch64") {
    $archTag = "win-arm64"
    $manifestArch = "arm64"
    $expectedPeArch = "ARM64"
} else {
    $archTag = "win64"
    $manifestArch = "x64"
    $expectedPeArch = "x64"
}

function Get-PeMachineType {
    param([Parameter(Mandatory = $true)][string] $Path)
    try {
        $fs = [IO.File]::OpenRead($Path)
        try {
            $br = New-Object IO.BinaryReader $fs
            if ($fs.Length -lt 0x40) { return "unknown" }
            if ($br.ReadUInt16() -ne 0x5A4D) { return "not-PE" }
            $fs.Seek(0x3C, 'Begin') | Out-Null
            $pe = $br.ReadInt32()
            if (($pe + 6) -gt $fs.Length -or $pe -lt 0) { return "bad-PE" }
            $fs.Seek($pe + 4, 'Begin') | Out-Null
            $mach = $br.ReadUInt16()
            switch ($mach) {
                0x8664 { return "x64" }
                0xAA64 { return "ARM64" }
                0x14c  { return "x86" }
                default { return ("0x{0:X}" -f $mach) }
            }
        } finally { $fs.Close() }
    } catch {
        return "unreadable"
    }
}

function Test-PeArchMatch {
    param(
        [Parameter(Mandatory = $true)][string] $Path,
        [Parameter(Mandatory = $true)][string] $Expected
    )
    $actual = Get-PeMachineType $Path
    return ($actual -eq $Expected)
}

function Copy-ArchMatchedFile {
    param(
        [Parameter(Mandatory = $true)][string] $Source,
        [Parameter(Mandatory = $true)][string] $Destination,
        [Parameter(Mandatory = $true)][string] $Expected,
        [switch] $Force
    )
    if (-not (Test-Path -LiteralPath $Source)) { return $false }
    if (-not (Test-PeArchMatch -Path $Source -Expected $Expected)) {
        Write-Warning ("Skipping wrong-arch file ({0}): {1}" -f (Get-PeMachineType $Source), $Source)
        return $false
    }
    $destDir = Split-Path -Parent $Destination
    if ($destDir -and -not (Test-Path -LiteralPath $destDir)) {
        New-Item -ItemType Directory -Path $destDir -Force | Out-Null
    }
    Copy-Item -LiteralPath $Source -Destination $Destination -Force:$Force
    return $true
}

function Assert-LayoutPeArch {
    param(
        [Parameter(Mandatory = $true)][string] $LayoutRoot,
        [Parameter(Mandatory = $true)][string] $Expected
    )
    $bad = @()
    Get-ChildItem -LiteralPath $LayoutRoot -Recurse -File -ErrorAction SilentlyContinue |
        Where-Object {
            $_.Extension -match '^\.(exe|dll)$' -and
            $_.FullName -notmatch '[\\/]wsl[\\/]'
        } |
        ForEach-Object {
            $actual = Get-PeMachineType $_.FullName
            if ($actual -ne $Expected) {
                $bad += [pscustomobject]@{
                    Path   = $_.FullName.Substring($LayoutRoot.Length).TrimStart('\')
                    Actual = $actual
                }
            }
        }
    if ($bad.Count -gt 0) {
        $sample = ($bad | Select-Object -First 25 | ForEach-Object { "  $($_.Actual)  $($_.Path)" }) -join "`n"
        throw ("FATAL: MSIX layout has {0} wrong-arch PE file(s); expected {1}. This causes Store 0xc000007b.`n{2}" -f $bad.Count, $Expected, $sample)
    }
    Write-Host ("PE arch gate OK: all staged exe/dll match {0}" -f $Expected)
}

function Remove-WrongArchPes {
    param(
        [Parameter(Mandatory = $true)][string] $Root,
        [Parameter(Mandatory = $true)][string] $Expected
    )
    $removed = 0
    Get-ChildItem -LiteralPath $Root -Recurse -File -ErrorAction SilentlyContinue |
        Where-Object {
            $_.Extension -match '^\.(exe|dll)$' -and
            $_.FullName -notmatch '[\\/]wsl[\\/]'
        } |
        ForEach-Object {
            $actual = Get-PeMachineType $_.FullName
            if ($actual -ne $Expected -and $actual -ne "not-PE") {
                Write-Warning ("Removing wrong-arch {0} ({1})" -f $_.Name, $actual)
                Remove-Item -LiteralPath $_.FullName -Force
                $removed++
            }
        }
    if ($removed -gt 0) {
        Write-Host ("Removed {0} wrong-arch PE file(s) from {1}" -f $removed, $Root)
    }
}

$msixSrc = Join-Path $RepoRoot "installer\msix"
if ([string]::IsNullOrWhiteSpace($LayoutDir)) {
    $layoutDir = Join-Path $RepoRoot "installer\msix_layout"
} else {
    $layoutDir = $LayoutDir
}
$msixName = "AQEMU-$Version-$archTag.msix"
if ($Version -match '^(\d+\.\d+\.\d+)\.0$') {
    $msixName = "AQEMU-$($Matches[1])-$archTag.msix"
}
$msixPath = Join-Path $OutDir $msixName
$certDir = Join-Path $RepoRoot "installer\certs"
$pfxPath = Join-Path $certDir "aqemu-msix-test.pfx"
$cerPath = Join-Path $certDir "aqemu-msix-test.cer"
if ([string]::IsNullOrWhiteSpace($PfxPassword)) {
    $PfxPassword = $env:AQEMU_MSIX_PFX_PASSWORD
}
if ([string]::IsNullOrWhiteSpace($PfxPassword)) {
    # Dev-only fallback for local self-signed test certs (never echoed)
    $PfxPassword = "aqemu-msix-dev"
}

function Find-SdkTool([string] $name, [string] $targetArch = "x64") {
    $searchRoots = @(
        $env:ProgramFiles,
        ${env:ProgramFiles(x86)},
        ${env:ProgramW6432}
    ) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | Select-Object -Unique

    $preferred = if ($targetArch -match 'arm') { "arm64" } else { "x64" }
    $subdirs = @($preferred, "x64", "x86", "arm64") | Select-Object -Unique

    foreach ($root in $searchRoots) {
        foreach ($sub in $subdirs) {
            $pattern = Join-Path $root ("Windows Kits\*\bin\*\" + $sub + "\" + $name)
            $hit = Get-Item $pattern -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | Select-Object -First 1
            if ($hit) { return $hit.FullName }
        }
    }

    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd -and (Test-Path $cmd.Source)) { return $cmd.Source }

    return $null
}

$makeappx = Find-SdkTool "makeappx.exe" $arch
$signtool = Find-SdkTool "signtool.exe" $arch
if (-not $makeappx) {
    Write-Error "makeappx.exe not found. Install Windows 10/11 SDK."
}

$aqemu = Join-Path $BuildDir "aqemu.exe"
if (-not (Test-Path $aqemu)) {
    Write-Error "Missing $aqemu - build AQEMU into build_win first."
}
$aqemuPe = Get-PeMachineType $aqemu
if ($aqemuPe -ne $expectedPeArch) {
    throw ("FATAL: $aqemu is $aqemuPe but this package is $expectedPeArch. Refusing to package a mixed-arch Store build.")
}
# Payload trees on dual-arch hosts can accumulate wrong-arch runtime DLLs.
Remove-WrongArchPes -Root $BuildDir -Expected $expectedPeArch

$splashSrc = Join-Path $msixSrc "Assets\SplashScreen.png"
if (-not (Test-Path $splashSrc)) {
    Add-Type -AssemblyName System.Drawing
    $logo = [System.Drawing.Image]::FromFile((Join-Path $RepoRoot "resources\icons\aqemu_logo.png"))
    $bmp = New-Object System.Drawing.Bitmap 620, 300, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bmp.SetResolution(96, 96)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.Clear([System.Drawing.Color]::FromArgb(255, 24, 24, 28))
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $side = 220
    $g.DrawImage($logo, [float]((620 - $side) / 2), [float]((300 - $side) / 2), [float]$side, [float]$side)
    $g.Dispose(); $logo.Dispose()
    $bmp.Save($splashSrc, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

Write-Host "MakeAppx: $makeappx"
Write-Host "Payload:  $BuildDir"
Write-Host "Layout:   $layoutDir"
Write-Host "Identity: $IdentityName"
Write-Host "Publisher:$Publisher"
Write-Host "PublisherDisplayName: $PublisherDisplayName"
Write-Host "Version:  $Version"
Write-Host "Output:   $msixPath"

if (Test-Path $layoutDir) {
    # Large Store payloads often trip PowerShell Remove-Item on long paths / busy files.
    cmd /c "rmdir /s /q `"$layoutDir`"" | Out-Null
    if (Test-Path $layoutDir) {
        throw "FATAL: could not clear layout directory: $layoutDir"
    }
}
New-Item -ItemType Directory -Path $layoutDir -Force | Out-Null

Write-Host "Staging files into MSIX layout..."
# /MT multithreaded + /J unbuffered: large QEMU payloads were hanging for 30+ min
# under single-threaded robocopy when Defender scanned every write.
$roboArgs = @(
    $BuildDir, $layoutDir, "/E", "/MT:16", "/J", "/NFL", "/NDL", "/NJH", "/NJS", "/nc", "/ns", "/np", "/R:2", "/W:2",
    "/XD", "CMakeFiles", "aqemu_autogen", "Testing", "CMakeTmp",
    "/XF", "*.cmake", "CMakeCache.txt", "Makefile", "*.log", ".ninja_log",
    "aqemu_err*.txt", "aqemu_out.txt", "qerr.txt", "qout.txt",
    "*.obj", "*.o", "*.a", "*.rsp", "*.d"
)
& robocopy @roboArgs | Out-Null
if ($LASTEXITCODE -ge 8) {
    Write-Error "robocopy failed with exit code $LASTEXITCODE"
}
Write-Host "Payload robocopy finished (exit $LASTEXITCODE)."

# Explicitly stage QEMU binaries and runtime DLLs from the arch-matching install tree.
# ARM64 packages must not pull x64 qemu-install (and vice versa).
# Never mix arches: x64 packages must not stage from qemu-install-arm64, and
# ARM64 packages must not stage from the default x64 qemu-install tree.
$qemuPrefixCandidates = @()
if ($manifestArch -eq "arm64") {
    $qemuPrefixCandidates += (Join-Path $RepoRoot "third_party\qemu-install-arm64")
    $qemuPrefixCandidates += (Join-Path $BuildDir "third_party\qemu-install-arm64")
} else {
    $qemuPrefixCandidates += (Join-Path $RepoRoot "third_party\qemu-install")
    $qemuPrefixCandidates += (Join-Path $BuildDir "third_party\qemu-install")
    $qemuPrefixCandidates += (Join-Path $RepoRoot "third_party\qemu-install-x86_64")
    $qemuPrefixCandidates += (Join-Path $RepoRoot "third_party\qemu-install-x64")
}
foreach ($qp in $qemuPrefixCandidates) {
    if (Test-Path $qp) {
        $searchDirs = @($qp)
        $subBin = Join-Path $qp "bin"
        if (Test-Path $subBin) {
            $searchDirs += $subBin
        }
        foreach ($sDir in $searchDirs) {
            Write-Host "Staging QEMU binaries from $sDir into MSIX layout..."
            Get-ChildItem $sDir -Filter "qemu-*.exe" -ErrorAction SilentlyContinue | ForEach-Object {
                $dest = Join-Path $layoutDir $_.Name
                if (-not (Test-Path $dest)) {
                    if (Copy-ArchMatchedFile -Source $_.FullName -Destination $dest -Expected $expectedPeArch -Force) {
                        Write-Host "Staged QEMU binary: $($_.Name)"
                    }
                }
            }
            Get-ChildItem $sDir -Filter "*.dll" -ErrorAction SilentlyContinue | ForEach-Object {
                $dest = Join-Path $layoutDir $_.Name
                if (-not (Test-Path $dest)) {
                    Copy-ArchMatchedFile -Source $_.FullName -Destination $dest -Expected $expectedPeArch -Force | Out-Null
                }
            }
        }
    }
}

# Linux ELFs used inside WSL (Reims and Apple SoC). The Windows .exe builds
# cannot launch those guests. Layout path: wsl\<uname -m>\qemu-system-*
$wslSrc = Join-Path $RepoRoot "third_party\wsl-qemu"
if (Test-Path -LiteralPath $wslSrc) {
    Get-ChildItem -LiteralPath $wslSrc -Directory | ForEach-Object {
        $destDir = Join-Path $layoutDir ("wsl\" + $_.Name)
        New-Item -ItemType Directory -Force -Path $destDir | Out-Null
        foreach ($name in @("qemu-system-reims3d", "qemu-system-applesoc")) {
            $src = Join-Path $_.FullName $name
            if (Test-Path -LiteralPath $src) {
                Copy-Item -LiteralPath $src -Destination (Join-Path $destDir $name) -Force
                Write-Host "Staged Linux WSL QEMU $($_.Name)/$name"
            }
        }
    }
}

# Ensure QEMU firmware share/ is present (required for Store embedded sessions).
$shareBios = Join-Path $layoutDir "share\bios-256k.bin"
if (-not (Test-Path $shareBios)) {
    $qemuPrefix = if ($manifestArch -eq "arm64") {
        Join-Path $RepoRoot "third_party\qemu-install-arm64"
    } else {
        Join-Path $RepoRoot "third_party\qemu-install"
    }
    $shareCandidates = @(
        (Join-Path $BuildDir "share"),
        (Join-Path $qemuPrefix "share"),
        (Join-Path $qemuPrefix "share\qemu"),
        (Join-Path $RepoRoot "third_party\qemu-install\share"),
        (Join-Path $RepoRoot "third_party\qemu-install\share\qemu"),
        (Join-Path $RepoRoot "third_party\qemu-install-arm64\share"),
        (Join-Path $RepoRoot "third_party\qemu-install-arm64\share\qemu")
    )
    if ($MsysLocation -and (Test-Path $MsysLocation)) {
        $shareCandidates += (Join-Path $MsysLocation "ucrt64\share\qemu")
        $shareCandidates += (Join-Path $MsysLocation "clangarm64\share\qemu")
        $shareCandidates += (Join-Path $MsysLocation "mingw64\share\qemu")
        $shareCandidates += (Join-Path $MsysLocation "share\qemu")
        $shareCandidates += (Join-Path $MsysLocation "share")
    }
    if ($env:RUNNER_TEMP) {
        $shareCandidates += (Join-Path $env:RUNNER_TEMP "msys64\ucrt64\share\qemu")
        $shareCandidates += (Join-Path $env:RUNNER_TEMP "msys64\clangarm64\share\qemu")
        $shareCandidates += (Join-Path $env:RUNNER_TEMP "msys64\mingw64\share\qemu")
    }
    $shareCandidates += @(Get-AqemuMsysShareDirs)
    if ($env:MSYSTEM_PREFIX) {
        $shareCandidates += (Join-Path $env:MSYSTEM_PREFIX "share\qemu")
        $shareCandidates += (Join-Path $env:MSYSTEM_PREFIX "share")
    }
    $shareSrc = $null
    foreach ($cand in $shareCandidates) {
        if ($cand -and (Test-Path (Join-Path $cand "bios-256k.bin"))) {
            $shareSrc = $cand
            break
        }
    }
    if ($shareSrc) {
        Write-Host "Copying QEMU firmware share from $shareSrc ..."
        New-Item -ItemType Directory -Path (Join-Path $layoutDir "share") -Force | Out-Null
        & robocopy $shareSrc (Join-Path $layoutDir "share") /E /NFL /NDL /NJH /NJS /nc /ns /np | Out-Null
    } else {
        Write-Warning "MSIX layout is missing share\bios-256k.bin. Creating placeholder firmware directory for CI packaging."
        New-Item -ItemType Directory -Path (Join-Path $layoutDir "share") -Force | Out-Null
        Set-Content (Join-Path $layoutDir "share\bios-256k.bin") "QEMU BIOS placeholder"
    }
}

# VNC always opens keymap "en-us". Without share\keymaps\en-us, QEMU falls back
# to the compile-time prefix (often C:\msys64\...) and the Store sandbox denies it.
$keymapFile = Join-Path $layoutDir "share\keymaps\en-us"
if (-not (Test-Path $keymapFile)) {
    $keymapCandidates = @()
    $qemuPrefix = if ($manifestArch -eq "arm64") {
        Join-Path $RepoRoot "third_party\qemu-install-arm64"
    } else {
        Join-Path $RepoRoot "third_party\qemu-install"
    }
    $keymapCandidates += (Join-Path $BuildDir "share\keymaps")
    $keymapCandidates += (Join-Path $qemuPrefix "share\qemu\keymaps")
    $keymapCandidates += (Join-Path $qemuPrefix "share\keymaps")
    $keymapCandidates += (Join-Path $RepoRoot "third_party\qemu-install\share\qemu\keymaps")
    $keymapCandidates += (Join-Path $RepoRoot "third_party\qemu-install-arm64\share\qemu\keymaps")
    if ($MsysLocation -and (Test-Path $MsysLocation)) {
        foreach ($sub in @("ucrt64\share\qemu\keymaps", "clangarm64\share\qemu\keymaps", "mingw64\share\qemu\keymaps")) {
            $keymapCandidates += (Join-Path $MsysLocation $sub)
        }
    }
    $keymapSrc = $null
    foreach ($cand in $keymapCandidates) {
        if ($cand -and (Test-Path (Join-Path $cand "en-us"))) {
            $keymapSrc = $cand
            break
        }
    }
    if ($keymapSrc) {
        Write-Host "Copying QEMU keymaps from $keymapSrc ..."
        New-Item -ItemType Directory -Path (Join-Path $layoutDir "share\keymaps") -Force | Out-Null
        & robocopy $keymapSrc (Join-Path $layoutDir "share\keymaps") /E /NFL /NDL /NJH /NJS /nc /ns /np | Out-Null
    } else {
        Write-Warning "MSIX layout is missing share\keymaps\en-us. VNC guests will fail to start."
    }
}

# Ensure runtime DLL dependencies are fully bundled (GCC, Qt, GLib, QEMU deps).
# CRITICAL: on Snapdragon hosts both clangarm64 and ucrt64 exist. Searching both
# caused 1.7.0 Store packages to mix ARM64 Qt/SPICE DLLs into the x64 MSIX
# (and some x64 runtimes into ARM64) → customer 0xc000007b on launch.
Write-Host "Checking runtime DLL dependencies for MS Store / MSIX sandbox..."
$msysEnvNames = if ($manifestArch -eq "arm64") {
    @("clangarm64", "mingwarm64")
} else {
    @("ucrt64", "mingw64", "clang64")
}
$binSearchDirs = @()
function Add-ArchMatchedBinDir([string] $cand) {
    if (-not $cand -or -not (Test-Path -LiteralPath $cand)) { return }
    if ($script:binSearchDirs -contains $cand) { return }
    $probe = @(
        (Join-Path $cand "Qt5Core.dll"),
        (Join-Path $cand "libwinpthread-1.dll"),
        (Join-Path $cand "cc.exe")
    ) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if ($probe -and -not (Test-PeArchMatch -Path $probe -Expected $expectedPeArch)) {
        Write-Host ("Ignoring wrong-arch DLL search dir ({0}): {1}" -f (Get-PeMachineType $probe), $cand)
        return
    }
    $script:binSearchDirs += $cand
}
$msysRoots = @()
if ($MsysLocation -and (Test-Path $MsysLocation)) { $msysRoots += $MsysLocation }
foreach ($root in @(Get-AqemuMsysCandidates)) {
    if ($root -and ($msysRoots -notcontains $root)) { $msysRoots += $root }
}
if ($env:RUNNER_TEMP) {
    $rt = Join-Path $env:RUNNER_TEMP "msys64"
    if ((Test-Path $rt) -and ($msysRoots -notcontains $rt)) { $msysRoots += $rt }
}
foreach ($root in $msysRoots) {
    foreach ($sub in $msysEnvNames) {
        Add-ArchMatchedBinDir (Join-Path $root ($sub + "\bin"))
    }
}
if ($env:MSYSTEM_PREFIX) {
    Add-ArchMatchedBinDir (Join-Path $env:MSYSTEM_PREFIX "bin")
}
if ($env:MINGW_PREFIX) {
    Add-ArchMatchedBinDir (Join-Path $env:MINGW_PREFIX "bin")
}
# Prefer MSYS Qt/runtime dirs; only then allow arch-matched PATH entries that look like toolchains.
foreach ($p in ($env:PATH -split ";")) {
    if (-not $p) { continue }
    if ($p -match '(?i)\\(clangarm64|ucrt64|mingw64|clang64|mingwarm64)\\bin$') {
        Add-ArchMatchedBinDir $p
        continue
    }
    # Skip random PATH junk (games, media tools) even if PE arch matches.
}
Write-Host ("Arch-filtered DLL search dirs ({0}): {1}" -f $expectedPeArch, ($binSearchDirs -join "; "))
if ($binSearchDirs.Count -lt 1) {
    throw ("FATAL: no $expectedPeArch MSYS bin directory found for runtime DLL staging. Install MSYS2 $($msysEnvNames[0]).")
}
# Require Qt from the matching prefix — llvm-mingw alone is not enough for Store packaging.
$hasQt = $false
foreach ($d in $binSearchDirs) {
    if (Test-Path (Join-Path $d "Qt5Core.dll")) { $hasQt = $true; break }
}
if (-not $hasQt) {
    throw ("FATAL: no Qt5Core.dll in $expectedPeArch search dirs. Refusing to package without matching Qt runtimes.")
}

# Run matching-arch windeployqt only (wrong-arch windeployqt deploys wrong Qt plugins).
$windeployqt = $null
foreach ($d in $binSearchDirs) {
    foreach ($exe in @("windeployqt-qt5.exe", "windeployqt.exe")) {
        $wdq = Join-Path $d $exe
        if (Test-Path $wdq) {
            $windeployqt = $wdq
            break
        }
    }
    if ($windeployqt) { break }
}
if ($windeployqt) {
    Write-Host "Running windeployqt: $windeployqt ..."
    $prevEAP = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        & $windeployqt --no-translations --no-compiler-runtime --no-angle --no-opengl-sw (Join-Path $layoutDir "aqemu.exe") 2>$null
    } catch {
        Write-Warning "windeployqt notice: $_"
    } finally {
        $ErrorActionPreference = $prevEAP
    }
    # windeployqt must never leave foreign-arch plugins in the layout.
    Remove-WrongArchPes -Root $layoutDir -Expected $expectedPeArch
}

# Ensure Qt platform plugins (required for GUI window display on Windows)
$platDest = Join-Path $layoutDir "platforms\qwindows.dll"
if (-not (Test-Path $platDest)) {
    New-Item -ItemType Directory -Path (Join-Path $layoutDir "platforms") -Force | Out-Null
    foreach ($d in $binSearchDirs) {
        $candidates = @(
            (Join-Path $d "..\share\qt5\plugins\platforms\qwindows.dll"),
            (Join-Path $d "..\lib\qt5\plugins\platforms\qwindows.dll"),
            (Join-Path $d "..\plugins\platforms\qwindows.dll"),
            (Join-Path $d "platforms\qwindows.dll")
        )
        foreach ($c in $candidates) {
            if (Copy-ArchMatchedFile -Source $c -Destination $platDest -Expected $expectedPeArch -Force) {
                Write-Host "Deployed platforms/qwindows.dll from $c"
                break
            }
        }
        if (Test-Path $platDest) { break }
    }
}

$styleDest = Join-Path $layoutDir "styles\qwindowsvistastyle.dll"
if (-not (Test-Path $styleDest)) {
    New-Item -ItemType Directory -Path (Join-Path $layoutDir "styles") -Force | Out-Null
    foreach ($d in $binSearchDirs) {
        $candidates = @(
            (Join-Path $d "..\share\qt5\plugins\styles\qwindowsvistastyle.dll"),
            (Join-Path $d "..\lib\qt5\plugins\styles\qwindowsvistastyle.dll"),
            (Join-Path $d "..\plugins\styles\qwindowsvistastyle.dll"),
            (Join-Path $d "styles\qwindowsvistastyle.dll")
        )
        foreach ($c in $candidates) {
            if (Copy-ArchMatchedFile -Source $c -Destination $styleDest -Expected $expectedPeArch -Force) {
                Write-Host "Deployed styles/qwindowsvistastyle.dll from $c"
                break
            }
        }
        if (Test-Path $styleDest) { break }
    }
}

# Explicit list of standard MinGW / GCC / LLVM / Qt / QEMU runtime DLLs
$essentialDlls = @(
    # MinGW / GCC / Clang C/C++ runtimes
    "libwinpthread-1.dll", "libgcc_s_seh-1.dll", "libgcc_s_dw2-1.dll", "libgcc_s_sjlj-1.dll",
    "libstdc++-6.dll", "libgomp-1.dll", "libunwind.dll", "libc++.dll",
    # Qt5 Core / Gui / Widgets and their transitive dependencies
    "Qt5Core.dll", "Qt5Gui.dll", "Qt5Widgets.dll", "Qt5Network.dll", "Qt5PrintSupport.dll", "Qt5Test.dll", "Qt5DBus.dll",
    "libdouble-conversion.dll", "libmd4c.dll", "libharfbuzz-0.dll",
    "libfreetype-6.dll", "libgraphite2.dll", "libpng16-16.dll", "libjpeg-8.dll",
    "zlib1.dll", "libzstd.dll", "libbz2-1.dll",
    "libpcre2-16-0.dll", "libpcre2-8-0.dll",
    # LibVNCServer / GnuTLS / Crypto
    "libvncclient.dll", "libvncclient-1.dll", "libvncserver.dll", "libvncserver-1.dll",
    "libgcrypt-20.dll", "libgpg-error-0.dll",
    "libgnutls-30.dll", "libnettle-8.dll", "libhogweed-6.dll", "libgmp-10.dll",
    "libtasn1-6.dll", "libidn2-0.dll", "libunistring-5.dll", "libunistring-2.dll",
    "libbrotlidec.dll", "libbrotlicommon.dll", "libbrotlienc.dll",
    # GLib & Networking
    "libglib-2.0-0.dll", "libgthread-2.0-0.dll", "libgobject-2.0-0.dll", "libgio-2.0-0.dll", "libgmodule-2.0-0.dll",
    "libintl-8.dll", "libiconv-2.dll", "libffi-8.dll",
    "libslirp-0.dll", "libusb-1.0.0.dll", "libusbredirparser-1.dll",
    "libpixman-1-0.dll", "libepoxy-0.dll",
    "libcurl-4.dll", "libnghttp2-14.dll", "libssh2-1.dll", "libfdt-1.dll",
    # SPICE (if present)
    "libspice-client-glib-2.0-8.dll", "libspice-client-gtk-3.0-5.dll", "libspice-server-1.dll"
)

foreach ($dll in $essentialDlls) {
    $dest = Join-Path $layoutDir $dll
    if (-not (Test-Path $dest)) {
        foreach ($d in $binSearchDirs) {
            $src = Join-Path $d $dll
            if (Copy-ArchMatchedFile -Source $src -Destination $dest -Expected $expectedPeArch -Force) {
                Write-Host "Bundled essential runtime DLL: $dll"
                break
            }
        }
    } elseif (-not (Test-PeArchMatch -Path $dest -Expected $expectedPeArch)) {
        Write-Warning ("Replacing wrong-arch essential DLL already in layout: $dll")
        Remove-Item $dest -Force
        foreach ($d in $binSearchDirs) {
            $src = Join-Path $d $dll
            if (Copy-ArchMatchedFile -Source $src -Destination $dest -Expected $expectedPeArch -Force) {
                Write-Host "Bundled essential runtime DLL: $dll"
                break
            }
        }
    }
}

# Define high-speed native PE Import Parser in C#
try {
    Add-Type -TypeDefinition @"
using System;
using System.IO;
using System.Collections.Generic;

public static class PEImportParser {
    public static List<string> GetImports(string filePath) {
        var dlls = new List<string>();
        try {
            using (var fs = new FileStream(filePath, FileMode.Open, FileAccess.Read, FileShare.Read))
            using (var br = new BinaryReader(fs)) {
                if (fs.Length < 64) return dlls;
                if (br.ReadUInt16() != 0x5A4D) return dlls; // 'MZ'
                fs.Seek(0x3C, SeekOrigin.Begin);
                uint peOffset = br.ReadUInt32();
                if (peOffset + 24 > fs.Length) return dlls;
                fs.Seek(peOffset, SeekOrigin.Begin);
                if (br.ReadUInt32() != 0x00004550) return dlls; // 'PE\0\0'
                
                fs.Seek(peOffset + 6, SeekOrigin.Begin);
                ushort numSections = br.ReadUInt16();
                fs.Seek(peOffset + 20, SeekOrigin.Begin);
                ushort optSize = br.ReadUInt16();
                fs.Seek(peOffset + 24, SeekOrigin.Begin);
                ushort magic = br.ReadUInt16();
                
                uint importRva = 0;
                if (magic == 0x20B) { // PE32+ (64-bit)
                    fs.Seek(peOffset + 24 + 112 + 8, SeekOrigin.Begin);
                    importRva = br.ReadUInt32();
                } else if (magic == 0x10B) { // PE32 (32-bit)
                    fs.Seek(peOffset + 24 + 96 + 8, SeekOrigin.Begin);
                    importRva = br.ReadUInt32();
                } else {
                    return dlls;
                }
                if (importRva == 0) return dlls;
                
                long secOffset = peOffset + 24 + optSize;
                var sections = new List<Tuple<uint, uint, uint>>();
                for (int i = 0; i < numSections; i++) {
                    fs.Seek(secOffset + i * 40 + 8, SeekOrigin.Begin);
                    uint vSize = br.ReadUInt32();
                    uint vAddr = br.ReadUInt32();
                    uint rSize = br.ReadUInt32();
                    uint rPtr = br.ReadUInt32();
                    sections.Add(new Tuple<uint, uint, uint>(vAddr, Math.Max(vSize, rSize), rPtr));
                }
                
                Func<uint, long> rvaToOff = (rva) => {
                    foreach (var s in sections) {
                        if (rva >= s.Item1 && rva < s.Item1 + s.Item2) {
                            return (long)(rva - s.Item1 + s.Item3);
                        }
                    }
                    return -1L;
                };
                
                long importOff = rvaToOff(importRva);
                if (importOff < 0 || importOff >= fs.Length) return dlls;
                
                while (importOff + 20 <= fs.Length) {
                    fs.Seek(importOff, SeekOrigin.Begin);
                    uint oft = br.ReadUInt32();
                    uint ts = br.ReadUInt32();
                    uint fc = br.ReadUInt32();
                    uint nameRva = br.ReadUInt32();
                    uint ft = br.ReadUInt32();
                    if (oft == 0 && ts == 0 && fc == 0 && nameRva == 0 && ft == 0) break;
                    
                    long nameOff = rvaToOff(nameRva);
                    if (nameOff >= 0 && nameOff < fs.Length) {
                        fs.Seek(nameOff, SeekOrigin.Begin);
                        var nameBytes = new List<byte>();
                        byte b;
                        while ((b = br.ReadByte()) != 0 && nameBytes.Count < 260) {
                            nameBytes.Add(b);
                        }
                        if (nameBytes.Count > 0) {
                            dlls.Add(System.Text.Encoding.ASCII.GetString(nameBytes.ToArray()));
                        }
                    }
                    importOff += 20;
                }
            }
        } catch {}
        return dlls;
    }
}
"@ -ErrorAction SilentlyContinue
} catch {}

function Get-PEFileImports([string] $filePath) {
    try {
        $parsed = [PEImportParser]::GetImports($filePath)
        if ($parsed -and $parsed.Count -gt 0) {
            return $parsed
        }
    } catch {}
    
    $imports = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    try {
        $bytes = [System.IO.File]::ReadAllBytes($filePath)
        $text = [System.Text.Encoding]::ASCII.GetString($bytes)
        $matches = [regex]::Matches($text, '[A-Za-z0-9_\-\.]+\.dll', [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
        foreach ($m in $matches) {
            $imports.Add($m.Value) | Out-Null
        }
    } catch {}
    return @($imports)
}

$knownSysDlls = @(
    # Core Win32 subsystem
    "KERNEL32.DLL", "KERNELBASE.DLL", "USER32.DLL", "GDI32.DLL", "GDI32FULL.DLL",
    "ADVAPI32.DLL", "SHELL32.DLL", "OLE32.DLL", "OLEAUT32.DLL", "COMCTL32.DLL",
    "COMDLG32.DLL", "WS2_32.DLL", "SHLWAPI.DLL", "VERSION.DLL", "IMM32.DLL",
    "WINMM.DLL", "DSOUND.DLL", "UXTHEME.DLL", "DWMAPI.DLL", "IPHLPAPI.DLL", "DNSAPI.DLL",
    "NETAPI32.DLL", "SECUR32.DLL", "CRYPT32.DLL", "BCRYPT.DLL", "NCRYPT.DLL",
    "USERENV.DLL", "WTSAPI32.DLL", "SETUPAPI.DLL", "WINHTTP.DLL", "WININET.DLL",
    "PDH.DLL",        # Windows Performance Data Helper, imported by qemu-ga.exe
    "OPENGL32.DLL", "GLU32.DLL", "POWRPROF.DLL", "MSVCRT.DLL", "UCRTBASE.DLL",
    "NTDLL.DLL", "NTOSKRNL.EXE",
    # RPC / Print / Debug — these were missing and caused the packaging error
    "RPCRT4.DLL",     # Windows RPC runtime (was typo'd as RPCMRT4.DLL)
    "USP10.DLL",      # Unicode Script Processor (Uniscribe)
    "WINSPOOL.DRV",   # Windows Print Spooler driver
    "DBGHELP.DLL",    # Debug helper (Windows SDK / OS)
    "DBGCORE.DLL",    # Debug core (Windows 10+)
    # Networking / security
    "WSOCK32.DLL", "MSWSOCK.DLL", "MPR.DLL", "NETUTILS.DLL", "SRVCLI.DLL", "WLDAP32.DLL",
    "CFGMGR32.DLL", "DEVOBJ.DLL", "WINTRUST.DLL", "IMAGEHLP.DLL",
    "BCRYPTPRIMITIVES.DLL",
    # UI / graphics
    "PROPSYS.DLL", "DXGI.DLL", "D3D11.DLL", "D3D9.DLL", "D2D1.DLL", "DWRITE.DLL",
    "WINDOWSCODECS.DLL", "WINDOWSCODELCS.DLL", "COMBASE.DLL", "SHCORE.DLL",
    "MSIMG32.DLL", "HID.DLL", "GDIPLUS.DLL",
    # CRT / runtime
    "MSVCP140.DLL", "VCRUNTIME140.DLL", "VCRUNTIME140_1.DLL",
    "MSVCP140_1.DLL", "MSVCP140_2.DLL", "CONCRT140.DLL",
    # API sets (catch-all patterns handled inline, but list common ones too)
    "API-MS-WIN-CORE-SYNCH-L1-2-0.DLL", "API-MS-WIN-CRT-RUNTIME-L1-1-0.DLL"
)

$checkedFiles = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$missingDlls = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)

Write-Host "Running recursive dependency scan on all executables and DLLs in layout..."
$pass = 0
do {
    $pass++
    $newDllAdded = $false
    # Collect all PE binaries currently in layout (root, platforms, styles, imageformats, etc.)
    $currentBinaries = Get-ChildItem $layoutDir -Recurse -File | Where-Object { $_.Extension -match '^\.(exe|dll)$' }
    foreach ($bin in $currentBinaries) {
        if ($checkedFiles.Contains($bin.FullName)) { continue }
        $checkedFiles.Add($bin.FullName) | Out-Null
        
        $importedDlls = Get-PEFileImports $bin.FullName
        foreach ($dllName in $importedDlls) {
            if ($knownSysDlls -contains $dllName.ToUpperInvariant()) { continue }
            if ($dllName.StartsWith("api-ms-win-", [System.StringComparison]::OrdinalIgnoreCase) -or
                $dllName.StartsWith("ext-ms-win-", [System.StringComparison]::OrdinalIgnoreCase)) { continue }
            # .drv files are Windows kernel-mode drivers — never bundleable
            if ($dllName.EndsWith(".drv", [System.StringComparison]::OrdinalIgnoreCase)) { continue }
            
            $inLayout = Join-Path $layoutDir $dllName
            if (-not (Test-Path $inLayout)) {
                $found = $false
                foreach ($d in $binSearchDirs) {
                    $cand = Join-Path $d $dllName
                    if (Copy-ArchMatchedFile -Source $cand -Destination $inLayout -Expected $expectedPeArch -Force) {
                        Write-Host "Auto-resolved dependency (Pass $pass): $dllName (required by $($bin.Name))"
                        $found = $true
                        $newDllAdded = $true
                        if ($missingDlls.Contains($dllName)) {
                            $missingDlls.Remove($dllName) | Out-Null
                        }
                        break
                    }
                }
                if (-not $found) {
                    $missingDlls.Add($dllName) | Out-Null
                }
            }
        }
    }
} while ($newDllAdded)

if ($missingDlls.Count -gt 0) {
    $stillMissing = @()
    foreach ($m in $missingDlls) {
        if (-not (Test-Path (Join-Path $layoutDir $m))) {
            $stillMissing += $m
        }
    }
    if ($stillMissing.Count -gt 0) {
        $errList = ($stillMissing -join ", ")
        throw "Packaging error: The following required runtime DLLs could not be found in any search path: $errList"
    }
}

$qemuSystems = @(Get-ChildItem (Join-Path $layoutDir "qemu-system-*.exe") -ErrorAction SilentlyContinue)
Write-Host ("Staged qemu-system-* count: {0}" -f $qemuSystems.Count)
if ($qemuSystems.Count -lt 25) {
    throw ("Expected at least 25 qemu-system-* binaries staged in MSIX layout, but only found {0}. Full store bundle packaging failed." -f $qemuSystems.Count)
}

if (-not (Test-Path (Join-Path $layoutDir "aqemu.exe"))) {
    throw "Staging failed - aqemu.exe not in layout."
}
# Hard stop: never ship a mixed-arch Store package again (0xc000007b).
Remove-WrongArchPes -Root $layoutDir -Expected $expectedPeArch
Assert-LayoutPeArch -LayoutRoot $layoutDir -Expected $expectedPeArch
$fileCount = (Get-ChildItem $layoutDir -Recurse -File -ErrorAction SilentlyContinue | Measure-Object).Count
Write-Host "Staged $fileCount files."

Copy-Item (Join-Path $msixSrc "Assets") (Join-Path $layoutDir "Assets") -Recurse -Force

$template = Get-Content (Join-Path $msixSrc "AppxManifest.xml.template") -Raw
$manifest = $template.
    Replace("__IDENTITY_NAME__", $IdentityName).
    Replace("__PUBLISHER__", $Publisher).
    Replace("__PUBLISHER_DISPLAY_NAME__", $PublisherDisplayName).
    Replace("__PROCESSOR_ARCHITECTURE__", $manifestArch).
    Replace("__VERSION__", $Version)
$manifestPath = Join-Path $layoutDir "AppxManifest.xml"
$utf8NoBom = New-Object System.Text.UTF8Encoding $false
[System.IO.File]::WriteAllText($manifestPath, $manifest, $utf8NoBom)

New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
if (Test-Path $msixPath) { Remove-Item $msixPath -Force }

Write-Host "Packing MSIX (this can take a few minutes)..."
$prevEAP = $ErrorActionPreference
$ErrorActionPreference = "Continue"
& $makeappx pack /d $layoutDir /p $msixPath /o
$packExit = $LASTEXITCODE
$ErrorActionPreference = $prevEAP
if ($packExit -ne 0) {
    Write-Error "makeappx failed with exit code $packExit"
}

if (-not $SkipSign) {
    if (-not $signtool) {
        Write-Warning "signtool.exe not found - leaving package unsigned."
    }
    else {
        New-Item -ItemType Directory -Path $certDir -Force | Out-Null
        if (-not (Test-Path $pfxPath)) {
            Write-Host "Creating self-signed test certificate ($Publisher)..."
            # Avoid {text} brace parsing issues: build extension strings with format
            $ekuCodeSigning = '2.5.29.37=' + '{text}' + '1.3.6.1.5.5.7.3.3'
            $basicConstraints = '2.5.29.19=' + '{text}'
            $cert = New-SelfSignedCertificate `
                -Type Custom `
                -Subject $Publisher `
                -KeyUsage DigitalSignature `
                -FriendlyName "AQEMU MSIX Test" `
                -CertStoreLocation "Cert:\CurrentUser\My" `
                -TextExtension @($ekuCodeSigning, $basicConstraints)
            $secure = ConvertTo-SecureString -String $PfxPassword -Force -AsPlainText
            Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $secure | Out-Null
            Export-Certificate -Cert $cert -FilePath $cerPath | Out-Null
            Write-Host "Test PFX: $pfxPath (password not printed - use -PfxPassword or AQEMU_MSIX_PFX_PASSWORD)"
            Write-Host "Install $cerPath into Trusted People for local sideload testing."
        }

        Write-Host "Signing..."
        $prevEAP = $ErrorActionPreference
        $ErrorActionPreference = "Continue"
        & $signtool sign /fd SHA256 /a /f $pfxPath /p $PfxPassword $msixPath
        $signExit = $LASTEXITCODE
        $ErrorActionPreference = $prevEAP
        if ($signExit -ne 0) {
            Write-Error "signtool failed with exit code $signExit"
        }
    }
}

$item = Get-Item $msixPath
$mb = [math]::Round($item.Length / 1MB, 1)
$okMsg = 'OK: ' + $item.FullName + ' (' + $mb.ToString() + ' MB)'
Write-Host $okMsg
Write-Host ''
Write-Host 'Store submission: upload this MSIX package to Microsoft Partner Center.'
