# SpouseOutfits: trang phục + vũ khí cho NPC nữ (bản CHỐT)

## Thêm 2026-12-19: 17 follower của `MFR - House Followers.esp` (chưa test trong game)
NPC phụ: người dùng chỉ cần hợp class và không SMP. 16 pháp sư (không giáp nặng, một dao găm làm vũ khí phụ, mỗi người
một loại), Celestine là chiến binh giáp nặng. Bỏ mọi mũ trùm/khuyên tai/món SMP. Bộ có giày đế cao (đáy mesh < -3) thì
thay giày phẳng của bộ khác. 14 thư mục mod được khôi phục từ Thùng rác để gộp (Dwemer Sentinel khôi phục nhưng không dùng); build dùng profile tạm
(`_work\sobuild_mo2`, junction tới `MO2\mods`), không đụng profile thật. `--keep-ids` giờ cho thêm outfit mới: outfit cũ
giữ số, outfit mới lấy số sau mọi record cũ. `--keep-fix-version 1141850126`: 50 NPC cũ không bị SetOutfit lại.

**Đổi lần 2 (2026-12-20, người dùng chốt):** chỉ dùng mod trong separator NSFW Armory của profile 131226, ưu tiên ELLE, rồi Obi / FafnyB; mọi món của 17 người là của 3 tác giả này. Bộ mà 50 NPC cũ đang mặc không đụng. Váy/áo SMP ngắn (Embla, Apothecary) chuyển CBPC (`merge.cbpc_cloth`). Giày ghép từ bộ khác được đo trên mesh (`_work\house_followers\boot_clip_check.py`: đếm điểm quần/tất lòi ra ngoài giày) và chọn đôi không xuyên.

| NPC (ID trong MFR - House Followers.esp) | Trang phục | Vũ khí |
|---|---|---|
| Nasira 000813 (Redguard) | Obi's Crimson (áo, quần, găng, giày của bộ); bỏ áo choàng SMP, mũ | Steel Dagger |
| Telvi Arano 00081B (Dunmer) | FB Master Thief (giáp, găng, vai, túi, giày của bộ); bỏ mũ trùm. Nightshade Mistress bị loại sau test (quá hở) | Ebony Dagger |
| Livia Marcella 000820 | Arcane Mage Restoration (FB), chỉ còn cô mặc bộ này | Silver Dagger (HA) |
| Elise Jeanard 000827 (Breton) | ELLE Dremorn Witch màu 1 (bodysuit, bracers, vai, khăn vai, tay áo, đai); bỏ váy/váy lót/cổ/nón/dải đùi (SMP) + giày Apothecary White (ELLE) | Dwarven Dagger |
| Hildrun 00082B (Nord) | ELLE Knight Elaine màu 1 (váy, giáp ngực, corset, vai, tay, găng, đai, dải đùi, cổ); váy SMP → CBPC; bỏ Leg Armour (liền giày gót) + giày Viper đen (FB). Dark Assassin bị loại sau test (quá hở) | Nordic Dagger |
| Cassia Rufinia 000830 | ELLE Apothecary (áo, quần, đai, giày); áo + đai SMP → CBPC; bỏ mũ trùm | Polished Silver Dagger (HA) |
| Aurelia / Margaux / Brynhild | giữ Mageali màu 1 / 2 / 3 | như cũ |
| Zaira 00083D (Redguard, hầu gái) | ELLE Dangerous Gladiator (áo, váy, vai, tay, tất, quần lót); bỏ Greaves + giày Obi's Rogue, tất thu vào giày. Knight Winds bị loại sau test 3 (ống quần thu vào xăng-đan Roca bị thắt vào chân) | Wicked Dagger (IW) |
| Tharwen 000844 (Bosmer) | ELLE ZK Rogue (bodysuit, armlets, găng, vai, dây đùi); bỏ mũ trùm SMP + giày Roca 2 | Elven Dagger |
| Sigrun 000853 (Nord) | ELLE Embla (váy, đai, găng, dải đùi); váy SMP → CBPC + giày Obi's Rogue Dark | Orcish Dagger |
| Aranwe 00085B | giữ Sparrows Mage + giày Arcane Mage | Glass Dagger |
| Celestine 000863 (ma cà rồng, pháp sư từ 2026-12-20) | Obi's Vampire Clothing (áo, áo khoác, găng, vòng cổ) + giày Master Thief (FB); trước đó: Abyss (không có quần), Necromant (chuyển cho Solveig) | Daedric Dagger |
| Solveig 0008F4 (Nord, NPC mới, chiến binh giáp nặng thay Celestine) | ELLE Necromant (bodysuit, giáp ngực, giáp đùi, vai, bracers, claws, giày của bộ); bỏ mũ, đai SMP, mặt nạ | Dwarven Sword, Shield, Bow + 30 tên |
| Faryne Dres 00086F | Elven Assasin màu 5 + giày Viper (FB) | Black Sting Dagger (IW) |
| Amira 000872 (Redguard) | ELLE Warrior màu 1 (áo, quần ngắn, giáp ngực, vai, găng + giáp găng, đai, băng tay, khăn); bỏ giáp ống chân + giày Roca 1 | Spearblade (IW) |
| Nirelle 00087C | Elven Assasin màu 2 + giày Master Thief nâu (FB) | Elven Dagger |

Test lần 2 (2026-12-20): Hildrun/Telvi quá hở (đổi như bảng); Celestine mất bàn chân + giày: `add_slots` [-37] chỉ bỏ slot trên ARMO, ARMA giáp chân Abyss vẫn giữ 37 nên giày Volkihar không hiện; tool giờ bỏ cả trên ARMA. Đai Apothecary dính sàn: **mod `Bodyslide & OutfitStudio Output` xếp ưu tiên cao hơn `SpouseOutfits Merged` trong MO2 nên mesh gốc (chưa gắn xương, chưa tuck, còn gót) đè bản đã sửa**; SpouseOutfits Merged phải nằm dưới BodySlide Output.

**Vũ khí (2026-12-20, người dùng yêu cầu):** mỗi pháp sư đúng một món 1 tay, đa dạng (kiếm, rìu, chùy, chỉ 1 dao), đồ thường (vanilla / Heavy Armory / Immersive Weapons), không đồ unique (bỏ Orgnum's Dagger, Spearblade, Black Sting...). Nasira Steel Scimitar (IW), Telvi Ebony Shortsword (HA), Livia Imperial Mace (HA), Elise Forsworn Hatchet (HA), Hildrun Nordic Sword, Cassia Polished Silver Dagger (HA), Aurelia Steel Hatchet (HA), Zaira Redguard Shortsword (HA), Tharwen Elven Hatchet (HA), Margaux Silver Mace (HA), Sigrun Nordic Hatchet (HA), Aranwe Glass Sword, Celestine Daedric Shortsword (HA), Brynhild Steel Mace, Faryne Steel Shortsword (HA), Amira Redguard War Axe (HA), Nirelle Elven Sword; Solveig bộ Ebony (kiếm, khiên, cung, 30 tên). Cột vũ khí trong bảng trên là cũ.

Bảng dưới là bản đầu (2026-12-19), giữ để tra lịch sử.

| NPC (ID trong MFR - House Followers.esp) | Trang phục | Vũ khí |
|---|---|---|
| Nasira 000813 / Telvi Arano 00081B / Livia Marcella 000820 / Elise Jeanard 000827 / Hildrun 00082B | Arcane Mage theo trường: Destruction / Illusion / Restoration / Conjuration / Alteration (áo, găng, giày, đai, vòng cổ) | Steel / Ebony / Silver (HA) / Dwarven / Nordic Dagger |
| Cassia Rufinia 000830 | Dwemer Researcher Outfit (vải) + giày, găng | Polished Silver Dagger (HA) |
| Aurelia Vesuia 000835 / Margaux Belyn 00084B / Brynhild 000869 | Mageali màu 1 / 2 / 3, bỏ Belt (SMP) | Iron Dagger / Orgnum's Dagger (IW) / Stalhrim Dagger |
| Zaira 00083D | Knight Winds đỏ (áo, quần, găng) + giày Noble Pathfinder | Wicked Dagger (IW) |
| Tharwen 000844 | Noble Pathfinder (giáp, giày, bao tay, áo choàng) | Elven Dagger |
| Sigrun 000853 | Simple Ancient Nord Dress + giày Dwemer Researcher | Orcish Dagger |
| Aranwe 00085B | Sparrows Mage (áo, quần, jacket, găng) + giày Arcane Mage; ống quần thu vào giày (`clip_fix.tuck`, cắt z 26) | Glass Dagger |
| Celestine 000863 | Obi's Abyss (người dùng chọn; Dwemer Sentinel bị loại vì không nữ tính): Top, Arms, "Boots" (thật ra là cả giáp chân, đế cao -7.9: bỏ slot 37 bằng `merge.add_slots` [-37], ẩn shape `Leather_Heel` bằng `merge.clip_fix.hide`) + Volkihar Knight Boots (giáp nặng, tối màu, phẳng) | Dwarven Sword, Dwarven Shield, Dwarven Bow + 30 tên |
| Faryne Dres 00086F | Elven Assasin màu 5 (váy, đai, vai, găng) + giày Noble Pathfinder. Wilderness Witch bị loại sau test: body trong mesh váy thiếu ống chân | Black Sting Dagger (IW) |
| Amira 000872 | Obi's Leather Outfit bản giáp 41 (Bra & Jacket, bụng, chân, đai, găng, cổ) + giày Dwemer Researcher (giày Noble cao tới giáp gối, xuyên); tất Legs V1 thu vào giày (`clip_fix.tuck`) | Spearblade (IW) |
| Nirelle 00087C | Elven Assasin màu 2 (váy, đai, vai, găng) + giày Noble Pathfinder | Elven Dagger |

Test lần 1 (2026-12-19): ổn trừ Faryne (thiếu ống chân), Amira và Aranwe (giày xuyên quần/tất), đã sửa như bảng.
Test: console `bat sotesthf` (placeatme 18 người; tiền tố FE1B5 = chỉ số ESL [FE:437] trong skse64.log ngày 2026-12-20, trước đó FE18B).

## Thay đổi 2026-12-12 (đã chốt, chưa test trong game)
Bảng này **đè lên** các bảng cũ bên dưới cho những NPC có tên ở đây. Món cụ thể (FormID) xem `outfits.json`.
- **Bỏ khỏi mod**: Annekke Crag-Jumper, Muiri, Mirabelle Ervine. **Bỏ toàn bộ mod Deze** (tắt 4 mod Deze trong MO2).
- **Gộp mod**: `build_spouse_outfits.py --merge` copy đồ (ARMO/ARMA/TXST/KYWD, vũ khí đi kèm bộ đồ, công thức temper)
  + mesh/texture/BodySlide của các mod trang phục vào **một** `SpouseOutfits.esp` (ESL, master chỉ còn vanilla).
  Plugin của Heavy Armory / Immersive Weapons / LotD vẫn ngoài (SPID trỏ thẳng). Tắt toàn bộ mod trong separator
  "NSFW Armory" của MO2 sau khi bản gộp chạy ổn. FormID đổi → dùng cho lần chơi mới. Đồ có enchant của mod mất enchant.
- **Giày phẳng**: người dùng bỏ Heels Fix (lag, freeze). Tool **xóa mọi dấu gót** (HH_OFFSET/SDTA) trong mesh và
  ShapeData khi gộp, nên gót thấp (≤ ~3, mũi giày lún ≤ 3 đơn vị) chấp nhận được. Gót cao (Knight Winds 6, Knight of the
  Village 6, Elven Assassin 9) vẫn bị loại vì sẽ lún sàn. Đo: `nif_heel` + điểm thấp nhất của mesh giày.
- **SMP**: tool ghi `SMP mesh:` vào `merge_report.txt`. Akatosh Paladin có "skirt" SMP ngắn (hông đến giữa đùi), giữ.
- **SMP → CBPC / gắn cứng** (`tools/rebind.py`, tự chạy trong `--merge`): không có FSMP thì xương vải riêng của SMP không có
  trong skeleton, vải dính thẳng xuống sàn. Tool gắn mọi xương đó vào xương thân gần nhất (cột sống, hông, đùi). Vải cần lắc
  khai trong `merge.cbpc_cloth` của `outfits.json`: phần dưới eo gắn vào xương váy XPMSSE (`SkirtB/F/L/RBone01-03`) và sinh
  `SKSE/Plugins/CBPCMasterConfig_SpouseOutfits.txt` + `CBPConfig_SpouseOutfits.txt`, chỉ áp cho NPC đã khai. Dùng bộ số "cơ bản"
  (cứng): bản mềm làm vải lún vào người. Đang dùng cho Coat của Sylgja; Fur ở vai không có xương CBPC nên gắn theo lưng.
  ShapeData của BodySlide được sửa cùng lúc, build lại vẫn giữ.
- **Texture**: thu nhỏ phải có `-sepalpha`. Thiếu nó, texconv nhân màu với alpha khi thu nhỏ: normal map có alpha (độ bóng)
  bằng 0 bị đen từng mảng, trong game thấy răng cưa.
- **Bỏ Wolf Leather Circlet** của Ghorza (che mặt).
- **Chống xuyên đồ** (`tools/clipfix.py`, khai trong `merge.clip_fix`, tự chạy trong `--merge`):
  - Borgakh / Orcish Marauder: mặt giáp của tác giả thiếu slider ngực, OBody đổi dáng là ngực đâm ra. Tool chép slider thiếu từ body.
  - Hilund / Rookie Warrior: ống quần to bằng giày ngay trong mesh gốc. Tool bỏ phần quần nằm trong giày, thu mép ở miệng giày.
    Mesh quần này chỉ hợp khi mặc kèm giày của bộ.
- **Jordis lòi bàn chân**: bộ Akatosh Paladin liền giày nhưng món đồ chỉ khai slot 32, nên game vẫn vẽ bàn chân trần. Thêm slot 37
  qua `merge.add_slots`. Đã soát cả 50 bộ, không bộ nào khác bị.
- **Khiên Hold**: đủ 8 housecarl. Thêm Hjaalmarch (0214EF) cho Valdimar, Pale (0214F7) cho Gregor (đeo lưng).
- **Đổi bộ lần 3** (người dùng chọn): Argis, Gregor, xem bảng dưới. Gregor đã thử Legend Iron rồi bỏ: xóa dấu gót 3.0 thì lún hẳn bàn chân.
  Ebonscale cũng loại (gót nhọn 5.0).
- **Sửa link hỏng trong mesh** (`fix_links`, tự chạy trong `--merge`): đường dẫn texture khai trong `merge.texture_fix`; link `.tri`
  trỏ tới file không có thì trỏ về file `.tri` của chính mesh.
- **`--keep-ids <SpouseOutfits.esp cũ>`**: build lại mà giữ FormID của đồ đã có, đồ mới nối vào cuối.
- **`merge.bodyslide_only_used`**: mod có quá nhiều biến thể thì chỉ copy dự án BodySlide đang dùng.
- **Vũ khí** (2026-12-12): pháp sư chỉ cần một món 1 tay để dùng khi hết magicka (không nhất thiết dao găm).
  Ưu tiên vũ khí cùng mod; housecarl vẫn giữ khiên Hold. Nhờ Immersive Equipment Displays, khiên thừa đeo trên lưng cũng đẹp.

| NPC | Trang phục | Loại | Vũ khí mới / ghi chú |
|---|---|---|---|
| Lydia | Royal Vanguard (Aokili) | nặng | Royal Queen Lance (cùng mod) + khiên Whiterun |
| Argis | Ebony Dwarven Armor (Gigaduex), bỏ mũ, gót 0 | nặng | giữ |
| Gregor | Elmlock (Kreis): Armor, Gloves, Boots, Hood bản hạ xuống (gót 0, không SMP) | nhẹ → nặng | Elmlock Blade (2 tay, cùng mod), giữ khiên Pale + Crossbow |
| Alessandra | EGIL Demon Hunter II Templar (như cũ). Đã thử Ashtoreth Cleric rồi bỏ: dây và medal kim loại của tác giả lắc/co như vải | nặng | Templar Sword (cùng mod) |
| Iona | Ebony Valkyrie (Boots phẳng) | nặng | giữ |
| Jordis | Ashtoreth Akatosh Paladin (gót 2.6, xóa) | nặng | giữ |
| Uthgerd | Vindicator (Aokili), giữ Apron | nặng | giữ |
| Hilund | Rookie Warrior (FafnyB) | nặng | giữ |
| Rayya | Sentinel Knight (FafnyB, gồm Cape và Cloth ngắn) | nặng | 2× Sentinel Sword (thích song kiếm) + khiên Falkreath |
| Jenassa | Obi's Wyrm Slayer | nhẹ | giữ |
| Serana | Dread Sovereign (Boots Flat, gồm Cloth ngắn) | nhẹ | Soulbinder Sword (cùng mod) |
| Ugor | Kestrel (FafnyB) | nhẹ | Orcish Bow (Lacey Ranger Bow mất theo bộ cũ) |
| Bagrak | Sellsword (FafnyB, gót 0.5) | nhẹ | thêm Hawk Dagger (cùng mod) |
| Temba | Northgirl | nhẹ | Iron Hunter's Spear (IW) |
| Illia | Witch Slayer (FafnyB) | nhẹ | Witchbane Sword (cùng mod) |
| Angi | Ufoksen Reinforced Leather | nhẹ | giữ |
| Ganna | Aokili Senecio (thép) | nhẹ | giữ |
| Gemma | giữ Obi's Traveler's Romper | | giữ |
| Camilla | Xtudo Colovian Leather (3BA Nekomata17) | quần áo | giữ |
| Bolfrida | ELLE Tavern Maid (đồ cũ của Ysolda, gót 1.7) | quần áo | giữ |
| Ysolda | Publican Outfits | quần áo | giữ |
| Faralda | Mage's Daily Outfit (đồ cũ của Aduri) | nhẹ | giữ |
| Aduri | Roaming Girl's Attire (gót 2.0) | nhẹ | giữ |
| Brelyna | Morrowind Netch Leather | nhẹ | thêm Netch Leather Shield (đeo lưng) |
| Dravynea | ELLE October Seer | nhẹ | giữ |
| Avrusa | Ashlander Apparel (bản quần áo) | quần áo | giữ |
| Ghorza | Wolf Leather Armor | nhẹ | giữ |
| Sylgja | Cold Foreigner (bản quần áo, giữ Fur và Coat, tắt file SMP của Fur, gót 0.37) | quần áo | giữ |

Mod không ai dùng nữa sau đợt này: ELLE Warrior, Knight Winds, Goddess of War V2, Elven Assassin, Sparrows Mage,
Mageali, Dark Rebel, ZK Rogue, Ginnungagap, J3 Elegant Explorer, Knight of the Village, Lacey Ranger, BDE, Obi's Skirt and
Shirt, Simple Ancient Nord Dress, Deze (4 mod). Đã loại vì gót cao hoặc lý do khác: xem bộ nhớ dự án.

Chia bằng **SPID** (`SpouseOutfits_DISTR.ini`, lọc theo base FormID của từng NPC). Bảng dưới là bản chốt cuối cùng;
lịch sử lựa chọn xem trong git log của file này.

## Ràng buộc
- Body **CBBE 3BA**, **không SMP**: FSMP tắt, món nào có SMP thì dính xuống sàn (đã gặp với Skyforge Assassins,
  Guardian Goddess, Yokuda, 2026-11-28). Kiểm tra bằng mesh: chuỗi `HDT Skinned Mesh Physics Object` trong nif (cả nif
  ShapeData của BodySlide), file `.xml` trong meshes. Tóm tắt Nexus của ELLE ghi "armour" vẫn có thể có mảnh SMP (mô tả chi
  tiết mới liệt kê). Mảnh SMP chỉ là phụ kiện thì bỏ mảnh đó, mảnh chính là SMP thì bỏ cả bộ. Goddess of War V2: CBPC, ổn.
- Đã có **Somewhere in Between** (Dayhawk) và **Guards Armor Replacer** (NordwarUA): không đè, không đề xuất lại.
- Chỉ đồ **mới, standalone**; không replacer. Không bikini, không đồ hiện đại, không đồ từ game/phim khác.
- **NSFW chỉ cho 3 nữ tu Dibella** (Anwen, Orla, Senna).
- Mỗi mod trang phục chạy qua `tools/strip_outfit_plugin.py`: chỉ giữ đồ + công thức temper. Ẩn trong MO2 các file chia
  đồ đi kèm mod (`*_DISTR.ini`, `*_KID.ini`, SkyPatcher, Container Distribution Framework, `*_SWAP.ini`).
  Deze: cài bản **without NPCs**.
- Temper: chỉ giữ công thức temper có sẵn trong mod; mod nào không có thì thôi, **không thêm** (người dùng quyết 2026-11-27).
- **Không đồ đội đầu che tóc** (người dùng dùng NPC replacer, muốn thấy tóc): không đưa vào Outfit món nào chiếm slot 30
  (head), 31 (hair) hoặc 41 (long hair): mũ trùm, mũ giáp, tóc giả. Vòng/vương miện chỉ dùng slot 42 (circlet) thì được.
  Đã quét plugin trên máy, các món phải bỏ:
  - Deze Clothing: mọi Hood (Restoration, Apprentice, Journey, Destruction, Court).
  - C5Kev's Flirty In Fur: 00FlirtySkirtHelm. Nord Steelheart: ArmorSteelHeartHelmet (Crown slot 42 thì được).
  - COCO Goddess of War V2: GWV2_hair*/hairsmp* (tóc giả), GWV2_helmet01/02 (slot 42 nhưng che tóc, người dùng đã xem).
  - Iron Battlemage: mọi Helmet/Hood. Wayward Ranger: Hood. Draugr Wanderer: Hood. Obi's Hood and Steel: 1_H&S_Hood.
  - Dragonbone Barbarian: Helmet. Orcish Marauder: Helmet. Obi's Common Outfit: 1_Obi_CommonHood.
  - Hunting Grounds: mọi HHHood có tóc/mũ; HHHoodOff (khăn hạ xuống, slot 44) thì được.
  - Wayward Knight: mọi Helmet, Helmet Crest. ELLE Warrior: Hair.
  Mặt nạ (không che tóc nhưng che mặt): Obi's Masquerade Mask (đã bỏ), West Wind AssaultMask: bỏ luôn.

## Nhóm vợ (ứng viên kết hôn nữ, không phải follower)
| NPC | Base ID | Trang phục (ID Nexus) | Ghi chú |
|---|---|---|---|
| Anwen | 00013386 | Hezimao 42 Dress (110988) | NSFW. Váy ren xuyên thấu, ngắn |
| Orla | 000133B0 | Korana Priestess Of Dibella (112973, file 3BA) | NSFW |
| Senna | 000133B7 | **CHỐT: Bisquits Pain Bringer** (111059, contentcat) | NSFW. Dây xích + trang sức vàng; cùng tác giả với Anwen/Orla |
| Taarie | 000132AB | Obi's Masquerade Outfit 3BA (116474) | **Không dùng mặt nạ** |
| Dravynea | 0001365F | Deze Clothing – Mage (50446), bộ court wizard/College | |
| Avrusa Sarethi | 00019BFE | Deze Clothing – Alchemist + Crafter boots (50446) | |
| Ghorza gra-Bagol | 0001339A | Deze Clothing – Blacksmith + Crafter boots (50446) | |
| Morwen | 018FA9 (Dragonborn.esm) | ELLE Tribal Scout 3BA (95333) | |
| Sylgja | 000C3A3F | Deze Clothing – tạp dề (Blacksmith/Alchemist) + Crafter boots (50446) | |
| Ysolda | 00013BAB | ELLE Tavern Maid (108334) | Ysolda muốn mua lại Bannered Mare. Trước: Deze Dealer (vanilla quá) |
| Hilund | 01A515 (Dragonborn.esm) | Deze Armor – Steel Plate A, có váy (49318) | |
| Temba Wide-Arm | 000658D2 | Knight of The Village 3BA (62364) | |
| Camilla Valerius | 0001347B | Obi's Skirt and Shirt 3BA (128400) | |
| Viola Giordano | 00014129 | DD – Temio Cloth 3BA (125970) | |
| Aeri | 0001360B | **TERA Leather Archer Set 3BA** (143500), bỏ Glamourfists. Bỏ Flirty In Fur (2026-11-28): giày nâng 11, cao ngổng khi đứng | Nord Hero Hatchet (HA, tiều phu người Nord); bỏ Flirty Skirt Sword |
| Gilfre | 0001367A | Toughened Traveler Outfit (gốc 54471 + 3BA 54584) | |
| Shahvee | 0001411A | Bỏ qua | Argonian |

## Follower (housecarl, hireling, follower lẻ)
Housecarl: có mod AIO đổi mọi housecarl thành nữ, FormID giữ nguyên. Follower thuộc phe lớn (Companions, Dawnguard...) giữ đồng phục phe, trừ Colleague of Winterhold.
| Follower | Base ID | Trang phục (ID Nexus) | Ghi chú |
|---|---|---|---|
| Lydia (Whiterun) | 000A2C8E | ELLE Warrior (129907), bỏ Hair | Áo/găng/giày đổi sang giáp nặng |
| Argis the Bulwark (Markarth) | 000A2C8C | Deze Armor – Dwemer (49318) | |
| Iona (Riften) | 000A2C91 | ELLE – Ginnungagap 3BA (97931) | |
| Jordis the Sword-Maiden (Solitude) | 000A2C8F | COCO Goddess Of War V2 (78335), bản bạc | CBPC |
| Calder (Windhelm) | 000A2C90 | Nord Steelheart (gốc 110922 + 3BA 111014) | |
| Gregor (Dawnstar) | 00521E (HearthFires.esm) | Sovngarde Steel Armor (76115, file 3BA) | |
| Valdimar (Morthal) | 00521B (HearthFires.esm) | Iron Battlemage Armor 3BA (73162) | |
| Rayya (Falkreath) | 005215 (HearthFires.esm) | Obi's Leather Outfit 3BA (94495), bản Bra & Jacket | Áo/găng/legs đổi sang giáp nặng. Yokuda: Belt SMP, đã bỏ |
| Jenassa | 000B9982 | ELLE Elven Assassin (128383) | Người dùng chọn 2026-11-28 |
| Mjoll the Lioness | 0001336B | Wayward Knight Set (112793), giáp nặng, bỏ mũ/crest, dùng Skirt không SMP | Guardian Goddess: Skirt SMP, đã bỏ |
| Uthgerd the Unbroken | 000918E2 | ELLE Knight Winds (89980), màu đen | Áo/găng/giày đổi sang giáp nặng |
| Eola | 0001990F | ELLE Wicked Corruption (108088) | Người dùng chọn 2026-11-28 |
| Aranea Ienith | 00028AD0 | **Obi's Common Outfit** (110678), bỏ mũ. Bỏ Hood and Steel (2026-11-28): giày nâng 12; đã tắt mod | |
| Illia | 00048C2F | ELLE Sparrows Mage (96211) | Dremorn Witch: váy SMP, đã bỏ |
| Serana | 002B6C (Dawnguard.esm) | ELLE Dark Rebel 3BA (102957) | |
| Frea | 017934 (Dragonborn.esm) | Dragonbone Barbarian 3BA (47466, cần bản gốc) | |
| Borgakh the Steel Heart | 00019959 | Orcish Marauder Armor 3BA (64629) | |
| Ugor | 00019E1A | C5Kev's Lacey Ranger Armor 3BA (103426) | |
| Adelaisa Vendicci | 0001411D | ELLE Wayfarer Navi (170449) | Thuyền trưởng East Empire Company, không phải lính Imperial |
| Brelyna Maryon | 0001C196 | Deze Clothing – Apprentice Dress (Alteration) + Alteration Gloves + Mage Boots. Bỏ Wilderness Witch (2026-11-28): chỉ có 1 món, mesh 3BA hổng đầu gối; đã tắt mod | Học trò College, học Alteration |
Knight of The Village (Temba): plugin `Knight of The Village Set.esp` ở mod bản BHUNP (62371), mod 3BA (62364) chỉ có BodySlide.
Orcish Marauder (Borgakh): BodySlide 3BA tải về có tên "Ominous Shaman Armor 3BBB(3BA) bodyslides 2.0" trong MO2 (cùng trang 64629).
Base ID đọc trực tiếp từ Skyrim.esm/DLC trên máy (record NPC_). Housecarl Hearthfire nằm trong `HearthFires.esm`.

## NPC nữ kết bạn qua favor (rủ đi bằng Immersive Recruit)
Lọc từ UESP Skyrim:Favors: bỏ người có chồng/con, người già, người có việc quan trọng; bỏ Wujeeta (Argonian).
Không dùng: Nordic Fur Armor (xấu), Fashions of the Huntsmen (người dùng để dành chia đồ chung), Pandorable's Lady Arkay
(là mod follower, phải cài follower mới có đồ). Cleric Armours of the Nine Divines (5537, có bản Arkay) chưa rõ có bản nữ.
Alessandra: loại Journeyman Healer Robes (người dùng không ưng), Priestess of Mara (gần như khỏa thân + SMP), Ida Faber nun
(anime, có thánh giá), Dark Dreams (lưới, gothic), 3BA Inquisitor (áo choàng SMP), Mancika's Templar (giáp nặng tối).
| NPC | Base ID | Trang phục (ID Nexus) | Vũ khí |
|---|---|---|---|
| Bolfrida Brandy-Mug | 00014126 | Simple Ancient Nord Dress 3BA (153101) | Iron Quarterstaff (HA) |
| Ganna Uriel | 0001365D | **CHỐT: J3 Elegant Explorer 3BA** (126956) | Steel Hatchet (HA) |
| Voada | 000133C0 | Wayward Ranger – chỉ bộ mặc trong (124246), màu khác Annekke | Elven Dagger (bỏ Iron Dagger 2026-11-28) |
| Alessandra | 00013347 | **CHỐT: EGIL Demon Hunter II Templar 3BA** (81705) | Templar Sword (EGIL, cùng mod) |
| Bagrak | 00019955 | Bladedancer's Edge (62751, file CBBE-3BA) | Orcish War Axe + Dwarven Bow |
| Yatul | 0001B077 | Hunting Grounds Outfit (bản gốc + 3BA 63986) | Orcish Shortsword (HA) + Supple Ancient Nord Bow |

## NPC mới (thêm 2026-11-27): dễ thương, muốn đi đây đó; chị em của người đã có trong danh sách
Trang phục đã chốt (2026-11-27). Vũ khí: đề xuất theo kỹ năng, đồ vanilla (2 mod mới không kèm vũ khí theo mô tả Nexus). Vũ khí: chưa chốt, theo kỹ năng trong bảng (đọc từ `DNAM` của NPC_ trong Skyrim.esm).
| NPC | Base ID | Quan hệ / lý do | Kỹ năng nổi bật | Trang phục | Vũ khí |
|---|---|---|---|---|---|
| Erdi | 00013271 | Hầu gái Blue Palace (Solitude), muốn đi khỏi đó | Smithing, 2H, 1H, Light | **Girl's Travel Outfit** (125910) | Steel Dagger |
| Aduri Sarethi | 00019BFF | Em gái Avrusa Sarethi, muốn đi khám phá | Alchemy, Destruction, Light, Sneak | **Mage's Daily Outfit** (155656, bản không SMP), bỏ khăn choàng (phồng lên kể cả preset ngực nhỏ, 2026-11-29) | Elven Dagger |
| Gemma Uriel | 00014040 | Chị em với Ganna Uriel | Restoration, Enchanting, 1H, Block, Heavy | **Obi's Traveler's Romper** (176951, đã cài) | Imperial Sword + Imperial Light Shield |
| Endarie | 0001326F | Chị em với Taarie (Radiant Raiment, Solitude) | Sneak, Speech, Illusion | **Obi's Eclipse Seductress** (Top + Pants, bỏ Hood và Blindfold) + Masquerade Shoes (mod không có giày; giày bệt giống Taarie). Đổi 2026-11-28, Common Outfit chuyển cho Aranea | Elven Dagger |
Bỏ qua (người dùng quyết): Bujold (chị em Hilund, có chồng), Bolar (chị em Yatul, wise woman).
Đã có sẵn trong danh sách: Sylgja là con gái Annekke; Borgakh là con gái Bagrak.

## Thêm 2026-11-28: Saadia, Angi
| NPC | Base ID | Trang phục | Vũ khí |
|---|---|---|---|
| Saadia | 00013BA2 | ELLE Dilirogue (bỏ Cape, SMP) | Alik'r Crown Scimitar (IW; cô là người phe Crown ở Taneth) + Imperial Bow |
| Angi | 000CAB2F | ELLE ZK Rogue bản tối (bỏ Hood, SMP) | Steel Hatchet (HA) + White Mammoth Recurve Bow (IW) |

## Giáo viên College (thêm 2026-11-28)
GenderShift bỏ qua NPC unique nên chỉ có 3 cô giáo. Người dùng muốn đồ riêng thay đồ College.
| NPC | Base ID | Trang phục | Ghi chú |
|---|---|---|---|
| Faralda (Destruction) | 0001C197 | ELLE Mageali (147010) | Bỏ Belt (SMP) |
| Colette Marence (Restoration) | 0001C19A | ELLE Lastriem (166180) | Bỏ Belt, Necklace (SMP) |

## Giáp nặng cho người giỏi Heavy Armor (2026-11-28)
Lydia, Uthgerd, Rayya mặc đồ nhẹ: `SpouseOutfits.esp` ghi đè ARMO của áo, găng, giày (khóa `heavy` của NPC trong
`outfits.json`): loại giáp trong BOD2 thành Heavy, keyword ArmorLight thành ArmorHeavy. Không đổi chỉ số giáp, cân nặng
(người dùng quyết: temper và đồ phụ đã đủ mạnh). Đồ phụ vẫn là giáp nhẹ. Áp dụng cho mọi bản của món đó trong game.

# Vũ khí
Nguồn: trang Armory (SSE) của wiki LotD (legacy-of-the-dragonborn.fandom.com), kiểm tra chéo: món vanilla có trang
trên UESP, món Heavy Armory (HA) / Immersive Weapons (IW) có trang trên wiki LotD. Kỹ năng follower lấy từ UESP
(Skyrim:Followers). Quy tắc: có One-handed + Block → 1 tay + khiên; Two-handed → 2 tay; có Archery → thêm cung/nỏ;
pháp sư không có kỹ năng vũ khí → không cầm vũ khí cận chiến. Housecarl cầm khiên lính gác của Hold mình (vanilla).
Người dùng có **Guards Armor Replacer** (NordwarUA): nó thay hình đồ lính gác theo từng Hold, nên các khiên lính gác này
sẽ mang kiểu GAR của Hold đó, không cần thêm record. Markarth của GAR làm từ quặng Dwemer, hợp giáp Deze Dwemer của Argis.
Không dùng đồ unique trưng bày ở museum (Grimsever, vũ khí Thane...).
**Ưu tiên đồ cùng mod (2026-11-27):** nếu mod trang phục có kèm vũ khí/khiên thì NPC mặc bộ đó dùng vũ khí/khiên của mod
(vẫn theo quy tắc kỹ năng ở trên); không có thì mới dùng bảng dưới. **Ngoại lệ: housecarl luôn cầm khiên lính gác
Hold của mình**, không dùng khiên của mod. Đã quét plugin trên máy, các mod đang dùng có kèm đồ:
| Mod | Vũ khí/khiên trong plugin (EDID, FormID) | Dùng cho |
|---|---|---|
| C5Kev's Flirty In Fur | 0FlirtySkirtSword 000823, 00FlirtySkirtShield 000817 | Không dùng nữa (2026-11-28) |
| [COCO] Goddess of War V2 | GWV2_shield 000862, GWV2_shield2 000864 (chỉ khiên) | Không dùng (housecarl giữ khiên Hold) |
| Sovngarde Steel Armor | SovngardeSteelSword 000808, ArmorSovngardeSteelShield 000809 | Không dùng: Gregor là 2H (USSEP) |
| Knight of The Village Set (plugin ở bản BHUNP 62371) | AAKoTVSword 000806, AAKoTVSwordb 000824, AAKoTVShield 000803 | Temba: kiếm (thay Iron Hunter's Spear); không khiên (không có Block) |
| C5Kev's Lacey Ranger Armor 3BA | LaceyRangerBow 000804 | Ugor: cung (thay Orcish Bow) |
| EGIL Demon Hunter II Templar | EG_DHIITemplarSword 000812 (+ bản Gold/Wallnut), GreatSword, 2 khiên | Alessandra: Templar Sword (thay Silver Mace); không khiên (không có Block) |
Aeri không có Block nổi bật nên không cho khiên. Plugin EGIL nằm ở mod bản BHUNP (`EGIL DHII Templar.esp`), mod 3BA chỉ có BodySlide.
Mod **Immersive Weapons Distributed with SPID**: giữ nguyên, người dùng đã chỉnh để chỉ chia cho địch, phe lớn và NPC
quan trọng, ngoài phạm vi file này.
**Class (2026-11-28):** dùng class của bản thắng cuối cùng (USSEP, Female AIO), không phải Skyrim.esm. USSEP đổi Uthgerd và
Gregor sang CombatWarrior2H (khớp Steel Greatsword khởi đầu), Adelaisa từ Citizen sang CombatWarrior1H. 2H vẫn dùng skill
Block không cần khiên, nên bỏ khiên. "Longsword" của Immersive Weapons là vũ khí 2 tay: không chia kèm khiên.
Lưu ý: SPID chỉ thêm vào túi; NPC tự chọn theo kỹ năng/AI. "Steel Crossbow" của LotD = "Crossbow" (Dawnguard) trên UESP.
**Cung cho người không biết phép (2026-11-28):** ai không có phép tấn công (SPLO ở bản thắng cuối, Female AIO thêm phép cho
nhiều người) thì có cung/nỏ + 30 tên, để không đứng nhìn khi đánh rồng. Người có phép tấn công (Anwen, Orla, Senna, Dravynea,
Avrusa, Valdimar, Eola, Serana, Alessandra, nhóm mage) giữ nguyên. Frea chỉ có phép hồi máu/giáp nên vẫn được cung.
| Nhân vật | Cung/nỏ |
|---|---|
| Taarie, Aduri Sarethi | Elven Bow |
| Ghorza gra-Bagol | Orcish Bow |
| Morwen | Black Mammoth Recurve Bow (IW) |
| Sylgja (thợ mỏ) | Dwarven Crossbow + Dwarven Bolt |
| Ysolda, Aeri, Erdi | Hunting Bow |
| Hilund | Nordic Bow |
| Camilla Valerius | Colovian Composite Bow (IW) |
| Viola Giordano | Imperial Bow |
| Gilfre, Ganna Uriel | Long Bow |
| Frea | Stalhrim Bow |
| Bolfrida Brandy-Mug | Ancient Nord Bow |
| Voada | Springsteel Bow (IW) |
| Gemma Uriel | Colovian Dark Composite Bow (IW) |
| Endarie | Silver Hawk Bow (IW) |
| Adelaisa Vendicci | Crossbow (Dawnguard) + Steel Bolt |

## Nhóm vợ (không phải follower, vũ khí theo nghề; cung/nỏ xem bảng ở trên)
| Nhân vật | Vũ khí | Nguồn |
|---|---|---|
| Aeri | Nord Hero Hatchet | HA (bỏ Flirty Skirt Sword 2026-11-28) |
| Gilfre | Iron Double Axe | IW |
| Temba Wide-Arm | KoTV Sword (Knight of The Village, cùng mod) + Hunting Bow | cùng mod + vanilla |
| Sylgja | Nordic War Pick | IW |
| Avrusa Sarethi | Glass Dagger | vanilla |
| Camilla Valerius | Imperial Dagger | HA |
| Ysolda | Iron Shortsword | HA |
| Taarie | Elven Shortsword | HA |
| Viola Giordano | Imperial Shortsword | HA |
| Ghorza gra-Bagol | Orcish Maul | HA |
| Morwen | Stalhrim Hatchet | HA |
| Hilund | Nordic Long Mace | HA |
| Dravynea | Ebony Dagger (Dunmer) | vanilla |
| Anwen | Polished Silver Dagger | HA |
| Orla | Silver Dagger | HA |
| Senna | Nord Hero Dagger | HA |

## Follower
| Follower | Kỹ năng chính (UESP) | Vũ khí chính | Khiên | Cung/nỏ |
|---|---|---|---|---|
| Lydia (Whiterun) | Heavy, 1H, Archery, Block | Skyforge Steel Sword (vanilla; Steel Longsword của IW là 2 tay) | Whiterun Guard's Shield | Nord Hero Bow |
| Argis (Markarth) | Heavy, 1H, Archery, Block | Eastern Dwemer Sword (IW) | Markarth Guard's Shield | Dwarven Crossbow |
| Iona (Riften) | Heavy, 1H, Archery, Block | Nord Hero Shortsword (HA) | Riften Guard's Shield | Nordic Scrimshaw Bow (IW) |
| Jordis (Solitude) | Heavy, 1H, Archery, Block | Polished Silver Sword (HA; Silver Longsword của IW là 2 tay) | Solitude Guard's Shield | Imperial Bow |
| Calder (Windhelm) | Heavy, 1H, Archery, Block | Nordic War Axe (vanilla) | Windhelm Guard's Shield | Nordic Bow |
| Gregor (Dawnstar) | Heavy, **2H** (USSEP: CombatWarrior2H), Archery, Block | Mighty Steel Greatsword (IW; Sovngarde chỉ có kiếm 1 tay) | Không (2 tay) | Steel Crossbow |
| Rayya (Falkreath) | Heavy, 1H, Archery, Block | Steel Scimitar (IW, Redguard) | Falkreath Guard's Shield | Imperial Bow (Glass là đồ kiểu elf) |
| Valdimar (Morthal) | Heavy, 1H, Alteration, Destruction, Restoration | Honed Ancient Nord War Axe | Không (không có Block) | Không (không có Archery) |
| Jenassa | Archery, Light, Block, 1H | Steel Tanto (IW, Akaviri, trung lập) | Chitin Shield (Dragonborn, đồ Dunmer giáp nhẹ) | Springsteel Bow (IW). Lính đánh thuê Dunmer, không dùng đồ Altmer |
| Mjoll the Lioness | Heavy, **2H**, Archery, Block | Viking Double Axe (IW, người dùng chọn 2026-11-28) | Không (2 tay) | Dwarven Bow (mất Grimsever ở tàn tích Dwemer Mzinchaleft) |
| Uthgerd the Unbroken | Heavy, **2H** (USSEP: CombatWarrior2H), Archery, Block | Steel Long Mace (HA) | Không (2 tay) | Ancient Nord Bow |
| Borgakh the Steel Heart | Heavy, 1H, Archery, Sneak | Orcish Saber (IW) | Không (không có Block) | Orsimer Chieftain Bow (IW) |
| Ugor | Archery, Light, Block, 1H | Orcish Hatchet (HA) | Orcish Shield | Lacey Ranger Bow (cùng mod) |
| Eola | Destruction, Sneak, Alteration, 1H | Honed Ancient Nord Dagger (HA) | Không | Không |
| Serana | Sneak, Conjuration, Light, 1H | Daedric Tanto (IW) | Không | Không |
| Frea | 1H, Alteration, Light, Restoration | Stalhrim Shortspear (HA, 1 tay) | Không | Stalhrim Bow |
| Aranea Ienith | Destruction, Restoration, Alteration, Conjuration | Ebony Dagger (vũ khí phụ) | Không | Không |
| Illia | Destruction, Restoration, Alteration, Conjuration | Forsworn Dagger (HA, vũ khí phụ; không cho gậy phép) | Không | Không |
| Adelaisa Vendicci | Enchanting, Restoration, 1H | Steel Cutlass (IW, thuyền trưởng) | Không | Crossbow |
| Brelyna / Faralda / Colette | Phép | Steel Dagger (học trò) / Elven Dagger / Silver Dagger (HA) | Không | Không |
Pháp sư (2026-11-28): không gậy phép, không cung (rồng hiếm khi vào tầm phép nên magicka kịp hồi), nhưng có dao găm làm vũ
khí phụ: level thấp hết magicka thì đấm tay không.
**Giày cao gót (2026-11-28):** RaceMenu nâng cả người theo `HH_OFFSET`/`SDTA` trong mesh giày. Khi ngồi người dùng dùng
Heels Fix (Nexus 64442, NPC qua SPID, không dùng dạng cloak vì sai vị trí ở xa và nặng hơn). Giày nâng >10 vẫn cao ngổng khi
đứng: ưu tiên giày phẳng. Đo bằng NiFloatExtraData `HH_OFFSET` (không phân biệt hoa thường) và NiStringExtraData `SDTA`.
Vũ khí theo xuất thân (2026-11-28): chỉ số gốc không quan trọng (người dùng temper), ưu tiên hợp chủng tộc/cốt truyện.

## Trạng thái (2026-11-28)
- Đợt đổi đồ SMP + ELLE + College (2026-11-28): chưa test trong game. Mod ELLE không kèm mesh cơ thể: phải build trong
  BodySlide (Build Morphs). Đã tắt trong MO2 các mod không còn ai dùng (14 mod ELLE, Skyforge Assassins, Guardian Goddess,
  West Wind, Draugr Halloween, Yokuda) và ẩn bản lọc của chúng.
- Đợt trước: đã test trong game (~20 NPC ổn).
- Mọi mod đã cài, bật trong MO2. File chia đồ đi kèm mod đã ẩn (`.mohidden`).
- 42 plugin trang phục đã lọc bằng `strip_outfit_plugin.py`, nằm ở mod MO2 `SpouseOutfits - Clean Plugins` (không đưa lên GitHub).
- Chọn món cụ thể cho từng NPC: `outfits.json` (FormID nội bộ + tên). Build:
  `py -I skyrim-mods\tools\build_spouse_outfits.py --mo2 "E:\Skyrim Modding\MO2" --data "<game>\Data" --out "<MO2>\mods\SpouseOutfits"`
  ra `SpouseOutfits.esp` (ESL, 51 OTFT + 9 ARMO ghi đè giáp nặng, không đưa lên GitHub) + `SpouseOutfits_DISTR.ini` (bản copy ở thư mục này).
  Tool kiểm mọi FormID với plugin thật, chặn món chiếm slot 30/31/41.
- OBody NG: build tool ghi `SKSE\Plugins\OBody\obody_includes\SpouseOutfits_OBody.json` (bản copy ở thư mục này),
  gán theo npcFormID (ưu tiên cao nhất). Từ 2026-11-28 chỉ còn **Aduri** (CBBE Slim (Outfit), CBBE Athletic, khóa
  `obody_presets` của NPC) vì Mage's Daily Outfit clip/kéo giãn với ngực to. Mọi NPC khác dùng config OBody của người dùng
  (người dùng test thấy ổn). Muốn gán nhóm chung lại: thêm khóa `presets` vào `obody` trong `outfits.json`.
  NPC đã có body thì giữ body cũ tới khi Re-roll trong menu OBody.
- Save cũ đã đổi outfit bằng NFF (hay mod khác gọi `SetOutfit`): SPID 7.3 giữ outfit đó, không đè. Console không có
  lệnh `setoutfit`, ConsoleUtilSSE NG không có `cgf`. Cách làm: `SpouseOutfits.esp` có ability ẩn `SO_FixOutfitAbility`
  (SPEL FE..F01, MGEF F00, script `SpouseOutfitsFixEffect`), SPID phát cho mọi NPC có outfit. Khi NPC load, script gọi
  `SetOutfit` với outfit đã lên kế hoạch, một lần cho mỗi NPC (đánh dấu bằng StorageUtil của PapyrusUtil, khóa
  `SpouseOutfits.FixVersion` = checksum bảng NPC → outfit, nên đổi `outfits.json` thì chạy lại một lần). Build tool sinh
  `Scripts\Source\SpouseOutfitsUtil.psc` + `SpouseOutfitsFixEffect.psc` (bản copy ở thư mục này); compile bằng
  PapyrusCompiler của Creation Kit (import: Data\Scripts\Source của SKSE, PapyrusUtil, Data\Source\Scripts) ra
  `Scripts\*.pex` trong mod MO2. Phải tắt quản lý outfit của NFF cho follower đó, không thì NFF có thể đặt lại.
- **Follower Outfit Unlock (FOU)** đã release 39 NPC trong danh sách. Chạy lại script sửa save (fix version mới) sẽ gọi
  `SetOutfit` cho cả họ: game phát thêm một bộ outfit có nhãn (trùng đồ, mặc bản thường thay vì bản người chơi
  temper/đưa). Bỏ bớt món khỏi outfit thì không cần chạy lại, FOU giữ đồ họ đang mặc: build với
  `--keep-fix-version 1189134908` (đã làm khi bỏ khăn choàng Aduri, 2026-11-29). Đổi outfit hẳn cho NPC đã release
  thì cần cách khác (fix version theo từng NPC, bỏ qua NPC FOU đã release).
- Tự quyết khi build: Jordis bộ COCO 02 (bạc); Hilund thêm giày+găng Steel Plate vanilla, Argis giày+găng Dwarven;
  Camilla/Bolfrida thêm Deze Crafter Boots; bỏ áo choàng SMP và mặt nạ; người dùng cung/nỏ có thêm 30 tên/bolt.
- Texture (2026-11-29): mod MO2 `SpouseOutfits - Texture Optimized` (ưu tiên cao nhất, không đưa lên GitHub) chứa
  texture của các mod outfit thu nhỏ bằng `texconv.exe` (thư mục Edit Scripts của SSEEdit): đồ chính tối đa 1K, trang sức
  (necklace, ring, bracelet, amulet, circlet, jewel, nails, emblem, metalbuckle) 512. Giữ định dạng nén gốc, sinh lại
  đủ mipmap. Bỏ qua Immersive Weapons và texture mà mod khác thắng. 976 file, 13,2 GB còn 1,3 GB (GPU RTX 2060 6 GB).
  Thêm mod outfit mới thì phải chạy lại. texconv bản này lỗi `-m 0` với file đã có mip: truyền số mip cụ thể.
