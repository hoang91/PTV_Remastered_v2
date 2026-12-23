# Danh Mục Kỹ Năng & Quy Trình Dự Án (`Skills.md`) — PTV Remastered v2

> **Mục đích:** Lưu trữ sống toàn bộ **kỹ năng kỹ thuật, công cụ, pipeline, và quy trình kiểm định** đã được xây dựng, sử dụng và tiến hóa qua từng giai đoạn của `PTV_Remastered_v2`, giúp mọi Model AI (Google Antigravity, ChatGPT) tái sử dụng chính xác và không lặp lại sai lầm cũ.

---

## 1. Kỹ Năng Đã Kiểm Chứng & Đang Hoạt Động (Verified — Mốc 0)

### SK-01: Chuyển Đổi Định Dạng Nhị Phân PTV Cổ Điển Sang glTF 2.0 (C++20 x64)
- **Đường dẫn:** [tools/AssetConverter/](../tools/AssetConverter/build.bat) (`ptv_asset_converter.exe`)
- **Năng lực:** Giải mã chính xác 0-byte drift `.smd` (Stage + Model, Ver 0.62 & 0.66), `.smb` (Skeleton), `.inx` (V1 67.084B & V2 95.268B), ảnh mã hóa `'A8'` BMP & `'G8'` TGA → `.glb` visual + `_collision.glb`.
- **Bất biến đã khóa:**
  - Tỷ lệ `25 PT = 1m` (`PtToWorldMeters(x,y,z) = (-x/25, y/25, -z/25)`).
  - `D3DCULL_CW` giữ nguyên winding `(0, 1, 2)` sau lật trục Z (`upwardFloorRatio >= 0.70`).
  - `ZWrite` / `alphaMode`: chỉ dùng `"BLEND"` cho nước/lamp/additive/translucent; vật liệu đặc xuất `"OPAQUE"`, lá cây/lan can xuất `"MASK"`.
  - Float accessor xuất `std::setprecision(9)` chống lệch bounds ở tọa độ lớn.
- **Lệnh kiểm định:** `& "C:\PTV_Remastered_v2\tools\AssetConverter\build.bat"` + `ptv_converter_tests.exe` (`17/17 PASS`).

### SK-02: Vận Hành & Kiểm Thử Lõi Mạng + Spatial AOI High-CCU (.NET 9)
- **Đường dẫn:** [server_dotnet/PTV.Core.sln](../server_dotnet/PTV.Core.sln) (`Shared`, `Zone`, `Gateway`, `LoadBot`, `Tests`)
- **Năng lực:**
  - Simulation cố định `20 Hz`, `SpatialHashGrid` `O(1)` không cấp phát GC ở trạng thái ổn định, Max-Heap Top-K (`MaxVisiblePeers = 40`), Hysteresis `0.72×`, Cold-Start Budget `320`, Movement/Bounds Anti-Cheat.
  - Async TCP + TLS 1.3 (`SslStream`), Per-IP Sliding-Window Rate Limit, `TokenBucketLimiter`, Slowloris/SendStall Watchdog, Mobile Session Resume + persistent `PacketReplayGuard`.
  - Mở rộng sạch qua 3 cổng plugin: `PacketCodec.ExtensionOpcodeValidator` (`opcodes >= 40`), `IGatewayPacketHandler`, `IZoneGameplayModule`.
- **Năng lực kiểm chứng đã đạt:** `3.000` bot TCP thật (`TickAvg = 13,01ms`, `TickP99 = 26,53ms`, `PeakRAM = 228,17MB`, `0` drop/leak).

### SK-03: Mã Hóa VFS `PTV3` AES-256-CBC + HMAC-SHA256 & Differential Patching
- **Đường dẫn:** [PTV.Core.VfsPacker](../server_dotnet/src/PTV.Core.VfsPacker/Program.cs), [PTV.Core.Launcher](../server_dotnet/src/PTV.Core.Launcher/DifferentialPatchEngine.cs), [PtvVfsRuntimeLoader.cs](../client_unity/Assets/PTV/Core/Vfs/PtvVfsRuntimeLoader.cs)
- **Năng lực:** Đóng gói `.bundle` → `.ptvpak`, kiểm toán chống ripper (9 chữ ký cấm + entropy `>= 7,5 bits/B`), ký số `cdn_manifest.json`, xoay vòng khóa (`PtvVfsKeyRing`), giải mã trực tiếp vào RAM Unity (`AssetBundle.LoadFromMemoryAsync`, trần 256 MB, không xả file thô ra đĩa).

### SK-04: Kiểm Định 1 Chạm & Bảo Toàn Đồng Bộ SHA-256 Server ↔ Unity
- **Đường dẫn:** [scripts/Verify_V2_Cores.ps1](../scripts/Verify_V2_Cores.ps1)
- **Năng lực:** Build & test tự động cả 3 Lõi + kiểm tra khớp SHA-256 từng file `.cs` giữa `server_dotnet/src/PTV.Core.Shared` và `client_unity/Assets/PTV/Core/Shared` + kiểm toán rác PNG.
- **Lưu ý shell Windows:** Luôn chạy trên **Windows PowerShell 5.1** (dùng `;` và `$LASTEXITCODE`, tuyệt đối không dùng `&&`/`||`).

### SK-05: Quy Trình Phối Hợp & Đồng Thuận 2-AI (Google Antigravity ↔ ChatGPT)
- **Đường dẫn:** [AI_Agents/Gemini_Agent.md](AI_Agents/Gemini_Agent.md), [AI_Agents/GPT_Agent.md](AI_Agents/GPT_Agent.md), [chatgpt_reviews/README.md](chatgpt_reviews/README.md)
- **Năng lực:** Tách rạch ròi quyền ghi (Antigravity code chính; ChatGPT kiêm Kiến trúc sư phản biện & Kiểm toán mã sạch, chỉ đọc toàn dự án & xuất phản biện vào `docs/chatgpt_reviews/`), cập nhật chỉ mục tại [STATE.md](STATE.md) sau mỗi đợt code, tranh biện có bằng chứng cho tới `CONSENSUS_100%` (tối đa 2 vòng không có bằng chứng mới thì chuyển Người dùng quyết định).

---

## 2. Kỹ Năng Sẽ Phát Triển & Tích Lũy Ở Chặng 1A (In Progress / Planned)

| Mã Skill | Tên kỹ năng | Phạm vi phát triển | Trạng thái |
|---|---|---|---|
| **SK-06** | **Source Archaeology & Legacy→v2 Clean DB Importer (`.NET 9` CLI)** | Viết bằng `.NET 9` (tránh lỗi WindowsApps Python sandbox), đọc chỉ-đọc `GameDB.sql` (`MapNPC`, `NPCList`) + `ClanWarehouseHandler.cpp` + `MapGame.cpp` để ánh xạ sang **Hệ ID mới sạch (`Map 0/1/2`, `NpcDefId`, `ClassId`, `ElementId`)** ổn định qua tái nhập (`legacy_id_map.json`) và seed DB mới 0 cột rác. | `PLANNED (Bước 1A.2)` |
| **SK-07** | **Unified Zero-Orphan Asset Cooker (`asset_manifest.json`)** | 1 CLI duy nhất cook 3 map `.glb` (xử lý sạch 29B EOF drift của `office.smd`), 10 Class High-LOD, toàn bộ NPC models (dedup giữa 3 map) + kiểm toán 2 chiều `0` file mồ côi & `BuildReport` `0×` trùng lặp. | `PLANNED (Bước 1A.2)` |
| **SK-08** | **Clean Relational Persistence (`IPtvRepository` SQLite→PG)** | Migration versioned, WAL + Foreign Keys ON, PBKDF2-SHA256 100k rounds, schema sạch không cột rác. | `PLANNED (Bước 1A.3)` |
| **SK-09** | **Cross-Platform Transport Abstraction (`IPtvTransport`)** | Tách tầng truyền tải Client để chạy `TCP/TLS 1.3` trên Windows/Mobile và cắm được `WebSocket (WSS)` cho Website/WebGL mà không sửa Protocol/Gameplay/UI. | `PLANNED (Bước 1A.4)` |
| **SK-10** | **Unity 6 URP Zero-Magenta & On-Demand Map Streaming** | Khóa URP + glTFast `AlwaysIncludedShaders`, `Bootstrap.unity` 0 baked map, giải mã `.ptvpak` vào RAM, `Unload(true)` hoàn toàn map cũ khi chuyển `0 ↔ 1 ↔ 2`. | `PLANNED (Bước 1A.4)` |
| **SK-11** | **Prefab-First MVVM UI Architecture (≤ 350 dòng/file)** | 1 `UiWindowManager` duy nhất, dựng `.prefab` thật qua Editor builder, tách `ViewModel` thuần C# dùng chung cho PC / Mobile / Web. | `PLANNED (Bước 1A.5)` |
| **SK-12** | **Live 1:1 Parity Verification vs `Priston Tale Vietnam` (`game.exe`)** | Quy trình đối chiếu trực quan từng bản đồ, tọa độ/góc quay NPC, chiều cao sàn, cảm giác camera/hold-LMB trực tiếp cạnh client `game.exe` đang chạy. | `ACTIVE_PROCESS` |

---

## 3. Lịch Sử Tiến Hóa Kỹ Năng (Changelog)
- **`2026-12-23`:** Khởi tạo `Skills.md` với 5 kỹ năng đã kiểm chứng từ Mốc 0 (`SK-01`..`SK-05`) và lộ trình 7 kỹ năng trọng tâm cho Chặng 1A (`SK-06`..`SK-12`).
