# Soulbrandt plugins

Native plugins for [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt), the PC port of Demon's Souls. Each plugin has its own folder with its source, build script, README and a ready-to-use build in `dist`.

| Plugin | What it does | Disc |
|---|---|---|
| [noburden](noburden/) | Removes the item-burden limit. The Ring of Herculean Strength gives +5 Strength instead. | US (BLUS30443) |
| [btpaddles](btpaddles/) | Makes a DualSense Edge's back paddles and Fn buttons (and the mute button) work over Bluetooth. | Any |
| [spectate](spectate/) | In seamless co-op, if you die in a boss fight the camera follows the other player until you're back. | US (BLUS30443) |

## Using a plugin
Soulbrandt 0.2.2 or later loads plugins listed in your mod profile (`%LOCALAPPDATA%\Soulbrandt\mods\soulbrandt.me3`), once you allow each one in the game's Mods screen. Each plugin's README has the exact steps.

Any loaded plugin keeps the session off the official online server, which is Soulbrandt's own rule. Seamless co-op still works.

## Building
Each plugin builds with its folder's `build.ps1`, using the clang that Soulbrandt's setup downloads. `include/des_plugin.h` is Soulbrandt's plugin interface (MIT, see `include/LICENSE-soulbrandt.txt`), taken from its source at commit 191f020 (plugin API v1).

## Legal
These plugins contain no game code and no game files: only their own code and the addresses of game functions. You need your own copy of the game to run Soulbrandt. Not affiliated with Soulbrandt, FromSoftware or Sony.

License: MIT (see `LICENSE`).
