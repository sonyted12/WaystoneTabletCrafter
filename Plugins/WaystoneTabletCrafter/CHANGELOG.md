# Changelog

## 1.4.1

- Fixed: the whole-stash run and the Tablet Reforger no longer stop at a page of the Tablets tab with "Waiting for POEFixer to expose the active stash page grid...". One unusual item, or a tablet the game shows without a number, no longer blocks the page: the other tablets on it are used.
- A page that cannot be read at all is skipped after a few seconds, and the run goes on with the next one. The message at the end names the skipped pages, and `config/craft_log.txt` says what did not match.

## 1.4.0

- Tablet Crafter, new: it uses the same saved profiles as the Tablet Reforger, several for each tablet type, with must-have mods and minimum rolls. A tablet is done as soon as it fits one ticked profile. A type without a ticked profile is not crafted.
- Tablet Crafter: no more orbs go on a tablet that can no longer fit any ticked profile. Before, every tablet was filled up to 4 mods. To get 4 mods on the good ones, tick Fill good tablets up to 4 mods.
- Tablet Crafter: Whole stash tab, in batches. It fills your inventory with tablets from the Tablets page, lets Doryani identify them, crafts them, puts them away and takes the next ones. Choose a stash tab for the good ones and one for the misses, or let the misses go back. Tablets that already fit are left where they are. What is open now works on the open tab and your inventory, as before.
- Tablet Crafter: orbs from a stash tab or your inventory, how many of each orb to leave, and after how many good tablets it stops. One choice of orbs counts for all tablet types.
- Your old target mods are kept: each checklist becomes a profile named From Tablet Crafter. It is switched off, because a ticked profile also decides what the reforger keeps. Tick it to use it.
- Stash bar: a Whole stash tab button beside Inventory and Stash tab.
- Tablet Reforger, new and off by default: Craft After The Reforge. After each round Doryani identifies the new tablets, and Regal and Exalted Orbs (Orbs of Augmentation too, if you want) go on the ones that can still fit a keep profile. The good ones stay in your inventory, the others are reforged again, and the cycle takes more tablets from the stash until no set is left.
- An orb is used only when the missing mods still have a free prefix or suffix. You choose how many of a profile's mods a tablet needs first, how many orbs to leave, and after how many good tablets it stops.
- The orbs come from your stash: the cycle opens the tab that holds them for the crafting, then goes back to the tablets. Open that tab once and the plugin remembers it, or choose it from the list. You can also use orbs from your inventory.
- Doryani has to be in view and the game in English. He identifies everything in your inventory.
- Put results in: choose a stash tab for the new tablets. They go there after each round, so your inventory stays free. With Craft After The Reforge only the good ones go there.
- The stash tabs are chosen from a list of your own tabs. Open the stash once to fill it.
- Tablet Reforger: the tablets in your inventory stay there and are never reforged. Before, the cycle put them into the stash first.
- Reforged tablets that fit one of your keep profiles stay in the inventory. The others go back to the stash.
- With Reforge chosen on the stash bar, inventory tablets with mods from your profiles are marked: a green KEEP when a profile fits, a yellow 1/2 when only some of its mods are there. The stash bar and the message after the cycle count them.
- Tablets are taken from the stash faster. A Stash speed slider sets the pace.
- Fixed: with several unidentified results the cycle could mistake an older one for the newest.
- config\craft_log.txt has every step of the reforge cycle, so that a run that stopped can be explained.

## 1.3.0

- New Tablet Reforger: takes the tablets you do not keep out of your stash, reforges them three at a time at the Forgemaster's Bench, and puts the results back. It needs POE2Fixer 366 or newer. Reforging cannot be undone.
- Keep profiles: save as many as you want for each tablet type. A tablet that fits any switched-on profile is never reforged, and a type without a profile is left alone.
- In a profile, choose the mods, how many of them must match, which ones a tablet must have, and the lowest roll that counts. The list shows only the mods that the type can roll, and Selected shows only the ones you chose. A note tells you when no tablet can reach your minimum.
- Stash bar: a Craft / Reforge switch for tablets. Reforge marks each tablet KEEP or RFG, starts the cycle, or picks full sets of three from the open tab for you to reforge yourself.
- Only tablets go back to the stash after a reforge. The other items in your inventory stay.
- A hotkey for the reforge cycle. It is not set until you choose one.
- The bench cycle is from POEFixer's TabletReforge, so the plugin is now under the GPL-3.0 license.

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
