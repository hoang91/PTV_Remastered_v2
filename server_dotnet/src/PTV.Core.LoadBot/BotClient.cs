using System;
using System.Buffers;
using System.Diagnostics;
using System.Net.Sockets;
using System.Threading;
using System.Threading.Tasks;
using Ptv.Shared.Protocol;
using Ptv.Shared.World;

namespace Ptv.LoadBot
{
    public sealed class BotStats
    {
        public long ConnectedCount;
        public long AuthOkCount;
        public long FailedConnectCount;
        public long UnexpectedDisconnectCount;
        public long MovePacketsSent;
        public long ActionPacketsSent;
        public long SnapshotsReceived;
        public long EnterAoiReceived;
        public long LeaveAoiReceived;
        public long PongsReceived;
        public long TotalRttMsSum;
        public long MaxRttMs;
        public long MaxVisiblePeersSeen;
        public long ProtocolDecodeErrors;

        public void RecordRtt(long rttMs)
        {
            Interlocked.Increment(ref PongsReceived);
            Interlocked.Add(ref TotalRttMsSum, rttMs);
            long prev = Volatile.Read(ref MaxRttMs);
            while (rttMs > prev)
            {
                long old = Interlocked.CompareExchange(ref MaxRttMs, rttMs, prev);
                if (old == prev) break;
                prev = old;
            }
        }

        public void RecordVisiblePeers(int peerCount)
        {
            long prev = Volatile.Read(ref MaxVisiblePeersSeen);
            while (peerCount > prev)
            {
                long old = Interlocked.CompareExchange(ref MaxVisiblePeersSeen, peerCount, prev);
                if (old == prev) break;
                prev = old;
            }
        }
    }

    /// <summary>
    /// Real async TCP load bot speaking the exact PTV.Shared binary protocol.
    /// Connects, authenticates, walks smoothly within Ricarten Town, triggers periodic attacks/pings,
    /// parses server snapshots/AOI frames, and cleanly disconnects when signaled.
    /// </summary>
    public sealed class BotClient
    {
        private readonly int _botIndex;
        private readonly string _host;
        private readonly int _port;
        private readonly int _moveIntervalMs;
        private readonly BotStats _stats;

        private Socket? _socket;
        private uint _entityId;
        private Vec3f _pos;
        private float _yawDeg;
        private float _headingRad;
        private uint _moveSeq;
        private uint _actionSeq;
        private uint _pingSeq;

        public uint EntityId => _entityId;
        public bool IsAuthenticated { get; private set; }

        public BotClient(int botIndex, string host, int port, int moveIntervalMs, BotStats stats)
        {
            _botIndex = botIndex;
            _host = host;
            _port = port;
            _moveIntervalMs = Math.Max(50, moveIntervalMs);
            _stats = stats;
            _headingRad = (botIndex * 1.6180339887f) % (MathF.PI * 2.0f);
            _yawDeg = PtvCoordMath.NormalizeDegrees(_headingRad * (180.0f / MathF.PI));
        }

        public async Task<bool> ConnectAndAuthAsync(CancellationToken ct)
        {
            var sock = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
            sock.NoDelay = true;
            try
            {
                await sock.ConnectAsync(_host, _port, ct).ConfigureAwait(false);
                _socket = sock;
                Interlocked.Increment(ref _stats.ConnectedCount);

                byte[] txBuf = ArrayPool<byte>.Shared.Rent(128);
                try
                {
                    var req = new HelloAuthReq(
                        PacketLimits.ProtocolVersion,
                        (PtvCharacterClass)((_botIndex % 10) + 1),
                        $"Bot_{_botIndex:D4}");
                    if (!PacketCodec.TryWriteHelloAuthReq(txBuf, in req, out int len))
                    {
                        Interlocked.Increment(ref _stats.FailedConnectCount);
                        sock.Dispose();
                        _socket = null;
                        return false;
                    }
                    await SendAllAsync(sock, txBuf.AsMemory(0, len), ct).ConfigureAwait(false);
                }
                finally
                {
                    ArrayPool<byte>.Shared.Return(txBuf);
                }

                // Wait for HelloAuthRes frame
                byte[] rxBuf = ArrayPool<byte>.Shared.Rent(256);
                try
                {
                    if (!await ReceiveExactAsync(sock, rxBuf.AsMemory(0, PacketLimits.HeaderBytes), ct).ConfigureAwait(false))
                    {
                        Interlocked.Increment(ref _stats.FailedConnectCount);
                        sock.Dispose();
                        _socket = null;
                        return false;
                    }
                    if (!PacketCodec.TryReadHeader(rxBuf.AsSpan(0, PacketLimits.HeaderBytes), out ushort payloadLen, out PacketOpcode op)
                        || op != PacketOpcode.HelloAuthRes
                        || payloadLen > rxBuf.Length)
                    {
                        Interlocked.Increment(ref _stats.FailedConnectCount);
                        sock.Dispose();
                        _socket = null;
                        return false;
                    }
                    if (!await ReceiveExactAsync(sock, rxBuf.AsMemory(0, payloadLen), ct).ConfigureAwait(false))
                    {
                        Interlocked.Increment(ref _stats.FailedConnectCount);
                        sock.Dispose();
                        _socket = null;
                        return false;
                    }
                    if (!PacketCodec.TryReadHelloAuthRes(rxBuf.AsSpan(0, payloadLen), out HelloAuthRes res)
                        || res.Result != AuthResultCode.Ok)
                    {
                        Interlocked.Increment(ref _stats.FailedConnectCount);
                        sock.Dispose();
                        _socket = null;
                        return false;
                    }

                    _entityId = res.EntityId;
                    _pos = res.SpawnPos;
                    IsAuthenticated = true;
                    Interlocked.Increment(ref _stats.AuthOkCount);
                    return true;
                }
                finally
                {
                    ArrayPool<byte>.Shared.Return(rxBuf);
                }
            }
            catch
            {
                Interlocked.Increment(ref _stats.FailedConnectCount);
                try { sock.Dispose(); } catch { }
                _socket = null;
                return false;
            }
        }

        public async Task RunActiveLoopAsync(CancellationToken runCt)
        {
            Socket? sock = _socket;
            if (sock == null || !IsAuthenticated) return;

            Task recvTask = ReceiveLoopAsync(sock, runCt);
            Task sendTask = SendLoopAsync(sock, runCt);

            await Task.WhenAll(recvTask, sendTask).ConfigureAwait(false);
        }

        public async Task CleanDisconnectAsync()
        {
            Socket? sock = _socket;
            _socket = null;
            if (sock == null) return;

            try
            {
                byte[] buf = ArrayPool<byte>.Shared.Rent(16);
                try
                {
                    if (PacketCodec.TryWriteDisconnectNotice(buf, new DisconnectNoticeMsg(DisconnectReason.ClientRequested), out int len))
                    {
                        using var cts = new CancellationTokenSource(500);
                        await SendAllAsync(sock, buf.AsMemory(0, len), cts.Token).ConfigureAwait(false);
                    }
                }
                finally
                {
                    ArrayPool<byte>.Shared.Return(buf);
                }
            }
            catch
            {
            }

            try { sock.Shutdown(SocketShutdown.Both); } catch { }
            try { sock.Close(); } catch { }
            try { sock.Dispose(); } catch { }
        }

        private async Task SendLoopAsync(Socket sock, CancellationToken ct)
        {
            byte[] txBuf = ArrayPool<byte>.Shared.Rent(128);
            int stepCounter = 0;

            try
            {
                // Stagger initial delay so all 3,000 bots don't fire on the exact same millisecond
                int initialJitter = (_botIndex * 17) % _moveIntervalMs;
                if (initialJitter > 0)
                {
                    await Task.Delay(initialJitter, ct).ConfigureAwait(false);
                }

                float dtSec = _moveIntervalMs / 1000.0f;
                const float walkSpeedMps = 4.2f;

                while (!ct.IsCancellationRequested)
                {
                    stepCounter++;

                    // Smooth walking curve inside Ricarten bounds
                    _headingRad += 0.14f;
                    float dx = MathF.Cos(_headingRad) * walkSpeedMps * dtSec;
                    float dz = MathF.Sin(_headingRad) * walkSpeedMps * dtSec;
                    Vec3f next = PtvCoordMath.ClampToRicartenBounds(new Vec3f(_pos.X + dx, _pos.Y, _pos.Z + dz));
                    if (MathF.Abs(next.X - (_pos.X + dx)) > 0.01f || MathF.Abs(next.Z - (_pos.Z + dz)) > 0.01f)
                    {
                        _headingRad += MathF.PI; // Bounce smoothly off town bounds
                    }
                    _pos = next;
                    _yawDeg = PtvCoordMath.NormalizeDegrees(_headingRad * (180.0f / MathF.PI));

                    var move = new MoveInputCmd(
                        ++_moveSeq,
                        _pos,
                        PtvCoordMath.QuantizeYawDegrees(_yawDeg),
                        PtvAnimState.Run,
                        0);

                    if (PacketCodec.TryWriteMoveInput(txBuf, in move, out int len))
                    {
                        await SendAllAsync(sock, txBuf.AsMemory(0, len), ct).ConfigureAwait(false);
                        Interlocked.Increment(ref _stats.MovePacketsSent);
                    }

                    // Occasional Attack/Skill action (~every 20 moves)
                    if ((stepCounter + _botIndex) % 25 == 0)
                    {
                        var act = new ActionEventCmd(++_actionSeq, PtvAnimState.Attack, 1, 0);
                        if (PacketCodec.TryWriteActionEvent(txBuf, in act, out int actLen))
                        {
                            await SendAllAsync(sock, txBuf.AsMemory(0, actLen), ct).ConfigureAwait(false);
                            Interlocked.Increment(ref _stats.ActionPacketsSent);
                        }
                    }

                    // Periodic RTT ping (~every 15 moves)
                    if ((stepCounter + _botIndex) % 15 == 0)
                    {
                        long nowMs = (long)((Stopwatch.GetTimestamp() * 1000.0) / Stopwatch.Frequency);
                        var ping = new PingPongPacket(++_pingSeq, nowMs, 0);
                        if (PacketCodec.TryWritePingPong(txBuf, PacketOpcode.PingReq, in ping, out int pLen))
                        {
                            await SendAllAsync(sock, txBuf.AsMemory(0, pLen), ct).ConfigureAwait(false);
                        }
                    }

                    await Task.Delay(_moveIntervalMs, ct).ConfigureAwait(false);
                }
            }
            catch (OperationCanceledException)
            {
            }
            catch
            {
                if (!ct.IsCancellationRequested)
                {
                    Interlocked.Increment(ref _stats.UnexpectedDisconnectCount);
                }
            }
            finally
            {
                ArrayPool<byte>.Shared.Return(txBuf);
            }
        }

        private async Task ReceiveLoopAsync(Socket sock, CancellationToken ct)
        {
            byte[] rxBuf = ArrayPool<byte>.Shared.Rent(PacketLimits.MaxFrameBytes * 2);
            EntityMotionState[] snapScratch = new EntityMotionState[PacketLimits.MaxSnapshotEntities];
            uint[] leaveScratch = new uint[PacketLimits.MaxLeaveEntities];
            int buffered = 0;

            try
            {
                while (!ct.IsCancellationRequested)
                {
                    int got = await sock.ReceiveAsync(rxBuf.AsMemory(buffered, rxBuf.Length - buffered), SocketFlags.None, ct).ConfigureAwait(false);
                    if (got <= 0)
                    {
                        if (!ct.IsCancellationRequested)
                        {
                            Interlocked.Increment(ref _stats.UnexpectedDisconnectCount);
                        }
                        break;
                    }

                    buffered += got;
                    int offset = 0;
                    while (buffered - offset >= PacketLimits.HeaderBytes)
                    {
                        if (!PacketCodec.TryReadHeader(rxBuf.AsSpan(offset, PacketLimits.HeaderBytes), out ushort payloadLen, out PacketOpcode op))
                        {
                            Interlocked.Increment(ref _stats.ProtocolDecodeErrors);
                            return;
                        }
                        int total = PacketLimits.HeaderBytes + payloadLen;
                        if (buffered - offset < total)
                        {
                            break;
                        }

                        ReadOnlySpan<byte> payload = rxBuf.AsSpan(offset + PacketLimits.HeaderBytes, payloadLen);
                        offset += total;

                        switch (op)
                        {
                            case PacketOpcode.WorldSnapshotMsg:
                                if (PacketCodec.TryReadWorldSnapshot(payload, snapScratch, out _, out _, out int count))
                                {
                                    Interlocked.Increment(ref _stats.SnapshotsReceived);
                                    if (count > 0) _stats.RecordVisiblePeers(count - 1);
                                }
                                else
                                {
                                    Interlocked.Increment(ref _stats.ProtocolDecodeErrors);
                                }
                                break;
                            case PacketOpcode.EntityEnterAoiMsg:
                                if (PacketCodec.TryReadEntityEnterAoi(payload, out _))
                                    Interlocked.Increment(ref _stats.EnterAoiReceived);
                                else
                                    Interlocked.Increment(ref _stats.ProtocolDecodeErrors);
                                break;
                            case PacketOpcode.EntityLeaveAoiMsg:
                                if (PacketCodec.TryReadEntityLeaveAoi(payload, leaveScratch, out _))
                                    Interlocked.Increment(ref _stats.LeaveAoiReceived);
                                else
                                    Interlocked.Increment(ref _stats.ProtocolDecodeErrors);
                                break;
                            case PacketOpcode.PongRes:
                                if (PacketCodec.TryReadPingPong(payload, out PingPongPacket pong))
                                {
                                    long nowMs = (long)((Stopwatch.GetTimestamp() * 1000.0) / Stopwatch.Frequency);
                                    long rtt = Math.Max(0, nowMs - pong.ClientTimestampMs);
                                    _stats.RecordRtt(rtt);
                                }
                                break;
                            case PacketOpcode.ActionBroadcastMsg:
                                PacketCodec.TryReadActionBroadcast(payload, out _);
                                break;
                            case PacketOpcode.DisconnectNoticeMsg:
                                if (!ct.IsCancellationRequested)
                                {
                                    Interlocked.Increment(ref _stats.UnexpectedDisconnectCount);
                                }
                                return;
                        }
                    }

                    if (offset > 0)
                    {
                        int rem = buffered - offset;
                        if (rem > 0) Buffer.BlockCopy(rxBuf, offset, rxBuf, 0, rem);
                        buffered = rem;
                    }
                }
            }
            catch (OperationCanceledException)
            {
            }
            catch
            {
                if (!ct.IsCancellationRequested)
                {
                    Interlocked.Increment(ref _stats.UnexpectedDisconnectCount);
                }
            }
            finally
            {
                ArrayPool<byte>.Shared.Return(rxBuf);
            }
        }

        private static async Task SendAllAsync(Socket sock, ReadOnlyMemory<byte> data, CancellationToken ct)
        {
            int sent = 0;
            while (sent < data.Length)
            {
                int n = await sock.SendAsync(data.Slice(sent), SocketFlags.None, ct).ConfigureAwait(false);
                if (n <= 0) throw new SocketException();
                sent += n;
            }
        }

        private static async Task<bool> ReceiveExactAsync(Socket sock, Memory<byte> buffer, CancellationToken ct)
        {
            int read = 0;
            while (read < buffer.Length)
            {
                int n = await sock.ReceiveAsync(buffer.Slice(read), SocketFlags.None, ct).ConfigureAwait(false);
                if (n <= 0) return false;
                read += n;
            }
            return true;
        }
    }
}
