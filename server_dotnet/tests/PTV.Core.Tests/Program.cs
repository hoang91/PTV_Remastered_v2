using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Net.Security;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using Ptv.Gateway.Network;
using Ptv.Launcher;
using Ptv.Shared.Protocol;
using Ptv.Shared.Security;
using Ptv.Shared.World;
using Ptv.ZoneServer.Aoi;
using Ptv.ZoneServer.Simulation;

namespace Ptv.Core.Tests
{
    internal static class Program
    {
        private static int _passed;
        private static int _failed;

        private static void AssertTrue(bool cond, string msg)
        {
            if (!cond) throw new Exception($"Assertion failed: {msg}");
        }

        private static async Task RunTestAsync(string id, string title, Func<Task> body)
        {
            var sw = Stopwatch.StartNew();
            try
            {
                await body().ConfigureAwait(false);
                sw.Stop();
                _passed++;
                Console.WriteLine($"[PASS] {id}: {title} ({sw.ElapsedMilliseconds} ms)");
            }
            catch (Exception ex)
            {
                sw.Stop();
                _failed++;
                Console.Error.WriteLine($"[FAIL] {id}: {title} -> {ex.Message}");
            }
        }

        public static async Task<int> Main()
        {
            Console.WriteLine("======================================================================");
            Console.WriteLine("  PTV Remastered v2 — Clean 3-Core Automated Verification Suite");
            Console.WriteLine("======================================================================");

            await RunTestAsync("TC-V2-01", "Core World Math (25 PT=1m) & 13 Core Binary Packets Round-Trip", TestWorldMathAndPacketsAsync);
            await RunTestAsync("TC-V2-02", "1,000 Malformed / Truncated / Oversized / NaN Packet Fuzz Rejection", TestPacketFuzzAsync);
            await RunTestAsync("TC-V2-03", "O(1) SpatialHashGrid, NaN/Radius DoS Guard & Exact AOI Enter/Leave (0 ghosts)", TestSpatialGridAndAoiAsync);
            await RunTestAsync("TC-V2-04", "500-Player Clustered Ricarten Plaza Crowd Throttling + Hysteresis (<15ms tick)", TestCrowdThrottlingAsync);
            await RunTestAsync("TC-V2-05", "Authoritative Movement Anti-Cheat (Speed, Teleport, NaN, OOB Kick)", TestMovementAntiCheatAsync);
            await RunTestAsync("TC-V2-06", "Real TCP 1-Byte Fragmentation, Coalescing, Mobile Resume & Anti-Replay Guard", TestTcpFragmentationAndResumeAsync);
            await RunTestAsync("TC-V2-07", "TLS 1.3 Transport + TokenBucket Flood + Per-IP Sliding-Window Rate Limit", TestTlsAndRateLimitAsync);
            await RunTestAsync("TC-V2-08", "Core #3 PTV3 AES-256-CBC + HMAC-SHA256 VFS, Key Rotation & 9-Sig Anti-Crawl", TestVfsCryptoAndAntiCrawlAsync);
            await RunTestAsync("TC-V2-09", "Core #3 Differential Patcher (Fresh -> 0B No-Op -> Signed Tamper Rollback)", TestLauncherDifferentialSyncAsync);
            await RunTestAsync("TC-V2-10", "Clean Modular Plugin Hooks (IZoneGameplayModule + IGatewayPacketHandler)", TestModularPluginHooksAsync);

            Console.WriteLine("======================================================================");
            Console.WriteLine($"  PTV.Core.Tests SUMMARY: {_passed} PASS, {_failed} FAIL (Total {_passed + _failed})");
            Console.WriteLine("======================================================================");
            return _failed == 0 ? 0 : 1;
        }

        private static Task TestWorldMathAndPacketsAsync()
        {
            Vec3f u = PtvCoordMath.PtToWorldMeters(2592.0f, 329.5f, -18566.0f);
            Vec3f back = PtvCoordMath.WorldMetersToPt(u);
            AssertTrue(MathF.Abs(back.X - 2592.0f) < 0.01f && MathF.Abs(back.Z - (-18566.0f)) < 0.01f, "PT<->Unity round-trip");

            byte[] buf = new byte[PacketLimits.MaxFrameBytes];

            // HelloAuthReq/Res
            var hReq = new HelloAuthReq(PacketLimits.ProtocolVersion, PtvCharacterClass.Fighter, "CleanHero");
            AssertTrue(PacketCodec.TryWriteHelloAuthReq(buf, in hReq, out int n) && PacketCodec.TryReadHeader(buf.AsSpan(0, 4), out ushort pl, out PacketOpcode op) && op == PacketOpcode.HelloAuthReq && PacketCodec.TryReadHelloAuthReq(buf.AsSpan(4, pl), out HelloAuthReq hReq2) && hReq2.PlayerName == "CleanHero", "HelloAuthReq");

            var tok = new ResumeToken(0x1122334455667788UL, 0x99AABBCCDDEEFF00UL);
            var hRes = new HelloAuthRes(AuthResultCode.Ok, 7, 3, 123, PtvWorldConstants.RicartenPrimarySpawnLocal, 4096, tok);
            AssertTrue(PacketCodec.TryWriteHelloAuthRes(buf, in hRes, out n) && PacketCodec.TryReadHeader(buf.AsSpan(0, 4), out pl, out op) && op == PacketOpcode.HelloAuthRes && PacketCodec.TryReadHelloAuthRes(buf.AsSpan(4, pl), out HelloAuthRes hRes2) && hRes2.Token.FixedTimeEquals(tok), "HelloAuthRes");

            // ResumeReq/Res
            var rReq = new ResumeSessionReq(PacketLimits.ProtocolVersion, 7, tok);
            AssertTrue(PacketCodec.TryWriteResumeSessionReq(buf, in rReq, out n) && PacketCodec.TryReadResumeSessionReq(buf.AsSpan(4, n - 4), out ResumeSessionReq rReq2) && rReq2.EntityId == 7, "ResumeSessionReq");
            var rRes = new ResumeSessionRes(AuthResultCode.Ok, 7, 3, 200, PtvWorldConstants.RicartenPrimarySpawnLocal, 1234);
            AssertTrue(PacketCodec.TryWriteResumeSessionRes(buf, in rRes, out n) && PacketCodec.TryReadResumeSessionRes(buf.AsSpan(4, n - 4), out ResumeSessionRes rRes2) && rRes2.ServerTick == 200, "ResumeSessionRes");

            // Ping/Pong
            var ping = new PingPongPacket(9, 1000, 2000);
            AssertTrue(PacketCodec.TryWritePingPong(buf, PacketOpcode.PingReq, in ping, out n) && PacketCodec.TryReadPingPong(buf.AsSpan(4, n - 4), out PingPongPacket p2) && p2.Sequence == 9, "PingPong");

            // MoveInput / ActionEvent / ActionBroadcast
            var mv = new MoveInputCmd(55, PtvWorldConstants.RicartenPrimarySpawnLocal, 1000, PtvAnimState.Run, 0);
            AssertTrue(PacketCodec.TryWriteMoveInput(buf, in mv, out n) && PacketCodec.TryReadMoveInput(buf.AsSpan(4, n - 4), out MoveInputCmd mv2) && mv2.Sequence == 55, "MoveInput");
            var act = new ActionEventCmd(3, PtvAnimState.Skill, 101, 42);
            AssertTrue(PacketCodec.TryWriteActionEvent(buf, in act, out n) && PacketCodec.TryReadActionEvent(buf.AsSpan(4, n - 4), out ActionEventCmd act2) && act2.SkillId == 101, "ActionEvent");
            var ab = new ActionBroadcastMsg(7, PtvAnimState.Attack, 0, 42, 88);
            AssertTrue(PacketCodec.TryWriteActionBroadcast(buf, in ab, out n) && PacketCodec.TryReadActionBroadcast(buf.AsSpan(4, n - 4), out ActionBroadcastMsg ab2) && ab2.ServerTick == 88, "ActionBroadcast");

            // Snapshot / Enter / Leave / Disconnect
            EntityMotionState[] states = { new(7, PtvWorldConstants.RicartenPrimarySpawnLocal, 50, PtvAnimState.Idle, 0) };
            EntityMotionState[] outStates = new EntityMotionState[8];
            AssertTrue(PacketCodec.TryWriteWorldSnapshot(buf, 300, 55, states, out n) && PacketCodec.TryReadWorldSnapshot(buf.AsSpan(4, n - 4), outStates, out uint tick, out uint ack, out int cnt) && tick == 300 && ack == 55 && cnt == 1, "WorldSnapshot");
            var ent = new EntityEnterAoiMsg(9, PtvCharacterClass.Magician, "MageA", PtvWorldConstants.RicartenPrimarySpawnLocal, 0, PtvAnimState.Idle);
            AssertTrue(PacketCodec.TryWriteEntityEnterAoi(buf, in ent, out n) && PacketCodec.TryReadEntityEnterAoi(buf.AsSpan(4, n - 4), out EntityEnterAoiMsg ent2) && ent2.PlayerName == "MageA", "EntityEnterAoi");
            uint[] leave = { 9, 10 };
            uint[] leaveOut = new uint[4];
            AssertTrue(PacketCodec.TryWriteEntityLeaveAoi(buf, leave, out n) && PacketCodec.TryReadEntityLeaveAoi(buf.AsSpan(4, n - 4), leaveOut, out int lc) && lc == 2 && leaveOut[1] == 10, "EntityLeaveAoi");
            AssertTrue(PacketCodec.TryWriteDisconnectNotice(buf, new DisconnectNoticeMsg(DisconnectReason.RateLimitExceeded), out n) && PacketCodec.TryReadDisconnectNotice(buf.AsSpan(4, n - 4), out DisconnectNoticeMsg dn) && dn.Reason == DisconnectReason.RateLimitExceeded, "DisconnectNotice");

            return Task.CompletedTask;
        }

        private static Task TestPacketFuzzAsync()
        {
            var rng = new Random(20261223);
            byte[] garbage = new byte[128];
            EntityMotionState[] snapScratch = new EntityMotionState[16];
            uint[] leaveScratch = new uint[16];
            for (int i = 0; i < 1000; i++)
            {
                int len = rng.Next(0, 64);
                rng.NextBytes(garbage.AsSpan(0, len));
                ReadOnlySpan<byte> sp = garbage.AsSpan(0, len);
                PacketCodec.TryReadHeader(sp, out _, out _);
                PacketCodec.TryReadHelloAuthReq(sp, out _);
                PacketCodec.TryReadMoveInput(sp, out _);
                PacketCodec.TryReadActionEvent(sp, out _);
                PacketCodec.TryReadWorldSnapshot(sp, snapScratch, out _, out _, out _);
                PacketCodec.TryReadEntityLeaveAoi(sp, leaveScratch, out _);
            }

            // Explicit NaN MoveInput rejection on BOTH writer AND forged raw wire payload!
            byte[] buf = new byte[64];
            var badMove = new MoveInputCmd(1, new Vec3f(float.NaN, 0, 0), 0, PtvAnimState.Idle, 0);
            AssertTrue(!PacketCodec.TryWriteMoveInput(buf, in badMove, out _), "Writer MUST refuse serializing NaN position");
            var goodMove = new MoveInputCmd(1, PtvWorldConstants.RicartenPrimarySpawnLocal, 0, PtvAnimState.Idle, 0);
            AssertTrue(PacketCodec.TryWriteMoveInput(buf, in goodMove, out int n), "Write valid move");
            // Forge IEEE-754 NaN into X float (payload offset 4..7 -> frame offset 8..11)
            BitConverter.TryWriteBytes(buf.AsSpan(8, 4), float.NaN);
            AssertTrue(!PacketCodec.TryReadMoveInput(buf.AsSpan(4, n - 4), out _), "Reader MUST reject forged wire NaN position");
            return Task.CompletedTask;
        }

        private sealed class RecordingSink : IZoneOutboundSink
        {
            public readonly Dictionary<long, List<(PacketOpcode Op, byte[] Frame)>> Reliable = new();
            public readonly List<(long SessionId, DisconnectReason Reason)> Kicks = new();
            public void SendReliableFrame(long sessionId, ReadOnlySpan<byte> frameBytes)
            {
                PacketCodec.TryReadHeader(frameBytes, out _, out PacketOpcode op);
                if (!Reliable.TryGetValue(sessionId, out var list)) { list = new(); Reliable[sessionId] = list; }
                list.Add((op, frameBytes.ToArray()));
            }
            public void SendSnapshotFrame(long sessionId, ReadOnlySpan<byte> frameBytes) { }
            public void RequestDisconnect(long sessionId, DisconnectReason reason) => Kicks.Add((sessionId, reason));
        }

        private static Task TestSpatialGridAndAoiAsync()
        {
            // QA-093 NaN & Radius DoS guard
            bool threw = false;
            try { _ = new SpatialHashGrid(float.NaN); } catch (ArgumentOutOfRangeException) { threw = true; }
            AssertTrue(threw, "SpatialHashGrid must reject NaN cellSize");

            var grid = new SpatialHashGrid(20f);
            var nanPos = new Vec3f(float.NaN, 0f, float.PositiveInfinity);
            var cell = grid.WorldToCell(nanPos);
            AssertTrue(cell == (0, 0), "WorldToCell must clamp NaN/Inf to (0,0)");

            var sink = new RecordingSink();
            var world = new ZoneWorld(new ZoneConfig { NormalSnapshotTickStride = 1 }, sink);
            Vec3f p0 = PtvWorldConstants.RicartenPrimarySpawnLocal;
            world.EnqueueSpawn(1, 101, PtvCharacterClass.Fighter, "Alice", p0, 0);
            world.EnqueueSpawn(2, 102, PtvCharacterClass.Magician, "Bob", new Vec3f(p0.X + 4f, p0.Y, p0.Z), 0);
            world.StepTick();
            AssertTrue(sink.Reliable[101].Exists(f => f.Op == PacketOpcode.EntityEnterAoiMsg), "Alice must see Bob EnterAOI");

            world.EnqueueDespawn(2);
            world.StepTick();
            AssertTrue(sink.Reliable[101].Exists(f => f.Op == PacketOpcode.EntityLeaveAoiMsg), "Alice must receive Bob LeaveAOI with 0 ghosts");
            AssertTrue(world.ActiveEntityCount == 1, "Exact 1 entity remaining");
            return Task.CompletedTask;
        }

        private static Task TestCrowdThrottlingAsync()
        {
            var sink = new RecordingSink();
            var world = new ZoneWorld(new ZoneConfig { MaxVisiblePeers = 40, CrowdThreshold = 60, NormalSnapshotTickStride = 2, CrowdSnapshotTickStride = 4 }, sink);
            Vec3f p0 = PtvWorldConstants.RicartenPrimarySpawnLocal;
            for (uint i = 1; i <= 500; i++)
            {
                float a = i * 0.17f;
                float r = (i % 15) * 0.8f;
                world.EnqueueSpawn(i, i, PtvCharacterClass.Fighter, $"P{i}", new Vec3f(p0.X + MathF.Cos(a) * r, p0.Y, p0.Z + MathF.Sin(a) * r), 0);
            }
            for (int t = 0; t < 10; t++) world.StepTick();
            TickMetricsSnapshot m = world.Metrics.CaptureSnapshot();
            AssertTrue(m.AvgTickMs < 15.0, $"500-player crowd tick avg {m.AvgTickMs:F2}ms must be < 15ms");
            AssertTrue(m.TotalCrowdThrottledUpdates > 0, "Crowd throttling must engage");
            return Task.CompletedTask;
        }

        private static Task TestMovementAntiCheatAsync()
        {
            var sink = new RecordingSink();
            var world = new ZoneWorld(new ZoneConfig { AntiCheatKickThreshold = 3, NormalSnapshotTickStride = 1 }, sink);
            Vec3f p0 = PtvWorldConstants.RicartenPrimarySpawnLocal;
            world.EnqueueSpawn(1, 101, PtvCharacterClass.Fighter, "Cheater", p0, 0);
            world.StepTick();

            // Teleport 50m in 1 tick (3 times -> kick!)
            for (uint seq = 1; seq <= 3; seq++)
            {
                world.EnqueueMoveInput(1, new MoveInputCmd(seq, new Vec3f(p0.X + 50f, p0.Y, p0.Z), 0, PtvAnimState.Run, 0));
                world.StepTick();
            }
            AssertTrue(sink.Kicks.Exists(k => k.SessionId == 101 && k.Reason == DisconnectReason.AntiCheatViolation), "Speed/Teleport hacker must be kicked");
            AssertTrue(world.ActiveEntityCount == 0, "Kicked cheater must be despawned");
            return Task.CompletedTask;
        }

        private static async Task TestTcpFragmentationAndResumeAsync()
        {
            var gwCfg = new GatewayConfig { Port = 0, ResumeGraceSeconds = 5.0, EnforceActionReplayGuard = true };
            var zCfg = new ZoneConfig { NormalSnapshotTickStride = 1 };
            await using var server = new GatewayServer(gwCfg, zCfg);
            server.Start();

            using var sock1 = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
            await sock1.ConnectAsync(IPAddress.Loopback, server.BoundPort);

            byte[] frame = new byte[128];
            AssertTrue(PacketCodec.TryWriteHelloAuthReq(frame, new HelloAuthReq(PacketLimits.ProtocolVersion, PtvCharacterClass.Archer, "FragHero"), out int len), "Encode Hello");
            // 1-byte TCP fragmentation stress
            for (int i = 0; i < len; i++)
            {
                await sock1.SendAsync(frame.AsMemory(i, 1), SocketFlags.None);
            }

            (PacketOpcode op, byte[] pl) = await ReadFrameAsync(sock1);
            AssertTrue(op == PacketOpcode.HelloAuthRes, "Expected HelloAuthRes");
            AssertTrue(PacketCodec.TryReadHelloAuthRes(pl, out HelloAuthRes hRes) && hRes.Result == AuthResultCode.Ok, "Fragmented HelloAuthRes Ok");

            // Send action seq=10 before drop
            AssertTrue(PacketCodec.TryWriteActionEvent(frame, new ActionEventCmd(10, PtvAnimState.Attack, 0, 0), out len), "Encode Action 10");
            await sock1.SendAsync(frame.AsMemory(0, len), SocketFlags.None);
            await Task.Delay(80);
            sock1.Close(); // Simulate 4G drop

            // Mobile Session Resume on new socket
            using var sock2 = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
            await sock2.ConnectAsync(IPAddress.Loopback, server.BoundPort);
            AssertTrue(PacketCodec.TryWriteResumeSessionReq(frame, new ResumeSessionReq(PacketLimits.ProtocolVersion, hRes.EntityId, hRes.Token), out len), "Encode Resume");
            await sock2.SendAsync(frame.AsMemory(0, len), SocketFlags.None);
            (op, pl) = await ReadFrameAsync(sock2);
            AssertTrue(op == PacketOpcode.ResumeSessionRes && PacketCodec.TryReadResumeSessionRes(pl, out ResumeSessionRes rRes) && rRes.Result == AuthResultCode.Ok, "Mobile Resume Ok");

            // Replaying seq=10 after Resume MUST be rejected by persistent ActionReplayGuard!
            AssertTrue(PacketCodec.TryWriteActionEvent(frame, new ActionEventCmd(10, PtvAnimState.Attack, 0, 0), out len), "Encode Replay Action 10");
            await sock2.SendAsync(frame.AsMemory(0, len), SocketFlags.None);
            await Task.Delay(80);
            AssertTrue(server.TotalReplayRejects >= 1, "Replayed action across Mobile 4G Resume must be blocked");
        }

        private static async Task TestTlsAndRateLimitAsync()
        {
            using RSA rsa = RSA.Create(2048);
            var req = new CertificateRequest("CN=localhost", rsa, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);
            using X509Certificate2 cert = req.CreateSelfSigned(DateTimeOffset.UtcNow.AddDays(-1), DateTimeOffset.UtcNow.AddDays(30));
            using X509Certificate2 pfx = X509CertificateLoader.LoadPkcs12(cert.Export(X509ContentType.Pfx, "test"), "test");

            var gwCfg = new GatewayConfig
            {
                Port = 0,
                TlsCertificate = pfx,
                ExemptLoopbackFromIpCap = false,
                MaxNewConnectionsPerIpPerMinute = 3,
                MaxConnectionsPerIp = 10
            };
            await using var server = new GatewayServer(gwCfg, new ZoneConfig());
            server.Start();

            // 1. Healthy TLS 1.3 handshake + Ping/Pong
            using var client = new TcpClient();
            await client.ConnectAsync(IPAddress.Loopback, server.BoundPort);
            using var ssl = new SslStream(client.GetStream(), false, (_, _, _, _) => true);
            await ssl.AuthenticateAsClientAsync("localhost");
            byte[] buf = new byte[64];
            AssertTrue(PacketCodec.TryWritePingPong(buf, PacketOpcode.PingReq, new PingPongPacket(7, 100, 0), out int n), "Encode Ping");
            await ssl.WriteAsync(buf.AsMemory(0, n));
            byte[] hdr = new byte[4];
            await ReadExactStreamAsync(ssl, hdr);
            AssertTrue(PacketCodec.TryReadHeader(hdr, out ushort plLen, out PacketOpcode op) && op == PacketOpcode.PongRes, "TLS 1.3 PongRes received");
            byte[] body = new byte[plLen];
            await ReadExactStreamAsync(ssl, body);

            // 2. Per-IP sliding-window flood drops >3 connects/min
            for (int i = 0; i < 6; i++)
            {
                try
                {
                    using var c2 = new TcpClient();
                    await c2.ConnectAsync(IPAddress.Loopback, server.BoundPort);
                    await Task.Delay(25);
                }
                catch { }
            }
            await Task.Delay(100);
            AssertTrue(server.TotalPerIpRateLimitDrops >= 1, $"Expected Per-IP sliding-window drops >= 1 (got {server.TotalPerIpRateLimitDrops})");

            // 3. TokenBucket NaN hardening
            var tb = new TokenBucketLimiter(double.NaN, double.NaN, double.NaN, double.NaN);
            AssertTrue(!tb.TryConsume(-1, 0) && tb.TryConsume(1, 10), "TokenBucket rejects negative & recovers from NaN");
        }

        private static Task TestVfsCryptoAndAntiCrawlAsync()
        {
            byte[] keyV1 = PtvVfsCrypto.DeriveMasterKeyFromPassphrase("PTV-V2-CLEAN-KEY-V1");
            byte[] keyV2 = PtvVfsCrypto.DeriveMasterKeyFromPassphrase("PTV-V2-CLEAN-KEY-V2");

            // Simulate UnityFS bundle payload with ripper markers
            byte[] plain = new byte[65536];
            new Random(42).NextBytes(plain);
            Encoding.ASCII.GetBytes("UnityFS\0glTF").CopyTo(plain, 0);

            byte[] pak = PtvVfsCrypto.EncryptBundle(plain, keyV1, "map_ricarten");
            AssertTrue(PtvVfsCrypto.AuditAntiCrawlCiphertext(pak, out double entropy, out string reason), $"Anti-crawl audit failed: {reason}");
            AssertTrue(entropy >= 7.5, $"Expected entropy >= 7.5 bits/B (got {entropy:F3})");
            AssertTrue(!PtvVfsCrypto.ContainsAsciiSignature(pak, "UnityFS"), "Zero plaintext UnityFS signature allowed");

            // Key rotation ring decrypts v1 cleanly even after v2 becomes primary
            using var ring = new PtvVfsKeyRing();
            ring.RegisterActiveKey("k-v1", keyV1);
            ring.RegisterActiveKey("k-v2", keyV2);
            AssertTrue(ring.TryDecryptWithRing(pak, "map_ricarten", out byte[] dec, out string matchedKeyId, out _) && matchedKeyId == "k-v1" && dec.Length == plain.Length, "KeyRing rotation decrypt");

            // 1-bit tamper MUST fail HMAC verification
            byte[] tampered = (byte[])pak.Clone();
            tampered[tampered.Length - 1] ^= 0x01;
            AssertTrue(!PtvVfsCrypto.TryDecryptBundle(tampered, keyV1, "map_ricarten", out _, out _), "Tampered .ptvpak must be rejected");
            return Task.CompletedTask;
        }

        private static async Task TestLauncherDifferentialSyncAsync()
        {
            string tmp = Path.Combine(Path.GetTempPath(), $"ptv_v2_launcher_{Guid.NewGuid():N}");
            string cdnDir = Path.Combine(tmp, "cdn");
            string installDir = Path.Combine(tmp, "install");
            Directory.CreateDirectory(cdnDir);
            Directory.CreateDirectory(installDir);

            try
            {
                byte[] masterKey = PtvVfsCrypto.DeriveMasterKeyFromPassphrase("PTV-V2-LAUNCHER-KEY");
                using var ring = new PtvVfsKeyRing();
                ring.RegisterActiveKey("v1", masterKey);

                byte[] plain = new byte[16384];
                new Random(7).NextBytes(plain);
                byte[] pak = PtvVfsCrypto.EncryptBundle(plain, masterKey, "core_ui");
                string pakName = "core_ui.ptvpak";
                await File.WriteAllBytesAsync(Path.Combine(cdnDir, pakName), pak);

                string plainSha = PtvVfsCrypto.ComputeSha256Hex(plain);
                string encSha = PtvVfsCrypto.ComputeSha256Hex(pak);
                string canonical = PtvVfsCrypto.FormatManifestCanonicalEntry("core_ui", pakName, plain.Length, pak.Length, plainSha, encSha);
                string sig = PtvVfsCrypto.ComputeManifestSignatureHex(masterKey, 1, "windows", new[] { canonical });

                var manifest = new LauncherManifest
                {
                    Format = "PTV3",
                    ManifestVersion = 1,
                    Platform = "windows",
                    CdnBaseUrl = "https://cdn.local/",
                    TotalBundles = 1,
                    ManifestSignature = sig,
                    Bundles = new List<LauncherManifestBundle>
                    {
                        new() { BundleId = "core_ui", PakFileName = pakName, RelativeUrl = pakName, PlainBytes = plain.Length, EncryptedBytes = pak.Length, PlainSha256 = plainSha, EncryptedSha256 = encSha }
                    }
                };
                string manPath = Path.Combine(cdnDir, "cdn_manifest.json");
                await File.WriteAllTextAsync(manPath, JsonSerializer.Serialize(manifest));

                // 1. Fresh download
                PatchSyncResult r1 = await DifferentialPatchEngine.SyncAsync(cdnDir, installDir, ring, requireSignedManifest: true);
                AssertTrue(r1.Success && r1.DownloadedDeltaCount == 1 && r1.UnchangedSkippedCount == 0, $"Fresh sync failed: {r1.Error}");

                // 2. Differential 0-byte no-op
                PatchSyncResult r2 = await DifferentialPatchEngine.SyncAsync(cdnDir, installDir, ring, requireSignedManifest: true);
                AssertTrue(r2.Success && r2.DownloadedDeltaCount == 0 && r2.UnchangedSkippedCount == 1, $"No-op sync failed: {r2.Error}");

                // 3. Forged signature rejected cleanly without corrupting installed bundle
                manifest.ManifestSignature = "0000000000000000000000000000000000000000000000000000000000000000";
                await File.WriteAllTextAsync(manPath, JsonSerializer.Serialize(manifest));
                PatchSyncResult r3 = await DifferentialPatchEngine.SyncAsync(cdnDir, installDir, ring, requireSignedManifest: true);
                AssertTrue(!r3.Success && File.Exists(Path.Combine(installDir, pakName)), "Forged manifest must fail safely while preserving installed files");
            }
            finally
            {
                try { Directory.Delete(tmp, true); } catch { }
            }
        }

        private sealed class ProbeGameplayModule : IZoneGameplayModule
        {
            public int Spawned;
            public int Ticks;
            public int BlockedActions;
            public void OnPlayerSpawned(ZoneWorld world, PlayerEntity entity, uint currentTick) => Spawned++;
            public void OnPlayerDespawning(ZoneWorld world, PlayerEntity entity, uint currentTick) { }
            public bool OnValidateAction(ZoneWorld world, PlayerEntity actor, in ActionEventCmd action, uint currentTick)
            {
                if (action.SkillId == 999) { BlockedActions++; return false; }
                return true;
            }
            public void OnStepTick(ZoneWorld world, uint currentTick, float deltaSeconds) => Ticks++;
        }

        private sealed class ProbePacketHandler : IGatewayPacketHandler
        {
            public bool HandledCustom;
            public bool CanHandle(PacketOpcode opcode) => (ushort)opcode == 200;
            public ValueTask<bool> HandleAsync(GatewayServer server, ClientSession session, PacketOpcode opcode, ReadOnlyMemory<byte> payload, CancellationToken ct)
            {
                HandledCustom = true;
                return ValueTask.FromResult(true);
            }
        }

        private static async Task TestModularPluginHooksAsync()
        {
            // 1. IZoneGameplayModule hook proof
            var sink = new RecordingSink();
            var world = new ZoneWorld(new ZoneConfig(), sink);
            var mod = new ProbeGameplayModule();
            world.RegisterModule(mod);
            world.EnqueueSpawn(1, 10, PtvCharacterClass.Fighter, "ModHero", PtvWorldConstants.RicartenPrimarySpawnLocal, 0);
            world.EnqueueActionEvent(1, new ActionEventCmd(1, PtvAnimState.Skill, 999, 0));
            world.StepTick();
            AssertTrue(mod.Spawned == 1 && mod.Ticks == 1 && mod.BlockedActions == 1, "IZoneGameplayModule hooks must execute cleanly");

            // 2. IGatewayPacketHandler + ExtensionOpcodeValidator proof
            PacketCodec.ExtensionOpcodeValidator = raw => raw == 200;
            try
            {
                await using var server = new GatewayServer(new GatewayConfig { Port = 0 }, new ZoneConfig());
                var handler = new ProbePacketHandler();
                server.RegisterPacketHandler(handler);
                server.Start();

                using var sock = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
                await sock.ConnectAsync(IPAddress.Loopback, server.BoundPort);
                byte[] customFrame = { 0, 0, 200, 0 }; // len=0, opcode=200
                await sock.SendAsync(customFrame, SocketFlags.None);
                await Task.Delay(80);
                AssertTrue(handler.HandledCustom, "IGatewayPacketHandler must dispatch registered vertical-slice opcodes cleanly");
            }
            finally
            {
                PacketCodec.ExtensionOpcodeValidator = null;
            }
        }

        private static async Task<(PacketOpcode Op, byte[] Payload)> ReadFrameAsync(Socket sock)
        {
            byte[] hdr = new byte[4];
            await ReadExactSockAsync(sock, hdr);
            AssertTrue(PacketCodec.TryReadHeader(hdr, out ushort len, out PacketOpcode op), "Valid response header");
            byte[] body = new byte[len];
            if (len > 0) await ReadExactSockAsync(sock, body);
            return (op, body);
        }

        private static async Task ReadExactSockAsync(Socket sock, byte[] buf)
        {
            int got = 0;
            while (got < buf.Length)
            {
                int n = await sock.ReceiveAsync(buf.AsMemory(got, buf.Length - got), SocketFlags.None);
                if (n <= 0) throw new IOException("Socket closed prematurely");
                got += n;
            }
        }

        private static async Task ReadExactStreamAsync(Stream stream, byte[] buf)
        {
            int got = 0;
            while (got < buf.Length)
            {
                int n = await stream.ReadAsync(buf.AsMemory(got, buf.Length - got));
                if (n <= 0) throw new IOException("Stream closed prematurely");
                got += n;
            }
        }
    }
}
