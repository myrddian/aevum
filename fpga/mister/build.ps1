# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [Parameter(Mandatory)] [string] $Template,
    [Parameter(Mandatory)] [string] $Build,
    [string] $Quartus = "quartus_sh",
    [switch] $FastFit,
    [switch] $CompactV2,
    [switch] $SplitNative,
    [ValidateSet(8,12)] [int] $PpGroups = 8,
    [switch] $ClockWait,
    [ValidateRange(1,2147483647)] [int] $PlacementSeed = 1
)
$ErrorActionPreference = "Stop"
if ($SplitNative -and !$CompactV2) {throw "SplitNative requires CompactV2"}
if ($CompactV2 -and $ClockWait) {throw "Compact V2 has no clock wait instruction"}
if (!$CompactV2 -and $PSBoundParameters.ContainsKey("PlacementSeed")) {
    throw "PlacementSeed requires CompactV2"
}
$revision = "d6324f239f43d3b357ddcd82326e10533e32af6e"
$fpga = Split-Path -Parent $PSScriptRoot
$Template = (Resolve-Path -LiteralPath $Template).Path
$Build = [IO.Path]::GetFullPath($Build)
if (Test-Path -LiteralPath $Build) {throw "Use a fresh build directory: $Build"}
New-Item -ItemType Directory -Path $Build | Out-Null
$archive = Join-Path $Build framework.tar
git -C $Template archive --format=tar --output=$archive $revision sys rtl/pll rtl/pll.v rtl/pll.qip Template.qsf LICENSE
if ($LASTEXITCODE) {throw "MiSTer template export failed"}
tar -xf $archive -C $Build
if ($LASTEXITCODE) {throw "MiSTer template extraction failed"}
# The upstream selector uses Quartus's major version. 23.1 accepts the 17.x IP manifest.
Copy-Item -LiteralPath (Join-Path $Build sys/pll_q17.qip) -Destination (Join-Path $Build sys/pll_q23.qip)
Copy-Item -LiteralPath (Join-Path $Build Template.qsf) -Destination (Join-Path $Build CONS32.qsf)
if ($ClockWait) {
    $macro = "`nset_global_assignment -name VERILOG_MACRO CONS32_CLOCK_WAIT"
    Add-Content -LiteralPath (Join-Path $Build CONS32.qsf) -Value $macro
}
if ($FastFit) {
    $settings = Join-Path $Build CONS32.qsf
    $qsf = [IO.File]::ReadAllText($settings)
    $standard = 'FITTER_EFFORT "STANDARD FIT"'
    if (!$qsf.Contains($standard)) {throw "Pinned template lacks the expected fitter assignment"}
    [IO.File]::WriteAllText($settings, $qsf.Replace($standard, 'FITTER_EFFORT "FAST FIT"'))
}
[IO.File]::WriteAllText((Join-Path $Build CONS32.qpf), 'PROJECT_REVISION = "CONS32"' + [char]10)
if ($CompactV2) {
    $settings = Join-Path $Build CONS32.qsf
    $qsf = [IO.File]::ReadAllText($settings)
    $fb = 'set_global_assignment -name VERILOG_MACRO "MISTER_FB=1"'
    if (!$qsf.Contains("#$fb")) {throw "Pinned template lacks the framebuffer switch"}
    # Keep the CP's registered issue boundary through physical synthesis.
    # Build 47 exposed walker-to-PP and walker-to-blitter paths after retiming.
    $retiming = 'set_global_assignment -name PHYSICAL_SYNTHESIS_REGISTER_RETIMING'
    if (!$qsf.Contains("$retiming ON")) {throw "Pinned template lacks the register retiming switch"}
    $qsf = $qsf.Replace("$retiming ON", "$retiming OFF")
    # A synthesis comparison only. Both sizes expose the same guest contract.
    if ($PpGroups -eq 8) {
        $qsf += [Environment]::NewLine + 'set_global_assignment -name VERILOG_MACRO "PP_EIGHT=1"'
    }
    if ($SplitNative) {
        $qsf += [Environment]::NewLine + 'set_global_assignment -name VERILOG_MACRO "CONS32_SPLIT_NATIVE=1"'
    }
    # Keep the memory, video, graphics and CPU clocks on global networks.
    # On a regional clock, the SDRAM I/O registers cannot pack into their pin cells.
    foreach ($clock in 0..3) {
        $qsf += [Environment]::NewLine + 'set_instance_assignment -name GLOBAL_SIGNAL "GLOBAL CLOCK" ' +
            "-to `"emu:emu|altera_pll:mem_pll|outclk_wire[$clock]`""
    }
    # Keep the pinned template intact. Change only the generated project's placement seed.
    $seed = 'set_global_assignment -name SEED'
    if (($qsf -split "\r?\n") -notcontains "$seed 1") {throw "Pinned template lacks the expected placement seed"}
    $qsf = $qsf.Replace("$seed 1", "$seed $PlacementSeed")
    [IO.File]::WriteAllText($settings, $qsf.Replace("#$fb", $fb))
    & python -B (Join-Path $PSScriptRoot compact.py) $Build
    if ($LASTEXITCODE) {throw "Compact V2 staging failed. Build build/font8x16.bin first."}
} else {
    $core = New-Item -ItemType Directory -Path (Join-Path $Build core)
    foreach ($dir in @("processor", "memory", "sound", "io", "mister")) {
        Copy-Item -LiteralPath (Join-Path $fpga $dir) -Destination $core.FullName -Recurse
    }
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot files.qip) -Destination $Build
}
Push-Location $Build
try {
    & $Quartus --flow compile CONS32
    if ($LASTEXITCODE) {throw "Quartus compilation failed"}
    if (!(Test-Path -LiteralPath output_files/CONS32.rbf)) {throw "Quartus did not emit CONS32.rbf"}
    & $Quartus -t (Join-Path $PSScriptRoot check-board-pins.tcl) $Build
    if ($LASTEXITCODE) {throw "MiSTer board pin check failed"}
    $sta = Join-Path (Split-Path -Parent (Get-Command $Quartus).Source) "quartus_sta.exe"
    $failures = @()
    if ($CompactV2) {
        & $sta -t (Join-Path $PSScriptRoot report-violations.tcl) $Build
        if ($LASTEXITCODE) {throw "Timing endpoint report failed"}
        & python -B (Join-Path $PSScriptRoot violations.py) $Build
        if ($LASTEXITCODE) {throw "Timing endpoint grouping failed"}
        # A successful compile can still leave negative timing slack.
        if (Import-Csv -LiteralPath output_files/violation-groups.tsv -Delimiter "`t") {
            $failures += "Timing failed. Inspect output_files/violation-groups.tsv."
        }
        & $sta -t (Join-Path $PSScriptRoot report-audio.tcl) $Build
        if ($LASTEXITCODE) {$failures += "Audio path check failed. Inspect output_files/audio-paths.tsv."}
        & $sta -t (Join-Path $PSScriptRoot report-isolation.tcl) $Build
        if ($LASTEXITCODE) {$failures += "Device isolation check failed. Inspect output_files/isolation.tsv."}
    }
    & $sta -t (Join-Path $PSScriptRoot report-sdram.tcl) $Build
    if ($LASTEXITCODE) {$failures += "SDRAM timing check failed. Inspect output_files/sdram-paths.rpt and sdram-pins.tsv."}
    if ($failures.Count) {throw ($failures -join [Environment]::NewLine)}
} finally {Pop-Location}
