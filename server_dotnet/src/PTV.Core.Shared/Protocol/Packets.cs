#nullable enable
using System;
using System.Buffers.Binary;
using Ptv.Shared.World;

namespace Ptv.Shared.Protocol
{
    public readonly struct ResumeToken : IEquatable<ResumeToken>
    {
        public readonly ulong High;
        public readonly ulong Low;

        public ResumeToken(ulong high, ulong low)
        {
            High = high;
            Low = low;
        }

        public bool IsEmpty => High == 0 && Low == 0;

        public static ResumeToken FromBytes(ReadOnlySpan<byte> bytes)
        {
            if (bytes.Length != PacketLimits.ResumeTokenBytes)
            {
                return default;
            }
            ulong hi = BinaryPrimitives.ReadUInt64LittleEndian(bytes.Slice(0, 8));
            ulong lo = BinaryPrimitives.ReadUInt64LittleEndian(bytes.Slice(8, 8));
            return new ResumeToken(hi, lo);
        }

        public bool TryWrite(Span<byte> destination)
        {
            if (destination.Length < PacketLimits.ResumeTokenBytes) return false;
            BinaryPrimitives.WriteUInt64LittleEndian(destination.Slice(0, 8), High);
            BinaryPrimitives.WriteUInt64LittleEndian(destination.Slice(8, 8), Low);
            return true;
        }

        public bool Equals(ResumeToken other) => High == other.High && Low == other.Low;
        public bool FixedTimeEquals(ResumeToken other) => ((High ^ other.High) | (Low ^ other.Low)) == 0UL;
        public override bool Equals(object? obj) => obj is ResumeToken other && Equals(other);
        public override int GetHashCode() => HashCode.Combine(High, Low);
        public override string ToString() => $"{High:X16}{Low:X16}";
    }

    public readonly struct HelloAuthReq
    {
        public readonly ushort ProtocolVersion;
        public readonly PtvCharacterClass CharacterClass;
        public readonly string PlayerName;

        public HelloAuthReq(ushort protocolVersion, PtvCharacterClass characterClass, string playerName)
        {
            ProtocolVersion = protocolVersion;
            CharacterClass = characterClass;
            PlayerName = playerName;
        }
    }

    public readonly struct HelloAuthRes
    {
        public readonly AuthResultCode Result;
        public readonly uint EntityId;
        public readonly ushort MapId;
        public readonly uint ServerTick;
        public readonly Vec3f SpawnPos;
        public readonly ushort SpawnYaw;
        public readonly ResumeToken Token;

        public HelloAuthRes(
            AuthResultCode result,
            uint entityId,
            ushort mapId,
            uint serverTick,
            Vec3f spawnPos,
            ushort spawnYaw,
            ResumeToken token)
        {
            Result = result;
            EntityId = entityId;
            MapId = mapId;
            ServerTick = serverTick;
            SpawnPos = spawnPos;
            SpawnYaw = spawnYaw;
            Token = token;
        }
    }

    public readonly struct ResumeSessionReq
    {
        public readonly ushort ProtocolVersion;
        public readonly uint EntityId;
        public readonly ResumeToken Token;

        public ResumeSessionReq(ushort protocolVersion, uint entityId, ResumeToken token)
        {
            ProtocolVersion = protocolVersion;
            EntityId = entityId;
            Token = token;
        }
    }

    public readonly struct ResumeSessionRes
    {
        public readonly AuthResultCode Result;
        public readonly uint EntityId;
        public readonly ushort MapId;
        public readonly uint ServerTick;
        public readonly Vec3f CurrentPos;
        public readonly ushort CurrentYaw;

        public ResumeSessionRes(
            AuthResultCode result,
            uint entityId,
            ushort mapId,
            uint serverTick,
            Vec3f currentPos,
            ushort currentYaw)
        {
            Result = result;
            EntityId = entityId;
            MapId = mapId;
            ServerTick = serverTick;
            CurrentPos = currentPos;
            CurrentYaw = currentYaw;
        }
    }

    public readonly struct PingPongPacket
    {
        public readonly uint Sequence;
        public readonly long ClientTimestampMs;
        public readonly long ServerTimestampMs;

        public PingPongPacket(uint sequence, long clientTimestampMs, long serverTimestampMs = 0)
        {
            Sequence = sequence;
            ClientTimestampMs = clientTimestampMs;
            ServerTimestampMs = serverTimestampMs;
        }
    }

    public readonly struct MoveInputCmd
    {
        public readonly uint Sequence;
        public readonly Vec3f Position;
        public readonly ushort YawQuantized;
        public readonly PtvAnimState AnimState;
        public readonly byte Flags;

        public MoveInputCmd(uint sequence, Vec3f position, ushort yawQuantized, PtvAnimState animState, byte flags = 0)
        {
            Sequence = sequence;
            Position = position;
            YawQuantized = yawQuantized;
            AnimState = animState;
            Flags = flags;
        }
    }

    public readonly struct ActionEventCmd
    {
        public readonly uint Sequence;
        public readonly PtvAnimState ActionAnim;
        public readonly ushort SkillId;
        public readonly uint TargetEntityId;

        public ActionEventCmd(uint sequence, PtvAnimState actionAnim, ushort skillId, uint targetEntityId)
        {
            Sequence = sequence;
            ActionAnim = actionAnim;
            SkillId = skillId;
            TargetEntityId = targetEntityId;
        }
    }

    public readonly struct ActionBroadcastMsg
    {
        public readonly uint ActorEntityId;
        public readonly PtvAnimState ActionAnim;
        public readonly ushort SkillId;
        public readonly uint TargetEntityId;
        public readonly uint ServerTick;

        public ActionBroadcastMsg(uint actorEntityId, PtvAnimState actionAnim, ushort skillId, uint targetEntityId, uint serverTick)
        {
            ActorEntityId = actorEntityId;
            ActionAnim = actionAnim;
            SkillId = skillId;
            TargetEntityId = targetEntityId;
            ServerTick = serverTick;
        }
    }

    /// <summary>
    /// Compact 20-byte motion state per entity in WorldSnapshotMsg.
    /// </summary>
    public readonly struct EntityMotionState
    {
        public const int WireSizeBytes = 20;

        public readonly uint EntityId;
        public readonly Vec3f Position;
        public readonly ushort YawQuantized;
        public readonly PtvAnimState AnimState;
        public readonly byte Flags;

        public EntityMotionState(uint entityId, Vec3f position, ushort yawQuantized, PtvAnimState animState, byte flags = 0)
        {
            EntityId = entityId;
            Position = position;
            YawQuantized = yawQuantized;
            AnimState = animState;
            Flags = flags;
        }
    }

    public readonly struct EntityEnterAoiMsg
    {
        public readonly uint EntityId;
        public readonly PtvCharacterClass CharacterClass;
        public readonly string PlayerName;
        public readonly Vec3f Position;
        public readonly ushort YawQuantized;
        public readonly PtvAnimState AnimState;

        public EntityEnterAoiMsg(
            uint entityId,
            PtvCharacterClass characterClass,
            string playerName,
            Vec3f position,
            ushort yawQuantized,
            PtvAnimState animState)
        {
            EntityId = entityId;
            CharacterClass = characterClass;
            PlayerName = playerName;
            Position = position;
            YawQuantized = yawQuantized;
            AnimState = animState;
        }
    }

    public readonly struct DisconnectNoticeMsg
    {
        public readonly DisconnectReason Reason;

        public DisconnectNoticeMsg(DisconnectReason reason)
        {
            Reason = reason;
        }
    }

    public static class PacketCodec
    {
        public static bool TryReadHeader(ReadOnlySpan<byte> headerBytes, out ushort payloadLength, out PacketOpcode opcode)
        {
            payloadLength = 0;
            opcode = PacketOpcode.Invalid;
            if (headerBytes.Length < PacketLimits.HeaderBytes) return false;
            payloadLength = BinaryPrimitives.ReadUInt16LittleEndian(headerBytes.Slice(0, 2));
            ushort rawOp = BinaryPrimitives.ReadUInt16LittleEndian(headerBytes.Slice(2, 2));
            if (payloadLength > PacketLimits.MaxPayloadBytes) return false;
            opcode = (PacketOpcode)rawOp;
            return IsValidOpcode(opcode);
        }

        /// <summary>
        /// Optional extension validator registered by vertical-slice gameplay modules for opcodes &gt;= 40.
        /// Keeps PTV.Core.Shared completely decoupled from gameplay feature opcodes.
        /// </summary>
        public static Func<ushort, bool>? ExtensionOpcodeValidator { get; set; }

        public static bool IsValidOpcode(PacketOpcode opcode)
        {
            switch (opcode)
            {
                case PacketOpcode.HelloAuthReq:
                case PacketOpcode.HelloAuthRes:
                case PacketOpcode.ResumeSessionReq:
                case PacketOpcode.ResumeSessionRes:
                case PacketOpcode.PingReq:
                case PacketOpcode.PongRes:
                case PacketOpcode.MoveInputCmd:
                case PacketOpcode.ActionEventCmd:
                case PacketOpcode.ActionBroadcastMsg:
                case PacketOpcode.WorldSnapshotMsg:
                case PacketOpcode.EntityEnterAoiMsg:
                case PacketOpcode.EntityLeaveAoiMsg:
                case PacketOpcode.DisconnectNoticeMsg:
                    return true;
                default:
                    Func<ushort, bool>? ext = ExtensionOpcodeValidator;
                    return ext != null && ext((ushort)opcode);
            }
        }

        public static bool IsValidAnimState(byte raw) => raw <= (byte)PtvAnimState.Sit;
        public static bool IsValidClass(byte raw) => raw >= (byte)PtvCharacterClass.Fighter && raw <= (byte)PtvCharacterClass.Shaman;

        private static bool FinalizeFrame(Span<byte> destination, PacketOpcode opcode, int payloadLength, out int totalBytes)
        {
            totalBytes = 0;
            if (payloadLength < 0 || payloadLength > PacketLimits.MaxPayloadBytes) return false;
            BinaryPrimitives.WriteUInt16LittleEndian(destination.Slice(0, 2), (ushort)payloadLength);
            BinaryPrimitives.WriteUInt16LittleEndian(destination.Slice(2, 2), (ushort)opcode);
            totalBytes = PacketLimits.HeaderBytes + payloadLength;
            return true;
        }

        public static bool TryWriteHelloAuthReq(Span<byte> dest, in HelloAuthReq msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt16(msg.ProtocolVersion)) return false;
            if (!w.TryWriteByte((byte)msg.CharacterClass)) return false;
            if (!w.TryWriteUtf8String(msg.PlayerName, PacketLimits.MaxPlayerNameUtf8Bytes)) return false;
            return FinalizeFrame(dest, PacketOpcode.HelloAuthReq, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadHelloAuthReq(ReadOnlySpan<byte> payload, out HelloAuthReq msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt16(out ushort ver)) return false;
            if (!r.TryReadByte(out byte cls) || !IsValidClass(cls)) return false;
            if (!r.TryReadUtf8String(PacketLimits.MaxPlayerNameUtf8Bytes, out string name)) return false;
            if (r.Remaining != 0) return false;
            msg = new HelloAuthReq(ver, (PtvCharacterClass)cls, name);
            return true;
        }

        public static bool TryWriteHelloAuthRes(Span<byte> dest, in HelloAuthRes msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes || !msg.SpawnPos.IsFinite()) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteByte((byte)msg.Result)) return false;
            if (!w.TryWriteUInt32(msg.EntityId)) return false;
            if (!w.TryWriteUInt16(msg.MapId)) return false;
            if (!w.TryWriteUInt32(msg.ServerTick)) return false;
            if (!w.TryWriteFloat(msg.SpawnPos.X)) return false;
            if (!w.TryWriteFloat(msg.SpawnPos.Y)) return false;
            if (!w.TryWriteFloat(msg.SpawnPos.Z)) return false;
            if (!w.TryWriteUInt16(msg.SpawnYaw)) return false;
            if (!w.TryWriteUInt64(msg.Token.High)) return false;
            if (!w.TryWriteUInt64(msg.Token.Low)) return false;
            return FinalizeFrame(dest, PacketOpcode.HelloAuthRes, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadHelloAuthRes(ReadOnlySpan<byte> payload, out HelloAuthRes msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadByte(out byte res)) return false;
            if (!r.TryReadUInt32(out uint entityId)) return false;
            if (!r.TryReadUInt16(out ushort mapId)) return false;
            if (!r.TryReadUInt32(out uint tick)) return false;
            if (!r.TryReadFiniteFloat(out float x)) return false;
            if (!r.TryReadFiniteFloat(out float y)) return false;
            if (!r.TryReadFiniteFloat(out float z)) return false;
            if (!r.TryReadUInt16(out ushort yaw)) return false;
            if (!r.TryReadUInt64(out ulong tokHi)) return false;
            if (!r.TryReadUInt64(out ulong tokLo)) return false;
            if (r.Remaining != 0) return false;
            msg = new HelloAuthRes((AuthResultCode)res, entityId, mapId, tick, new Vec3f(x, y, z), yaw, new ResumeToken(tokHi, tokLo));
            return true;
        }

        public static bool TryWriteResumeSessionReq(Span<byte> dest, in ResumeSessionReq msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt16(msg.ProtocolVersion)) return false;
            if (!w.TryWriteUInt32(msg.EntityId)) return false;
            if (!w.TryWriteUInt64(msg.Token.High)) return false;
            if (!w.TryWriteUInt64(msg.Token.Low)) return false;
            return FinalizeFrame(dest, PacketOpcode.ResumeSessionReq, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadResumeSessionReq(ReadOnlySpan<byte> payload, out ResumeSessionReq msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt16(out ushort ver)) return false;
            if (!r.TryReadUInt32(out uint entityId)) return false;
            if (!r.TryReadUInt64(out ulong tokHi)) return false;
            if (!r.TryReadUInt64(out ulong tokLo)) return false;
            if (r.Remaining != 0) return false;
            msg = new ResumeSessionReq(ver, entityId, new ResumeToken(tokHi, tokLo));
            return true;
        }

        public static bool TryWriteResumeSessionRes(Span<byte> dest, in ResumeSessionRes msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes || !msg.CurrentPos.IsFinite()) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteByte((byte)msg.Result)) return false;
            if (!w.TryWriteUInt32(msg.EntityId)) return false;
            if (!w.TryWriteUInt16(msg.MapId)) return false;
            if (!w.TryWriteUInt32(msg.ServerTick)) return false;
            if (!w.TryWriteFloat(msg.CurrentPos.X)) return false;
            if (!w.TryWriteFloat(msg.CurrentPos.Y)) return false;
            if (!w.TryWriteFloat(msg.CurrentPos.Z)) return false;
            if (!w.TryWriteUInt16(msg.CurrentYaw)) return false;
            return FinalizeFrame(dest, PacketOpcode.ResumeSessionRes, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadResumeSessionRes(ReadOnlySpan<byte> payload, out ResumeSessionRes msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadByte(out byte res)) return false;
            if (!r.TryReadUInt32(out uint entityId)) return false;
            if (!r.TryReadUInt16(out ushort mapId)) return false;
            if (!r.TryReadUInt32(out uint tick)) return false;
            if (!r.TryReadFiniteFloat(out float x)) return false;
            if (!r.TryReadFiniteFloat(out float y)) return false;
            if (!r.TryReadFiniteFloat(out float z)) return false;
            if (!r.TryReadUInt16(out ushort yaw)) return false;
            if (r.Remaining != 0) return false;
            msg = new ResumeSessionRes((AuthResultCode)res, entityId, mapId, tick, new Vec3f(x, y, z), yaw);
            return true;
        }

        public static bool TryWritePingPong(Span<byte> dest, PacketOpcode opcode, in PingPongPacket msg, out int totalBytes)
        {
            totalBytes = 0;
            if (opcode != PacketOpcode.PingReq && opcode != PacketOpcode.PongRes) return false;
            if (dest.Length < PacketLimits.HeaderBytes) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt32(msg.Sequence)) return false;
            if (!w.TryWriteInt64(msg.ClientTimestampMs)) return false;
            if (!w.TryWriteInt64(msg.ServerTimestampMs)) return false;
            return FinalizeFrame(dest, opcode, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadPingPong(ReadOnlySpan<byte> payload, out PingPongPacket msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt32(out uint seq)) return false;
            if (!r.TryReadInt64(out long cTs)) return false;
            if (!r.TryReadInt64(out long sTs)) return false;
            if (r.Remaining != 0) return false;
            msg = new PingPongPacket(seq, cTs, sTs);
            return true;
        }

        public static bool TryWriteMoveInput(Span<byte> dest, in MoveInputCmd msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes || !msg.Position.IsFinite()) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt32(msg.Sequence)) return false;
            if (!w.TryWriteFloat(msg.Position.X)) return false;
            if (!w.TryWriteFloat(msg.Position.Y)) return false;
            if (!w.TryWriteFloat(msg.Position.Z)) return false;
            if (!w.TryWriteUInt16(msg.YawQuantized)) return false;
            if (!w.TryWriteByte((byte)msg.AnimState)) return false;
            if (!w.TryWriteByte(msg.Flags)) return false;
            return FinalizeFrame(dest, PacketOpcode.MoveInputCmd, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadMoveInput(ReadOnlySpan<byte> payload, out MoveInputCmd msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt32(out uint seq)) return false;
            if (!r.TryReadFiniteFloat(out float x)) return false;
            if (!r.TryReadFiniteFloat(out float y)) return false;
            if (!r.TryReadFiniteFloat(out float z)) return false;
            if (!r.TryReadUInt16(out ushort yaw)) return false;
            if (!r.TryReadByte(out byte anim) || !IsValidAnimState(anim)) return false;
            if (!r.TryReadByte(out byte flags)) return false;
            if (r.Remaining != 0) return false;
            msg = new MoveInputCmd(seq, new Vec3f(x, y, z), yaw, (PtvAnimState)anim, flags);
            return true;
        }

        public static bool TryWriteActionEvent(Span<byte> dest, in ActionEventCmd msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt32(msg.Sequence)) return false;
            if (!w.TryWriteByte((byte)msg.ActionAnim)) return false;
            if (!w.TryWriteUInt16(msg.SkillId)) return false;
            if (!w.TryWriteUInt32(msg.TargetEntityId)) return false;
            return FinalizeFrame(dest, PacketOpcode.ActionEventCmd, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadActionEvent(ReadOnlySpan<byte> payload, out ActionEventCmd msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt32(out uint seq)) return false;
            if (!r.TryReadByte(out byte anim) || !IsValidAnimState(anim)) return false;
            if (!r.TryReadUInt16(out ushort skillId)) return false;
            if (!r.TryReadUInt32(out uint targetId)) return false;
            if (r.Remaining != 0) return false;
            msg = new ActionEventCmd(seq, (PtvAnimState)anim, skillId, targetId);
            return true;
        }

        public static bool TryWriteActionBroadcast(Span<byte> dest, in ActionBroadcastMsg msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt32(msg.ActorEntityId)) return false;
            if (!w.TryWriteByte((byte)msg.ActionAnim)) return false;
            if (!w.TryWriteUInt16(msg.SkillId)) return false;
            if (!w.TryWriteUInt32(msg.TargetEntityId)) return false;
            if (!w.TryWriteUInt32(msg.ServerTick)) return false;
            return FinalizeFrame(dest, PacketOpcode.ActionBroadcastMsg, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadActionBroadcast(ReadOnlySpan<byte> payload, out ActionBroadcastMsg msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt32(out uint actorId)) return false;
            if (!r.TryReadByte(out byte anim) || !IsValidAnimState(anim)) return false;
            if (!r.TryReadUInt16(out ushort skillId)) return false;
            if (!r.TryReadUInt32(out uint targetId)) return false;
            if (!r.TryReadUInt32(out uint tick)) return false;
            if (r.Remaining != 0) return false;
            msg = new ActionBroadcastMsg(actorId, (PtvAnimState)anim, skillId, targetId, tick);
            return true;
        }

        public static bool TryWriteWorldSnapshot(
            Span<byte> dest,
            uint serverTick,
            uint ackMoveSeq,
            ReadOnlySpan<EntityMotionState> entities,
            out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes) return false;
            if (entities.Length > PacketLimits.MaxSnapshotEntities) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt32(serverTick)) return false;
            if (!w.TryWriteUInt32(ackMoveSeq)) return false;
            if (!w.TryWriteUInt16((ushort)entities.Length)) return false;
            for (int i = 0; i < entities.Length; i++)
            {
                ref readonly EntityMotionState e = ref entities[i];
                if (!e.Position.IsFinite()) return false;
                if (!w.TryWriteUInt32(e.EntityId)) return false;
                if (!w.TryWriteFloat(e.Position.X)) return false;
                if (!w.TryWriteFloat(e.Position.Y)) return false;
                if (!w.TryWriteFloat(e.Position.Z)) return false;
                if (!w.TryWriteUInt16(e.YawQuantized)) return false;
                if (!w.TryWriteByte((byte)e.AnimState)) return false;
                if (!w.TryWriteByte(e.Flags)) return false;
            }
            return FinalizeFrame(dest, PacketOpcode.WorldSnapshotMsg, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadWorldSnapshot(
            ReadOnlySpan<byte> payload,
            Span<EntityMotionState> entityOutputBuffer,
            out uint serverTick,
            out uint ackMoveSeq,
            out int entityCount)
        {
            serverTick = 0;
            ackMoveSeq = 0;
            entityCount = 0;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt32(out serverTick)) return false;
            if (!r.TryReadUInt32(out ackMoveSeq)) return false;
            if (!r.TryReadUInt16(out ushort count)) return false;
            if (count > PacketLimits.MaxSnapshotEntities || count > entityOutputBuffer.Length) return false;
            if (r.Remaining != count * EntityMotionState.WireSizeBytes) return false;
            for (int i = 0; i < count; i++)
            {
                if (!r.TryReadUInt32(out uint id)) return false;
                if (!r.TryReadFiniteFloat(out float x)) return false;
                if (!r.TryReadFiniteFloat(out float y)) return false;
                if (!r.TryReadFiniteFloat(out float z)) return false;
                if (!r.TryReadUInt16(out ushort yaw)) return false;
                if (!r.TryReadByte(out byte anim) || !IsValidAnimState(anim)) return false;
                if (!r.TryReadByte(out byte flags)) return false;
                entityOutputBuffer[i] = new EntityMotionState(id, new Vec3f(x, y, z), yaw, (PtvAnimState)anim, flags);
            }
            entityCount = count;
            return true;
        }

        public static bool TryWriteEntityEnterAoi(Span<byte> dest, in EntityEnterAoiMsg msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes || !msg.Position.IsFinite()) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt32(msg.EntityId)) return false;
            if (!w.TryWriteByte((byte)msg.CharacterClass)) return false;
            if (!w.TryWriteUtf8String(msg.PlayerName, PacketLimits.MaxPlayerNameUtf8Bytes)) return false;
            if (!w.TryWriteFloat(msg.Position.X)) return false;
            if (!w.TryWriteFloat(msg.Position.Y)) return false;
            if (!w.TryWriteFloat(msg.Position.Z)) return false;
            if (!w.TryWriteUInt16(msg.YawQuantized)) return false;
            if (!w.TryWriteByte((byte)msg.AnimState)) return false;
            return FinalizeFrame(dest, PacketOpcode.EntityEnterAoiMsg, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadEntityEnterAoi(ReadOnlySpan<byte> payload, out EntityEnterAoiMsg msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt32(out uint id)) return false;
            if (!r.TryReadByte(out byte cls) || !IsValidClass(cls)) return false;
            if (!r.TryReadUtf8String(PacketLimits.MaxPlayerNameUtf8Bytes, out string name)) return false;
            if (!r.TryReadFiniteFloat(out float x)) return false;
            if (!r.TryReadFiniteFloat(out float y)) return false;
            if (!r.TryReadFiniteFloat(out float z)) return false;
            if (!r.TryReadUInt16(out ushort yaw)) return false;
            if (!r.TryReadByte(out byte anim) || !IsValidAnimState(anim)) return false;
            if (r.Remaining != 0) return false;
            msg = new EntityEnterAoiMsg(id, (PtvCharacterClass)cls, name, new Vec3f(x, y, z), yaw, (PtvAnimState)anim);
            return true;
        }

        public static bool TryWriteEntityLeaveAoi(Span<byte> dest, ReadOnlySpan<uint> entityIds, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes) return false;
            if (entityIds.Length == 0 || entityIds.Length > PacketLimits.MaxLeaveEntities) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteUInt16((ushort)entityIds.Length)) return false;
            for (int i = 0; i < entityIds.Length; i++)
            {
                if (!w.TryWriteUInt32(entityIds[i])) return false;
            }
            return FinalizeFrame(dest, PacketOpcode.EntityLeaveAoiMsg, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadEntityLeaveAoi(ReadOnlySpan<byte> payload, Span<uint> outputIds, out int count)
        {
            count = 0;
            var r = new PacketReader(payload);
            if (!r.TryReadUInt16(out ushort c)) return false;
            if (c == 0 || c > PacketLimits.MaxLeaveEntities || c > outputIds.Length) return false;
            if (r.Remaining != c * 4) return false;
            for (int i = 0; i < c; i++)
            {
                if (!r.TryReadUInt32(out outputIds[i])) return false;
            }
            count = c;
            return true;
        }

        public static bool TryWriteDisconnectNotice(Span<byte> dest, in DisconnectNoticeMsg msg, out int totalBytes)
        {
            totalBytes = 0;
            if (dest.Length < PacketLimits.HeaderBytes) return false;
            var w = new PacketWriter(dest.Slice(PacketLimits.HeaderBytes));
            if (!w.TryWriteByte((byte)msg.Reason)) return false;
            return FinalizeFrame(dest, PacketOpcode.DisconnectNoticeMsg, w.BytesWritten, out totalBytes);
        }

        public static bool TryReadDisconnectNotice(ReadOnlySpan<byte> payload, out DisconnectNoticeMsg msg)
        {
            msg = default;
            var r = new PacketReader(payload);
            if (!r.TryReadByte(out byte reason)) return false;
            if (r.Remaining != 0) return false;
            msg = new DisconnectNoticeMsg((DisconnectReason)reason);
            return true;
        }
    }
}
