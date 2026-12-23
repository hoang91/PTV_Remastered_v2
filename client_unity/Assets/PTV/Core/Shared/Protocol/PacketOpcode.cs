namespace Ptv.Shared.Protocol
{
    /// <summary>
    /// Core v2 Transport, Session &amp; Spatial AOI Opcodes (1..30).
    /// Gameplay vertical slices reserve ranges >= 40 and register handlers via IGatewayPacketHandler.
    /// </summary>
    public enum PacketOpcode : ushort
    {
        Invalid = 0,

        // Handshake & Session Lifecycle
        HelloAuthReq = 1,
        HelloAuthRes = 2,
        ResumeSessionReq = 3,
        ResumeSessionRes = 4,
        PingReq = 5,
        PongRes = 6,

        // Core Spatial Movement & Action Broadcast
        MoveInputCmd = 10,
        ActionEventCmd = 11,
        ActionBroadcastMsg = 12,

        // Authoritative World & Spatial AOI Updates
        WorldSnapshotMsg = 20,
        EntityEnterAoiMsg = 21,
        EntityLeaveAoiMsg = 22,

        // Control
        DisconnectNoticeMsg = 30
    }

    public enum DisconnectReason : byte
    {
        ClientRequested = 0,
        ProtocolError = 1,
        RateLimitExceeded = 2,
        SessionReplaced = 3,
        ServerShutdown = 4,
        InvalidResumeToken = 5,
        SlowClientBackpressure = 6,
        AntiCheatViolation = 7,
        IdleTimeout = 8
    }

    public enum AuthResultCode : byte
    {
        Ok = 0,
        VersionMismatch = 1,
        InvalidName = 2,
        ServerFull = 3,
        InvalidResumeToken = 4,
        SessionExpired = 5,
        InvalidCredentials = 6,
        AccountAlreadyExists = 7,
        CharacterNameTaken = 8,
        CharacterNotFound = 9,
        CharacterLimitReached = 10,
        AlreadyLoggedIn = 11
    }

    public static class PacketLimits
    {
        public const ushort ProtocolVersion = 2;
        public const int HeaderBytes = 4;
        public const int MaxPayloadBytes = 4096;
        public const int MaxFrameBytes = HeaderBytes + MaxPayloadBytes;
        public const int MaxPlayerNameUtf8Bytes = 32;
        public const int ResumeTokenBytes = 16;
        public const int MaxSnapshotEntities = 180;
        public const int MaxLeaveEntities = 256;
    }
}
