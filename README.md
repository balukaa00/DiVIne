<p align="center"><img src="docs/banner.png" alt="DiVIne: a trainer for GTA VI story mode"></p>

DiVIne is a mod menu for GTA VI story mode. It's one file, `DiVIne.asi`, with its own mod loader, so you don't need ViceHook. The menu is black and white until you pick another theme, works with a keyboard or a controller, and can search everything in it.

[**Download DiVIne.asi**](https://github.com/balukaa00/DiVIne/releases/latest) · [Install](#install) · [Features](#features) · [Keys](#keys) · [Questions](#questions) · [Build it yourself](#build)

> [!IMPORTANT]
> Version 2.3, made for game version **1.0.2.1** only. On any other version it shows "Unsupported version" and does nothing. Its automated tests pass, but many features haven't been confirmed in the game yet. **Back up your save first.** Story mode only: DiVIne has nothing for online play.

## A few favourites

- **Build a car anywhere.** Paint, materials, wheels, body and plates, and each part shows on the car while you scroll.
- **Be a raccoon.** Play as any of 2,500 people and animals, then go back to Jason or Lucia.
- **Work on your guns.** Attachments, camo and colours, then save everything you carry as a loadout.
- **Unlock the shops.** Buy what normally needs races or missions first, and get the collectable watches.
- **Wear anything.** Every piece of clothing, hairstyle and tattoo, and whole outfits saved by name.
- **Find every card.** Collectables you don't have yet show on the map. Or take any item straight from the menu.
- **Hold U to rewind** the last 20 seconds, or Z for bullet time.

<p align="center"><img src="docs/vehicles.png" alt="The Vehicles page and the mod shop" width="800"></p>
<p align="center"><img src="docs/guns.png" alt="The gun workshop and Play as someone else" width="800"></p>

## Install

1. Back up your save files. Money, relationship and mission changes are written to your save by the game.
2. Copy `DiVIne.asi` into the `mods` folder beside `vodka.exe`.
3. Start the game and load your save. Press **F3** or **Insert**, or **D-pad left + R1** on a controller.

Run it without other trainers the first time. ViceHook and DiVIne hook the same function. DiVIne can follow another hook, but ViceHook may not start properly if DiVIne got there first.

To uninstall, delete `DiVIne.asi` and the `DiVIne` folder next to it.

## Features

- **Player**: god mode, heal, invisible, stamina, breath, no ragdoll, body and fitness, rest
  - *Police and criminal record*: wanted level, never wanted, witnesses, the police search and each Criminal Profile
  - *Movement*: run speed, super jump, noclip
  - *Play as someone else*: any person or animal in the game
  - *Items*: 1,627 cards, collectables, magazines, snacks, tools and more
- **Wardrobe**: saved outfits, put on any single piece, own more clothes, clean or dirty clothes
- **Vehicles**: 327 to spawn, always without a tracker; garage; mod shop; and pages for spawning, repairs, keys and fuel, power, and autopilot
- **Weapons**: every weapon this version accepts, the gun workshop, saved loadouts, unlimited ammo, explosive rounds
- **World**: crowds and traffic
  - *Time and weather*, *Camera and slow motion* (free camera, bullet time, game speed, rewind), *Chaos and fun*
  - *People*: 2,535 to spawn, as bystanders, bodyguards or enemies, and what everyone nearby does
- **Teleport**: waypoint, 1,414 places, saved places, coordinates, go back
  - *Collectables on the map*: 3,139 spots, nearest first
- **Story**: *Money*, *Relationship*, *Missions* (skip an open one, or jump to any of 60) and *Unlocks*
- **Settings**: menu, theme, controller, pictures, telemetry, hotkeys, plugins

Favourites and hotkeys made before 2.2 move to the new places by themselves.

Open any of these for the details:

<details>
<summary><b>Mod shop</b></summary>

Vehicles > Mod shop works on whatever you're driving, wherever you are. It lists paint, body, wheels, performance, lights, windows and interior, liveries, sirens and plates.

- **Paint**: 250 colours each for the main, second and third colour, sorted into groups. You can also type a colour like FF6600 to get the closest paint the game has.
- **Materials**: gloss, satin, matte, metallic, pearlescent, colour shift, glitter, chrome, brushed metal, carbon fibre, rust and more, chosen separately for each colour. Changing the colour keeps the material, except carbon fibre, which would hide it.
- **Full upgrade**, **Full armour** and **Random look** change many parts at once.
- **Try parts on** shows each part on the vehicle while you look through the list. Enter keeps it; moving away takes it off again.
- **Back to stock** puts every part back as it was before your first change. It works until you restart the game.
- Some parts aren't on a mod shop's own list for your vehicle. The menu says so when you select one. They may not fit perfectly.

Spawned vehicles have their tracker taken off right away, and are checked again for about 7 seconds because the game fits some parts late. For any other vehicle, use Vehicles > Keys and fuel > Remove tracker.

<img src="docs/paint.png" alt="Paint materials and the paint page" width="800">

</details>

<details>
<summary><b>Gun workshop and loadouts</b></summary>

Weapons > Gun workshop changes the guns you carry: attachments, camo and colours. **Best accuracy**, **handling** and **range** pick the parts for you. Changes are written to your save.

- The game doesn't swap one colour for another, so DiVIne replaces the gun with a new one that has the same parts. If the game doesn't give it back, give it to yourself again on the Weapons page.
- **Saved loadouts** keeps everything you carry, parts included. Taking one out removes the guns that aren't in it. They are kept in `DiVIne\loadouts.txt`.

</details>

<details>
<summary><b>Play as someone else</b></summary>

Player > Play as someone else puts you in another body where you stand. Jason or Lucia waits, hidden. **Back to Jason** (or Lucia) is the first row while you're away, and F4 gives it a hotkey.

- You also change back when you die or a mission starts.
- The game's autosaves wait until you're back. **Don't save from the pause menu while you're somebody else**: that save could start as the other character.
- Animals walk and run, but most can't jump, attack or fly. Fish need deep water.

</details>

<details>
<summary><b>Items</b></summary>

Player > Items puts any item in the pockets of whoever you're playing: trading cards, treasures, magazines, notes, memberships, food, health, tools and more. The game keeps what you get in your save, and DiVIne can't take it out again, so make a separate save first.

- **Get what I'm missing**, at the top of most kinds, gets one of each you don't have.
- **Count as found** also counts a collectable as found, as if you had picked it up.
- If something doesn't fit, the menu says so. Story items may do nothing, or confuse a mission.

</details>

<details>
<summary><b>Collectables on the map</b></summary>

Teleport > Collectables on the map puts coloured dots on the map and minimap for what you haven't found yet. The nearest 50 show, and they move on as you do. **What to show** has 34 kinds: cards, meteorites, watches, doubloons, magazines, stunt jumps, safes and more.

- Cards, relics and most magazines are checked in your save, and disappear once you have them.
- The game doesn't say which of the others you have. Stand on one for a second or two and it's ticked off, or do it by hand under **Nearest to you**. These ticks are kept in `DiVIne\found.txt`, for all your saves together.
- Positions come from players' maps and don't include height, so one can be on a roof or in a room below.

</details>

<details>
<summary><b>Themes</b></summary>

Settings > Theme has 14 themes, and the menu shows each one while it's selected. **Make your own** sets the background, text and highlight from a list, with sliders or by typing a code like #FF5FA8, plus opacity and corners. Save as many as you like; they are kept in `DiVIne\themes.txt`. Text that couldn't be read on your background turns black or white by itself.

<img src="docs/themes.png" alt="Four of the themes" width="800">

</details>

<details>
<summary><b>Unlock everything</b></summary>

Story > Unlocks > Unlock everything makes shops sell what normally needs races, missions or progress first, such as front and rear neons at a mod shop. You still pay for it. Turn it on before you go into the shop.

- It doesn't complete any race or mission, and it doesn't change the game's own list of unlocks. Turn it off and unbought items are locked again. What you bought should stay yours.
- It also puts the collectable luxury watches (Crowex, Novak Laurent, B&G) of whoever you're playing in their wardrobe, and counts them as found. Unlike the rest, this stays in your save, so save separately first. Switch to the other character for theirs.
- **Show hidden items too** adds things shops don't list at all. Some may be unfinished.
- **What's still locked** lists everything your save hasn't unlocked yet, by kind, whether the switch is on or not. It is also written to `DiVIne\locked.txt`. Some entries only have a number.
- It can't open places or features that the story itself controls.
- If something stays locked, turn the switch on, look at that item in the shop, and check `DiVIne.log`. Lines starting with `opened:` list what was let through.

</details>

<details>
<summary><b>Put something on</b></summary>

Wardrobe > Put something on changes what your character is wearing right away: clothes, shoes, jewellery, hair, beards, makeup, nails and tattoos. You don't have to own them, and wearing something doesn't add it to the wardrobe.

- The new piece replaces whatever it can't be worn with. Tattoos and piercings add up.
- Enter on something that is on takes it off. Tops, bottoms and hair can only be swapped for another one.
- **Keep it after loading** saves your last look as the outfit the game keeps, a few seconds after you stop changing. It doesn't do that during missions.
- During a mission some things, such as tattoos and makeup, may not go on.

</details>

<details>
<summary><b>Own more clothes</b></summary>

Wardrobe > Own more clothes puts clothes into the wardrobe of whoever you're playing, as if you had bought them: everything, one kind, or a single piece. Then change into them in the game's own wardrobe.

- Make a separate save first. The game keeps added clothes in your save and DiVIne can't take them out.
- Adding everything is about 2,700 pieces for Jason and 3,100 for Lucia, and takes a minute or two. You can stop it at any time.
- Each character has their own wardrobe, so switch and do it again for the other one.
- Tattoos, makeup and nails are included. Hair, beards and their colours aren't, because the game's wardrobe has no place for them; use Put something on.

</details>

<details>
<summary><b>Saved outfits and the garage</b></summary>

- **Wardrobe > Saved outfits** keeps everything you have on under a name: clothes, hair, beard, makeup and tattoos. Enter puts it back on. An outfit belongs to the character who wore it.
- **Vehicles > Garage** keeps the vehicle you are in, with its parts, paint and plate. Enter brings a new one to you.
- F4 on either gives it a hotkey. They are kept in `DiVIne\outfits.txt` and `DiVIne\garage.txt`.

</details>

<details>
<summary><b>Criminal record</b></summary>

- **Jason's and Lucia's profile**: Professional, Hardened, Violent, Psycho or Irredeemable, or an exact score from -100 to 10. **Lock** stops the game from changing it. This is written to your save.
- **Wipe everything** clears your stars, the police search, your crime record and every witness. Each part can also be done alone.
- **Call off the search** and **Forget my description** look through the game's memory for the police search, which can take a few seconds.

</details>

<details>
<summary><b>Taking cars</b></summary>

**No keys needed** opens the car nearest to you and any you reach for, and removes the key, hotwire and alarm checks. **Instant entry** also skips the walk to the seat, unless someone is in it. Vehicles you spawn never ask for a key.

</details>

<details>
<summary><b>Witnesses, crowds, fitness and rest</b></summary>

- **Player > Police and criminal record > Witnesses call the police**: as usual, after 30 seconds, after 2 minutes, or never. Police who see it themselves still react.
- **World > People > People around you**: run away, hands up, cower, dance, follow you, brawl or riot. It stops during missions and is off again each time you start the game.
- **Player > Body and fitness** sets strength, cardio and focus for Jason and Lucia. Changes are written to your save.
- **Player > Rest** skips time, heals you and can ask the game for its own autosave, which replaces the last autosave. Not during missions or with the police after you.

</details>

<details>
<summary><b>Mission skip</b></summary>

It works from free roam. A mission that is already running can't be skipped halfway, because the game locks its story while one is active.

</details>

<details>
<summary><b>Pictures</b></summary>

Select a vehicle in the spawn list, search, Favourites or your Garage and the game's own picture of it shows beside the menu. 279 of the 327 vehicles have one; trailers and trains mostly don't. Garage cars show the standard model, not your paint and parts.

The pictures are read from your own game (`data\ttdb\ui\ttdb_ui.ttpf`); none come with DiVIne and nothing is written. Weapons and most animals have pictures too. Turn them off with **Settings > Pictures**.

</details>

## Keys

| Key | Does |
| --- | --- |
| F3 / Insert | Open or close the menu (change it in Settings) |
| Arrows or numpad | Move, change a value |
| Enter | Use |
| Backspace | Back, then close |
| Tab | Search everything: vehicles, people, weapons, items, places, settings |
| F4 | Options for the selected row: add it to Favourites, or give it a hotkey |
| Hold Z | Bullet time |
| Hold U | Rewind up to 20 seconds |
| Hold B | Vehicle boost, when switched on |
| WASD, Space, Ctrl, Shift | Fly, in noclip and the free camera |

You can keep driving or walking while the menu is open.

## Controller

DualSense, DualShock 4 and Xbox controllers work, by cable or Bluetooth.

| PlayStation | Xbox | Does |
| --- | --- | --- |
| D-pad left + R1 | D-pad left + RB | Open or close the menu |
| D-pad | D-pad | Move, change a value (hold to repeat) |
| Cross | A | Use |
| Circle | B | Back, then close |
| Triangle | Y | Search |
| Square | X | Options for the selected row: Favourites, hotkey |
| L1 / R1 | LB / RB | Previous or next section; in long lists, a page up or down |
| Left stick, L3 | Left stick, click | Fly, faster, in noclip and the free camera |

An on-screen keyboard appears when something needs typing. While you use the menu with a controller, the game doesn't see these buttons. Sticks and triggers still reach it. Bullet time, rewind and boost are held keys on the keyboard only. To turn controller support off, use Settings > Controller.

<p align="center"><img src="docs/controller.png" alt="The menu with a PlayStation and an Xbox controller" width="800"></p>

## Favourites and hotkeys

Select almost anything in the menu, including a single vehicle, weapon or place, and press **F4**. From there you can keep it in Favourites, the first section, or give it a key.

- Hotkeys work with the menu closed. A switch flips, a choice moves to its next value, an action runs.
- Ctrl and Shift combinations work. A plain key also works while you hold Shift to sprint.
- The game doesn't see a key you've assigned. Movement keys, menu keys, Z, U and B can't be assigned.
- Actions that ask you to confirm, like skipping a mission, can't have a hotkey.
- Settings > Hotkeys lists them all. They are kept in `DiVIne\shortcuts.txt`.

## Plugins

Put `.asi` files in `DiVIne\plugins`. They load at start, or from Settings > Plugins. Only add plugins you trust: they run with full access, like any DLL. Plugins written for ViceHook still need ViceHook. To write one, see `src\divine_plugin.h` and `tests\sample_plugin.cpp`.

## If something goes wrong

Look in `DiVIne\DiVIne.log`. A game function that crashes is switched off until you restart, and the log names it. Settings are in `DiVIne\DiVIne.ini`; delete that file to reset them.

## Questions

If you have any questions, add me on Discord: **balukaa00**

## Build

Run `build.cmd` (Visual Studio with C++). `build.cmd test` builds the engine test, which checks the source against your own game executable without running it.

## Credits

DiVIne stands on the published work of **Kerosene**, **ViceHook**, **VISE**, the **GTA VI NativeDB**, **gtadb.org** and **GTAVIMap**. [licenses/NOTICE.md](licenses/NOTICE.md) says who did what.

## License

DiVIne's own code is under the [MIT License](LICENSE). The parts that come from other projects keep their own licences, listed in [licenses/NOTICE.md](licenses/NOTICE.md); the map locations and native names are CC BY 4.0, and most collectable positions are used on GTAVIMap's own terms.

DiVIne contains no game code or assets. It is not affiliated with Rockstar Games or Take-Two.
