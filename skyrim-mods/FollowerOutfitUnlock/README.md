# Follower Outfit Unlock

> Released version and Nexus source: [CorpseK/Released-mods-by-Corpse.K](https://github.com/CorpseK/Released-mods-by-Corpse.K/tree/main/FollowerOutfitUnlock). Copy changes there when releasing.

Released on Nexus as **Wear What I Gave You** 1.0.0 (= internal test build 1.1.0). Nexus text: `nexus-description.txt`.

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
- **Leaves intended undressing alone**: the plugin does not fight mods that undress NPCs on purpose. Their
  remembered set is not changed meanwhile; when it is over, the other mod gets 2 seconds to dress them, then anything
  still missing is put back. Recognized automatically:
  - SexLab animations (`SexLabAnimatingFaction`), Diary of Mine slaves (`DOMPlayerSlaveFaction`), the Skystone Castle
    pool (`LA_SS_NakedEffect`).
  - Any active effect whose name or EditorID has a word like naked, nude, undress, strip(ped), bath(ing), swim,
    sauna, spa, onsen or hotspring.
  - (1.1.0) **Any bath / pool script, no setup needed**: an NPC who loses their body armor (or 2+ pieces at once)
    while standing in a cell they have been in for a few seconds was undressed by another mod, not by the game. The
    game's own undressing happens right after a load, a cell change or a dismissal, which are excluded. The NPC is
    left alone until they are in another cell; then they are dressed again as usual.
  - (1.1.0) **Fight detection**: if a re-dress keeps getting undone (more than 4 passes in 10 seconds), the plugin
    stops for as long as the NPC stays in that cell, instead of rebuilding their 3D again and again (the lag in
    homes with a bathhouse).

## How it works

- Outfit items carry a hidden "outfit item" marker; the plugin removes it from a follower's items.
- The NPC's default and sleep outfit are cleared **in memory only** (never written to the save), so the engine has
  nothing to re-add. Uninstalling the DLL brings the original outfits back.
- Released followers and their remembered armor sets are stored in the SKSE co-save.
- All inventory work runs on the game's main thread.
- No hard-coded Address Library IDs: only CommonLibSSE-NG APIs and the `PlayerCharacter::Update` vtable slot.

## Requirements

- Skyrim SE 1.5.97, AE 1.6.x or AE 1.7.x (tested on 1.6.1170)
- No other mod required. Skystone Castle, SexLab and Diary of Mine are only looked up when installed.
- SKSE and Address Library for SKSE Plugins for your game version

## Notes

- Once released, a follower stays released (also after dismissal) and will not change into sleep clothes.
- Other outfit managers (NFF/EFF outfit features, SPID outfit distribution) may fight with this plugin on the same NPC.
  The background check puts the remembered set back, but for NPCs that SPID already dresses the way you want,
  not releasing them is the cleaner setup.

## License and source

GPL-3.0 (see `LICENSE`), because the plugin is built with CommonLibSSE-NG, which is GPL-3. The release zip contains
the license as `SKSE/Plugins/FollowerOutfitUnlock-LICENSE.txt`. Source:
https://github.com/CorpseK/Released-mods-by-Corpse.K/tree/main/FollowerOutfitUnlock. On Nexus, all permission options
must be open (required by GPL-3).

## Log

`Documents/My Games/Skyrim Special Edition/SKSE/FollowerOutfitUnlock.log` lists every release, remembered set,
re-dress (with the reason) and party join/leave. NPCs left undressed on purpose show up as
`<NPC>: <reason>; leaving them undressed until they are out of <cell>` and `<NPC>: <reason> ended`.

## Tested

The release build (Nexus 1.0.0, same code as internal 1.1.0) was tested in-game on 1.6.1170 on 2026-12-09. Its log
starts with `FollowerOutfitUnlock v1-0-0-0`; older internal builds show `v1-1-0-0` or `v1-0-4-0`.

## History

- Nexus 1.0.0: public release of 1.1.0 (plugin version reset to 1.0.0).
- 1.1.0: generic undress detection (bath/pool scripts of any mod, effect names/EditorIDs with more words), stops
  the undress / re-dress fight after 4 passes until the NPC changes cell.
- 1.0.4: park dismissed followers that wear their full outfit (no load lag in crowded homes).
- 1.0.3: reliable re-dress, crowded cells, respect SexLab / DOM / Skystone undressing.
