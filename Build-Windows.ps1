#requires -Version 7.3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# Run the standard Windows build from an ordinary x64 PowerShell session.
[CmdletBinding()]
param(
    [string] $ToolsDirectory,
    [string] $OutputDirectory,
    [switch] $Avx2,
    [switch] $TestOnly
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne 'X64') {
    throw 'Use x64 PowerShell 7.3 or later on Windows.'
}

function Initialize-DesktopCompiler {
    $tools = Get-Command cl.exe,lib.exe -CommandType Application -ErrorAction Ignore
    if ($env:INCLUDE -and $env:LIB -and $tools.Count -eq 2) {
        if ($env:VSCMD_ARG_TGT_ARCH -and $env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
            throw 'Use an x64 Visual Studio developer shell or a fresh PowerShell session.'
        }
        return
    }
    $where = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (!(Test-Path -LiteralPath $where)) {
        throw 'Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK.'
    }
    $kits = Get-ItemPropertyValue 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots' KitsRoot10 -ErrorAction Ignore
    foreach ($vs in (& $where -products '*' -property installationPath)) {
        $compilers = Get-ChildItem "$vs\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe" -ErrorAction Ignore |
            Sort-Object FullName -Descending
        foreach ($compiler in $compilers) {
            $bin = $compiler.Directory
            $vc = $bin.Parent.Parent.Parent.FullName
            if (!(Test-Path -LiteralPath "$bin\lib.exe")) { continue }
            if ($kits -and (Test-Path -LiteralPath "$vc\lib\x64\libcmt.lib")) {
                $versions = Get-ChildItem "$kits\Lib" -Directory -Filter '10.*' -ErrorAction Ignore |
                    Sort-Object { [version]$_.Name } -Descending
                foreach ($version in $versions.Name) {
                    $lib = "$kits\Lib\$version"
                    $inc = "$kits\Include\$version"
                    if (!(Test-Path "$lib\um\x64\kernel32.lib") -or !(Test-Path "$lib\ucrt\x64\ucrt.lib")) {
                        continue
                    }
                    $env:PATH = "$bin;$env:PATH"
                    $env:LIB = "$vc\lib\x64;$lib\ucrt\x64;$lib\um\x64"
                    $env:INCLUDE = "$vc\include;$inc\ucrt;$inc\shared;$inc\um"
                    return
                }
            }
            # Some Visual Studio installations ship a self-contained SDK with Scope.
            $sdk = "$vs\SDK\ScopeCppSDK\vc15"
            if ((Test-Path "$sdk\SDK\lib\kernel32.lib") -and (Test-Path "$sdk\VC\lib\libcmt.lib")) {
                $env:PATH = "$bin;$env:PATH"
                $env:LIB = "$sdk\SDK\lib;$sdk\VC\lib"
                $env:INCLUDE = "$sdk\VC\include;$sdk\SDK\include\ucrt;$sdk\SDK\include\shared;$sdk\SDK\include\um"
                return
            }
        }
    }
    throw 'No usable x64 MSVC and SDK found. See the Windows build requirements in docs/guide/building.md.'
}

$previous = $env:PATH,$env:LIB,$env:INCLUDE
try {
    Initialize-DesktopCompiler
    & "$PSScriptRoot/scripts/setup-windows.ps1" -Build @PSBoundParameters
} finally {
    $env:PATH,$env:LIB,$env:INCLUDE = $previous
}
