# Hamburbur.AC

THIS IS THE ORIGINAL MENU IF YOU GOT IT FROM ANYWHERE ELSE IT IS FAKE

A mod menu for **Animal Company** on Quest. It is a native ARM64 C++ port of the Hamburbur menu, with its themes, hand menu, sound board and settings.

**[Try the menu in 3D](https://paka0987.github.io/Hamburbur.AC/)** in your browser: spin it, open its pages, press its buttons and switch between all its themes.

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
| Settings | Mod settings, themes, menu, color, animation, sound, notifications, laser panel, presets and credits |
| Enabled Mods / Favorite Mods | Quick access to what you use |
| Movement | Flying, Speed, Climbing, Stick Walk, Jump Button, Glider, Soft Landing, Web Shooters, Noclip, Gravity Modifier |
| Teleport | Waypoints, Players, Teleport Gun, Ender Pearl, Home Trip, Go Back, Rewind, Unstuck, Void Rescue |
| Yourself | Rig (Ghost Monkey, Invisible and more), RPC Blocker, Size Changer, Voice Changer, Long Arms, Quick Wheel, Punch Mod, money |
| Visual | ESP (radar, names, boxes, tracers, Breadcrumb Trail), Night Vision, Head Lamp, Wrist Info, Performance Mode |
| Items | Spawn Items, Item Kit, Bags, Edit Items, Loot, Builder, Goop Builds, Prefabs, Recall Item, Bring My Items, Item Finder |
| Monsters | Monster List and monster spawning, Monster Shield, Monster Alarm, Freeze Monsters, Kill All Monsters |
| Weapons | Held Weapons (ammo, fire rate, recoil), Powers (Air Strike, Hollow Purple, Item Domain, Item Black Hole), Projectile Gun |
| Fun | Emotes, Sound Board, Hand Effects, Effect Gun, Sound Button |
| Burger Bot | A talking bot that listens to voice chat and spawns items or teleports you when asked, and Voice Control for your own mods |
| Online | How many menu users are online, who in your code uses the menu, and update messages |
| Experimental | Bot Movement, Il2Cpp Dump, Increase Sell Value, Sell From Anywhere, item bags. Not tried in the game yet |

## Controls

- Press **Y** to open the menu. The button can be changed in Settings > Menu Settings.
- Touch a button with your other hand to press it.
- Hold the grip on the menu hand while touching a mod to add it to Favorite Mods.
- A name ending in `>` opens another page. The return button goes back one page.
- **Settings >** at the end of a page opens the settings for the mods on that page. All of them are also in Settings > Mod Settings.
- **Quick Wheel** (in Yourself): hold the left stick in, point at a favorite mod and let go to switch it. Let go in the middle to cancel. The button can be changed in Settings > Menu Settings.
- Mods marked `(N/A)` were not found in your game version.

## Online

The **Online** page shows how many people are using the menu right now and who in your code has it too.

- **Menu User Markers** draws a diamond over menu users in your code. The owner of the menu always has a gold crown with "Owner" over it, and other menu users see it without turning anything on. The owner sees their own crown by looking up, and **See My Crown** hides it from them.
- When a newer release is out, a message tells you and **Update Available** shows at the top of the page. Open the launcher and press **Update**.
- **Show Others I Use This Menu** hides you when it is off. You also stop seeing others then.
- **Connect To Menu Server** turns all of this off, and nothing is sent anymore.

The menu connects to `astro-online.astro-online.workers.dev`. It sends a random account number, the menu version, and a scrambled code of the room you are in with your player number in it, so menu users in the same room can find each other. It never sends your name, your voice or your game account. Goop builds are uploaded when you save one while you are online. The server sees your IP address like every website does and keeps only a scrambled form of it to stop spam.

## Goop builds

**Items > Goop Builds** saves things you stuck together with goop and spawns them again.

1. Stick items together with goop, hold the result and press **Save Held Build**. Type a name for it.
2. Pick a saved build and press **Spawn Goop Build**.

Every build gets a code while you are online. Others type it in **Add Build By Code** to get their own copy. **Delete** removes the build and its code. A build can have up to 40 pieces, and you can keep 100 builds.

## Getting around

- **Waypoints**: save up to 20 spots in Teleport > Waypoints and teleport to them later. **Show Waypoints** draws a tall beam with its name at each one.
- **Home Trip**: click the right stick to go to the selling machine, click it again to return to where you were. Teleport Settings can change the place to the stash, the spawn or your own saved home.
- **Go Back** undoes your last teleport or death. Press it again to go further back.
- **Rewind**: hold the left stick in to fly back the way you came, up to your last teleport.
- **Climb Anywhere**: hold a grip on any wall and pull yourself along.
- **Glider**: stretch both arms out while falling. Look down to dive.
- **Breadcrumb Trail** draws your path so you can find the way out of a cave.
- **No Item Weight** (Movement > Speed) stops the items you hold or wear from slowing you down.

## Your body

**Yourself > Rig** changes the body other players see. You keep walking around normally, and thin lines show you where your body is.

- **Ghost Monkey** leaves your body frozen where you are while you walk out of it. Tap **A** to get it back and tap again to freeze it at the new place.
- **Invisible** sends your body far away so nobody can see you. Tap **A** to show or hide yourself. Others probably can't hear you while you are gone, because voices come from the body.
- **Rig Gun** puts your body where you aim. It still copies your head and arms.
- **Grab Rig**: hold the right grip to carry your body in your hand, let go to leave it there.
- **Fake Lag** makes your body move only every now and then.
- **Spin Bot** spins your body. **Head Trick** spins, flips or shakes only your head.
- **Yourself Settings** has the button for Ghost Monkey and Invisible, the lag time, the spin speed and the head trick. Pick another button there if you jump with A.

## Your size

**Size Changer** in **Yourself** makes you small or big, from 0.3 to 3 times your normal size, and other players see it too. Being bigger also gives you more health, that is how the game does it. Hold the left grip and push the left stick up or down to change it, and click the stick for your normal size. **Player Size** in Yourself Settings does the same.

## Your voice

**Voice Changer** in **Yourself** makes others hear you squeaky or muffled. Pick which with **My Voice** in Yourself Settings. You don't hear it yourself, so ask a friend.

## RPC Blocker

**RPC Blocker** in **Yourself** stops other players from pushing, teleporting, killing or stunning you. **Block Kills** in Yourself Settings picks where you can still get hurt. Your own Heart Gun shots always move you. Turn on **Heart Guns Can Push Me** if friends should be able to push and pull you with theirs.

## Looting

- **Loot Names** shows what the loose items around you are, through walls.
- **Send Nearby Loot** moves loose items around you to your Home Trip place, which is the selling machine unless you change it. **Gather Loot** piles them up in front of you, up to 40 at a time.
- **Auto Send Loot** keeps sending what you walk past. It also takes items you put down yourself.
- **Loot Gun** sends the one item you aim at.
- Items that someone is holding, or that are closer to another player than to you, are left alone. Only the gun takes any loose item.
- **Recall Item** brings back the last item you dropped or lost. Press it again for the one before.
- **Item Kit** saves up to 12 items with their size and color, so you can spawn your whole loadout at once.
- **Wrist Info**: look at your free hand for the time, FPS, players, the closest monster and the closest waypoint. **Radar** shows a small map there, with O for players, X for monsters and * for loose items.

## Spawning items

- Batches, guns and launchers can make up to 250 items. Set it in Settings > Mod Settings. Big amounts come out over a few seconds instead of all at once. The oldest items are deleted past 250, or past **Most Objects At Once** for guns and Item Rain.
- **Giveaway Bags** (Items > Bags) drops big bags in front of you, each filled with up to 30 rare items. **Bag Settings** picks how many bags, how many items in each, and whether they hold rare items, random items or the item you picked.
- **Money Bags** are green bags full of gold bars, gold coins, rubies, gold ore, trophies and one money gun. Sell the bag itself: it is worth 1,000,000 on its own. **Money Bag Worth** in **Bag Settings** goes from 10,000 to 5,000,000. If the machine does not take bags, a gold bar with that worth drops next to it.
- Monsters stay at 10 at a time, because more of them can crash the game.

## Experimental

The **Experimental** tab has things that should work but have not been tried in the game yet.

- **Bot Movement** makes you walk and jump like a robot. The left stick walks in 8 directions at one speed and stops dead, **A** crouches and jumps, and low boxes are hopped over. Your arms walk on the floor by themselves. Hold a grip to use that hand yourself. Both hands are free while the menu is open. **Walk Speed** and **Jump Strength** are in Movement Settings. The mod pauses while the menu is open and goes on when you close it.
- **Il2Cpp Dump** saves every class, field, offset, method and address of the running game to `dump.cs` in the menu's folder. The game keeps running and a message tells you when it is done. If a class closes the game, press it again and that class is skipped.
- **Increase Sell Value** multiplies the money you get when items are sold, 10 times unless you change **Sell Value** in **Experimental Settings**. The price shown on the machine stays the same. It writes the game names it found to `sell-names.txt` in the menu's folder.
- **Sell From Anywhere** sends the loose items around you to the selling machine and presses its button. Items closer to another player are left alone.
- **Bag Of Held Item** drops a bag full of copies of what you hold, with the same color and size.
- **Item Kit Bag** drops one bag with everything from your **Item Kit** in it.

## Spawning a lot

The game's server watches how fast every player spawns and gives a strike above 50 items in a second. The whole menu stays at 20 a second or less, so big batches come out one after another. If a room still removes what Burger Bot makes, he waits, goes slower and tries those items once more. If that does not help he stops and tells you.

To get more items into a room, put them in bags: **Giveaway Bags** hold up to 30 items each.

## Burger Bot

Turn on **Burger Bot** and people near you can ask it for things by voice:

- "Burger Bot, spawn a banana" or "spawn three big red pistols"
- "Burger Bot, spawn something random"
- "Burger Bot, spawn two hundred and fifty bananas". You can ask for up to 250. **Most Items For Others** limits what other players get, 5 unless you change it. Big orders take a while, about 30 seconds for 250.
- "Burger Bot, do a giveaway", "spawn three giveaway bags" or "giveaway bags for everyone"
- "Burger Bot, spawn a money bag", "five bags of money" or "give Bob a money bag"
- "Burger Bot, TP to me" or "TP to" and a player name. This moves only you.
- "Burger Bot, spawn a banana and two red pistols, then TP to Bob" does several things at once
- "Give Bob a pizza" or "give everyone an apple". Explosives and monsters are never sent to other players.
- "Give me something to eat", "a random sword" or "do you have a jetpack"
- "Where is Bob", "who is here", "what time is it", "what is two plus three", "flip a coin", "tell me a joke"
- "What's your GitHub" or "what's your Discord" says where to get the menu and who to contact
- "Roast Blue Star" or "do you like Blue Star". He has beef with that bot and also butts in when he hears the name, at most once every 25 seconds. Turn off **Bot Hates Blue Star** to stop that.
- "Delete that", "clean up", "go back", "be quiet"
- Company coins and research points are not physically possible, and he says so

For about 14 seconds after an answer you can follow up without saying his name: "another one", "make it bigger", "two more", "same but blue". If he is not sure he asks, and you can answer "yes" or "no". Requests made while he is busy wait in line.

**Change Bot Name** gives him any name you type. He answers to it, says it and shows it in the menu. **Answers To** on the same page shows the words he listens for: a name that is not a normal word is matched by how it sounds, so say it that way if he misses it.

He talks through your mic with the voice of Flite, which runs on the headset. The first start unpacks about 80 MB of speech files. Speech is recognized on the headset. Audio is never saved or sent anywhere.

Player names that are not normal words are matched by how they sound, so some names will not work.

## Voice Control

Turn on **Voice Control** in **Burger Bot** and switch your mods by talking. It listens only to you and does not need Burger Bot. With Burger Bot on it works too, and other players can't use it.

- "Burger Bot, turn on Noclip" or "turn Noclip off"
- "Burger Bot, turn on Speed Boost and Night Vision"
- "Burger Bot, press Unstuck" for buttons
- "Burger Bot, turn off all mods" turns off everything except Voice Control

You can talk normally or quietly, and it is fine to pause for a moment after his name. If other people talk close to your mic, he may miss a word, so say it again.

If you changed the bot's name, use that name. After the first command you can leave the name out for a few seconds. **Answers To** on the Burger Bot page shows how to say the name.

## Installing with the launcher

You need a rooted Quest and Animal Company installed.

1. Download `HamburburLauncher.apk` from the [newest release](https://github.com/Paka0987/Hamburbur.AC/releases/latest), install it on the headset and open it. It is under Unknown Sources.
2. Allow **Hamburbur.AC** in your root app, then press **Refresh**.
3. Press **Patch**. The launcher finds Animal Company, downloads the newest `libHamburburAC.so` from the releases of this repository, checks it and puts it in the game's library folder.
4. Press **Import** next to **Emote sounds** if you want music with the emotes. It downloads the sounds in the `Emote-Sounds` folder of this repository and puts them in the menu's `Sounds` folder.
5. Press **Play**, then open the menu with **Y**.

The menu tells you when a newer release is out. Press **Update** then. A game update removes the patch, so press **Patch** again after one. **Unpatch** puts the game's own file back and keeps your menu settings. Other mods in the game's `nativemods` folder are left alone.

**Import** only downloads sounds you don't have yet. Your own sounds stay, but a file with the same name as one in `Emote-Sounds` and a different size is replaced. If the game is open, press **Reload Sounds** in the Sound Board afterwards.

## Compatibility

Made for Animal Company 1.104.5.4377 and checked against the files of 1.105.0.4393 (ARM64, Unity 6). Other versions may be missing methods or fields, which turns the affected mods off.

## Building

You need Windows, PowerShell, CMake 3.18 or newer, Ninja and Android NDK 27 (made with 27.0.12077973).

```powershell
.\build.ps1
```

A library you build yourself has no release number, so it does not show update messages. If the NDK is not found, pass its folder:

```powershell
.\build.ps1 -Ndk 'C:\path\to\ndk\27.0.12077973'
```

The result is `libHamburburAC.so` in this folder. It starts from `JNI_OnLoad`, so something has to load it when the game starts. The launcher takes care of that.

The launcher has its own script. It needs a JDK (17 or newer), the Android SDK with a platform and build tools, and the same NDK:

```powershell
.\launcher\build.ps1 -Sdk 'C:\path\to\Android\Sdk'
```

The result is `launcher\HamburburLauncher.apk`, which releases attach as it is, so commit it after changing the launcher. The first build makes a signing key at `launcher\launcher.jks`. Keep that file and never upload it: updates only install over an older launcher when they use the same key.

### Releases

Every push to `main` that changes the menu builds it on GitHub and posts a new release with `libHamburburAC.so` and `HamburburLauncher.apk`, named after the first line of the commit message. See `.github/workflows/release.yml`. To build one by hand, open **Actions > Release > Run workflow**.

If you post a release yourself, its file must be named exactly `libHamburburAC.so`, or the launcher skips it.

## Files on the headset

Everything is saved in `/sdcard/Android/data/<game package>/files/HamburburAC/`.

| File or folder | Use |
| --- | --- |
| `config.json` | Your settings, enabled mods and favorites |
| `preset1.json` to `preset3.json` | Saved presets |
| `Sounds/` | Sound files for the Sound Board and emotes. The launcher can fill it with the emote sounds |
| `builds/` | Saved builds from Builder Mode |
| `goop/` | Saved goop builds |
| `waypoints.json` | Your waypoints and home |
| `kit.json` | Your item kit |
| `account.json` | Your random account for the menu server. Do not share it |
| `online.txt` | Why the last connection to the menu server failed |
| `dump.cs` | Full Il2Cpp dump of the game, written by Experimental > Il2Cpp Dump |
| `names.txt` | Class, method and field names of the game, written by Settings > Config > Save Game Names |

## Source layout

| Folder | Contents |
| --- | --- |
| `src/Main.cpp` | Library entry point and update loop |
| `src/Core` | Mod and setting registry, config, item and monster names |
| `src/Game` | Game and Unity bindings, input, gun pointer, spawn safety |
| `src/Menu` | Hand menu, pages, theme models |
| `src/Mods` | The mods |
| `src/Net` | Connection to the menu server |
| `src/Overlay` | OpenXR laser panel |
| `assets` | Packed themes, menu sounds, emotes and the speech recognizer |
| `launcher` | The launcher app and the loader that starts the menu with the game |
| `extern` | Third-party libraries |

### Adding a mod

1. Add a function in a file under `src/Mods`.
2. Register it with `Registry::AddToggle` or `Registry::AddButton` and a category from `src/Menu/Categories.hpp`.
3. New `.cpp` files also go in `CMakeLists.txt`.

To add or move a category, change `kLayout` in `src/Menu/Categories.hpp`.

## Credits and license

See [CREDITS.md](CREDITS.md). **Read the license part before sharing this project.**

This project is not affiliated with the makers of Animal Company or Gorilla Tag. Use it at your own risk.
