using System;
using System.Collections.Generic;
using Ptv.Shared.World;
using Ptv.ZoneServer.Simulation;

namespace Ptv.ZoneServer.Aoi
{
    /// <summary>
    /// O(1) Spatial Hash Grid for high-CCU Area of Interest (AOI) queries.
    /// Uses intrusive slot indexing on PlayerEntity to guarantee O(1) insert/remove/move with zero GC allocations.
    /// </summary>
    public sealed class SpatialHashGrid
    {
        private readonly float _invCellSize;
        private readonly Dictionary<long, List<PlayerEntity>> _cells = new(256);

        public float CellSizeMeters { get; }
        public int ActiveCellCount => _cells.Count;

        public const int MaxQueryRadiusCells = 64;

        public SpatialHashGrid(float cellSizeMeters)
        {
            if (!float.IsFinite(cellSizeMeters) || cellSizeMeters <= 0.1f)
            {
                throw new ArgumentOutOfRangeException(nameof(cellSizeMeters), "Cell size must be finite and > 0.1m");
            }
            CellSizeMeters = cellSizeMeters;
            _invCellSize = 1.0f / cellSizeMeters;
        }

        public (int cx, int cz) WorldToCell(Vec3f pos)
        {
            // QA-093: Guard against NaN/Infinity coordinates causing int.MinValue cell corruption
            if (!pos.IsFinite()) return (0, 0);
            double sx = Math.Floor(pos.X * (double)_invCellSize);
            double sz = Math.Floor(pos.Z * (double)_invCellSize);
            int cx = (int)Math.Clamp(sx, -1_000_000.0, 1_000_000.0);
            int cz = (int)Math.Clamp(sz, -1_000_000.0, 1_000_000.0);
            return (cx, cz);
        }

        public static long PackCellKey(int cx, int cz)
        {
            return ((long)cx << 32) | (uint)cz;
        }

        public void Insert(PlayerEntity entity)
        {
            if (entity.InGrid)
            {
                Update(entity);
                return;
            }

            (int cx, int cz) = WorldToCell(entity.Position);
            long key = PackCellKey(cx, cz);
            AddToCell(entity, cx, cz, key);
        }

        public bool Update(PlayerEntity entity)
        {
            (int cx, int cz) = WorldToCell(entity.Position);
            long newKey = PackCellKey(cx, cz);

            if (!entity.InGrid)
            {
                AddToCell(entity, cx, cz, newKey);
                return true;
            }

            if (entity.GridCellKey == newKey)
            {
                return false;
            }

            RemoveFromCurrentCell(entity);
            AddToCell(entity, cx, cz, newKey);
            return true;
        }

        public void Remove(PlayerEntity entity)
        {
            if (!entity.InGrid) return;
            RemoveFromCurrentCell(entity);
        }

        public void QueryNeighborhood(int centerCx, int centerCz, int radiusCells, List<PlayerEntity> output)
        {
            output.Clear();
            int r = Math.Clamp(radiusCells, 0, MaxQueryRadiusCells);
            for (int dx = -r; dx <= r; dx++)
            {
                int cx = centerCx + dx;
                for (int dz = -r; dz <= r; dz++)
                {
                    long key = PackCellKey(cx, centerCz + dz);
                    if (_cells.TryGetValue(key, out List<PlayerEntity>? bucket))
                    {
                        for (int i = 0; i < bucket.Count; i++)
                        {
                            output.Add(bucket[i]);
                        }
                    }
                }
            }
        }

        public int CountNeighborhood(int centerCx, int centerCz, int radiusCells)
        {
            int total = 0;
            int r = Math.Clamp(radiusCells, 0, MaxQueryRadiusCells);
            for (int dx = -r; dx <= r; dx++)
            {
                int cx = centerCx + dx;
                for (int dz = -r; dz <= r; dz++)
                {
                    long key = PackCellKey(cx, centerCz + dz);
                    if (_cells.TryGetValue(key, out List<PlayerEntity>? bucket))
                    {
                        total += bucket.Count;
                    }
                }
            }
            return total;
        }

        private void AddToCell(PlayerEntity entity, int cx, int cz, long key)
        {
            if (!_cells.TryGetValue(key, out List<PlayerEntity>? bucket))
            {
                bucket = new List<PlayerEntity>(16);
                _cells[key] = bucket;
            }

            entity.GridCellX = cx;
            entity.GridCellZ = cz;
            entity.GridCellKey = key;
            entity.GridSlotIndex = bucket.Count;
            entity.InGrid = true;
            bucket.Add(entity);
        }

        private void RemoveFromCurrentCell(PlayerEntity entity)
        {
            if (_cells.TryGetValue(entity.GridCellKey, out List<PlayerEntity>? bucket))
            {
                int idx = entity.GridSlotIndex;
                int lastIdx = bucket.Count - 1;
                if (idx >= 0 && idx <= lastIdx && ReferenceEquals(bucket[idx], entity))
                {
                    if (idx != lastIdx)
                    {
                        PlayerEntity swapped = bucket[lastIdx];
                        bucket[idx] = swapped;
                        swapped.GridSlotIndex = idx;
                    }
                    bucket.RemoveAt(lastIdx);
                    if (bucket.Count == 0)
                    {
                        _cells.Remove(entity.GridCellKey);
                    }
                }
            }

            entity.GridSlotIndex = -1;
            entity.InGrid = false;
        }
    }
}
