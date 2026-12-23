#nullable enable
using System;

namespace Ptv.Shared.World
{
    public readonly struct Vec3f : IEquatable<Vec3f>
    {
        public readonly float X;
        public readonly float Y;
        public readonly float Z;

        public Vec3f(float x, float y, float z)
        {
            X = x;
            Y = y;
            Z = z;
        }

        public bool IsFinite()
        {
            return !float.IsNaN(X) && !float.IsInfinity(X)
                && !float.IsNaN(Y) && !float.IsInfinity(Y)
                && !float.IsNaN(Z) && !float.IsInfinity(Z);
        }

        public float DistanceSquaredXZ(Vec3f other)
        {
            float dx = X - other.X;
            float dz = Z - other.Z;
            return dx * dx + dz * dz;
        }

        public float DistanceXZ(Vec3f other)
        {
            return MathF.Sqrt(DistanceSquaredXZ(other));
        }

        public float Distance(Vec3f other)
        {
            float dx = X - other.X;
            float dy = Y - other.Y;
            float dz = Z - other.Z;
            return MathF.Sqrt(dx * dx + dy * dy + dz * dz);
        }

        public static Vec3f operator +(Vec3f a, Vec3f b) => new Vec3f(a.X + b.X, a.Y + b.Y, a.Z + b.Z);
        public static Vec3f operator -(Vec3f a, Vec3f b) => new Vec3f(a.X - b.X, a.Y - b.Y, a.Z - b.Z);

        public bool Equals(Vec3f other) => X == other.X && Y == other.Y && Z == other.Z;
        public override bool Equals(object? obj) => obj is Vec3f other && Equals(other);
        public override int GetHashCode() => HashCode.Combine(X, Y, Z);
        public override string ToString() => $"({X:F2}, {Y:F2}, {Z:F2})";
    }

    public static class PtvCoordMath
    {
        public static Vec3f PtToWorldMeters(float ptX, float ptY, float ptZ)
        {
            const float inv = 1.0f / PtvWorldConstants.UnitsPerMeter;
            return new Vec3f(-ptX * inv, ptY * inv, -ptZ * inv);
        }

        public static Vec3f PtToLocalMeters(float ptX, float ptY, float ptZ, Vec3f anchorWorld)
        {
            return PtToWorldMeters(ptX, ptY, ptZ) - anchorWorld;
        }

        public static Vec3f WorldMetersToPt(Vec3f worldMeters)
        {
            const float scale = PtvWorldConstants.UnitsPerMeter;
            return new Vec3f(-worldMeters.X * scale, worldMeters.Y * scale, -worldMeters.Z * scale);
        }

        public static float NormalizeDegrees(float deg)
        {
            if (float.IsNaN(deg) || float.IsInfinity(deg))
            {
                return 0.0f;
            }
            float m = deg % 360.0f;
            return m < 0.0f ? m + 360.0f : m;
        }

        public static ushort QuantizeYawDegrees(float yawDeg)
        {
            float norm = NormalizeDegrees(yawDeg);
            int q = (int)MathF.Round((norm / 360.0f) * 65536.0f) & 0xFFFF;
            return (ushort)q;
        }

        public static float DequantizeYawDegrees(ushort quantized)
        {
            return (quantized / 65536.0f) * 360.0f;
        }

        public static Vec3f ClampToRicartenBounds(Vec3f pos)
        {
            float x = pos.X < PtvWorldConstants.RicartenMinX ? PtvWorldConstants.RicartenMinX
                    : pos.X > PtvWorldConstants.RicartenMaxX ? PtvWorldConstants.RicartenMaxX : pos.X;
            float y = pos.Y < PtvWorldConstants.RicartenMinY ? PtvWorldConstants.RicartenMinY
                    : pos.Y > PtvWorldConstants.RicartenMaxY ? PtvWorldConstants.RicartenMaxY : pos.Y;
            float z = pos.Z < PtvWorldConstants.RicartenMinZ ? PtvWorldConstants.RicartenMinZ
                    : pos.Z > PtvWorldConstants.RicartenMaxZ ? PtvWorldConstants.RicartenMaxZ : pos.Z;
            return new Vec3f(x, y, z);
        }
    }
}
