# Ý tưởng: SexLabFastStart (NSFW) – brief cho chat Claude Code trên máy nhà

Trạng thái: **mới điều tra, chưa viết code.** Đọc thêm `skyrim-mods/BRIEF.md` (cách build, push).

## Vấn đề
Scene SexLab bắt đầu chậm: diễn viên khựng một lúc, rồi mới teleport về một tọa độ, về idle, rồi vào hoạt ảnh.

## Đã quyết định
- **Không dùng SexLab P+**: hay lỗi, không tương thích nhiều mod, Diary of Mine không hỗ trợ.
- Hướng làm: giữ nguyên SexLab 1.66 (API/event cho DoM và mod khác không đổi), chỉ thay **mấy đoạn Papyrus chậm
  bên trong** bằng hàm native C++ của một SKSE plugin + bản `sslActorAlias.pex` (có thể cả `sslThreadController`) đã sửa.
  Không ESP.

## Đã điều tra (source SexLab 1.66 bản SLSO, công khai trên GitHub: `ak86/SexLab-Separate-Orgasm`,
`00_CORE/SexLabFramework AE/Scripts/Source/`)
Mỗi lệnh Papyrus lên Actor/ObjectReference chờ main thread → ~1 frame/lệnh. Luồng khởi động:

1. `sslThreadController` state `Prepare` → `FireAction()` → `SyncEvent(kPrepareActor, 40.0)`: mọi actor chạy
   `PrepareActor` song song, thread chờ actor chậm nhất (`SyncEventDone`).
2. `sslActorAlias` state `Ready` → `PrepareActor()`:
   - `ClearEffects`, `SetFactionRank`, `EvaluatePackage`, tính scale (`SetScale` ×2–3, NiOverride `AddNodeTransformScale`).
   - `PathToCenter()` nếu `Config.DisableTeleport` (có `Utility.Wait(1.0)` trong vòng chờ) → có thể vài giây.
   - `LockActor()`: `MoveTo` nếu xa >3000, `AddPackageOverride(DoNothing)`, `StopTranslation`, `SetRestrained`,
     `SetDontMove`, `PlaceAtMe(BaseMarker)` rồi **chờ marker `Is3DLoaded` tối đa 50 × 0,1 s**, `MoveTo`, `SetVehicle`.
   - Strip (`Strip()`, dòng ~1658): duyệt 2 tay + **32 slot**, mỗi slot `GetWornForm` + `ContinueStrip` + `UnequipItemEX`
     → ~70–100 frame (~1,5 s). Nếu `Config.UndressAnimation`: thêm `Utility.Wait(1.0)` cho hoạt ảnh cởi áo.
3. state `Prepare` `OnUpdate()`: `SetPosition`/`SetAngle` cho marker và actor, `AttachMarker` (`SetVehicle`),
   **`QueueNiNodeUpdate()`** (dựng lại 3D → nghi là cú khựng hình), `SOSFastErect`.
4. `StartAnimating()`: `SendDefaultAnimEvent()` (`IdleForceDefaultState` + Wait 0,1 + Wait 0,2), rồi
   `SyncEvent(kStartup, 10.0)` → state `Advancing`.

## Kế hoạch C++ (chưa làm)
SKSE plugin đăng ký native function (Papyrus script mới, ví dụ `SLFastStart.psc`), mỗi hàm làm trọn bước trong
**một** task main thread (`SKSE::GetTaskInterface()->AddTask`):
- `Form[] FastStrip(Actor a, bool[] slots, bool hands)`: cởi đồ theo mảng strip của SexLab, trả về danh sách đồ đã
  cởi (giữ định dạng `Stripped[34]` + `StorageUtil "Hand"` như bản gốc để `Unstrip()` vẫn chạy).
- `FastLock(Actor a, ObjectReference marker, float[] loc)`: package DoNothing, restrain, dừng di chuyển, đặt vị trí,
  gắn marker.
- Bỏ `QueueNiNodeUpdate` khi actor không cần (không có SOS/TNG).
- Marker: tạo sẵn/tái sử dụng thay vì `PlaceAtMe` + chờ load mỗi scene.
Sau đó sửa `sslActorAlias.psc` **đúng bản đang thắng trong MO2** để gọi các hàm trên; compile bằng Papyrus compiler
của CK trên máy nhà.

## Việc cho chat local làm trước
1. Xác định bản SexLab: 1.66 gốc / SLSO / SexLab Utility Plus / patch khác. Tìm `sslActorAlias.pex/.psc`,
   `sslThreadController.pex/.psc` đang **thắng** trong MO2 (mod nào cung cấp) + mọi mod khác ghi đè chúng.
2. Đọc MCM/config: `UndressAnimation`, `DisableTeleport`, `ScaleActors`, `AutoTFC`. Thử tắt Undress Animation trước.
3. Đo: bật Debug mode trong MCM SexLab + `bEnableLogging=1`, `bEnableTrace=1` ([Papyrus] Skyrim.ini), chạy một scene,
   đọc `Papyrus.0.log` xem bước nào tốn thời gian (dòng `Waited [n] cycles for MarkerRef`, `Equipment:`, timestamp).
4. Viết mod `skyrim-mods/SexLabFastStart/` theo kế hoạch trên, ưu tiên bước tốn nhất. Thêm vào matrix CI,
   README có checklist test. **Không** push script gốc của SexLab ngoài phần đã sửa nếu license không cho; mặc định
   chỉ push file `.psc` đã sửa dạng patch/diff + script mới của mình.
5. Lưu ý tương thích: DoM gọi SexLab API (`StartSex`, hook event) — không đổi chữ ký hàm/event nào.
