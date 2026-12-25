using Godot;
using PurrNet.Cheetah;

// A car whose driving is another class's: its Tick is handed the Vehicle that the override changes
public abstract partial class Machine : SimulatedVehicleBody3D
{
    [Simulate] void Tick() => Work();
    protected abstract void Work();
}
