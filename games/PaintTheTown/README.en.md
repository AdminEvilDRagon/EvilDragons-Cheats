<img src="https://capsule-render.vercel.app/api?type=rect&color=0:00ff4c,100:04140a&height=90&text=Paint%20the%20Town&fontColor=ffffff&fontSize=40&fontAlignY=55" width="100%" />

<p align="center">
  <a href="README.md"><img src="https://img.shields.io/badge/DE-Deutsch-1c2a22?style=for-the-badge&labelColor=0b1a10" alt="Deutsch" /></a>
  <a href="README.en.md"><img src="https://img.shields.io/badge/EN-English-00ff4c?style=for-the-badge&labelColor=0b1a10" alt="English" /></a>
</p>

<p align="center">
  <img src="../../assets/logo.png" width="110" alt="EvilDragon Logo" />
</p>

<p align="center">
  <img src="https://img.shields.io/badge/version-1.0.0-00ff4c?style=for-the-badge&labelColor=0b1a10" />
  <img src="https://img.shields.io/badge/Godot-4.7-00e5ff?style=for-the-badge&labelColor=0b1a10" />
  <img src="https://img.shields.io/badge/mod--loader-not%20needed-ff2fbf?style=for-the-badge&labelColor=0b1a10" />
  <img src="https://img.shields.io/badge/platform-Windows-ffb300?style=for-the-badge&labelColor=0b1a10" />
</p>

<p align="center"><b>EvilDragon's Cheats</b> – an in-game cheat menu for <i>Paint the Town</i>.</p>

> **Unofficial mod.** Not made by the developer of Paint the Town, use at your own risk. You need the **full game** – the mod contains none of the game's files.

<img src="https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png" width="100%" />

## Installation

Installing takes about 2 minutes. You do **not** need a mod loader – everything is in the zip.

### Step 1 – Open your game folder

1. Open **Steam** and go to your **Library**.
2. Right-click **Paint the Town** → **Manage** → **Browse local files**.
3. A folder opens. In it you see the file `PaintTheTown.exe`. **Keep this folder open.**

### Step 2 – Install the cheats

1. **Close the game.**
2. Go to the [**Releases**](https://github.com/AdminEvilDRagon/EvilDragons-Cheats/releases) page and download
   **`EvilDragons-Cheats-PaintTheTown-v1.0.0.zip`** (always take the newest version).
3. Open the zip and copy **all three files** (`EvilDragon.PaintTheTownCheats.dll`, `install.bat`, `uninstall.bat`) into your game folder.
4. Double-click **`install.bat`**. It says "Done!".

`install.bat` renames the game's GodotSteam extension to `libgodotsteam.windows.template_release.x86_64.original.dll` and puts the mod in its place. The mod loads the original itself – Steam, achievements and everything else work like before.
It also creates an `override.cfg` that switches the game to **DirectX 12** (the menu needs DirectX 12, otherwise the game starts with Vulkan).

### Step 3 – Play

Start the game, load a save and press **F1**. The menu opens on the left side.

<img src="https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png" width="100%" />

## Features

| Tab | What you can do |
|:--|:--|
| **Player** | Walk speed up to 5x, **infinite jetpack**, **fly mode / noclip** where you look (through walls and houses) with adjustable speed |
| **Coins** | Add / remove coins (presets or your own amount) |
| **Upgrades** | The **whole skill tree** – every node one by one or **max everything at once** (free) |
| **Spawn** | Get and equip **every tool**, add **drones** (+1 / +5), **infinite paint**, refill every tank |
| **World** | Progress of the town and every area – **Reach goal** counts an area as painted up to its goal and the next one opens |
| **Teleport** | Start, paint shop, refill stations, **radios and notes**, **save 3 positions** |
| **Settings** | 6 themes, change keys, notification sound on / off, Save Settings |

## Hotkeys

| Key | Action |
|:--:|:--|
| <kbd>F1</kbd> | Open / close the menu |
| <kbd>F2</kbd> | Add the selected amount of coins |
| <kbd>F3</kbd> | Fly mode on / off |

You can change all keys in the **Settings** tab. While the menu is open your mouse is free.

**Notifications:** every action shows a short glass card in the bottom-left corner with a soft click. You can turn the sound off in the *Settings* tab.

**Save Settings:** in the *Settings* tab. The cheats you switched on are back the next time you play.

<img src="https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png" width="100%" />

## Problems?

| Problem | Solution |
|:--|:--|
| F1 does nothing | Run `install.bat` again (with the game closed). After a **game update** you always have to – Steam replaces the GodotSteam file. |
| `install.bat` says the file is missing | Right-click the game in Steam → **Properties → Installed Files → Verify integrity of game files**, then run `install.bat` again. |
| My antivirus flags the DLL | That is a false alarm because the mod loads itself into the game. The full source code is in this repository. |
| Something else | Open an [issue](https://github.com/AdminEvilDRagon/EvilDragons-Cheats/issues) and attach `EvilDragon.PaintTheTownCheats.log` from the game folder. |

## Uninstall

Double-click **`uninstall.bat`** (with the game closed) – the game's GodotSteam file comes back and the mod's `override.cfg` is deleted (the game runs with Vulkan again). Then you can delete `EvilDragon.PaintTheTownCheats.dll`, `install.bat` and `uninstall.bat`.

## Notes

- Coins, upgrades, tools, drones and area progress stay in your save.
- Steam achievements can still unlock while cheats are on.
- Your settings are stored in `EvilDragon.PaintTheTownCheats.ini` in the game folder.

<details>
<summary><b>How the mod works / build from source</b> (for developers)</summary>

Paint the Town is a Godot 4.7 game. The mod stands in for the GodotSteam extension (`libgodotsteam…dll`), passes its start-up
on to the real DLL and so gets Godot's official GDExtension interface. Through it, it reads and changes the game scripts'
variables by name (`shared/godot/gd.h`) – on the game's main thread. The menu is the ImGui overlay from `shared/unreal` (D3D12).
`shared/godot/probe.cpp` writes the structure of a Godot game to text files.

Requirements: Visual Studio with the C++ tools, [Dear ImGui 1.91.5](https://github.com/ocornut/imgui), [MinHook](https://github.com/TsudaKageyu/minhook).

1. Copy `src\local.bat.example` to `src\local.bat` and fill in the paths.
2. Run `src\build.bat` and put `bin\libgodotsteam.windows.template_release.x86_64.dll` next to `install.bat` as `EvilDragon.PaintTheTownCheats.dll`.
</details>

## Changelog

**1.0.0**
- First version

<img src="https://capsule-render.vercel.app/api?type=waving&color=0:04140a,50:00b341,100:00ff4c&height=90&section=footer" width="100%" />
