// A simulated base is the one class of its file, so it has a script path (csharp/PurrScripts.cs). What all of them have is in
// Simulated.Members.g.cs.
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// An <c>AnimatableBody2D</c> that is part of the match. Derive your script from it: its fields are the same on
    /// every machine, and its <c>[Simulate]</c>, <c>[On&lt;T&gt;]</c> and <c>[Command]</c> methods run in the match.
    /// </summary>
    [Icon("res://addons/purr/icons/SimulatedAnimatableBody2D.svg")]
    public abstract partial class SimulatedAnimatableBody2D : AnimatableBody2D, ISimulatedNode
    {
        /// <summary>
        /// Lets <c>Simulated.Rewind2D()</c> find this body where a player saw it, for checking hits. Needs the
        /// <c>maxRewind</c> setting.
        /// </summary>
        [Export] public bool Rewind;
    }
}
