using System;
using Ptv.Shared.Protocol;

namespace Ptv.ZoneServer.Simulation
{
    /// <summary>
    /// Decoupled network sink invoked by ZoneWorld on its single simulation thread.
    /// Keeps ZoneServer independent of socket transport and 100% deterministically testable.
    /// </summary>
    public interface IZoneOutboundSink
    {
        void SendReliableFrame(long sessionId, ReadOnlySpan<byte> frameBytes);
        void SendSnapshotFrame(long sessionId, ReadOnlySpan<byte> frameBytes);
        void RequestDisconnect(long sessionId, DisconnectReason reason);
    }
}
