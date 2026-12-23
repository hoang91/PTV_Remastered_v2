using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;

namespace Ptv.LoadBot
{
    public sealed class LoadTestResult
    {
        public int TargetBots { get; set; }
        public long ConnectedCount { get; set; }
        public long AuthOkCount { get; set; }
        public long FailedConnectCount { get; set; }
        public long UnexpectedDisconnectCount { get; set; }
        public long MovePacketsSent { get; set; }
        public long ActionPacketsSent { get; set; }
        public long SnapshotsReceived { get; set; }
        public long EnterAoiReceived { get; set; }
        public long LeaveAoiReceived { get; set; }
        public long PongsReceived { get; set; }
        public double AvgRttMs { get; set; }
        public long MaxRttMs { get; set; }
        public long MaxVisiblePeersSeen { get; set; }
        public long ProtocolDecodeErrors { get; set; }
        public double RampUpSeconds { get; set; }
        public double HoldSeconds { get; set; }
    }

    public static class LoadTestRunner
    {
        public static async Task<LoadTestResult> RunAsync(
            string host,
            int port,
            int targetBots,
            int durationSeconds,
            int moveIntervalMs,
            int connectConcurrency,
            CancellationToken externalCt = default)
        {
            var stats = new BotStats();
            var bots = new List<BotClient>(targetBots);
            for (int i = 0; i < targetBots; i++)
            {
                bots.Add(new BotClient(i + 1, host, port, moveIntervalMs, stats));
            }

            Console.WriteLine($"[PTV.LoadBot] Connecting {targetBots} real TCP bots to {host}:{port} (concurrency={connectConcurrency})...");
            var rampSw = Stopwatch.StartNew();

            using var connectGate = new SemaphoreSlim(Math.Max(1, connectConcurrency));
            Task<bool>[] connectTasks = new Task<bool>[targetBots];
            for (int i = 0; i < targetBots; i++)
            {
                BotClient bot = bots[i];
                connectTasks[i] = Task.Run(async () =>
                {
                    await connectGate.WaitAsync(externalCt).ConfigureAwait(false);
                    try
                    {
                        using var timeoutCts = CancellationTokenSource.CreateLinkedTokenSource(externalCt);
                        timeoutCts.CancelAfter(TimeSpan.FromSeconds(10));
                        return await bot.ConnectAndAuthAsync(timeoutCts.Token).ConfigureAwait(false);
                    }
                    finally
                    {
                        connectGate.Release();
                    }
                }, externalCt);
            }

            await Task.WhenAll(connectTasks).ConfigureAwait(false);
            rampSw.Stop();

            Console.WriteLine(
                $"[PTV.LoadBot] Ramp-up finished in {rampSw.Elapsed.TotalSeconds:F2}s: " +
                $"AuthOk={stats.AuthOkCount}/{targetBots}, Failed={stats.FailedConnectCount}. " +
                $"Holding active simulation for {durationSeconds}s...");

            using var holdCts = CancellationTokenSource.CreateLinkedTokenSource(externalCt);
            holdCts.CancelAfter(TimeSpan.FromSeconds(durationSeconds));

            var holdSw = Stopwatch.StartNew();
            var activeTasks = new List<Task>(targetBots);
            for (int i = 0; i < bots.Count; i++)
            {
                if (bots[i].IsAuthenticated)
                {
                    activeTasks.Add(bots[i].RunActiveLoopAsync(holdCts.Token));
                }
            }

            await Task.WhenAll(activeTasks).ConfigureAwait(false);
            holdSw.Stop();

            Console.WriteLine($"[PTV.LoadBot] Hold complete ({holdSw.Elapsed.TotalSeconds:F2}s). Disconnecting {activeTasks.Count} bots cleanly...");

            Task[] disconnectTasks = new Task[bots.Count];
            for (int i = 0; i < bots.Count; i++)
            {
                disconnectTasks[i] = bots[i].CleanDisconnectAsync();
            }
            await Task.WhenAll(disconnectTasks).ConfigureAwait(false);

            double avgRtt = stats.PongsReceived > 0 ? stats.TotalRttMsSum / (double)stats.PongsReceived : 0.0;
            return new LoadTestResult
            {
                TargetBots = targetBots,
                ConnectedCount = stats.ConnectedCount,
                AuthOkCount = stats.AuthOkCount,
                FailedConnectCount = stats.FailedConnectCount,
                UnexpectedDisconnectCount = stats.UnexpectedDisconnectCount,
                MovePacketsSent = stats.MovePacketsSent,
                ActionPacketsSent = stats.ActionPacketsSent,
                SnapshotsReceived = stats.SnapshotsReceived,
                EnterAoiReceived = stats.EnterAoiReceived,
                LeaveAoiReceived = stats.LeaveAoiReceived,
                PongsReceived = stats.PongsReceived,
                AvgRttMs = Math.Round(avgRtt, 2),
                MaxRttMs = stats.MaxRttMs,
                MaxVisiblePeersSeen = stats.MaxVisiblePeersSeen,
                ProtocolDecodeErrors = stats.ProtocolDecodeErrors,
                RampUpSeconds = Math.Round(rampSw.Elapsed.TotalSeconds, 2),
                HoldSeconds = Math.Round(holdSw.Elapsed.TotalSeconds, 2)
            };
        }
    }
}
