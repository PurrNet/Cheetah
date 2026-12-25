// A simulated base is the one class of its file, so it has a script path (csharp/PurrScripts.cs). What all of them have is in
// Simulated.Members.g.cs.
using Godot;

namespace PurrNet.Cheetah
{
    [Icon("res://addons/purr/icons/SimulatedVehicleBody3D.svg")]
    public abstract partial class SimulatedVehicleBody3D : VehicleBody3D, ISimulatedNode
    {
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
