# Brief cho chat mới: Skyrim SKSE mods

## Về mình
- Modding Skyrim mức cơ bản: tự sửa mod, sửa navmesh trong Creation Kit, hiểu khác biệt giữa ESP/ESL/ESM.
- Game: **Skyrim AE 1.6.1170** (đang giữ bản này; sẽ lên 1.7.x khi ổn định, nên mọi mod build cho cả 1.6 và 1.7), có SKSE, CPKE (Creation Kit Platform Extended).
  Quản lý mod bằng **MO2** (`E:\Skyrim Modding\MO2` ở máy nhà).
- Mục tiêu: mod dạng **SKSE plugin thuần, không có ESP**, thêm/xóa giữa save lúc nào cũng được.
- Làm ở công ty (chat cloud, không có game), về nhà test (có thể mở chat Claude Code chạy ngay trên máy nhà).

## Repo
- GitHub: `CorpseK/noobmaster69`. Mod nằm trong `skyrim-mods/<TênMod>/`.
- **Push lên `main`** được, miễn không ảnh hưởng mod khác (mỗi mod một thư mục riêng). Trước khi push thì
  `git fetch` + merge `origin/main`, vì máy nhà và các chat khác cũng push lên `main`.
- Mỗi mod có `README.md` riêng và một dòng trong bảng ở `skyrim-mods/README.md` (cột Trạng thái: phiên bản +
  đã/chưa test in-game).
- README của mod **chưa test** có mục "Cần test in-game" (checklist). Test xong thì thay bằng mục ngắn "Gỡ lỗi"
  (cách bật log + các dòng log cần xem) và sửa bảng thành "đã test in-game".
- Mod nào có INI thì INI tên `<TênMod>.ini`, nằm cạnh `CMakeLists.txt`. Mod nên có `bVerboseLog` để debug.
  Log ở `Documents/My Games/Skyrim Special Edition/SKSE/<TênMod>.log`.

## Cách build (đã thiết lập)
- C++23, **CommonLibSSE-NG bản fork đang được bảo trì** `alandtse/CommonLibVR` (nhánh ng) lấy bằng CMake FetchContent, ghim tag **v16.12.0** (`7c27a75da3eb0db080c1f1f63f6df1b7cd733c2a`). Bản gốc CharmedBaryon (`b93280e`) dừng ở 2024, coi game 1.7.x là SE → lỗi "failed to open address library file". Fork cần thêm `directxtk` trong `vcpkg.json`.
  Tắt VR và tests.
- vcpkg manifest (`vcpkg.json`), baseline `5d4a3dc90c0b3773f3bac81bf41297b54328f471`, triplet `x64-windows-static`.
  Thư viện: spdlog, rapidcsv, detours (detours chỉ thêm cho mod nào hook hàm).
- Hook hàm bằng **Microsoft Detours**, địa chỉ lấy qua `RELOCATION_ID(SE, AE)` (Address Library). Hook vtable thì
  dùng `REL::Relocation<std::uintptr_t>{ X::VTABLE[0] }.write_vfunc(idx, thunk)`.
- Plugin khai báo `SKSEPluginInfo(... .RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)`.
- Máy cloud là Linux, không build được → **GitHub Actions** (`.github/workflows/build-skse.yml`, windows-latest)
  build mỗi lần push vào `skyrim-mods/**`. Mod mới thì thêm tên vào `matrix.mod`. DLL (+ INI) tải ở
  Actions → Artifacts. Một lần build mất khoảng 10–15 phút.
- Actions đã lên bản Node 24: `checkout@v5`, `cache@v5`, `upload-artifact@v6`.
- Ghi chú CommonLibSSE-NG:
  - Include `Windows.h`/detours **sau** `RE/Skyrim.h` + `SKSE/SKSE.h` (nếu không: lỗi "Windows API detected").
  - Runner GitHub không còn VS 2022 nên không ghi cứng `-G`.
  - Không có `IsPlayerRef()` trên mọi kiểu, dùng `== RE::PlayerCharacter::GetSingleton()`.
  - Chuỗi `"..."sv` cần `using namespace std::literals;`.
  - Source CommonLib ở commit ghim có thể clone vào scratchpad để tra API trước khi viết code.
  - Fork đổi tên một số API (đã gặp khi chuyển):
    - `RE::DebugNotification` → `RE::SendHUDMessage::ShowHUDMessage` (cùng tham số).
    - `RE::Setting::Type::kSignedInteger` → `kInteger`.
    - `ActorValueOwner::RestoreActorValue(modifier, av, value)` → `ModActorValue(modifier, av, value)` (cùng vfunc 06).
    - `TESObjectREFR::OpenContainer(mode)` → `RE::ContainerMenu::OpenMenu(ref, ContainerMode)`.
  - Mod mới: copy `CMakeLists.txt` + `vcpkg.json` của một mod có sẵn (đã trỏ tới fork v16.12.0 + `directxtk`),
    tra API trong header của fork ở commit ghim chứ không phải bản CharmedBaryon cũ.

## Mod đã có

| Mod | Bản | Trạng thái | Tóm tắt |
|---|---|---|---|
| SpellBuffs | 0.2.0 | đã test | Paralyze → móc túi 100% (hook `AIFormulas::ComputePickpocketSuccess` 25822/26379) + mở được menu móc túi NPC đang ragdoll khi sneak (hook `TESNPC::Activate`/`GetActivateText`, vtable 0x37/0x4C) |
| ImmersiveRecruit (trước là EasyRecruit) | 1.0.0 | đã test (có RDO) | NPC relationship ≥ Friend được thêm vào `PotentialFollowerFaction`; follower lên level theo player (cap 80), Protected. README/INI tiếng Anh |
| GenderShift | 0.1.0 | đã test | Hook `TESLeveledList::CalculateCurrentFormList` (14579/14751), đổi NPC bốc từ LVLN sang bản khác giới cùng list (cùng race/class, level ≤). Chế độ theo nhóm: cả trại cùng giới |
| TNGPlayerOnly (NSFW) | 0.2.0 | đã test | Add-on cho The New Gentleman: trả race/NPC về skin gốc, chỉ player giữ addon; NPC nam dùng thân vanilla có quần lót (mesh vanilla phải tự giải nén bằng `tools/bsa.py`) |
| RelicHunter | 0.1.0 | chưa test | LotD + The Curator's Companion: cùng hook leveled list, đổi loot thành relic còn thiếu (list `dbmNew`/`dbmFound`/`dbmDisp` trong `DBM_RelicNotifications.esp`) |
| LightPockets | 0.1.0 | chưa test | Ingredient, potion, poison, soul gem, lockpick, key, scroll không cân nặng (INI) |
| GMSTTweaks | 0.1.0 | chưa test | Đổi GMST bằng INI, thay ESP chỉ để sửa số |
| KillRestore | 0.1.0 | chưa test | Player giết địch → hồi % Health/Magicka/Stamina |
| DOMTalkGate (NSFW) | 0.1.0 | đã test | Add-on cho Diary of Mine 8.5.6f: thoại DOM với NPC chưa capture chỉ hiện `iWindowSeconds` (30s) sau khi cast Training Info (kéo dài `DOMTrainingInfoEffect` 0x5BD55A + thêm điều kiện `HasMagicEffect` vào 37 dòng mở đầu) |
| BendWillRecruit | 0.1.0 | chưa test | Shout Bend Will trúng NPC `ActorTypeNPC` → stop combat, relationship Ally, `PotentialFollowerFaction`, gọi Papyrus `DialogueFollowerScript.SetFollower` (quest `DialogueFollower` 0750BA) để NFF nhận. Tìm shout theo tên hoặc INI `sShoutForm` |
| ShopDisplays | 0.2.0 | chưa test | Chế độ menu (mặc định): `TESActivateEvent` lên vendor → thêm bản copy đồ bày trong cell (chủ là NPC/faction vendor, `IsCrimeToActivate`) vào `vendorData.merchantContainer`; đóng Dialogue/Barter → mua bao nhiêu thì `Disable()` bấy nhiêu ref bày, rút bản thừa. Tùy chọn `bDirectBuy`: hook vtable `Activate`/`GetActivateText` (0x37/0x4C) của 10 loại item, MessageBox mua trực tiếp |
| StoneSignNPCs | 0.2.0 | chưa test | Add-on Andromeda (ý tưởng B3 của routine): kDataLoaded → lấy SPEL Ability trong plugin Andromeda mà mọi MGEF là Value/Peak/Dual Value Modifier, xếp nhóm theo primaryAV; đọc file .esp (zlib cho record nén) để loại MGEF có VMAD; TESNPC humanoid đủ điều kiện (level, không unique/essential/follower/child/template spells), roll cố định theo FormID → `GetSpellList()->AddSpell` (base NPC, không vào save) |
| ThunderchildNPCs | 0.1.0 | chưa test | Add-on Thunderchild (ý tưởng B1 của routine): kDataLoaded → lấy SHOU trong plugin Thunderchild, loại shout có MGEF mang VMAD (đọc file .esp như StoneSignNPCs) hoặc archetype Script; NPC humanoid (ActorTypeNPC) và undead (tên race chứa draugr/dragon priest) đủ điều kiện, roll cố định theo FormID → `GetSpellList()->AddShout` (base NPC, không vào save) |
| AdamantNPCs | 0.1.0 | chưa test | Add-on Adamant (ý tưởng B2 của routine): kDataLoaded → đọc Adamant.esp tìm PERK/MGEF có VMAD (cả override record vanilla, resolve qua danh sách MAST); duyệt `ActorValueInfo::perkTree` các cây cho phép, perk cần GetBaseActorValue ≥ N (đọc perkConditions) và có perk cha; skill NPC = `TESNPC::playerSkills.values`; roll cố định theo NPC+perk, chance nội suy theo skill yêu cầu → `TESNPC::AddPerk(perk, 1)` (base NPC, không vào save) |
| WintersunNPCs | 0.1.0 | chưa test | Add-on Wintersun (ý tưởng B1 routine 2026-12-04): luật INI `[Rule.X]` faction/race (EditorID, tra bằng cách đọc nhóm FACT/RACE của Skyrim.esm + DLC) → deity; gift tìm theo tên trong game/EditorID/0xID (đọc EDID + VMAD trong file Wintersun), bỏ gift có script; luật đầu khớp quyết định, roll cố định → `AddSpell`/`AddPerk` base NPC. Favor: hook vtable `VTABLE_Character[5]` vfunc 1/2/3 trả VoicePoints (= max giá trị trong conditions × `iFavorPercent`) và VoiceRate (nếu conditions so ==) cho actor đang có gift |
| FollowerOutfitUnlock | 1.0.3 | đã test (1.6.1170) | Gỡ cờ `ExtraOutfitItem` trên đồ follower (trade được), xóa `defaultOutfit`/`sleepOutfit` của TESNPC trong bộ nhớ (không ghi save) để engine không cấp lại outfit; mặc đúng bản enchant/temper player đưa; nhớ bộ giáp lúc đi theo và mặc lại sau khi dismiss (cosave). Mọi thao tác túi đồ chạy trên main thread qua hook vtable `PlayerCharacter::Update` (0xAD), không dùng ID Address Library cố định. 1.0.3: mặc lại tối đa 2 NPC/frame, kiểm tra lại sau 2s và quét vòng 1 NPC/0.5s (SPID 7 outfit manager có thể cởi đồ mà không phát TESEquipEvent). Không mặc lại khi NPC đang bị mod khác cởi đồ: hồ bơi Skystone (LA_SS_NakedEffect), SexLabAnimatingFaction, DOMPlayerSlaveFaction |

Ngoài ra `skyrim-mods/tools/` có script Python chạy trên máy nhà: NIF, FaceGen, ESP, BSA, `nexus.py` (tìm mod trên
Nexus qua API công khai, có cả mod adult), `strip_outfit_plugin.py` (lọc plugin mod trang phục: giữ đồ + temper).

**SpouseOutfits** (`skyrim-mods/SpouseOutfits/`): trang phục + vũ khí riêng cho NPC nữ (vợ, follower/housecarl, NPC
kết bạn qua favor), chia bằng SPID. Danh sách CHỐT ở `PLAN.md`; việc tiếp theo làm trên máy nhà theo `LOCAL_BRIEF.md`.

Lưu ý: GenderShift và RelicHunter cùng hook `CalculateCurrentFormList`. Detours tự nối hai hook nên dùng chung được.

## Việc còn lại / ý tưởng
- Diary of Mine: delay lúc capture có clone (`DOM_SlaveManager.Capture` → `DOM_Core.CloneAndCopyActor`). Workaround: capture khi NPC hết hostile (Harmony/Calm) thì đỡ hẳn → tạm không sửa.
- SexLabFastStart (NSFW, ý tưởng): tăng tốc lúc bắt đầu scene SexLab 1.66 bằng native C++ + `sslActorAlias` đã sửa
  (không dùng P+). Điều tra + kế hoạch ở `SexLabFastStart/LOCAL_BRIEF.md`, làm trên máy nhà.
- Test RelicHunter, LightPockets, GMSTTweaks, KillRestore.
- SpellBuffs: mở khóa móc đồ đang mặc/cầm khi NPC bị paralyze (vanilla cần perk Misdirection / Perfect Touch,
  perk entry `kCanPickpocketEquippedItem`).
- Ý tưởng cũ (trade đồ default của follower) nằm trên máy ở nhà → **đã xong và chạy tốt**, không làm lại.

## Yêu cầu cho chat mới
Làm thêm hoặc sửa mod SKSE (không ESP) theo đúng cấu trúc và cách build ở trên, push lên `main`, xem CI build có
xanh không. Mod mới có README kèm checklist test để về nhà test.
