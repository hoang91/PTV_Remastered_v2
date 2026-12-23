using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using Ptv.Shared.Protocol;
using Ptv.Shared.World;
using Ptv.ZoneServer.Aoi;

namespace Ptv.ZoneServer.Simulation
{
    /// <summary>
    /// Pure authoritative fixed-tick (20 Hz) Zone Simulation Engine:
    /// - O(1) Intrusive Spatial Hash Grid AOI (zero steady-state GC allocation)
    /// - Max-Heap Top-K Crowd Throttling + AOI Hysteresis (0.72x) + Cold-Start Login Storm Budget
    /// - Authoritative Movement &amp; Bounds Anti-Cheat validation
    /// - Clean modular extension hook (IZoneGameplayModule) for vertical-slice gameplay systems
    /// </summary>
    public sealed class ZoneWorld
    {
        private readonly ZoneConfig _config;
        private readonly IZoneOutboundSink _sink;
        private readonly SpatialHashGrid _grid;
        private readonly TickMetrics _metrics = new();
        private readonly object _simLock = new();
        private readonly List<IZoneGameplayModule> _modules = new();

        private readonly ConcurrentQueue<ZoneCommand> _commandQueue = new();
        private readonly Dictionary<uint, PlayerEntity> _entities = new(4096);
        private readonly List<PlayerEntity> _entityList = new(4096);

        // Reusable per-tick scratch buffers (zero heap allocation in steady state)
        private readonly List<PlayerEntity> _aoiCandidates = new(512);
        private readonly PeerCandidate[] _topKHeap = new PeerCandidate[PacketLimits.MaxSnapshotEntities];
        private readonly HashSet<uint> _desiredVisible = new(64);
        private readonly List<uint> _leaveIds = new(64);
        private readonly List<uint> _despawnQueue = new(16);
        private readonly EntityMotionState[] _snapshotScratch = new EntityMotionState[PacketLimits.MaxSnapshotEntities];
        private readonly byte[] _frameScratch = new byte[PacketLimits.MaxFrameBytes];

        private uint _currentTick;
        private readonly float _tickDeltaSeconds;

        public ZoneConfig Config => _config;
        public IZoneOutboundSink Sink => _sink;
        public uint CurrentTick => Volatile.Read(ref _currentTick);
        public int ActiveEntityCount { get { lock (_simLock) return _entities.Count; } }
        public int ActiveGridCellCount { get { lock (_simLock) return _grid.ActiveCellCount; } }
        public TickMetrics Metrics => _metrics;

        private readonly struct PeerCandidate
        {
            public readonly PlayerEntity Entity;
            public readonly float DistSq;

            public PeerCandidate(PlayerEntity entity, float distSq)
            {
                Entity = entity;
                DistSq = distSq;
            }
        }

        private enum CommandKind : byte
        {
            Spawn,
            AttachSession,
            DetachSession,
            Despawn,
            MoveInput,
            ActionEvent
        }

        private readonly struct ZoneCommand
        {
            public readonly CommandKind Kind;
            public readonly uint EntityId;
            public readonly long SessionId;
            public readonly PtvCharacterClass CharacterClass;
            public readonly string? PlayerName;
            public readonly Vec3f SpawnPos;
            public readonly ushort SpawnYaw;
            public readonly ushort InitialMapId;
            public readonly MoveInputCmd Move;
            public readonly ActionEventCmd Action;
            public readonly TaskCompletionSource<AttachResult>? AttachTcs;

            private ZoneCommand(
                CommandKind kind,
                uint entityId,
                long sessionId,
                PtvCharacterClass cls = PtvCharacterClass.Fighter,
                string? name = null,
                Vec3f spawnPos = default,
                ushort spawnYaw = 0,
                ushort mapId = 0,
                MoveInputCmd move = default,
                ActionEventCmd action = default,
                TaskCompletionSource<AttachResult>? attachTcs = null)
            {
                Kind = kind;
                EntityId = entityId;
                SessionId = sessionId;
                CharacterClass = cls;
                PlayerName = name;
                SpawnPos = spawnPos;
                SpawnYaw = spawnYaw;
                InitialMapId = mapId;
                Move = move;
                Action = action;
                AttachTcs = attachTcs;
            }

            public static ZoneCommand Spawn(uint entityId, long sessionId, PtvCharacterClass cls, string name, Vec3f pos, ushort yaw, ushort mapId) =>
                new(CommandKind.Spawn, entityId, sessionId, cls, name, pos, yaw, mapId);

            public static ZoneCommand Attach(uint entityId, long sessionId, TaskCompletionSource<AttachResult> tcs) =>
                new(CommandKind.AttachSession, entityId, sessionId, attachTcs: tcs);

            public static ZoneCommand Detach(uint entityId, long sessionId) =>
                new(CommandKind.DetachSession, entityId, sessionId);

            public static ZoneCommand Despawn(uint entityId) =>
                new(CommandKind.Despawn, entityId, 0);

            public static ZoneCommand MoveInput(uint entityId, MoveInputCmd move) =>
                new(CommandKind.MoveInput, entityId, 0, move: move);

            public static ZoneCommand ActionEvent(uint entityId, ActionEventCmd action) =>
                new(CommandKind.ActionEvent, entityId, 0, action: action);
        }

        public readonly struct AttachResult
        {
            public readonly bool Found;
            public readonly Vec3f Position;
            public readonly ushort YawQuantized;
            public readonly uint ServerTick;
            public readonly ushort MapId;

            public AttachResult(bool found, Vec3f pos, ushort yaw, uint serverTick, ushort mapId)
            {
                Found = found;
                Position = pos;
                YawQuantized = yaw;
                ServerTick = serverTick;
                MapId = mapId;
            }
        }

        public ZoneWorld(ZoneConfig config, IZoneOutboundSink sink)
        {
            _config = config ?? throw new ArgumentNullException(nameof(config));
            _sink = sink ?? throw new ArgumentNullException(nameof(sink));
            _grid = new SpatialHashGrid(config.CellSizeMeters);
            _tickDeltaSeconds = 1.0f / Math.Max(1, config.TickRateHz);
        }

        public void RegisterModule(IZoneGameplayModule module)
        {
            if (module == null) throw new ArgumentNullException(nameof(module));
            lock (_simLock)
            {
                _modules.Add(module);
            }
        }

        public void EnqueueSpawn(uint entityId, long sessionId, PtvCharacterClass cls, string playerName, Vec3f spawnPos, ushort spawnYaw, ushort mapId = 0)
        {
            _commandQueue.Enqueue(ZoneCommand.Spawn(entityId, sessionId, cls, playerName, spawnPos, spawnYaw, mapId == 0 ? _config.MapId : mapId));
        }

        public Task<AttachResult> AttachSessionAsync(uint entityId, long newSessionId, CancellationToken ct)
        {
            var tcs = new TaskCompletionSource<AttachResult>(TaskCreationOptions.RunContinuationsAsynchronously);
            if (ct.CanBeCanceled)
            {
                ct.Register(() => tcs.TrySetCanceled(ct));
            }
            _commandQueue.Enqueue(ZoneCommand.Attach(entityId, newSessionId, tcs));
            return tcs.Task;
        }

        public void EnqueueDetachSession(uint entityId, long oldSessionId)
        {
            _commandQueue.Enqueue(ZoneCommand.Detach(entityId, oldSessionId));
        }

        public void EnqueueDespawn(uint entityId)
        {
            _commandQueue.Enqueue(ZoneCommand.Despawn(entityId));
        }

        public void EnqueueMoveInput(uint entityId, in MoveInputCmd move)
        {
            _commandQueue.Enqueue(ZoneCommand.MoveInput(entityId, move));
        }

        public void EnqueueActionEvent(uint entityId, in ActionEventCmd action)
        {
            _commandQueue.Enqueue(ZoneCommand.ActionEvent(entityId, action));
        }

        public bool TryGetEntityState(uint entityId, out Vec3f pos, out ushort yaw, out PtvAnimState anim)
        {
            lock (_simLock)
            {
                if (_entities.TryGetValue(entityId, out PlayerEntity? e))
                {
                    pos = e.Position;
                    yaw = e.YawQuantized;
                    anim = e.AnimState;
                    return true;
                }
            }
            pos = default;
            yaw = 0;
            anim = PtvAnimState.Idle;
            return false;
        }

        public async Task RunLoopAsync(CancellationToken ct)
        {
            double tickIntervalMs = 1000.0 / Math.Max(1, _config.TickRateHz);
            var sw = Stopwatch.StartNew();
            double nextTickMs = sw.Elapsed.TotalMilliseconds;

            while (!ct.IsCancellationRequested)
            {
                StepTick();
                nextTickMs += tickIntervalMs;

                double nowMs = sw.Elapsed.TotalMilliseconds;
                double remainingMs = nextTickMs - nowMs;

                if (remainingMs > 1.0)
                {
                    int sleepMs = (int)remainingMs;
                    try
                    {
                        await Task.Delay(sleepMs, ct).ConfigureAwait(false);
                    }
                    catch (OperationCanceledException)
                    {
                        break;
                    }
                }
                else if (remainingMs < -tickIntervalMs * 4.0)
                {
                    nextTickMs = nowMs;
                }
            }
        }

        public void StepTick()
        {
            lock (_simLock)
            {
                StepTickLocked();
            }
        }

        private void StepTickLocked()
        {
            long startStamp = Stopwatch.GetTimestamp();
            uint tick = _currentTick + 1;
            Volatile.Write(ref _currentTick, tick);

            long snapshotsSent = 0;
            long enterSent = 0;
            long leaveSent = 0;
            long actionsBroadcast = 0;
            long crowdThrottledUpdates = 0;
            long antiCheatRejects = 0;

            DrainCommands(tick, ref leaveSent);

            _despawnQueue.Clear();
            float budgetRefill = _config.MaxAllowedSpeedMps * _tickDeltaSeconds;

            for (int i = 0; i < _entityList.Count; i++)
            {
                PlayerEntity e = _entityList[i];
                e.MoveBudgetMeters = MathF.Min(_config.MaxMoveBurstMeters, e.MoveBudgetMeters + budgetRefill);

                if (e.HasPendingMove)
                {
                    e.HasPendingMove = false;
                    if (!ApplyMoveInput(e, e.PendingMove))
                    {
                        antiCheatRejects++;
                        int totalViolations = e.SpeedViolations + e.InvalidCoordViolations;
                        if (_config.AntiCheatKickThreshold > 0 && totalViolations >= _config.AntiCheatKickThreshold)
                        {
                            if (e.HasActiveTransport)
                            {
                                _sink.RequestDisconnect(e.SessionId, DisconnectReason.AntiCheatViolation);
                            }
                            _despawnQueue.Add(e.EntityId);
                        }
                    }
                }

                if (e.PendingActions.Count > 0)
                {
                    actionsBroadcast += BroadcastPendingActions(e, tick);
                    e.PendingActions.Clear();
                }
            }

            for (int i = 0; i < _despawnQueue.Count; i++)
            {
                DespawnEntityInternal(_despawnQueue[i], tick, ref leaveSent);
            }

            for (int m = 0; m < _modules.Count; m++)
            {
                _modules[m].OnStepTick(this, tick, _tickDeltaSeconds);
            }

            int maxPeers = Math.Min(_config.MaxVisiblePeers, PacketLimits.MaxSnapshotEntities - 1);
            int normalStride = Math.Max(1, _config.NormalSnapshotTickStride);
            int crowdStride = Math.Max(normalStride, _config.CrowdSnapshotTickStride);
            int maxImmediateSyncsPerTick = 96;
            int immediateUsed = 0;
            int maxColdEnterViewersPerTick = 320;
            int coldEnterUsed = 0;
            bool throttleColdStorm = _entityList.Count > 320;

            for (int i = 0; i < _entityList.Count; i++)
            {
                PlayerEntity viewer = _entityList[i];
                if (!viewer.HasActiveTransport) continue;

                int stride = viewer.IsInCrowdedArea ? crowdStride : normalStride;
                bool scheduled = ((tick + viewer.EntityId) % (uint)stride) == 0;
                bool urgent = viewer.NeedsForceCorrection || (viewer.ForceImmediateAoiSync && immediateUsed < maxImmediateSyncsPerTick);

                if (!scheduled && !urgent) continue;

                if (throttleColdStorm && !viewer.NeedsForceCorrection && viewer.VisiblePeers.Count == 0)
                {
                    if (coldEnterUsed >= maxColdEnterViewersPerTick) continue;
                    coldEnterUsed++;
                }

                if (viewer.ForceImmediateAoiSync && !scheduled) immediateUsed++;
                viewer.ForceImmediateAoiSync = false;

                SyncViewerAoiAndSendSnapshot(
                    viewer, tick, maxPeers,
                    ref enterSent, ref leaveSent, ref snapshotsSent, ref crowdThrottledUpdates);
            }

            double elapsedMs = (Stopwatch.GetTimestamp() - startStamp) * 1000.0 / Stopwatch.Frequency;
            _metrics.RecordTick(
                elapsedMs, _entities.Count, snapshotsSent, enterSent, leaveSent,
                actionsBroadcast, crowdThrottledUpdates, antiCheatRejects);
        }

        private void DrainCommands(uint currentTick, ref long leaveSent)
        {
            while (_commandQueue.TryDequeue(out ZoneCommand cmd))
            {
                switch (cmd.Kind)
                {
                    case CommandKind.Spawn:
                    {
                        if (_entities.ContainsKey(cmd.EntityId) || _entities.Count >= _config.MaxEntities) break;
                        Vec3f safeSpawn = cmd.SpawnPos.IsFinite()
                            ? PtvCoordMath.ClampToRicartenBounds(cmd.SpawnPos)
                            : PtvWorldConstants.RicartenPrimarySpawnLocal;
                        var entity = new PlayerEntity(
                            cmd.EntityId, cmd.SessionId, cmd.CharacterClass,
                            cmd.PlayerName ?? $"Player_{cmd.EntityId}",
                            safeSpawn, cmd.SpawnYaw, _config.MaxMoveBurstMeters);
                        entity.CurrentMapId = cmd.InitialMapId;
                        entity.ForceImmediateAoiSync = _entities.Count < 64;
                        _entities[cmd.EntityId] = entity;
                        entity.EntityListIndex = _entityList.Count;
                        _entityList.Add(entity);
                        _grid.Insert(entity);
                        for (int m = 0; m < _modules.Count; m++) _modules[m].OnPlayerSpawned(this, entity, currentTick);
                        break;
                    }
                    case CommandKind.AttachSession:
                    {
                        if (_entities.TryGetValue(cmd.EntityId, out PlayerEntity? entity))
                        {
                            entity.SessionId = cmd.SessionId;
                            entity.HasActiveTransport = true;
                            entity.VisiblePeers.Clear();
                            entity.ForceImmediateAoiSync = true;
                            cmd.AttachTcs?.TrySetResult(new AttachResult(true, entity.Position, entity.YawQuantized, currentTick, entity.CurrentMapId));
                        }
                        else
                        {
                            cmd.AttachTcs?.TrySetResult(new AttachResult(false, default, 0, currentTick, _config.MapId));
                        }
                        break;
                    }
                    case CommandKind.DetachSession:
                    {
                        if (_entities.TryGetValue(cmd.EntityId, out PlayerEntity? entity) && entity.SessionId == cmd.SessionId)
                        {
                            entity.HasActiveTransport = false;
                        }
                        break;
                    }
                    case CommandKind.Despawn:
                    {
                        DespawnEntityInternal(cmd.EntityId, currentTick, ref leaveSent);
                        break;
                    }
                    case CommandKind.MoveInput:
                    {
                        if (_entities.TryGetValue(cmd.EntityId, out PlayerEntity? entity))
                        {
                            entity.PendingMove = cmd.Move;
                            entity.HasPendingMove = true;
                        }
                        break;
                    }
                    case CommandKind.ActionEvent:
                    {
                        if (_entities.TryGetValue(cmd.EntityId, out PlayerEntity? entity) && entity.PendingActions.Count < 4)
                        {
                            entity.PendingActions.Add(cmd.Action);
                        }
                        break;
                    }
                }
            }
        }

        private void DespawnEntityInternal(uint entityId, uint currentTick, ref long leaveSent)
        {
            if (!_entities.TryGetValue(entityId, out PlayerEntity? entity)) return;

            _grid.QueryNeighborhood(entity.GridCellX, entity.GridCellZ, _config.AoiCellRadius, _aoiCandidates);
            ReadOnlySpan<uint> singleLeave = stackalloc uint[] { entityId };
            bool encoded = PacketCodec.TryWriteEntityLeaveAoi(_frameScratch, singleLeave, out int leaveBytes);

            for (int i = 0; i < _aoiCandidates.Count; i++)
            {
                PlayerEntity peer = _aoiCandidates[i];
                if (peer.EntityId != entityId && peer.VisiblePeers.Remove(entityId) && peer.HasActiveTransport && encoded)
                {
                    _sink.SendReliableFrame(peer.SessionId, _frameScratch.AsSpan(0, leaveBytes));
                    leaveSent++;
                }
            }

            for (int m = 0; m < _modules.Count; m++) _modules[m].OnPlayerDespawning(this, entity, currentTick);

            _grid.Remove(entity);
            _entities.Remove(entityId);
            entity.VisiblePeers.Clear();

            int listIdx = entity.EntityListIndex;
            int last = _entityList.Count - 1;
            if (listIdx >= 0 && listIdx <= last && ReferenceEquals(_entityList[listIdx], entity))
            {
                if (listIdx != last)
                {
                    PlayerEntity swapped = _entityList[last];
                    _entityList[listIdx] = swapped;
                    swapped.EntityListIndex = listIdx;
                }
                _entityList.RemoveAt(last);
            }
            entity.EntityListIndex = -1;
        }

        private bool ApplyMoveInput(PlayerEntity entity, in MoveInputCmd cmd)
        {
            if (entity.IsMovementLocked)
            {
                entity.LastAckMoveSeq = cmd.Sequence;
                entity.NeedsForceCorrection = true;
                return true;
            }

            if (!cmd.Position.IsFinite())
            {
                entity.InvalidCoordViolations++;
                entity.NeedsForceCorrection = true;
                return false;
            }

            Vec3f clamped = PtvCoordMath.ClampToRicartenBounds(cmd.Position);
            float oobX = MathF.Abs(clamped.X - cmd.Position.X);
            float oobY = MathF.Abs(clamped.Y - cmd.Position.Y);
            float oobZ = MathF.Abs(clamped.Z - cmd.Position.Z);
            if (oobX > 2.0f || oobY > 2.0f || oobZ > 2.0f)
            {
                entity.BoundsViolations++;
                entity.InvalidCoordViolations++;
                entity.NeedsForceCorrection = true;
                entity.LastAckMoveSeq = cmd.Sequence;
                return false;
            }
            if (oobX > 0.01f || oobY > 0.01f || oobZ > 0.01f)
            {
                entity.BoundsViolations++;
                entity.NeedsForceCorrection = true;
            }

            float distXZ = entity.Position.DistanceXZ(clamped);
            float distY = MathF.Abs(clamped.Y - entity.Position.Y);

            if (distXZ > entity.MoveBudgetMeters || distY > _config.MaxVerticalStepMeters)
            {
                entity.SpeedViolations++;
                entity.NeedsForceCorrection = true;
                entity.LastAckMoveSeq = cmd.Sequence;
                return false;
            }

            entity.MoveBudgetMeters = MathF.Max(0.0f, entity.MoveBudgetMeters - distXZ);
            entity.Position = clamped;
            entity.YawQuantized = cmd.YawQuantized;
            entity.AnimState = cmd.AnimState;
            entity.Flags = cmd.Flags;
            entity.LastAckMoveSeq = cmd.Sequence;

            if (_grid.Update(entity) && _entities.Count < 64)
            {
                entity.ForceImmediateAoiSync = true;
            }
            return true;
        }

        private long BroadcastPendingActions(PlayerEntity actor, uint tick)
        {
            long sent = 0;
            _grid.QueryNeighborhood(actor.GridCellX, actor.GridCellZ, _config.AoiCellRadius, _aoiCandidates);

            for (int a = 0; a < actor.PendingActions.Count; a++)
            {
                ActionEventCmd cmd = actor.PendingActions[a];
                bool allowed = true;
                for (int m = 0; m < _modules.Count; m++)
                {
                    if (!_modules[m].OnValidateAction(this, actor, in cmd, tick))
                    {
                        allowed = false;
                        break;
                    }
                }
                if (!allowed) continue;

                actor.AnimState = cmd.ActionAnim;
                var msg = new ActionBroadcastMsg(actor.EntityId, cmd.ActionAnim, cmd.SkillId, cmd.TargetEntityId, tick);
                if (!PacketCodec.TryWriteActionBroadcast(_frameScratch, in msg, out int bytes)) continue;
                ReadOnlySpan<byte> frame = _frameScratch.AsSpan(0, bytes);

                for (int i = 0; i < _aoiCandidates.Count; i++)
                {
                    PlayerEntity listener = _aoiCandidates[i];
                    if (!listener.HasActiveTransport) continue;
                    if (listener.EntityId == actor.EntityId || listener.VisiblePeers.Contains(actor.EntityId))
                    {
                        _sink.SendReliableFrame(listener.SessionId, frame);
                        sent++;
                    }
                }
            }
            return sent;
        }

        private void SyncViewerAoiAndSendSnapshot(
            PlayerEntity viewer,
            uint tick,
            int maxPeers,
            ref long enterSent,
            ref long leaveSent,
            ref long snapshotsSent,
            ref long crowdThrottledUpdates)
        {
            _grid.QueryNeighborhood(viewer.GridCellX, viewer.GridCellZ, _config.AoiCellRadius, _aoiCandidates);

            bool isCrowded = _aoiCandidates.Count > _config.CrowdThreshold;
            viewer.IsInCrowdedArea = isCrowded;
            if (isCrowded) crowdThrottledUpdates++;

            int heapCount = 0;
            bool applyHysteresis = isCrowded && viewer.VisiblePeers.Count > 0;

            for (int i = 0; i < _aoiCandidates.Count; i++)
            {
                PlayerEntity candidate = _aoiCandidates[i];
                if (candidate.EntityId == viewer.EntityId || candidate.CurrentMapId != viewer.CurrentMapId) continue;

                float score = viewer.Position.DistanceSquaredXZ(candidate.Position);
                if (applyHysteresis && viewer.VisiblePeers.Contains(candidate.EntityId)) score *= 0.72f;

                if (heapCount < maxPeers)
                {
                    HeapInsertMax(_topKHeap, heapCount++, new PeerCandidate(candidate, score));
                }
                else if (maxPeers > 0 && IsBetterPeer(score, candidate.EntityId, in _topKHeap[0]))
                {
                    _topKHeap[0] = new PeerCandidate(candidate, score);
                    HeapSiftDownMax(_topKHeap, heapCount, 0);
                }
            }

            _desiredVisible.Clear();
            int snapIdx = 0;

            byte selfFlags = viewer.NeedsForceCorrection ? (byte)(viewer.Flags | 0x01) : viewer.Flags;
            viewer.NeedsForceCorrection = false;
            _snapshotScratch[snapIdx++] = new EntityMotionState(
                viewer.EntityId, viewer.Position, viewer.YawQuantized, viewer.AnimState, selfFlags);

            for (int i = 0; i < heapCount; i++)
            {
                PlayerEntity peer = _topKHeap[i].Entity;
                _desiredVisible.Add(peer.EntityId);

                if (viewer.VisiblePeers.Add(peer.EntityId))
                {
                    var enterMsg = new EntityEnterAoiMsg(
                        peer.EntityId, peer.CharacterClass, peer.PlayerName,
                        peer.Position, peer.YawQuantized, peer.AnimState);
                    if (PacketCodec.TryWriteEntityEnterAoi(_frameScratch, in enterMsg, out int enterBytes))
                    {
                        _sink.SendReliableFrame(viewer.SessionId, _frameScratch.AsSpan(0, enterBytes));
                        enterSent++;
                    }
                }

                _snapshotScratch[snapIdx++] = new EntityMotionState(
                    peer.EntityId, peer.Position, peer.YawQuantized, peer.AnimState, peer.Flags);
            }

            _leaveIds.Clear();
            foreach (uint existingPeerId in viewer.VisiblePeers)
            {
                if (!_desiredVisible.Contains(existingPeerId)) _leaveIds.Add(existingPeerId);
            }

            if (_leaveIds.Count > 0)
            {
                for (int i = 0; i < _leaveIds.Count; i++) viewer.VisiblePeers.Remove(_leaveIds[i]);

                int offset = 0;
                Span<uint> leaveChunk = stackalloc uint[Math.Min(_leaveIds.Count, PacketLimits.MaxLeaveEntities)];
                while (offset < _leaveIds.Count)
                {
                    int chunkCount = Math.Min(_leaveIds.Count - offset, leaveChunk.Length);
                    for (int k = 0; k < chunkCount; k++) leaveChunk[k] = _leaveIds[offset + k];
                    if (PacketCodec.TryWriteEntityLeaveAoi(_frameScratch, leaveChunk.Slice(0, chunkCount), out int leaveBytes))
                    {
                        _sink.SendReliableFrame(viewer.SessionId, _frameScratch.AsSpan(0, leaveBytes));
                        leaveSent++;
                    }
                    offset += chunkCount;
                }
            }

            if (PacketCodec.TryWriteWorldSnapshot(
                _frameScratch, tick, viewer.LastAckMoveSeq, _snapshotScratch.AsSpan(0, snapIdx), out int snapBytes))
            {
                _sink.SendSnapshotFrame(viewer.SessionId, _frameScratch.AsSpan(0, snapBytes));
                snapshotsSent++;
            }
        }

        private static bool IsBetterPeer(float score, uint entityId, in PeerCandidate currentWorst) =>
            score < currentWorst.DistSq || (score == currentWorst.DistSq && entityId < currentWorst.Entity.EntityId);

        private static bool IsWorseThan(in PeerCandidate a, in PeerCandidate b) =>
            a.DistSq > b.DistSq || (a.DistSq == b.DistSq && a.Entity.EntityId > b.Entity.EntityId);

        private static void HeapInsertMax(PeerCandidate[] heap, int index, PeerCandidate item)
        {
            while (index > 0)
            {
                int parent = (index - 1) >> 1;
                if (!IsWorseThan(in item, in heap[parent])) break;
                heap[index] = heap[parent];
                index = parent;
            }
            heap[index] = item;
        }

        private static void HeapSiftDownMax(PeerCandidate[] heap, int count, int index)
        {
            PeerCandidate item = heap[index];
            int half = count >> 1;
            while (index < half)
            {
                int left = (index << 1) + 1;
                int right = left + 1;
                int worst = left;
                if (right < count && IsWorseThan(in heap[right], in heap[left])) worst = right;
                if (!IsWorseThan(in heap[worst], in item)) break;
                heap[index] = heap[worst];
                index = worst;
            }
            heap[index] = item;
        }
    }
}
