# Mein Auto

A spawner for the iFruit phone in GTA VI with only the oddest vehicles, made with [FruitBasket](https://github.com/hadobedo/FruitBasket). Pick one and it turns up in front of you.

- **98 vehicles** in 9 groups: mobility scooters, golf carts, the game's own Leonida Man set, food vans, art cars, donks, wrecks, machines, and a few that were found in the game's files
- **76 of them are one-off versions**: the model with the game's own complete list of parts and paint for it
- **Surprise me**, **The same again**, **Favorites** (Left on a vehicle) and **Search**
- **What works on this console** tries them one by one, takes each away again and notes the result. Nothing in the list is marked as working before your own console showed it

"Works" means: the game made the vehicle, the app found it in the world and every part on its list went on. "Works, not every part": it's there, but some parts didn't go on. It says nothing about how well it drives.

> **Where it stands: 0.3.1.** Spawning works on a PS5, and so does the note-taking. *Make it your own* has not registered anything on a console yet. The notes showed why it never found the story: the game keeps its scripts from `0x80000000000` up, where FruitBasket reads nothing for an app. 0.3.1 has the game read them instead; that part has only run on a PC, against a stand-in laid out the same way. Save by hand first, story mode only.

## Make it your own (experimental)

Registers the vehicle you're sitting in as Jason's or Lucia's personal vehicle, by asking the game's story to do it itself. That skips Moses' garage and Pay 'n' Spray, and what those check beforehand. Whether the story takes every vehicle isn't known: not for a scooter, a boat, a helicopter or a tank.

- **Check first** only reads. It compares the script engine, the story's scripts and its vehicle service with what this was made for, and shows what it found. If anything differs, it stops there and nothing is called
- **Register the one you're in** shows up once that's all there. It only says it's yours when the story itself names your vehicle, both in the garage and as the one it keeps track of
- The vehicle you have now can leave your garage: the people who worked this out warn for that
- **Write down how a garage does it** watches while you register a vehicle in a garage yourself, and writes which of the game's scripts did what to `/data/fruitbasket/apps/meinauto/register.txt`. For that long, three of the game's functions (put the registered mark on, read it, make a vehicle the player's) take a detour through a note-taker; stopping puts their own code back. The file holds addresses, script numbers and handles of the game, nothing about you
- If it says it went wrong: don't save, restart the game

## Good to know

- Boats turn up in front of you, on land too: stand at the water
- The wheelchair, the inflatables and the two DZYs never get you seated, even with *Get in right away* on: it isn't known whether they have a driver's seat
- If the game stops during a vehicle, that one is marked and left out of *Surprise me* and of the ones still to try
- Speedy Boomazoom misses a few parts: the game's list for it has 5 that only its mission model takes
- Results and favorites are in `/data/fruitbasket/apps/meinauto/seen.txt`

## Needs

FruitBasket 0.3.6 or newer, and GTA VI PPSA38500 version 01.002.001. On any other version it does nothing.

## Sources

`odd.py` stops the build when a model isn't in the game's data, or a one-off version has no complete parts list.

- Models: XeMo's [Basic Menu](https://github.com/insertwhatever/basic-menu-src) and [GTA VI Web Menu](https://github.com/firmanjml/gta6-web-menu)
- Parts lists, weights and gears, from the game's own data:
  Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage)
  This is a modified version of its vehicle lists, not the official Save Garage, and NotHGM doesn't make, check or support it. Its terms are in [NOTICE-save-garage](NOTICE-save-garage). The lists were collected by DKSus17, someasshole, XenoKing, SaveRift and others: see its CREDITS.md. Changed: only names, models and part lists, written as C
- The sets: [GTA 6 Pros](https://www.gta6pros.com/vehicles/standouts) and [GTA Playbook](https://gtaplaybook.com/gta6/answers/standout-vehicles/), which agree
- What they look like: those two, [Tracker.gg](https://tracker.gg/gta6/map/standout-vehicles) and [Game Checklists](https://game-checklists.com/gta6/standout-vehicles-checklist/). Where they disagree or say nothing, the app only names the set
- Registering a vehicle: which script functions, in which order, from the personal-vehicle registration of ScriptHook VI (modpapi) as found in [VIctoryTrainer](https://github.com/Keel62155/VIctoryTrainer) (GPL-3.0), which has the PS5 addresses of the script engine too, and [Kerosene](https://github.com/ACDevkit/Kerosene/pull/419) (MIT). `own.c` and `cave/own.c` are written for this app
- The vehicle creation request, and how parts and paint are fitted: [OpenLeonidaLoader](https://github.com/bizkut/OpenLeonidaLoader), a reconstruction of AlexZero's LeonidaLoader

XeMo asks projects that use their work to give credit, stay open source in a public repository and never be sold. Please keep to that.

GPL-3.0 ([LICENSE](LICENSE)). Not affiliated with Rockstar Games, Take-Two or Sony.

## Build

    make test        # on a PC: python3 with numpy and Pillow, a C compiler
    make release     # needs the PS5 payload SDK in PS5_PAYLOAD_SDK

`odd.txt` is the list, `app.c` the menu, `spawn.c` the delivery, `tune.c` the parts, `own.c` the registration, `rec.c` the note-taking, and `cave/` what runs in the game.
