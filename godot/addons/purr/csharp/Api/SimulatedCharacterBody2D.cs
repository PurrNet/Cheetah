// A simulated base is the one class of its file, so it has a script path (csharp/PurrScripts.cs). What all of them have is in
// Simulated.Members.g.cs.
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A <c>CharacterBody2D</c> that is part of the match. Derive your script from it: its fields are the same on every
    /// machine, and its <c>[Simulate]</c>, <c>[On&lt;T&gt;]</c> and <c>[Command]</c> methods run in the match.
    /// </summary>
    [Icon("res://addons/purr/icons/SimulatedCharacterBody2D.svg")]
    public abstract partial class SimulatedCharacterBody2D : CharacterBody2D, ISimulatedNode
    {
        /// <summary>
        /// Lets <c>Simulated.Rewind2D()</c> find this body where a player saw it, for checking hits. Needs the
        /// <c>maxRewind</c> setting.
        /// </summary>
        [Export] public bool Rewind;
    }
}
