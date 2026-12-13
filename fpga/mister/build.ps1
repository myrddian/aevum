# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [Parameter(Mandatory)] [string] $Template,
    [Parameter(Mandatory)] [string] $Build,
    [string] $Quartus = "quartus_sh",
    [switch] $FastFit,
    [switch] $ClockWait
)
$ErrorActionPreference = "Stop"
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
$core = New-Item -ItemType Directory -Path (Join-Path $Build core)
foreach ($dir in @("processor", "memory", "sound", "io", "mister")) {
    Copy-Item -LiteralPath (Join-Path $fpga $dir) -Destination $core.FullName -Recurse
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot files.qip) -Destination $Build
Push-Location $Build
try {
    & $Quartus --flow compile CONS32
    if ($LASTEXITCODE) {throw "Quartus compilation failed"}
    if (!(Test-Path -LiteralPath output_files/CONS32.rbf)) {throw "Quartus did not emit CONS32.rbf"}
    & $Quartus -t (Join-Path $PSScriptRoot check-board-pins.tcl) $Build
    if ($LASTEXITCODE) {throw "MiSTer board pin check failed"}
    $sta = Join-Path (Split-Path -Parent (Get-Command $Quartus).Source) "quartus_sta.exe"
    & $sta -t (Join-Path $PSScriptRoot report-sdram.tcl) $Build
    if ($LASTEXITCODE) {throw "SDRAM timing check failed. Inspect output_files/sdram-pins.tsv and the TimeQuest messages."}
} finally {Pop-Location}
