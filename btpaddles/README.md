# btpaddles: DualSense Edge paddles over Bluetooth (Soulbrandt plugin)

## Description
In [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt), a DualSense Edge's back paddles and Fn buttons work over USB but do nothing over Bluetooth. The same goes for a DualSense's mute button. btpaddles fixes that.

Over Bluetooth a DualSense first sends a short input report with no bits for those buttons, and only switches to its full report once a program asks for it. SDL and Steam ask as soon as they open the pad, which is why the paddles work in other games. Soulbrandt's own controller code only switches the pad as a side effect of the first vibration, so until something vibrates, there are no paddles. btpaddles asks for the full report the same way SDL does: it reads the pad's calibration data.

## Installation instructions
0. Soulbrandt 0.2.2 or later. Any disc.
1. Download `btpaddles-<version>.zip` from the Releases page and extract it into `%LOCALAPPDATA%\Soulbrandt\` (it already has the `plugins\btpaddles` folder), or put `btpaddles.dll` from the `dist` folder in a new folder `%LOCALAPPDATA%\Soulbrandt\plugins\btpaddles\`.
2. List it in your mod profile, `%LOCALAPPDATA%\Soulbrandt\mods\soulbrandt.me3`. If the file already exists, add these two lines at the end and change nothing else:
   ```toml
   [[natives]]
   path = '..\plugins\btpaddles\btpaddles.dll'
   ```
   If it doesn't exist and your `mods` folder has no mods in `load_order.txt`, copy [`dist/soulbrandt.me3.example`](dist/soulbrandt.me3.example) to `mods\soulbrandt.me3`. If you use mods through `load_order.txt`, read step 3 of [noburden's README](../noburden/README.md#installation-instructions) first: once a `soulbrandt.me3` exists, Soulbrandt ignores `load_order.txt`.
3. Start the game, open **Mods** (F1 or Settings > Mods), select **btpaddles.dll** under Plugins and choose **I trust it**. Restart the game.
4. Check `%LOCALAPPDATA%\Soulbrandt\logs\des.log` for `[plugin] btpaddles: loaded`, and, once your pad is connected over Bluetooth, `DualSense Edge on Bluetooth: switched to full input reports`.

Then map the paddles in Settings > Controls as you would over USB.

To uninstall: remove the two `[[natives]]` lines and delete the `plugins\btpaddles` folder.

## Main features
- **Paddles, Fn buttons and mute over Bluetooth**, exactly as over USB.
- **Reconnects are handled:** it checks every 3 seconds, so a pad that is turned off and on again, or wakes up, is switched again within 3 seconds.
- **Only reads from the pad.** It never writes to it, doesn't hook or change anything in the game, and has no settings.
- Works on every disc. Open source (MIT); no game code.

## Requirements
- [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt) 0.2.2 or later.
- Windows x64, a DualSense or DualSense Edge on Bluetooth. (Over USB, or with Steam Input, the plugin isn't needed but does no harm.)

## Online and co-op
Like any plugin, it keeps the session **off the official online server** (Soulbrandt's own rule for any plugin). Seamless co-op still works; nobody else needs it.

## Building
`powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 [-Install]`, with the clang Soulbrandt's setup downloads. No Windows SDK is needed: the script makes the three import libraries it links with.
