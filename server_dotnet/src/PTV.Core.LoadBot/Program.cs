using System;
using System.Globalization;
using System.IO;
using System.Text.Json;
using System.Threading.Tasks;

namespace Ptv.LoadBot
{
    internal static class Program
    {
        public static async Task<int> Main(string[] args)
        {
            string host = "127.0.0.1";
            int port = 7780;
            int bots = 3000;
            int durationSec = 10;
            int moveIntervalMs = 200; // 5 Hz client movement updates (realistic MMO client rate)
            int connectConcurrency = 200;
            string? reportOut = null;

            try
            {
                for (int i = 0; i < args.Length; i++)
                {
                    string a = args[i];
                    string Next()
                    {
                        if (i + 1 >= args.Length) throw new ArgumentException($"Missing value for {a}");
                        return args[++i];
                    }

                    switch (a)
                    {
                        case "--host": host = Next(); break;
                        case "--port":
                            port = int.Parse(Next(), CultureInfo.InvariantCulture);
                            if (port < 1 || port > 65535) throw new ArgumentOutOfRangeException(nameof(port), "Port must be 1..65535");
                            break;
                        case "--bots":
                            bots = int.Parse(Next(), CultureInfo.InvariantCulture);
                            if (bots < 1 || bots > 20000) throw new ArgumentOutOfRangeException(nameof(bots), "Bots must be 1..20000");
                            break;
                        case "--duration":
                            durationSec = int.Parse(Next(), CultureInfo.InvariantCulture);
                            if (durationSec < 1 || durationSec > 3600) throw new ArgumentOutOfRangeException(nameof(durationSec), "Duration must be 1..3600s");
                            break;
                        case "--move-interval-ms":
                            moveIntervalMs = int.Parse(Next(), CultureInfo.InvariantCulture);
                            if (moveIntervalMs < 20 || moveIntervalMs > 10000) throw new ArgumentOutOfRangeException(nameof(moveIntervalMs));
                            break;
                        case "--concurrency":
                            connectConcurrency = int.Parse(Next(), CultureInfo.InvariantCulture);
                            if (connectConcurrency < 1 || connectConcurrency > 2000) throw new ArgumentOutOfRangeException(nameof(connectConcurrency));
                            break;
                        case "--report-out": reportOut = Next(); break;
                        default: throw new ArgumentException($"Unknown CLI flag: {a}");
                    }
                }
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"[PTV.LoadBot] Invalid CLI arguments: {ex.Message}");
                return 1;
            }

            LoadTestResult result = await LoadTestRunner.RunAsync(
                host,
                port,
                bots,
                durationSec,
                moveIntervalMs,
                connectConcurrency).ConfigureAwait(false);

            Console.WriteLine(
                $"[PTV.LoadBot] DONE | AuthOk={result.AuthOkCount}/{result.TargetBots} | " +
                $"UnexpectedDrops={result.UnexpectedDisconnectCount} | DecodeErr={result.ProtocolDecodeErrors} | " +
                $"MovesTx={result.MovePacketsSent} | SnapshotsRx={result.SnapshotsReceived} | " +
                $"EnterRx={result.EnterAoiReceived} | LeaveRx={result.LeaveAoiReceived} | " +
                $"MaxPeersSeen={result.MaxVisiblePeersSeen} | AvgRTT={result.AvgRttMs:F2}ms (Max={result.MaxRttMs}ms)");

            if (!string.IsNullOrEmpty(reportOut))
            {
                string? dir = Path.GetDirectoryName(reportOut);
                if (!string.IsNullOrEmpty(dir)) Directory.CreateDirectory(dir);
                string json = JsonSerializer.Serialize(result, new JsonSerializerOptions { WriteIndented = true });
                await File.WriteAllTextAsync(reportOut, json).ConfigureAwait(false);
            }

            return result.ProtocolDecodeErrors == 0 && result.UnexpectedDisconnectCount == 0 ? 0 : 1;
        }
    }
}
