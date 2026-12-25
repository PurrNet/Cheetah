using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Vehicles", tickRate = 60)]

public struct Main : IScene { }

// A car's code: its VehicleBody3D's, and its VehicleWheel3D nodes', as Godot's own is written
public partial class Car : SimulatedVehicleBody3D
{
    [Export] public VehicleWheel3D FrontLeft;
    [Export] public VehicleWheel3D FrontRight;
    [Export] public VehicleWheel3D[] Rear;
    [Export] public float Power = 1500f;
    public float Slip, Turns, Low;
    public bool Off;
    public Node3D On;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Car { Power = 900f });
        Spawn(new Truck());
        Spawn(new Marshal());
    }

    [On<Events.Spawned>]
    void Fit()
    {
        FrontLeft.WheelRadius = 0.35f; // expect: PCS0938
        FrontRight.SuspensionStiffness *= 1.5f; // expect: PCS0938
        foreach (var wheel in Rear)
            wheel.UseAsTraction = true; // expect: PCS0938
    }

    [Simulate]
    void Drive()
    {
        EngineForce = Power;
        Steering = Mathf.MoveToward(Steering, 0.4f, 0.02f);
        Brake = 0f;
        EngineForce *= 0.5f;
        if (Off) Brake += 2f;
        FrontLeft.Brake = 3f; // expect: PCS0938
        FrontLeft.Brake += 1f;
        Slip = FrontLeft.Brake = 3f;
        Rear[0].EngineForce = FrontLeft.EngineForce + EngineForce; // expect: PCS0938
        Off = !FrontLeft.IsInContact() || FrontLeft.GetSkidinfo() < 0.5f;
        Turns = FrontRight.GetRpm(); // expect: PCS0938
        if (FrontLeft.IsInContact())
        {
            On = FrontLeft.GetContactBody();
            Low = FrontLeft.GetContactPoint().Y + FrontLeft.GetContactNormal().Y;
        }
        Low = FrontLeft.Position.Y + FrontLeft.GlobalPosition.Y + FrontLeft.Rotation.X + FrontLeft.GlobalRotation.X;
        if (FrontLeft.GetParent<Car>() == this && FrontLeft.UseAsSteering && FrontLeft.WheelFrictionSlip > 1f)
            Stop(FrontLeft);
        ApplyCentralImpulse(Vector3.Up);
    }

    public void Stop(VehicleWheel3D wheel)
    {
        wheel.Brake = 20f; // expect: PCS0938
        Brake = 1f;
    }

    [On<Events.PlayerLeft>]
    void LetGo(Events.PlayerLeft left)
    {
        EngineForce = 0f;
        FrontLeft.EngineForce = 5f; // expect: PCS0938
    }
}
