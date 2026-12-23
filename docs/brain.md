# Bộ Nhớ Kiến Trúc & Tri Thức Sống (`brain.md`) — PTV Remastered v2

> **Mục đích:** Lưu giữ **TẠI SAO** các quyết định kiến trúc (ADR) được đưa ra, các **bất biến toán học/đồ họa/dữ liệu**, các **bẫy kỹ thuật đã từng gặp ở v1 và phát hiện thực nghiệm ở v2**, và **kết luận đồng thuận giữa Google Antigravity ↔ ChatGPT** — để mọi phiên làm việc mới không bao giờ mất trí nhớ tổ chức hay lặp lại tranh luận cũ.

---

## 1. Chân Lý Nền Tảng (Core Mental Model)

1. **`C:\PTV Source\PTV` + Client đang chạy `Priston Tale Vietnam` (`game.exe`) = Nguồn Chân Lý Tham Chiếu (Read-Only Reference Truth):**
   - Dùng để xác thực cảm giác 1:1, hình học, vị trí/góc quay NPC, bản đồ, quy tắc gameplay.
   - **KHÔNG** dùng để copy nguyên xi cấu trúc code chắp vá, bảng SQL cũ đầy cột vô nghĩa hay hệ ID lộn xộn 20 năm tuổi.
2. **Đích đến của `PTV_Remastered_v2` = Nền Tảng Đa Đích Sạch (`Windows`, `Android`, `iOS`, `Website/WebGL`):**
   - Mã nguồn sạch, mô-đun, không monolith.
   - Database mới sạch, chuẩn hóa quan hệ, 0 cột rác.
   - Hệ ID mới sạch cho toàn bộ thực thể (Map, NPC, Item, Class, Skill, Element); mọi bảng quy đổi từ ID cũ chỉ tồn tại trong Importer (`tools/PtvAssetPipeline/`) và bất biến qua các lần tái nhập (`legacy_id_map.json`).
3. **Kỷ luật Windows-First + Depth-First 1:1 Gate:**
   - Hoàn thiện & kiểm chứng trên Windows trước, đặt cạnh `game.exe` nghiệm thu đạt 1:1 từng chặng nhỏ rồi mới mở chặng tiếp theo; vẫn giữ kiến trúc sạch sẵn sàng xuất Mobile & WebGL về sau.

---

## 2. Nhật Ký Quyết Định Kiến Trúc (Architecture Decision Records — ADR)

### ADR-001: Khởi Tạo Sạch v2 Chỉ Cấy 3 Lõi Đã Kiểm Chứng (Mốc 0)
- **Bối cảnh:** Bản v1 (`C:\PTV_Remastered`) phát triển theo chiều rộng (breadth-first) dẫn tới 6 nợ kỹ thuật chí mạng: nhân đôi `2×` tài nguyên (`1.059 MB`), `60` PNG mồ côi, `Library` `26,1 GB`, `~6.800` dòng C# dựng UI tọa độ cứng, `1.362` dòng `PtvOfflinePlayerState` nhân đôi logic Server, và `Dictionary<>` giả DB.
- **Quyết định:** Dựng `C:\PTV_Remastered_v2` mới hoàn toàn, chỉ giữ **3 Lõi Sạch** (`AssetConverter` C++20, `.NET 9` High-CCU Network/AOI, `PTV3` VFS + Launcher) và khóa **6 Luật Sắt Kiến Trúc**.
- **Trạng thái:** `ACCEPTED & VERIFIED (PASS 100%)`.

### ADR-002: Tái Cấu Trúc Toàn Bộ Database Mới Sạch & Hệ ID Mới Sạch
- **Bối cảnh:** DB gốc (`GameDB.sql` 25.000 dòng, `UserDB`, `SkillDBNew.sql`) mang nhiều bảng rỗng (`AchievementList`, `ActionFieldSettings`), cột thừa/legacy (`ID2`, cờ ASM cũ, `Organic` thay vì `Soul`), và hệ ID rời rạc (`Ricarten=3`, `Pillai=21`, `ChessRoom=16`).
- **Quyết định:** Tại mỗi chặng, **đọc DB gốc là bước trích xuất cần thiết**, nhưng **xây dựng DB mới sạch + hệ ID mới sạch là mục tiêu bắt buộc**. Tách riêng bảng ánh xạ `legacy_id -> v2_id` (`legacy_id_map.json`) trong Importer để runtime & DB mới hoàn toàn sạch, ID đã cấp bất biến qua tái nhập (không dồn số sau khi tắt/xóa). Bảng `map_npcs` dùng khóa riêng `placement_id` (KHÔNG đặt `UNIQUE(map_id, npc_def_id)` vì thực tế Pillai có 2 `Phillai Guard` trùng `IDNPC = 76`).
- **Trạng thái:** `ACCEPTED (OPERATING TRUTH)`.

### ADR-003 (v2): Kiến Trúc 4 Nền Tảng — `ITransportConnection` (TCP/TLS + WSS) & `AssetBundleRegistry` Single Owner
- **Bối cảnh:** Dự án hướng tới `Windows`, `Android`, `iOS` và `Website (WebGL)`. Trình duyệt WebGL không hỗ trợ raw TCP socket, chạy single-threaded event loop và bị giới hạn RAM WASM; đồng thời `PtvVfsRuntimeLoader.cs:46` đang đọc `File.ReadAllBytes` đồng bộ gây nguy cơ spike RAM `~3×`.
- **Quyết định nâng cấp sau phản biện Round #1:**
  - **Server Gateway:** Tách `ITransportConnection` khỏi khung framing `[2B Len][2B Op][Payload]` + `TokenBucket` + `IGatewayPacketHandler`. Chặng 1A chạy `TcpTlsTransportConnection`; Mốc 4 gắn `WebSocketTransportListener (WSS)` vào **chung 1 `GatewayServer` & `ZoneWorld`** không nhân đôi nghiệp vụ.
  - **Client Transport & Input:** Tách `IPtvTransport` (`PollInbound` trên MainThread tương thích WebGL không cần thread nền) và `IPlayerInputSource` (tách chuột/phím PC khỏi cảm ứng Mobile).
  - **Vòng đời Tài nguyên (`AssetBundleRegistry` Single Owner):** Tách nguồn byte bất đồng bộ (`IByteSource`), giải phóng ngay mảng `encrypted` & `plainBundleBytes`, áp ngân sách tổng RAM (`TotalActiveBundleBytes`), tách *Shared Persistent Bundles* (`chars_10`, `npcs_towns`, `ui_1a`, `audio_1a` — RefCount ≥ 1, không unload khi đổi map) với *Exclusive Active-Map Bundle* (tối đa 1 map sống, gắn `uint transferEpoch` hủy kết quả tải muộn, `Unload(true)` map cũ). Kiểm định bằng stress test **30 vòng `0→1→2→0`** ở Bước `1A.6`.
- **Trạng thái:** `UPDATED IN ROUND #1 -> AWAITING GPT ROUND #2`.

### ADR-004: Khóa Phạm Vi Chặng 1A — Lựa Chọn A (3 Map ID `0/1/2` + Toàn Bộ NPC)
- **Quyết định đã chốt bởi Người dùng:**
  - Luồng đầy đủ: Open Game → Đăng nhập (DB mới sạch) → Tạo/Chọn nhân vật 3D → Tiến vào thế giới.
  - Chỉ load đúng **3 Map cơ bản (hệ ID mới v2)**:
    - **`Map ID = 0`: GM Room** — dùng địa hình gốc **Chess Room** (`Field\room\office.smd`, legacy `16`). Góc trái (**West**): toàn bộ NPC của Map `1` (Ricarten) đặt liền kề nhau; góc trên (**North**): toàn bộ NPC của Map `2` (Pillai) đặt liền kề nhau *(không import 46 NPC cũ của Stage 16)*.
    - **`Map ID = 1`: Ricarten Town** (`Field\Ricarten\village-2.smd`, legacy `3`) — toàn bộ NPC bám sát vị trí & góc quay thực tế của client gốc.
    - **`Map ID = 2`: Pillai Town** (`Field\forever-fall\pilai.smd`, legacy `21`) — toàn bộ NPC bám sát vị trí & góc quay thực tế của client gốc.
  - Chưa cần hiển thị UI khi click vào từng NPC; đẩy cụm HUD đáy `800px` + `C/V/S` + Chat + Settings sang **Chặng 1B**.
- **Trạng thái:** `ACCEPTED BY USER`.

### ADR-005 (v2): Hợp Đồng Core Multi-Map, Loại Bỏ Legacy ID `3`, Bit-Packing `SpatialHashGrid` & Typed Commands
- **Phát hiện thực tế (ChatGPT Round #1 + Kiểm toán bổ sung của Antigravity):**
  1. `ZoneWorld.cs:168-170` dùng `mapId == 0 ? _config.MapId : mapId` — **lỗi P0** làm `MapId = 0` (GM Room) bị nuốt thành Ricarten!
  2. `PtvWorldConstants.cs:17` đang chứa hằng legacy `MapIdRicartenTown = 3`, lan sang `ZoneConfig.cs:10`, `PlayerEntity.cs:18`, `ZoneWorld.cs:371,491`.
  3. `SpatialHashGrid.cs:43-46` không chứa `mapId` trong `PackCellKey`, gây ra **bug ẩn** tại `ZoneWorld.cs:583` (`isCrowded` đếm lẫn người chơi từ map khác trùng tọa độ cục bộ `(0,0)`!).
  4. `GatewayServer.cs:553-570` có race khi `AttachSessionAsync` thất bại sau khi đã đổi `record.CurrentSessionId` & đóng `oldSock`.
- **Quyết định nâng cấp (`ADR-005 v2`):**
  1. **Chấp nhận sửa có kiểm soát `PTV.Core.Shared/World/PtvWorldConstants.cs`** (giữ nguyên 100% binary wire format, đồng bộ SHA-256 2 chiều với Unity): đặt hệ Map ID mới sạch `MapIdGmRoom = 0`, `MapIdRicartenTown = 1`, `MapIdPillaiTown = 2`.
  2. **`ZoneWorld.EnqueueSpawn` dùng `ushort? mapId = null`** (cộng overload tường minh), bỏ hoàn toàn sentinel `0`.
  3. **`ZoneConfig` dùng `ZoneMapBounds` Registry fail-closed:** map lạ không tồn tại trong Registry bị **từ chối tường minh**, không fallback im lặng về Ricarten.
  4. **`SpatialHashGrid.PackCellKey(ushort mapId, int cx, int cz)`:** đóng gói `((long)mapId << 48) | ((long)(uint)(cx & 0xFFFFFF) << 24) | (uint)(cz & 0xFFFFFF)` — 1 lưới duy nhất, 0 chi phí quản lý đa lưới, cô lập `O(1)` 100% giữa các map, diệt bug `CrowdThreshold`!
  5. **Typed Commands có trần hàng đợi (`MaxPendingCommands`):** bỏ `EnqueueZoneAction(Action<...>)` tùy ý; tuyệt đối không chạy DB/network I/O trong `OnStepTick`; `TransferMap` thu hồi `VisiblePeers` **2 chiều** nguyên tử trong 1 tick + tăng `uint TransferEpoch`; kiểm tra `listener.CurrentMapId == actor.CurrentMapId` trong `BroadcastPendingActions` & `DespawnEntityInternal`.
  6. **`GatewayServer` Session Ownership:** `AllowRawHelloAuth` (ép `false` trên `ServerHost`), `long BindingVersion`, sửa race `AttachSessionAsync` tại L553-570, phân tách 3 sự kiện `TransportDisconnected` / `LogoutToCharSelect` / `SessionTerminated`, thứ tự chuyển map `LockMove → Commit DB → Atomic Zone Transfer → TransferAck`.
- **Trạng thái:** `UPDATED IN ROUND #1 -> AWAITING GPT ROUND #2`.

### ADR-006 (v2): Quản Trị 2-AI (`Google Antigravity ↔ ChatGPT`) & Tham Chiếu Trực Tiếp `game.exe`
- **Cập nhật theo lệnh người dùng (`2026-12-23`):** **Loại bỏ `Claude.Agent.md`** khỏi dự án; chuyển sang mô hình **2-AI tinh gọn**:
  - **Google Antigravity (`Gemini_Agent.md`):** Agent phát triển & code chính; sau mỗi đợt code phải cập nhật chỉ mục tại [STATE.md](STATE.md).
  - **ChatGPT (`GPT_Agent.md`):** Kiến trúc sư phản biện độc lập **kiêm nhiệm Kiểm toán Mã Sạch / Tái cấu trúc / C++·C#·SQL Hygiene**; chỉ đọc toàn repo và xuất báo cáo `.md` vào `docs/chatgpt_reviews/`.
  - **Vòng lặp đồng thuận & Phá bế tắc:** Hai bên phản biện có dẫn chứng cho đến khi đạt **`CONSENSUS_100%`**; nếu sau **2 vòng không có bằng chứng mới** thì tổng hợp 2 phương án lên **Người dùng quyết định**. Bước cuối cùng luôn là Người dùng nghiệm thu trực tiếp đối chiếu với client gốc **`Priston Tale Vietnam` (`game.exe`)**.
- **Trạng thái:** `ACCEPTED BY USER`.

---

## 3. Bẫy Kỹ Thuật & Phát Hiện Thực Nghiệm (Watchlist Cho Mọi Agent)

1. **`office.smd` (Chess Room — Map `0`) có `29 bytes` EOF drift:** Đã chạy thử `ptv_asset_converter.exe convert-stage`: `pilai.smd` đạt `0-byte drift`, nhưng `office.smd` báo `[FAIL] Terrain EOF drift = 29 bytes` (vì `convert-stage` dùng `strictZeroDrift = true` trong khi `batch-cook-stages` dùng `false`). Phải kiểm tra 29 byte cuối của `office.smd` và xử lý an toàn ở Bước `1A.2` mà vẫn giữ `17/17` test C++ PASS.
2. **Dữ liệu NPC thực tế `30/28` (dump `GameDB.sql`) vs `31/29` (live server `ClanWarehouseHandler.cpp`):**
   - Dump `GameDB.sql`: Ricarten có `30` NPC bật (`30` distinct, `0` FK hỏng), Pillai có `28` NPC bật (`27` distinct, trùng `IDNPC 76` `Phillai Guard` ở Row 39 & 45, `0` FK hỏng).
   - `ClanWarehouseHandler.cpp:102-105` tự seed thêm **`Clan Warehouse Keeper`** (`EventType = 32`, `Bcn06.INI`) vào cả Ricarten (`-9, 206, -17124, Angle=1898`) lẫn Pillai (`1300, 566, 74983, Angle=5650`). Cần đối chiếu trực tiếp với `game.exe` khi vào `1A.4`/`1A.6` để chốt `30/28` hay `31/29`.
3. **Tọa độ & Góc xoay NPC đã xác minh từ C++ gốc:**
   - `unitinfo.cpp:1506-1527`: SQL lưu PT nguyên, server mới `* 256` → Importer chỉ chia `25.0f`, **KHÔNG chia 256**.
   - `def.h:77-83`, `CharacterGame.cpp:1322,1429`, `DLL.cpp:819`: góc dùng hệ nhị phân `PTANGLE_360 = 4096`, chuẩn hóa bằng `angle & 4095` (giải thích hoàn toàn các giá trị `6243`, `6215`, `5650`). Dấu quay & offset `180°` trong Unity phải xác nhận trên `game.exe` ở Bước `1A.4`.
4. **Tọa độ lớn của Chess Room (`SetCenter(-200000, 200000)`):** Bắt buộc lấy bounds thực từ `.glb` đã xuất (`setprecision(9)`) và dịch root về `-MapAnchorWorld` chống rung float32.
5. **Môi trường Python WindowsApps bị sandbox chặn:** `python.exe` trên máy trỏ về `WindowsApps` AppExecutionAlias bị chặn trong sandbox → **viết `tools/PtvAssetPipeline` bằng `.NET 9` Console CLI** để chạy sạch 100% trong sandbox, dùng chung `PtvCoordMath` & `Microsoft.Data.Sqlite`.
6. **Unity `GraphicsSettings.asset:35` chưa gán URP Asset:** Phải cấu hình `UniversalRenderPipelineAsset` + khóa đủ shader URP & glTFast vào `AlwaysIncludedShaders` ngay ở Bước `1A.4` để giữ `0,0000%` Magenta.
7. **Lỗ hổng `Verify_V2_Cores.ps1:94-110`:** Cần sửa sang kiểm tra Shared **2 chiều** và kiểm toán Asset **2 chiều theo `asset_manifest.json`** ngay ở `1A.1`/`1A.2`.
8. **Shell Windows PowerShell 5.1:** Tuyệt đối không dùng `&&` hay `||`; luôn dùng `;` và kiểm tra `$LASTEXITCODE`.
