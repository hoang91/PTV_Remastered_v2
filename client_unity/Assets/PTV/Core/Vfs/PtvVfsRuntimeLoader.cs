using System;
using System.IO;
using Ptv.Shared.Security;
using UnityEngine;

namespace Ptv.Client.Core.Vfs
{
    /// <summary>
    /// Clean Core #3 Unity Runtime Loader for PTV3 AES-256-CBC + HMAC-SHA256 encrypted bundles (.ptvpak).
    /// Decrypts strictly into managed memory with hard size cap and feeds Unity AssetBundle directly
    /// so zero plaintext .bundle/.glb/.png assets ever sit loose on disk.
    /// </summary>
    public static class PtvVfsRuntimeLoader
    {
        public const int MaxBundleBytes = 256 * 1024 * 1024;

        public static bool TryDecryptPakFile(
            string pakPath,
            string bundleId,
            PtvVfsKeyRing keyRing,
            out byte[] plainBundleBytes,
            out string matchedKeyId,
            out string error)
        {
            plainBundleBytes = Array.Empty<byte>();
            matchedKeyId = string.Empty;

            if (string.IsNullOrWhiteSpace(pakPath) || !File.Exists(pakPath))
            {
                error = $"Missing encrypted VFS bundle: {pakPath}";
                return false;
            }
            if (keyRing == null || keyRing.KeyCount == 0)
            {
                error = "Empty PtvVfsKeyRing.";
                return false;
            }

            var info = new FileInfo(pakPath);
            if (info.Length <= 0 || info.Length > MaxBundleBytes)
            {
                error = $"Encrypted VFS bundle exceeds 256MB safety cap ({info.Length} bytes).";
                return false;
            }

            byte[] encrypted = File.ReadAllBytes(pakPath);
            return keyRing.TryDecryptWithRing(encrypted, bundleId, out plainBundleBytes, out matchedKeyId, out error);
        }

        public static AssetBundleCreateRequest? LoadEncryptedBundleAsync(
            string pakPath,
            string bundleId,
            PtvVfsKeyRing keyRing,
            out string error)
        {
            if (!TryDecryptPakFile(pakPath, bundleId, keyRing, out byte[] plainBytes, out _, out error))
            {
                return null;
            }
            return AssetBundle.LoadFromMemoryAsync(plainBytes);
        }
    }
}
