using System;
using System.Diagnostics;

namespace Ptv.Gateway.Network
{
    /// <summary>
    /// Dual token-bucket limiter (packet count + byte bandwidth) using monotonic timestamps.
    /// </summary>
    public sealed class TokenBucketLimiter
    {
        private readonly double _packetRate;
        private readonly double _packetBurst;
        private readonly double _byteRate;
        private readonly double _byteBurst;

        private double _packetTokens;
        private double _byteTokens;
        private long _lastTimestamp;

        public TokenBucketLimiter(double packetsPerSec, double packetBurst, double bytesPerSec, double byteBurst)
        {
            // QA-090: Guard against NaN/Infinity rates which would make comparisons permanently false and disable rate limiting!
            _packetRate = double.IsFinite(packetsPerSec) ? Math.Max(1.0, packetsPerSec) : 60.0;
            _packetBurst = double.IsFinite(packetBurst) ? Math.Max(1.0, packetBurst) : 120.0;
            _byteRate = double.IsFinite(bytesPerSec) ? Math.Max(64.0, bytesPerSec) : 16384.0;
            _byteBurst = double.IsFinite(byteBurst) ? Math.Max(64.0, byteBurst) : 32768.0;
            _packetTokens = _packetBurst;
            _byteTokens = _byteBurst;
            _lastTimestamp = Stopwatch.GetTimestamp();
        }

        public bool TryConsume(int packetCount, int byteCount)
        {
            if (packetCount <= 0 || byteCount < 0)
            {
                return false;
            }
            long now = Stopwatch.GetTimestamp();
            double elapsedSec = (now - _lastTimestamp) / (double)Stopwatch.Frequency;
            if (elapsedSec > 0.0)
            {
                _packetTokens = Math.Min(_packetBurst, _packetTokens + elapsedSec * _packetRate);
                _byteTokens = Math.Min(_byteBurst, _byteTokens + elapsedSec * _byteRate);
                _lastTimestamp = now;
            }

            if (_packetTokens < packetCount || _byteTokens < byteCount)
            {
                return false;
            }

            _packetTokens -= packetCount;
            _byteTokens -= byteCount;
            return true;
        }
    }
}
