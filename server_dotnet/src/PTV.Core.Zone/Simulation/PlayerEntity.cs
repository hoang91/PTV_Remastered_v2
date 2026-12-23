using System.Collections.Generic;
using Ptv.Shared.Protocol;
using Ptv.Shared.World;

namespace Ptv.ZoneServer.Simulation
{
    /// <summary>
    /// Pure spatial &amp; network entity owned by ZoneWorld.
    /// Vertical-slice gameplay systems attach typed state via GameplayState without bloating the core entity.
    /// </summary>
    public sealed class PlayerEntity
    {
        public uint EntityId { get; }
        public long SessionId { get; set; }
        public bool HasActiveTransport { get; set; }
        public PtvCharacterClass CharacterClass { get; }
        public string PlayerName { get; }
        public ushort CurrentMapId { get; set; } = PtvWorldConstants.MapIdRicartenTown;

        public Vec3f Position { get; set; }
        public ushort YawQuantized { get; set; }
        public PtvAnimState AnimState { get; set; }
        public byte Flags { get; set; }

        public uint LastAckMoveSeq { get; set; }
        public float MoveBudgetMeters { get; set; }
        public bool NeedsForceCorrection { get; set; }
        public bool IsMovementLocked { get; set; }

        // Pending latest move input processed on next simulation tick
        public bool HasPendingMove { get; set; }
        public MoveInputCmd PendingMove { get; set; }

        // Bounded pending action events for current tick
        public readonly List<ActionEventCmd> PendingActions = new(4);

        // Intrusive SpatialHashGrid &amp; entity list indices for O(1) update/removal
        public int EntityListIndex { get; set; } = -1;
        public int GridCellX { get; set; }
        public int GridCellZ { get; set; }
        public long GridCellKey { get; set; }
        public int GridSlotIndex { get; set; } = -1;
        public bool InGrid { get; set; }

        // Authoritative set of remote EntityIds currently known to this client
        public readonly HashSet<uint> VisiblePeers = new(48);
        public bool ForceImmediateAoiSync { get; set; } = true;
        public bool IsInCrowdedArea { get; set; }

        // Anti-cheat violation counters
        public int SpeedViolations { get; set; }
        public int BoundsViolations { get; set; }
        public int InvalidCoordViolations { get; set; }

        // Clean modular attachment point for Slice 1+ gameplay state (DB character, inventory, combat, etc.)
        public object? GameplayState { get; set; }

        public PlayerEntity(
            uint entityId,
            long sessionId,
            PtvCharacterClass characterClass,
            string playerName,
            Vec3f spawnPosition,
            ushort spawnYaw,
            float initialMoveBudget)
        {
            EntityId = entityId;
            SessionId = sessionId;
            HasActiveTransport = true;
            CharacterClass = characterClass;
            PlayerName = playerName;
            Position = spawnPosition;
            YawQuantized = spawnYaw;
            AnimState = PtvAnimState.Idle;
            MoveBudgetMeters = initialMoveBudget;
        }
    }
}
