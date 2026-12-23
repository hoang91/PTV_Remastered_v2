using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Threading;
using System.Threading.Tasks;
using Ptv.Shared.Protocol;
using Ptv.Shared.Security;
using Ptv.Shared.World;
using Ptv.ZoneServer.Simulation;

namespace Ptv.Gateway.Network
{
    public readonly struct GatewayMetricsSnapshot
    {
        public readonly int BoundPort;
        public readonly long TotalAccepted;
        public readonly int ActiveConnections;
        public readonly int PeakActiveConnections;
        public readonly int ActiveLogicalSessions;
        public readonly long TotalAuthOk;
        public readonly long TotalResumesOk;
        public readonly long TotalResumesRejected;
        public readonly long TotalRateLimitKicks;
        public readonly long TotalProtocolErrorKicks;
        public readonly long TotalPacketsReceived;
        public readonly long TotalPacketsSent;
        public readonly long TotalBytesReceived;
        public readonly long TotalBytesSent;
        public readonly double WorkingSetMb;
        public readonly double ManagedHeapMb;
        public readonly TickMetricsSnapshot Zone;

        public GatewayMetricsSnapshot(
            int boundPort, long totalAccepted, int activeConnections, int peakActiveConnections,
            int activeLogicalSessions, long totalAuthOk, long totalResumesOk, long totalResumesRejected,
            long totalRateLimitKicks, long totalProtocolErrorKicks, long totalPacketsReceived,
            long totalPacketsSent, long totalBytesReceived, long totalBytesSent,
            double workingSetMb, double managedHeapMb, TickMetricsSnapshot zone)
        {
            BoundPort = boundPort;
            TotalAccepted = totalAccepted;
            ActiveConnections = activeConnections;
            PeakActiveConnections = peakActiveConnections;
            ActiveLogicalSessions = activeLogicalSessions;
            TotalAuthOk = totalAuthOk;
            TotalResumesOk = totalResumesOk;
            TotalResumesRejected = totalResumesRejected;
            TotalRateLimitKicks = totalRateLimitKicks;
            TotalProtocolErrorKicks = totalProtocolErrorKicks;
            TotalPacketsReceived = totalPacketsReceived;
            TotalPacketsSent = totalPacketsSent;
            TotalBytesReceived = totalBytesReceived;
            TotalBytesSent = totalBytesSent;
            WorkingSetMb = workingSetMb;
            ManagedHeapMb = managedHeapMb;
            Zone = zone;
        }
    }

    /// <summary>
    /// Pure High-CCU Async TCP + TLS 1.3 Gateway Server:
    /// - Per-IP sliding-window connection rate limit &amp; concurrent ceiling
    /// - Per-connection TokenBucket flood protection, Slowloris/Idle/SendStall sweeper
    /// - Mobile Session Resume with persistent 64-bit sliding-window Anti-Replay Guard
    /// - Extensible IGatewayPacketHandler dispatch for vertical-slice gameplay modules
    /// </summary>
    public sealed class GatewayServer : IZoneOutboundSink, IAsyncDisposable
    {
        private sealed class LogicalPlayerSession
        {
            public readonly uint EntityId;
            public readonly ResumeToken Token;
            public readonly PtvCharacterClass CharacterClass;
            public readonly string PlayerName;
            public readonly object SyncRoot = new();
            public readonly PacketReplayGuard ActionReplayGuard = new();

            public long CurrentSessionId;
            public bool IsConnected;
            public bool IsTerminating;
            public long DetachedTimestamp;

            public LogicalPlayerSession(uint entityId, ResumeToken token, PtvCharacterClass cls, string name, long sessionId)
            {
                EntityId = entityId;
                Token = token;
                CharacterClass = cls;
                PlayerName = name;
                CurrentSessionId = sessionId;
                IsConnected = true;
            }
        }

        private readonly GatewayConfig _config;
        private readonly ZoneWorld _zone;
        private readonly List<IGatewayPacketHandler> _handlers = new();
        private readonly ConcurrentDictionary<long, ClientSession> _activeSockets = new();
        private readonly ConcurrentDictionary<uint, LogicalPlayerSession> _logicalSessions = new();

        private const int MaxTrackedRateLimitIps = 16384;
        private readonly object _ipGate = new();
        private readonly Dictionary<IPAddress, int> _connectionsPerIp = new();
        private readonly Dictionary<IPAddress, Queue<long>> _newConnWindowPerIp = new();

        private long _totalIdleTimeoutKicks;
        private long _totalPerIpLimitDrops;
        private long _totalPerIpRateLimitDrops;
        private long _totalReplayRejects;

        public long TotalIdleTimeoutKicks => Volatile.Read(ref _totalIdleTimeoutKicks);
        public long TotalPerIpLimitDrops => Volatile.Read(ref _totalPerIpLimitDrops);
        public long TotalPerIpRateLimitDrops => Volatile.Read(ref _totalPerIpRateLimitDrops);
        public long TotalReplayRejects => Volatile.Read(ref _totalReplayRejects);

        private Socket? _listenSocket;
        private CancellationTokenSource? _runCts;
        private Task? _acceptTask;
        private Task? _zoneTask;
        private Task? _sweeperTask;

        private long _nextSessionId;
        private int _nextEntityId;
        private int _reservedLogicalSlots;
        private long _totalAccepted;
        private int _activeConnectionCount;
        private int _peakActiveConnections;
        private long _totalAuthOk;
        private long _totalResumesOk;
        private long _totalResumesRejected;
        private long _totalRateLimitKicks;
        private long _totalProtocolErrorKicks;
        private long _totalPacketsReceived;
        private long _totalPacketsSent;
        private long _totalBytesReceived;
        private long _totalBytesSent;

        public int BoundPort { get; private set; }
        public ZoneWorld Zone => _zone;
        public int ActiveConnectionCount => Volatile.Read(ref _activeConnectionCount);
        public int ActiveLogicalSessionCount => _logicalSessions.Count;

        public GatewayServer(GatewayConfig gatewayConfig, ZoneConfig zoneConfig)
        {
            _config = gatewayConfig ?? throw new ArgumentNullException(nameof(gatewayConfig));
            _zone = new ZoneWorld(zoneConfig ?? throw new ArgumentNullException(nameof(zoneConfig)), this);
        }

        public void RegisterPacketHandler(IGatewayPacketHandler handler)
        {
            if (handler == null) throw new ArgumentNullException(nameof(handler));
            _handlers.Add(handler);
        }

        public void Start()
        {
            if (_listenSocket != null) throw new InvalidOperationException("GatewayServer already started.");

            IPAddress bindIp = IPAddress.Parse(_config.BindAddress);
            var listener = new Socket(bindIp.AddressFamily, SocketType.Stream, ProtocolType.Tcp);
            listener.SetSocketOption(SocketOptionLevel.Socket, SocketOptionName.ReuseAddress, true);
            listener.NoDelay = true;
            listener.Bind(new IPEndPoint(bindIp, _config.Port));
            listener.Listen(_config.ListenBacklog);

            BoundPort = ((IPEndPoint)listener.LocalEndPoint!).Port;
            _listenSocket = listener;
            _runCts = new CancellationTokenSource();
            CancellationToken ct = _runCts.Token;

            _zoneTask = Task.Run(() => _zone.RunLoopAsync(ct), ct);
            _acceptTask = Task.Run(() => AcceptLoopAsync(ct), ct);
            _sweeperTask = Task.Run(() => SessionSweeperLoopAsync(ct), ct);
        }

        public async Task StopAsync()
        {
            if (_runCts == null) return;

            try { _runCts.Cancel(); } catch { }
            try { _listenSocket?.Close(); } catch { }

            foreach (var kv in _activeSockets)
            {
                kv.Value.Close(DisconnectReason.ServerShutdown, sendNotice: false);
            }

            try
            {
                await Task.WhenAll(
                    _acceptTask ?? Task.CompletedTask,
                    _zoneTask ?? Task.CompletedTask,
                    _sweeperTask ?? Task.CompletedTask).ConfigureAwait(false);
            }
            catch
            {
            }

            foreach (var kv in _activeSockets) kv.Value.Dispose();
            _activeSockets.Clear();

            foreach (var kv in _logicalSessions) _zone.EnqueueDespawn(kv.Key);
            _logicalSessions.Clear();
            Interlocked.Exchange(ref _reservedLogicalSlots, 0);
            lock (_ipGate)
            {
                _connectionsPerIp.Clear();
                _newConnWindowPerIp.Clear();
            }
            _zone.StepTick();

            _listenSocket?.Dispose();
            _listenSocket = null;
            _runCts.Dispose();
            _runCts = null;
        }

        public ValueTask DisposeAsync() => new(StopAsync());

        // --- IZoneOutboundSink ---
        public void SendReliableFrame(long sessionId, ReadOnlySpan<byte> frameBytes)
        {
            if (_activeSockets.TryGetValue(sessionId, out ClientSession? session) && session.HandshakeComplete)
            {
                session.TryEnqueueReliable(frameBytes);
            }
        }

        public void SendSnapshotFrame(long sessionId, ReadOnlySpan<byte> frameBytes)
        {
            if (_activeSockets.TryGetValue(sessionId, out ClientSession? session) && session.HandshakeComplete)
            {
                session.TryEnqueueSnapshot(frameBytes);
            }
        }

        public void RequestDisconnect(long sessionId, DisconnectReason reason)
        {
            if (_activeSockets.TryGetValue(sessionId, out ClientSession? session))
            {
                session.MarkCleanDisconnectRequested();
                session.Close(reason, sendNotice: true);
            }
        }

        internal void RecordPacketReceived() => Interlocked.Increment(ref _totalPacketsReceived);
        internal void RecordBytesReceived(int bytes) => Interlocked.Add(ref _totalBytesReceived, bytes);
        internal void RecordPacketsSent(int count, int bytes)
        {
            Interlocked.Add(ref _totalPacketsSent, count);
            Interlocked.Add(ref _totalBytesSent, bytes);
        }
        internal void RecordRateLimitKick() => Interlocked.Increment(ref _totalRateLimitKicks);
        internal void RecordProtocolErrorKick() => Interlocked.Increment(ref _totalProtocolErrorKicks);

        public GatewayMetricsSnapshot CaptureMetrics()
        {
            using var proc = Process.GetCurrentProcess();
            double workingSetMb = proc.WorkingSet64 / (1024.0 * 1024.0);
            double managedHeapMb = GC.GetTotalMemory(false) / (1024.0 * 1024.0);

            return new GatewayMetricsSnapshot(
                BoundPort,
                Interlocked.Read(ref _totalAccepted),
                Volatile.Read(ref _activeConnectionCount),
                Volatile.Read(ref _peakActiveConnections),
                _logicalSessions.Count,
                Interlocked.Read(ref _totalAuthOk),
                Interlocked.Read(ref _totalResumesOk),
                Interlocked.Read(ref _totalResumesRejected),
                Interlocked.Read(ref _totalRateLimitKicks),
                Interlocked.Read(ref _totalProtocolErrorKicks),
                Interlocked.Read(ref _totalPacketsReceived),
                Interlocked.Read(ref _totalPacketsSent),
                Interlocked.Read(ref _totalBytesReceived),
                Interlocked.Read(ref _totalBytesSent),
                workingSetMb,
                managedHeapMb,
                _zone.Metrics.CaptureSnapshot());
        }

        private async Task AcceptLoopAsync(CancellationToken ct)
        {
            Socket listener = _listenSocket!;
            while (!ct.IsCancellationRequested)
            {
                Socket clientSocket;
                try
                {
                    clientSocket = await listener.AcceptAsync(ct).ConfigureAwait(false);
                }
                catch (OperationCanceledException) { break; }
                catch (SocketException) { if (ct.IsCancellationRequested) break; continue; }
                catch (ObjectDisposedException) { break; }

                if (Volatile.Read(ref _activeConnectionCount) >= _config.MaxConnections)
                {
                    try { clientSocket.Close(); clientSocket.Dispose(); } catch { }
                    continue;
                }

                IPAddress? remoteIp = (clientSocket.RemoteEndPoint as IPEndPoint)?.Address;
                bool trackedIp = false;
                if (remoteIp != null && !(_config.ExemptLoopbackFromIpCap && IPAddress.IsLoopback(remoteIp)))
                {
                    bool checkRate = _config.MaxNewConnectionsPerIpPerMinute > 0;
                    bool checkConc = _config.MaxConnectionsPerIp > 0;
                    if (checkRate || checkConc)
                    {
                        lock (_ipGate)
                        {
                            if (checkRate)
                            {
                                long nowTs = Stopwatch.GetTimestamp();
                                long cutoffTs = nowTs - Stopwatch.Frequency * 60L;
                                if (!_newConnWindowPerIp.TryGetValue(remoteIp, out Queue<long>? q))
                                {
                                    if (_newConnWindowPerIp.Count >= MaxTrackedRateLimitIps) PruneExpiredRateWindowsLocked(cutoffTs);
                                    q = new Queue<long>(8);
                                    _newConnWindowPerIp[remoteIp] = q;
                                }
                                while (q.Count > 0 && q.Peek() < cutoffTs) q.Dequeue();
                                if (q.Count >= _config.MaxNewConnectionsPerIpPerMinute)
                                {
                                    Interlocked.Increment(ref _totalPerIpRateLimitDrops);
                                    try { clientSocket.Close(); clientSocket.Dispose(); } catch { }
                                    continue;
                                }
                                if (checkConc)
                                {
                                    _connectionsPerIp.TryGetValue(remoteIp, out int curIpCount);
                                    if (curIpCount >= _config.MaxConnectionsPerIp)
                                    {
                                        Interlocked.Increment(ref _totalPerIpLimitDrops);
                                        try { clientSocket.Close(); clientSocket.Dispose(); } catch { }
                                        continue;
                                    }
                                    _connectionsPerIp[remoteIp] = curIpCount + 1;
                                    trackedIp = true;
                                }
                                q.Enqueue(nowTs);
                            }
                            else if (checkConc)
                            {
                                _connectionsPerIp.TryGetValue(remoteIp, out int curIpCount);
                                if (curIpCount >= _config.MaxConnectionsPerIp)
                                {
                                    Interlocked.Increment(ref _totalPerIpLimitDrops);
                                    try { clientSocket.Close(); clientSocket.Dispose(); } catch { }
                                    continue;
                                }
                                _connectionsPerIp[remoteIp] = curIpCount + 1;
                                trackedIp = true;
                            }
                        }
                    }
                }

                clientSocket.NoDelay = true;
                long sessionId = Interlocked.Increment(ref _nextSessionId);
                Interlocked.Increment(ref _totalAccepted);
                UpdatePeakConnections(Interlocked.Increment(ref _activeConnectionCount));

                var session = new ClientSession(sessionId, clientSocket, this, _config, trackedIp ? remoteIp : null);
                _activeSockets[sessionId] = session;
                _ = HandleConnectionLifecycleAsync(session, ct);
            }
        }

        private void PruneExpiredRateWindowsLocked(long cutoffTs)
        {
            List<IPAddress>? toRemove = null;
            IPAddress? oldestIp = null;
            long oldestTs = long.MaxValue;
            foreach (var kv in _newConnWindowPerIp)
            {
                Queue<long> q = kv.Value;
                while (q.Count > 0 && q.Peek() < cutoffTs) q.Dequeue();
                if (q.Count == 0) { toRemove ??= new List<IPAddress>(64); toRemove.Add(kv.Key); }
                else if (q.Peek() < oldestTs) { oldestTs = q.Peek(); oldestIp = kv.Key; }
            }
            if (toRemove != null)
            {
                for (int i = 0; i < toRemove.Count; i++) _newConnWindowPerIp.Remove(toRemove[i]);
            }
            if (_newConnWindowPerIp.Count >= MaxTrackedRateLimitIps && oldestIp != null) _newConnWindowPerIp.Remove(oldestIp);
        }

        private async Task HandleConnectionLifecycleAsync(ClientSession session, CancellationToken ct)
        {
            try
            {
                await session.RunAsync(ct).ConfigureAwait(false);
            }
            finally
            {
                _activeSockets.TryRemove(session.SessionId, out _);
                Interlocked.Decrement(ref _activeConnectionCount);
                if (session.RemoteIp != null)
                {
                    lock (_ipGate)
                    {
                        if (_connectionsPerIp.TryGetValue(session.RemoteIp, out int ipCnt))
                        {
                            if (ipCnt <= 1) _connectionsPerIp.Remove(session.RemoteIp);
                            else _connectionsPerIp[session.RemoteIp] = ipCnt - 1;
                        }
                    }
                }

                uint entityId = session.BoundEntityId;
                if (entityId != 0 && _logicalSessions.TryGetValue(entityId, out LogicalPlayerSession? record))
                {
                    bool shouldDespawnImmediately = false;
                    bool shouldDetach = false;
                    lock (record.SyncRoot)
                    {
                        if (record.CurrentSessionId == session.SessionId && !record.IsTerminating)
                        {
                            record.IsConnected = false;
                            record.DetachedTimestamp = Stopwatch.GetTimestamp();
                            if (session.CleanDisconnectRequested || _config.ResumeGraceSeconds <= 0.0)
                            {
                                record.IsTerminating = true;
                                shouldDespawnImmediately = true;
                            }
                            else
                            {
                                shouldDetach = true;
                            }
                        }
                    }

                    if (shouldDespawnImmediately && _logicalSessions.TryRemove(entityId, out _))
                    {
                        ReleaseLogicalSlot();
                        _zone.EnqueueDespawn(entityId);
                    }
                    else if (shouldDetach)
                    {
                        _zone.EnqueueDetachSession(entityId, session.SessionId);
                    }
                }

                session.Dispose();
            }
        }

        internal async Task<bool> HandleInboundPacketAsync(
            ClientSession session,
            PacketOpcode opcode,
            ReadOnlyMemory<byte> payloadMem,
            CancellationToken ct)
        {
            switch (opcode)
            {
                case PacketOpcode.PingReq:
                {
                    if (!PacketCodec.TryReadPingPong(payloadMem.Span, out PingPongPacket ping))
                    {
                        RecordProtocolErrorKick();
                        session.Close(DisconnectReason.ProtocolError, sendNotice: true);
                        return false;
                    }
                    var pong = new PingPongPacket(ping.Sequence, ping.ClientTimestampMs, DateTimeOffset.UtcNow.ToUnixTimeMilliseconds());
                    Span<byte> frame = stackalloc byte[32];
                    if (PacketCodec.TryWritePingPong(frame, PacketOpcode.PongRes, in pong, out int len))
                    {
                        session.TryEnqueueReliable(frame.Slice(0, len));
                    }
                    return true;
                }

                case PacketOpcode.HelloAuthReq:
                {
                    if (session.BoundEntityId != 0)
                    {
                        RecordProtocolErrorKick();
                        session.Close(DisconnectReason.ProtocolError, sendNotice: true);
                        return false;
                    }
                    if (!PacketCodec.TryReadHelloAuthReq(payloadMem.Span, out HelloAuthReq req))
                    {
                        RecordProtocolErrorKick();
                        session.Close(DisconnectReason.ProtocolError, sendNotice: true);
                        return false;
                    }
                    if (req.ProtocolVersion != PacketLimits.ProtocolVersion)
                    {
                        await RejectHelloAsync(session, AuthResultCode.VersionMismatch, DisconnectReason.ProtocolError, ct).ConfigureAwait(false);
                        return false;
                    }
                    string trimmedName = req.PlayerName.Trim();
                    if (trimmedName.Length == 0 || !IsSafePlayerName(trimmedName))
                    {
                        await RejectHelloAsync(session, AuthResultCode.InvalidName, DisconnectReason.ProtocolError, ct).ConfigureAwait(false);
                        return false;
                    }
                    if (!TryReserveLogicalSlot())
                    {
                        await RejectHelloAsync(session, AuthResultCode.ServerFull, DisconnectReason.ProtocolError, ct).ConfigureAwait(false);
                        return false;
                    }

                    uint entityId = (uint)Interlocked.Increment(ref _nextEntityId);
                    ResumeToken token = GenerateResumeToken();
                    Vec3f spawnPos = ComputeSpawnPosition(entityId);
                    ushort spawnYaw = (ushort)((entityId * 7919u) & 0xFFFFu);

                    var record = new LogicalPlayerSession(entityId, token, req.CharacterClass, trimmedName, session.SessionId);
                    _logicalSessions[entityId] = record;
                    session.BoundEntityId = entityId;
                    Interlocked.Increment(ref _totalAuthOk);

                    var res = new HelloAuthRes(AuthResultCode.Ok, entityId, _zone.Config.MapId, _zone.CurrentTick, spawnPos, spawnYaw, token);
                    Span<byte> frame = stackalloc byte[96];
                    if (PacketCodec.TryWriteHelloAuthRes(frame, in res, out int len))
                    {
                        session.TryEnqueueReliable(frame.Slice(0, len));
                    }
                    session.HandshakeComplete = true;
                    _zone.EnqueueSpawn(entityId, session.SessionId, req.CharacterClass, trimmedName, spawnPos, spawnYaw, _zone.Config.MapId);
                    return true;
                }

                case PacketOpcode.ResumeSessionReq:
                {
                    if (session.BoundEntityId != 0 || !PacketCodec.TryReadResumeSessionReq(payloadMem.Span, out ResumeSessionReq req))
                    {
                        RecordProtocolErrorKick();
                        session.Close(DisconnectReason.ProtocolError, sendNotice: true);
                        return false;
                    }
                    if (!_logicalSessions.TryGetValue(req.EntityId, out LogicalPlayerSession? record) || record == null || !record.Token.FixedTimeEquals(req.Token))
                    {
                        Interlocked.Increment(ref _totalResumesRejected);
                        await RejectResumeAsync(session, AuthResultCode.InvalidResumeToken, DisconnectReason.InvalidResumeToken, ct).ConfigureAwait(false);
                        return false;
                    }

                    long previousSessionId = 0;
                    lock (record.SyncRoot)
                    {
                        if (record.IsTerminating)
                        {
                            Interlocked.Increment(ref _totalResumesRejected);
                            return false;
                        }
                        previousSessionId = record.CurrentSessionId;
                        record.CurrentSessionId = session.SessionId;
                        record.IsConnected = true;
                        record.DetachedTimestamp = 0;
                    }

                    if (previousSessionId != 0 && previousSessionId != session.SessionId && _activeSockets.TryGetValue(previousSessionId, out ClientSession? oldSock))
                    {
                        oldSock.Close(DisconnectReason.SessionReplaced, sendNotice: true);
                    }

                    session.BoundEntityId = req.EntityId;
                    ZoneWorld.AttachResult attached = await _zone.AttachSessionAsync(req.EntityId, session.SessionId, ct).ConfigureAwait(false);
                    if (!attached.Found)
                    {
                        Interlocked.Increment(ref _totalResumesRejected);
                        await RejectResumeAsync(session, AuthResultCode.SessionExpired, DisconnectReason.InvalidResumeToken, ct).ConfigureAwait(false);
                        return false;
                    }

                    Interlocked.Increment(ref _totalResumesOk);
                    var res = new ResumeSessionRes(AuthResultCode.Ok, req.EntityId, attached.MapId, attached.ServerTick, attached.Position, attached.YawQuantized);
                    Span<byte> frame = stackalloc byte[64];
                    if (PacketCodec.TryWriteResumeSessionRes(frame, in res, out int len))
                    {
                        session.TryEnqueueReliable(frame.Slice(0, len));
                    }
                    session.HandshakeComplete = true;
                    return true;
                }

                case PacketOpcode.MoveInputCmd:
                {
                    if (session.BoundEntityId == 0 || !PacketCodec.TryReadMoveInput(payloadMem.Span, out MoveInputCmd move))
                    {
                        RecordProtocolErrorKick();
                        session.Close(DisconnectReason.ProtocolError, sendNotice: true);
                        return false;
                    }
                    _zone.EnqueueMoveInput(session.BoundEntityId, in move);
                    return true;
                }

                case PacketOpcode.ActionEventCmd:
                {
                    if (session.BoundEntityId == 0 || !PacketCodec.TryReadActionEvent(payloadMem.Span, out ActionEventCmd action))
                    {
                        RecordProtocolErrorKick();
                        session.Close(DisconnectReason.ProtocolError, sendNotice: true);
                        return false;
                    }
                    if (_config.EnforceActionReplayGuard && _logicalSessions.TryGetValue(session.BoundEntityId, out LogicalPlayerSession? lr))
                    {
                        lock (lr.SyncRoot)
                        {
                            if (!lr.ActionReplayGuard.TryAccept(action.Sequence))
                            {
                                Interlocked.Increment(ref _totalReplayRejects);
                                return true;
                            }
                        }
                    }
                    _zone.EnqueueActionEvent(session.BoundEntityId, in action);
                    return true;
                }

                case PacketOpcode.DisconnectNoticeMsg:
                {
                    session.MarkCleanDisconnectRequested();
                    session.Close(DisconnectReason.ClientRequested, sendNotice: false);
                    return false;
                }

                default:
                {
                    for (int i = 0; i < _handlers.Count; i++)
                    {
                        if (_handlers[i].CanHandle(opcode))
                        {
                            return await _handlers[i].HandleAsync(this, session, opcode, payloadMem, ct).ConfigureAwait(false);
                        }
                    }
                    RecordProtocolErrorKick();
                    session.Close(DisconnectReason.ProtocolError, sendNotice: true);
                    return false;
                }
            }
        }

        private async Task SessionSweeperLoopAsync(CancellationToken ct)
        {
            while (!ct.IsCancellationRequested)
            {
                try { await Task.Delay(500, ct).ConfigureAwait(false); }
                catch (OperationCanceledException) { break; }

                long now = Stopwatch.GetTimestamp();

                if (_config.PreAuthTimeoutSeconds > 0.0 || _config.IdleTimeoutSeconds > 0.0 || _config.SendTimeoutMs > 0)
                {
                    foreach (var kv in _activeSockets)
                    {
                        ClientSession s = kv.Value;
                        if (s.IsClosed) continue;
                        if (_config.SendTimeoutMs > 0 && s.IsSendStalled(now, _config.SendTimeoutMs))
                        {
                            Interlocked.Increment(ref _totalIdleTimeoutKicks);
                            s.MarkCleanDisconnectRequested();
                            s.Close(DisconnectReason.SlowClientBackpressure, sendNotice: false);
                            continue;
                        }
                        if (s.BoundEntityId == 0 && _config.PreAuthTimeoutSeconds > 0.0)
                        {
                            double connSec = (now - s.ConnectedTimestamp) / (double)Stopwatch.Frequency;
                            if (connSec >= _config.PreAuthTimeoutSeconds)
                            {
                                Interlocked.Increment(ref _totalIdleTimeoutKicks);
                                s.Close(DisconnectReason.IdleTimeout, sendNotice: true);
                            }
                        }
                        else if (s.BoundEntityId != 0 && _config.IdleTimeoutSeconds > 0.0)
                        {
                            double idleSec = (now - s.LastInboundTimestamp) / (double)Stopwatch.Frequency;
                            if (idleSec >= _config.IdleTimeoutSeconds)
                            {
                                Interlocked.Increment(ref _totalIdleTimeoutKicks);
                                s.MarkCleanDisconnectRequested();
                                s.Close(DisconnectReason.IdleTimeout, sendNotice: true);
                            }
                        }
                    }
                }

                double graceSec = _config.ResumeGraceSeconds;
                foreach (var kv in _logicalSessions)
                {
                    LogicalPlayerSession rec = kv.Value;
                    bool expired = false;
                    lock (rec.SyncRoot)
                    {
                        if (!rec.IsConnected && !rec.IsTerminating)
                        {
                            double detachedSec = (now - rec.DetachedTimestamp) / (double)Stopwatch.Frequency;
                            if (detachedSec >= graceSec)
                            {
                                rec.IsTerminating = true;
                                expired = true;
                            }
                        }
                    }
                    if (expired && _logicalSessions.TryRemove(kv.Key, out _))
                    {
                        ReleaseLogicalSlot();
                        _zone.EnqueueDespawn(kv.Key);
                    }
                }
            }
        }

        private bool TryReserveLogicalSlot()
        {
            while (true)
            {
                int cur = Volatile.Read(ref _reservedLogicalSlots);
                if (cur >= _zone.Config.MaxEntities) return false;
                if (Interlocked.CompareExchange(ref _reservedLogicalSlots, cur + 1, cur) == cur) return true;
            }
        }

        private void ReleaseLogicalSlot() => Interlocked.Decrement(ref _reservedLogicalSlots);

        private Vec3f ComputeSpawnPosition(uint entityId)
        {
            Vec3f plaza = PtvWorldConstants.RicartenPrimarySpawnLocal;
            if (entityId <= (uint)_config.PlazaSpawnCap)
            {
                float angle = (entityId * 2.3999632f) % (MathF.PI * 2.0f);
                float radius = MathF.Min(18.0f, 1.5f + MathF.Sqrt(entityId) * 0.78f);
                return PtvCoordMath.ClampToRicartenBounds(new Vec3f(plaza.X + MathF.Cos(angle) * radius, plaza.Y, plaza.Z + MathF.Sin(angle) * radius));
            }
            uint idx = entityId - (uint)_config.PlazaSpawnCap;
            int col = (int)(idx % 36);
            int row = (int)(idx / 36);
            return PtvCoordMath.ClampToRicartenBounds(new Vec3f(-155.0f + col * 8.6f, plaza.Y, -155.0f + (row % 36) * 8.6f));
        }

        private static bool IsSafePlayerName(string name)
        {
            for (int i = 0; i < name.Length; i++)
            {
                if (char.IsControl(name[i])) return false;
            }
            return true;
        }

        private static ResumeToken GenerateResumeToken()
        {
            Span<byte> buf = stackalloc byte[PacketLimits.ResumeTokenBytes];
            RandomNumberGenerator.Fill(buf);
            ulong lo = BitConverter.ToUInt64(buf.Slice(0, 8));
            ulong hi = BitConverter.ToUInt64(buf.Slice(8, 8));
            return new ResumeToken(lo, hi);
        }

        private static async Task RejectHelloAsync(ClientSession session, AuthResultCode code, DisconnectReason reason, CancellationToken ct)
        {
            var res = new HelloAuthRes(code, 0, 0, 0, default, 0, default);
            byte[] buf = new byte[96];
            if (PacketCodec.TryWriteHelloAuthRes(buf, in res, out int len))
            {
                await session.SendFinalFrameAndCloseAsync(buf.AsMemory(0, len), reason, ct).ConfigureAwait(false);
            }
            else session.Close(reason, sendNotice: false);
        }

        private static async Task RejectResumeAsync(ClientSession session, AuthResultCode code, DisconnectReason reason, CancellationToken ct)
        {
            var res = new ResumeSessionRes(code, 0, 0, 0, default, 0);
            byte[] buf = new byte[64];
            if (PacketCodec.TryWriteResumeSessionRes(buf, in res, out int len))
            {
                await session.SendFinalFrameAndCloseAsync(buf.AsMemory(0, len), reason, ct).ConfigureAwait(false);
            }
            else session.Close(reason, sendNotice: false);
        }

        private void UpdatePeakConnections(int current)
        {
            while (true)
            {
                int prev = Volatile.Read(ref _peakActiveConnections);
                if (current <= prev) return;
                if (Interlocked.CompareExchange(ref _peakActiveConnections, current, prev) == prev) return;
            }
        }
    }
}
