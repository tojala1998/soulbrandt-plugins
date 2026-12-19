# Builds spectate.dll with clang: the one Soulbrandt's setup downloaded (found by itself), clang on PATH, or -Clang.
# -TestTools builds the test version: F8 watches the other player (or, alone, the nearest enemy) while alive, F9 moves
# to the next enemy out, a death with nobody else standing follows the nearest enemy, any death counts (not only one in
# a boss fight), and the counters are logged every 30 frames. The keys are read even when the game isn't in front, so keep that version for testing.
# -Install copies the DLL to %LOCALAPPDATA%\Soulbrandt\plugins\spectate\. The mod profile (mods\soulbrandt.me3) may
# list other mods, so this script never edits it: it prints the lines to add.
# The plugin uses no C library, so nothing but ..\include\des_plugin.h is needed (and, for -TestTools, user32's
# GetAsyncKeyState, whose import library is made here from user32.def).
# Run: powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 [-TestTools] [-Install]
param([switch]$TestTools, [string]$Clang = '', [switch]$Install)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$clang = $Clang
if (-not $clang) {
    $clang = Get-ChildItem -Path (Join-Path $env:LOCALAPPDATA 'Soulbrandt\setup-data\tools') -Directory -Filter 'llvm-*' `
        -ErrorAction SilentlyContinue | Sort-Object Name -Descending |
        ForEach-Object { Join-Path $_.FullName 'bin\clang.exe' } | Where-Object { Test-Path -LiteralPath $_ } |
        Select-Object -First 1
}
if (-not $clang) { $clang = (Get-Command clang -ErrorAction SilentlyContinue).Source }
if (-not $clang) { throw "clang not found: run Soulbrandt's setup once, install LLVM, or pass -Clang <path to clang.exe>" }
$inc = Join-Path $here '..\include'
$out = Join-Path $here 'spectate.dll'
$extra = @()
if ($TestTools) {
    $lld = Join-Path (Split-Path -Parent $clang) 'lld-link.exe'
    if (-not (Test-Path -LiteralPath $lld)) { throw "lld-link not found next to $clang" }
    $obj = Join-Path $here 'obj'
    New-Item -ItemType Directory -Force -Path $obj | Out-Null
    $u32 = Join-Path $obj 'user32.lib'
    & $lld /lib "/def:$(Join-Path $here 'user32.def')" /machine:x64 "/out:$u32" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "lld-link /lib failed ($LASTEXITCODE)" }
    $extra = @('-DSOLO_TEST=1', '-DTEST_KEYS=1', '-DVERBOSE=1', '-DBOSS_ONLY=0', $u32)
}
& $clang --target=x86_64-pc-windows-msvc -O2 -shared -ffreestanding -fno-stack-protector -fno-math-errno `
    -Wall -Wextra -Werror -nostdlib -fuse-ld=lld "-Wl,/noentry" "-Wl,/Brepro" "-I$inc" -o $out `
    (Join-Path $here 'spectate.c') @extra
if ($LASTEXITCODE -ne 0) { throw "clang failed ($LASTEXITCODE)" }
$h = (Get-FileHash -LiteralPath $out -Algorithm SHA256).Hash.ToLower()
"built $out$(if ($TestTools) { ' (test tools on)' })`nSHA-256 $h"
if ($Install) {
    $dst = Join-Path $env:LOCALAPPDATA 'Soulbrandt\plugins\spectate'
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    Copy-Item -LiteralPath $out -Destination (Join-Path $dst 'spectate.dll') -Force
    "installed to $dst"
    "If your mods\soulbrandt.me3 doesn't list it yet, add:`n[[natives]]`npath = '..\plugins\spectate\spectate.dll'"
    "Then allow it in the game's Mods screen (its SHA-256 changes with every build) and restart."
}
