using System;
using System.Globalization;
using System.IO;
using System.Net;
using System.Security.Cryptography.X509Certificates;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using Ptv.Gateway.Network;
using Ptv.ZoneServer.Simulation;

namespace Ptv.Gateway
{
    internal static class Program
    {
        public static async Task<int> Main(string[] args)
        {
            var gwCfg = new GatewayConfig();
            var zoneCfg = new ZoneConfig();
            double statsIntervalSec = 5.0;
            string? readyFile = null;
            string? stopFile = null;
            string? metricsOut = null;

            try
            {
                static int ParseIntRange(string flag, string raw, int min, int max)
                {
                    int v = int.Parse(raw, CultureInfo.InvariantCulture);
                    if (v < min || v > max) throw new ArgumentOutOfRangeException(flag, $"{flag} must be {min}..{max} (got {v})");
                    return v;
                }
                static double ParseDoubleRange(string flag, string raw, double min, double max)
                {
                    double v = double.Parse(raw, CultureInfo.InvariantCulture);
                    if (!double.IsFinite(v) || v < min || v > max) throw new ArgumentOutOfRangeException(flag, $"{flag} must be finite {min}..{max} (got {raw})");
                    return v;
                }
                static float ParseFloatRange(string flag, string raw, float min, float max)
                {
                    float v = float.Parse(raw, CultureInfo.InvariantCulture);
                    if (!float.IsFinite(v) || v < min || v > max) throw new ArgumentOutOfRangeException(flag, $"{flag} must be finite {min}..{max} (got {raw})");
                    return v;
                }

                for (int i = 0; i < args.Length; i++)
                {
                    string a = args[i];
                    string Next() => i + 1 < args.Length ? args[++i] : throw new ArgumentException($"Missing value for {a}");

                    switch (a)
                    {
                        case "--bind":
                        {
                            string ipStr = Next();
                            if (!IPAddress.TryParse(ipStr, out _)) throw new ArgumentException($"Invalid --bind IP: {ipStr}");
                            gwCfg.BindAddress = ipStr;
                            break;
                        }
                        case "--port": gwCfg.Port = ParseIntRange(a, Next(), 0, 65535); break;
                        case "--max-connections": gwCfg.MaxConnections = ParseIntRange(a, Next(), 1, 50_000); break;
                        case "--max-conn-per-ip": gwCfg.MaxConnectionsPerIp = ParseIntRange(a, Next(), 0, 50_000); break;
                        case "--max-conn-rate-per-ip": gwCfg.MaxNewConnectionsPerIpPerMinute = ParseIntRange(a, Next(), 0, 100_000); break;
                        case "--exempt-loopback-ip-cap": gwCfg.ExemptLoopbackFromIpCap = bool.Parse(Next()); break;
                        case "--pre-auth-timeout": gwCfg.PreAuthTimeoutSeconds = ParseDoubleRange(a, Next(), 0.0, 3600.0); break;
                        case "--idle-timeout": gwCfg.IdleTimeoutSeconds = ParseDoubleRange(a, Next(), 0.0, 86400.0); break;
                        case "--plaza-cap": gwCfg.PlazaSpawnCap = ParseIntRange(a, Next(), 1, 50_000); break;
                        case "--map-id": zoneCfg.MapId = ushort.Parse(Next(), CultureInfo.InvariantCulture); break;
                        case "--resume-grace": gwCfg.ResumeGraceSeconds = ParseDoubleRange(a, Next(), 0.0, 3600.0); break;
                        case "--max-peers": zoneCfg.MaxVisiblePeers = ParseIntRange(a, Next(), 1, 179); break;
                        case "--crowd-threshold": zoneCfg.CrowdThreshold = ParseIntRange(a, Next(), 1, 50_000); break;
                        case "--normal-stride": zoneCfg.NormalSnapshotTickStride = ParseIntRange(a, Next(), 1, 100); break;
                        case "--crowd-stride": zoneCfg.CrowdSnapshotTickStride = ParseIntRange(a, Next(), 1, 100); break;
                        case "--cell-size": zoneCfg.CellSizeMeters = ParseFloatRange(a, Next(), 1.0f, 1000.0f); break;
                        case "--stats-interval": statsIntervalSec = ParseDoubleRange(a, Next(), 0.0, 3600.0); break;
                        case "--ready-file": readyFile = Next(); break;
                        case "--stop-file": stopFile = Next(); break;
                        case "--metrics-out": metricsOut = Next(); break;
                        case "--tls-pfx":
                        {
                            string pfxPath = Next();
                            string pfxPass = string.Empty;
                            if (i + 2 < args.Length && args[i + 1] == "--tls-pass") { i++; pfxPass = Next(); }
                            if (!File.Exists(pfxPath)) throw new FileNotFoundException($"TLS certificate not found: {pfxPath}");
                            gwCfg.TlsCertificate = X509CertificateLoader.LoadPkcs12FromFile(pfxPath, pfxPass);
                            break;
                        }
                        case "--tls-pass": Next(); break;
                        default:
                            throw new ArgumentException($"Unknown CLI flag: {a}");
                    }
                }
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"[PTV.Core.Gateway] Invalid CLI arguments: {ex.Message}");
                return 1;
            }

            using var cts = new CancellationTokenSource();
            Console.CancelKeyPress += (_, e) => { e.Cancel = true; cts.Cancel(); };

            await using var server = new GatewayServer(gwCfg, zoneCfg);
            server.Start();

            Console.WriteLine(
                $"[PTV.Core.Gateway] Listening on {gwCfg.BindAddress}:{server.BoundPort} | Tick={zoneCfg.TickRateHz}Hz | " +
                $"Cell={zoneCfg.CellSizeMeters}m | MaxPeers={zoneCfg.MaxVisiblePeers} | CrowdThresh={zoneCfg.CrowdThreshold}");

            if (!string.IsNullOrEmpty(readyFile))
            {
                string? dir = Path.GetDirectoryName(readyFile);
                if (!string.IsNullOrEmpty(dir)) Directory.CreateDirectory(dir);
                string tmpReady = readyFile + ".tmp";
                await File.WriteAllTextAsync(tmpReady, server.BoundPort.ToString(CultureInfo.InvariantCulture)).ConfigureAwait(false);
                File.Move(tmpReady, readyFile, overwrite: true);
            }

            double peakWorkingSetMb = 0.0;
            double peakManagedHeapMb = 0.0;
            var lastStats = DateTime.UtcNow;

            while (!cts.IsCancellationRequested)
            {
                if (!string.IsNullOrEmpty(stopFile) && File.Exists(stopFile)) break;

                GatewayMetricsSnapshot m = server.CaptureMetrics();
                if (m.WorkingSetMb > peakWorkingSetMb) peakWorkingSetMb = m.WorkingSetMb;
                if (m.ManagedHeapMb > peakManagedHeapMb) peakManagedHeapMb = m.ManagedHeapMb;

                if (statsIntervalSec > 0 && (DateTime.UtcNow - lastStats).TotalSeconds >= statsIntervalSec)
                {
                    lastStats = DateTime.UtcNow;
                    Console.WriteLine(
                        $"[PTV.Core.Gateway] Conn={m.ActiveConnections} (Peak={m.PeakActiveConnections}) | Entities={m.Zone.CurrentEntities} | " +
                        $"TickAvg={m.Zone.AvgTickMs:F2}ms P99={m.Zone.P99TickMs:F2}ms | RAM={m.WorkingSetMb:F1}MB");
                }

                try { await Task.Delay(200, cts.Token).ConfigureAwait(false); }
                catch (OperationCanceledException) { break; }
            }

            GatewayMetricsSnapshot preStop = server.CaptureMetrics();
            if (preStop.WorkingSetMb > peakWorkingSetMb) peakWorkingSetMb = preStop.WorkingSetMb;
            if (preStop.ManagedHeapMb > peakManagedHeapMb) peakManagedHeapMb = preStop.ManagedHeapMb;

            await server.StopAsync().ConfigureAwait(false);
            GatewayMetricsSnapshot postStop = server.CaptureMetrics();

            if (!string.IsNullOrEmpty(metricsOut))
            {
                string? dir = Path.GetDirectoryName(metricsOut);
                if (!string.IsNullOrEmpty(dir)) Directory.CreateDirectory(dir);
                var payload = new
                {
                    boundPort = preStop.BoundPort,
                    peakActiveConnections = preStop.PeakActiveConnections,
                    postStopActiveEntities = postStop.Zone.CurrentEntities,
                    totalAuthOk = preStop.TotalAuthOk,
                    peakWorkingSetMb = Math.Round(peakWorkingSetMb, 2),
                    peakManagedHeapMb = Math.Round(peakManagedHeapMb, 2),
                    tickAvgMs = Math.Round(preStop.Zone.AvgTickMs, 3),
                    tickP95Ms = Math.Round(preStop.Zone.P95TickMs, 3),
                    tickP99Ms = Math.Round(preStop.Zone.P99TickMs, 3),
                    tickMaxMs = Math.Round(preStop.Zone.MaxTickMs, 3),
                    totalSnapshotsSent = preStop.Zone.TotalSnapshotsSent,
                    totalCrowdThrottledUpdates = preStop.Zone.TotalCrowdThrottledUpdates
                };
                await File.WriteAllTextAsync(metricsOut, JsonSerializer.Serialize(payload, new JsonSerializerOptions { WriteIndented = true })).ConfigureAwait(false);
            }

            Console.WriteLine(
                $"[PTV.Core.Gateway] Stopped cleanly. PeakCCU={preStop.PeakActiveConnections} | TickAvg={preStop.Zone.AvgTickMs:F2}ms | " +
                $"TickP99={preStop.Zone.P99TickMs:F2}ms | PeakRAM={peakWorkingSetMb:F1}MB | RemainingEntities={postStop.Zone.CurrentEntities}");
            return 0;
        }
    }
}
