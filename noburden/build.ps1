# Builds noburden.dll with clang: the one Soulbrandt's setup downloaded (found by itself), clang on PATH, or -Clang.
# -Limit sets the item-burden limit (default 9999), -RingStr the Ring of Herculean Strength's Strength bonus (default 5,
# 0 = off). -Install copies the DLL and noburden.json to %LOCALAPPDATA%\Soulbrandt\plugins\noburden\. The mod
# profile (mods\soulbrandt.me3) may list other mods, so this script never edits it: it prints the lines to add.
# The plugin uses no C library, so nothing but ..\include\des_plugin.h is needed.
# Run: powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 [-Install]
param([double]$Limit = 9999, [int]$RingStr = 5, [string]$Clang = '', [switch]$Install)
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
$out = Join-Path $here 'noburden.dll'
if (-not ($Limit -ge 1 -and $Limit -le 100000000)) { throw "-Limit must be between 1 and 100000000" }
if ($RingStr -lt 0 -or $RingStr -gt 50) { throw "-RingStr must be between 0 and 50" }
$lim = $Limit.ToString('0.0###', [Globalization.CultureInfo]::InvariantCulture) + 'f'
& $clang --target=x86_64-pc-windows-msvc -O2 -shared -ffreestanding -fno-stack-protector -fno-math-errno `
    -Wall -Wextra -Werror -nostdlib -fuse-ld=lld "-Wl,/noentry" "-Wl,/Brepro" "-I$inc" "-DNOBURDEN_LIMIT=$lim" `
    "-DRING_STR_BONUS=${RingStr}u" -o $out (Join-Path $here 'noburden.c')
if ($LASTEXITCODE -ne 0) { throw "clang failed ($LASTEXITCODE)" }
$h = (Get-FileHash -LiteralPath $out -Algorithm SHA256).Hash.ToLower()
"built $out (limit $lim, ring +$RingStr Strength)`nSHA-256 $h"
# noburden.json: the settings this build has, for tools such as save editors (the game ignores it; not a library,
# so it isn't part of what the Mods screen allows). dllSha256 lets a tool tell the JSON belongs to this DLL.
$json = Join-Path $here 'noburden.json'
[ordered]@{ plugin = 'noburden'; itemBurdenLimit = $Limit; herculeanRingId = 101; herculeanStrBonus = $RingStr;
            strCap = 99; twoHandStrMultiplier = 1.5; dllSha256 = $h } | ConvertTo-Json | Set-Content -LiteralPath $json -Encoding utf8
if ($Install) {
    $dst = Join-Path $env:LOCALAPPDATA 'Soulbrandt\plugins\noburden'
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    Copy-Item -LiteralPath $out -Destination (Join-Path $dst 'noburden.dll') -Force
    Copy-Item -LiteralPath $json -Destination (Join-Path $dst 'noburden.json') -Force
    "installed to $dst"
    "If $env:LOCALAPPDATA\Soulbrandt\mods\soulbrandt.me3 doesn't list it yet, add (see README.md):"
    ""
    "[[natives]]"
    "path = '..\plugins\noburden\noburden.dll'"
    ""
    "then allow it in the game's Mods screen (again whenever the code or settings change)."
}
