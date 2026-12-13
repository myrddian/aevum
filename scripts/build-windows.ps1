#requires -Version 7.3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [string] $OdinRoot,
    [string] $BuildTools,
    [string] $Python,
    [string] $LlvmRoot,
    [string] $OutputDirectory,
    [switch] $Avx2,
    [switch] $TestOnly
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

function Initialize-WindowsTools {
    if (!$IsWindows -or ![Environment]::Is64BitProcess) {
        throw 'Run this script from x64 Developer PowerShell on Windows.'
    }
    if ($Avx2 -and (!$LlvmRoot -or ![System.Runtime.Intrinsics.X86.Avx2]::IsSupported)) {
        throw 'The AVX2 build requires -LlvmRoot and an AVX2-capable Windows host.'
    }
    foreach ($tool in 'cl.exe','lib.exe') {
        if (!(Get-Command $tool -ErrorAction SilentlyContinue)) {
            throw "Cannot find $tool. Start an x64 Visual Studio developer shell."
        }
    }
    $bin = (New-Item -ItemType Directory -Force build/win-bin).FullName
    if ($BuildTools) {
        $env:PATH = "$BuildTools;$env:PATH"
    }
    # Native GNU Make can launch individual commands directly without sh.
    # BusyBox selects the command by the name of the executable.
    $busybox = (Get-Command busybox.exe -CommandType Application).Source
    $applets = 'awk basename cat chmod cmp cp cut date dd dirname echo grep head mkdir mktemp mv od ' +
        'printf rm sed sh sort tail touch tr uname wc xargs'
    foreach ($name in $applets.Split(' ')) {
        Copy-Item -LiteralPath $busybox -Destination "$bin/$name.exe"
    }
    if ($Python) {
        $env:PYTHONHOME = Split-Path -Parent $Python
        $env:PATH = "$env:PYTHONHOME;$env:PATH"
        Copy-Item -LiteralPath $Python -Destination "$bin/python3.exe"
    }
    $env:PATH = "$bin;$env:PATH"
    if ($OdinRoot) {
        $env:PATH = "$OdinRoot;$env:PATH"
    }
    if ($LlvmRoot) {
        $env:PATH = "$LlvmRoot\bin;$env:PATH"
        $runtime = Join-Path (& "$LlvmRoot/bin/clang-cl.exe" -print-resource-dir) 'lib/windows'
        foreach ($path in "$runtime/clang_rt.profile-x86_64.lib","$LlvmRoot/bin/llvm-profdata.exe") {
            if (!(Test-Path -LiteralPath $path)) { throw "Missing LLVM profiling dependency $path" }
        }
        $env:LIB = "$runtime;$env:LIB"
    }
    $env:TMPDIR = 'build'
    $env:SHELL = 'sh.exe'
    make.exe --version | Select-Object -First 2
    python3.exe --version
    odin.exe version
}

function Invoke-BuildStep([string] $name, [string[]] $targets) {
    Write-Host "Building $name"
    $log = "build/windows-$name.log"
    try {
        # Rebuild guest artifacts even if an older host tool had the same name.
        make.exe -B -f make/windows.mk SHELL=sh.exe "ODIN_FLAGS=$flags" -j4 @targets > $log 2>&1
    } catch {
        Get-Content $log -Tail 18 | Out-Host
        throw "Build failed. See $log"
    }
}

function Test-Desktop {
    $env:SDL_VIDEODRIVER = 'dummy'
    $env:SDL_AUDIODRIVER = 'dummy'
    sh.exe tests/integration/desktop.sh build/cons32-desktop-v1 build/cons32-disk.exe `
        build/disk-read.c32n build/devices-demo.c32n build/kernel.o
    odin.exe test simulator/desktop @($flags.Split(' ')) -strict-style -vet-tabs -disallow-do `
        -vet -o:speed -define:ODIN_TEST_THREADS=1 -out:build/desktop-test.exe
    foreach ($image in 'default','shell') {
        & ./build/cons32-desktop.exe --once --vblanks 300 --frame "build/$image.ppm" `
            --disk "build/$image.img" --disk-volatile --symbols build/kernel.o build/kernel.c32n
    }
}

function Write-WindowsPackage([string] $destination) {
    $suffix = if ($Avx2) { '-AVX2' } else { '' }
    $folder = (New-Item -ItemType Directory -Force "$destination/CONS-32 Windows$suffix").FullName
    $files = 'cons32-desktop.exe','SDL2.dll','kernel.c32n','kernel.o','default.img','shell.img'
    foreach ($file in $files) {
        Copy-Item -LiteralPath "build/$file" -Destination $folder
    }
    Copy-Item LICENSE,COPYING.LESSER -Destination $folder
    Copy-Item "$sdl/LICENSE.txt" "$folder/SDL2-LICENSE.txt"
    $template = Get-Content scripts/windows/launch.cmd -Raw
    foreach ($mode in 'Desktop','Shell') {
        $disk = if ($mode -eq 'Desktop') { 'default' } else { 'shell' }
        # Keep the original personal disk paths across package upgrades.
        $work = if ($mode -eq 'Desktop') { 'gui-work' } else { 'system-work' }
        $template.Replace('@IMAGE@',$disk).Replace('@WORK@',$work) -replace '\r?\n',"`r`n" |
            Set-Content "$folder/Start $mode.cmd" -Encoding ascii -NoNewline
    }
    Copy-Item scripts/windows/README.txt $folder
    if ($Avx2) {
        Add-Content -LiteralPath "$folder/README.txt" -Value 'This build requires an x64 processor with AVX2.'
    }
    # Package only distribution files, even when the user has saved disks here.
    $files += 'LICENSE','COPYING.LESSER','SDL2-LICENSE.txt','Start Desktop.cmd','Start Shell.cmd','README.txt'
    $paths = $files | ForEach-Object { Join-Path $folder $_ }
    Compress-Archive -LiteralPath $paths -DestinationPath "$destination/CONS-32-Windows-x64$suffix.zip" -Force
    Write-Host "Ready in $folder"
}

$previous = @{}
foreach ($key in 'PATH','LIB','PYTHONHOME','SHELL','TMPDIR','SDL_VIDEODRIVER','SDL_AUDIODRIVER') {
    $previous[$key] = [Environment]::GetEnvironmentVariable($key)
}
Push-Location "$PSScriptRoot/.."
try {
    Initialize-WindowsTools
    $sdl = Join-Path (odin.exe root) 'vendor/sdl2'
    $flags = '-collection:cons32=. -warnings-as-errors -ignore-vs-search -linker:lld'
    if (!$TestOnly) {
        Invoke-BuildStep host @('windows-host')
        # Windows resolves tool names to .exe. Tell Make the extensionless
        # Unix targets are already provided by the native host build.
        $tools = 'cons32cc','cons32-ld','cons32-lispcache','cons32-fontgen','cons32-modgen',
            'cons32-disk','cons32-microasm','cons32-native','railball/skater-art','logo-book','cons32-desktop'
        $provided = $tools | ForEach-Object { "-obuild/$_" }
        $targets = 'windows-desktop','windows-fixtures','build/kernel.c32n','build/kernel.o',
            'build/cons32-desktop-v1','build/default.img','build/shell.img'
        if ($LlvmRoot) { $targets += 'WIN_PROFILE=1' }
        if ($Avx2) { $targets += 'WIN_AVX2=1' }
        Invoke-BuildStep desktop ($provided + $targets)
        Copy-Item "$sdl/SDL2.dll" build
    }
    Test-Desktop
    if (!$TestOnly) {
        if (!$OutputDirectory) { $OutputDirectory = 'build' }
        Write-WindowsPackage $OutputDirectory
    }
} finally {
    foreach ($key in $previous.Keys) {
        [Environment]::SetEnvironmentVariable($key,$previous[$key])
    }
    Pop-Location
}
