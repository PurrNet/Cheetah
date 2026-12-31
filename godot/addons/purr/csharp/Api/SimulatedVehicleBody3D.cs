// A simulated base is the one class of its file, so it has a script path (csharp/PurrScripts.cs). What all of them have is in
// Simulated.Members.g.cs.
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A <c>VehicleBody3D</c> that is part of the match. Derive your script from it: its fields are the same on every
    /// machine, and its <c>[Simulate]</c>, <c>[On&lt;T&gt;]</c> and <c>[Command]</c> methods run in the match.
    /// </summary>
    [Icon("res://addons/purr/icons/SimulatedVehicleBody3D.svg")]
    public abstract partial class SimulatedVehicleBody3D : VehicleBody3D, ISimulatedNode
    {
        /// <summary>
        /// Lets <c>Simulated.Rewind3D()</c> find this body where a player saw it, for checking hits. Needs the
        /// <c>maxRewind</c> setting.
        /// </summary>
        [Export] public bool Rewind;

        public override void _EnterTree()
        {
            base._EnterTree();
            if (!Engine.IsEditorHint())
            {
                AxisLockLinearX = false;
                AxisLockLinearY = false;
                AxisLockLinearZ = false;
                AxisLockAngularX = false;
                AxisLockAngularY = false;
                AxisLockAngularZ = false;
                // Keep the runner's static freeze when a spawned body enters the tree.
                FreezeMode = FreezeModeEnum.Static;
                Freeze = true;
            }
        }
    }
}
