# Lives After Quests (bản thử 0.3.0)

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
- `check_voices.py` dò xem bản gốc có đủ file giọng cho từng câu không.

## Level
`SKSE/Plugins/SkyPatcher/npc/LivesAfterQuests/LivesAfterQuests.ini`: level theo người chơi, tối đa 45, và cờ protected như follower gốc.
Sửa `calcLevelMax` trong file đó để đổi mức tối đa. Không có SkyPatcher thì mod vẫn chạy, level giữ như bản gốc.

## Build
```
python build_esl.py build
```
Tạo esp, seq và ini trong `build/`. Biên dịch ba file trong `Scripts/Source` bằng PapyrusCompiler của
Creation Kit với nguồn script vanilla, ra `Scripts/*.pex`.

Thêm người: chỉ thêm vào cuối các bảng trong `build_esl.py`, vì form id đi theo thứ tự.

## Cài bản thử vào MO2
Trước khi cài, chạy `python check_voices.py "<Skyrim>/Data/Skyrim - Voices_en0.bsa"`. Nếu có dòng MISSING thì vẫn cài, nhưng báo lại các dòng đó.

Tạo thư mục mới `MO2/mods/LivesAfterQuests 0.3.0`, không ghi đè bản cũ và không sửa modlist. Trong đó có
toàn bộ `build/`, `Scripts/*.pex` và `Scripts/Source/*.psc`. Khi bật 0.3.0 thì tắt 0.1.0.

MD5 của bản 0.3.0:
- `LivesAfterQuests.esp`: `2ed54e3a6cbb428ee228c2eb96eb5756`
- `Seq/LivesAfterQuests.seq`: `19658ada9cf9ce60d5b7070db235f035`
- `SKSE/Plugins/SkyPatcher/npc/LivesAfterQuests/LivesAfterQuests.ini`: `1657d35c5fcd6c5a5f71f78351647b04`

Kiểm tra SkyPatcher đang cài có hiểu `setFlags`, `removeTemplateFlags`, `class`, `calcLevelMax` không.

## Thử trong game
1. Load save, đổi location, đợi khoảng 10 giây để thấy thông báo Selveni và Anska có chỗ ở.
2. Gặp từng người, rủ đi. Nếu đang có follower khác thì câu rủ không hiện, giống bản gốc.
3. Thử trao đồ, chờ, đi theo, nhờ việc, chia tay.
4. Bấm vào người đó trong console rồi gõ `getlevel`: bằng level người chơi, tối đa 45.
5. Tắt RDO và lặp lại bước 2, 3 với vài người (dùng save nháp).

Dời nhanh tới từng người bằng console, `prid` xong gõ `moveto player`:
Erdi `000198c7`, Aduri `00019e12`, Gemma `0001b08a`, Endarie `000198ad`, Angi `000cab2e`, Lynly `00019e03`,
Wujeeta `00019ddf`, Narri `0003a199`, Selveni `0006f120`, Anska `000443f2`.
