#nullable enable
using System;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Text;

namespace Ptv.Shared.Security
{
    /// <summary>
    /// Phase 4.3 Zero-Allocation 64-Bit Sliding-Window Anti-Replay Nonce Guard.
    /// Rejects duplicate, replayed, or excessively stale packet nonces in O(1) time (0 heap allocations).
    /// </summary>
    public sealed class PacketReplayGuard
    {
        public const int WindowSize = 64;

        private ulong _highestNonce;
        private ulong _seenBitmap;
        private bool _initialized;

        public ulong HighestAcceptedNonce => _highestNonce;
        public long AcceptedCount { get; private set; }
        public long RejectedReplayCount { get; private set; }

        public bool TryAccept(ulong nonce)
        {
            if (nonce == 0)
            {
                RejectedReplayCount++;
                return false;
            }

            if (!_initialized)
            {
                _initialized = true;
                _highestNonce = nonce;
                _seenBitmap = 1UL;
                AcceptedCount++;
                return true;
            }

            if (nonce > _highestNonce)
            {
                ulong shift = nonce - _highestNonce;
                _seenBitmap = shift >= WindowSize ? 1UL : ((_seenBitmap << (int)shift) | 1UL);
                _highestNonce = nonce;
                AcceptedCount++;
                return true;
            }

            ulong delta = _highestNonce - nonce;
            if (delta >= WindowSize)
            {
                RejectedReplayCount++;
                return false;
            }

            ulong mask = 1UL << (int)delta;
            if ((_seenBitmap & mask) != 0)
            {
                RejectedReplayCount++;
                return false;
            }

            _seenBitmap |= mask;
            AcceptedCount++;
            return true;
        }

        public void Reset()
        {
            _initialized = false;
            _highestNonce = 0;
            _seenBitmap = 0;
        }
    }

    public readonly struct PtvVfsKeyVersion
    {
        public readonly string KeyId;
        public readonly byte[] MasterKey32;

        public PtvVfsKeyVersion(string keyId, byte[] masterKey32)
        {
            if (string.IsNullOrWhiteSpace(keyId)) throw new ArgumentException("KeyId required", nameof(keyId));
            if (masterKey32 == null || masterKey32.Length != 32)
                throw new ArgumentException("MasterKey must be 32 bytes", nameof(masterKey32));
            KeyId = keyId;
            MasterKey32 = (byte[])masterKey32.Clone();
        }
    }

    /// <summary>
    /// Phase 4.3 Zero-Downtime VFS Key Rotation Ring.
    /// Allows CDN patches to rotate AES-256 VFS encryption keys seamlessly: new bundles encrypt under ActiveKey,
    /// while clients decrypt seamlessly across ActiveKey and retired grace-window keys before wiping memory.
    /// </summary>
    public sealed class PtvVfsKeyRing : IDisposable
    {
        // QA-079: Thread-safe lock preventing races between live hot key-rotation and concurrent decryption
        private readonly object _sync = new();
        private readonly List<PtvVfsKeyVersion> _keys = new();
        private bool _disposed;

        public int KeyCount { get { lock (_sync) return _keys.Count; } }
        public string ActiveKeyId { get { lock (_sync) return _keys.Count > 0 ? _keys[0].KeyId : string.Empty; } }

        public void RegisterActiveKey(string keyId, byte[] masterKey32)
        {
            lock (_sync)
            {
                ThrowIfDisposed();
                RemoveKeyLocked(keyId);
                _keys.Insert(0, new PtvVfsKeyVersion(keyId, masterKey32));
            }
        }

        public void RegisterFallbackKey(string keyId, byte[] masterKey32)
        {
            lock (_sync)
            {
                ThrowIfDisposed();
                RemoveKeyLocked(keyId);
                _keys.Add(new PtvVfsKeyVersion(keyId, masterKey32));
            }
        }

        public bool RemoveKey(string keyId)
        {
            lock (_sync) return RemoveKeyLocked(keyId);
        }

        private bool RemoveKeyLocked(string keyId)
        {
            for (int i = 0; i < _keys.Count; i++)
            {
                if (string.Equals(_keys[i].KeyId, keyId, StringComparison.Ordinal))
                {
                    Array.Clear(_keys[i].MasterKey32, 0, _keys[i].MasterKey32.Length);
                    _keys.RemoveAt(i);
                    return true;
                }
            }
            return false;
        }

        public byte[] EncryptWithActiveKey(byte[] plainBundle, string bundleId, out string usedKeyId)
        {
            byte[] keyCopy;
            lock (_sync)
            {
                ThrowIfDisposed();
                if (_keys.Count == 0) throw new InvalidOperationException("KeyRing has no active key.");
                usedKeyId = _keys[0].KeyId;
                keyCopy = (byte[])_keys[0].MasterKey32.Clone();
            }
            try
            {
                return PtvVfsCrypto.EncryptBundle(plainBundle, keyCopy, bundleId);
            }
            finally
            {
                Array.Clear(keyCopy, 0, keyCopy.Length);
            }
        }

        public bool TryDecryptWithRing(
            byte[] encryptedPak,
            string bundleId,
            out byte[] plainBundle,
            out string matchedKeyId,
            out string error)
        {
            plainBundle = Array.Empty<byte>();
            matchedKeyId = string.Empty;
            List<(string Id, byte[] KeyCopy)> snapshot;
            lock (_sync)
            {
                if (_disposed || _keys.Count == 0)
                {
                    error = "KeyRing empty or disposed.";
                    return false;
                }
                snapshot = new List<(string, byte[])>(_keys.Count);
                for (int i = 0; i < _keys.Count; i++)
                {
                    snapshot.Add((_keys[i].KeyId, (byte[])_keys[i].MasterKey32.Clone()));
                }
            }

            try
            {
                string lastErr = "No key matched.";
                for (int i = 0; i < snapshot.Count; i++)
                {
                    if (PtvVfsCrypto.TryDecryptBundle(encryptedPak, snapshot[i].KeyCopy, bundleId, out plainBundle, out lastErr))
                    {
                        matchedKeyId = snapshot[i].Id;
                        error = string.Empty;
                        return true;
                    }
                }
                error = lastErr;
                return false;
            }
            finally
            {
                for (int i = 0; i < snapshot.Count; i++)
                {
                    Array.Clear(snapshot[i].KeyCopy, 0, snapshot[i].KeyCopy.Length);
                }
            }
        }

        /// <summary>
        /// QA-091: Signs a CDN manifest using the current ActiveKey in the rotation ring.
        /// </summary>
        public string SignManifestWithActiveKey(int manifestVersion, string platform, IReadOnlyList<string> canonicalEntries, out string usedKeyId)
        {
            byte[] keyCopy;
            lock (_sync)
            {
                ThrowIfDisposed();
                if (_keys.Count == 0) throw new InvalidOperationException("KeyRing has no active key.");
                usedKeyId = _keys[0].KeyId;
                keyCopy = (byte[])_keys[0].MasterKey32.Clone();
            }
            try
            {
                return PtvVfsCrypto.ComputeManifestSignatureHex(keyCopy, manifestVersion, platform, canonicalEntries);
            }
            finally
            {
                Array.Clear(keyCopy, 0, keyCopy.Length);
            }
        }

        /// <summary>
        /// QA-091: Verifies a signed CDN manifest against all active/grace-window keys in the rotation ring.
        /// </summary>
        public bool VerifyManifestWithRing(
            int manifestVersion,
            string platform,
            IReadOnlyList<string> canonicalEntries,
            string? signatureHex,
            out string matchedKeyId)
        {
            matchedKeyId = string.Empty;
            List<(string Id, byte[] KeyCopy)> snapshot;
            lock (_sync)
            {
                if (_disposed || _keys.Count == 0) return false;
                snapshot = new List<(string, byte[])>(_keys.Count);
                for (int i = 0; i < _keys.Count; i++)
                {
                    snapshot.Add((_keys[i].KeyId, (byte[])_keys[i].MasterKey32.Clone()));
                }
            }
            try
            {
                for (int i = 0; i < snapshot.Count; i++)
                {
                    if (PtvVfsCrypto.VerifyManifestSignature(snapshot[i].KeyCopy, manifestVersion, platform, canonicalEntries, signatureHex))
                    {
                        matchedKeyId = snapshot[i].Id;
                        return true;
                    }
                }
                return false;
            }
            finally
            {
                for (int i = 0; i < snapshot.Count; i++)
                {
                    Array.Clear(snapshot[i].KeyCopy, 0, snapshot[i].KeyCopy.Length);
                }
            }
        }

        public void Dispose()
        {
            lock (_sync)
            {
                if (_disposed) return;
                _disposed = true;
                for (int i = 0; i < _keys.Count; i++)
                {
                    Array.Clear(_keys[i].MasterKey32, 0, _keys[i].MasterKey32.Length);
                }
                _keys.Clear();
            }
        }

        private void ThrowIfDisposed()
        {
            if (_disposed) throw new ObjectDisposedException(nameof(PtvVfsKeyRing));
        }
    }

    /// <summary>
    /// Phase 4.3 Client Binary &amp; Manifest Integrity Attestation (HMAC-SHA256 Challenge-Response).
    /// Prevents modified/cracked clients or tampered asset manifests from connecting to production gateways.
    /// </summary>
    public static class ClientIntegrityVerifier
    {
        public static byte[] ComputeAttestationMac(
            byte[] sharedAttestationKey32,
            ulong serverChallengeNonce,
            string clientVersion,
            string binarySha256Hex,
            string manifestSha256Hex)
        {
            if (sharedAttestationKey32 == null || sharedAttestationKey32.Length != 32)
                throw new ArgumentException("Attestation key must be 32 bytes.", nameof(sharedAttestationKey32));

            string canonical = $"PTV4_ATTEST|{serverChallengeNonce}|{clientVersion ?? string.Empty}|{(binarySha256Hex ?? string.Empty).ToUpperInvariant()}|{(manifestSha256Hex ?? string.Empty).ToUpperInvariant()}";
            byte[] payload = Encoding.UTF8.GetBytes(canonical);
            using var hmac = new HMACSHA256(sharedAttestationKey32);
            return hmac.ComputeHash(payload);
        }

        public static bool VerifyAttestation(
            byte[] sharedAttestationKey32,
            ulong expectedChallengeNonce,
            string expectedClientVersion,
            IReadOnlyCollection<string> allowedBinaryHashesUpper,
            string expectedManifestSha256Upper,
            string claimedBinarySha256Hex,
            string claimedManifestSha256Hex,
            byte[] clientMac32)
        {
            if (sharedAttestationKey32 == null || sharedAttestationKey32.Length != 32 ||
                clientMac32 == null || clientMac32.Length != 32 ||
                expectedChallengeNonce == 0 || string.IsNullOrWhiteSpace(expectedClientVersion) ||
                allowedBinaryHashesUpper == null || allowedBinaryHashesUpper.Count == 0)
            {
                return false;
            }

            string normBin = (claimedBinarySha256Hex ?? string.Empty).Trim().ToUpperInvariant();
            string normMan = (claimedManifestSha256Hex ?? string.Empty).Trim().ToUpperInvariant();
            if (normBin.Length != 64 || normMan.Length != 64) return false;

            bool binAllowed = false;
            foreach (string allowed in allowedBinaryHashesUpper)
            {
                if (string.Equals((allowed ?? string.Empty).Trim(), normBin, StringComparison.OrdinalIgnoreCase))
                {
                    binAllowed = true;
                    break;
                }
            }
            if (!binAllowed) return false;
            if (!string.Equals(normMan, (expectedManifestSha256Upper ?? string.Empty).Trim().ToUpperInvariant(), StringComparison.Ordinal))
            {
                return false;
            }

            byte[] expectedMac = ComputeAttestationMac(
                sharedAttestationKey32, expectedChallengeNonce, expectedClientVersion, normBin, normMan);
            try
            {
                return ConstantTimeEquals32(expectedMac, clientMac32);
            }
            finally
            {
                Array.Clear(expectedMac, 0, expectedMac.Length);
            }
        }

        private static bool ConstantTimeEquals32(byte[] a, byte[] b)
        {
            if (a.Length != 32 || b.Length != 32) return false;
            int diff = 0;
            for (int i = 0; i < 32; i++)
            {
                diff |= a[i] ^ b[i];
            }
            return diff == 0;
        }
    }
}
