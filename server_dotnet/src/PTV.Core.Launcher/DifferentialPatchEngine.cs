#nullable enable
using System;
using System.Collections.Generic;
using System.IO;
using System.Net.Http;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using Ptv.Shared.Security;

namespace Ptv.Launcher
{
    public sealed class LauncherManifest
    {
        public string Format { get; set; } = string.Empty;
        public int ManifestVersion { get; set; }
        public string Platform { get; set; } = "windows";
        public string CdnBaseUrl { get; set; } = string.Empty;
        public DateTime GeneratedUtc { get; set; }
        public int TotalBundles { get; set; }
        public long TotalPlainBytes { get; set; }
        public long TotalEncryptedBytes { get; set; }
        public string ManifestSignature { get; set; } = string.Empty;
        public List<LauncherManifestBundle> Bundles { get; set; } = new();
    }

    public sealed class LauncherManifestBundle
    {
        public string BundleId { get; set; } = string.Empty;
        public string PakFileName { get; set; } = string.Empty;
        public string RelativeUrl { get; set; } = string.Empty;
        public long PlainBytes { get; set; }
        public long EncryptedBytes { get; set; }
        public string PlainSha256 { get; set; } = string.Empty;
        public string EncryptedSha256 { get; set; } = string.Empty;
    }

    public sealed class PatchSyncResult
    {
        public bool Success { get; set; }
        public bool RolledBack { get; set; }
        public int TotalManifestBundles { get; set; }
        public int UnchangedSkippedCount { get; set; }
        public int DownloadedDeltaCount { get; set; }
        public long DownloadedDeltaBytes { get; set; }
        public int ObsoleteRemovedCount { get; set; }
        public string Error { get; set; } = string.Empty;
    }

    /// <summary>
    /// Phase 4.4 Production PC Differential Auto-Update Engine (Cloudflare R2 CDN / Local Mirror):
    /// - Fetches remote cdn_manifest.json and validates every PakFileName against path traversal.
    /// - Computes SHA-256 of existing installed .ptvpak files and downloads ONLY missing/changed deltas.
    /// - Verifies BOTH EncryptedSha256 AND PTV3 AES-256-CBC + HMAC-SHA256 decryption via PtvVfsKeyRing
    ///   (supporting zero-downtime key rotation) inside .staging/ BEFORE touching live files.
    /// - Commits atomically with automatic .rollback/ restoration on ANY integrity/MITM error.
    /// </summary>
    public sealed class DifferentialPatchEngine
    {
        public const int MaxManifestBytes = 2 * 1024 * 1024;      // QA-080: 2 MB manifest cap (blocks JSON bomb)
        public const int MaxManifestBundles = 2048;               // QA-080: Max bundles per CDN manifest
        public const long MaxSingleBundleBytes = 512L * 1024 * 1024; // QA-080: 512 MB per-bundle cap

        private static readonly JsonSerializerOptions JsonReadOpts = new() { PropertyNameCaseInsensitive = true };

        public static bool IsSafePakFileName(string? name)
        {
            if (string.IsNullOrWhiteSpace(name)) return false;
            if (Path.IsPathRooted(name)) return false;
            if (name.Contains("..", StringComparison.Ordinal) || name.Contains('/') || name.Contains('\\') || name.Contains(':'))
                return false;
            if (!name.EndsWith(".ptvpak", StringComparison.OrdinalIgnoreCase)) return false;
            return string.Equals(Path.GetFileName(name), name, StringComparison.Ordinal);
        }

        public static async Task<PatchSyncResult> SyncAsync(
            string sourceRootOrUrl,
            string targetInstallDir,
            PtvVfsKeyRing keyRing,
            HttpClient? httpClient = null,
            CancellationToken ct = default,
            bool requireSignedManifest = false)
        {
            var result = new PatchSyncResult();
            if (string.IsNullOrWhiteSpace(sourceRootOrUrl) || string.IsNullOrWhiteSpace(targetInstallDir))
            {
                result.Error = "Source and target paths are required.";
                return result;
            }
            if (keyRing == null || keyRing.KeyCount == 0)
            {
                result.Error = "Valid PtvVfsKeyRing with at least 1 key is required.";
                return result;
            }

            bool isHttp = sourceRootOrUrl.StartsWith("http://", StringComparison.OrdinalIgnoreCase) ||
                          sourceRootOrUrl.StartsWith("https://", StringComparison.OrdinalIgnoreCase);

            string manifestJson;
            try
            {
                manifestJson = isHttp
                    ? await DownloadTextAsync(httpClient, CombineUrl(sourceRootOrUrl, "cdn_manifest.json"), ct).ConfigureAwait(false)
                    : await File.ReadAllTextAsync(Path.Combine(sourceRootOrUrl, "cdn_manifest.json"), Encoding.UTF8, ct).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                result.Error = $"Failed fetching cdn_manifest.json: {ex.Message}";
                return result;
            }

            if (manifestJson.Length > MaxManifestBytes)
            {
                result.Error = $"Security rejection: cdn_manifest.json exceeds {MaxManifestBytes} byte cap.";
                return result;
            }

            LauncherManifest? manifest;
            try
            {
                manifest = JsonSerializer.Deserialize<LauncherManifest>(manifestJson, JsonReadOpts);
            }
            catch (Exception ex)
            {
                result.Error = $"Invalid cdn_manifest.json: {ex.Message}";
                return result;
            }

            if (manifest == null || manifest.Bundles == null || manifest.Bundles.Count == 0 || manifest.Bundles.Count > MaxManifestBundles)
            {
                result.Error = "Manifest contains 0 bundles or exceeds max bundle limit.";
                return result;
            }

            // 1. Validate EVERY manifest entry strictly before touching disk (blocks path traversal & size bombs!)
            var expectedNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var canonicalEntries = new List<string>(manifest.Bundles.Count);
            for (int i = 0; i < manifest.Bundles.Count; i++)
            {
                LauncherManifestBundle b = manifest.Bundles[i];
                if (!IsSafePakFileName(b.PakFileName) || string.IsNullOrWhiteSpace(b.BundleId) ||
                    string.IsNullOrWhiteSpace(b.EncryptedSha256) || string.IsNullOrWhiteSpace(b.PlainSha256) ||
                    b.EncryptedBytes <= 0 || b.EncryptedBytes > MaxSingleBundleBytes ||
                    b.PlainBytes <= 0 || b.PlainBytes > MaxSingleBundleBytes)
                {
                    result.Error = $"Security rejection: unsafe, oversized, or incomplete manifest entry '{b.PakFileName}'";
                    return result;
                }
                if (!expectedNames.Add(b.PakFileName))
                {
                    result.Error = $"Duplicate PakFileName in manifest: {b.PakFileName}";
                    return result;
                }
                canonicalEntries.Add(PtvVfsCrypto.FormatManifestCanonicalEntry(
                    b.BundleId, b.PakFileName, b.PlainBytes, b.EncryptedBytes, b.PlainSha256, b.EncryptedSha256));
            }

            // QA-091: Cryptographic HMAC-SHA256 Manifest Signature Verification (blocks MITM bundle stripping/tamper)
            bool mustVerifySig = requireSignedManifest || !string.IsNullOrWhiteSpace(manifest.ManifestSignature);
            if (mustVerifySig)
            {
                if (manifest.ManifestVersion < 1 ||
                    !keyRing.VerifyManifestWithRing(manifest.ManifestVersion, manifest.Platform, canonicalEntries, manifest.ManifestSignature, out _))
                {
                    result.RolledBack = true;
                    result.Error = "Security rejection: cdn_manifest.json HMAC-SHA256 signature missing or invalid.";
                    return result;
                }
            }

            Directory.CreateDirectory(targetInstallDir);
            string targetRootFull = Path.GetFullPath(targetInstallDir);

            // QA-091: Anti-Downgrade Protection against replayed older signed manifests
            string localManifestPath = Path.Combine(targetRootFull, "cdn_manifest.json");
            if (File.Exists(localManifestPath))
            {
                try
                {
                    string localJson = await File.ReadAllTextAsync(localManifestPath, Encoding.UTF8, ct).ConfigureAwait(false);
                    LauncherManifest? localManifest = JsonSerializer.Deserialize<LauncherManifest>(localJson, JsonReadOpts);
                    if (localManifest != null && localManifest.ManifestVersion > 0 && manifest.ManifestVersion < localManifest.ManifestVersion)
                    {
                        result.RolledBack = true;
                        result.Error = $"Security rejection: Manifest downgrade blocked (installed v{localManifest.ManifestVersion} > remote v{manifest.ManifestVersion}).";
                        return result;
                    }
                }
                catch
                {
                    // Corrupted local manifest will be overwritten after full cryptographic verification of remote bundles
                }
            }

            string stagingDir = Path.Combine(targetRootFull, ".staging");
            string rollbackDir = Path.Combine(targetRootFull, ".rollback");

            if (Directory.Exists(stagingDir)) Directory.Delete(stagingDir, true);
            Directory.CreateDirectory(stagingDir);

            result.TotalManifestBundles = manifest.Bundles.Count;
            var stagedFiles = new List<(string PakName, string StagedPath)>();

            try
            {
                // 2. Differential scan: skip byte-identical up-to-date .ptvpak files (0-byte download!)
                for (int i = 0; i < manifest.Bundles.Count; i++)
                {
                    LauncherManifestBundle b = manifest.Bundles[i];
                    string livePath = Path.Combine(targetRootFull, b.PakFileName);
                    if (File.Exists(livePath))
                    {
                        byte[] existingBytes = await File.ReadAllBytesAsync(livePath, ct).ConfigureAwait(false);
                        string existingSha = PtvVfsCrypto.ComputeSha256Hex(existingBytes);
                        if (string.Equals(existingSha, b.EncryptedSha256, StringComparison.OrdinalIgnoreCase))
                        {
                            result.UnchangedSkippedCount++;
                            continue;
                        }
                    }

                    // 3. Download delta into .staging/ with strict size guard
                    if (!isHttp)
                    {
                        var srcInfo = new FileInfo(Path.Combine(sourceRootOrUrl, b.PakFileName));
                        if (!srcInfo.Exists || srcInfo.Length > MaxSingleBundleBytes)
                        {
                            result.RolledBack = true;
                            result.Error = $"Missing or oversized source bundle: {b.PakFileName}";
                            return result;
                        }
                    }
                    byte[] downloaded = isHttp
                        ? await DownloadBytesAsync(httpClient, CombineUrl(sourceRootOrUrl, b.PakFileName), ct).ConfigureAwait(false)
                        : await File.ReadAllBytesAsync(Path.Combine(sourceRootOrUrl, b.PakFileName), ct).ConfigureAwait(false);

                    // 4. Verify exact byte length + encrypted SHA-256 + zero UnityFS leak + PTV3 AES-256-CBC/HMAC-SHA256 + plain SHA-256!
                    if (downloaded.LongLength != b.EncryptedBytes || downloaded.LongLength > MaxSingleBundleBytes)
                    {
                        result.RolledBack = true;
                        result.Error = $"Integrity failure: EncryptedBytes mismatch on {b.PakFileName}";
                        return result;
                    }
                    string actualEncSha = PtvVfsCrypto.ComputeSha256Hex(downloaded);
                    if (!string.Equals(actualEncSha, b.EncryptedSha256, StringComparison.OrdinalIgnoreCase))
                    {
                        result.RolledBack = true;
                        result.Error = $"MITM/Integrity failure: EncryptedSha256 mismatch on {b.PakFileName}";
                        return result;
                    }
                    if (!PtvVfsCrypto.AuditAntiCrawlCiphertext(downloaded, out _, out string auditErr))
                    {
                        result.RolledBack = true;
                        result.Error = $"Security failure: Anti-crawl audit failed on {b.PakFileName}: {auditErr}";
                        return result;
                    }
                    if (!keyRing.TryDecryptWithRing(downloaded, b.BundleId, out byte[] plain, out _, out string decErr))
                    {
                        result.RolledBack = true;
                        result.Error = $"VFS HMAC/Decrypt failure on {b.PakFileName}: {decErr}";
                        return result;
                    }
                    try
                    {
                        if (plain.LongLength != b.PlainBytes)
                        {
                            result.RolledBack = true;
                            result.Error = $"PlainBytes mismatch after decrypt on {b.PakFileName}";
                            return result;
                        }
                        string actualPlainSha = PtvVfsCrypto.ComputeSha256Hex(plain);
                        if (!string.Equals(actualPlainSha, b.PlainSha256, StringComparison.OrdinalIgnoreCase))
                        {
                            result.RolledBack = true;
                            result.Error = $"PlainSha256 mismatch after decrypt on {b.PakFileName}";
                            return result;
                        }
                    }
                    finally
                    {
                        Array.Clear(plain, 0, plain.Length);
                    }

                    string stagedPath = Path.Combine(stagingDir, b.PakFileName);
                    await File.WriteAllBytesAsync(stagedPath, downloaded, ct).ConfigureAwait(false);
                    stagedFiles.Add((b.PakFileName, stagedPath));
                    result.DownloadedDeltaCount++;
                    result.DownloadedDeltaBytes += downloaded.LongLength;
                }

                // 5. Atomic commit with .rollback/ backup
                if (stagedFiles.Count > 0)
                {
                    if (Directory.Exists(rollbackDir)) Directory.Delete(rollbackDir, true);
                    Directory.CreateDirectory(rollbackDir);
                    var backedUp = new List<string>();
                    var installedNew = new List<string>();

                    try
                    {
                        for (int i = 0; i < stagedFiles.Count; i++)
                        {
                            string pakName = stagedFiles[i].PakName;
                            string livePath = Path.Combine(targetRootFull, pakName);
                            string backupPath = Path.Combine(rollbackDir, pakName);
                            if (File.Exists(livePath))
                            {
                                File.Copy(livePath, backupPath, overwrite: true);
                                backedUp.Add(pakName);
                            }
                            else
                            {
                                installedNew.Add(pakName);
                            }
                            File.Move(stagedFiles[i].StagedPath, livePath, overwrite: true);
                        }
                    }
                    catch (Exception ex)
                    {
                        // Rollback any partially moved files
                        for (int i = 0; i < backedUp.Count; i++)
                        {
                            try { File.Copy(Path.Combine(rollbackDir, backedUp[i]), Path.Combine(targetRootFull, backedUp[i]), overwrite: true); } catch { }
                        }
                        for (int i = 0; i < installedNew.Count; i++)
                        {
                            try { File.Delete(Path.Combine(targetRootFull, installedNew[i])); } catch { }
                        }
                        result.RolledBack = true;
                        result.Error = $"Atomic swap failed (rolled back cleanly): {ex.Message}";
                        return result;
                    }
                }

                // 6. Remove obsolete local .ptvpak files no longer in manifest & persist verified manifest
                foreach (string existingPak in Directory.GetFiles(targetRootFull, "*.ptvpak", SearchOption.TopDirectoryOnly))
                {
                    string fileName = Path.GetFileName(existingPak);
                    if (!expectedNames.Contains(fileName))
                    {
                        File.Delete(existingPak);
                        result.ObsoleteRemovedCount++;
                    }
                }
                string manifestTmp = Path.Combine(targetRootFull, "cdn_manifest.json.tmp");
                await File.WriteAllTextAsync(manifestTmp, manifestJson, Encoding.UTF8, ct).ConfigureAwait(false);
                File.Move(manifestTmp, Path.Combine(targetRootFull, "cdn_manifest.json"), overwrite: true);

                result.Success = true;
                return result;
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException)
            {
                // QA-082: Never throw unhandled IOException if game client or antivirus holds a lock on a live .ptvpak!
                result.Success = false;
                result.RolledBack = true;
                result.Error = $"Target file locked or inaccessible (close game client and retry): {ex.Message}";
                return result;
            }
            finally
            {
                try { if (Directory.Exists(stagingDir)) Directory.Delete(stagingDir, true); } catch { }
                try { if (Directory.Exists(rollbackDir)) Directory.Delete(rollbackDir, true); } catch { }
            }
        }

        private static string CombineUrl(string baseUrl, string file) =>
            baseUrl.TrimEnd('/') + "/" + file.TrimStart('/');

        private static async Task<string> DownloadTextAsync(HttpClient? client, string url, CancellationToken ct)
        {
            if (client != null) return await client.GetStringAsync(url, ct).ConfigureAwait(false);
            using var own = new HttpClient { Timeout = TimeSpan.FromSeconds(30) };
            return await own.GetStringAsync(url, ct).ConfigureAwait(false);
        }

        private static async Task<byte[]> DownloadBytesAsync(HttpClient? client, string url, CancellationToken ct)
        {
            if (client != null) return await client.GetByteArrayAsync(url, ct).ConfigureAwait(false);
            using var own = new HttpClient { Timeout = TimeSpan.FromSeconds(60) };
            return await own.GetByteArrayAsync(url, ct).ConfigureAwait(false);
        }
    }
}
