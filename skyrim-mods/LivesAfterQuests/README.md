# Lives After Quests (bản thử 0.4.2)

Nhân vật phụ sống tiếp sau quest của họ và rủ đi làm follower được.

- **Có chỗ ở mới:** Eisa Blackthorn và Salma (Nightgate Inn), Selveni Nethri (The Bee and Barb), Anska (Windpeak Inn).
- **Muốn đi phiêu lưu:** Erdi, Aduri Sarethi, Gemma Uriel, Endarie, Angi, Lynly Star-Sung, Wujeeta, Narri. Họ vẫn sống như cũ, mod chỉ mở câu rủ đi khi đủ điều kiện. Cho nghỉ thì họ về lại lịch sinh hoạt cũ.

## Cách hoạt động
- Không có record NPC nào trong ESL, nên replacer nào cũng ăn, không cần patch.
- Eisa và Salma bị game xóa hẳn: `LAQ_PlayerAlias` tạo lại họ từ record gốc.
- Selveni (bị disable) và Anska (đứng lại trong hầm mộ) vẫn còn trong save: `LAQ_Resident` dời đúng người đó tới chỗ ở mới.
- Hai script trên chỉ chạy 10 giây sau khi đổi location hoặc load save, và dừng khi người đó đã có chỗ ở.
- Nhóm phiêu lưu không có script chạy nền, chỉ có điều kiện trên câu thoại.
- Save cũ đã xong các quest này vẫn dùng được, vì mod chỉ đọc stage.

| NPC | Mở khi |
|---|---|
| Eisa | Đã chia tay êm đẹp (stage 16) và xong The Pale Lady (stage 100). Không quay lại nếu cô ấy trở mặt (stage 19) hoặc đã chết |
| Salma | Gathrik đã chết (stage 80) và quest Coming of Age đã dừng |
| Selveni | Đã ra khỏi Southfringe Sanctum (stage 100) |
| Anska | Đã nhận lại cuộn giấy ở High Gate Ruins (stage 100) và người chơi đã rời đi |
| Erdi | Thane of Haafingar (Favor252 stage 25) |
| Aduri | A Return To Your Roots (NN01 stage 200) |
| Gemma | Đã bán củi cho Ganna (quan hệ của Ganna với người chơi từ 1 trở lên) |
| Endarie | Đã đầu tư vào Radiant Raiment và xong việc mặc đồ gặp Elisif (SolitudeFreeform02 stage 200) |
| Angi | Đã nghe chuyện gia đình (dunArcherQST stage 12) và học xong bắn cung (stage 100) |
| Lynly | Đã giấu cô ấy khỏi Sibbi (FreeformRiften02 stage 200, FFRiften02LynlyFriend = 1) |
| Wujeeta | Đã chữa cho cô ấy khỏi skooma (FreeformRiften12 stage 200) |
| Narri | Thane of Falkreath (Favor258 stage 25) |

## Thoại, không cần RDO
- Mod thêm câu trả lời vào các topic follower có sẵn của game (rủ đi, trao đồ, đi theo, chờ, nhờ việc, chia tay), không tạo topic trùng khi có RDO.
- Câu trả lời dùng chung câu thoại gốc (`DNAM` trỏ tới shared INFO của Skyrim.esm), nên mod không kèm file giọng nào.
- Lệnh follower của mod chỉ mở cho người trong `LAQ_CompanionFaction`, tức là người được rủ qua mod này.
- Câu chào khi đang đi cùng: game gốc không có cho giọng FemaleNord (trừ Mjoll), FemaleCoward, FemaleShrill, FemaleElfHaughty và FemaleArgonian, nên mod thêm vào topic `DialogueFollowerHellos`. Giọng FemaleNord dùng shared INFO. Bốn giọng kia trỏ tới câu chào chung của chính giọng đó trong `DialogueGeneric`; game gốc và RDO không trỏ kiểu này, nên phải nghe thử trong game.
- `check_voices.py` dò xem bản gốc có đủ file giọng cho từng câu không.

## Level
`LivesAfterQuests.dll` (plugin SKSE, một DLL cho SE, AE và VR) cho level theo người chơi, tối đa 45, và đặt cờ protected như đa số follower gốc.
Plugin chỉ đổi record NPC trong bộ nhớ sau khi game nạp xong mọi mod, không hook, không lưu gì vào save.
Chỉnh trong `SKSE/Plugins/LivesAfterQuests.ini`: `iMaxLevel`, `bScaleLevel`, `bProtected`. Mod khác đã cho ai mức cao hơn thì giữ mức đó.

## Cần có
SKSE và Address Library. Không cần RDO hay SkyPatcher. Thiếu DLL thì mod vẫn chạy, level giữ như bản gốc.

## Build
- DLL, ini, esp, seq: GitHub Actions `Build SKSE plugins`, artifact `LivesAfterQuests` (dùng chung khung build với FollowerOutfitUnlock).
- Riêng esp và seq: `python build_esl.py`, ra thư mục `out/`.
- Ba file trong `Scripts/Source`: biên dịch bằng PapyrusCompiler của Creation Kit với nguồn script vanilla, ra `Scripts/*.pex`.

Thêm người: chỉ thêm vào cuối các bảng trong `build_esl.py`, vì form id đi theo thứ tự, và thêm vào `kPeople` trong `src/main.cpp`.

## Cài bản thử vào MO2
1. Chạy `python check_voices.py "<Skyrim>/Data/Skyrim - Voices_en0.bsa"`. Nếu có dòng MISSING thì vẫn cài, nhưng báo lại các dòng đó.
2. Lấy artifact `LivesAfterQuests` của lần build mới nhất trên nhánh này (tải ở trang run, hoặc `gh run download <run id> -n LivesAfterQuests`).
3. Tạo thư mục mới `MO2/mods/LivesAfterQuests 0.4.2`, không ghi đè bản cũ và không sửa modlist. Chép toàn bộ artifact vào đó.
4. Biên dịch ba script, chép `*.pex` vào `Scripts/`.
5. Khi bật 0.4.2 thì tắt các bản cũ.

0.4.1 (câu mời Gemma) và 0.4.2 (câu chào khi đi cùng) chỉ đổi esp. Máy đã có 0.4.0 hoặc 0.4.1 thì chạy bước 1, sao lưu `LivesAfterQuests.esp` cũ rồi thay bằng bản mới; DLL, seq và script giữ nguyên.

MD5: esp `fc8b299b7d0da34e1d6c494fc67a0d19`, seq `19658ada9cf9ce60d5b7070db235f035`.

## Thử trong game
1. Load save, đổi location, đợi khoảng 10 giây để thấy thông báo Selveni và Anska có chỗ ở.
2. Gặp từng người, rủ đi. Nếu đang có follower khác thì câu rủ không hiện, giống bản gốc.
3. Thử trao đồ, chờ, đi theo, nhờ việc, chia tay.
4. Bấm vào người đó trong console rồi gõ `getlevel`: bằng level người chơi, tối đa 45. Log: `Documents/My Games/Skyrim Special Edition/SKSE/LivesAfterQuests.log`.
5. Tắt RDO, đang đi cùng thì bắt chuyện vài lần: phải nghe câu chào mới, không phải câu ở quán trọ hay cửa tiệm. Nghe kỹ Selveni, Gemma, Endarie, Wujeeta xem có tiếng không.
6. Vẫn tắt RDO, lặp lại bước 2, 3 với vài người (dùng save nháp).

Dời nhanh tới từng người bằng console, `prid` xong gõ `moveto player`:
Erdi `000198c7`, Aduri `00019e12`, Gemma `0001b08a`, Endarie `000198ad`, Angi `000cab2e`, Lynly `00019e03`,
Wujeeta `00019ddf`, Narri `0003a199`, Selveni `0006f120`, Anska `000443f2`.
