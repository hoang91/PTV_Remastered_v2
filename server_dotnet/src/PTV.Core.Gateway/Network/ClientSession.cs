using System;
using System.Buffers;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net.Security;
using System.Net.Sockets;
using System.Security.Authentication;
using System.Threading;
using System.Threading.Tasks;
using Ptv.Shared.Protocol;
using Ptv.Shared.Security;

namespace Ptv.Gateway.Network
{
    /// <summary>
    /// High-CCU async TCP session with:
    /// - Arbitrary TCP stream framing (handles 1-byte fragmentation and multi-frame coalescing)
    /// - Zero-OOM coalescing outbound writer (latest WorldSnapshot overwrites stale unsent snapshot)
    /// - Pooled buffers (ArrayPool&lt;byte&gt;) with guaranteed return on dispose
    /// - Per-connection TokenBucketLimiter for flood protection
    /// </summary>
    public sealed class ClientSession : IDisposable
    {
        private readonly struct PooledFrame
        {
            public readonly byte[] Buffer;
            public readonly int Length;

            public PooledFrame(byte[] buffer, int length)
            {
                Buffer = buffer;
                Length = length;
            }
        }

        private readonly Socket _socket;
        private readonly GatewayServer _server;
        private readonly GatewayConfig _config;
        private readonly TokenBucketLimiter _limiter;
        private readonly CancellationTokenSource _cts = new();
        // Phase 5: Optional TLS 1.3 / 1.2 SslStream (null on high-CCU local plaintext path -> zero overhead!)
        private SslStream? _tlsStream;

        private readonly object _sendLock = new();
        private readonly Queue<PooledFrame> _reliableQueue = new(16);
        private int _reliableQueuedBytes;
        private byte[]? _latestSnapshotBuffer;
        private int _latestSnapshotLength;
        private readonly SemaphoreSlim _sendSignal = new(0, 1);
        private bool _sendSignaled;

        private int _closed;
        private int _disposed;
        // QA-083: Zero-alloc writer ownership flag preventing RunSendLoopAsync and SendFinalFrameAndCloseAsync from interleaving on _socket
        private int _socketWriteActive;
        private volatile bool _cleanDisconnectRequested;

        public long SessionId { get; }
        public System.Net.IPAddress? RemoteIp { get; }
        public uint AuthenticatedAccountId;
        public uint BoundEntityId;
        public uint BoundCharacterId;
        // QA-038: Gate ZoneWorld outbound frames until HelloAuthRes/ResumeSessionRes is queued first
        public volatile bool HandshakeComplete;
        public int FailedAuthAttempts;
        public int RegistrationAttempts;
        // Phase 4.3: Per-session zero-allocation 64-bit sliding-window anti-replay guard
        public readonly PacketReplayGuard ActionReplayGuard = new();
        public long ConnectedTimestamp { get; }
        private long _lastInboundTimestamp;
        private long _pendingSendStartTimestamp;
        public long LastInboundTimestamp => Volatile.Read(ref _lastInboundTimestamp);
        public bool IsClosed => Volatile.Read(ref _closed) != 0;
        public bool CleanDisconnectRequested => _cleanDisconnectRequested;

        /// <summary>
        /// QA-066: Zero-allocation send-stall watchdog checked by GatewayServer.SessionSweeperLoopAsync.
        /// Detects TCP zero-window black-hole slow-readers without allocating a per-send CancellationTokenSource.
        /// </summary>
        public bool IsSendStalled(long nowTimestamp, int timeoutMs)
        {
            if (timeoutMs <= 0 || IsClosed) return false;
            long start = Volatile.Read(ref _pendingSendStartTimestamp);
            if (start == 0) return false;
            double elapsedMs = (nowTimestamp - start) * 1000.0 / Stopwatch.Frequency;
            return elapsedMs >= timeoutMs;
        }

        public ClientSession(long sessionId, Socket socket, GatewayServer server, GatewayConfig config, System.Net.IPAddress? remoteIp = null)
        {
            SessionId = sessionId;
            RemoteIp = remoteIp;
            _socket = socket;
            _server = server;
            _config = config;
            long now = Stopwatch.GetTimestamp();
            ConnectedTimestamp = now;
            _lastInboundTimestamp = now;
            _limiter = new TokenBucketLimiter(
                config.RateLimitPacketsPerSec,
                config.RateLimitPacketBurst,
                config.RateLimitBytesPerSec,
                config.RateLimitByteBurst);
        }

        public void MarkCleanDisconnectRequested()
        {
            _cleanDisconnectRequested = true;
        }

        public bool TryEnqueueReliable(ReadOnlySpan<byte> frame)
        {
            if (IsClosed || frame.Length == 0 || frame.Length > PacketLimits.MaxFrameBytes)
            {
                return false;
            }

            bool signal = false;
            bool overflow = false;

            lock (_sendLock)
            {
                if (_disposed != 0 || IsClosed)
                {
                    return false;
                }

                if (_reliableQueuedBytes + frame.Length > _config.MaxReliableQueueBytes)
                {
                    overflow = true;
                }
                else
                {
                    byte[] rented = ArrayPool<byte>.Shared.Rent(frame.Length);
                    frame.CopyTo(rented);
                    _reliableQueue.Enqueue(new PooledFrame(rented, frame.Length));
                    _reliableQueuedBytes += frame.Length;
                    if (!_sendSignaled)
                    {
                        _sendSignaled = true;
                        signal = true;
                    }
                }
            }

            if (overflow)
            {
                Close(DisconnectReason.SlowClientBackpressure, sendNotice: false);
                return false;
            }

            if (signal)
            {
                TryReleaseSendSignal();
            }
            return true;
        }

        public bool TryEnqueueSnapshot(ReadOnlySpan<byte> frame)
        {
            if (IsClosed || frame.Length == 0 || frame.Length > PacketLimits.MaxFrameBytes)
            {
                return false;
            }

            bool signal = false;

            lock (_sendLock)
            {
                if (_disposed != 0 || IsClosed)
                {
                    return false;
                }

                if (_latestSnapshotBuffer != null && _latestSnapshotBuffer.Length < frame.Length)
                {
                    ArrayPool<byte>.Shared.Return(_latestSnapshotBuffer);
                    _latestSnapshotBuffer = null;
                }

                _latestSnapshotBuffer ??= ArrayPool<byte>.Shared.Rent(frame.Length);
                frame.CopyTo(_latestSnapshotBuffer);
                _latestSnapshotLength = frame.Length;

                if (!_sendSignaled)
                {
                    _sendSignaled = true;
                    signal = true;
                }
            }

            if (signal)
            {
                TryReleaseSendSignal();
            }
            return true;
        }

        public async Task RunAsync(CancellationToken serverCt)
        {
            using CancellationTokenSource linked = CancellationTokenSource.CreateLinkedTokenSource(serverCt, _cts.Token);
            CancellationToken ct = linked.Token;

            // Phase 5: Authenticate TLS 1.3 / 1.2 when GatewayConfig.TlsCertificate is configured
            if (_config.TlsCertificate != null)
            {
                SslStream? ssl = null;
                try
                {
                    var netStream = new NetworkStream(_socket, ownsSocket: false);
                    ssl = new SslStream(netStream, leaveInnerStreamOpen: false);
                    using var hsCts = CancellationTokenSource.CreateLinkedTokenSource(ct);
                    hsCts.CancelAfter(Math.Max(500, _config.TlsHandshakeTimeoutMs));
                    var sslOpts = new SslServerAuthenticationOptions
                    {
                        ServerCertificate = _config.TlsCertificate,
                        ClientCertificateRequired = false,
                        EnabledSslProtocols = SslProtocols.Tls12 | SslProtocols.Tls13,
                        CertificateRevocationCheckMode = System.Security.Cryptography.X509Certificates.X509RevocationMode.NoCheck
                    };
                    await ssl.AuthenticateAsServerAsync(sslOpts, hsCts.Token).ConfigureAwait(false);
                    _tlsStream = ssl;
                    ssl = null; // Ownership transferred to _tlsStream (disposed in Dispose())
                }
                catch
                {
                    // QA-098: Always dispose failed/timed-out SslStream to prevent native SChannel handle leaks
                    try { ssl?.Dispose(); } catch { }
                    _server.RecordProtocolErrorKick();
                    Close(DisconnectReason.ProtocolError, sendNotice: false);
                    return;
                }
            }

            Task sendTask = RunSendLoopAsync(ct);
            Task recvTask = RunReceiveLoopAsync(ct);

            await Task.WhenAny(sendTask, recvTask).ConfigureAwait(false);
            Close(DisconnectReason.ClientRequested, sendNotice: false);

            try
            {
                await Task.WhenAll(sendTask, recvTask).ConfigureAwait(false);
            }
            catch
            {
                // Expected during socket shutdown/cancellation
            }
        }

        public async Task SendFinalFrameAndCloseAsync(ReadOnlyMemory<byte> frame, DisconnectReason reason, CancellationToken ct)
        {
            if (Interlocked.Exchange(ref _closed, 1) != 0)
            {
                return;
            }

            try
            {
                // QA-083: Wait briefly (up to 50ms) if RunSendLoopAsync is currently writing a TCP chunk so bytes never interleave
                bool acquired = false;
                for (int spin = 0; spin < 25; spin++)
                {
                    if (Interlocked.CompareExchange(ref _socketWriteActive, 1, 0) == 0)
                    {
                        acquired = true;
                        break;
                    }
                    await Task.Delay(2, ct).ConfigureAwait(false);
                }
                if (acquired)
                {
                    try
                    {
                        using var flushCts = CancellationTokenSource.CreateLinkedTokenSource(ct);
                        flushCts.CancelAfter(500);
                        int sent = 0;
                        if (_tlsStream != null)
                        {
                            await _tlsStream.WriteAsync(frame, flushCts.Token).ConfigureAwait(false);
                            await _tlsStream.FlushAsync(flushCts.Token).ConfigureAwait(false);
                            sent = frame.Length;
                        }
                        else
                        {
                            while (sent < frame.Length)
                            {
                                int n = await _socket.SendAsync(frame.Slice(sent), SocketFlags.None, flushCts.Token).ConfigureAwait(false);
                                if (n <= 0) break;
                                sent += n;
                            }
                        }
                        _server.RecordPacketsSent(1, sent);
                    }
                    finally
                    {
                        Volatile.Write(ref _socketWriteActive, 0);
                    }
                }
            }
            catch
            {
                // Best-effort flush before closing rejected connection
            }

            try { _cts.Cancel(); } catch { }
            try { _socket.Shutdown(SocketShutdown.Both); } catch { }
            try { _socket.Close(); } catch { }
        }

        public void Close(DisconnectReason reason, bool sendNotice)
        {
            if (Interlocked.Exchange(ref _closed, 1) != 0)
            {
                return;
            }

            if (sendNotice && _tlsStream == null)
            {
                try
                {
                    // QA-039: Strictly non-blocking best-effort disconnect notice!
                    // NEVER allow a TCP zero-window Slow-Reader to freeze ZoneWorld.StepTick() or SessionSweeperLoopAsync!
                    _socket.Blocking = false;
                    Span<byte> notice = stackalloc byte[16];
                    if (PacketCodec.TryWriteDisconnectNotice(notice, new DisconnectNoticeMsg(reason), out int len))
                    {
                        _socket.Send(notice.Slice(0, len), SocketFlags.None);
                    }
                }
                catch
                {
                    // Best-effort non-blocking notice (WouldBlock / SocketException ignored safely)
                }
            }

            try { _cts.Cancel(); } catch { }
            try { _socket.Shutdown(SocketShutdown.Both); } catch { }
            try { _socket.Close(); } catch { }
        }

        private async Task RunReceiveLoopAsync(CancellationToken ct)
        {
            int bufSize = Math.Max(PacketLimits.MaxFrameBytes * 2, _config.ReceiveBufferBytes);
            byte[] buffer = ArrayPool<byte>.Shared.Rent(bufSize);
            int buffered = 0;

            try
            {
                while (!ct.IsCancellationRequested && !IsClosed)
                {
                    if (buffered == buffer.Length)
                    {
                        _server.RecordProtocolErrorKick();
                        Close(DisconnectReason.ProtocolError, sendNotice: true);
                        break;
                    }

                    int received = _tlsStream != null
                        ? await _tlsStream.ReadAsync(buffer.AsMemory(buffered, buffer.Length - buffered), ct).ConfigureAwait(false)
                        : await _socket.ReceiveAsync(
                            buffer.AsMemory(buffered, buffer.Length - buffered),
                            SocketFlags.None,
                            ct).ConfigureAwait(false);

                    if (received <= 0)
                    {
                        break;
                    }

                    _server.RecordBytesReceived(received);
                    Volatile.Write(ref _lastInboundTimestamp, Stopwatch.GetTimestamp());
                    buffered += received;

                    int offset = 0;
                    while (buffered - offset >= PacketLimits.HeaderBytes)
                    {
                        ReadOnlySpan<byte> headerSpan = buffer.AsSpan(offset, PacketLimits.HeaderBytes);
                        if (!PacketCodec.TryReadHeader(headerSpan, out ushort payloadLen, out PacketOpcode opcode))
                        {
                            _server.RecordProtocolErrorKick();
                            Close(DisconnectReason.ProtocolError, sendNotice: true);
                            return;
                        }

                        int frameTotal = PacketLimits.HeaderBytes + payloadLen;
                        if (buffered - offset < frameTotal)
                        {
                            break; // Wait for more TCP bytes (fragmented frame)
                        }

                        if (!_limiter.TryConsume(1, frameTotal))
                        {
                            _server.RecordRateLimitKick();
                            Close(DisconnectReason.RateLimitExceeded, sendNotice: true);
                            return;
                        }

                        _server.RecordPacketReceived();
                        int payloadStart = offset + PacketLimits.HeaderBytes;
                        offset += frameTotal;

                        bool ok = await _server.HandleInboundPacketAsync(
                            this,
                            opcode,
                            buffer.AsMemory(payloadStart, payloadLen),
                            ct).ConfigureAwait(false);

                        if (!ok || IsClosed)
                        {
                            return;
                        }
                    }

                    if (offset > 0)
                    {
                        int remaining = buffered - offset;
                        if (remaining > 0)
                        {
                            Buffer.BlockCopy(buffer, offset, buffer, 0, remaining);
                        }
                        buffered = remaining;
                    }
                }
            }
            catch (OperationCanceledException)
            {
            }
            catch (IOException)
            {
            }
            catch (SocketException)
            {
            }
            catch (ObjectDisposedException)
            {
            }
            finally
            {
                ArrayPool<byte>.Shared.Return(buffer);
            }
        }

        private async Task RunSendLoopAsync(CancellationToken ct)
        {
            const int batchCapacity = 16384;
            byte[] batchBuf = ArrayPool<byte>.Shared.Rent(batchCapacity);

            try
            {
                while (!ct.IsCancellationRequested && !IsClosed)
                {
                    await _sendSignal.WaitAsync(ct).ConfigureAwait(false);

                    while (!ct.IsCancellationRequested && !IsClosed)
                    {
                        int batchLen = 0;
                        int packetCount = 0;

                        lock (_sendLock)
                        {
                            while (_reliableQueue.Count > 0)
                            {
                                PooledFrame next = _reliableQueue.Peek();
                                if (batchLen > 0 && batchLen + next.Length > batchCapacity)
                                {
                                    break;
                                }
                                _reliableQueue.Dequeue();
                                _reliableQueuedBytes -= next.Length;
                                Buffer.BlockCopy(next.Buffer, 0, batchBuf, batchLen, next.Length);
                                batchLen += next.Length;
                                packetCount++;
                                ArrayPool<byte>.Shared.Return(next.Buffer);
                            }

                            if (_latestSnapshotBuffer != null && _latestSnapshotLength > 0)
                            {
                                if (batchLen == 0 || batchLen + _latestSnapshotLength <= batchCapacity)
                                {
                                    Buffer.BlockCopy(_latestSnapshotBuffer, 0, batchBuf, batchLen, _latestSnapshotLength);
                                    batchLen += _latestSnapshotLength;
                                    packetCount++;
                                    _latestSnapshotLength = 0;
                                }
                            }

                            if (batchLen == 0)
                            {
                                _sendSignaled = false;
                                break;
                            }
                        }

                        int sentTotal = 0;
                        while (sentTotal < batchLen)
                        {
                            // QA-066 & QA-083: Zero-allocation send-stall tracking + exclusive socket send guard
                            if (Interlocked.CompareExchange(ref _socketWriteActive, 1, 0) != 0)
                            {
                                return; // SendFinalFrameAndCloseAsync took ownership during rejection teardown
                            }
                            Volatile.Write(ref _pendingSendStartTimestamp, Stopwatch.GetTimestamp());
                            int sent;
                            try
                            {
                                if (_tlsStream != null)
                                {
                                    await _tlsStream.WriteAsync(batchBuf.AsMemory(sentTotal, batchLen - sentTotal), ct).ConfigureAwait(false);
                                    sent = batchLen - sentTotal;
                                }
                                else
                                {
                                    sent = await _socket.SendAsync(
                                        batchBuf.AsMemory(sentTotal, batchLen - sentTotal),
                                        SocketFlags.None,
                                        ct).ConfigureAwait(false);
                                }
                            }
                            finally
                            {
                                Volatile.Write(ref _pendingSendStartTimestamp, 0);
                                Volatile.Write(ref _socketWriteActive, 0);
                            }

                            if (sent <= 0)
                            {
                                return;
                            }
                            sentTotal += sent;
                        }

                        _server.RecordPacketsSent(packetCount, batchLen);
                    }
                }
            }
            catch (OperationCanceledException)
            {
            }
            catch (IOException)
            {
            }
            catch (SocketException)
            {
            }
            catch (ObjectDisposedException)
            {
            }
            finally
            {
                ArrayPool<byte>.Shared.Return(batchBuf);
            }
        }

        private void TryReleaseSendSignal()
        {
            try
            {
                if (_disposed == 0)
                {
                    _sendSignal.Release();
                }
            }
            catch (SemaphoreFullException)
            {
            }
            catch (ObjectDisposedException)
            {
            }
        }

        public void Dispose()
        {
            if (Interlocked.Exchange(ref _disposed, 1) != 0)
            {
                return;
            }

            Close(DisconnectReason.ServerShutdown, sendNotice: false);

            lock (_sendLock)
            {
                while (_reliableQueue.Count > 0)
                {
                    PooledFrame f = _reliableQueue.Dequeue();
                    ArrayPool<byte>.Shared.Return(f.Buffer);
                }
                _reliableQueuedBytes = 0;

                if (_latestSnapshotBuffer != null)
                {
                    ArrayPool<byte>.Shared.Return(_latestSnapshotBuffer);
                    _latestSnapshotBuffer = null;
                    _latestSnapshotLength = 0;
                }
            }

            try { _tlsStream?.Dispose(); _tlsStream = null; } catch { }
            try { _socket.Dispose(); } catch { }
            try { _sendSignal.Dispose(); } catch { }
            try { _cts.Dispose(); } catch { }
        }
    }
}
