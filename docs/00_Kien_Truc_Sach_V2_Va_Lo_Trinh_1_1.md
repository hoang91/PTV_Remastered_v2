# Đặc Tả Kiến Trúc Sạch PTV Remastered v2 & Lộ Trình 4 Mốc 1:1

## 1. Tại Sao Khởi Tạo `PTV_Remastered_v2`?

Bản thử nghiệm `C:\PTV_Remastered` (v1) đã chứng minh tính khả thi kỹ thuật ở 3 trụ cột khó nhất:
1. Giải mã & chuyển đổi thành công định dạng nhị phân 20 năm tuổi của PTV (`.smd/.smb/.inx/.bmp/.tga`) sang glTF 2.0 không lộn mặt, không xuyên thấu (`70/70` map).
2. Vượt qua trần 500 người chơi/sub-server bằng lõi `.NET 9` Spatial Hash Grid AOI `O(1)` (đạt **3.000 CCU** thực tế ở `~10ms` tick & `~236 MB` RAM).
3. Mã hóa toàn bộ gói tài nguyên bằng VFS `PTV3` AES-256-CBC + HMAC-SHA256 kèm Differential Auto-Updater.

Tuy nhiên, qua 12 vòng phát triển mở rộng rộng (breadth-first) trên v1, dự án tích tụ nợ kỹ thuật lớn:
- Trùng lặp tài nguyên `2×` giữa `data.unity3d` (`472 MB`) và Addressables (`497 MB`) vì nhồi 16 map vào 1 Scene.
- `60/227` file PNG UI bị bỏ rơi làm rác, 8 script Python cook chồng chéo, thư mục `Library` phình `26,1 GB`.
- Gần `7.000` dòng code C# dựng UI tọa độ cứng chồng chéo giữa 3 lớp cửa sổ + `1.362` dòng `PtvOfflinePlayerState` nhân đôi logic Server.
- Nội dung game bị hardcode mẫu (`43` item), cơ chế riêng từng kỹ năng chưa đủ 1:1, và lớp DB PostgreSQL/Redis mới là `Dictionary<>` mô phỏng.

Do đó, **`C:\PTV_Remastered_v2`** được lập sạch hoàn toàn, **CHỈ cấy đúng 3 Lõi Sạch** và áp dụng kỷ luật **Depth-First Vertical Slice**.

---

## 2. Cấu Trúc Thư Mục Chuẩn Của `PTV_Remastered_v2`

```text
C:\PTV_Remastered_v2\
├── README.md                              # Chỉ mục tổng & 6 Luật Sắt Kiến Trúc
├── docs\                                  # Đặc tả kiến trúc & checklist nghiệm thu từng Mốc 1:1
├── tools\
│   └── AssetConverter\                    # [LÕI 1] C++20 x64 (.smd/.smb/.inx/.bmp/.tga -> .glb/.png)
├── server_dotnet\                         # [LÕI 2 + LÕI 3] Pure .NET 9 (0 code gameplay mẫu!)
│   ├── PTV.Core.sln
│   ├── src\
│   │   ├── PTV.Core.Shared\               #   netstandard2.1 — đồng bộ SHA-256 1:1 với Unity 6
│   │   ├── PTV.Core.Zone\                 #   20 Hz Simulation, O(1) SpatialHashGrid, Crowd Throttling, IZoneGameplayModule
│   │   ├── PTV.Core.Gateway\              #   Async TCP, TLS 1.3, Per-IP Rate Limit, TokenBucket, Mobile Resume, Replay Guard
│   │   ├── PTV.Core.LoadBot\              #   3.000-CCU Real TCP Stress Tester
│   │   ├── PTV.Core.VfsPacker\            #   PTV3 AES-256-CBC + HMAC-SHA256 + Anti-Crawl Verifier
│   │   └── PTV.Core.Launcher\             #   Signed Manifest Differential Patcher + Rollback
│   └── tests\
│       └── PTV.Core.Tests\                #   Bộ kiểm thử tự động toàn bộ Lõi 2 & Lõi 3
├── client_unity\                          # Dự án Unity 6 URP sạch (0 script v1, 0 PNG rác, 0 map bake)
│   ├── Packages\manifest.json             #   Tối giản: URP, glTFast, Addressables, InputSystem, uGUI, TestFramework
│   ├── ProjectSettings\                   #   Khóa sẵn AlwaysIncludedShaders (chặn vĩnh viễn lỗi Magenta)
│   └── Assets\PTV\
│       ├── Core\Shared\                   #   Bản đồng bộ SHA-256 từ PTV.Core.Shared
│       ├── Core\Vfs\                      #   Trình giải mã runtime .ptvpak (nối trực tiếp Addressables)
│       ├── Core\Streaming\                #   Kiến trúc nạp/hủy Map động theo từng Zone (không bake vào Scene)
│       ├── UI\Prefabs\                    #   Toàn bộ UI dựng bằng Unity Prefab + CanvasScaler
│       ├── UI\Scripts\                    #   Tách ViewModel (data/events) và View (binding), max ~350 dòng/file
│       ├── Art\                           #   Chỉ sinh bởi 1 Unified Asset Pipeline duy nhất (0 rác)
│       └── Scenes\                        #   Bootstrap.unity siêu nhẹ
├── scripts\
│   └── Verify_V2_Cores.ps1                # Kiểm định tự động trọn bộ 3 Lõi Sạch
└── qa_reports\                            # Lưu log kiểm thử tự động
```

---

## 3. Ranh Giới Kiến Trúc Giữa Core Và Các Mốc Gameplay (Plugin Modular)

Để `ZoneWorld` và `GatewayServer` **không bao giờ phình lại thành monolith 4.000 dòng**:
- **`PTV.Core.Zone`** chỉ lo vòng lặp `20 Hz`, định vị không gian `SpatialHashGrid`, chống hack tốc độ/tọa độ, quản lý AOI (Top-K Max-Heap + Hysteresis + Cold-Start Budget) và phát Snapshot. Mọi nghiệp vụ từng Mốc (Combat, Inventory, Shop, Quest, Party, Clan…) được gắn qua interface **`IZoneGameplayModule`** dưới dạng các project/service tách biệt.
- **`PTV.Core.Gateway`** chỉ lo TCP/TLS 1.3, chống DDoS/Slowloris/Flood, framing nhị phân, Mobile Session Resume, và định tuyến gói tin. Các opcode gameplay của từng Mốc được đăng ký qua handler `IGatewayPacketHandler` thay vì nhồi `switch` 1.600 dòng.
- **`client_unity`** dùng **Prefab UI + `UiWindowManager` duy nhất** + **Addressables Streaming theo Map** + **Data tải từ Server/Catalog sinh từ DB gốc**.

---

## 4. Tiêu Chí Nghiệm Thu 1:1 Cho Từng Mốc (Depth-First)

Một Mốc chỉ được đánh dấu **HOÀN TẤT** khi vượt qua đủ **3 cửa**:
1. **Cửa Kỹ Thuật:** `0 Warning / 0 Error`, `0` file tài nguyên mồ côi, `0` trùng lặp tài nguyên trong bản build, test tự động PASS 100%.
2. **Cửa Kiến Trúc:** Không có script UI >400 dòng, không có logic Offline Mock trùng Server, không có dữ liệu mẫu viết tay thay DB gốc.
3. **Cửa Người Dùng Nghiệm Thu 1:1:** Bạn tự mở `PTV_Remastered_v2` đặt cạnh client `Priston Tale Vietnam` gốc và xác nhận trải nghiệm, giao diện, tương tác của Mốc đó đạt chuẩn 1:1 trước khi mở Mốc tiếp theo.
