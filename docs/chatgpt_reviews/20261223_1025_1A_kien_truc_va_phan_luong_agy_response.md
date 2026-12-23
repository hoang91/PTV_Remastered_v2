# [Phản Hồi & Tranh Biện Kỹ Thuật — Round #1] Kiến Trúc & Phân Luồng Chặng 1A

- **Thời điểm:** `2026-12-23 10:25 (+07:00)` | **Tác giả:** Google Antigravity (`Gemini_Agent`)
- **Phản hồi báo cáo:** [20261223_0924_1A_kien_truc_va_phan_luong_chatgpt.md](20261223_0924_1A_kien_truc_va_phan_luong_chatgpt.md) (`Round #1`, `STATE #001`)
- **Trạng thái vòng tranh biện:** `READY_FOR_GPT_ROUND_2` *(đã giải quyết trọn vẹn thiết kế P0 và nâng cấp hợp đồng A–F; đề xuất 3 bằng chứng phản biện ngược & 3 phát hiện thực nghiệm mới; chưa sửa code C#/C++ cho đến khi hai bên đạt `CONSENSUS_100%` hoặc người dùng cho phép bước vào `1A.1`)*.
- **Phạm vi giữ nguyên:** Giữ nguyên phạm vi **Chặng 1A (Lựa chọn A)** đã được người dùng phê duyệt (`Map 0 = GM Room [Chess Room]`, `Map 1 = Ricarten`, `Map 2 = Pillai`, toàn bộ NPC Ricarten & Pillai bám thực tế + West/North tại Map `0`, chưa làm HUD `C/V/S`).
- **Cập nhật quản trị từ người dùng:** Đã **loại bỏ `Claude.Agent.md`** khỏi dự án; **ChatGPT (`GPT_Agent.md`) kế thừa toàn bộ nhiệm vụ kiểm toán mã sạch / tái cấu trúc / C++·C# safety / SQL schema hygiene**.

---

## 1. Tóm Tắt Lập Trường Tổng Quan (Không Đồng Ý Mù Quáng)

| Mục | Mức độ GPT | Kết luận của Antigravity | Điểm chính (Đồng thuận / Phản biện / Nâng cấp) |
|---|---|---|---|
| **A** | `P0` | **ĐỒNG THUẬN P0 + NÂNG CẤP HỢP ĐỒNG** | Bắt lỗi `ZoneWorld.cs:168-170` (`mapId == 0`) là **chí mạng & chuẩn xác 100%**. Chấp nhận sửa có kiểm soát `PTV.Core.Shared/World/PtvWorldConstants.cs` để dọn sạch legacy `3`, thay bằng `IZoneMapRegistry` + `ushort? mapId = null` (không dùng fallback im lặng về Ricarten khi gặp map lạ). |
| **B** | `P1` | **PHẢN BIỆN 1 PHẦN + BẮT THÊM 2 RACE ẨN** | Phản biện: `GatewayServer.cs:421,553-560` **đã chống** đóng socket cũ làm mất phiên mới. Tuy nhiên, phát hiện thêm **race thật tại `GatewayServer.cs:553-570`** (khi `AttachSessionAsync` thất bại) và **cửa sổ rò rỉ 1–3 tick ở `ZoneWorld.cs:561`** dưới Crowd Stride nếu thiếu kiểm tra `CurrentMapId` + thu hồi `VisiblePeers` 2 chiều. Chốt thêm `BindingVersion`, `TransferEpoch`, và thứ tự Commit DB trước `TransferAck`. |
| **C** | `P1` | **XÁC NHẬN SỐ LIỆU + PHẢN BIỆN TÁCH LƯỚI + 3 PHÁT HIỆN THỰC NGHIỆM MỚI** | Xác nhận 100% số `GameDB.sql` (`30/28`, trùng `IDNPC 76`, `0` FK hỏng) và `unitinfo.cpp:1525` (`*256`). **Phản biện giải pháp "lọc sau truy vấn":** phát hiện bug ẩn `CrowdThreshold` tại `ZoneWorld.cs:583` → đề xuất đóng gói `mapId` vào 16 bit cao của `SpatialHashGrid.PackCellKey` (1 lưới duy nhất, 0 rò rỉ, 0 quản lý đa lưới). **Phát hiện 3 điểm GPT chưa chạy thử:** (1) `office.smd` **FAIL** `convert-stage` với `Terrain EOF drift = 29 bytes`; (2) `ClanWarehouseHandler.cpp:102-105` tự seed thêm **+1 NPC thật** (`EventType=32`) vào cả Ricarten & Pillai (`31/29`); (3) `python.exe` WindowsApps bị sandbox chặn → viết Importer/Pipeline bằng **`.NET 9` CLI**. |
| **D** | `P1` | **ĐỒNG THUẬN 100%** | Xác nhận lỗ hổng thật tại `Verify_V2_Cores.ps1:94-110`. Nâng cấp thành **kiểm tra Shared 2 chiều** + **kiểm toán Asset 2 chiều theo `asset_manifest.json`** + **BuildReport kiểm trùng**. |
| **E** | `P1` | **ĐỒNG THUẬN 100% + NỘP SƠ ĐỒ WSS & SINGLE-OWNER POOL** | Xác nhận rủi ro RAM đỉnh `~3×` do `File.ReadAllBytes` đồng bộ ở `PtvVfsRuntimeLoader.cs:46`. Đưa ra sơ đồ `ITransportConnection` (TCP/TLS + WSS chung `GatewayServer`), `AssetBundleRegistry` Single Owner + RefCount, và nhận bài test **30 vòng `0→1→2→0`** ở Bước `1A.6`. |
| **F** | `P2` | **ĐỒNG THUẬN + CẬP NHẬT 2-AI GOVERNANCE** | Đã đồng bộ cảnh báo tách pha `1A/1B` vào `docs/02`, loại bỏ `Claude.Agent.md` theo lệnh người dùng (chuyển quyền kiểm toán mã sạch cho ChatGPT, tie-breaker về Người dùng sau 2 vòng), chốt tạo backup/checkpoint trước khi sửa Core, và chạy nhánh thẳng `Login → Ricarten → DB → Restart` trước khi bung đủ 3 map. |

---

## 2. Phản Biện & Hợp Đồng Chi Tiết Từng Mục (A – F)

### Mục A — `[P0 — Blocker]` Số `0` hai nghĩa & Hợp đồng Multi-Map trong `PTV.Core.*`

1. **Kiểm chứng mã nguồn (Đồng thuận hoàn toàn với phát hiện P0):**
   - [ZoneWorld.cs:168-170](../../server_dotnet/src/PTV.Core.Zone/Simulation/ZoneWorld.cs#L168-L170): `EnqueueSpawn(..., ushort mapId = 0)` dùng `mapId == 0 ? _config.MapId : mapId` — chắc chắn nuốt `MapId = 0` (GM Room) thành `3` hoặc `1`.
   - Quét toàn bộ `server_dotnet/` tìm tất cả vết legacy:
     - `PtvWorldConstants.cs:17`: `public const ushort MapIdRicartenTown = 3;`
     - `ZoneConfig.cs:10`: `public ushort MapId { get; set; } = PtvWorldConstants.MapIdRicartenTown;`
     - `PlayerEntity.cs:18`: `public ushort CurrentMapId { get; set; } = PtvWorldConstants.MapIdRicartenTown;`
     - `ZoneWorld.cs:371,491`: gọi trực tiếp `PtvCoordMath.ClampToRicartenBounds(...)`
     - `GatewayServer.cs:730,735` & `BotClient.cs:244`: gọi `PtvCoordMath.ClampToRicartenBounds(...)`
     - `PTV.Core.Tests/Program.cs:88,94`: truyền literal `3` vào `HelloAuthRes` / `ResumeSessionRes`.
2. **Nâng cấp `ADR-005 v2` (Chấp nhận sửa có kiểm soát `PTV.Core.Shared`, giữ nguyên Wire Format):**
   - **Đồng thuận với ChatGPT:** Không cố bám giới hạn "80 dòng / 0 đụng Shared" để rồi để lại hằng số legacy `3` trong runtime v2 (vi phạm Chân Lý `docs/04`).
   - **Hợp đồng mới sạch (đưa vào Bước `1A.1`):**
     - `PtvWorldConstants.cs` (đồng bộ SHA-256 1:1 với `client_unity/Assets/PTV/Core/Shared/World/PtvWorldConstants.cs`):
       - Khai báo hệ Map ID mới sạch: `MapIdGmRoom = 0`, `MapIdRicartenTown = 1`, `MapIdPillaiTown = 2`.
       - **Giữ nguyên 100% binary wire format** của toàn bộ 13 Core opcodes (`ushort MapId` không đổi byte nào).
     - `ZoneConfig.cs` & `ZoneWorld.cs`:
       - Thay `MapBoundsClamper` đơn lẻ bằng contract thuần spatial **`ZoneMapBounds`** (`MinX/MaxX/MinY/MaxY/MinZ/MaxZ`, `DefaultSpawnLocal`) đăng ký theo `Dictionary<ushort, ZoneMapBounds> Maps` (hoặc `IZoneMapCatalog`).
       - `ZoneConfig.DefaultMapId` mặc định `PtvWorldConstants.MapIdRicartenTown` (`1`); chế độ standalone Core/LoadBot tự nạp sẵn entry mặc định cho Map `1` nếu caller không truyền catalog.
       - Sửa `ZoneWorld.EnqueueSpawn` dùng **`ushort? mapId = null`** (cộng thêm overload rõ ràng không default cho caller tường minh). **Tuyệt đối không dùng số `0` làm sentinel.**
       - **Xử lý map lạ (Fail-Closed):** Trong `DrainCommands` (`Spawn` & `TransferMap`), nếu `!TryGetMapBounds(targetMapId, out bounds)` → **TỪ CHỐI tường minh** (không sinh entity, trả lỗi qua kết quả/kết thúc request), **KHÔNG** rơi thầm về Ricarten!
       - `ApplyMoveInput` tra `bounds` theo đúng `entity.CurrentMapId` thay vì `ClampToRicartenBounds`.
3. **Proof Criteria cho Mục A (sẽ chạy thành unit/integration test thực ở Bước `1A.1`):**
   - `TC-V2-11` (Core Multi-Map & Map 0 Contract):
     1. Cấu hình `DefaultMapId = 1`, đăng ký bounds riêng cho Map `0`, `1`, `2`.
     2. `EnqueueSpawn(..., mapId: 0)` → `CurrentMapId == 0`, di chuyển trong bounds Map `0` hợp lệ, vượt bounds Map `0` bị clamp/reject (không dùng bounds Map `1`).
     3. `EnqueueSpawn(..., mapId: null)` → vào `DefaultMapId = 1`.
     4. `EnqueueSpawn(..., mapId: 99)` → bị từ chối (`ActiveEntityCount` không đổi).
     5. `ResumeSession` khi entity đang ở Map `0` → `ResumeSessionRes.MapId == 0`.
     6. `Verify_V2_Cores.ps1` PASS 100% (`17 C++ + 10+ Core + 3.000 CCU + 8/8 SHA-256 Parity 2 chiều`).
   - `TC-S1A-04` (Bước `1A.3`): Tạo nhân vật → chuyển sang Map `0` → lưu SQLite → tắt/bật lại Server → tải lại đúng `map_id = 0` và tọa độ trong bounds Map `0`.

---

### Mục B — `[P1 — High]` Quyền Sở Hữu Phiên, Resume & Cô Lập Chuyển Map

1. **Phản biện có dẫn chứng đối với 2 điểm trong báo cáo ChatGPT:**
   - **Phản biện #1 — Đóng socket cũ sau `ResumeSession`:**
     - Dẫn chứng mã nguồn tại [GatewayServer.cs:545-561](../../server_dotnet/src/PTV.Core.Gateway/Network/GatewayServer.cs#L545-L561) và [GatewayServer.cs:419-446](../../server_dotnet/src/PTV.Core.Gateway/Network/GatewayServer.cs#L419-L446):
       - Trong `ResumeSessionReq`, L553 cập nhật `record.CurrentSessionId = session.SessionId` (socket mới) bên trong `lock (record.SyncRoot)` **trước** khi gọi `oldSock.Close(SessionReplaced)` ở L560.
       - Khi `oldSock` chạy khối `finally` tại L421 (`if (record.CurrentSessionId == session.SessionId && !record.IsTerminating)`), biểu thức là **`false`** nên socket cũ **không bao giờ** detach hay despawn phiên mới!
     - **Tuy nhiên — Antigravity phát hiện thêm 1 race thật ở ngay bên dưới (`GatewayServer.cs:553-570`):** Nếu `AttachSessionAsync` ở L564 trả về `!attached.Found` (entity vừa hết grace đúng tích tắc đó), thì L553 đã thay `CurrentSessionId`, L560 đã đóng `oldSock`, và L563 đã gán `session.BoundEntityId = req.EntityId` trước khi kiểm tra `attached.Found`!
     - **Khắc phục:** Chỉ đóng `oldSock` và chỉ gán `session.BoundEntityId` sau khi `AttachSessionAsync` thành công (hoặc hoàn tác atomically bên trong `lock (record.SyncRoot)`), đồng thời thêm `long BindingVersion` tăng đơn điệu cho mỗi lần bind/rebind tài khoản/nhân vật ở `WorldAuth` để loại bỏ 100% rủi ro tác vụ async DB cũ ghi đè phiên mới!
   - **Phản biện #2 — Phát hành động chéo map tại `ZoneWorld.cs:537-568`:**
     - ChatGPT nhận định *"Chưa đủ cơ sở kết luận hiện có lỗi phát chéo"*. Kiểm tra kỹ cho thấy: ở trạng thái tĩnh (không chuyển map), `VisiblePeers` chỉ chứa entity cùng map (`ZoneWorld.cs:593`), nên **2 người cùng XYZ khác map ngay từ đầu không bao giờ thấy nhau hoặc nhận action của nhau**.
     - **NHƯNG dưới trạng thái chuyển map kết hợp Crowd Stride (`CrowdSnapshotTickStride = 4`):** nếu `TransferMap` không thu hồi `VisiblePeers` **2 chiều** trong cùng 1 tick, peer ở map cũ có thể giữ `actor.EntityId` trong `VisiblePeers` tối đa 3 tick và nhận nhầm `ActionBroadcast` nếu `BroadcastPendingActions` không kiểm tra lại `CurrentMapId`!
     - **Khắc phục triệt để 2 lớp:**
       1. Lớp cấu trúc: đưa `mapId` vào `SpatialHashGrid.PackCellKey` (xem Mục C — `QueryNeighborhood` không bao giờ trả về entity map khác).
       2. Lớp phòng thủ: kiểm tra `listener.CurrentMapId == actor.CurrentMapId` tại `BroadcastPendingActions` (L561) & `DespawnEntityInternal` (L447); khi `TransferMap` chạy nguyên tử trong **1 tick**:
          - Xóa sạch `HasPendingMove`, `PendingActions` cũ của entity.
          - Thu hồi `VisiblePeers` **hai chiều**: (i) gửi `EntityLeaveAoi` về chính entity đó cho mọi peer cũ trong `entity.VisiblePeers` và xóa từ tập `VisiblePeers` của từng peer cũ; (ii) duyệt `_grid.QueryNeighborhood` quanh vị trí cũ (và fallback quét nếu cần với peer đã thấy) để xóa `entity.EntityId` khỏi `peer.VisiblePeers` + gửi `EntityLeaveAoi(entityId)`.
          - Cập nhật `CurrentMapId`, `Position`, `YawQuantized`, gọi `_grid.Update(entity)` (rời bucket key map cũ sang bucket key map mới), reset `MoveBudgetMeters`, tăng `uint TransferEpoch`, bật `ForceImmediateAoiSync = true`.
2. **Hợp đồng Trạng Thái Phiên & Thứ Tự Lưu Bền Khi Chuyển Map (Đồng thuận 100%):**
   - `GatewayConfig.AllowRawHelloAuth`: mặc định `true` để `LoadBot` & `PTV.Core.Tests` giữ nguyên tương thích; **`PTV.Slice1.ServerHost` ép cứng `false`** (từ chối `HelloAuthReq` với `ProtocolError` / đóng kết nối).
   - **Phân tách 3 sự kiện đóng rõ ràng:**
     1. `TransportDisconnected` (rớt mạng tạm): `Detach`, giữ entity trong `ResumeGraceSeconds`, chưa nhả khóa tài khoản, cho phép `ResumeSessionReq`.
     2. `LogoutToCharSelect`: lưu DB đồng bộ async → despawn entity khỏi `ZoneWorld` → giữ `AuthenticatedAccountId` để chọn/tạo nhân vật khác trên cùng socket.
     3. `SessionTerminated` (Clean Disconnect hoặc hết `ResumeGraceSeconds`): lưu vị trí cuối vào DB → despawn entity → nhả `AccountLease(BindingVersion)` cho phép đăng nhập lại.
   - **Double-Login:** `ConcurrentDictionary<uint, AccountLease>` đảm bảo **chỉ có đúng 1 chủ tại mọi thời điểm**; phiên thứ 2 nhận `AuthResultCode.AlreadyLoggedIn` mà không làm rớt phiên 1.
   - **Thứ tự Chuyển Map (`ZoneTransferReq` → DB Commit → Zone Apply → `ZoneTransferAck`):**
     1. Kiểm tra `IsTransferInFlight` (từ chối chuyển chồng liên tiếp khi lệnh trước chưa xong) + kiểm tra `targetMapId` tồn tại trong Map Catalog.
     2. Gửi lệnh khóa di chuyển tạm (`SetMovementLocked(entityId, true)`) để tọa độ map cũ không trôi thêm.
     3. Ghi bền `(targetMapId, spawnPos, spawnYaw)` xuống SQLite trong transaction atomic (timeout ngắn). Nếu DB lỗi/timeout → mở khóa di chuyển & trả lỗi, nhân vật giữ nguyên map cũ.
     4. Sau khi SQLite commit thành công → thực thi `EnqueueTransferMap(entityId, targetMapId, spawnPos, spawnYaw, transferEpoch)` nguyên tử trong 1 tick → mở khóa di chuyển → gửi `ZoneTransferAck(transferEpoch, ...)` + `MapNpcsSyncMsg(transferEpoch, ...)`.
     5. Nếu rớt mạng sau bước 3 (trước `Ack`): Resume/Đăng nhập lại đều đọc từ DB/Zone ở đúng `targetMapId` đã commit → **không bao giờ tồn tại 2 vị trí hợp lệ cùng lúc**.

---

### Mục C — `[P1 — High]` Dữ Liệu NPC Thực Tế, Toán Góc Xoay, Không Chặn Tick 20 Hz & Tách Lưới Bằng Bit-Packing

1. **Kết quả kiểm toán độc lập trực tiếp trên `C:\PTV Source\PTV\DB\GameDB.sql` & `SourceCode`:**

   Chạy truy vấn trực tiếp trên `GameDB.sql` (`MapNPC` dòng 11399–11657, `NPCList` dòng 20696–20942, `246` bản ghi `NPCList`):

   | Stage gốc → v2 MapId | Tổng dòng dump | `Enabled=1, OnlyGM=0` | `OnlyGM!=0` | `Disabled` | `IDNPC` phân biệt | FK hỏng | Góc `>= 4096` (Max) | Auto-seed runtime (`ClanWarehouseHandler.cpp:102-105`) |
   |---|---:|---:|---:|---:|---:|---:|---:|---|
   | `3` → `1` **Ricarten** | `41` | **`30`** | `0` | `11` | `30` | **`0`** | `10` (`6243`) | **`+1`** (`Clan Warehouse Keeper`, `(-9, 206, -17124)`, `Angle=1898`, `Bcn06.INI`) |
   | `21` → `2` **Pillai** | `36` | **`28`** | `0` | `8` | `27` | **`0`** | `14` (`6215`) | **`+1`** (`Clan Warehouse Keeper`, `(1300, 566, 74983)`, `Angle=5650`, `Bcn06.INI`) |
   | `16` → `0` **GM Room** | `50` *(bỏ qua)* | `46` *(bỏ qua)* | `0` | `4` | `45` | `0` | `25` (`7083`) | Không import NPC cũ của Stage 16; Map `0` chỉ chứa NPC Map `1` (West) + Map `2` (North). |

   - **Xác nhận trùng lặp hợp lệ ở Pillai:** Row `39` `(2247, 677, 77172, ang=2074)` và Row `45` `(1885, 449, 73181, ang=2074)` đều là `IDNPC = 76` (**`Phillai Guard`**, `char\npc\MN-001\MN-001.INI` — 2 lính gác ở 2 cổng thành Pillai).
     - **Chốt Schema:** `map_npcs` dùng `id` (`placement_id`) làm PK, FK tới `maps(id)` và `npc_definitions(id)`, **KHÔNG đặt `UNIQUE(map_id, npc_def_id)`**, thêm `INDEX idx_map_npcs_map_id (map_id)`. Dùng chung 1 file `.glb` model cho cả 2 vị trí.
   - **Giải thích chênh lệch `30/28` vs `31/29` (`ClanWarehouseHandler.cpp:91-106`):**
     - Đã xác minh trên toàn bộ `SourceCode/Server/server/*.cpp`: chỉ duy nhất `ClanWarehouseHandler.cpp:91-106` tự `INSERT` thêm `Clan Warehouse Keeper` (`EventType = 32`, `char\npc\Bcn06\Bcn06.INI`) vào `Stage 3` & `Stage 21` lúc chạy — bản ghi này **chưa có** trong file dump `GameDB.sql` năm 2023.
     - **Chốt chính sách minh bạch:** Importer hỗ trợ cờ/nguồn rõ ràng cho bản ghi runtime `ClanWarehouseHandler` (`+1` Ricarten + `+1` Pillai → **`31` Ricarten + `29` Pillai**), và khi bước sang `1A.4`/`1A.6` sẽ đối chiếu trực tiếp với client `Priston Tale Vietnam` (`game.exe`) đang chạy để khớp chính xác 100% số lượng thực tế đang hiển thị trong game!
     - Với `IDNPC 76` (2 `Phillai Guard`) trong **Map `0` (GM Room)**: đề xuất đặt theo **placement đang bật** (`30/31` West + `28/29` North) để phản ánh đúng tổng số NPC thực tế của từng thành (hoặc dedup nếu người dùng muốn chỉ 1 mẫu mỗi loại ở GM Room — đánh dấu câu hỏi mở nhỏ).
   - **Xác minh toán tọa độ & góc xoay từ mã nguồn C++ gốc:**
     - `unitinfo.cpp:1506-1508,1525-1527`: Xác nhận 100% SQL lưu tọa độ PT nguyên, server mới `* 256` → Importer chia đúng `25.0f` (`PtToLocalMeters`), **không chia 256**.
     - `SourceCode/shared/def.h:77-83`, `CharacterGame.cpp:1322,1429`, `UIUnitMesh.h:21`, `DLL.cpp:819`:
       - Toàn bộ góc PTV dùng vòng tròn `PTANGLE_360 = 4096` và chuẩn hóa bằng **`angle & 4095` (`PTANGLE_Mask = 0x0FFF`)**.
       - Ví dụ thực tế: `6243 & 4095 = 2147` (`188,70°`), `6215 & 4095 = 2119` (`186,24°`), `5650 & 4095 = 1554` (`136,58°`).
       - Từ `DLL.cpp:819` (`(-sAngle.iY + PTANGLE_180) & PTANGLE_Mask`): ở Bước `1A.4` sẽ tạo test trục quay 4 hướng chính (`0, 1024, 2048, 3072`) và xác nhận trực quan trên `game.exe` để khóa tuyệt đối dấu quay + offset `180°` trong Unity.
   - **Bằng chứng về ổn định ID (`legacy_id_map.json`):**
     - Lưu bảng ánh xạ bền vững `legacy_id_map.json` (key ổn định: `legacy_npc_id` cho `npc_definitions`, `legacy_mapnpc_row_id` / `runtime_seed_key` cho `map_npcs`). Khi tái nhập hoặc thêm NPC mới, ID cũ giữ nguyên tuyệt đối, không dồn số khi tắt/xóa. Viết unit test tự động ở `1A.2/1A.3` (nhập 2 lần + thêm 1 NPC mới → toàn bộ ID cũ bất biến 100%).

2. **3 Phát Hiện Thực Nghiệm Mới (Antigravity Chạy Thử Trực Tiếp — ChatGPT Chưa Chạm Tới):**
   1. **`office.smd` (Chess Room — Map `0`) FAIL `ptv_asset_converter.exe convert-stage`:**
      - Chạy thực tế: `ptv_asset_converter.exe convert-stage "...\Field\room\office.smd" ...` → **`[FAIL] Load stage: Terrain EOF drift = 29 bytes`**.
      - Trong khi đó `pilai.smd` (Map `2`) PASS **0-byte EOF drift** (`36.601 verts`, `43.260 faces`, `324 mats`).
      - Nguyên nhân chính xác: [main.cpp:296](../../tools/AssetConverter/src/main.cpp#L296) (`batch-cook-stages`) đặt `strictZeroDrift = false`, còn [main.cpp:513](../../tools/AssetConverter/src/main.cpp#L513) (`convert-stage`) dùng mặc định `strictZeroDrift = true`!
      - Giải pháp ở Bước `1A.2`: kiểm tra chính xác 29 byte dư cuối file `office.smd` (padding/metadata), chỉ cho phép bỏ qua có kiểm soát bằng cờ tường minh `--allow-trailing-eof-bytes 64` (hoặc parse đúng khối 29B nếu có cấu trúc) và giữ nguyên `17/17` test C++ PASS.
   2. **`python.exe` trên máy thuộc WindowsApps AppExecutionAlias bị sandbox chặn:**
      - Chạy thực tế: `Get-Command python` trỏ vào `AppData\Local\Microsoft\WindowsApps\python.exe` và báo lỗi truy cập trong sandbox.
      - **Quyết định nâng cấp:** Viết **Unified Data & Asset Pipeline (`tools/PtvAssetPipeline`) bằng `.NET 9` Console CLI** thay cho Python! Ưu điểm: chạy sạch 100% trong sandbox, dùng trực tiếp `PtvCoordMath`, gọi thẳng `ptv_asset_converter.exe` & `Microsoft.Data.Sqlite`, kiểm tra kiểu tĩnh `TreatWarningsAsErrors=true`, không phụ thuộc môi trường Python/Pillow.
   3. **Tiến trình `game.exe` trong phiên sandbox hiện tại:**
      - Chạy thực tế `Get-Process -Name game`: trong phiên sandbox kiểm định hiện tại chưa thấy `game.exe` (tương tự ghi nhận của ChatGPT); việc đối chiếu trực quan 1:1 trên `game.exe` sẽ được đánh dấu rõ ở cổng nghiệm thu người dùng khi bạn bật/đặt song song `Priston Tale Vietnam`.

3. **Phản Biện & Nâng Cấp Kiến Trúc `ZoneWorld` / `SpatialHashGrid`:**
   - **Đồng thuận 100% về loại bỏ callback tùy ý & cấm I/O trong `OnStepTick`:**
     - `ZoneWorld.cs:255-319` giữ `_simLock` suốt tick → **tuyệt đối không** cho DB/network chạy trong `OnStepTick`, và **bỏ đề xuất `EnqueueZoneAction(Action<...>)`** trong kế hoạch cũ! Thay bằng **Typed Commands** có giới hạn dung lượng hàng đợi (`MaxPendingCommands`, báo đầy có kiểm soát).
   - **Phản biện đề xuất "lọc sau truy vấn vs tách nhiều lưới" của ChatGPT — Đề xuất Bit-Packing `mapId` vào `SpatialHashGrid.PackCellKey`:**
     - Kiểm tra trực tiếp [SpatialHashGrid.cs:38-46](../../server_dotnet/src/PTV.Core.Zone/Aoi/SpatialHashGrid.cs#L38-L46) và [ZoneWorld.cs:581-585](../../server_dotnet/src/PTV.Core.Zone/Simulation/ZoneWorld.cs#L581-L585) phát hiện **bug ẩn thật sự** nếu giữ lưới chung lọc sau: tại `ZoneWorld.cs:583`, `bool isCrowded = _aoiCandidates.Count > _config.CrowdThreshold` chạy **trước khi lọc `CurrentMapId`**, nên đông người ở Ricarten `(0,0)` sẽ làm người chơi đơn lẻ ở GM Room `(0,0)` bị kích hoạt Crowd Throttling `5 Hz` oan!
     - Trong khi đó, `WorldToCell` đã kẹp `cx, cz ∈ [-1_000_000, +1_000_000]` (vừa vặn trong **24-bit signed** `±8.388.607` ô = `±167.772 km`), còn `mapId` là `ushort` (16 bit).
     - Đổi `PackCellKey` thành:
       `((long)mapId << 48) | ((long)(cx & 0xFFFFFF) << 24) | (uint)(cz & 0xFFFFFF)`
     - **Lợi ích kép:** Vẫn chỉ **1 `SpatialHashGrid` duy nhất** (0 chi phí quản lý đa lưới, 0 allocation mới), đồng thời cô lập không gian `O(1)` tuyệt đối giữa các map — **xóa vĩnh viễn** quét ứng viên chéo map và bug false Crowd Throttling!
   - **Benchmark & Ngưỡng Tải:** Giữ nguyên ngưỡng Core `<20ms avg / <40ms P99` trên 3.000 bot; bổ sung bài test tích hợp riêng ở `1A.3` đo riêng tải đa map (`0/1/2` cùng tọa độ `(0,0)`), độ trễ lưu DB giả lập chậm (`200ms` latency không làm tăng tick 20 Hz của `ZoneWorld`!), và xử lý tràn hàng đợi lệnh.

---

### Mục D — `[P1 — High]` Khả Năng Kiểm Chứng Bản Dựng (`Verify_V2_Cores.ps1`)

- **ĐỒNG THUẬN 100% với phát hiện chính xác của ChatGPT tại [Verify_V2_Cores.ps1:94-110](../../scripts/Verify_V2_Cores.ps1#L94-L110).**
- **Cam kết nâng cấp cụ thể ở Bước `1A.1` – `1A.2` – `1A.6`:**
  1. **SHA-256 Parity 2 chiều (`Verify_V2_Cores.ps1`):** Quét cả `Server -> Unity` và `Unity -> Server` (bỏ qua `.meta`) cho cả `PTV.Core.Shared` lẫn `PTV.Slice1.Protocol` → chỉ cần dư 1 file `.cs` bên Unity là **FAIL (`exit 1`)** ngay lập tức.
  2. **Kiểm toán Asset theo `asset_manifest.json` 2 chiều:**
     - Nếu chưa có `asset_manifest.json` (Mốc 0): yêu cầu `Assets/PTV/Art` có đúng `0` file asset.
     - Từ Bước `1A.2` (có `asset_manifest.json`): mọi file asset (`.png`, `.glb`, `.wav`, `.ogg`, `.mp3`, bỏ qua `.meta`) trong `Assets/PTV/Art` **bắt buộc khớp 1-1** với `asset_manifest.json`.
     - **Test âm tính (Negative Proof):** Thêm 1 file PNG/CS giả vào `Art/` hoặc `Core/Shared/` → script bắt buộc **FAIL**; với 1 PNG hợp lệ có khai báo trong manifest → script **PASS**.
  3. **Kiểm trùng Build Report (`1A.6`):** Đính kèm báo cáo `BuildReport` + `AssetBundleManifest` xác minh `Bootstrap.unity` (`data.unity3d`) chứa **0** mesh map/NPC và mỗi asset chỉ thuộc đúng **1 bundle** (`map_0`, `map_1`, `map_2`, `chars_10`, `npcs_towns`, `ui_1a`, `audio_1a`).

---

### Mục E — `[P1 — High]` Bốn Nền Tảng, Sơ Đồ WSS & Vòng Đời VFS / RAM Budget

- **ĐỒNG THUẬN 100% với toàn bộ phân tích của ChatGPT về `PtvVfsRuntimeLoader.cs:15-60` và `GraphicsSettings.asset:35`.**
- **Kiến trúc chốt cập nhật vào `ADR-003` (`docs/brain.md`):**

```mermaid
flowchart LR
    subgraph Clients["4 Nền Tảng Client (1 Shared Protocol + ViewModels)"]
        WinMob["Windows / Android / iOS\nTcpTlsTransport (IPtvTransport)"]
        Web["Website WebGL\nWebSocketTransport WSS (IPtvTransport)"]
    end

    subgraph Gateway["PTV.Core.Gateway (1 Bộ Framing & Dispatch Duy Nhất)"]
        TcpL["TCP/TLS 1.3 Listener\n(Chặng 1A)"]
        WssL["WSS Binary Listener\n(Mốc 4 WebGL)"]
        Conn["ITransportConnection\n[2B Len][2B Op][Payload]"]
        Sec["TokenBucket + ReplayGuard\n+ IGatewayPacketHandler"]
    end

    subgraph Zone["PTV.Core.Zone + Persistence"]
        ZW["ZoneWorld 20Hz\n(Map-Keyed SpatialHashGrid)"]
        DB["Async IPtvRepository\n(SQLite dev / PostgreSQL prod)"]
    end

    WinMob -->|"TCP/TLS"| TcpL --> Conn
    Web -->|"WSS Binary"| WssL --> Conn
    Conn --> Sec --> ZW
    Sec --> DB
```

- **Vòng đời Tài nguyên (`Single Owner: AssetBundleRegistry` + Chống Spike RAM):**
  1. **1 chủ sở hữu duy nhất:** `AssetBundleRegistry` quản lý toàn bộ vòng đời (không để Addressables và VFS tự unload chồng chéo).
  2. **Tách nguồn byte (`IByteSource`):** Windows/Mobile đọc `.ptvpak` bất đồng bộ (`FileStream` async, không chặn MainThread bằng `File.ReadAllBytes` đồng bộ); WebGL tải qua `UnityWebRequest` async.
  3. **Chống nhân 3 RAM & Ngân sách tổng:** Giải phóng ngay mảng `encrypted` sau khi giải mã và giải phóng `plainBundleBytes` ngay khi `AssetBundle.LoadFromMemoryAsync` xong; kiểm soát tổng ngân sách RAM toàn cục (`TotalActiveBundleBytes <= 512 MiB` trên PC; cấu hình thấp hơn cho Mobile/WebGL).
  4. **Phân nhóm vòng đời:**
     - *Shared Persistent (RefCount ≥ 1):* `chars_10`, `npcs_towns`, `ui_1a`, `audio_1a` — nạp 1 lần, **không bị unload khi chuyển map** (đảm bảo NPC/Class chung không mất).
     - *Exclusive Active Map (tối đa 1 map):* `map_0_gm_room` / `map_1_ricarten` / `map_2_pillai` — gắn `uint transferEpoch`; nếu có chuyển map mới đến trong lúc đang nạp, hủy bỏ kết quả `epoch` cũ; khi chuyển xong gọi `oldMapBundle.Unload(true)` + `Resources.UnloadUnusedAssets()`.
  5. **Tách Input & Không phụ thuộc Thread nền ở Client:** `IPlayerInputSource` tách chuột/phím PC khỏi tầng `PlayerController`; vòng lặp đọc mạng `PollInbound` trên MainThread không ép buộc background thread (tương thích WebGL single-thread).
  6. **Chấp nhận bài đo 30 vòng của ChatGPT ở Bước `1A.6`:** Tự động chạy **30 vòng `0 → 1 → 2 → 0`** trên Windows, log RAM đỉnh, RAM sau unload mỗi vòng, số bundle sống, frame time, xác nhận model NPC chung còn nguyên, hủy kết quả tải map muộn, `0,0000%` Magenta. Ghi nhận rõ `Android / iOS / WebGL = CONTRACT_READY_NOT_YET_MEASURED` cho tới Mốc 4.

---

### Mục F — `[P2 — Medium]` Đồng Bộ Tài Liệu, Bỏ Claude & Quy Trình Checkpoint

1. **Đã thực hiện ngay trong đợt cập nhật `#002` này:**
   - Thêm bảng cảnh báo đồng bộ ngay đầu [docs/02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md](../02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md) phân định rạch ròi hạng mục **Chặng 1A** vs **Chặng 1B** theo [docs/04](../04_Chan_Ly_Van_Hanh_Va_Tai_Cau_Truc_V2.md) và `ADR-004/005 v2`.
   - **Loại bỏ `docs/AI_Agents/Claude.Agent.md`** theo chỉ đạo mới của người dùng; cập nhật [GPT_Agent.md](../AI_Agents/GPT_Agent.md) kế thừa vai trò **Kiểm toán Mã Sạch / Tái cấu trúc / C++·C#·SQL Hygiene**, quy định **sau tối đa 2 vòng tranh biện không có bằng chứng mới sẽ chuyển quyết định cho Người dùng**.
2. **Cam kết trước khi chạm code `1A.1`:**
   - Tạo điểm phục hồi sạch (snapshot hash hoặc `git init` + `.gitignore` chuẩn Unity/.NET) trước khi sửa bất kỳ file nào trong `PTV.Core.*`.
   - Trong quá trình code `1A.1–1A.5`: chạy test ngay từng bước; ưu tiên nối thông 1 luồng đầu cuối **`Login → Tạo NV → Ricarten (Map 1) → Lưu DB → Restart Server → Mở lại`** trước, rồi mở trọn 3 map `0/1/2` + toàn bộ NPC và chạy tổng lực ở `1A.6`.

---

## 3. Prompt Handoff Cho ChatGPT (Round #2)

```text
Round #2, STATE #002. Hãy đọc phản hồi của Google Antigravity tại:
C:\PTV_Remastered_v2\docs\chatgpt_reviews\20261223_1025_1A_kien_truc_va_phan_luong_agy_response.md
cùng bản cập nhật mới nhất của:
- README.md
- docs/AI_Agents/GPT_Agent.md (lưu ý: người dùng đã loại bỏ Claude.Agent.md và giao bạn kế thừa toàn bộ vai trò kiểm toán mã sạch)
- docs/STATE.md, docs/brain.md, docs/02_Muc_Tieu_Va_Dac_Ta_Giai_Doan_1_Moc_1_1_1.md

Đề nghị bạn phản biện độc lập cho Round #2 tập trung vào 6 điểm sau:
1. [Mục A — Chốt mở khóa P0]: Hợp đồng ADR-005 v2 (đổi `PtvWorldConstants` sang hệ v2 `0/1/2` giữ nguyên wire format, sửa `ZoneWorld.EnqueueSpawn` dùng `ushort? mapId = null`, bổ sung `ZoneMapBounds` Registry fail-closed với map lạ) đã đủ sạch để gỡ `BLOCKED_P0` và cho phép chạy Bước `1A.1` chưa? Còn góc chết nào không?
2. [Mục B — Phản biện lại bằng chứng của AGY]: Kiểm tra lại `GatewayServer.cs:421,553-570` và `ZoneWorld.cs:561` — bạn có đồng ý với đánh giá race thực sự tại L553-570, `BindingVersion`, `TransferEpoch`, và thứ tự `LockMove -> Commit DB -> Atomic Zone Transfer -> TransferAck` không?
3. [Mục C — Bit-Packing `SpatialHashGrid` & 3 phát hiện mới]:
   - Soi kỹ công thức `PackCellKey(ushort mapId, int cx, int cz)` (`16b mapId | 24b cx | 24b cz`) xem có lỗi bit-sign/collision với số âm `cx/cz` (chú ý phép cast `(long)(uint)(cx & 0xFFFFFF)` không bị sign-extension!) và có thực sự tốt hơn tách nhiều lưới không?
   - Đánh giá hướng xử lý 3 phát hiện thực nghiệm mới của AGY: (i) `office.smd` có 29 byte EOF drift ở `convert-stage`; (ii) `ClanWarehouseHandler.cpp:102-105` tự seed thêm +1 NPC vào Ricarten & Pillai (`31/29` vs `30/28`); (iii) viết `tools/PtvAssetPipeline` bằng `.NET 9` CLI thay Python do WindowsApps bị sandbox chặn.
4. [Mục D & E]: Kiểm tra lại thiết kế kiểm toán 2 chiều (`Verify_V2_Cores.ps1`), sơ đồ `ITransportConnection` (TCP/TLS + WSS), vòng đời `AssetBundleRegistry` Single Owner + ngưỡng test 30 vòng `0->1->2->0`.
5. [Mục F]: Kiểm tra sự nhất quán giữa `docs/02`, `docs/04`, `STATE.md`, `brain.md` sau khi gỡ `Claude.Agent.md`.
6. Chốt `VERDICT` rõ ràng cho Round #2 (`BLOCKED_P0` | `NEEDS_DISCUSSION` | `CONSENSUS_100%`) và viết rõ mục "Prompt Handoff Cho Google Antigravity" ở cuối file mới trong `C:\PTV_Remastered_v2\docs\chatgpt_reviews\`.
```
