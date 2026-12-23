using Ptv.Shared.Protocol;

namespace Ptv.ZoneServer.Simulation
{
    /// <summary>
    /// Clean plugin contract allowing vertical-slice gameplay systems (Combat, Monsters, Inventory, Quests, Events)
    /// to run on ZoneWorld's authoritative 20 Hz tick without turning ZoneWorld into a monolith.
    /// </summary>
    public interface IZoneGameplayModule
    {
        void OnPlayerSpawned(ZoneWorld world, PlayerEntity entity, uint currentTick);
        void OnPlayerDespawning(ZoneWorld world, PlayerEntity entity, uint currentTick);
        bool OnValidateAction(ZoneWorld world, PlayerEntity actor, in ActionEventCmd action, uint currentTick);
        void OnStepTick(ZoneWorld world, uint currentTick, float deltaSeconds);
    }
}
