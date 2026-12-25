using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Another node of the match, which tells cars and their wheels what to do
public partial class Marshal : SimulatedIdentity
{
    [Export] public Car Pace;
    [Export] public VehicleBody3D Parked;
    [Export] public PackedScene Spare;
    public float Slowest;

    [Simulate]
    void Step()
    {
        if (!Pace.Alive) return;
        Pace.EngineForce = 200f;
        Pace.Steering -= 0.1f;
        Pace.FrontLeft.Brake = Pace.Brake + 2f; // expect: PCS0938
        Pace.Rear[0].SuspensionStiffness = 60f; // expect: PCS0938
        Pace.Stop(Pace.FrontRight);
        Parked.Brake = 10f; // expect: PCS0938
        Slowest = Parked.EngineForce;
        if (Slowest > 100f)
        {
            var spare = Spare.Instantiate<Car>();
            spare.Position = new Vector3(5, 1, 0);
            AddSibling(spare);
        }
        foreach (var car in FindAll<Car>())
        {
            car.Brake = 5f;
            Slowest = Mathf.Min(Slowest, car.LinearVelocity.Length());
            if (car.On is VehicleBody3D || car.On is VehicleWheel3D)
                Slowest = 0f;
        }
    }

    [Simulate]
    static void Coast(Car car)
    {
        car.EngineForce -= 10f * Match.DeltaTime;
        car.FrontLeft.Steering = 0.1f; // expect: PCS0938
        car.FrontLeft.WheelFrictionSlip = 2f;
    }
}
