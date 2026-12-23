#nullable enable
using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json;
using Ptv.Shared.Security;

namespace Ptv.VfsPacker
{
    public sealed class CdnManifestDocument
    {
        public string Format { get; set; } = "PTV3-AES256-CBC-HMACSHA256";
        public int ManifestVersion { get; set; } = 1;
        public string Platform { get; set; } = "windows";
        public string CdnBaseUrl { get; set; } = "https://cdn.ptvremastered.r2.dev/v1/";
        public DateTime GeneratedUtc { get; set; } = DateTime.UtcNow;
        public int TotalBundles { get; set; }
        public long TotalPlainBytes { get; set; }
        public long TotalEncryptedBytes { get; set; }
        public string ManifestSignature { get; set; } = string.Empty;
        public List<CdnManifestBundleItem> Bundles { get; set; } = new();
    }

    public sealed class CdnManifestBundleItem
    {
        public string BundleId { get; set; } = string.Empty;
        public string PakFileName { get; set; } = string.Empty;
        public string RelativeUrl { get; set; } = string.Empty;
        public long PlainBytes { get; set; }
        public long EncryptedBytes { get; set; }
        public string PlainSha256 { get; set; } = string.Empty;
        public string EncryptedSha256 { get; set; } = string.Empty;
    }

    internal static class Program
    {
        private static readonly JsonSerializerOptions JsonOpts = new() { WriteIndented = true };

        public static int Main(string[] args)
        {
            if (args.Length < 1)
            {
                PrintUsage();
                return 1;
            }

            string cmd = args[0].ToLowerInvariant();
            Dictionary<string, string> opts;
            try
            {
                opts = ParseArgs(args, 1);
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"[FAIL] Invalid CLI arguments: {ex.Message}");
                return 1;
            }

            if (cmd == "pack")
            {
                return RunPack(opts);
            }
            if (cmd == "verify")
            {
                return RunVerify(opts);
            }

            PrintUsage();
            return 1;
        }

        private static void PrintUsage()
        {
            Console.WriteLine("PTV.VfsPacker — AES-256-CBC + HMAC-SHA256 Addressables VFS & Cloudflare R2 CDN Manifest");
            Console.WriteLine("  pack   --input-dir <dir> --output-dir <dir> --key-pass <pass> [--platform windows|android] [--cdn-base <url>] [--manifest-version <1..N>]");
            Console.WriteLine("  verify --pak-dir <dir> --key-pass <pass>");
        }

        private static Dictionary<string, string> ParseArgs(string[] args, int start)
        {
            var allowed = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
            {
                "--input-dir", "--output-dir", "--key-pass", "--platform", "--cdn-base", "--pak-dir", "--manifest-version"
            };
            var dict = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            for (int i = start; i < args.Length; i++)
            {
                string flag = args[i];
                if (!allowed.Contains(flag)) throw new ArgumentException($"Unknown flag: {flag}");
                if (i + 1 >= args.Length) throw new ArgumentException($"Missing value for {flag}");
                dict[flag] = args[++i];
            }
            return dict;
        }

        private static int RunPack(Dictionary<string, string> opts)
        {
            if (!opts.TryGetValue("--input-dir", out string? inputDir) ||
                !opts.TryGetValue("--output-dir", out string? outputDir) ||
                !opts.TryGetValue("--key-pass", out string? keyPass))
            {
                PrintUsage();
                return 1;
            }

            string platform = opts.TryGetValue("--platform", out string? p) ? p : "windows";
            string cdnBase = opts.TryGetValue("--cdn-base", out string? cb) ? cb : "https://cdn.ptvremastered.r2.dev/v1/";
            if (!cdnBase.EndsWith("/", StringComparison.Ordinal)) cdnBase += "/";
            int manifestVersion = 1;
            if (opts.TryGetValue("--manifest-version", out string? mvRaw))
            {
                if (!int.TryParse(mvRaw, System.Globalization.NumberStyles.Integer, System.Globalization.CultureInfo.InvariantCulture, out manifestVersion) || manifestVersion < 1)
                {
                    Console.Error.WriteLine($"[FAIL] Invalid --manifest-version (must be integer >= 1): {mvRaw}");
                    return 1;
                }
            }

            if (!Directory.Exists(inputDir))
            {
                Console.Error.WriteLine($"[FAIL] Input directory not found: {inputDir}");
                return 1;
            }

            string[] bundleFiles = Directory.GetFiles(inputDir, "*.bundle", SearchOption.AllDirectories);
            Array.Sort(bundleFiles, StringComparer.OrdinalIgnoreCase);
            if (bundleFiles.Length == 0)
            {
                Console.Error.WriteLine($"[FAIL] No .bundle files found in: {inputDir}");
                return 1;
            }

            Directory.CreateDirectory(outputDir);
            byte[] masterKey = PtvVfsCrypto.DeriveMasterKeyFromPassphrase(keyPass);
            var manifest = new CdnManifestDocument
            {
                ManifestVersion = manifestVersion,
                Platform = platform,
                CdnBaseUrl = cdnBase,
                GeneratedUtc = DateTime.UtcNow
            };
            var canonicalEntries = new List<string>(bundleFiles.Length);

            try
            {
                foreach (string bf in bundleFiles)
                {
                    string bundleId = Path.GetFileNameWithoutExtension(bf);
                    string pakName = bundleId + ".ptvpak";
                    string pakPath = Path.Combine(outputDir, pakName);

                    byte[] plain = File.ReadAllBytes(bf);
                    string plainSha = PtvVfsCrypto.ComputeSha256Hex(plain);

                    byte[] encrypted = PtvVfsCrypto.EncryptBundle(plain, masterKey, bundleId);
                    string encSha = PtvVfsCrypto.ComputeSha256Hex(encrypted);

                    // Immediate anti-crawl self-audit: zero ripper signatures, >=7.5 bits/byte entropy, exact decrypt round-trip
                    if (!PtvVfsCrypto.AuditAntiCrawlCiphertext(encrypted, out _, out string auditErr))
                    {
                        Console.Error.WriteLine($"[FAIL] Anti-crawl audit failed for {pakName}: {auditErr}");
                        return 2;
                    }
                    if (!PtvVfsCrypto.TryDecryptBundle(encrypted, masterKey, bundleId, out byte[] roundTrip, out string decErr) ||
                        PtvVfsCrypto.ComputeSha256Hex(roundTrip) != plainSha)
                    {
                        Console.Error.WriteLine($"[FAIL] Self-verify decrypt failed for {pakName}: {decErr}");
                        return 2;
                    }
                    Array.Clear(roundTrip, 0, roundTrip.Length);

                    string tmpPath = pakPath + ".tmp";
                    File.WriteAllBytes(tmpPath, encrypted);
                    File.Move(tmpPath, pakPath, overwrite: true);

                    manifest.Bundles.Add(new CdnManifestBundleItem
                    {
                        BundleId = bundleId,
                        PakFileName = pakName,
                        RelativeUrl = $"{platform}/{pakName}",
                        PlainBytes = plain.LongLength,
                        EncryptedBytes = encrypted.LongLength,
                        PlainSha256 = plainSha,
                        EncryptedSha256 = encSha
                    });
                    canonicalEntries.Add(PtvVfsCrypto.FormatManifestCanonicalEntry(
                        bundleId, pakName, plain.LongLength, encrypted.LongLength, plainSha, encSha));
                    manifest.TotalPlainBytes += plain.LongLength;
                    manifest.TotalEncryptedBytes += encrypted.LongLength;
                }

                // QA-091: Cryptographically sign cdn_manifest.json with HMAC-SHA256
                manifest.TotalBundles = manifest.Bundles.Count;
                manifest.ManifestSignature = PtvVfsCrypto.ComputeManifestSignatureHex(
                    masterKey, manifest.ManifestVersion, manifest.Platform, canonicalEntries);
            }
            finally
            {
                Array.Clear(masterKey, 0, masterKey.Length);
            }

            string manifestPath = Path.Combine(outputDir, "cdn_manifest.json");
            string manifestTmp = manifestPath + ".tmp";
            File.WriteAllText(manifestTmp, JsonSerializer.Serialize(manifest, JsonOpts));
            File.Move(manifestTmp, manifestPath, overwrite: true);

            Console.WriteLine($"[OK] Packed {manifest.TotalBundles} Addressables bundles (ManifestV={manifest.ManifestVersion}, HMAC-Signed) -> {outputDir} (Plain={manifest.TotalPlainBytes:N0}B, Encrypted={manifest.TotalEncryptedBytes:N0}B, 0 ripper leaks)");
            return 0;
        }

        private static int RunVerify(Dictionary<string, string> opts)
        {
            if (!opts.TryGetValue("--pak-dir", out string? pakDir) ||
                !opts.TryGetValue("--key-pass", out string? keyPass))
            {
                PrintUsage();
                return 1;
            }

            string manifestPath = Path.Combine(pakDir, "cdn_manifest.json");
            if (!File.Exists(manifestPath))
            {
                Console.Error.WriteLine($"[FAIL] Missing cdn_manifest.json in {pakDir}");
                return 1;
            }

            CdnManifestDocument? manifest;
            try
            {
                manifest = JsonSerializer.Deserialize<CdnManifestDocument>(File.ReadAllText(manifestPath));
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"[FAIL] Corrupted cdn_manifest.json: {ex.Message}");
                return 1;
            }
            if (manifest == null || manifest.Bundles == null || manifest.Bundles.Count == 0)
            {
                Console.Error.WriteLine("[FAIL] Manifest empty or invalid JSON.");
                return 1;
            }

            byte[] masterKey = PtvVfsCrypto.DeriveMasterKeyFromPassphrase(keyPass);
            byte[] wrongKey = PtvVfsCrypto.DeriveMasterKeyFromPassphrase(keyPass + "_WRONG");
            string canonicalPakDir = Path.GetFullPath(pakDir).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)
                + Path.DirectorySeparatorChar;

            try
            {
                // QA-052: Strict path-traversal defense FIRST before touching HMAC or disk!
                var canonicalEntries = new List<string>(manifest.Bundles.Count);
                foreach (var item in manifest.Bundles)
                {
                    if (string.IsNullOrWhiteSpace(item.PakFileName)
                        || item.PakFileName.IndexOfAny(new[] { '/', '\\', ':' }) >= 0
                        || item.PakFileName.Contains("..", StringComparison.Ordinal))
                    {
                        Console.Error.WriteLine($"[FAIL] Path traversal rejected in manifest PakFileName: {item.PakFileName}");
                        return 2;
                    }
                    string checkPath = Path.GetFullPath(Path.Combine(pakDir, item.PakFileName));
                    if (!checkPath.StartsWith(canonicalPakDir, StringComparison.OrdinalIgnoreCase))
                    {
                        Console.Error.WriteLine($"[FAIL] Resolved pak path escapes pakDir: {checkPath}");
                        return 2;
                    }
                    canonicalEntries.Add(PtvVfsCrypto.FormatManifestCanonicalEntry(
                        item.BundleId, item.PakFileName, item.PlainBytes, item.EncryptedBytes, item.PlainSha256, item.EncryptedSha256));
                }
                if (manifest.ManifestVersion < 1 ||
                    !PtvVfsCrypto.VerifyManifestSignature(masterKey, manifest.ManifestVersion, manifest.Platform, canonicalEntries, manifest.ManifestSignature))
                {
                    Console.Error.WriteLine("[FAIL] QA-091: cdn_manifest.json HMAC-SHA256 ManifestSignature missing or invalid!");
                    return 2;
                }

                double minEntropy = 8.0;
                foreach (var item in manifest.Bundles)
                {
                    string pakPath = Path.GetFullPath(Path.Combine(pakDir, item.PakFileName));
                    if (!File.Exists(pakPath))
                    {
                        Console.Error.WriteLine($"[FAIL] Missing encrypted pak: {pakPath}");
                        return 2;
                    }
                    byte[] enc = File.ReadAllBytes(pakPath);

                    // 1. Full Anti-Crawl / Ripper signature & Shannon entropy audit (QA-091)
                    if (!PtvVfsCrypto.AuditAntiCrawlCiphertext(enc, out double entropy, out string auditErr))
                    {
                        Console.Error.WriteLine($"[FAIL] Anti-crawl audit failed for {item.PakFileName}: {auditErr}");
                        return 2;
                    }
                    if (entropy < minEntropy) minEntropy = entropy;
                    // 2. Encrypted SHA-256 check against CDN manifest
                    if (PtvVfsCrypto.ComputeSha256Hex(enc) != item.EncryptedSha256)
                    {
                        Console.Error.WriteLine($"[FAIL] Encrypted SHA-256 mismatch for {item.PakFileName}");
                        return 2;
                    }
                    // 3. Valid key decrypt & plain SHA-256 exact match
                    if (!PtvVfsCrypto.TryDecryptBundle(enc, masterKey, item.BundleId, out byte[] plain, out string err))
                    {
                        Console.Error.WriteLine($"[FAIL] Decrypt failed for {item.PakFileName}: {err}");
                        return 2;
                    }
                    string actualPlainSha = PtvVfsCrypto.ComputeSha256Hex(plain);
                    Array.Clear(plain, 0, plain.Length);
                    if (actualPlainSha != item.PlainSha256)
                    {
                        Console.Error.WriteLine($"[FAIL] Plain SHA-256 mismatch for {item.PakFileName}");
                        return 2;
                    }
                    // 4. Negative security check: wrong key must fail
                    if (PtvVfsCrypto.TryDecryptBundle(enc, wrongKey, item.BundleId, out _, out _))
                    {
                        Console.Error.WriteLine($"[FAIL] Wrong key decrypted {item.PakFileName}!");
                        return 2;
                    }
                    // 5. Negative security check: 1-bit ciphertext tamper must be rejected by HMAC-SHA256
                    byte[] tampered = (byte[])enc.Clone();
                    tampered[PtvVfsCrypto.HeaderBytes] ^= 0x01;
                    if (PtvVfsCrypto.TryDecryptBundle(tampered, masterKey, item.BundleId, out _, out _))
                    {
                        Console.Error.WriteLine($"[FAIL] 1-bit tampered pak was not rejected by HMAC-SHA256!");
                        return 2;
                    }
                }
                Console.WriteLine($"[PASS] Verified {manifest.Bundles.Count} PTV3 encrypted VFS bundles (ManifestV={manifest.ManifestVersion}, HMAC-Signed, MinEntropy={minEntropy:F3} bits/B, 0 ripper leaks, 100% SHA-256 & tamper rejection).");
            }
            finally
            {
                Array.Clear(masterKey, 0, masterKey.Length);
                Array.Clear(wrongKey, 0, wrongKey.Length);
            }

            return 0;
        }
    }
}
