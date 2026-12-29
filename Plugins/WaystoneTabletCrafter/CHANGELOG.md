# Changelog

## 1.2.0

- Stash bar for tablets: Craft, Take and Stop buttons while the open tab has tablets. The arrows choose one tablet type or all of them.
- Take moves tablets from the open tab until the inventory is full. Pick any mix of Normal, Magic, Rare not full and Rare full (4 mods), with or without corrupted ones, or only tablets that hit your target mods.
- When a tab holds both maps and tablets, a switch on the bar chooses between them.
- Inventory and Stash tab buttons on the bar choose what Craft works on, for maps and tablets.
- Craft your inventory with currency from the stash: the bar also shows on a tab that holds craft currency when your inventory has maps or tablets to craft, with the currency in reach.
- Fixed: a missed click on an orb made the crafter pick up the map or tablet and swap it with the next ones. It now waits until the item has changed before the next click, puts a picked-up item back and tries the orb again.
- Click log: `config\craft_log.txt` records what a craft run clicked and what came of it.

## 1.1.0

- Stash bar: Craft, Take, Sort and Stop buttons under the stash grid while the open tab has maps. It can be moved, resized and minimized.
- Custom hotkeys in the General tab. Hotkeys now start a run only while the game is in front.
- Map Picker takes maps until the inventory is full. Set a pick count to limit it. Existing pick counts are reset once.
- Pick list: any mix of Normal, Magic, Rare not full and Rare full maps, in place of the rarity filter.
- New loadouts: Normal, Magic, Rare not full, Rare full and All uncorrupted.

## 1.0.0

- First release as a separate plugin: Waystone Crafter and Tablet Crafter from MeMyself.
- Removed the tablet Market Scan and its POESESSID setting.
