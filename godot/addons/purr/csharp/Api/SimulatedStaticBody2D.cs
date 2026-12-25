// A simulated base is the one class of its file, so it has a script path (csharp/PurrScripts.cs). What all of them have is in
// Simulated.Members.g.cs.
using Godot;

namespace PurrNet.Cheetah
{
    [Icon("res://addons/purr/icons/SimulatedStaticBody2D.svg")]
    public abstract partial class SimulatedStaticBody2D : StaticBody2D, ISimulatedNode
    {
        [Export] public bool Rewind;
    }
}
