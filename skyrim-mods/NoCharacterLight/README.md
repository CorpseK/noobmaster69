# NoCharacterLight

SKSE plugin (không ESP): mỗi lần bắt đầu game mới hoặc load save, tự chạy lệnh console `cl off` để tắt
**Character Light** của game (ánh sáng giả mà SE thêm vào mọi nhân vật, mang từ Fallout 4).

Vì sao: với skin sáng (Diamond Skin, Fair Skin...) Character Light làm da phát sáng/chói, nhất là ngoài nắng.
ENB che lỗi này bằng `enblocal.ini` → `[FIX] DisableFakeLights=true`. Plugin này làm đúng việc đó mà không cần ENB.
Không ghi gì vào save, gỡ lúc nào cũng được.

0.2.0: thêm giảm độ sáng đuốc (light cầm tay) và phép tạo sáng (Magelight, Candlelight: MGEF archetype Light, cả light của projectile) lúc kDataLoaded, vì đứng sát nguồn sáng này da bị chói.

INI `NoCharacterLight.ini`: `sCommands` (nhiều lệnh cách nhau bằng `;`), `fTorchFade`, `fSpellLightFade` (mặc định 0.6), `bVerboseLog`.

## Cần test in-game
- [ ] Tắt ENB (đổi tên `d3d11.dll` trong thư mục game), load save: da không còn chói như trước.
- [ ] Console `cl on` → da chói lại; `cl off` → hết. (So sánh nhanh có/không plugin.)
- [ ] 0.2.0: cầm đuốc / bật Magelight cạnh NPC: da không còn chói, log có dòng `Dimmed N carried lights`.
- [ ] Log `SKSE/NoCharacterLight.log` có dòng `Command on game load: 'cl off'`, không có lỗi.
