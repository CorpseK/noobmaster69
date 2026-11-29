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
- **Checked, not just ordered**: a re-dress is checked again 2 seconds later, and loaded dismissed followers are
  checked one at a time in the background (one NPC every half second), so an NPC another mod undressed silently gets
  dressed again. In crowded cells at most two NPCs are dressed per frame, which keeps the load hitch small.
- **No load lag in crowded homes** (1.0.4): a dismissed follower who still wears exactly their original outfit is
  "parked". The outfit goes back on the NPC (in memory) and the pieces they wear get the outfit marker again, so the
  game dresses them during the load screen like any other NPC. Without this, every dismissed follower was stripped
  on cell load and dressed again afterwards, and each re-dress rebuilt that NPC's 3D (about 0.4s each). When they
  follow you again they are released as before. Followers wearing other gear keep the re-dress. If the game does not
  accept the outfit marker, the plugin undoes it and logs "Could not park".
- **Leaves intended undressing alone**: NPCs in the Skystone Castle pool (`LA_SS_NakedEffect`, or any active effect
  named "naked"/"undress"), in a SexLab animation (`SexLabAnimatingFaction`) or enslaved in Diary of Mine
  (`DOMPlayerSlaveFaction`) are not re-dressed and their remembered set is not changed. When it is over, the other
  mod gets 2 seconds to dress them, then anything still missing is put back.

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
  The background check puts the remembered set back, but for NPCs that SPID already dresses the way you want,
  not releasing them is the cleaner setup.

## Log

`Documents/My Games/Skyrim Special Edition/SKSE/FollowerOutfitUnlock.log` lists every release, remembered set,
re-dress (with the reason) and party join/leave.
