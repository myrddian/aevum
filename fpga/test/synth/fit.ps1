# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [Parameter(Mandatory=$true)][string]$OutDir,
    [string]$Quartus='C:/intelFPGA_lite/23.1std/quartus/bin64'
)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force $OutDir | Out-Null
Copy-Item "$PSScriptRoot/../../sound/synth/*" $OutDir
Copy-Item "$PSScriptRoot/synth.sdc" $OutDir
Copy-Item "$PSScriptRoot/synth.qsf" $OutDir
Push-Location $OutDir
try {
    'PROJECT_REVISION = "synth"' | Set-Content -Encoding ascii synth.qpf
    foreach ($tool in 'quartus_map','quartus_fit','quartus_sta') {
        & "$Quartus/$tool.exe" synth
        if ($LASTEXITCODE -ne 0) { throw "$tool failed" }
    }
    Get-Content synth.fit.summary
    Get-Content synth.sta.summary -TotalCount 12
} finally {
    Pop-Location
}
