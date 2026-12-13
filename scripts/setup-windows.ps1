#requires -Version 7.3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [string] $ToolsDirectory = "$env:LOCALAPPDATA\CONS-32\tools",
    [string] $OutputDirectory,
    [switch] $Build,
    [switch] $Avx2,
    [switch] $TestOnly
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne 'X64') {
    throw 'Use x64 PowerShell 7.3 or later on Windows.'
}
if ($Avx2 -and ![System.Runtime.Intrinsics.X86.Avx2]::IsSupported) {
    throw 'This CPU cannot run the AVX2 build. Omit -Avx2 for a portable x64 build.'
}

function Get-VerifiedDownload($name, $url, $expected) {
    $file = Join-Path $stage $name
    Write-Host "Downloading $name"
    curl.exe --fail --silent --show-error --location --retry 2 --proto '=https' --output $file $url
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $expected) {
        throw "SHA-256 mismatch for $name"
    }
    return $file
}

function Install-PortableTools {
    $release = 'https://github.com'
    $extractor = Get-VerifiedDownload '7zr.exe' "$release/ip7z/7zip/releases/download/26.06/7zr.exe" `
        'e80db2dad715a6c5adabe292d31ed54e11f4e9b99ca349827b50573b175891bc'
    $seven = Get-VerifiedDownload '7zip.exe' "$release/ip7z/7zip/releases/download/26.06/7z2606-x64.exe" `
        '9b697f65ecc2d9b0152f5ee96d72dde522a7827690349d9307935dacf40f42ec'
    $llvm = Get-VerifiedDownload 'llvm.exe' `
        "$release/llvm/llvm-project/releases/download/llvmorg-21.1.8/LLVM-21.1.8-win64.exe" `
        '7a5386c26497db1691f320121e5b113364dd0274b98e55f15f4dbc00c0450113'
    $odin = Get-VerifiedDownload 'odin.zip' `
        "$release/odin-lang/Odin/releases/download/dev-2026-06/odin-windows-dev-2026-06.zip" `
        'a01fb049f228e4068924047218e4635cb7c4f7d5bc7c11b1e1890022e3d44a7a'
    $xpack = "$release/xpack-dev-tools/windows-build-tools-xpack/releases/download/v4.4.1-3"
    $make = Get-VerifiedDownload 'xpack.zip' "$xpack/xpack-windows-build-tools-4.4.1-3-win32-x64.zip" `
        '113d4dfdbbc56dc9b865c9f75d38cd0da82f0d7094187e6f7a803fe6eef1d218'
    $python = Get-VerifiedDownload 'python.nupkg' `
        'https://api.nuget.org/v3-flatcontainer/python/3.12.10/python.3.12.10.nupkg' `
        '0eb85c2dfccccf1b17352de4c397f69194035b7d37149eacc16f1147d93de3b8'

    Write-Host 'Extracting verified tools'
    & $extractor e $seven "-o$stage" 7z.exe 7z.dll -y | Out-Null
    & "$stage/7z.exe" x $llvm "-o$payload/llvm" 'bin/clang-cl.exe' 'bin/llvm-profdata.exe' `
        'lib/clang/21/include/*' 'lib/clang/21/lib/windows/clang_rt.profile-x86_64.lib' -y | Out-Null
    tar.exe -xf $odin -C $payload
    tar.exe -xf $make -C $payload
    tar.exe -xf $python -C $payload tools
}

function Assert-ToolFiles([string] $directory) {
    $files = 'llvm/bin/clang-cl.exe','llvm/bin/llvm-profdata.exe','dist/odin.exe',
        'llvm/lib/clang/21/lib/windows/clang_rt.profile-x86_64.lib','tools/python.exe',
        "$makeDir/make.exe","$makeDir/busybox.exe",'dist/vendor/sdl2/SDL2.dll'
    foreach ($file in $files) {
        if (!(Test-Path -LiteralPath "$directory/$file" -PathType Leaf)) {
            throw "Missing $directory/$file. Use a fresh -ToolsDirectory to reinstall."
        }
    }
}

# Stage on the same volume so a failed download never replaces a working toolchain.
$parent = (New-Item -ItemType Directory -Path $ToolsDirectory -Force).FullName
$root = Join-Path $parent 'cons32-x64-v1'
$makeDir = 'xpack-windows-build-tools-4.4.1-3/bin'
if (!(Test-Path -LiteralPath $root)) {
    $stage = Join-Path $parent ("setup-" + [guid]::NewGuid().ToString('N'))
    $payload = (New-Item -ItemType Directory -Path "$stage/payload" -Force).FullName
    try {
        Install-PortableTools
        Assert-ToolFiles $payload
        [IO.Directory]::Move($payload, $root)
    } finally {
        $resolved = (Resolve-Path -LiteralPath $stage).Path
        if ($resolved -eq $stage -and (Split-Path $resolved -Parent) -eq $parent) {
            Remove-Item -LiteralPath $resolved -Recurse -Force
        }
    }
}
Assert-ToolFiles $root
Write-Host "Portable tools ready in $root"
if ($Build -or $Avx2 -or $TestOnly) {
    & "$PSScriptRoot/build-windows.ps1" -LlvmRoot "$root/llvm" -OdinRoot "$root/dist" `
        -BuildTools "$root/$makeDir" -Python "$root/tools/python.exe" `
        -OutputDirectory $OutputDirectory -Avx2:$Avx2 -TestOnly:$TestOnly
}
