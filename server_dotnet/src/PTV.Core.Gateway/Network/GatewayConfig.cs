using System.Security.Cryptography.X509Certificates;

namespace Ptv.Gateway.Network
{
    /// <summary>
    /// Pure High-CCU Network, Security &amp; TLS 1.3 Gateway configuration.
    /// </summary>
    public sealed class GatewayConfig
    {
        public string BindAddress { get; set; } = "127.0.0.1";
        public int Port { get; set; } = 7780;
        public int ListenBacklog { get; set; } = 4096;
        public int MaxConnections { get; set; } = 6000;
        public double ResumeGraceSeconds { get; set; } = 30.0;

        // Per-connection flood &amp; DoS protection
        public double RateLimitPacketsPerSec { get; set; } = 60.0;
        public double RateLimitPacketBurst { get; set; } = 120.0;
        public double RateLimitBytesPerSec { get; set; } = 16384.0;
        public double RateLimitByteBurst { get; set; } = 32768.0;

        // Slowloris, Idle &amp; Per-IP protection
        public double PreAuthTimeoutSeconds { get; set; } = 10.0;
        public double IdleTimeoutSeconds { get; set; } = 60.0;
        public int MaxConnectionsPerIp { get; set; } = 64;
        public int MaxNewConnectionsPerIpPerMinute { get; set; } = 180;
        public bool ExemptLoopbackFromIpCap { get; set; } = true;

        // Bounded outbound queue &amp; slow-reader eviction
        public int MaxReliableQueueBytes { get; set; } = 65536;
        public int ReceiveBufferBytes { get; set; } = 8192;
        public int SendTimeoutMs { get; set; } = 5000;

        // Plaza clustering cap for high-CCU stress drills
        public int PlazaSpawnCap { get; set; } = 500;

        // Strict 64-bit sliding-window packet sequence anti-replay guard
        public bool EnforceActionReplayGuard { get; set; } = false;

        // Optional TLS 1.3 / 1.2 Transport Encryption
        public X509Certificate2? TlsCertificate { get; set; }
        public int TlsHandshakeTimeoutMs { get; set; } = 5000;
    }
}
