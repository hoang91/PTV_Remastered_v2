using System;

namespace Ptv.ZoneServer.Simulation
{
    public readonly struct TickMetricsSnapshot
    {
        public readonly long TotalTicks;
        public readonly double AvgTickMs;
        public readonly double P50TickMs;
        public readonly double P95TickMs;
        public readonly double P99TickMs;
        public readonly double MaxTickMs;
        public readonly int CurrentEntities;
        public readonly int PeakEntities;
        public readonly long TotalSnapshotsSent;
        public readonly long TotalEnterSent;
        public readonly long TotalLeaveSent;
        public readonly long TotalActionsBroadcast;
        public readonly long TotalCrowdThrottledUpdates;
        public readonly long TotalAntiCheatRejects;
        public readonly int SampleCount;

        public TickMetricsSnapshot(
            long totalTicks,
            double avgTickMs,
            double p50TickMs,
            double p95TickMs,
            double p99TickMs,
            double maxTickMs,
            int currentEntities,
            int peakEntities,
            long totalSnapshotsSent,
            long totalEnterSent,
            long totalLeaveSent,
            long totalActionsBroadcast,
            long totalCrowdThrottledUpdates,
            long totalAntiCheatRejects,
            int sampleCount)
        {
            TotalTicks = totalTicks;
            AvgTickMs = avgTickMs;
            P50TickMs = p50TickMs;
            P95TickMs = p95TickMs;
            P99TickMs = p99TickMs;
            MaxTickMs = maxTickMs;
            CurrentEntities = currentEntities;
            PeakEntities = peakEntities;
            TotalSnapshotsSent = totalSnapshotsSent;
            TotalEnterSent = totalEnterSent;
            TotalLeaveSent = totalLeaveSent;
            TotalActionsBroadcast = totalActionsBroadcast;
            TotalCrowdThrottledUpdates = totalCrowdThrottledUpdates;
            TotalAntiCheatRejects = totalAntiCheatRejects;
            SampleCount = sampleCount;
        }
    }

    public sealed class TickMetrics
    {
        private const int RingCapacity = 4096;
        private readonly object _lock = new();
        private readonly double[] _ringMs = new double[RingCapacity];
        private int _ringIndex;
        private int _ringCount;

        private long _totalTicks;
        private double _sumMs;
        private double _maxMs;
        private int _currentEntities;
        private int _peakEntities;
        private long _totalSnapshotsSent;
        private long _totalEnterSent;
        private long _totalLeaveSent;
        private long _totalActionsBroadcast;
        private long _totalCrowdThrottledUpdates;
        private long _totalAntiCheatRejects;

        public void RecordTick(
            double elapsedMs,
            int activeEntities,
            long snapshotsDelta,
            long enterDelta,
            long leaveDelta,
            long actionDelta,
            long crowdThrottledDelta,
            long antiCheatDelta)
        {
            lock (_lock)
            {
                _totalTicks++;
                _sumMs += elapsedMs;
                if (elapsedMs > _maxMs) _maxMs = elapsedMs;

                _ringMs[_ringIndex] = elapsedMs;
                _ringIndex = (_ringIndex + 1) % RingCapacity;
                if (_ringCount < RingCapacity) _ringCount++;

                _currentEntities = activeEntities;
                if (activeEntities > _peakEntities) _peakEntities = activeEntities;

                _totalSnapshotsSent += snapshotsDelta;
                _totalEnterSent += enterDelta;
                _totalLeaveSent += leaveDelta;
                _totalActionsBroadcast += actionDelta;
                _totalCrowdThrottledUpdates += crowdThrottledDelta;
                _totalAntiCheatRejects += antiCheatDelta;
            }
        }

        public TickMetricsSnapshot CaptureSnapshot()
        {
            lock (_lock)
            {
                if (_ringCount == 0)
                {
                    return new TickMetricsSnapshot(
                        _totalTicks, 0, 0, 0, 0, 0,
                        _currentEntities, _peakEntities,
                        _totalSnapshotsSent, _totalEnterSent, _totalLeaveSent,
                        _totalActionsBroadcast, _totalCrowdThrottledUpdates, _totalAntiCheatRejects, 0);
                }

                double[] sorted = new double[_ringCount];
                Array.Copy(_ringMs, 0, sorted, 0, _ringCount);
                Array.Sort(sorted);

                double avg = _totalTicks > 0 ? _sumMs / _totalTicks : 0.0;
                double p50 = Percentile(sorted, 0.50);
                double p95 = Percentile(sorted, 0.95);
                double p99 = Percentile(sorted, 0.99);

                return new TickMetricsSnapshot(
                    _totalTicks, avg, p50, p95, p99, _maxMs,
                    _currentEntities, _peakEntities,
                    _totalSnapshotsSent, _totalEnterSent, _totalLeaveSent,
                    _totalActionsBroadcast, _totalCrowdThrottledUpdates, _totalAntiCheatRejects,
                    _ringCount);
            }
        }

        private static double Percentile(double[] sorted, double p)
        {
            if (sorted.Length == 0) return 0.0;
            int idx = (int)Math.Ceiling(p * sorted.Length) - 1;
            if (idx < 0) idx = 0;
            if (idx >= sorted.Length) idx = sorted.Length - 1;
            return sorted[idx];
        }
    }
}
