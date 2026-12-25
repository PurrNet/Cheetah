using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "ReparentGodot", tickRate = 60)]

public struct Main : IScene { }

// A rider that climbs onto a seat and off: Reparent with its place in the world kept and not, GetParent tested and
// compared, and its place under the parent (Position, Quaternion, Rotation, Scale) beside its place in the world
// (GlobalPosition, GlobalRotation, GlobalBasis).
public partial class Rider : SimulatedIdentity
{
    public Seat Ride;
    public Seat Spare;
    public int Steps;
    public bool Mounted;
    public Vector3 Seen;
    public Vector3 SeenLocal;
    public Vector3 Facing;
    public Vector3 Angles;
    public float SeatYaw;
    public Vector3 SeatAt;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Seat());
        Spawn(new Rider());
    }

    [Simulate]
    void Climb()
    {
        Steps += 1;
        if (Steps == 10)
            Reparent(Ride); // expect: PCS0938
        if (Steps == 20)
        {
            Reparent(Spare, false); // expect: PCS0938
            Position = new Vector3(0, 1, 0);
            Quaternion = Quaternion.Identity;
        }
        if (Steps == 30)
            Reparent(null);
        if (Steps == 40)
            Reparent(null, keepGlobalTransform: false);
        if (Steps == 50)
            Spare.Reparent(Ride, true);
        if (Steps == 60)
            Ride.AddChild(this);
        Mounted = GetParent() != null;
        if (GetParent() == Ride)
            Steps += 1;
        if (GetParent<Seat>() == Spare)
            Steps += 1;
        var above = GetParent<Seat>();
        if (above != null)
            above.Riders += 1;
        Seen = GlobalPosition;
        SeenLocal = Position;
        Facing = GlobalBasis.Z;
        Angles = GlobalRotation;
        SeatYaw = Ride.GlobalRotation.Y;
        SeatAt = Ride.GlobalPosition;
        GlobalPosition = new Vector3(1, 2, 3);
        GlobalPosition += Vector3.Up * Match.DeltaTime;
        Position += Vector3.Forward * Match.DeltaTime;
        Rotation = new Vector3(0, 1, 0);
        Rotation += new Vector3(0, Match.DeltaTime, 0);
        GlobalRotation = Vector3.Zero;
        Scale = Vector3.One;
    }
}
