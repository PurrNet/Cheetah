// What the simulated node bases share. Each base is in its own file, Simulated*.cs beside this one.

namespace PurrNet.Cheetah
{
    /// <summary>Implemented by every simulated node base class.</summary>
    public interface ISimulatedNode : IComponent
    {
        Entity Entity { get; }
        bool Alive { get; }
        PlayerID OwnerId { get; }
        bool IsOwner { get; }
        void GiveOwnership(PlayerID player);
        void RemoveOwnership();
        void Send<T>(T value) where T : struct, IEvent;
    }
}
