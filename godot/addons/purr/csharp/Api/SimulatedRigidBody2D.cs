// A simulated base is the one class of its file, so it has a script path (csharp/PurrScripts.cs). What all of them have is in
// Simulated.Members.g.cs.
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A <c>RigidBody2D</c> that is part of the match. Derive your script from it: its fields are the same on every
    /// machine, and its <c>[Simulate]</c>, <c>[On&lt;T&gt;]</c> and <c>[Command]</c> methods run in the match.
    /// </summary>
    [Icon("res://addons/purr/icons/SimulatedRigidBody2D.svg")]
    public abstract partial class SimulatedRigidBody2D : RigidBody2D, ISimulatedNode
    {
        /// <summary>
        /// Lets <c>Simulated.Rewind2D()</c> find this body where a player saw it, for checking hits. Needs the
        /// <c>maxRewind</c> setting.
        /// </summary>
        [Export] public bool Rewind;

        public override void _EnterTree()
        {
            base._EnterTree();
            if (!Engine.IsEditorHint())
            {
                // Spawned bodies enter the tree after the runner freezes them. Keep its mode so
                // Godot's next physics step cannot replace a pose already shown by the match.
                FreezeMode = FreezeModeEnum.Static;
                Freeze = true;
            }
        }
    }
}
