// What the simulated node bases share. Each base is in its own file, Simulated*.cs beside this one.

namespace PurrNet.Cheetah
{
    /// <summary>Implemented by every simulated node base class.</summary>
    public interface ISimulatedNode : IComponent
    {
        /// <summary>The entity this node is in the match.</summary>
        Entity Entity { get; }

        /// <summary>Whether the entity is in the match.</summary>
        bool Alive { get; }

        /// <summary>The player who owns it. The default is nobody.</summary>
        PlayerID OwnerId { get; }

        /// <summary>Whether this machine's player owns it.</summary>
        bool IsOwner { get; }

        /// <summary>Gives it to a player. Simulated code only.</summary>
        void GiveOwnership(PlayerID player);

        /// <summary>Takes it from its owner, so nobody owns it. Simulated code only.</summary>
        void RemoveOwnership();

        /// <summary>Sends an event to it, handled at the end of the tick.</summary>
        void Send<T>(T value) where T : struct, IEvent;
    }
}
