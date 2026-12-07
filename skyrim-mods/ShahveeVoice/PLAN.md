# ShahveeVoice: lộ trình

Mỗi giai đoạn là một bản test được in-game, xong cái này mới sang cái sau. Số dòng thoại là ước tính,
cộng dồn tới **≥ 500 dòng** ở giai đoạn 6.

Nguyên tắc chung:
- Một ESP gắn cờ ESL, chỉ record mới (quest + dialogue riêng), không sửa record vanilla nào.
- Tương thích: RDO, NFF, Hearthfire Multiple Adoptions (HMA), SpouseOutfits, ImmersiveRecruit, Fuz Ro D'oh.
- Giọng: xVASynth v3, model FemaleArgonian. Nội dung SFW. Có khai báo AI khi đăng Nexus.
- Điều kiện (quest stage, faction, FormID) lấy từ dữ liệu game (Skyrim.esm, Dawnguard, HearthFires, Dragonborn), không đoán.

## Giai đoạn 0: dựng đường ống (~30 dòng)
Kịch bản nháp hiện tại (`SCRIPT.md`). Mục tiêu là chạy thông cả quy trình: script Python → ESP + CSV → xVASynth →
LIP/FUZ (LipGenerator + LIPFuzer) → test in-game. Chưa thêm tính năng gì.

## Giai đoạn 1: follower (~60 dòng)
- Xong favor quest trả bùa Zenithar → vào `PotentialFollowerFaction`, đi theo được (qua hệ thống follower vanilla, NFF nhận).
  Cưới thì vanilla đã có sẵn.
- Tăng cấp theo player, max 80. Lưu ý: **ImmersiveRecruit** đã làm việc này. Bản đăng Nexus phải tự chạy được
  (sửa level của Shahvee ngay trong ESP: PC Level Mult, max 80), và không giẫm chân ImmersiveRecruit khi cài chung.
- Thoại: nhận lời đi theo, cho nghỉ, chờ, đổi trang bị, thoại chiến đấu (bắt đầu, thắng, bị thương).
- **Mở khoá:** khi đi theo, nhờ Shahvee mở gần như mọi ổ khoá mở được bằng lockpick (bỏ ổ chỉ mở bằng chìa).
  Thoại "Mở cái này giúp ta" nhắm vào ổ khoá đang nhìn; khoá càng khó cô càng mất lâu và bình luận khác nhau.
- **Ưu tiên cung + dao:** combat style nghiêng về bắn cung, cận chiến dùng dao; có cung/dao trong túi thì cô tự cầm thay
  vũ khí khác. Không có cả hai thì thỉnh thoảng phàn nàn (idle + lúc vào trận).

## Giai đoạn 2: bình luận theo player (~80 dòng)
- Chủng tộc player: đủ 10 race, nhiều thoại hơn cho Dunmer (Gray Quarter, kỳ thị cùng cảnh) và Nord (Windhelm).
- Player là vampire / werewolf: khi phát hiện, khi đang ở dạng biến hình, khi đã chữa khỏi.
- Vũ khí được đưa cho: theo loại (kiếm, rìu, cung, dao, trượng...) + vài món đặc biệt (Daedric artifact, Dragonbone).
  Cần script nhỏ bắt sự kiện equip.

## Giai đoạn 3: con cái (~60 dòng)
- Mỗi đứa trẻ mồ côi nhận nuôi được trong vanilla có ít nhất 1 thoại riêng (danh sách lấy từ dữ liệu Hearthfire).
- Thêm thoại chung không gọi tên, nên có HMA hay không vẫn đủ nội dung.
- Lấp lỗ thoại con cái bị thiếu của Shahvee trong vanilla.

## Giai đoạn 3b: dạy phép (~50 dòng)
- Thoại "Ta muốn dạy cô một phép" → mở menu đưa đồ, chỉ nhận spell tome. Học xong phép trong tome (SKSE `Book.GetSpell`),
  tome trả lại cho player. Theo cách của Sofia: đưa sách là học, có lệnh xoá hết phép đã dạy.
- Ghi lại danh sách phép đã dạy (chỉ xoá đúng những phép đó, không đụng phép gốc của cô).
- Thoại "Quên hết những phép ta đã dạy" + bình luận theo trường phép (Destruction, Restoration, Conjuration, Illusion,
  Alteration) và vài phép riêng (Flames, Healing, Raise Zombie, Invisibility, Waterbreathing...).
- Không dùng chức năng dạy phép của NFF (người dùng chưa kiểm chứng); cần không xung đột nếu NFF cũng quản lý phép.

## Giai đoạn 4: ngủ chung giường (~30 dòng)
- Sau khi cưới, ngủ trong giường cạnh Shahvee → bonus riêng thay cho Lover's Comfort mặc định (chỉ với Shahvee).
- Thoại chúc ngủ ngon / chào buổi sáng, vài câu tuỳ chỗ ngủ (nhà, quán trọ, ngoài trời).
- Phát ModEvent khi bắt đầu/kết thúc ngủ chung, để patch khác móc vào.
- Patch tuỳ chọn riêng (`ShahveeVoice - SexLab Bed`, đăng LoversLab, không nằm trong bản Nexus): khi ngủ chung giường
  sau cưới hiện hộp chọn "có kích hoạt SexLab không". Không có thoại nào: không dùng giọng xVASynth của Shahvee
  trong cảnh (SexLab dùng voice pack của nó).

## Giai đoạn 5: bình luận quest (~200 dòng)
- Main quest: các mốc lớn (Helgen, Greybeards, Alduin, Sovngarde...).
- Thieves Guild (hợp với quá khứ làm trộm của cô), Dark Brotherhood (Argonian Veezara, Windhelm có Aventus
  Aretino).
- Lựa chọn thêm: Civil War (Ulfric và cách Windhelm đối xử với Argonian), Dawnguard, Dragonborn.
- Điều kiện dựa trên quest stage/GetQuestCompleted, kiểm từ dữ liệu game.

## Giai đoạn 6: lấp đầy (~40+ dòng tới ≥ 500)
Thoại idle theo địa điểm/thời tiết, thoại vặt khi đi đường, phần ý tưởng bổ sung của người dùng.
