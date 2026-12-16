# noburden: No Item-Burden Limit + Herculean Ring gives Strength (Soulbrandt plugin)

## Description
noburden removes Demon's Souls' item-burden limit (how much your inventory may weigh) in [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt), the native PC port. Pickups, story gifts and Stockpile Thomas withdrawals are never refused for weight again. The limit shows as 9999 in every menu. Equip burden (what slows your rolls) is unchanged.

With no limit, the Ring of Herculean Strength's old effect (+50% item burden) would be pointless, so the plugin turns it off and makes the ring do what its name says: **+5 Strength** while worn, in the game's weapon calculations. Your saved Strength, soul level and level-up costs never change.

It runs inside your own game only. Nothing is written to your save, and nobody else needs it installed.

## Installation instructions
0. Soulbrandt 0.2.2 or later, made from the **US disc (BLUS30443)**. On other discs the plugin does nothing.
1. Download `noburden-<version>.zip` from the Releases page, or take `noburden.dll` and `noburden.json` from the `dist` folder.
2. Open `%LOCALAPPDATA%\Soulbrandt\` (paste it into Explorer's address bar) and put both files in a new folder `plugins\noburden\`, so you have `%LOCALAPPDATA%\Soulbrandt\plugins\noburden\noburden.dll`. (The zip already has that `plugins\noburden` folder: extract it into `%LOCALAPPDATA%\Soulbrandt\`.)
3. List the plugin in your mod profile, `%LOCALAPPDATA%\Soulbrandt\mods\soulbrandt.me3`:
   - **If that file already exists** (a mod manager or another plugin made it), add these two lines at the end and change nothing else:
     ```toml
     [[natives]]
     path = '..\plugins\noburden\noburden.dll'
     ```
   - **If it doesn't exist** and your `mods` folder has no mods in `load_order.txt`, copy [`dist/soulbrandt.me3.example`](dist/soulbrandt.me3.example) to `mods\soulbrandt.me3`.
   - **If it doesn't exist but you use mods through `load_order.txt`:** careful. Once a `soulbrandt.me3` exists, Soulbrandt reads only it and ignores `load_order.txt`. List each of your mods in it as a `[[packages]]` entry too (Soulbrandt's docs/143, section 2c), or those mods turn off.
4. Start the game, open **Mods** (F1 or Settings > Mods), select **noburden.dll** under Plugins and choose **I trust it**. Restart the game.
5. Check `%LOCALAPPDATA%\Soulbrandt\logs\des.log` for `[plugin] noburden: loaded`.

To uninstall: **first get under your normal limit** (see the warning below), then remove the two `[[natives]]` lines and delete the `plugins\noburden` folder.

## Main features
- **No item-burden limit:** the limit is 9999 everywhere: the real limit, the status row and the equipment menu. It is worked out the game's own way each time, never stored in the save.
- **Ring of Herculean Strength, +5 Strength:** while the ring is worn, Strength counts +5 (up to 99) in:
  - weapon requirements, so a weapon up to 5 Strength out of reach is wielded properly;
  - attack rating and its Strength scaling (the equip menu's numbers go up);
  - two-handing: the game multiplies Strength by 1.5 there, so the ring adds +7 (the game drops the half).
- **Your character stays real:** the status screen, soul level, level-up costs, HP/MP/stamina and the save all keep your real Strength. The bonus is added only while each weapon calculation runs and is taken back before anything else (the save included) can see it.
- **Settings at build time:** `build.ps1 -Limit 999` for a lower limit, `-RingStr 3` for another bonus, `-RingStr 0` for the limit only.
- `noburden.json` beside the DLL lists the build's settings and the DLL's SHA-256, so tools such as save editors can show the same numbers.
- Open source (MIT). No game code or game files: only the game's function addresses.

## Requirements
- [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt) 0.2.2 or later (the first release with plugins). Tested on 0.2.2.
- The US disc, **BLUS30443**. The plugin checks the disc and does nothing on any other.
- Windows x64.

## Online and co-op
- Like any plugin, it keeps the session **off the official online server** (Soulbrandt's own rule for any plugin).
- **Seamless co-op still works.** Each player's limit and ring are their own. A friend who wants them installs the plugin too. Soulbrandt asks that everyone in a party has the same gameplay mods.

## Warning before removing it
The limit isn't stored in the save, so without the plugin the normal limit comes back on the next load. If you carry more than that, the game refuses **every** new item, including keys, boss souls and story gifts, so a one-off item could be lost. **Put things in Stockpile Thomas until you're under your normal limit before removing the plugin**, and back up your save.

## Known limits
- Defense isn't changed by the ring: the game works defense out from all your stats elsewhere, and the plugin leaves that alone.
- The status screen shows your real Strength (by design), so look at attack rating and requirements in the equip menu to see the ring at work.

## Building
`powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1` (add `-Install` to copy it into `%LOCALAPPDATA%\Soulbrandt\plugins\noburden\`). It uses the clang that Soulbrandt's setup downloads, clang on PATH, or `-Clang <path>`. The plugin links with nothing, not even the C library. Builds are reproducible: the same source and settings give the same SHA-256, so you only re-allow the plugin when something changed.

## How it works
`noburden.c` explains it in its comments. In short:
- the game's item-burden base (`0x0022E3A8`) returns the new limit and the effects' burden multiplier (`0x00377348`) returns x1.0;
- a hook on the burden sync (`0x002D8388`) and a per-frame check hold the limit as a backstop;
- twelve functions that read Strength for weapons are wrapped: the stored Strength gets the bonus for the length of the call, under a lock that the save writer (`0x0091ABA0`) also takes.

Addresses are for BLUS30443, from Soulbrandt's recompiled code.

## Credits
- [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt) by Jonathan Del Corpo, whose plugin interface (`include/des_plugin.h`, MIT) this builds on.
- Not affiliated with Soulbrandt, FromSoftware or Sony.
