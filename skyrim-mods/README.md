# Skyrim mods (SKSE plugin)

Nhắm tới **Skyrim AE 1.6.1170** (build được cho cả SE 1.5.97 và AE 1.7.x) + SKSE + Address Library đúng phiên bản game. Mỗi mod chỉ là một file `.dll`
trong `Data/SKSE/Plugins/`, không có ESP/ESL/ESM → thêm/xóa giữa chừng save không sao.

| Mod | Mô tả | Trạng thái |
|---|---|---|
| [tools](tools/) | Script Python kiểm tra/sửa NIF, FaceGen của mod replacer | dùng được |
| [SpellBuffs](SpellBuffs/) | Buff các spell vanilla. Paralyze → móc túi 100% | v0.2.0, đã test in-game |
| [LightPockets](LightPockets/) | Ingredient, potion, poison, soul gem, lockpick, key, scroll không cân nặng (chỉnh bằng INI) | v0.1.0, chưa test in-game |
| [GMSTTweaks](GMSTTweaks/) | Đổi Game Setting (GMST) bằng file INI, thay cho ESP chỉ để sửa số | v0.1.0, chưa test in-game |
| [KillRestore](KillRestore/) | Player giết địch → hồi % Health/Magicka/Stamina | v0.1.0, chưa test in-game |
| [ImmersiveRecruit](ImmersiveRecruit/) | NPC relationship ≥ Friend (vd. Aeri) rủ làm follower bằng thoại vanilla, không cần MCM + follower theo level player, Protected hoặc Essential (FOMOD) | v1.2.0, đã test in-game (có RDO, 1.6.1170 + 1.7.104) |
| [GenderShift](GenderShift/) | NPC spawn từ leveled list (bandit, Forsworn...) đổi tỉ lệ nam/nữ; có chế độ cả trại toàn nam hoặc toàn nữ | v0.1.0, đã test in-game |
| [RelicHunter](RelicHunter/) | Loot random (rương, xác, đồ NPC, merchant) dễ ra relic LotD mà The Curator's Companion báo là còn thiếu | v0.1.0, chưa test in-game |
| [TNGPlayerOnly](TNGPlayerOnly/) | (NSFW) Add-on cho The New Gentleman: chỉ player có addon, NPC giữ skin gốc | v0.2.0, đã test in-game |
| [DOMTalkGate](DOMTalkGate/) | (NSFW) Add-on cho Diary of Mine: thoại DOM với NPC chưa capture chỉ hiện 30s sau khi cast spell Training Info | v0.1.0, đã test in-game |
| [BendWillRecruit](BendWillRecruit/) | Shout Bend Will biến NPC humanoid trúng shout (kể cả bandit) thành follower, dùng được với NFF | v0.1.0, chưa test in-game |
| [ShopDisplays](ShopDisplays/) | Đồ đang bày trong cửa hàng (kiếm treo tường, mead trên quầy) hiện trong menu mua của vendor, mua xong món bày biến mất; tùy chọn mua trực tiếp bằng E | v0.2.0, chưa test in-game |
| [StoneSignNPCs](StoneSignNPCs/) | Add-on Andromeda: NPC nhận 1 ability standing stone thụ động hợp class (warrior/mage/thief), bỏ mọi ability có script, giống SPID nhưng tự tìm ability, không ghi vào save | v0.2.0, chưa test in-game |
| [ThunderchildNPCs](ThunderchildNPCs/) | Add-on Thunderchild: một số bandit/lính cấp cao và draugr/dragon priest học 1 shout Thunderchild, bỏ mọi shout có script, không ghi vào save | v0.1.0, chưa test in-game |
| [AdamantNPCs](AdamantNPCs/) | Add-on Adamant: NPC nhận perk trong cây skill theo skill thật của họ (đủ skill + có perk cha), bỏ perk có script và perk chỉ dành cho player, không ghi vào save | v0.1.0, chưa test in-game |
| [NoCharacterLight](NoCharacterLight/) | Tắt Character Light (`cl off`) mỗi lần load game: hết da chói khi không dùng ENB (thay `DisableFakeLights` của ENB) | v0.2.0 (+ giảm sáng đuốc/Magelight), 0.1.0 đã dùng |
| [SkinToneFix](SkinToneFix/) | Patch riêng My Female Replacer: kéo màu da gần trắng (QNAM + FaceTint) về trung tính để da không chói khi bỏ ENB | v0.1.0, chưa test in-game |
| [FollowerOutfitUnlock](FollowerOutfitUnlock/) | Outfit mặc định của follower thành đồ thường: trade được, mặc đúng bản enchant/temper bạn đưa, không bị game thay lại outfit cũ, vẫn mặc đồ sau khi cho nghỉ việc | v1.0.0 (Nexus: "Wear What I Gave You"; bản test nội bộ 1.1.0), đã test in-game (1.6.1170) |

## Tải file DLL đã build sẵn

GitHub tự build mỗi lần có thay đổi trong `skyrim-mods/`:

1. Vào tab **Actions** của repo → workflow **Build SKSE plugins** → chọn lần chạy mới nhất (dấu tích xanh).
2. Kéo xuống phần **Artifacts**, tải file zip của mod cần (vd. `SpellBuffs.zip`). Mod nào có INI thì INI nằm sẵn trong zip.
3. Giải nén vào thư mục `Data` của game (hoặc cài như một mod trong MO2/Vortex).

## Tự build trên máy (Windows)

Cần: Visual Studio 2022 trở lên (workload *Desktop development with C++*), CMake ≥ 3.24, Git, vcpkg.

```bash
cd skyrim-mods/<TênMod>
```

```bash
cmake -S . -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=<đường-dẫn-vcpkg>/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static
```

```bash
cmake --build build --config Release
```

File ra ở `build/Release/<TênMod>.dll`.
