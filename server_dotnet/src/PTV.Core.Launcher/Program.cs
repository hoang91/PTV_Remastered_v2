#nullable enable
using System;
using System.Threading.Tasks;
using Ptv.Shared.Security;

namespace Ptv.Launcher
{
    internal static class Program
    {
        public static async Task<int> Main(string[] args)
        {
            if (args.Length < 1 || !string.Equals(args[0], "sync", StringComparison.OrdinalIgnoreCase))
            {
                Console.WriteLine("PTV.Launcher — Differential Cloudflare R2 Auto-Updater (AES-256 PTV3 + Atomic Rollback)");
                Console.WriteLine("  sync --source <dir|https-url> --target <install-dir> --key-pass <pass> [--prev-key-pass <oldpass>]");
                return 1;
            }

            string? source = null;
            string? target = null;
            string? keyPass = null;
            string? prevKeyPass = null;

            try
            {
                for (int i = 1; i < args.Length; i++)
                {
                    string a = args[i];
                    string Next() => i + 1 < args.Length ? args[++i] : throw new ArgumentException($"Missing value for {a}");
                    switch (a)
                    {
                        case "--source": source = Next(); break;
                        case "--target": target = Next(); break;
                        case "--key-pass": keyPass = Next(); break;
                        case "--prev-key-pass": prevKeyPass = Next(); break;
                        default: throw new ArgumentException($"Unknown flag: {a}");
                    }
                }
                if (string.IsNullOrWhiteSpace(source) || string.IsNullOrWhiteSpace(target) || string.IsNullOrWhiteSpace(keyPass))
                {
                    throw new ArgumentException("Required flags: --source, --target, --key-pass");
                }
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"[PTV.Launcher] Invalid CLI arguments: {ex.Message}");
                return 1;
            }

            using var keyRing = new PtvVfsKeyRing();
            byte[] activeKey = PtvVfsCrypto.DeriveMasterKeyFromPassphrase(keyPass);
            try { keyRing.RegisterActiveKey("active", activeKey); }
            finally { Array.Clear(activeKey, 0, activeKey.Length); }
            if (!string.IsNullOrWhiteSpace(prevKeyPass))
            {
                byte[] prevKey = PtvVfsCrypto.DeriveMasterKeyFromPassphrase(prevKeyPass);
                try { keyRing.RegisterFallbackKey("previous", prevKey); }
                finally { Array.Clear(prevKey, 0, prevKey.Length); }
            }

            PatchSyncResult res = await DifferentialPatchEngine.SyncAsync(
                source, target, keyRing, requireSignedManifest: true).ConfigureAwait(false);
            if (!res.Success)
            {
                Console.Error.WriteLine($"[PTV.Launcher] SYNC FAILED (RolledBack={res.RolledBack}): {res.Error}");
                return 1;
            }

            Console.WriteLine(
                $"[PTV.Launcher] SYNC OK | Total={res.TotalManifestBundles} | DeltaDownloaded={res.DownloadedDeltaCount} ({res.DownloadedDeltaBytes:N0}B) | " +
                $"UnchangedSkipped={res.UnchangedSkippedCount} | ObsoleteRemoved={res.ObsoleteRemovedCount}");
            return 0;
        }
    }
}
