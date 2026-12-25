using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// What a car and its wheels refuse, each with what to write
public partial class Car : SimulatedVehicleBody3D
{
    [Export] public VehicleWheel3D FrontLeft;
    public float Speed;
    [Local] public float Shown;

    [Simulate]
    void Drive()
    {
        FrontLeft.Position = Vector3.Zero; // expect: PGC0011
        FrontLeft.GlobalPosition += Vector3.Up; // expect: PGC0011
        FrontLeft.RotateX(0.1f); // expect: PGC0011
        FrontLeft.Reparent(this); // expect: PGC0011
        FrontLeft.Visible = false; // expect: PGC0011
        FrontLeft.Name = "Left"; // expect: PCS0548
        FrontLeft.UseAsTraction |= true; // expect: PGC0011
        FrontLeft.Brake++; // expect: PGC0011
        EngineForce++; // expect: PGC0011
        FrontLeft.AddChild(null); // expect: PGC0011
        if (FrontLeft.Visible) Speed = 0f; // expect: PGC0011
        Speed = FrontLeft.Scale.X; // expect: PGC0011
    }

    public override void _Process(double delta)
    {
        EngineForce = 5f; // expect: PCS0506
        FrontLeft.Brake = 1f; // expect: PCS0506
        FrontLeft.WheelRadius = 1f; // expect: PCS0506
        if (FrontLeft.IsInContact() || FrontLeft.GetRpm() > Steering) // expect: PGC0010
            GD.Print(Brake); // expect: PGC0010
    }

    [View]
    static void Show(Car car)
    {
        GD.Print(car.Steering, car.FrontLeft.GetSkidinfo()); // expect: PGC0010
    }

    [View, Native]
    static void Read(Car car)
    {
        car.Shown = car.FrontLeft.GetSkidinfo() + car.Steering;
    }
}
