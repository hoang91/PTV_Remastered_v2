namespace Ptv.Shared.World
{
    /// <summary>
    /// Locked Phase 0 technical contracts shared identically between .NET 9 Server and Unity 6 Client.
    /// </summary>
    public static class PtvWorldConstants
    {
        public const float UnitsPerMeter = 25.0f;
        public const float AnimationFps = 30.0f;
        public const int AnimationTicksPerFrame = 160;

        public const int ServerTickRateHz = 20;
        public const int ServerTickIntervalMs = 1000 / ServerTickRateHz;
        public const float ServerTickDeltaSeconds = 1.0f / ServerTickRateHz;

        // Ricarten Town (MapGame.cpp:169,171) verified in Phase 0 QA-017/018
        public const ushort MapIdRicartenTown = 3;
        public const float RicartenAnchorPtX = 2596.0f;
        public const float RicartenAnchorPtZ = -18738.0f;
        public static readonly Vec3f RicartenAnchorWorld = new Vec3f(-103.84f, 0.0f, 749.52f);

        public const float RicartenPrimarySpawnPtX = 2592.0f;
        public const float RicartenPrimarySpawnPtZ = -18566.0f;
        public static readonly Vec3f RicartenPrimarySpawnLocal = new Vec3f(0.16f, 13.18f, -6.88f);
        public static readonly Vec3f RicartenHopySpawnLocal = new Vec3f(1.56f, 13.18f, -3.28f);

        // Ricarten playable local bounds (shifted by -RicartenAnchorWorld)
        public const float RicartenMinX = -130.0f;
        public const float RicartenMaxX = 250.0f;
        public const float RicartenMinY = -20.0f;
        public const float RicartenMaxY = 80.0f;
        public const float RicartenMinZ = -230.0f;
        public const float RicartenMaxZ = 155.0f;

        // Movement & Anti-cheat reference speeds (meters/second)
        public const float PlayerWalkSpeedMps = 4.2f;
        public const float PlayerRunSpeedMps = 7.2f;
        public const float MaxAllowedMoveSpeedMps = 12.0f;
        public const float MaxAllowedVerticalDeltaPerSec = 25.0f;
    }
}
