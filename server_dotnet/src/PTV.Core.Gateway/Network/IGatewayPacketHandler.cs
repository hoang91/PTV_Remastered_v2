using System;
using System.Threading;
using System.Threading.Tasks;
using Ptv.Shared.Protocol;

namespace Ptv.Gateway.Network
{
    /// <summary>
    /// Clean vertical-slice packet dispatch contract for opcodes &gt;= 40.
    /// Keeps GatewayServer focused strictly on TCP/TLS transport, rate-limiting &amp; session lifecycle.
    /// </summary>
    public interface IGatewayPacketHandler
    {
        bool CanHandle(PacketOpcode opcode);
        ValueTask<bool> HandleAsync(GatewayServer server, ClientSession session, PacketOpcode opcode, ReadOnlyMemory<byte> payload, CancellationToken ct);
    }
}
