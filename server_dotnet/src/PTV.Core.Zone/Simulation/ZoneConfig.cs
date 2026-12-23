using Ptv.Shared.World;

namespace Ptv.ZoneServer.Simulation
{
    /// <summary>
    /// Pure simulation, AOI &amp; movement anti-cheat configuration for PTV.Core.Zone.
    /// </summary>
    public sealed class ZoneConfig
    {
        public ushort MapId { get; set; } = PtvWorldConstants.MapIdRicartenTown;
        public int TickRateHz { get; set; } = PtvWorldConstants.ServerTickRateHz;
        public float CellSizeMeters { get; set; } = 20.0f;
        public int AoiCellRadius { get; set; } = 1; // 3x3 cells = 60m x 60m
        public int MaxVisiblePeers { get; set; } = 40;
        public int CrowdThreshold { get; set; } = 60;
        public int NormalSnapshotTickStride { get; set; } = 2; // 10 Hz under normal load
        public int CrowdSnapshotTickStride { get; set; } = 4;  // 5 Hz staggered under dense crowd
        public float MaxAllowedSpeedMps { get; set; } = PtvWorldConstants.MaxAllowedMoveSpeedMps;
        public float MaxMoveBurstMeters { get; set; } = 3.0f;
        public float MaxVerticalStepMeters { get; set; } = 6.0f;
        public int MaxEntities { get; set; } = 10000;
        public int AntiCheatKickThreshold { get; set; } = 50;
    }
}
