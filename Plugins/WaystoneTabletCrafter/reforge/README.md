# Reforge cycle

The files here come from [TabletReforge 1.1.9](https://github.com/POEFixer/TabletReforge) (commit 4b5bd98), created by v1sualxD, based on Tablet Helper by Omer Faruk ARPA and maintained by POEFixer. License: GPL-3.0, see `LICENSE` in the repository root.

Changes for Waystone & Tablet Crafter (December 2026):

- `KeepProfiles.h` is new: several saved keep profiles per tablet type, with must-have mods and minimum rolls.
- `TabletRules.h`, `ReforgeInputs.h`: keep profiles decide which tablets stay, when a type has any.
- `TabletReforgeController.h`, `ReforgeInputs.h`, `InventoryContents.h`: the tablets that are in the inventory at the start stay there and are never reforged. Results that fit a keep profile stay in the inventory too. The return step moves only the other tablets to the stash, not the whole inventory. A start needs 3 free inventory cells. A lost cursor is written to the log.
- `LoopHooks.h` is new, and `TabletReforgeController.h` has the optional loop: identify the results at Doryani, craft them, keep the ones that fit and reforge the others again.
- `LoopHooks.h`, `TabletReforgeController.h`: a run without the bench for the Tablet Crafter (`craftOnly`): fill the inventory from the stash, identify, craft, put away, repeat. It knows its tablets by their place in the inventory.
- `GameText.h`: the copied text of a normal tablet counts as checked when it has no magic or rare line.
- `TabletStashDiscovery.h`, `TabletReforgeController.h`: a stash page that does not match exactly is used when its cells nearly agree, or else skipped, and the reason is written to the log.
- `StatusText.h`: `EnglishText` is inline.
- `lang_en.generated.h`: texts for the changes above.
- `TabletReforge.cpp` and `SettingsFile.h` are left out. `../TabletReforger.h` takes their place.
