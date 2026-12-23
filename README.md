# Hamburbur.AC

A mod menu for **Animal Company** on Quest. It is a native ARM64 C++ port of the Hamburbur menu, with its themes, hand menu, sound board and settings.

![Menu pages](docs/menu.png)

## Preview

48 themes are included. These are some of them:

![Themes](docs/themes.png)

The emote wheel:

![Emote wheel](docs/emote-wheel.png)

The pictures are rendered on a PC from the menu's own code and theme models, not taken in a headset.

## Menu layout

| Category | What is inside |
| --- | --- |
| Settings | Themes, menu, color, animation, sound, notifications, laser panel, mod settings and presets |
| Enabled Mods / Favorite Mods | Quick access to what you use |
| Movement | Flying, Speed, Climbing, Noclip, Gravity Modifier |
| Teleport | Places, Players, Teleport Gun, Fly Towards Gun, Ender Pearl |
| Yourself | Size, arm length, money, RPC Blocker |
| Visual | Tracers and boxes |
| Items | Item List, Spawn Items, Edit Items, Builder, Item Domain, Item Black Hole, Item Finder |
| Monsters | Monster List and monster spawning |
| Prefabs | Prefab List, spawning and deleting |
| Weapons | Held Weapons (ammo, fire rate, recoil) and Projectiles (Projectile Gun, Air Strike) |
| Fun | Hollow Purple, effects, sounds |
| Emotes | Emote Wheel |
| Sound Board | Plays your own sound files |
| Burger Bot | A talking bot that listens to voice chat and spawns items or teleports you when asked |
| Menu Users | Shows who else in your code uses this menu |

## Controls

- Press **Y** to open the menu. The button can be changed in Settings > Menu Settings.
- Touch a button with your other hand to press it.
- Hold the grip on the menu hand while touching a mod to add it to Favorite Mods.
- A name ending in `>` opens another page. The return button goes back one page.
- Mods marked `(N/A)` were not found in your game version.

## Burger Bot

Turn on **Burger Bot** and people near you can ask it for things by voice:

- "Burger Bot, spawn a banana" or "spawn three big red pistols"
- "Burger Bot, spawn something random"
- "Burger Bot, TP to me" or "TP to" and a player name. This moves only you.
- "Burger Bot, spawn a banana and two red pistols, then TP to Bob" does several things at once
- "Give Bob a pizza" or "give everyone an apple". Explosives and monsters are never sent to other players.
- "Give me something to eat", "a random sword" or "do you have a jetpack"
- "Where is Bob", "who is here", "what time is it", "what is two plus three", "flip a coin", "tell me a joke"
- "What's your GitHub" or "what's your Discord" says where to get the menu and who to contact
- "Roast Blue Star" or "do you like Blue Star". He has beef with that bot and also butts in when he hears the name, at most once every 25 seconds. Turn off **Bot Hates Blue Star** to stop that.
- "Delete that", "clean up", "go back", "be quiet"

For about 14 seconds after an answer you can follow up without saying his name: "another one", "make it bigger", "two more", "same but blue". If he is not sure he asks, and you can answer "yes" or "no". Requests made while he is busy wait in line.

It answers in a robot voice through your mic. The first start unpacks about 80 MB of speech files. Speech is recognized on the headset. Audio is never saved or sent anywhere.

Player names that are not normal words are matched by how they sound, so some names will not work.

## Compatibility

Made for Animal Company 1.104.5.4377 and checked against the files of 1.105.0.4393 (ARM64, Unity 6). Other versions may be missing methods or fields, which turns the affected mods off.

## Building

You need Windows, PowerShell, CMake 3.18 or newer, Ninja and Android NDK 27 (made with 27.0.12077973).

```powershell
.\build.ps1
```

If the NDK is not found, pass its folder:

```powershell
.\build.ps1 -Ndk 'C:\path\to\ndk\27.0.12077973'
```

The result is `libHamburburAC.so` in this folder. It starts from `JNI_OnLoad`, so the game has to load it with `System.loadLibrary`.

## Files on the headset

Everything is saved in `/sdcard/Android/data/<game package>/files/HamburburAC/`.

| File or folder | Use |
| --- | --- |
| `config.json` | Your settings, enabled mods and favorites |
| `preset1.json` to `preset3.json` | Saved presets |
| `Sounds/` | Put sound files for the Sound Board here |
| `builds/` | Saved builds from Builder Mode |

## Source layout

| Folder | Contents |
| --- | --- |
| `src/Main.cpp` | Library entry point and update loop |
| `src/Core` | Mod and setting registry, config, item and monster names |
| `src/Game` | Game and Unity bindings, input, gun pointer, spawn safety |
| `src/Menu` | Hand menu, pages, theme models |
| `src/Mods` | The mods |
| `src/Overlay` | OpenXR laser panel |
| `assets` | Packed themes, menu sounds, emotes and the speech recognizer |
| `extern` | Third-party libraries |

### Adding a mod

1. Add a function in a file under `src/Mods`.
2. Register it with `Registry::AddToggle` or `Registry::AddButton` and a category from `src/Menu/Categories.hpp`.
3. New `.cpp` files also go in `CMakeLists.txt`.

To add or move a category, change `kLayout` in `src/Menu/Categories.hpp`.

## Credits and license

See [CREDITS.md](CREDITS.md). **Read the license part before sharing this project.**

This project is not affiliated with the makers of Animal Company or Gorilla Tag. Use it at your own risk.
