# Reforge cycle

The files here come from [TabletReforge 1.1.9](https://github.com/POEFixer/TabletReforge) (commit 4b5bd98), created by v1sualxD, based on Tablet Helper by Omer Faruk ARPA and maintained by POEFixer. License: GPL-3.0, see `LICENSE` in the repository root.

Changes for Waystone & Tablet Crafter (December 2026):

- `KeepProfiles.h` is new: several saved keep profiles per tablet type, with must-have mods and minimum rolls.
- `TabletRules.h`, `ReforgeInputs.h`: keep profiles decide which tablets stay, when a type has any.
- `TabletReforgeController.h`: the return step moves only tablets to the stash, not the whole inventory. A start needs 3 free inventory cells.
- `StatusText.h`: `EnglishText` is inline.
- `lang_en.generated.h`: texts for the changes above.
- `TabletReforge.cpp` and `SettingsFile.h` are left out. `../TabletReforger.h` takes their place.
