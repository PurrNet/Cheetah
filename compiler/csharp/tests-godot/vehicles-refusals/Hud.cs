using Godot;
using PurrNet.Cheetah;

// Another node's plain code: a car of the match, and one of Godot's own, whose wheels are Godot's
public partial class Hud : Node
{
    [Export] public Car Mine;
    [Export] public VehicleBody3D Plain;
    [Export] public VehicleWheel3D Wheel;

    public override void _Process(double delta)
    {
        GD.Print(Mine.Steering, Mine.FrontLeft.GetSkidinfo()); // expect: PGC0010
        GD.Print(Mine?.Brake); // expect: PGC0010
        GD.Print(Plain.Steering, Wheel.GetRpm(), Wheel.EngineForce);
        Plain.EngineForce = 5f;
    }
}
