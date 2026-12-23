# Giai Đoạn 1 (Mốc 1 — Vertical Slice 1): Nền Tảng, Streaming Map & HUD Cốt Lõi 1:1

> [!IMPORTANT]
> **Đồng Bộ Phạm Vi Với Chân Lý Vận Hành ([04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md](04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md), `ADR-004` & `ADR-005 v2`):**
> Tài liệu này là đặc tả tổng thể của **cả Mốc 1**, nay được tách thành **2 Chặng kế tiếp** để thực thi Depth-First sắc bén hơn (giữ [STATE.md](STATE.md) làm nguồn theo dõi tiến độ sống):
> - **Chặng 1A (Đang triển khai — Lựa chọn A đã duyệt):** Luồng *Open Game → Đăng nhập (DB mới sạch) → Tạo/Chọn nhân vật 3D → Vào thế giới* trên **3 bản đồ hệ ID mới (`ID 0 = GM Room [Chess Room office.smd]`, `ID 1 = Ricarten Town`, `ID 2 = Pillai Town`)** thay cho 2 map Ricarten/Garden cũ; bổ sung **toàn bộ NPC Ricarten & Pillai bám sát tọa độ thực tế + gom West/North tại Map `0`** (chưa mở UI click NPC); áp dụng `ADR-005 v2` cho phép mở rộng có kiểm soát `PTV.Core.*` (loại bỏ hằng legacy `MapIdRicartenTown = 3`, sửa lỗi `mapId == 0`, thêm multi-map & auth seam).
> - **Chặng 1B (Kế tiếp sau khi nghiệm thu PASS Chặng 1A):** Toàn bộ cụm HUD đáy `800px` (`Menu-1/2`), 3 ngăn kéo `C` (7 kháng), `V` (`12×6` + 10 ô trang bị), `S` (`SkillDBNew` 5 Tier), Chat 6 kênh (`100%–300%`), Minimap `400×414` + `WorldClock` + `[X]`, `Settings [F10]` 4 tab, và mở rộng bản đồ ngoài thành (`Garden of Freedom`).
> - **Các mục bị thay thế từ bản nháp đầu:** Mục "2 map Ricarten & Garden of Freedom" được thay bằng 3 map `0/1/2` ở Chặng 1A; ghi chú `PTV.Core.* (KHÔNG ĐỤNG)` được thay bằng ngoại lệ có kiểm soát `ADR-005 v2` trong [brain.md](brain.md).

> **Nguyên tắc vàng của Mốc 1:** Làm **HẸP phạm vi** nhưng **SÂU 100% chuẩn 1:1 Priston Tale Vietnam** từ Database mới sạch → Server thật → Streaming Map thật → Prefab UI thật. **Không nhảy sang Combat/Shop/Endgame cho đến khi Mốc 1 được người dùng tự chạy game test đối chiếu 1:1 với `Priston Tale Vietnam` (`game.exe`) và duyệt PASS.**

---

## 1. Ranh Giới Phạm Vi (Scope Lock — Chống Loãng Mục Tiêu)

### TRONG PHẠM VI MỐC 1 (Phải đạt 100% 1:1)
1. **Cơ sở dữ liệu quan hệ thật (`PTV.Slice1.Database`):**
   - Dùng `SQLite` (`Microsoft.Data.Sqlite`) cho dev cục bộ **sau cùng 1 interface `IPtvRepository`** để nâng lên `PostgreSQL` (`Npgsql`) ở production mà không sửa nghiệp vụ.
   - Lưu thật (xuyên restart Server): `Accounts` (PBKDF2-SHA256 + salt), `Characters` (tối đa 5 slot/tài khoản, đủ Class/Face/Hair/Level/Exp/Stats/MapId/Pos/Gold/HP/MP/STM), `CharacterInventory` (lưới `12×6`), `CharacterEquipment` (10 ô), `CharacterSkills` (`SkillDBNew` Lv.0..10).
2. **1 Pipeline Dữ Liệu & Asset Thống Nhất Duy Nhất (`tools/PtvAssetPipeline/`):**
   - **Data Importer:** Xuất bảng tham chiếu sạch (JSON/SQL seed) từ nguồn `C:\PTV Source\PTV` (chỉ đọc) cho: thông số gốc 10 Class, cấu hình bản đồ (Ricarten Town + Garden of Freedom), bảng kỹ năng **`SkillDBNew` v1100** (200 kỹ năng), và danh mục trang bị khởi đầu chuẩn.
   - **Asset Cooker (1 script duy nhất + `asset_manifest.json`):** Chỉ cook đúng tài nguyên cần dùng cho Mốc 1 (2 bản đồ `Ricarten Town` & `Garden of Freedom`, 10 model Class High-LOD + vũ khí khởi đầu, âm thanh UI/bước chân/nhạc nền Ricarten & Garden, và đúng bộ sprite UI 1:1 cho Login + HUD đáy + `C/V/S` + Chat + Minimap + Settings). **Kiểm toán tự động bắt buộc `0` file mồ côi!**
3. **Server Plugin Mốc 1 (`PTV.Slice1.WorldAuth` — gắn qua `IGatewayPacketHandler` & `IZoneGameplayModule`):**
   - Đăng ký dải opcode riêng `40..69` (`AccountAuthReq/Res`, `CharListSync`, `CreateCharReq/Res`, `DeleteCharReq/Res`, `SelectCharEnterWorldReq`, `PlayerProfileSync`, `AllocateStatCmd`, `InventoryMoveCmd`, `EquipSwapCmd`, `ZoneTransferReq/Ack`, `ChatSend/Broadcast`).
   - Hỗ trợ nhiều người chơi thật cùng kết nối online, nhìn thấy nhau di chuyển mượt trong Ricarten & Garden of Freedom, chat thời gian thực, nâng Stat/kéo-thả túi đồ/chuyển map lưu ngay xuống DB thật.
4. **Unity 6 Client Mốc 1 — Kiến Trúc Sạch (Prefab-First + True Streaming):**
   - **Scene khởi động siêu nhẹ (`Bootstrap.unity`):** Không bake bất kỳ map nào vào Scene!
   - **True On-Demand Map Streaming (`MapStreamService`):** Nạp động đúng 1 bản đồ đang đứng (`Ricarten Town` hoặc `Garden of Freedom`) qua Addressables / VFS `PTV3` (`.ptvpak`) và **Unload hoàn toàn map cũ** khi bước qua cổng Portal/Warp → dung lượng bản dựng gọn, **0 trùng lặp `2×`**.
   - **Điều khiển, Camera & Va Chạm 1:1 PTV:**
     - Giữ chuột trái (`Hold-LMB`) chạy liên tục bám con trỏ; phím `[R]` / nút HUD đổi **Đi bộ ↔ Chạy** kèm tiêu hao/hồi STM; phím `[K]` Ngồi; trượt tường mượt; đứng đúng cao độ mặt đường Ricarten (`13.18m` tại thảm đỏ-xanh).
     - Camera xoay chuột phải + phím mũi tên `←/→` + cuộn zoom mượt, không xuyên tường/mặt đất.
   - **UI 1:1 Chuẩn Priston Tale Vietnam (100% Unity Prefab + MVVM, mỗi script ≤ 350 dòng, 1 `UiWindowManager` duy nhất):**
     1. **Màn hình Login → Chọn/Tạo Nhân Vật 3D thật:** Nền 3D + huy hiệu `Priston Tale Vietnam`, ẩn mật khẩu `***`, 5 ô nhân vật có model 3D xoay + nút Tạo (chọn 10 Class) / Xóa (có hộp thoại xác nhận).
     2. **Thanh Đáy `800px` Căn Giữa Mọi Độ Phân Giải (`Menu-1 + Menu-2`):** 3 ống dọc STM/HP/MP, 2 Quả cầu kỹ năng Trái/Phải (chọn nhanh, lọc Passive), 3 ô bình `1/2/3`, thanh EXP %, nút `C / V / S / D / Q / X`, Walk/Run.
     3. **3 Ngăn Kéo Đáy Độc Quyền (Prefab riêng, mở 1 tự đóng 2):**
        - `Char Info [C]`: Toàn bộ chỉ số thật từ Server + 5 nút cộng Stat (`+1`/`+10`) + **đủ 7 Kháng Nguyên Tố** (Hàng 1: Phys/Pois/Fire; Hàng 2: Light/Ice/Wind/Soul).
        - `Inventory [V]`: Lưới **`12×6` ô thật (`22×22px`)**, 10 ô trang bị, đổi tay vũ khí, Drag & Drop đồng bộ thật với Server, Weight/Gold.
        - `Skills [S]`: Trọn bộ **`SkillDBNew` v1100** (4 cột lục giác Tier I–IV + trang Tier V, phím tắt `F1..F8`, Hover Tooltip chi tiết).
     4. **Chat 6 Kênh (`All/Clan/Party/Raid/Trade/PM`):** Tự dịch chuyển khi mở ngăn kéo đáy, 3 mức chiều cao (`100%→200%→300%`), Macro `Ctrl+F1..F10`.
     5. **Minimap Góc Dưới-Phải + Phóng To `[M]` (`400×414`) + `WorldClock` + Menu `[X]`** (`Settings / Help / Quit`).
     6. **`Settings [F10]` 4 Tab Dọc (`VIDEO / AUDIO / GENERAL / INTERFACE`):** Đổi Độ phân giải (`800×600 .. 2560×1440`, `4:3 / 16:9`), Fullscreen / Windowed, thanh âm lượng BGM/SFX, lưu bền vững.

### NGOÀI PHẠM VI MỐC 1 (Để Dành Sạch Sẽ Cho Mốc 2–4)
- ❌ **Chưa làm ở Mốc 1:** Quái vật / AI / Combat / Damage / Drop / Loot / EXP (→ **Mốc 2**).
- ❌ **Chưa làm ở Mốc 1:** NPC Shop / Warehouse / Trade / Aging / Mixing / Personal Shop (→ **Mốc 3**).
- ❌ **Chưa làm ở Mốc 1:** Party / Quest / Clan V2 / Bellatra / Bless Castle / Auto Play / Build Android APK-AAB (→ **Mốc 4**).

---

## 2. Kiến Trúc Mô-Đun Mốc 1 (Không Monolith)

```text
server_dotnet/
├── src/PTV.Core.*              # (KHÔNG ĐỤNG — giữ nguyên Lõi 2 & 3!)
├── src/PTV.Slice1.Data/        # Schema & Importer dữ liệu thật từ PTV gốc
├── src/PTV.Slice1.Persistence/ # IPtvRepository + SQLite (dev) / PostgreSQL Npgsql (prod)
└── src/PTV.Slice1.WorldAuth/   # IGatewayPacketHandler + IZoneGameplayModule (Auth, Char, Inv, Move, MapTransfer, Chat)

client_unity/Assets/PTV/
├── Core/                       # (Đã có: Shared + VFS + Streaming)
├── Network/                    # PtvTcpClient.cs (Online-Only, TLS 1.3 + Mobile Resume)
├── Gameplay/                   # PlayerController, RemotePlayerView, CameraRig, MapPortalTrigger
└── UI/
    ├── Core/                   # UiWindowManager.cs, UiModalStack.cs, DisplaySettingsService.cs
    ├── ViewModels/             # HudViewModel, CharInfoViewModel, InventoryViewModel, SkillViewModel, ChatViewModel
    ├── Views/                  # Mỗi cửa sổ 1 file <= 350 dòng gắn trên Prefab tương ứng
    └── Prefabs/                # LoginScreen.prefab, CharSelect.prefab, BottomDock.prefab, CharInfoDrawer.prefab, InventoryDrawer.prefab, SkillDrawer.prefab, ChatPanel.prefab, MinimapPanel.prefab, SettingsWindow.prefab
```

---

## 3. Cổng Kiểm Thử & Checklist Nghiệm Thu 1:1 Của Mốc 1

### A. Kiểm Thử Tự Động Bắt Buộc (100% PASS)
1. **Core Regression:** `Verify_V2_Cores.ps1` vẫn PASS 100% (17 C++ + 10 Core + 3.000 CCU).
2. **Server Slice 1 Tests:** Đăng ký/Đăng nhập PBKDF2, chống trùng tài khoản/nhân vật, chống double-login, lưu/tải SQLite xuyên restart Server, cộng Stat, kéo-thả lưới `12×6` chống chồng ô/dupe, chuyển map Ricarten ↔ Garden of Freedom, Chat chống spoof/flood.
3. **Unity Slice 1 Tests:** EditMode (Prefab integrity, `0` missing material/shader, `0` orphaned PNG, `0` baked map in `Bootstrap.unity`, `0` script UI >400 dòng) + PlayMode (kết nối Live Server thật, tạo/chọn nhân vật, đi bộ/chạy STM, chuyển map nạp/hủy bundle thật, mở/đóng `C/V/S/M/F10`, đổi độ phân giải).
4. **Build Audit (Windows-First):** Build `PTV_Remastered_v2.exe` đạt `>= 60 FPS`, `0,0000%` Magenta, `0` file rời, **dung lượng gọn không nhân đôi `2×`**, gói `.ptvpak` mã hóa `>= 7,5 bits/B`.

### B. Checklist Nghiệm Thu Thực Tế Của Người Dùng (Mở Song Song Với `Priston Tale Vietnam` Gốc)
- [ ] Mở `PTV_Remastered_v2.exe`, đăng nhập tài khoản thật, tạo nhân vật & tắt/bật lại Server vẫn còn nguyên nhân vật.
- [ ] Vào Ricarten Town thấy đúng sân thảm đỏ-xanh, không lộn mặt, không xuyên thấu, tốc độ khung hình mượt `>= 60 FPS`.
- [ ] Giữ chuột trái chạy, `[R]` đổi Walk/Run, `←/→` xoay camera mượt giống hệt game gốc.
- [ ] Bước qua cổng sang **Garden of Freedom** thấy map mới nạp động, không lag/treo, quay lại Ricarten mượt.
- [ ] Mở lần lượt `[C]` Char Info (đủ 7 kháng), `[V]` Inventory (`12×6` kéo-thả thật), `[S]` Skills (`SkillDBNew` 5 Tier), `[M]` Minimap lớn, Chat 6 tab, `[F10]` đổi độ phân giải & Fullscreen — **đặt cạnh client gốc thấy bố cục, tỷ lệ và cảm giác bấm đạt 1:1**.
- [ ] Mở 2 cửa sổ client cùng kết nối Local Server thấy 2 nhân vật chạy và chat với nhau thời gian thực.
