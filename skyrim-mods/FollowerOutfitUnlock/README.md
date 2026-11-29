# Follower Outfit Unlock

SKSE plugin, no ESP. A follower's default outfit becomes normal gear you can trade, and they keep wearing
what you give them, even after you part ways.

## Features

- **Tradeable default outfit**: talk to a follower (or load a save with followers) and their outfit pieces show up
  in the trade menu. Take them, swap them, sell them.
- **They wear your copy**: give a follower an enchanted or tempered copy of something they are already wearing and
  they put on exactly that copy, instead of ignoring it because the base item is the same.
- **No outfit resets**: the game no longer puts the original outfit back on when you change cells.
- **Dressed after dismissal**: the armor a follower wears while following you is remembered. Non-followers normally
  only wear outfit items, so the game undresses dismissed followers; this plugin puts the remembered set back on.
  Pieces you took away are skipped, nothing is duplicated.

## How it works

- Outfit items carry a hidden "outfit item" marker; the plugin removes it from a follower's items.
- The NPC's default and sleep outfit are cleared **in memory only** (never written to the save), so the engine has
  nothing to re-add. Uninstalling the DLL brings the original outfits back.
- Released followers and their remembered armor sets are stored in the SKSE co-save.
- All inventory work runs on the game's main thread.
- No hard-coded Address Library IDs: only CommonLibSSE-NG APIs and the `PlayerCharacter::Update` vtable slot.

## Requirements

- Skyrim SE 1.5.97, AE 1.6.x or AE 1.7.x (tested on 1.6.1170)
- SKSE and Address Library for SKSE Plugins for your game version

## Notes

- Once released, a follower stays released (also after dismissal) and will not change into sleep clothes.
- Other outfit managers (NFF/EFF outfit features, SPID outfit distribution) may fight with this plugin on the same NPC.

## Log

`Documents/My Games/Skyrim Special Edition/SKSE/FollowerOutfitUnlock.log` lists every release, remembered set,
re-dress (with the reason) and party join/leave.
