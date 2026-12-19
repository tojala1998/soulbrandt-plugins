# spectate: watch your partner after you die in co-op (Soulbrandt plugin)

## Description
In [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt)'s seamless co-op, a player who dies in a boss fight sits looking at their own body until the fight ends. With spectate, if you die during a boss fight the camera follows the other player instead, using the game's own camera: you turn it around them with the right stick, R3 resets it behind them, and lock-on picks targets around them. Their surroundings are drawn and lit. When you are back (respawn, the boss dying, a warp or a load), or they go down too, the camera is yours again.

It changes nothing you could keep: no HP, flags, saves or network traffic. The other player needs nothing for you to watch them, but co-op asks for the same plugins on both sides, and with it they can watch you too.

## Installation instructions
0. Soulbrandt 0.2.2 or later, made from the US disc (BLUS30443). On any other disc it does nothing.
1. Download `spectate-<version>.zip` from the Releases page and extract it into `%LOCALAPPDATA%\Soulbrandt\` (it already has the `plugins\spectate` folder), or put `spectate.dll` from the `dist` folder in a new folder `%LOCALAPPDATA%\Soulbrandt\plugins\spectate\`.
2. List it in your mod profile, `%LOCALAPPDATA%\Soulbrandt\mods\soulbrandt.me3`. If the file already exists, add these two lines at the end and change nothing else:
   ```toml
   [[natives]]
   path = '..\plugins\spectate\spectate.dll'
   ```
   If it doesn't exist and your `mods` folder has no mods in `load_order.txt`, copy [`dist/soulbrandt.me3.example`](dist/soulbrandt.me3.example) to `mods\soulbrandt.me3`. If you use mods through `load_order.txt`, read step 3 of [noburden's README](../noburden/README.md#installation-instructions) first: once a `soulbrandt.me3` exists, Soulbrandt ignores `load_order.txt`.
3. Start the game, open **Mods** (F1 or Settings > Mods), select **spectate.dll** under Plugins and choose **I trust it**. Restart the game.
4. Check `%LOCALAPPDATA%\Soulbrandt\logs\des.log` for `[plugin] spectate: v1.1.0 loaded`. After a death in a co-op boss fight it logs `started: following the other player's character` and, when you are back, `stopped`.

To uninstall: remove the two `[[natives]]` lines and delete the `plugins\spectate` folder.

## Main features
- **The game's own follow camera** on your partner, about a second after you die in a boss fight (from the boss's health bar to its death; a death anywhere else is left alone, since you're back within seconds): right-stick orbit, camera collision, R3 reset.
- **Their surroundings drawn**, and **lock-on around them**.
- **Hands back cleanly** when you are back, when they go down or leave, and on any load.
- Nothing changes while you are alive, or when nobody else is standing.
- Every game address it reads or writes is range-checked first. Open source (MIT); no game code.

## Known limits
- Lock-on doesn't always reach targets that are far from where you died.
- Enemies far from your own body may not be drawn: what decides that isn't found yet.
- Enemies near your partner run in your game while you watch, as if you stood there. That's how the game wakes characters around the place it draws.
- It follows the other player's character as your game sees it; it can't show their own camera (co-op doesn't send it).

## Requirements
- [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt) 0.2.2 or later, US disc (BLUS30443).
- Windows x64. For it to do anything, seamless co-op with another player.

## Online and co-op
Like any plugin, it keeps the session **off the official online server** (Soulbrandt's own rule for any plugin). Seamless co-op still works.

## Building
`powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 [-Install]`, with the clang Soulbrandt's setup downloads. `-TestTools` builds the test version: F8 watches the other player (or, alone, the nearest enemy) while you're alive, F9 moves to the next enemy, a solo death follows the nearest enemy, and the counters are logged every half second. Its keys work even when the game isn't in front, so it's for testing only.
