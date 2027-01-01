using Godot;
using PurrNet.Cheetah;

public partial class Vehicle : SimulatedVehicleBody3D
{
    [Export] public VehicleWheel3D Left;
    public float Power;

    [Simulate]
    void Drive()
    {
        var body = LinearVelocity;
        EngineForce = Power + body.Length();
        Brake += 1;
        if (Left != null) Left.Steering = 0.2f;
    }
}
