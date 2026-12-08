<img src="https://capsule-render.vercel.app/api?type=rect&color=0:00ff4c,100:04140a&height=90&text=Put%20Out%20The%20Sun&fontColor=ffffff&fontSize=40&fontAlignY=55" width="100%" />

<p align="center">
  <a href="README.md"><img src="https://img.shields.io/badge/DE-Deutsch-1c2a22?style=for-the-badge&labelColor=0b1a10" alt="Deutsch" /></a>
  <a href="README.en.md"><img src="https://img.shields.io/badge/EN-English-00ff4c?style=for-the-badge&labelColor=0b1a10" alt="English" /></a>
</p>

<p align="center">
  <img src="../../assets/logo.png" width="110" alt="EvilDragon Logo" />
</p>

<p align="center">
  <img src="https://img.shields.io/badge/version-1.0.0-00ff4c?style=for-the-badge&labelColor=0b1a10" />
  <img src="https://img.shields.io/badge/Unity-6000.3%20IL2CPP-00e5ff?style=for-the-badge&labelColor=0b1a10" />
  <img src="https://img.shields.io/badge/mod--loader-not%20needed-ff2fbf?style=for-the-badge&labelColor=0b1a10" />
  <img src="https://img.shields.io/badge/platform-Windows-ffb300?style=for-the-badge&labelColor=0b1a10" />
</p>

<p align="center"><b>EvilDragon's Cheats</b> – an in-game cheat menu for <i>Put Out The Sun</i>.</p>

> **Single-player only.** Put Out The Sun has online co-op. As soon as another player is in your lobby, every cheat switches off by itself.

<img src="https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png" width="100%" />

## Installation

Installing takes about 2 minutes. You do **not** need a mod loader (no BepInEx either) – everything is in the zip.

### Step 1 – Open your game folder

1. Open **Steam** and go to your **Library**.
2. Right-click **Put Out The Sun** → **Manage** → **Browse local files**.
3. A folder opens. In it you see the file `PutOutTheSun.exe`. **Keep this folder open.**

### Step 2 – Install the cheats

1. Go to the [**Releases**](https://github.com/AdminEvilDRagon/EvilDragons-Cheats/releases) page and download
   **`EvilDragons-Cheats-PutOutTheSun-v1.0.0.zip`** (always take the newest version).
2. Open the zip and copy **everything in it** (the file `dxgi.dll` and the folder `EvilDragon`) into your game folder.
3. Check: next to `PutOutTheSun.exe` there are now `dxgi.dll` and the folder `EvilDragon`.

### Step 3 – Play

Start the game, load a **single-player** save and press **F1**. The menu opens on the left side.
The menu loads about 10 seconds after the main menu.

<img src="https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png" width="100%" />

## Features

| Tab | What you can do |
|:--|:--|
| **Player** | Walk speed, jump height, **fly mode with noclip** with adjustable speed, **infinite fuel** (jetpack and vehicles), **fireproof**, **fill the tank** and **infinite water** (water gun, spit and pee), **no cooldowns** (no reloads, no waiting for guns, bombs, waves, surfing, spit, pickaxe and remote) |
| **Money** | Add / remove credits (presets or your own amount), **earnings multiplier** up to 50x |
| **Upgrades** | **Max every upgrade at once** or one by one (+1 / Max) – free, your credits stay |
| **Spawn** | **Every water gun**, all **personal items** from the shop (free), **ice chunks** (1, 5, 10) and **ice orbs** in front of you, **water balloons** |
| **Sun** | Put out the sun to 25 / 50 / 90 / 100 %, **fill every water well**, **open** or **finish** outposts |
| **Teleport** | Every outpost, water well, shop terminal and more, **save 3 positions** |
| **Settings** | 6 themes, change keys, notification sound on / off, Save Settings |

## Hotkeys

| Key | Action |
|:--:|:--|
| <kbd>F1</kbd> | Open / close the menu |
| <kbd>F2</kbd> | Add the selected amount of money |
| <kbd>F3</kbd> | Fly mode on / off |
| <kbd>F4</kbd> | Fill your water tank |

You can change all keys in the **Settings** tab. While the menu is open the camera stands still and your mouse is free.

**Fly mode:** you fly where you look: W A S D, Space up, Ctrl down, Shift faster. You fly through everything.

**Notifications:** every action shows a short glass card in the bottom-left corner with a soft click. You can turn the sound off in the *Settings* tab.

**Save Settings:** in the *Settings* tab. All cheats you have switched on are back the next time you play.

<img src="https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png" width="100%" />

## Problems?

| Problem | Solution |
|:--|:--|
| F1 does nothing | Check that `dxgi.dll` is directly next to `PutOutTheSun.exe` with `EvilDragon\EvilDragon.PutOutTheSunCheats.dll` beside it. Wait about 10 seconds after the main menu. |
| I use ReShade | ReShade is often called `dxgi.dll` too. Rename ReShade to `d3d12.dll`. |
| My antivirus flags the DLL | That is a false alarm because the mod loads itself into the game. The full source code is in this repository. |
| The menu says the cheats are off | Other players are in your lobby – play alone. Or you are still in the main menu – load a save first. |
| Something else | Open an [issue](https://github.com/AdminEvilDRagon/EvilDragons-Cheats/issues) and attach `EvilDragon\EvilDragon.PutOutTheSunCheats.log`. |

## Uninstall

Delete the file `dxgi.dll` and the folder `EvilDragon` from the game folder.

## Notes

- Credits, upgrades, guns and items stay in your save.
- The mod uses the game's built-in developer helpers. Just like with the game's own developer commands, your save is marked as "developer use" the first time you use a cheat.
- **100 %** in the *Sun* tab ends the game – the ending plays.
- Your settings are stored in `EvilDragon\EvilDragon.PutOutTheSunCheats.ini`.

<details>
<summary><b>Build from source</b> (for developers)</summary>

Put Out The Sun runs on Unity 6000.3 (IL2CPP metadata v39). The mod is a native C++ DLL: it finds classes and methods through the `il2cpp_*` exports of `GameAssembly.dll`
(they stay the same between Unity versions) and uses the ImGui overlay and the loader from `shared/unreal`.

Requirements: Visual Studio with the C++ tools, [Dear ImGui 1.91.5](https://github.com/ocornut/imgui), [MinHook](https://github.com/TsudaKageyu/minhook).

1. `shared\unreal\loader\build.bat` builds the `dxgi.dll` (loads every DLL from the `EvilDragon` folder).
2. Copy `src\local.bat.example` to `src\local.bat` and fill in the paths.
3. Run `src\build.bat`.
</details>

## Changelog

**1.0.0**
- First version

<img src="https://capsule-render.vercel.app/api?type=waving&color=0:04140a,50:00b341,100:00ff4c&height=90&section=footer" width="100%" />
