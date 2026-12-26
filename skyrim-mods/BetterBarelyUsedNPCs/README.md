# Better Barely Used NPCs (bản thử 0.6.1)

Nhân vật phụ sống tiếp sau quest của họ và rủ đi làm follower được. Ý tưởng lấy từ BUVARP (Barely Used Vanilla Actors Recycle Project), viết lại từ đầu. Tên cũ của các bản thử tới 0.5.1: LivesAfterQuests.

- **Có chỗ ở mới:** Eisa Blackthorn (Moorside Inn ở Morthal, nơi game cho cô ấy biến mất), Salma (Nightgate Inn), Niyya của Dragonborn (Candlehearth Hall ở Windhelm), Selveni Nethri (The Bee and Barb), Anska (Windpeak Inn).
- **Muốn đi phiêu lưu:** Erdi, Aduri Sarethi, Gemma Uriel, Endarie, Angi, Lynly Star-Sung, Wujeeta, Narri. Họ vẫn sống như cũ, mod chỉ mở câu rủ đi khi đủ điều kiện. Cho nghỉ thì họ về lại lịch sinh hoạt cũ.

## Cách hoạt động
- Không có record NPC nào trong ESL, nên replacer nào cũng ăn, không cần patch.
- Eisa và Salma bị game xóa hẳn: `BBUN_PlayerAlias` tạo lại họ từ record gốc.
- Selveni (bị disable) và Anska (đứng lại trong hầm mộ) vẫn còn trong save: `BBUN_Resident` dời đúng người đó tới chỗ ở mới.
- Niyya: sau khi được cứu thì chạy ra khỏi hầm như bản gốc. Vừa qua cửa (hoặc người chơi ra trước), `BBUN_FreedPrisoner` dời thẳng về Windhelm, nên không phải chạy bộ về Raven Rock. Chỉ dò 3 giây một lần khi người chơi ở Highpoint Tower, và 1 giây một lần từ lúc được cứu tới lúc rời đi.
- Mod không hiện thông báo nào, người chơi tự gặp lại họ.
- Hai script trên chỉ chạy 10 giây sau khi đổi location hoặc load save, và dừng khi người đó đã có chỗ ở.
- Nhóm phiêu lưu không có script chạy nền, chỉ có điều kiện trên câu thoại.
- Save cũ đã xong các quest này vẫn dùng được, vì mod chỉ đọc stage.

| NPC | Mở khi |
|---|---|
| Eisa | Đã chia tay êm đẹp (stage 16) và xong The Pale Lady (stage 100). Không quay lại nếu cô ấy trở mặt (stage 19) hoặc đã chết |
| Salma | Gathrik đã chết (stage 80) và quest Coming of Age đã dừng |
| Selveni | Đã ra khỏi Southfringe Sanctum (stage 100) |
| Anska | Đã nhận lại cuộn giấy ở High Gate Ruins (stage 100) và người chơi đã rời đi |
| Niyya | Đã cứu khỏi Highpoint Tower và nghe câu cảm ơn (global DLC2NiyyaGreeted = 1), hoặc mở cửa ngục sau khi xong Old Friends (stage 600) |
| Erdi | Thane of Haafingar (Favor252 stage 25) |
| Aduri | A Return To Your Roots (NN01 stage 200) |
| Gemma | Đã bán củi cho Ganna (quan hệ của Ganna với người chơi từ 1 trở lên) |
| Endarie | Đã đầu tư vào Radiant Raiment và xong việc mặc đồ gặp Elisif (SolitudeFreeform02 stage 200) |
| Angi | Đã nghe chuyện gia đình (dunArcherQST stage 12) và học xong bắn cung (stage 100) |
| Lynly | Đã giấu cô ấy khỏi Sibbi (FreeformRiften02 stage 200, FFRiften02LynlyFriend = 1) |
| Wujeeta | Đã chữa cho cô ấy khỏi skooma (FreeformRiften12 stage 200) |
| Narri | Thane of Falkreath (Favor258 stage 25) |

## Thoại, cần RDO
- Mod chỉ thêm câu rủ đi, với điều kiện riêng của từng người. Câu trả lời dùng chung câu thoại gốc (`DNAM` trỏ tới shared INFO của Skyrim.esm), nên mod không kèm file giọng nào.
- Trao đồ, chờ, đi theo, nhờ việc, chia tay và câu chào khi đi cùng là của Relationship Dialogue Overhaul: RDO có đủ cho cả bảy giọng của 13 người, bản gốc thì không.
- `Relationship Dialogue Overhaul.esp` là master, nên MO2 và game báo ngay khi thiếu, không ai bị kẹt với follower không nhận lệnh.
- `check_voices.py` dò xem bản gốc có đủ file giọng cho từng câu trả lời không.

## Level
`BetterBarelyUsedNPCs.dll` (plugin SKSE, một DLL cho SE, AE và VR) cho level theo người chơi, tối đa 45, và đặt cờ protected như đa số follower gốc.
Plugin chỉ đổi record NPC trong bộ nhớ sau khi game nạp xong mọi mod, không hook.
Khi một trong 13 người đang đi theo người chơi, dù được rủ bằng câu của mod hay của RDO, plugin nâng confidence lên 3 và assistance lên 2 để họ không bỏ chạy (Narri vốn nhát). Thay đổi này nằm trong save như mọi actor value khác.
Chỉnh trong `SKSE/Plugins/BetterBarelyUsedNPCs.ini`: `iMaxLevel`, `bScaleLevel`, `bProtected`. Mod khác đã cho ai mức cao hơn thì giữ mức đó.

## Cần có
Dragonborn (đi kèm Skyrim SE), SKSE, Address Library và Relationship Dialogue Overhaul (RDO). Không cần SkyPatcher. Thiếu DLL thì mod vẫn chạy, nhưng level giữ như bản gốc và người nhát vẫn nhát.

## Build
- DLL, ini, esp, seq: GitHub Actions `Build SKSE plugins`, artifact `BetterBarelyUsedNPCs` (dùng chung khung build với FollowerOutfitUnlock).
- Riêng esp và seq: `python build_esl.py`, ra thư mục `out/`.
- Ba file trong `Scripts/Source`: biên dịch bằng PapyrusCompiler của Creation Kit với nguồn script vanilla, ra `Scripts/*.pex`.

Thêm người: chỉ thêm vào cuối các bảng trong `build_esl.py`, vì form id đi theo thứ tự, và thêm vào `kPeople` trong `src/main.cpp`.

## Cài bản thử vào MO2
1. Chạy `python check_voices.py "<Skyrim>/Data/Skyrim - Voices_en0.bsa"`. Nếu có dòng MISSING thì vẫn cài, nhưng báo lại các dòng đó.
2. Lấy artifact `BetterBarelyUsedNPCs` của lần build mới nhất trên nhánh này (tải ở trang run, hoặc `gh run download <run id> -n BetterBarelyUsedNPCs`).
3. Tạo thư mục mới `MO2/mods/Better Barely Used NPCs 0.6.0`, không ghi đè bản cũ và không sửa modlist. Chép toàn bộ artifact vào đó.
4. Biên dịch ba script, chép `*.pex` vào `Scripts/`.
5. Khi bật bản này thì tắt mọi bản `LivesAfterQuests`. `BetterBarelyUsedNPCs.esp` phải nằm dưới `Relationship Dialogue Overhaul.esp` trong load order.

Tên esp đã đổi nên game coi đây là mod mới. Save từng chạy LivesAfterQuests còn giữ Eisa và Salma cũ, và mod sẽ tạo thêm người thứ hai: thử bằng save từ trước khi cài mod, hoặc cho hai người cũ nghỉ, bấm vào từng người trong console rồi gõ `markfordelete`.

0.6.1 chỉ đổi script `BBUN_FreedPrisoner`, dùng DLL và esp của 0.6.0.

MD5: esp `f5e7ebbb3a85d87a25d9e23ae47c8add`, seq `2e1ca622fd59cc23f1e4766294ec743c`.

## Thử trong game
1. Load save, đổi location vài lần, rồi tới Moorside Inn (Eisa), Nightgate Inn (Salma), The Bee and Barb (Selveni), Windpeak Inn (Anska). Không được có thông báo nào của mod.
2. Cứu Niyya ở Highpoint Tower, nghe hết chuyện rồi chạy theo: Niyya phải chạy tới cửa, không biến mất giữa hầm. Qua cửa rồi thì ở Candlehearth Hall (Windhelm), không đứng ở The Retching Netch. Save đã cứu từ trước cũng phải thấy Niyya chuyển nhà.
3. Gặp từng người, rủ đi. Nếu đang có follower khác thì câu rủ không hiện, giống bản gốc.
4. Thử trao đồ, chờ, đi theo, nhờ việc, chia tay.
5. Bấm vào người đó trong console rồi gõ `getlevel`: bằng level người chơi, tối đa 45. Log: `Documents/My Games/Skyrim Special Edition/SKSE/BetterBarelyUsedNPCs.log`.
6. Load save đang có sẵn vài người đi theo (nhất là Lynly): phải còn đủ câu trao đồ, chờ, chia tay.
7. Rủ Narri rồi đánh thử vài con: không được bỏ chạy. Log có dòng `Narri follows the player: confidence raised`.

Dời nhanh tới từng người bằng console, `prid` xong gõ `moveto player`:
Erdi `000198c7`, Aduri `00019e12`, Gemma `0001b08a`, Endarie `000198ad`, Angi `000cab2e`, Lynly `00019e03`,
Wujeeta `00019ddf`, Narri `0003a199`, Niyya `XX027e43` (XX là số thứ tự của Dragonborn.esm, thường `04`), Selveni `0006f120`, Anska `000443f2`.
