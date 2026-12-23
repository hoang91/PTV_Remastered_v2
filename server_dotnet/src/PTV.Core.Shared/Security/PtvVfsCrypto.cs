#nullable enable
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using System.Text;

namespace Ptv.Shared.Security
{
    /// <summary>
    /// Phase 3.5 Encrypted VFS Container ("PTV3"):
    /// Wraps Unity Addressables AssetBundles with AES-256-CBC + HMAC-SHA256 (Encrypt-then-MAC)
    /// using per-bundle derived keys and random 128-bit IVs so zero 'UnityFS' signatures or
    /// loose art assets are ever exposed on disk or CDN.
    /// Shared identically between .NET 9 Packer/CDN tools and Unity 6 Client runtime (netstandard2.1).
    /// </summary>
    public static class PtvVfsCrypto
    {
        public const uint MagicHeader = 0x33565450u; // "PTV3" little-endian
        public const ushort FormatVersion = 1;
        public const int IvLengthBytes = 16;
        public const int MacLengthBytes = 32;
        // Header layout: Magic(4) + Version(2) + Flags(2) + PlainLength(8) + IV(16) + HMAC-SHA256(32) = 64 bytes
        public const int HeaderBytes = 64;

        public static byte[] DeriveMasterKeyFromPassphrase(string passphrase)
        {
            if (string.IsNullOrEmpty(passphrase))
            {
                throw new ArgumentException("Passphrase required.", nameof(passphrase));
            }
            // QA-052: Stretched HMAC-SHA256 KDF (10,000 rounds, netstandard2.1/Unity IL2CPP compatible)
            byte[] salt = Encoding.UTF8.GetBytes("PTV3_MASTER_VFS_KDF_V1::SALT");
            byte[] passBytes = Encoding.UTF8.GetBytes(passphrase);
            try
            {
                using var hmac = new HMACSHA256(passBytes);
                byte[] u = hmac.ComputeHash(salt);
                byte[] acc = (byte[])u.Clone();
                for (int iter = 1; iter < 10_000; iter++)
                {
                    u = hmac.ComputeHash(u);
                    for (int b = 0; b < acc.Length; b++) acc[b] ^= u[b];
                }
                Array.Clear(u, 0, u.Length);
                return acc;
            }
            finally
            {
                Array.Clear(passBytes, 0, passBytes.Length);
            }
        }

        public static void DeriveBundleSubKeys(byte[] masterKey32, string bundleId, out byte[] encKey32, out byte[] macKey32)
        {
            if (masterKey32 == null || masterKey32.Length != 32)
            {
                throw new ArgumentException("Master key must be 32 bytes.", nameof(masterKey32));
            }
            string normId = (bundleId ?? string.Empty).Trim().ToLowerInvariant();
            using var hmac = new HMACSHA256(masterKey32);
            encKey32 = hmac.ComputeHash(Encoding.UTF8.GetBytes("ENC|" + normId));
            macKey32 = hmac.ComputeHash(Encoding.UTF8.GetBytes("MAC|" + normId));
        }

        public static byte[] EncryptBundle(byte[] plainBytes, byte[] masterKey32, string bundleId, byte[]? deterministicIvForTest = null)
        {
            if (plainBytes == null) throw new ArgumentNullException(nameof(plainBytes));
            DeriveBundleSubKeys(masterKey32, bundleId, out byte[] encKey, out byte[] macKey);

            byte[] iv = new byte[IvLengthBytes];
            if (deterministicIvForTest != null)
            {
                if (deterministicIvForTest.Length != IvLengthBytes) throw new ArgumentException("IV must be 16 bytes.");
                Buffer.BlockCopy(deterministicIvForTest, 0, iv, 0, IvLengthBytes);
            }
            else
            {
                using var rng = RandomNumberGenerator.Create();
                rng.GetBytes(iv);
            }

            byte[] cipherBytes;
            using (var aes = Aes.Create())
            {
                aes.KeySize = 256;
                aes.Mode = CipherMode.CBC;
                aes.Padding = PaddingMode.PKCS7;
                aes.Key = encKey;
                aes.IV = iv;

                using var ms = new MemoryStream(plainBytes.Length + 32);
                using (var cs = new CryptoStream(ms, aes.CreateEncryptor(), CryptoStreamMode.Write))
                {
                    cs.Write(plainBytes, 0, plainBytes.Length);
                    cs.FlushFinalBlock();
                }
                cipherBytes = ms.ToArray();
            }

            byte[] output = new byte[HeaderBytes + cipherBytes.Length];
            WriteU32(output, 0, MagicHeader);
            WriteU16(output, 4, FormatVersion);
            WriteU16(output, 6, 0); // Flags
            WriteU64(output, 8, (ulong)plainBytes.Length);
            Buffer.BlockCopy(iv, 0, output, 16, IvLengthBytes);
            Buffer.BlockCopy(cipherBytes, 0, output, HeaderBytes, cipherBytes.Length);

            // Compute Encrypt-then-MAC over HeaderPrefix(0..31) + Ciphertext(64..end)
            byte[] mac = ComputeMac(macKey, output, 0, 32, HeaderBytes, cipherBytes.Length);
            Buffer.BlockCopy(mac, 0, output, 32, MacLengthBytes);

            // QA-052: Zero sensitive ephemeral key/IV/MAC material from managed heap immediately
            Array.Clear(encKey, 0, encKey.Length);
            Array.Clear(macKey, 0, macKey.Length);
            Array.Clear(iv, 0, iv.Length);
            Array.Clear(mac, 0, mac.Length);
            return output;
        }

        public static bool TryDecryptBundle(byte[] encryptedPackage, byte[] masterKey32, string bundleId, out byte[] plainBytes, out string error)
        {
            plainBytes = Array.Empty<byte>();
            if (masterKey32 == null || masterKey32.Length != 32)
            {
                error = "Invalid master key length.";
                return false;
            }
            if (encryptedPackage == null || encryptedPackage.Length <= HeaderBytes)
            {
                error = "Package truncated (< 64 bytes).";
                return false;
            }
            uint magic = ReadU32(encryptedPackage, 0);
            if (magic != MagicHeader)
            {
                error = "Invalid PTV3 VFS magic header.";
                return false;
            }
            ushort ver = ReadU16(encryptedPackage, 4);
            if (ver != FormatVersion)
            {
                error = $"Unsupported PTV3 format version {ver}.";
                return false;
            }
            ushort flags = ReadU16(encryptedPackage, 6);
            if (flags != 0)
            {
                error = "Unsupported PTV3 header flags.";
                return false;
            }

            ulong expectedPlainLen = ReadU64(encryptedPackage, 8);
            int cipherLen = encryptedPackage.Length - HeaderBytes;
            if ((cipherLen % 16) != 0)
            {
                error = "Invalid AES ciphertext block alignment.";
                return false;
            }
            // QA-037: PKCS7 padding adds 1..16 bytes, so plainLen MUST lie within [cipherLen - 16, cipherLen - 1]
            if (cipherLen < 16 || expectedPlainLen >= (ulong)cipherLen || ((ulong)cipherLen - expectedPlainLen) > 16UL)
            {
                error = "Forged or inconsistent PTV3 PlainLength header.";
                return false;
            }

            DeriveBundleSubKeys(masterKey32, bundleId, out byte[] encKey, out byte[] macKey);
            byte[] iv = new byte[IvLengthBytes];
            byte[] expectedMac = Array.Empty<byte>();
            try
            {
                expectedMac = ComputeMac(macKey, encryptedPackage, 0, 32, HeaderBytes, cipherLen);
                if (!ConstantTimeEquals(expectedMac, 0, encryptedPackage, 32, MacLengthBytes))
                {
                    error = "HMAC-SHA256 verification failed (tampered bundle or wrong key).";
                    return false;
                }

                Buffer.BlockCopy(encryptedPackage, 16, iv, 0, IvLengthBytes);

                using var aes = Aes.Create();
                aes.KeySize = 256;
                aes.Mode = CipherMode.CBC;
                aes.Padding = PaddingMode.PKCS7;
                aes.Key = encKey;
                aes.IV = iv;

                using var src = new MemoryStream(encryptedPackage, HeaderBytes, cipherLen, writable: false);
                using var cs = new CryptoStream(src, aes.CreateDecryptor(), CryptoStreamMode.Read);
                using var dst = new MemoryStream((int)Math.Min(int.MaxValue, expectedPlainLen));
                cs.CopyTo(dst);
                plainBytes = dst.ToArray();
            }
            catch (CryptographicException)
            {
                // QA-052: Constant generic error (no padding oracle info leakage)
                plainBytes = Array.Empty<byte>();
                error = "Decryption integrity failure.";
                return false;
            }
            finally
            {
                // QA-052: Always wipe derived subkeys, IV & expected MAC even on error paths
                Array.Clear(encKey, 0, encKey.Length);
                Array.Clear(macKey, 0, macKey.Length);
                Array.Clear(iv, 0, iv.Length);
                if (expectedMac.Length > 0) Array.Clear(expectedMac, 0, expectedMac.Length);
            }

            if ((ulong)plainBytes.Length != expectedPlainLen)
            {
                Array.Clear(plainBytes, 0, plainBytes.Length);
                plainBytes = Array.Empty<byte>();
                error = "Decrypted size mismatch.";
                return false;
            }

            error = string.Empty;
            return true;
        }

        public static string ComputeSha256Hex(byte[] data)
        {
            using var sha = SHA256.Create();
            byte[] hash = sha.ComputeHash(data);
            var sb = new StringBuilder(hash.Length * 2);
            for (int i = 0; i < hash.Length; i++)
            {
                sb.Append(hash[i].ToString("x2"));
            }
            return sb.ToString();
        }

        public static bool ContainsAsciiSignature(byte[] data, string asciiSignature)
        {
            if (data == null || string.IsNullOrEmpty(asciiSignature)) return false;
            byte[] sig = Encoding.ASCII.GetBytes(asciiSignature);
            return ContainsBytes(data, sig);
        }

        /// <summary>
        /// QA-091: Formats one bundle's immutable metadata into a canonical line for HMAC-SHA256 manifest signing.
        /// </summary>
        public static string FormatManifestCanonicalEntry(
            string bundleId,
            string pakFileName,
            long plainBytes,
            long encryptedBytes,
            string plainSha256,
            string encryptedSha256)
        {
            return string.Concat(
                (bundleId ?? string.Empty).Trim().ToLowerInvariant(), "|",
                (pakFileName ?? string.Empty).Trim(), "|",
                plainBytes.ToString(CultureInfo.InvariantCulture), "|",
                encryptedBytes.ToString(CultureInfo.InvariantCulture), "|",
                (plainSha256 ?? string.Empty).Trim().ToLowerInvariant(), "|",
                (encryptedSha256 ?? string.Empty).Trim().ToLowerInvariant());
        }

        /// <summary>
        /// QA-091: Computes a domain-separated HMAC-SHA256 signature over cdn_manifest.json version, platform and sorted bundle entries.
        /// Prevents MITM manifest stripping (deleting local bundles) and unsigned downgrade attacks.
        /// </summary>
        public static string ComputeManifestSignatureHex(
            byte[] masterKey32,
            int manifestVersion,
            string platform,
            IReadOnlyList<string> canonicalEntries)
        {
            if (masterKey32 == null || masterKey32.Length != 32)
                throw new ArgumentException("Master key must be 32 bytes.", nameof(masterKey32));
            if (manifestVersion < 1)
                throw new ArgumentOutOfRangeException(nameof(manifestVersion), "ManifestVersion must be >= 1.");
            if (canonicalEntries == null || canonicalEntries.Count == 0)
                throw new ArgumentException("At least one bundle entry is required.", nameof(canonicalEntries));

            string[] sorted = new string[canonicalEntries.Count];
            for (int i = 0; i < canonicalEntries.Count; i++)
            {
                sorted[i] = canonicalEntries[i] ?? string.Empty;
            }
            Array.Sort(sorted, StringComparer.Ordinal);

            var sb = new StringBuilder(128 + sorted.Length * 160);
            sb.Append("PTV3_MANIFEST_V1|")
              .Append(manifestVersion.ToString(CultureInfo.InvariantCulture))
              .Append('|')
              .Append((platform ?? string.Empty).Trim().ToLowerInvariant())
              .Append('|')
              .Append(sorted.Length.ToString(CultureInfo.InvariantCulture));
            for (int i = 0; i < sorted.Length; i++)
            {
                sb.Append('\n').Append(sorted[i]);
            }

            byte[] manifestKey;
            using (var kdf = new HMACSHA256(masterKey32))
            {
                manifestKey = kdf.ComputeHash(Encoding.UTF8.GetBytes("MANIFEST_SIG_V1"));
            }
            try
            {
                using var signer = new HMACSHA256(manifestKey);
                byte[] sig = signer.ComputeHash(Encoding.UTF8.GetBytes(sb.ToString()));
                var hex = new StringBuilder(sig.Length * 2);
                for (int i = 0; i < sig.Length; i++) hex.Append(sig[i].ToString("x2"));
                Array.Clear(sig, 0, sig.Length);
                return hex.ToString();
            }
            finally
            {
                Array.Clear(manifestKey, 0, manifestKey.Length);
            }
        }

        public static bool VerifyManifestSignature(
            byte[] masterKey32,
            int manifestVersion,
            string platform,
            IReadOnlyList<string> canonicalEntries,
            string? signatureHex)
        {
            if (masterKey32 == null || masterKey32.Length != 32 || manifestVersion < 1 ||
                canonicalEntries == null || canonicalEntries.Count == 0 ||
                string.IsNullOrWhiteSpace(signatureHex))
            {
                return false;
            }

            string trimmed = signatureHex.Trim().ToLowerInvariant();
            if (trimmed.Length != 64) return false;
            string expected = ComputeManifestSignatureHex(masterKey32, manifestVersion, platform, canonicalEntries);
            byte[] a = Encoding.ASCII.GetBytes(expected);
            byte[] b = Encoding.ASCII.GetBytes(trimmed);
            return a.Length == b.Length && ConstantTimeEquals(a, 0, b, 0, a.Length);
        }

        // Full >=7-byte authentic container magic headers (false-positive probability < 10^-9 on 100MB AES-256 ciphertext)
        private static readonly byte[] SigUnityFs  = Encoding.ASCII.GetBytes("UnityFS");
        private static readonly byte[] SigUnityWeb = Encoding.ASCII.GetBytes("UnityWeb");
        private static readonly byte[] SigUnityRaw = Encoding.ASCII.GetBytes("UnityRaw");
        private static readonly byte[] SigGlbV2    = { 0x67, 0x6C, 0x54, 0x46, 0x02, 0x00, 0x00, 0x00 }; // glTF v2
        private static readonly byte[] SigPng      = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
        private static readonly byte[] SigDds      = { 0x44, 0x44, 0x53, 0x20, 0x7C, 0x00, 0x00, 0x00 }; // DDS + dwSize=124
        private static readonly byte[] SigOggBos   = { 0x4F, 0x67, 0x67, 0x53, 0x00, 0x02, 0x00, 0x00 }; // OggS v0 BOS

        /// <summary>
        /// QA-091: Anti-Crawl / Anti-Asset-Ripper Ciphertext Audit.
        /// Verifies a .ptvpak container leaks ZERO ripper signatures (AssetStudio/UnityPy/glTF/PNG/DDS/JPEG/WAV/Ogg)
        /// AND exhibits cryptographic Shannon entropy (&gt;= 7.5 bits/byte for ciphertexts &gt;= 2048 bytes).
        /// </summary>
        public static bool AuditAntiCrawlCiphertext(byte[] encryptedPackage, out double shannonEntropyBits, out string reason)
        {
            shannonEntropyBits = 0.0;
            if (encryptedPackage == null || encryptedPackage.Length <= HeaderBytes)
            {
                reason = "Package missing or smaller than 64-byte PTV3 header.";
                return false;
            }
            if (ReadU32(encryptedPackage, 0) != MagicHeader)
            {
                reason = "Missing PTV3 magic header (unencrypted container rejected).";
                return false;
            }
            if (ContainsBytes(encryptedPackage, SigUnityFs))  { reason = "Leaked UnityFS signature."; return false; }
            if (ContainsBytes(encryptedPackage, SigUnityWeb)) { reason = "Leaked UnityWeb signature."; return false; }
            if (ContainsBytes(encryptedPackage, SigUnityRaw)) { reason = "Leaked UnityRaw signature."; return false; }
            if (ContainsBytes(encryptedPackage, SigGlbV2))    { reason = "Leaked glTF/GLB v2 binary header."; return false; }
            if (ContainsBytes(encryptedPackage, SigPng))      { reason = "Leaked PNG image signature."; return false; }
            if (ContainsBytes(encryptedPackage, SigDds))      { reason = "Leaked DDS texture header."; return false; }
            if (ContainsBytes(encryptedPackage, SigOggBos))   { reason = "Leaked OggS audio stream header."; return false; }
            if (ContainsRiffWave(encryptedPackage))           { reason = "Leaked RIFF/WAVE audio header."; return false; }
            if (ContainsJpegJfif(encryptedPackage))           { reason = "Leaked JPEG/JFIF image header."; return false; }

            int cipherLen = encryptedPackage.Length - HeaderBytes;
            int sampleLen = Math.Min(cipherLen, 1_048_576);
            int[] counts = new int[256];
            for (int i = 0; i < sampleLen; i++)
            {
                counts[encryptedPackage[HeaderBytes + i]]++;
            }
            double entropy = 0.0;
            double invN = 1.0 / sampleLen;
            double invLn2 = 1.0 / Math.Log(2.0);
            for (int b = 0; b < 256; b++)
            {
                int c = counts[b];
                if (c > 0)
                {
                    double p = c * invN;
                    entropy -= p * Math.Log(p) * invLn2;
                }
            }
            shannonEntropyBits = entropy;
            if (cipherLen >= 2048 && entropy < 7.5)
            {
                reason = $"Low ciphertext Shannon entropy ({entropy:F3} bits/byte < 7.5; possible plaintext/XOR leak).";
                return false;
            }

            reason = string.Empty;
            return true;
        }

        private static bool ContainsBytes(byte[] data, byte[] pattern)
        {
            if (data == null || pattern == null || pattern.Length == 0 || pattern.Length > data.Length) return false;
            byte first = pattern[0];
            int limit = data.Length - pattern.Length;
            for (int i = 0; i <= limit; i++)
            {
                if (data[i] != first) continue;
                bool match = true;
                for (int j = 1; j < pattern.Length; j++)
                {
                    if (data[i + j] != pattern[j]) { match = false; break; }
                }
                if (match) return true;
            }
            return false;
        }

        private static bool ContainsRiffWave(byte[] data)
        {
            int limit = data.Length - 12;
            for (int i = 0; i <= limit; i++)
            {
                if (data[i] == (byte)'R' && data[i + 1] == (byte)'I' && data[i + 2] == (byte)'F' && data[i + 3] == (byte)'F' &&
                    data[i + 8] == (byte)'W' && data[i + 9] == (byte)'A' && data[i + 10] == (byte)'V' && data[i + 11] == (byte)'E')
                {
                    return true;
                }
            }
            return false;
        }

        private static bool ContainsJpegJfif(byte[] data)
        {
            int limit = data.Length - 11;
            for (int i = 0; i <= limit; i++)
            {
                if (data[i] == 0xFF && data[i + 1] == 0xD8 && data[i + 2] == 0xFF && data[i + 3] == 0xE0 &&
                    data[i + 6] == (byte)'J' && data[i + 7] == (byte)'F' && data[i + 8] == (byte)'I' && data[i + 9] == (byte)'F' && data[i + 10] == 0x00)
                {
                    return true;
                }
            }
            return false;
        }

        private static byte[] ComputeMac(byte[] macKey, byte[] buffer, int hOff, int hLen, int cOff, int cLen)
        {
            using var hmac = new HMACSHA256(macKey);
            hmac.TransformBlock(buffer, hOff, hLen, null, 0);
            hmac.TransformFinalBlock(buffer, cOff, cLen);
            return hmac.Hash ?? Array.Empty<byte>();
        }

        private static bool ConstantTimeEquals(byte[] a, int aOff, byte[] b, int bOff, int len)
        {
            int diff = 0;
            for (int i = 0; i < len; i++)
            {
                diff |= a[aOff + i] ^ b[bOff + i];
            }
            return diff == 0;
        }

        private static void WriteU16(byte[] dst, int off, ushort v)
        {
            dst[off] = (byte)(v & 0xFF);
            dst[off + 1] = (byte)((v >> 8) & 0xFF);
        }

        private static void WriteU32(byte[] dst, int off, uint v)
        {
            dst[off] = (byte)(v & 0xFF);
            dst[off + 1] = (byte)((v >> 8) & 0xFF);
            dst[off + 2] = (byte)((v >> 16) & 0xFF);
            dst[off + 3] = (byte)((v >> 24) & 0xFF);
        }

        private static void WriteU64(byte[] dst, int off, ulong v)
        {
            for (int i = 0; i < 8; i++) dst[off + i] = (byte)((v >> (i * 8)) & 0xFF);
        }

        private static ushort ReadU16(byte[] src, int off) => (ushort)(src[off] | (src[off + 1] << 8));
        private static uint ReadU32(byte[] src, int off)
            => (uint)(src[off] | (src[off + 1] << 8) | (src[off + 2] << 16) | (src[off + 3] << 24));
        private static ulong ReadU64(byte[] src, int off)
        {
            ulong v = 0;
            for (int i = 0; i < 8; i++) v |= ((ulong)src[off + i]) << (i * 8);
            return v;
        }
    }

    public readonly struct PtvCdnBundleEntry
    {
        public readonly string BundleId;
        public readonly ushort MapId;
        public readonly string RelativeUrl;
        public readonly long PlainSizeBytes;
        public readonly long EncryptedSizeBytes;
        public readonly string PlainSha256;
        public readonly string EncryptedSha256;

        public PtvCdnBundleEntry(string bundleId, ushort mapId, string relativeUrl, long plainSize, long encSize, string plainSha, string encSha)
        {
            BundleId = bundleId;
            MapId = mapId;
            RelativeUrl = relativeUrl;
            PlainSizeBytes = plainSize;
            EncryptedSizeBytes = encSize;
            PlainSha256 = plainSha;
            EncryptedSha256 = encSha;
        }
    }
}
