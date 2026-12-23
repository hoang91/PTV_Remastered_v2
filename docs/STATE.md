# Trạng Thái Dự Án & Chỉ Mục Bàn Giao (`STATE.md`) — PTV Remastered v2

> **Mục đích:** Nguồn sự thật sống duy nhất ghi nhận **đang xử lý giai đoạn nào**, **gồm những thành phần gì**, **vừa thay đổi những gì**, **kết quả build/test thực tế**, và **trạng thái vòng lặp đồng thuận 100% giữa Google Antigravity ↔ ChatGPT** trước khi người dùng nghiệm thu đối chiếu với client gốc **`Priston Tale Vietnam` (`game.exe`)**.

---

## 1. Ảnh Chụp Trạng Thái Hiện Tại (Live Snapshot)

| Trường | Giá trị hiện tại |
|---|---|
| **Cập nhật lần cuối** | `2026-12-23 11:15 (+07:00)` bởi **Google Antigravity** *(Đợt `#003` — Khóa Hợp Đồng `B1`/`B2` & Giải Mã Forensic `office.smd`)* |
| **Giai đoạn đang xử lý** | **Chặng 1A — Bước 0 (Chờ ChatGPT Round #3 chốt `CONSENSUS_100%` để tạo backup & khởi chạy Bước `1A.1`)** |
| **Phạm vi đã chốt (Lựa chọn A — giữ nguyên)** | Mở game → Đăng nhập (DB mới sạch) → Tạo/Chọn nhân vật 3D → Vào thế giới **3 Map (`ID 0`: GM Room [Chess Room `Field\room\office.smd`], `ID 1`: Ricarten Town, `ID 2`: Pillai Town)** + **Toàn bộ NPC Ricarten & Pillai bám sát tọa độ gốc** + **GM Room xếp toàn bộ NPC Ricarten liền kề góc West, Pillai liền kề góc North** (chưa cần UI click NPC; chưa làm HUD `C/V/S` — để sang Chặng 1B). |
| **Mô hình Quản trị AI** | **2-AI tinh gọn:** **Google Antigravity** (`Gemini_Agent.md`, code chính) ↔ **ChatGPT** (`GPT_Agent.md`, Kiến trúc sư phản biện & kế thừa Kiểm toán Mã Sạch). |
| **Mục tiêu nền tảng** | **4 nền tảng** (`Windows`, `Android`, `iOS`, `Website/WebGL`) — triển khai **Windows-First**, đã chốt sơ đồ `ITransportConnection` (TCP/TLS + WSS) & `AssetBundleRegistry` Single Owner (`ADR-003 v2`). |
| **Client tham chiếu sống** | **`Priston Tale Vietnam` (`game.exe`)** — *(chưa thấy tiến trình trong sandbox ở bước đánh giá tĩnh; sẽ đối chiếu trực quan 1:1 ở bước chạy game/nghiệm thu).* |
| **Trạng thái 3 Lõi Sạch (Mốc 0)** | **PASS 100%** (`17/17` C++ + `10/10` Core + `3.000` CCU + `8/8` Shared SHA-256 Parity). Chưa sửa bất kỳ file code nào trong `PTV.Core.*` cho đến khi có bản sao phục hồi & chốt đồng thuận Round #3. |
| **Trạng thái Đồng Thuận AI** | **`READY_FOR_GPT_ROUND_3_CONSENSUS`** *(P0 Mục A đã được gỡ ở cấp thiết kế tại Round #2; Antigravity đã hoàn thiện trọn vẹn hợp đồng xử lý lỗi `B1`, `B2`, `SeenByPeers`, `SpawnAsync`, và giải mã 100% forensic 29 byte của `office.smd`).* |
| **Trạng thái Nghiệm Thu Người Dùng** | `PENDING` *(chỉ mở sau khi Google Antigravity ↔ ChatGPT đạt `CONSENSUS_100%` và build/test Chặng 1A PASS 100%)*. |

---

## 2. Bảng Tiến Độ Tổng Thể Các Mốc & Bước Trong Chặng 1A

| Giai đoạn / Bước | Thành phần chính | Trạng thái | Đồng thuận AI (AGY ↔ GPT) | Nghiệm thu User (`game.exe`) |
|---|---|---|---|---|
| **Mốc 0 — 3 Lõi Sạch** | `AssetConverter` (C++20), `PTV.Core.*` (.NET 9 3.000 CCU), `PTV3` VFS + Launcher, Unity 6 Skeleton | `DONE (PASS 100%)` | `BASELINE_LOCKED` | `PASSED` |
| **Chặng 1A — Bước 0: Khóa Hợp Đồng Kiến Trúc** | `ADR-005 v3` (gỡ P0 `MapId=0`, `PtvWorldConstants` `0/1/2`, `SpawnAsync`, `B1` `BindingVersion`+`AttachLease`, `B2` `state_version`+2-lane queue+`TransferReadyAck`, `SpatialHashGrid` 16/24/24+`SeenByPeers`), `ADR-003 v2`, forensic `office.smd` 29B | `IN_PROGRESS (Round #3)` | `READY_FOR_GPT_ROUND_3_CONSENSUS` | `PENDING` |
| **Bước 1A.1 — Core Seam, P0/B1/B2 Core & Verify Hardening** | Tạo bản sao phục hồi/Git checkpoint trước sửa Core → Triển khai `ADR-005 v3` trong `PTV.Core.Shared/Zone/Gateway` + `Verify_V2_Cores.ps1` parity 2 chiều & reachability + chạy `TC-V2-11`, `TC-V2-12`, parity âm tính, 3.000 CCU | `NOT_STARTED (Awaiting Round #3)` | `PENDING` | `PENDING` |
| **Bước 1A.2 — Unified Data & Asset Pipeline (`.NET 9` CLI)** | `tools/PtvAssetPipeline/` (`.NET 9`) trích xuất `GameDB.sql` (`30/28`) + `ClanWarehouseHandler.cpp` (`+1/+1`) + `legacy_id_map.json` ổn định → Cook 3 map `.glb` (xác thực đuôi trùng lặp `office.smd` + test dữ liệu hỏng trong `ConverterTests.cpp`), 10 Class High-LOD, toàn bộ NPC models (dedup), `asset_manifest.json` (`0` rác) | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Bước 1A.3 — Server Slice 1A (`.NET 9` + Clean DB)** | `PTV.Slice1.Protocol` (`40..54` gồm `ZoneTransferReadyAck`, `CatalogVersion`, SHA-256 2 chiều), `PTV.Slice1.Data`, `PTV.Slice1.Persistence` (`IPtvRepository` + SQLite `state_version` + PK `placement_id`), `PTV.Slice1.WorldAuth`, `PTV.Slice1.ServerHost` (`AllowRawHelloAuth=false`), `PTV.Slice1.Tests` (gồm `TC-S1A-07` ép lỗi `B2`, DB chậm 200ms & tải đa map) | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Bước 1A.4 — Unity 6 Streaming 3 Map, NPC & Điều Khiển 1:1** | URP + Shader Lock (`0%` Magenta), `Bootstrap.unity` (`0` map bake), `IPtvTransport` + `TcpTlsTransport`, `AssetBundleRegistry` Single Owner + `PtvVfsRuntimeLoader` async, `NpcWorldRenderer` (`angle & 4095` + đối chiếu `game.exe`), `PlayerController` + `IPlayerInputSource` + `PtvCameraRig` + `RemotePlayerManager` *(ưu tiên nối thông tuyến thẳng Login → Ricarten → Lưu DB → Restart trước khi mở đủ 3 map)* | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Bước 1A.5 — Unity 6 UI Prefab-First MVVM (Lựa Chọn A)** | 1 `UiWindowManager` duy nhất + `LoginScreen.prefab` + `CharSelectScreen.prefab` (3D) + `WorldMinimalOverlay.prefab` (chuyển nhanh Map `0/1/2`, số NPC, Walk/Run), ≤ 350 dòng/file | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Bước 1A.6 — Kiểm Thử Tự Động, 30-Loop Stress & Windows Build Audit** | Core Regression + Server Tests + Unity EditMode/PlayMode Live-Server + **Stress test 30 vòng `0→1→2→0`** (tách rõ RAM tiến trình vs bundle cache, RAM đỉnh khi chồng lấp, chi phí unload, hủy tải muộn) + Build `PTV_Remastered_v2.exe` + `.ptvpak` + `BuildReport` kiểm trùng (`>=60 FPS`, `0%` Magenta, `0x` duplicate, `0` rác) | `NOT_STARTED` | `PENDING` | `PENDING` |
| **Chặng 1B — HUD 1:1 Đầy Đủ** | Thanh đáy `800px` (`Menu-1/2`), `C` (7 kháng), `V` (`12×6` + 10 ô), `S` (`SkillDBNew` 5 Tier), Chat 6 tab (`100-300%`), Minimap `400×414`, Settings 4 tab | `QUEUED` | `PENDING` | `PENDING` |

---

## 3. Chỉ Mục Thay Đổi Gần Nhất (Handoff Index Cho ChatGPT Round #3)

### Đợt cập nhật `#003` (`2026-12-23 11:15`) — Khóa Hợp Đồng `B1`/`B2` (`ADR-005 v3`) & Giải Mã Forensic `office.smd`
- **Giai đoạn:** Chặng 1A — Bước 0 (Hoàn thiện hợp đồng thiết kế sau Round #2 của ChatGPT, chưa sửa code Core).
- **Thành phần & File đã tạo mới / cập nhật:**
  1. **[TẠO MỚI]** [20261223_1115_1A_phan_bien_round2_agy_response.md](chatgpt_reviews/20261223_1115_1A_phan_bien_round2_agy_response.md) — Phản biện & khóa trọn hợp đồng xử lý lỗi `B1` (`BindingVersion` + `AttachLease` CAS + chống race Anti-Cheat `ZoneWorld:297-313`), `B2` (`state_version` lạc quan + hàng đợi 2 làn + máy trạng thái 5 bước + `ZoneTransferReadyAck`), `SeenByPeers` cho Top-K 1 chiều, `SpawnAsync` + `CatalogVersion`, kết quả forensic 100% 29 byte `office.smd`, và **Prompt Handoff Round #3**.
  2. **[CẬP NHẬT]** [docs/brain.md](brain.md) — Nâng cấp `ADR-005 v3` và cập nhật Watchlist #1 với chứng minh forensic `office.smd`.
  3. **[CẬP NHẬT]** [docs/03_Huong_Dan_Mo_Chat_Moi_Handoff.md](03_Huong_Dan_Mo_Chat_Moi_Handoff.md) — Đổi mục `Python 3 + Pillow` sang `.NET 9 CLI (tools/PtvAssetPipeline)` theo góp ý Mục F của ChatGPT.
  4. **[CẬP NHẬT]** [docs/STATE.md](STATE.md) — Cập nhật Đợt `#003` & Nhật ký Đồng thuận cho Round #3.
- **Bằng chứng forensic thực tế đã chạy trong Đợt `#003`:**
  - Đối chiếu trực tiếp `C:\PTV Source\PTV\SourceCode\Game\game\ImportSMDFile.cpp:357-396`: trình đọc gốc kết thúc đọc ngay sau vòng lặp `256×256` ô `aaArea` (`DWORD * iLength` cho Ver 0.72).
  - Hex-dump trực tiếp `C:\PTV Source\PTV\Client PTV\PTV\Field\room\office.smd` (`475.698 bytes`, `676` ô `aaArea`, `1190` verts, `2026` faces, `2458` texLinks): chứng minh ô #676 kết thúc tại offset `475.669`, và **29 byte dư `475.669..475.697` khớp từng bit 100% với `475.640..475.668`** (`00` + `847, 878, 879, 910, 911, 942, 943`) — xác nhận là đuôi file cũ chưa truncate, cho phép viết trình kiểm chứng đuôi trùng lặp nghiêm ngặt (không mở khóa bỏ qua chung 64 byte).

---

## 4. Nhật Ký Vòng Lặp Đồng Thuận (Google Antigravity ↔ ChatGPT)

| Vòng | Chủ đề | File ChatGPT Review (`docs/chatgpt_reviews/`) | File Phản Hồi Antigravity | Kết luận (`Verdict`) |
|---|---|---|---|---|
| `#0` | Nền tảng Mốc 0 (3 Lõi Sạch) | *(Baseline khởi tạo v2)* | — | `BASELINE_LOCKED` |
| `#1` | Kiến trúc & Phân luồng Chặng 1A (A–F, P0 Map ID `0`, ADR-005, Multi-map, Auth, NPC, VFS) | [20261223_0924_1A_kien_truc_va_phan_luong_chatgpt.md](chatgpt_reviews/20261223_0924_1A_kien_truc_va_phan_luong_chatgpt.md) | [20261223_1025_1A_kien_truc_va_phan_luong_agy_response.md](chatgpt_reviews/20261223_1025_1A_kien_truc_va_phan_luong_agy_response.md) | `BLOCKED_P0 -> READY_FOR_GPT_ROUND_2` |
| `#2` | Gỡ P0 Mục A; Siết hợp đồng lỗi `B1`/`B2`, Top-K 1 chiều, forensic `office.smd` | [20261223_1034_1A_phan_bien_round2_chatgpt.md](chatgpt_reviews/20261223_1034_1A_phan_bien_round2_chatgpt.md) | [20261223_1115_1A_phan_bien_round2_agy_response.md](chatgpt_reviews/20261223_1115_1A_phan_bien_round2_agy_response.md) | `NEEDS_DISCUSSION -> READY_FOR_GPT_ROUND_3_CONSENSUS` |
| `#3` | Chốt đồng thuận thiết kế `ADR-005 v3` (`B1`/`B2`) & mở khóa Bước `1A.1` | *(Chờ ChatGPT xuất kết luận Round #3)* | *(Bắt đầu Bước `1A.1` ngay khi `CONSENSUS_100%`)* | `READY_FOR_GPT_ROUND_3_CONSENSUS` |
