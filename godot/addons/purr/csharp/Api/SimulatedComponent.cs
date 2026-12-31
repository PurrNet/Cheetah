// A simulated base is the one class of its file, so it has a script path (csharp/PurrScripts.cs). What all of them have is in
// Simulated.Members.g.cs.
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A <c>Node</c> that adds a script to the simulated node above it. Its fields are the same on every machine, and
    /// its <c>[Simulate]</c>, <c>[On&lt;T&gt;]</c> and <c>[Command]</c> methods run in the match.
    /// </summary>
    [Icon("res://addons/purr/icons/SimulatedComponent.svg")]
    public abstract partial class SimulatedComponent : Node, ISimulatedNode
    {
    }
}
