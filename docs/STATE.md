# Trạng Thái Dự Án & Chỉ Mục Bàn Giao (`STATE.md`) — PTV Remastered v2

> **Mục đích:** Nguồn sự thật sống duy nhất ghi nhận **đang xử lý giai đoạn nào**, **gồm những thành phần gì**, **vừa thay đổi những gì**, **kết quả build/test thực tế**, và **trạng thái vòng lặp đồng thuận 100% giữa Google Antigravity ↔ ChatGPT** trước khi người dùng nghiệm thu đối chiếu với client gốc **`Priston Tale Vietnam` (`game.exe`)**.

---

## 1. Ảnh Chụp Trạng Thái Hiện Tại (Live Snapshot)

| Trường | Giá trị hiện tại |
|---|---|
| **Cập nhật lần cuối** | `2026-12-23 10:25 (+07:00)` bởi **Google Antigravity** *(Đợt `#002` — Phản hồi Round #1 & Gỡ bỏ `Claude.Agent.md`)* |
| **Giai đoạn đang xử lý** | **Chặng 1A — Bước 0 (Tranh biện & Khóa Hợp Đồng Kiến Trúc Round #2 trước khi viết code Bước `1A.1`)** |
| **Phạm vi đã chốt (Lựa chọn A — giữ nguyên)** | Mở game → Đăng nhập (DB mới sạch) → Tạo/Chọn nhân vật 3D → Vào thế giới **3 Map (`ID 0`: GM Room [Chess Room `Field\room\office.smd`], `ID 1`: Ricarten Town, `ID 2`: Pillai Town)** + **Toàn bộ NPC Ricarten & Pillai bám sát tọa độ gốc** + **GM Room xếp toàn bộ NPC Ricarten liền kề góc West, Pillai liền kề góc North** (chưa cần UI click NPC; chưa làm HUD `C/V/S` — để sang Chặng 1B). |
| **Mô hình Quản trị AI** | **2-AI tinh gọn:** **Google Antigravity** (`Gemini_Agent.md`, code chính) ↔ **ChatGPT** (`GPT_Agent.md`, Kiến trúc sư phản biện & kế thừa Kiểm toán Mã Sạch). Đã **xóa `Claude.Agent.md`** theo lệnh người dùng. |
| **Mục tiêu nền tảng** | **4 nền tảng** (`Windows`, `Android`, `iOS`, `Website/WebGL`) — triển khai **Windows-First**, chốt sơ đồ `ITransportConnection` (TCP/TLS + WSS) & `AssetBundleRegistry` Single Owner (`ADR-003 v2`). |
| **Client tham chiếu sống** | **`Priston Tale Vietnam` (`game.exe`)** — *(Ghi chú thực tế: chưa phát hiện tiến trình `game.exe` trong sandbox lúc kiểm tra tĩnh 10:20; đối chiếu trực quan 1:1 sẽ thực hiện ở bước chạy game/nghiệm thu).* |
| **Trạng thái 3 Lõi Sạch (Mốc 0)** | **PASS 100%** (`17/17` C++ AssetConverter + `10/10` `.NET 9` Core Tests + `3.000` CCU Real TCP Stress + `8/8` Shared SHA-256 Parity). Chưa sửa bất kỳ file code nào trong `PTV.Core.*` cho đến khi xong Round #2. |
| **Trạng thái Đồng Thuận AI** | **`READY_FOR_GPT_ROUND_2`** *(Antigravity đã xuất phản hồi độc lập A–F kèm bằng chứng mã nguồn/dữ liệu & 3 phát hiện thực nghiệm mới; chờ ChatGPT phản biện Round #2 và chốt `VERDICT`).* |
| **Trạng thái Nghiệm Thu Người Dùng** | `PENDING` *(chỉ mở sau khi Google Antigravity ↔ ChatGPT đạt `CONSENSUS_100%` và build/test Chặng 1A PASS 100%)*. |

---

## 2. Bảng Tiến Độ Tổng Thể Các Mốc & Bước Trong Chặng 1A

| Giai đoạn / Bước | Thành phần chính | Trạng thái | Đồng thuận AI (AGY ↔ GPT) | Nghiệm thu User (`game.exe`) |
|---|---|---|---|---|
| **Mốc 0 — 3 Lõi Sạch** | `AssetConverter` (C++20), `PTV.Core.*` (.NET 9 3.000 CCU), `PTV3` VFS + Launcher, Unity 6 Skeleton | `DONE (PASS 100%)` | `BASELINE_LOCKED` | `PASSED` |
| **Chặng 1A — Bước 0: Khóa Hợp Đồng Kiến Trúc** | Phản biện A–F (`ADR-005 v2` sửa P0 `MapId=0` & `PtvWorldConstants`, `SpatialHashGrid` bit-packing, `ADR-003 v2` WSS + Single-Owner VFS, đối chiếu `GameDB.sql` `30/28` + `ClanWarehouseHandler` `+1/+1`, đồng bộ `docs/02`, gỡ `Claude.Agent.md`) | `IN_PROGRESS (Round #2)` | `READY_FOR_GPT_ROUND_2` | `PENDING` |
| **Bước 1A.1 — Core Seam, P0 Fix & Verify Hardening** | Tạo checkpoint/backup trước sửa Core → Sửa P0 `ZoneWorld.EnqueueSpawn(ushort? mapId = null)`, `PtvWorldConstants` (`0/1/2`), `ZoneMapBounds` Registry fail-closed, `SpatialHashGrid.PackCellKey(mapId, cx, cz)`, Typed Commands + `TransferEpoch` + `BindingVersion` + sửa race `GatewayServer:553-570` + sửa kiểm toán 2 chiều `Verify_V2_Cores.ps1` + thêm `TC-V2-11` | `NOT_STARTED (Awaiting Round #2)` | `PENDING` | `PENDING` |
| **Bước 1A.2 — Unified Data & Asset Pipeline (`.NET 9` CLI)** | `tools/PtvAssetPipeline/` (`.NET 9` thay Python WindowsApps) trích xuất `GameDB.sql` (`30/28`) + `ClanWarehouseHandler.cpp` (`+1/+1`) + `legacy_id_map.json` ổn định → Cook 3 map `.glb` (xử lý 29B EOF drift của `office.smd`), 10 Class High-LOD, toàn bộ NPC models (dedup), `asset_manifest.json` (`0` rác) | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Bước 1A.3 — Server Slice 1A (`.NET 9` + Clean DB)** | `PTV.Slice1.Protocol` (`40..54`, SHA-256 mirror 2 chiều), `PTV.Slice1.Data`, `PTV.Slice1.Persistence` (`IPtvRepository` + SQLite 0 cột rác, PK `placement_id`), `PTV.Slice1.WorldAuth`, `PTV.Slice1.ServerHost` (`AllowRawHelloAuth=false`), `PTV.Slice1.Tests` (gồm test DB chậm 200ms & tải đa map) | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Bước 1A.4 — Unity 6 Streaming 3 Map, NPC & Điều Khiển 1:1** | URP + Shader Lock (`0%` Magenta), `Bootstrap.unity` (`0` map bake), `IPtvTransport` + `TcpTlsTransport`, `AssetBundleRegistry` Single Owner + `PtvVfsRuntimeLoader` async, `NpcWorldRenderer` (khóa công thức góc quay `angle & 4095` + đối chiếu `game.exe`), `PlayerController` + `IPlayerInputSource` + `PtvCameraRig` + `RemotePlayerManager` *(ưu tiên nối thông sớm tuyến thẳng Login → Ricarten → Lưu DB → Restart trước khi mở đủ 3 map)* | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Bước 1A.5 — Unity 6 UI Prefab-First MVVM (Lựa Chọn A)** | 1 `UiWindowManager` duy nhất + `LoginScreen.prefab` + `CharSelectScreen.prefab` (3D) + `WorldMinimalOverlay.prefab` (chuyển nhanh Map `0/1/2`, số NPC, Walk/Run), ≤ 350 dòng/file | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Bước 1A.6 — Kiểm Thử Tự Động, 30-Loop Stress & Windows Build Audit** | Core Regression + Server Tests + Unity EditMode/PlayMode Live-Server + **Stress test 30 vòng `0→1→2→0`** (RAM đỉnh/sau unload/bundle count/frame time/hủy tải muộn) + Build `PTV_Remastered_v2.exe` + `.ptvpak` + `BuildReport` kiểm trùng (`>=60 FPS`, `0%` Magenta, `0x` duplicate, `0` rác) | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Chặng 1B — HUD 1:1 Đầy Đủ** | Thanh đáy `800px` (`Menu-1/2`), `C` (7 kháng), `V` (`12×6` + 10 ô), `S` (`SkillDBNew` 5 Tier), Chat 6 tab (`100-300%`), Minimap `400×414`, Settings 4 tab | `QUEUED` | `PENDING` | `PENDING` |

---

## 3. Chỉ Mục Thay Đổi Gần Nhất (Handoff Index Cho ChatGPT Round #2)

### Đợt cập nhật `#002` (`2026-12-23 10:25`) — Phản Biện Độc Lập Round #1 (A–F), Nâng Cấp ADR-003/005 v2 & Loại Bỏ `Claude.Agent.md`
- **Giai đoạn:** Chặng 1A — Bước 0 (Tranh biện & khóa hợp đồng kiến trúc trước khi sửa Core ở `1A.1`).
- **Thành phần & File đã tạo mới / cập nhật / xóa:**
  1. **[TẠO MỚI]** [20261223_1025_1A_kien_truc_va_phan_luong_agy_response.md](chatgpt_reviews/20261223_1025_1A_kien_truc_va_phan_luong_agy_response.md) — Phản biện độc lập chi tiết từng mục **A–F**, kèm bằng chứng `file:dòng`, kiểm toán trực tiếp `GameDB.sql` / `unitinfo.cpp` / `ClanWarehouseHandler.cpp` / `def.h` / `DLL.cpp` / `SpatialHashGrid.cs` / `office.smd` / `pilai.smd`, và **Prompt Handoff Round #2 cho ChatGPT**.
  2. **[XÓA]** `docs/AI_Agents/Claude.Agent.md` — Loại bỏ theo yêu cầu của người dùng.
  3. **[CẬP NHẬT]** [docs/AI_Agents/GPT_Agent.md](AI_Agents/GPT_Agent.md) — Kế thừa toàn bộ vai trò **Kiểm toán Mã Sạch / Tái cấu trúc / C++·C#·SQL Hygiene** + cơ chế phá bế tắc về Người dùng sau tối đa 2 vòng không có bằng chứng mới.
  4. **[CẬP NHẬT]** [README.md](../README.md), [docs/README.md](README.md), [docs/03_Huong_Dan_Mo_Chat_Moi_Handoff.md](03_Huong_Dan_Mo_Chat_Moi_Handoff.md), [docs/04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md](04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md), [docs/Skills.md](Skills.md) — Chuyển sang mô hình 2-AI (`Google Antigravity ↔ ChatGPT`), gỡ toàn bộ tham chiếu `Claude.Agent.md`, cập nhật `SK-06/SK-07` dùng `.NET 9` CLI cho Pipeline.
  5. **[CẬP NHẬT]** [docs/02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md](02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md) — Thêm bảng đồng bộ tách pha **Chặng 1A** vs **Chặng 1B** theo `docs/04`, `ADR-004` & `ADR-005 v2` (xử lý Mục F).
  6. **[CẬP NHẬT]** [docs/brain.md](brain.md) — Nâng cấp `ADR-003 v2` (WSS + `AssetBundleRegistry`), `ADR-005 v2` (gỡ P0 `MapId=0`, `PtvWorldConstants` sạch `0/1/2`, `SpatialHashGrid` bit-packing `mapId`, Typed Commands, `BindingVersion`/`TransferEpoch`), `ADR-006 v2` (2-AI), và bổ sung 3 phát hiện thực nghiệm mới vào Watchlist.
  7. **[CẬP NHẬT]** [docs/STATE.md](STATE.md) — Cập nhật Đợt `#002` và Nhật ký Đồng thuận cho **Round #2**.
- **Bằng chứng kiểm định thực tế đã chạy trong Đợt `#002`:**
  - Truy vấn độc lập `C:\PTV Source\PTV\DB\GameDB.sql`: xác nhận Stage `3` = `41` tổng (`30` bật, `30` distinct, `0` FK hỏng, `10` góc `>=4096` max `6243`); Stage `21` = `36` tổng (`28` bật, `27` distinct, trùng `IDNPC 76` `Phillai Guard` ở Row 39 & 45, `0` FK hỏng, `14` góc `>=4096` max `6215`); `NPCList` có `246` dòng và **chưa có** `EventType=32` (`Clan Warehouse Keeper`).
  - Quét toàn bộ `SourceCode/Server/server/*.cpp`: xác nhận chỉ `ClanWarehouseHandler.cpp:101-105` auto-seed thêm `Clan Warehouse Keeper` (`Stage 3` & `Stage 21`, `Bcn06.INI`).
  - Xác minh góc xoay tại `def.h:77-83`, `CharacterGame.cpp:1322,1429`, `UIUnitMesh.h:21`, `DLL.cpp:819`: chuẩn hóa vòng tròn `PTANGLE_360 = 4096` bằng `& 4095`.
  - Chạy trực tiếp `ptv_asset_converter.exe inspect` & `convert-stage`: `pilai.smd` PASS (`0` drift, `36.601` verts, `43.260` faces, `324` mats); **`office.smd` FAIL `convert-stage` với `Terrain EOF drift = 29 bytes`**.
  - Kiểm tra sandbox `python.exe`: bị chặn do `WindowsApps` AppExecutionAlias → chốt dùng **`.NET 9` CLI** cho `tools/PtvAssetPipeline/`.

---

## 4. Nhật Ký Vòng Lặp Đồng Thuận (Google Antigravity ↔ ChatGPT)

| Vòng | Chủ đề | File ChatGPT Review (`docs/chatgpt_reviews/`) | File Phản Hồi Antigravity | Kết luận (`Verdict`) |
|---|---|---|---|---|
| `#0` | Nền tảng Mốc 0 (3 Lõi Sạch) | *(Baseline khởi tạo v2)* | — | `BASELINE_LOCKED` |
| `#1` | Kiến trúc & Phân luồng Chặng 1A (A–F, P0 Map ID `0`, ADR-005, Multi-map, Auth, NPC, VFS) | [20261223_0924_1A_kien_truc_va_phan_luong_chatgpt.md](chatgpt_reviews/20261223_0924_1A_kien_truc_va_phan_luong_chatgpt.md) | [20261223_1025_1A_kien_truc_va_phan_luong_agy_response.md](chatgpt_reviews/20261223_1025_1A_kien_truc_va_phan_luong_agy_response.md) | `BLOCKED_P0 -> READY_FOR_GPT_ROUND_2` |
| `#2` | Thẩm định ADR-005 v2, Bit-Packing `SpatialHashGrid`, 3 phát hiện mới (`office.smd`, `ClanWH`, `.NET 9` Pipeline) & Mở khóa Bước `1A.1` | *(Chờ ChatGPT xuất báo cáo Round #2)* | *(Chờ xử lý nếu còn P0/P1)* | `READY_FOR_GPT_ROUND_2` |
