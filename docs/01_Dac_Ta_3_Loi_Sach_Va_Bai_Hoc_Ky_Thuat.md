# Đặc Tả 3 Lõi Sạch & Các Bất Biến Kỹ Thuật Cốt Lõi Của PTV

Tài liệu này khóa chặt toàn bộ tri thức kỹ thuật đã được kiểm chứng thực tế từ kho gốc `C:\PTV Source\PTV` và đóng gói vào **3 Lõi Sạch** của `C:\PTV_Remastered_v2`.

---

## 1. Bất Biến Toán Học & Định Dạng Nhị Phân PTV Gốc (Bắt Buộc Ghi Nhớ)

Mọi công cụ chuyển đổi và engine chạy game trong `v2` **bắt buộc** tuân thủ tuyệt đối 6 bất biến sau:

1. **Tỷ lệ không gian (`25 PT = 1m`):**
   - Tọa độ PTV gốc (DirectX 9 Left-Handed) chuyển sang Unity/glTF Right-Handed: `PtvCoordMath.PtToWorldMeters(x, y, z) = (-x/25, y/25, -z/25)`.
   - Điểm spawn chuẩn quảng trường Ricarten (`AddSpawn(2592, -18566)`): tọa độ cục bộ `(0.16, 13.18, -6.88)` trên thảm đỏ-xanh giữa sân Ricarten.
2. **Quy ước mặt trước Địa hình (`D3DCULL_CW` — `QA-017`):**
   - Client PTV gốc render Stage bằng `D3DCULL_CW` (`DXGraphicEngine.cpp:506`). Khi xuất `.smd` sang `.glb` sau phép lật trục Z, **giữ nguyên thứ tự đỉnh `(0, 1, 2)`** để mặt sàn hướng lên `+Y` (`upwardFloorRatio >= 0.70`, Ricarten đạt `85,08%`) và tường hướng ra ngoài. Đảo `(0, 2, 1)` sẽ làm lộn mặt toàn bộ bản đồ!
3. **Quy ước `ZWrite` / `alphaMode` Địa hình (`QA-018`):**
   - PTV đặt mặc định `iBlendType = kBlendAlpha (1)` trên vật liệu đặc. Nếu xuất tất cả sang glTF `"BLEND"` (`ZWrite Off`), mặt nước ở xa sẽ vẽ đè xuyên qua mặt đất phía trước.
   - Quy tắc chuẩn đã khóa trong `GltfExporter.cpp`: chỉ xuất `"BLEND"` cho vật liệu thực sự trong suốt (`Additive`, `Lamp`, `kMatWater`, `transparency > 0.02`); vật liệu đặc xuất `"OPAQUE"` (`ZWrite On`), lá cây/lan can có alpha xuất `"MASK"` (`ZWrite On`).
4. **Giải mã ảnh mã hóa gốc (`'A8'` BMP & `'G8'` TGA — `QA-005`):**
   - Ảnh `.bmp` và `.tga` của PTV mã hóa header bằng chữ ký `'A','8'` / `'G','8'` với phép cộng `c*c`. `ImageDecoder.cpp` đã giải mã chính xác 100% pixel-exact.
5. **Bố cục Struct x86 & Độ chính xác Float IEEE-754 (`QA-001/008/026`):**
   - Hỗ trợ song song cả `RawINXFile32` (`95.268 B`) lẫn `RawINXFileV1_32` (`67.084 B`), cả `SMD Ver 0.62` lẫn `Ver 0.66`.
   - Xuất float ra JSON glTF luôn dùng `std::setprecision(9)` để tọa độ lớn (`Arena.smd`) không lệch `min/max` accessor.
6. **Quy tắc gốc PTV về Gameplay (sẽ dùng ở Mốc 2+):**
   - **Hồi sinh (`Rule 2.3`):** Chết → chờ `10s` → hồi sinh tại điểm hồi sinh của **từng map đang đứng** (không ép về Ricarten).
   - **Kinh nghiệm (`Rule 2.4 — Direction B`):** EXP tính theo **`DMG Dealt` thực tế xả mỗi `1s`** (chống overkill `min(dmg, preHitHp)`, không thưởng EXP lúc giết quái, không chia EXP Party; Bellatra = `0` EXP).
   - **Tốc độ đánh & cast (`skill_attack_speed.md`):** `iMotionLoopSpeed = ((MainFrame + 40 * addSpd) * 80) >> 8` (nhánh nhanh) vs `64 >> 8` (nhánh cổ điển), `iFrameStep = iLoopSpeed + 10`.
   - **Bộ kỹ năng mới:** Luôn dùng **`SkillDBNew` v1100** (10 Class × 20 skill), không dùng bảng skill cũ.

---

## 2. Chi Tiết 3 Lõi Sạch Đang Có Trong `C:\PTV_Remastered_v2`

### Lõi 1 — `PTV Asset Converter` (C++20 x64, `tools/AssetConverter/`)
- **Thành phần:** `SmdParser`, `InxParser`, `ImageDecoder`, `GltfExporter`, `GltfValidator`, `main.cpp`, `ConverterTests.cpp`, `Verify_In_Blender.py`, `build.bat`.
- **Trạng thái đã kiểm chứng:** Biên dịch MSVC `/W4 /WX` (`0W/0E`), **`17/17` test C++ PASS** (bao gồm kiểm chứng bảo mật path-traversal `..`, INT32_MIN BMP, 5000-depth JSON DoS, `Arena.smd`, Ricarten `49.923` faces, Fighter High-LOD `1.341` tris / `64` xương, Hopy `138` tris / `5` xương).
- **Lệnh build & test:**
  ```powershell
  & "C:\PTV_Remastered_v2\tools\AssetConverter\build.bat"
  ```

### Lõi 2 — `.NET 9 High-CCU Network & Spatial AOI Engine` (`server_dotnet/PTV.Core.sln`)
- **`PTV.Core.Shared` (`netstandard2.1`, đồng bộ `SHA-256` 1:1 với `client_unity/Assets/PTV/Core/Shared`):**
  - `World/`: `PtvWorldConstants.cs`, `PtvCoordMath.cs`, `PtvAnimState.cs` (`PtvAnimState` + `PtvCharacterClass`).
  - `Protocol/`: `PacketOpcode.cs` (13 Core opcodes `1..30`), `PacketIO.cs`, `Packets.cs` (có `ExtensionOpcodeValidator` để Mốc 1+ đăng ký opcode `>= 40` mà không sửa Core).
  - `Security/`: `PtvVfsCrypto.cs`, `PtvSecurityPhase4.cs` (`PacketReplayGuard`, `PtvVfsKeyRing`).
- **`PTV.Core.Zone` (`net9.0`):**
  - `SpatialHashGrid` (`O(1)` intrusive, chặn `NaN`/`Inf` & `MaxQueryRadiusCells = 64`).
  - `ZoneWorld` (`20 Hz` cố định, Max-Heap Top-K `MaxVisiblePeers = 40`, AOI Hysteresis `0,72×`, Cold-Start Storm Budget `320`, Movement/Bounds Anti-Cheat).
  - **`IZoneGameplayModule`:** Cổng plugin chính thức (`OnPlayerSpawned`, `OnPlayerDespawning`, `OnValidateAction`, `OnStepTick`) để mọi Mốc gameplay gắn vào từ project riêng.
- **`PTV.Core.Gateway` (`net9.0`):**
  - `ClientSession`: Async TCP framing (chịu phân mảnh 1-byte), **TLS 1.3 / 1.2 (`SslStream`)** chống rò handle, `TokenBucketLimiter` (chặn `NaN`/âm), zero-alloc send-stall watchdog.
  - `GatewayServer`: Per-IP sliding-window rate limit + concurrent cap, Slowloris/Idle sweeper, Mobile Session Resume + persistent `PacketReplayGuard`, atomic slot cap.
  - **`IGatewayPacketHandler`:** Cổng plugin để Mốc 1+ xử lý các opcode `>= 40` sạch sẽ.
- **`PTV.Core.LoadBot` (`net9.0`):** Công cụ stress test `3.000` bot TCP thật (`PeakCCU=3000`, `TickAvg=13,01ms`, `TickP99=26,53ms`, `PeakRAM=228,2MB`, `0` drop/leak).

### Lõi 3 — `PTV3` VFS AES-256 & Differential Launcher
- **`PTV.Core.VfsPacker`:** Đóng gói mọi `.bundle` thành `.ptvpak` (AES-256-CBC + HMAC-SHA256) + `cdn_manifest.json` ký số HMAC chống downgrade + kiểm toán 9 chữ ký ripper & Shannon entropy `>= 7,5 bits/B`.
- **`PTV.Core.Launcher`:** Tải vi sai theo manifest ký số (Fresh → `0 B` No-op → Rollback an toàn khi bị MITM/tamper).
- **Unity Runtime Loader:** `client_unity/Assets/PTV/Core/Vfs/PtvVfsRuntimeLoader.cs` — giải mã trực tiếp `.ptvpak` vào RAM (`AssetBundle.LoadFromMemoryAsync`, trần `256 MB`), không bao giờ lưu file giải mã ra ổ đĩa.

### Lệnh Kiểm Chứng Toàn Bộ 3 Lõi (1 chạm)
```powershell
powershell -ExecutionPolicy Bypass -File "C:\PTV_Remastered_v2\scripts\Verify_V2_Cores.ps1" -Bots 3000 -HoldSeconds 10
```

---

## 3. Danh Sách 6 Sai Lầm Của v1 Tuyệt Đối KHÔNG Được Lặp Lại Ở v2

1. **KHÔNG bake nhiều map vào chung 1 Scene Unity** (gây nhân đôi `2×` giữa `data.unity3d` và Addressables, đẩy EXE lên `1.059 MB`).
2. **KHÔNG viết chế độ Offline Mock (`PtvOfflinePlayerState`)** song song Server (gây nhân đôi code & lệch hành vi Online vs Offline).
3. **KHÔNG dựng UI bằng hàng nghìn dòng C# `new GameObject` tọa độ cứng** (v1 phình tới `~6.800` dòng chồng chéo 3 lớp cửa sổ).
4. **KHÔNG tạo nhiều script Python cook rác** (v1 có 8 script chồng nhau sinh ra `60` PNG mồ côi).
5. **KHÔNG dùng `Dictionary<>` trong RAM giả danh PostgreSQL/Redis.**
6. **KHÔNG hardcode 40–50 item/quái mẫu** và **KHÔNG qua Mốc mới** khi Mốc hiện tại chưa đạt 1:1 thực sự khi người dùng tự chơi thử.
