# SkinToneFix

Patch riêng cho My Female Replacer: nhiều NPC có màu da (skin tone) gần trắng, nhìn ổn với ENB nhưng không có ENB thì da trắng chói.
Game trộn màu da kiểu soft light (0.5 = giữ nguyên, gần 1.0 = đẩy da lên trắng). Patch kéo mọi kênh > 0.5 về phía 0.5: `t' = 0.5 + (t - 0.5) * K`.

- `skin_tone_fix.py` (chạy trên máy nhà): sửa toàn bộ FaceTint của MFR vào mod MO2 `MFR Skin Tone Fix`, ghi `SKSE/Plugins/SkinToneFix_NPCs.txt`.
- `SkinToneFix.dll`: lúc kDataLoaded đổi `TESNPC::bodyTintColor` (QNAM) của các NPC trong danh sách với cùng K, nên mặt và thân luôn khớp. Chỉ trong bộ nhớ, không ghi save.

## Cần test in-game
- [ ] Aeri, Lydia, Hilde ngoài nắng: da không còn cháy trắng, cổ không lệch màu với mặt.
- [ ] Log `SKSE/SkinToneFix.log`: `Done: N NPCs changed`.
