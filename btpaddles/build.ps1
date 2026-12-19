# Builds btpaddles.dll with clang: the one Soulbrandt's setup downloaded (found by itself), clang on PATH, or -Clang.
# The plugin uses no C library, only kernel32, hid and setupapi; their import libraries are made here from the few
# names it uses (lld-link /lib /def), so no Windows SDK is needed. -Install copies the DLL to
# %LOCALAPPDATA%\Soulbrandt\plugins\btpaddles\. The mod profile (mods\soulbrandt.me3) may list other mods, so this
# script never edits it: it prints the lines to add.
# Run: powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 [-Install]
param([string]$Clang = '', [switch]$Install)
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
$lld = Join-Path (Split-Path -Parent $clang) 'lld-link.exe'
if (-not (Test-Path -LiteralPath $lld)) { throw "lld-link.exe not found beside $clang" }

# Import libraries for the functions the plugin calls.
$obj = Join-Path $here 'obj'
New-Item -ItemType Directory -Force -Path $obj | Out-Null
$defs = [ordered]@{
    kernel32 = 'CreateThread', 'CreateFileW', 'CloseHandle', 'Sleep'
    hid      = 'HidD_GetHidGuid', 'HidD_GetAttributes', 'HidD_GetFeature', 'HidD_GetPreparsedData', 'HidD_FreePreparsedData', 'HidP_GetCaps'
    setupapi = 'SetupDiGetClassDevsW', 'SetupDiEnumDeviceInterfaces', 'SetupDiGetDeviceInterfaceDetailW', 'SetupDiDestroyDeviceInfoList'
}
$libs = @()
foreach ($dll in $defs.Keys) {
    $def = Join-Path $obj "$dll.def"
    (@("LIBRARY $dll.dll", 'EXPORTS') + $defs[$dll]) | Set-Content -LiteralPath $def -Encoding ascii
    $lib = Join-Path $obj "$dll.lib"
    & $lld /lib /nologo /machine:x64 "/def:$def" "/out:$lib"
    if ($LASTEXITCODE -ne 0) { throw "lld-link /lib failed for $dll ($LASTEXITCODE)" }
    $libs += $lib
}

$inc = Join-Path $here '..\include'
$out = Join-Path $here 'btpaddles.dll'
& $clang --target=x86_64-pc-windows-msvc -O2 -shared -ffreestanding -fno-stack-protector -fno-builtin `
    -Wall -Wextra -Werror -nostdlib -fuse-ld=lld "-Wl,/noentry" "-Wl,/Brepro" "-I$inc" -o $out `
    (Join-Path $here 'btpaddles.c') @libs
if ($LASTEXITCODE -ne 0) { throw "clang failed ($LASTEXITCODE)" }
Remove-Item -LiteralPath (Join-Path $here 'btpaddles.lib'), (Join-Path $here 'btpaddles.exp') -ErrorAction SilentlyContinue
$h = (Get-FileHash -LiteralPath $out -Algorithm SHA256).Hash.ToLower()
"built $out`nSHA-256 $h"
if ($Install) {
    $dst = Join-Path $env:LOCALAPPDATA 'Soulbrandt\plugins\btpaddles'
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    Copy-Item -LiteralPath $out -Destination (Join-Path $dst 'btpaddles.dll') -Force
    "installed to $dst"
    "If $env:LOCALAPPDATA\Soulbrandt\mods\soulbrandt.me3 doesn't list it yet, add (see README.md):"
    ""
    "[[natives]]"
    "path = '..\plugins\btpaddles\btpaddles.dll'"
    ""
    "then allow it in the game's Mods screen (again whenever the DLL changes)."
}
