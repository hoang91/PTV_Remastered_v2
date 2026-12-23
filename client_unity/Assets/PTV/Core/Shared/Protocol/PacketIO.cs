#nullable enable
using System;
using System.Buffers.Binary;
using System.Text;

namespace Ptv.Shared.Protocol
{
    /// <summary>
    /// Zero-allocation little-endian binary writer over a Span&lt;byte&gt;.
    /// Compatible with netstandard2.1 and Unity 6 C# 9.0.
    /// </summary>
    public ref struct PacketWriter
    {
        private readonly Span<byte> _buffer;
        private int _offset;

        public PacketWriter(Span<byte> buffer)
        {
            _buffer = buffer;
            _offset = 0;
        }

        public int BytesWritten => _offset;
        public int Remaining => _buffer.Length - _offset;

        public bool TryWriteByte(byte value)
        {
            if (Remaining < 1) return false;
            _buffer[_offset++] = value;
            return true;
        }

        public bool TryWriteUInt16(ushort value)
        {
            if (Remaining < 2) return false;
            BinaryPrimitives.WriteUInt16LittleEndian(_buffer.Slice(_offset, 2), value);
            _offset += 2;
            return true;
        }

        public bool TryWriteUInt32(uint value)
        {
            if (Remaining < 4) return false;
            BinaryPrimitives.WriteUInt32LittleEndian(_buffer.Slice(_offset, 4), value);
            _offset += 4;
            return true;
        }

        public bool TryWriteUInt64(ulong value)
        {
            if (Remaining < 8) return false;
            BinaryPrimitives.WriteUInt64LittleEndian(_buffer.Slice(_offset, 8), value);
            _offset += 8;
            return true;
        }

        public bool TryWriteInt64(long value)
        {
            if (Remaining < 8) return false;
            BinaryPrimitives.WriteInt64LittleEndian(_buffer.Slice(_offset, 8), value);
            _offset += 8;
            return true;
        }

        public bool TryWriteFloat(float value)
        {
            if (Remaining < 4) return false;
            int bits = BitConverter.SingleToInt32Bits(value);
            BinaryPrimitives.WriteInt32LittleEndian(_buffer.Slice(_offset, 4), bits);
            _offset += 4;
            return true;
        }

        public bool TryWriteFixedBytes(ReadOnlySpan<byte> bytes)
        {
            if (Remaining < bytes.Length) return false;
            bytes.CopyTo(_buffer.Slice(_offset, bytes.Length));
            _offset += bytes.Length;
            return true;
        }

        public bool TryWriteUtf8String(string? text, int maxUtf8Bytes)
        {
            string safe = text ?? string.Empty;
            int byteCount = Encoding.UTF8.GetByteCount(safe);
            if (byteCount > maxUtf8Bytes || byteCount > byte.MaxValue)
            {
                return false;
            }
            if (Remaining < 1 + byteCount) return false;
            _buffer[_offset++] = (byte)byteCount;
            if (byteCount > 0)
            {
                Encoding.UTF8.GetBytes(safe.AsSpan(), _buffer.Slice(_offset, byteCount));
                _offset += byteCount;
            }
            return true;
        }
    }

    /// <summary>
    /// Bounds-checked, exception-free little-endian binary reader over ReadOnlySpan&lt;byte&gt;.
    /// </summary>
    public ref struct PacketReader
    {
        private readonly ReadOnlySpan<byte> _buffer;
        private int _offset;

        public PacketReader(ReadOnlySpan<byte> buffer)
        {
            _buffer = buffer;
            _offset = 0;
        }

        public int BytesRead => _offset;
        public int Remaining => _buffer.Length - _offset;

        public bool TryReadByte(out byte value)
        {
            if (Remaining < 1)
            {
                value = 0;
                return false;
            }
            value = _buffer[_offset++];
            return true;
        }

        public bool TryReadUInt16(out ushort value)
        {
            if (Remaining < 2)
            {
                value = 0;
                return false;
            }
            value = BinaryPrimitives.ReadUInt16LittleEndian(_buffer.Slice(_offset, 2));
            _offset += 2;
            return true;
        }

        public bool TryReadUInt32(out uint value)
        {
            if (Remaining < 4)
            {
                value = 0;
                return false;
            }
            value = BinaryPrimitives.ReadUInt32LittleEndian(_buffer.Slice(_offset, 4));
            _offset += 4;
            return true;
        }

        public bool TryReadUInt64(out ulong value)
        {
            if (Remaining < 8)
            {
                value = 0;
                return false;
            }
            value = BinaryPrimitives.ReadUInt64LittleEndian(_buffer.Slice(_offset, 8));
            _offset += 8;
            return true;
        }

        public bool TryReadInt64(out long value)
        {
            if (Remaining < 8)
            {
                value = 0;
                return false;
            }
            value = BinaryPrimitives.ReadInt64LittleEndian(_buffer.Slice(_offset, 8));
            _offset += 8;
            return true;
        }

        public bool TryReadFiniteFloat(out float value)
        {
            if (Remaining < 4)
            {
                value = 0.0f;
                return false;
            }
            int bits = BinaryPrimitives.ReadInt32LittleEndian(_buffer.Slice(_offset, 4));
            _offset += 4;
            value = BitConverter.Int32BitsToSingle(bits);
            return !float.IsNaN(value) && !float.IsInfinity(value);
        }

        public bool TryReadFixedBytes(Span<byte> destination)
        {
            if (Remaining < destination.Length) return false;
            _buffer.Slice(_offset, destination.Length).CopyTo(destination);
            _offset += destination.Length;
            return true;
        }

        public bool TryReadUtf8String(int maxUtf8Bytes, out string value)
        {
            value = string.Empty;
            if (!TryReadByte(out byte len)) return false;
            if (len > maxUtf8Bytes || Remaining < len) return false;
            if (len > 0)
            {
                value = Encoding.UTF8.GetString(_buffer.Slice(_offset, len));
                _offset += len;
            }
            return true;
        }

        // QA-048: Strict control-character & terminal/log injection sanitizer helper
        public static bool ContainsForbiddenControlChars(string? text)
        {
            if (string.IsNullOrEmpty(text)) return false;
            for (int i = 0; i < text.Length; i++)
            {
                char c = text[i];
                if (c < 0x20 || c == 0x7F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069))
                {
                    return true;
                }
            }
            return false;
        }
    }
}
