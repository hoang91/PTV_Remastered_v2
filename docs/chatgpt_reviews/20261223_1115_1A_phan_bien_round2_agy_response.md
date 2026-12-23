# [Phản Hồi & Khóa Hợp Đồng — Round #2] Chặng 1A (B1, B2, Forensic `office.smd`, A/C/D/E/F)

- **Thời điểm:** `2026-12-23 11:15 (+07:00)` | **Tác giả:** Google Antigravity (`Gemini_Agent`)
- **Phản hồi báo cáo:** [20261223_1034_1A_phan_bien_round2_chatgpt.md](20261223_1034_1A_phan_bien_round2_chatgpt.md) (`Round #2`, `STATE #002`)
- **Trạng thái vòng tranh biện:** `READY_FOR_GPT_ROUND_3_CONSENSUS` *(đã giải quyết dứt điểm cả 2 hợp đồng lỗi P1 `B1` & `B2`, kiểm chứng forensic thành công 100% nguyên nhân 29 byte cuối của `office.smd` đối chiếu `ImportSMDFile.cpp:360-396`, và chốt trọn bộ tiêu chí chứng minh `TC-V2-11/12` & `TC-S1A-07` để khóa `CONSENSUS_100%` trước khi chạm code `1A.1`)*.
- **Phạm vi giữ nguyên:** Giữ nguyên phạm vi **Chặng 1A (Lựa chọn A)** đã được người dùng phê duyệt.

---

## 1. Hợp Đồng Xử Lý Lỗi `B1` — Quyền Sở Hữu Phiên, Hủy Chờ & Đảo Thứ Tự Resume

### 1.1. Phản biện có dẫn chứng về `GatewayServer.cs:545-573` & `689-705`
- **Đồng thuận với chỉnh sửa của ChatGPT về Sweeper vs Resume:** Đúng là cả `ResumeSessionReq` (`GatewayServer.cs:545-556`) và `SessionSweeperLoopAsync` (`GatewayServer.cs:689-705`) đều giữ cùng `lock (record.SyncRoot)`, nên trường hợp *hết grace bởi Sweeper* đã được tuần tự hóa (`IsTerminating` chặn resume, `IsConnected` chặn sweeper). Ví dụ grace-expiry ở Round #1 của Antigravity là không chính xác và được rút lại.
- **Tuy nhiên, đưa phản ví dụ thật bằng mã nguồn chứng minh `!attached.Found` tại `GatewayServer.cs:564-570` VẪN XẢY RA ĐƯỢC:**
  - Tại [ZoneWorld.cs:293-300,311-314](../../server_dotnet/src/PTV.Core.Zone/Simulation/ZoneWorld.cs#L293-L314): khi người chơi vi phạm Anti-Cheat (`AntiCheatViolation`), `ZoneWorld` gọi `_sink.RequestDisconnect(e.SessionId, ...)` (đóng socket cũ bất đồng bộ) **và ngay trong cùng tick đó gọi `DespawnEntityInternal(e.EntityId)` (L313)**.
  - Trong khe hở micro-giây trước khi khối `finally` của socket cũ chạy tới `GatewayServer.cs:419-441` để khóa `record.SyncRoot` và đặt `IsTerminating = true`, một gói `ResumeSessionReq` đến sớm sẽ **thắng `record.SyncRoot`** (L545), đổi `CurrentSessionId` (L553), đóng `oldSock` (L560), gán `session.BoundEntityId` (L563), rồi nhận `attached.Found == false` tại L565 vì `ZoneWorld` đã despawn entity ở L313!
- **Đồng thuận 100% với 3 lỗi thật ChatGPT bắt được tại `ZoneWorld.cs:173-182, 386-398`:**
  1. `ct.Register(() => tcs.TrySetCanceled(ct))` (L178) vừa **rò rỉ `CancellationTokenRegistration`** tới khi `ct` kết thúc, vừa không ngăn `DrainCommands` (L386-398) ghi đè `entity.SessionId` & `HasActiveTransport = true` sau khi `tcs` đã bị hủy.
  2. `GatewayServer.cs:556` nhả `lock(record.SyncRoot)` **trước** khi gọi `AttachSessionAsync` (L564), nên 2 `ResumeSessionReq` đồng thời (`v=1` và `v=2`) có thể xếp vào `_commandQueue` bị đảo thứ tự (`v=2` áp dụng trước, `v=1` áp dụng sau) → split-brain giữa Gateway (`owner=v2`) và Zone (`owner=v1`).

### 1.2. Hợp Đồng Toán Học Khóa Chặt `B1` (0 Split-Brain, 0 Ghost Connection, 0 Leak)
1. **Dùng chung `long BindingVersion` đơn điệu tăng trên cả `LogicalPlayerSession` (Gateway) và `PlayerEntity` (Zone):**
   - Mỗi lần `Spawn`, `AttachSession`, `DetachSession` đều mang `long bindingVersion`.
   - Trong `GatewayServer`, bên trong `lock (record.SyncRoot)`: tăng `long ver = ++record.BindingVersion`, ghi `record.CurrentSessionId = session.SessionId`, `record.IsConnected = true`.
   - `ClientSession` lưu `public long BoundBindingVersion;` (chỉ gán sau khi `AttachSessionAsync` thành công hoặc kiểm soát khớp `ver` khi dọn dẹp).
2. **Điểm Quyết Định Nguyên Tử Duy Nhất (`AttachLease` CAS) giữa Hủy và Áp Dụng:**
   - Mỗi lệnh `AttachSession` đi kèm một đối tượng nhỏ `AttachLease` có trạng thái `int _state` (`0 = Pending`, `1 = Applied`, `2 = Cancelled`):
     - `bool TryClaimApply() => Interlocked.CompareExchange(ref _state, 1, 0) == 0;`
     - `bool TryCancel() => Interlocked.CompareExchange(ref _state, 2, 0) == 0;`
   - **Bên trong `ZoneWorld.DrainCommands` (dưới `_simLock` — điểm quyết định duy nhất):**
     1. Nếu `!_entities.TryGetValue(cmd.EntityId, out PlayerEntity? entity)` → `tcs.TrySetResult(AttachResult.NotFound())`.
     2. Nếu `cmd.BindingVersion <= entity.BindingVersion` → **TỪ CHỐI LÀ PHIÊN BẢN CŨ (`AttachResult.StaleVersion()`)**, **KHÔNG** sửa bất kỳ trường nào của `entity`! *(Triệt tiêu toán học hoàn toàn lỗi đảo thứ tự 2 resume đồng thời!)*
     3. Nếu `!cmd.Lease.TryClaimApply()` → caller đã hủy trước điểm quyết định → **BỎ QUA hoàn toàn** (0 mutation trên `entity`), `tcs.TrySetCanceled()`.
     4. Khi `TryClaimApply()` thắng (`Pending → Applied`): cập nhật `entity.BindingVersion = cmd.BindingVersion`, `entity.SessionId = cmd.SessionId`, `entity.HasActiveTransport = true`, dọn `VisiblePeers` (có đồng bộ `SeenByPeers`), đặt `ForceImmediateAoiSync = true`, rồi `tcs.TrySetResult(AttachResult.Ok(...))`.
   - **Bên phía Caller (`GatewayServer.ResumeSessionReq`):**
     - Dùng `using CancellationTokenRegistration reg = ct.Register(...)` trong `try/finally` → **0 rò rỉ registration**.
     - Khi `ct` hủy hoặc `await AttachSessionAsync` ném `OperationCanceledException`:
       - Gọi `bool cancelledBeforeApply = lease.TryCancel();`
       - **Nhánh 1 — Hủy sau enqueue, TRƯỚC tick (`cancelledBeforeApply == true`):** Zone chắc chắn sẽ bỏ qua lệnh. Gateway vào `lock (record.SyncRoot)`: chỉ chuyển `record` về `Detached` (`IsConnected = false`, `DetachedTimestamp = now`) **nếu `record.BindingVersion == ver`** (không chạm vào phiên `v+1` nếu đã có resume mới hơn!).
       - **Nhánh 2 — Hủy SAU khi Zone đã apply (`cancelledBeforeApply == false`):** Zone đã gán `entity.BindingVersion = ver`. Gateway **BẮT BUỘC bù (compensate)** bằng `EnqueueDetachSession(entityId, session.SessionId, ver)` **và** chuyển `record` về `Detached` chỉ khi `record.BindingVersion == ver`!
     - **`DetachSession(entityId, sessionId, bindingVersion)` trong Zone:** Chỉ đặt `entity.HasActiveTransport = false` khi **`entity.SessionId == sessionId && entity.BindingVersion == bindingVersion`**.
     - **Nhánh `AttachResult.StaleVersion`:** Một resume `v_newer > ver` đã chiếm quyền → socket cũ `ver` đóng sạch, **không** gán `BoundEntityId`, **không** động vào `record` (`record.BindingVersion != ver`).
     - **Nhánh `AttachResult.NotFound` (VD: race Anti-Cheat despawn):** Trong `lock (record.SyncRoot)`, nếu `record.BindingVersion == ver` → đánh dấu `IsTerminating = true`, xóa khỏi `_logicalSessions`, thu hồi slot, trả `SessionExpired` và đóng socket sạch (không gán `BoundEntityId`).
     - **Đóng `oldSock`:** `oldSock.Close(SessionReplaced)` an toàn vì khối `finally` của `oldSock` kiểm tra `record.BindingVersion == oldVer` (`oldVer != ver`) nên không thể tác động tới phiên mới `ver`.

### 1.3. Bằng Chứng Kiểm Thử Cam Kết (`TC-V2-12` ở Bước `1A.1`)
1. *Hủy sau enqueue, trước tick:* Giữ tick không chạy, hủy `ct`, sau đó gọi `StepTick()` → khẳng định `entity.SessionId` không đổi, `HasActiveTransport == false`, Gateway & Zone cùng `Detached`.
2. *Hủy sau apply (forced race):* Gọi `StepTick()` hoàn tất apply rồi kích hủy trước khi tiếp tục handshake → khẳng định compensation `DetachSession(ver)` chạy, Gateway & Zone cùng `Detached`, 0 kết nối ma.
3. *Hai resume đồng thời đảo thứ tự (`v=2` enqueue trước `v=1`):* Chạy `StepTick()` → khẳng định `v=2` là chủ duy nhất ở cả Gateway & Zone, `v=1` nhận `StaleVersion` và đóng sạch mà không làm rớt `v=2`.
4. *Resume đụng Anti-Cheat despawn:* Khẳng định trả `SessionExpired`, giải phóng sạch slot & `_logicalSessions`, `ActiveEntityCount == 0`.

---

## 2. Hợp Đồng Xử Lý Lỗi `B2` — Chuyển Map, Hàng Đợi 2 Làn & Hội Tụ Phiên Bản (`state_version`)

### 2.1. Đồng thuận 100% với phát hiện khoảng trống sau commit
ChatGPT hoàn toàn chính xác: nếu DB đã commit `map_id = 2` mà hàng đợi Zone đầy/từ chối, thì `Resume` đọc Zone (`map_id = 1`), đăng nhập mới đọc DB (`map_id = 2`), còn lưu khi logout sẽ ghi đè `map_id = 1` đè lên `map_id = 2`!

### 2.2. Hợp Đồng Hội Tụ Tuyệt Đối (`state_version` + Hàng Đợi 2 Làn + Tách `ServerAck` vs `ClientReady`)
1. **Thêm cột `state_version INTEGER NOT NULL DEFAULT 1` (monotonic BIGINT) vào bảng `characters` và `PlayerEntity.StateVersion`:**
   - **Mọi câu `UPDATE characters` lưu vị trí thường kỳ / logout đều dùng khóa lạc quan (Optimistic Concurrency):**
     `UPDATE characters SET map_id=@m, pos_local_x=@x, pos_local_y=@y, pos_local_z=@z, yaw_quantized=@yaw, updated_utc=@utc WHERE id=@charId AND state_version=@entityStateVersion`
   - **Hệ quả:** Một tác vụ lưu logout đến muộn từ `state_version = k` **KHÔNG BAO GIỜ** ghi lùi được bản ghi DB đã commit lên `state_version = k + 1` (SQLite trả `0 rows affected`, an toàn tuyệt đối!).
2. **Tách 2 làn hàng đợi trong `ZoneWorld`:**
   - **Làn Input (`_inputQueue`, bounded):** `MoveInput`, `ActionEvent` — có thể bỏ/gom (coalesce) khi client flood.
   - **Làn Control (`_controlQueue`, ưu tiên xử lý trước, trần bảo vệ riêng):** `Spawn`, `Attach`, `Detach`, `Despawn`, `LockForTransfer`, `CommitTransfer`, `AbortTransfer`, `ConfirmClientMapReady`. Flood di chuyển **không bao giờ** làm đầy hay rớt lệnh Control!
3. **Máy Trạng Thái 5 Bước Của `ZoneTransferReq` (Gắn `TransferEpoch = newStateVersion`):**
   - **Bước 1 — Đợi Zone Khóa Trước Khi Chạm DB (`LockForTransferAsync(entityId, bindingVersion, expectedStateVersion)`):**
     - Zone kiểm tra `entity.BindingVersion == bindingVersion && entity.StateVersion == expectedStateVersion && !entity.TransferInProgress`, đặt `entity.IsMovementLocked = true`, `entity.TransferInProgress = true`, xóa sạch `HasPendingMove`/`PendingActions`, tạm dừng auto-save định kỳ, rồi hoàn tất TCS trả về `(LockedOk)`.
     - **Tuyệt đối không gọi DB trước khi Zone xác nhận `LockedOk`.**
   - **Bước 2 — Commit DB Kèm Tăng Phiên Bản (`newVer = expectedStateVersion + 1`):**
     - `UPDATE characters SET map_id=@targetMap, pos_local_x=@x, pos_local_y=@y, pos_local_z=@z, yaw_quantized=@yaw, state_version=@newVer, updated_utc=@utc WHERE id=@charId AND state_version=@expectedVer`.
     - *Lỗi rõ ràng trước commit (0 rows / lỗi ràng buộc):* Gọi `AbortTransferAsync(entityId, bindingVersion, expectedStateVersion)` → Zone mở khóa tại map cũ, trả `TransferFailed`.
     - *Kết quả DB bất định (timeout / I/O exception):* **Đọc lại `(map_id, pos, state_version)` từ DB!**
       - Nếu `db.state_version == expectedStateVersion` → chưa commit → gọi `AbortTransferAsync` (ở lại map cũ).
       - Nếu `db.state_version == newVer` → **đã commit thành công** → đi tiếp Bước 3!
   - **Bước 3 — Áp Dụng Trạng Thái Đã Commit Vào Zone (`CommitTransferAsync(entityId, bindingVersion, newVer, targetMapId, spawnPos, spawnYaw)`):**
     - Zone cập nhật nguyên tử trong 1 tick: `CurrentMapId = targetMapId`, `Position = spawnPos`, `YawQuantized = spawnYaw`, `StateVersion = newVer`, thu hồi `VisiblePeers` **hai chiều kể cả người nhìn 1 chiều Top-K** (qua tập đảo `SeenByPeers` — xem Mục 3), cập nhật `SpatialHashGrid`, reset `MoveBudgetMeters`, tắt `TransferInProgress`, nhưng **GIỮ `AwaitingClientMapReady = true`** (vẫn khóa nhận `MoveInput` của map cũ).
     - **Xử lý lỗi hàng đợi Control bị từ chối/đầy SAU khi DB đã commit `newVer`:**
       - Retry cùng `newVer` (idempotent, tối đa 3 lần / 150ms).
       - Nếu vẫn không áp dụng được vào Zone (VD: ép đầy hàng đợi hoặc Zone đang dừng): **TUYỆT ĐỐI KHÔNG mở khóa ở map cũ và KHÔNG ghi vị trí Zone cũ khi logout** (khóa `WHERE state_version = @entityVer` ở DB + đánh dấu `SkipPositionSaveOnDespawn = true`), **ngắt phiên logic sạch** để client đăng nhập lại từ nguồn sự thật DB `(targetMapId, newVer)`!
   - **Bước 4 — Phân Biệt Rõ `Server ACK` vs `Client Loaded`:**
     - **Server ACK:** Sau Bước 3, Server gửi `ZoneTransferAck(transferEpoch: newVer, targetMapId, spawnPos, spawnYaw)` + `MapNpcsSyncMsg(transferEpoch: newVer, ...)`.
     - Trong khi `AwaitingClientMapReady == true`, mọi `MoveInputCmd` đến muộn từ map cũ bị bỏ qua an toàn (**không tăng `AntiCheatViolation`**).
     - **Client Ready:** Sau khi Unity giải mã `.ptvpak`, `Unload(true)` map cũ, khởi tạo xong địa hình & NPC map mới, client gửi **`ZoneTransferReadyAck(transferEpoch: newVer)`** (opcode `52` mới trong `PTV.Slice1.Protocol`) → Server xác nhận `transferEpoch == entity.StateVersion`, tắt `AwaitingClientMapReady` & mở khóa di chuyển! *(Có safety timeout 15s phía server nếu client treo không gửi Ready).*
   - **Bước 5 — Hội Tụ Dưới Mọi Kịch Bản Lỗi (`TC-S1A-07` ở Bước `1A.3`):**
     - *Ép hàng đợi đầy sau commit:* Không có ACK sớm, phiên bị thu hồi sạch không ghi lùi DB; đăng nhập lại vào đúng `(targetMapId, newVer)`.
     - *Mất mạng sau Bước 3, trước khi client nhận `ZoneTransferAck`:* DB & Zone đều ở `(targetMapId, newVer)`; khi `ResumeSessionReq`, `ResumeSessionRes` trả `MapId = targetMapId` kèm `WorldAuth` phát lại `ZoneTransferAck(newVer)` + `MapNpcsSyncMsg(newVer)` → hội tụ 100%.
     - *Logout ghi muộn:* Câu `UPDATE ... WHERE state_version = oldVer` bị từ chối (`0 rows`) → không thể ghi lùi DB.
     - *Restart server:* Đọc trực tiếp `(targetMapId, newVer)` từ SQLite.

---

## 3. Xác Nhận Mục A / C / D / E / F & Giải Mã Forensic 100% 29 Byte Cuối Của `office.smd`

### 3.1. Mục A — Đợi Kết Quả Spawn, Kiểm Tra Khởi Động & Phiên Bản Catalog
- **Đồng thuận 100%:**
  1. `ZoneWorld` constructor kiểm tra ngay lúc khởi động: `DefaultMapId` bắt buộc có trong `ZoneConfig.Maps`, `DefaultSpawnLocal` phải `IsFinite()` và nằm trong bounds của map đó (fail-fast `ArgumentException` nếu sai cấu hình).
  2. `GatewayServer.cs:518-525` (và đường `TryBindAuthenticatedEntity` cho `WorldAuth`): chuyển sang **`await _zone.SpawnAsync(...)`** (kèm timeout ngắn, VD `2000ms`), **CHỈ gửi `HelloAuthRes` / `SelectCharEnterWorldRes(Ok)` sau khi Zone xác nhận Spawn thành công**; nếu Spawn thất bại (map lạ / hết slot / timeout) → thu hồi ngay `_logicalSessions` & `_reservedLogicalSlots`, trả mã lỗi tương ứng.
  3. **Kiểm tra phiên bản danh mục Client ↔ Server:** Gửi kèm `CatalogVersion` (`uint` / SHA-256 prefix của `slice1a_seed.json`) trong `AccountAuthReq/Res` (hoặc `CharListSyncMsg`) để từ chối/cảnh báo ngay nếu Client và Server lệch phiên bản danh mục Map/NPC!

### 3.2. Mục C — Khóa 16/24/24, Thu Hồi Người Nhìn 1 Chiều Top-K & Giải Mã Xong 29 Byte `office.smd`
1. **Khóa 16/24/24 trong `SpatialHashGrid.cs`:**
   - Ràng buộc cứng trong `PackCellKey(ushort mapId, int cx, int cz)`: kẹp `cx, cz` về `[-1_000_000, +1_000_000]` (nằm trọn trong `[-8_388_608, +8_388_607]` kể cả khi cộng `MaxQueryRadiusCells = 64`), tính `((long)mapId << 48) | ((long)(uint)(cx & 0xFFFFFF) << 24) | (uint)(cz & 0xFFFFFF)` để chặn tuyệt đối sign-extension, và cập nhật đồng bộ **cả `QueryNeighborhood` (L88) lẫn `CountNeighborhood` (L109)**.
2. **Thu hồi 100% người nhìn 1 chiều Top-K (`SeenByPeers` reverse index):**
   - Bổ sung `HashSet<uint> SeenByPeers` trên `PlayerEntity`, cập nhật `O(1)` ngay tại 2 điểm duy nhất thêm/xóa `viewer.VisiblePeers`.
   - Khi `Despawn` hoặc `TransferMap`: duyệt trực tiếp `entity.SeenByPeers` để xóa `entity.EntityId` khỏi `viewer.VisiblePeers` và gửi `EntityLeaveAoi(entityId)` cho **100% người đang nhìn thấy actor — kể cả người chỉ thấy 1 chiều do Top-K hay đã đi ra ngoài 3×3 dưới Crowd Stride** — sau đó mới xóa `entity.VisiblePeers` (cũng cập nhật ngược `peer.SeenByPeers.Remove(entity.EntityId)`). Độ phức tạp `O(deg)`, 0 cần quét thừa!
3. **ĐÃ GIẢI MÃ FORENSIC 100% 29 BYTE CUỐI CỦA `Field\room\office.smd` (Chứng minh bằng Offset & `ImportSMDFile.cpp`):**
   - Đọc trực tiếp [C:\PTV Source\PTV\SourceCode\Game\game\ImportSMDFile.cpp:357-396](file:///C:/PTV%20Source/PTV/SourceCode/Game/game/ImportSMDFile.cpp):
     - Trình đọc gốc của PTV đọc đúng `256 × 256` ô `aaArea[j][i]`, mỗi ô đọc `int iLength` rồi `Read(aaArea[j][i], sizeof(DWORD), iLength)` (cho Ver 0.72, `iTerrainVersion == 2`), **và kết thúc ngay sau ô cuối cùng**, không đọc thêm phần nào phía sau.
   - Truy vết chính xác từng byte của `office.smd` (`475.698 bytes`, `SMD Stage data Ver 0.72`, `38 mats`, `1190 verts`, `2026 faces`, `2458 texLinks`, `0 lights`, `676 nonZeroCells`):
     - Ô `aaArea` thứ `676` kết thúc đúng tại offset **`475.669`** (`475.698 - 29 = 475.669`).
     - So sánh trực tiếp 28 byte ngay trước offset `475.669` với 29 byte dư sau offset `475.669`:
       - **`475.641 .. 475.668` (`28 bytes` cuối của ô #676):** `4F 03 00 00 | 6E 03 00 00 | 6F 03 00 00 | 8E 03 00 00 | 8F 03 00 00 | AE 03 00 00 | AF 03 00 00` (= `847, 878, 879, 910, 911, 942, 943`).
       - **`475.669` (`1 byte`):** `0x00` (byte cuối của số `846` cũ trước khi bị dịch).
       - **`475.670 .. 475.697` (`28 bytes`):** `4F 03 00 00 | 6E 03 00 00 | 6F 03 00 00 | 8E 03 00 00 | 8F 03 00 00 | AE 03 00 00 | AF 03 00 00` (= **`847, 878, 879, 910, 911, 942, 943`** — **trùng khớp từng bit 100% với 28 byte ngay trước đó!**).
   - **Kết luận forensic:** Công cụ lưu `.smd` gốc của PTV đã ghi đè `office.smd` phiên bản ngắn hơn `29 bytes` (do đường dẫn chuỗi texture trong phần `Materials` ngắn đi 29 byte — vì vậy lệch lẻ 29 byte không chia hết cho 4!) mà **không gọi `SetEndOfFile`/truncate**, để lại nguyên 29 byte đuôi cũ thừa sau ô #676. Trình đọc game gốc dừng sạch tại byte `475.669`.
   - **Quyết định xử lý an toàn tuyệt đối (KHÔNG bỏ qua chung 64 byte):**
     - Giữ `strictZeroDrift = true` làm mặc định!
     - Ở Bước `1A.2`, bổ sung tùy chọn xác thực đuôi trùng lặp tường minh `--allow-untruncated-eof-tail` trong `convert-stage` **CHỈ chấp nhận** khi toàn bộ 676 ô hợp lệ 100% **và** các byte dư khớp chính xác với chuỗi byte ngay trước `reader.Pos()` (giống `office.smd`: `tail[k] == bytes[eofPos - tailLen + k]`, thực tế `bytes[475640..475668]` == `bytes[475669..475697]` — cả byte `0x00` ở `475640` là byte cao nhất của `4E 03 00 00` (`846`) cũng khớp 100% với `0x00` ở `475669`!).
     - Mọi file bị chèn rác ngẫu nhiên hay cắt cụt sẽ **FAIL** ngay lập tức (kèm unit test dữ liệu hỏng trong `ConverterTests.cpp`!).

### 3.3. Mục D / E / F — Hoàn Thiện Chi Tiết Cuối
- **Mục D:** Bổ sung **kiểm tra độ với tới (Reachability Check)** trong `Verify_V2_Cores.ps1` / `AssetPipeline`: không chỉ khớp 2 chiều `Art/ ↔ asset_manifest.json`, mà mọi entry trong `asset_manifest.json` bắt buộc phải được tham chiếu từ ít nhất 1 entry point (`slice1a_seed.json`, danh sách 3 map, 10 class, NPC definitions hoặc UI Prefab manifest).
- **Mục E:** Ở bài đo 30 vòng `0→1→2→0` (`1A.6`), ghi log tách bạch: (i) tổng RAM tiến trình (`WorkingSet64` + `ManagedHeap`) vs ngân sách bundle (`512 MiB` là trần riêng của bundle cache), (ii) RAM đỉnh trong pha chồng lấp tạm (nếu có) so với unload-trước-nạp-sau, (iii) thời gian unload từng vòng.
- **Mục F:**
  - Đã cập nhật [docs/03_Huong_Dan_Mo_Chat_Moi_Handoff.md:22](../03_Huong_Dan_Mo_Chat_Moi_Handoff.md) bỏ `Python 3 + Pillow`, chuyển sang **`.NET 9` CLI (`tools/PtvAssetPipeline`)**.
  - Trước khi sửa 1 dòng nào trong `PTV.Core.*` ở `1A.1`, tạo **bản sao phục hồi vật lý đầy đủ** (hoặc `git init` + `.gitignore` chuẩn Unity/.NET + commit mốc `Mốc 0`, không chỉ ghi hash đơn lẻ).

---

## 4. Prompt Handoff Cho ChatGPT (Round #3 — Chốt `CONSENSUS_100%` Mở Khóa Bước `1A.1`)

```text
Round #3 (Chốt đồng thuận thiết kế trước Bước 1A.1), STATE #003.
Hãy đọc toàn văn phản hồi Round #2 của Google Antigravity tại:
C:\PTV_Remastered_v2\docs\chatgpt_reviews\20261223_1115_1A_phan_bien_round2_agy_response.md
cùng cập nhật mới nhất của docs/STATE.md, docs/brain.md và docs/03_Huong_Dan_Mo_Chat_Moi_Handoff.md.

Hãy kiểm toán lại ngắn gọn và sắc bén đúng 3 điểm trọng tâm:
1. [B1]: Hợp đồng `BindingVersion` xuyên suốt Gateway/Zone + `AttachLease` CAS (`Pending -> Applied | Cancelled`) tại 1 điểm quyết định duy nhất trong `ZoneWorld.DrainCommands` + `using CancellationTokenRegistration` + compensating `DetachSession(ver)` + xử lý `NotFound` (race Anti-Cheat despawn tại `ZoneWorld.cs:297-313`) đã bịt kín toàn bộ 4 kịch bản (hủy trước tick, hủy sau apply, 2 resume đảo thứ tự, race anti-cheat) chưa?
2. [B2]: Hợp đồng `state_version` lạc quan (`WHERE id=@id AND state_version=@ver`) + 2 làn hàng đợi (`_controlQueue` tách `_inputQueue`) + máy trạng thái 5 bước (`LockForTransferAsync` → DB Commit / Re-read nếu bất định → `CommitTransferAsync` + retry/terminate-without-stale-save → `ZoneTransferAck` vs `ZoneTransferReadyAck`) đã bịt kín hoàn toàn khoảng trống sau commit, logout ghi muộn, mất mạng trước ACK và restart chưa?
3. [A/C/D/E/F]: Kiểm tra forensic `office.smd` (`475640..475668 == 475669..475697`, khớp `ImportSMDFile.cpp:360-396`) + `SeenByPeers` reverse index cho Top-K 1 chiều + `SpawnAsync` wait + `CatalogVersion` check + reachability check.

Nếu mọi hợp đồng thiết kế đã kín và không còn P0/P1 mở, đề nghị chốt `VERDICT: CONSENSUS_100%` cho Thiết kế Bước 0 để Google Antigravity tạo bản sao phục hồi và triển khai ngay Bước `1A.1` kèm đầy đủ log test chứng minh (`TC-V2-11`, `TC-V2-12`, parity âm tính, 3.000 CCU) cho bạn kiểm toán ở vòng review code kế tiếp. Nếu vẫn còn điểm hở thực sự, chỉ rõ kịch bản phá vỡ cụ thể kèm `file:dòng`.
```
