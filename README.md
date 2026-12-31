# Waystone & Tablet Crafter

A POE2Fixer plugin (Plugin SDK v6) that crafts waystones and precursor tablets with the currency you have in your inventory or open stash tab, and reforges the tablets you do not keep.

## Features

**Waystone Crafter**

- Crafter: identify, upgrade and fill waystones, reroll with Chaos until your map-stat minimums are met, optional Omen and Vaal finish.
- Map Picker: moves matching maps from the stash until your inventory is full, with a pick list (Normal, Magic, Rare not full, Rare full), saved loadouts and a bad-mod skip list.
- Stash Tab Sorter: moves waystones into tabs or folders by rules you define.

**Tablet Crafter**

- Saved profiles for each tablet type (Ritual, Breach, Delirium, Expedition, Irradiated, Overseer, Abyss, Temple), shared with the Tablet Reforger: the mods, how many must match, must-have mods and minimum rolls. Matching tablets get a HIT border.
- Transmutation, Augmentation, Alchemy, Regal and Exalted steps, each switchable. It stops with a tablet as soon as it fits a ticked profile, and uses no more orbs on one that can no longer fit.
- Whole stash tab, in batches (POE2Fixer 366 or newer): takes tablets from the Fragment tab's Tablets page, lets Doryani identify them, crafts them with orbs from a stash tab or your inventory, and puts the good ones and the misses into the tabs you choose. Tablets in your inventory at the start stay there. Doryani has to be in view, and the game in English, if you tick Identify.
- What is open now: crafts the tablets in the open stash tab or your inventory where they are.
- Take: moves matching tablets from the open stash tab until your inventory is full, by kind, by tablet type, or only the ones that hit your target mods.

**Tablet Reforger** (POE2Fixer 366 or newer)

- Saved keep profiles for each tablet type: the mods to keep, how many must match, must-have mods and minimum rolls.
- One press takes the tablets that fit no profile out of the stash, reforges them in threes at the Forgemaster's Bench and puts the results back. Stand in your hideout with both in view.
- Tablets in your inventory stay there and are never reforged. Good results stay in the inventory as well, marked KEEP. A yellow 1/2 marks a tablet with some of your mods.
- Put results in: a stash tab of your choice for the new tablets, or only the good ones when the loop below is on.
- Optional loop: Doryani identifies the results, Regal and Exalted Orbs from a stash tab or your inventory try to finish the ones that can still fit a profile, and the rest is reforged again until the stash has no sets left. Doryani has to be in view, and the game in English.
- Corrupted, sanctified, unidentified and unique tablets are left alone, and so are tablet types without a profile.
- Reforging cannot be undone. The settings tab lists what would happen to each tablet in the open stash tab.

**Stash bar**

- Craft, Take, Sort and Stop buttons under the stash grid. It shows while the stash is open and the open tab has maps or tablets. Sort is for maps only.
- Inventory and Stash tab next to Craft choose what gets crafted. Currency always comes from both your inventory and the open tab.
- The bar also shows on a currency tab when your inventory has maps or tablets to craft.
- When a tab holds both, a Maps / Tablets switch appears on the bar.
- Drag it to move it, drag its bottom-right corner to resize it, and use - to minimize it.
- A run pauses while your mouse is on the bar, so that you can click Stop.

The mod list comes from `Resources\mod_categories\Tablet.json` in the POE2Fixer folder. The plugin makes no web requests.

## Hotkeys

These are the defaults. Change them in the General tab.

| Key | Action |
|---|---|
| F6 | Pick matching maps |
| F7 | Start waystone crafting |
| F9 | Start the stash tab sorter |
| F10 | Start tablet crafting |
| Not set | Start the reforge cycle |
| F8 | Stop (Esc always stops too) |

Crafting also stops when the game window loses focus.

If a craft run goes wrong, `config\craft_log.txt` in the plugin folder shows what it clicked. It holds item names, orbs and screen positions only.

## Install

1. Download `WaystoneTabletCrafter.zip` from [Releases](https://github.com/sonyted12/WaystoneTabletCrafter/releases/latest).
2. Extract it into the POE2Fixer folder. The DLL ends up in `Plugins\WaystoneTabletCrafter\`.
3. Restart POE2Fixer and enable the plugin in the Plugins tab.

### Moving from MeMyself

Turn off **Waystone Crafter** and **Tablet Crafter** in MeMyself's Modules tab first. Both plugins use the same hotkeys and would click at the same time.

To keep your settings, copy these from `Plugins\MeMyself\config\` to `Plugins\WaystoneTabletCrafter\config\` before you enable the plugin:

- `settings.json`
- `waystone_crafter.json`
- `tablet_crafter.json`

An old `tablet_crafter.json` may contain your POESESSID. This plugin ignores it, and drops it from the file the next time it saves. Do not share the old file.

## Build

Needs Visual Studio 2022 with "Desktop development with C++" (MSVC v143).

Open `WaystoneTabletCrafter.sln` and build **Release | x64**, or build and install in one step:

```powershell
.\build_and_install.ps1 -TargetRoot 'D:\path\to\POE2Fixer'
```

The DLL is written to `x64\Release\Plugins\WaystoneTabletCrafter\`.

### Releases

GitHub Actions builds every push to `main`. To publish a new version, raise the version in `POEFIXER_PLUGIN_INFO` (`Plugins/WaystoneTabletCrafter/WaystoneTabletCrafter.cpp`), add a section for it to `Plugins/WaystoneTabletCrafter/CHANGELOG.md`, and push. The release and its notes are created automatically.

## License

GPL-3.0, see [LICENSE](LICENSE). The reforge cycle in `Plugins/WaystoneTabletCrafter/reforge` is from [TabletReforge](https://github.com/POEFixer/TabletReforge), created by v1sualxD, based on Tablet Helper by Omer Faruk ARPA and maintained by POEFixer. The changes to it are listed in its [README](Plugins/WaystoneTabletCrafter/reforge/README.md).
