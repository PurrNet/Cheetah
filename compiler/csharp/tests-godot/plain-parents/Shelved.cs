using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Nodes under plain ones that are moved, turned or scaled in the scene, as the bake finds them (plain-parents.txt): each place
// on what a node is under goes through PlainParents, and each in the world stays the Transform's
public partial class Shelved : SimulatedIdentity
{
    [Export] public Shelved Other;
    [Export] public Seat To;
    public Vector3 At, Turn, Size, Way, There;
    public Quaternion Held;
    public float Up;
    public int Asked;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Shelved());
        Spawn(new Seat());
    }

    Vector3 Next()
    {
        Asked++;
        return new Vector3(Asked, 0, 0);
    }

    [Simulate]
    void Own()
    {
        Position += Next();
        Position -= Vector3.Up * DeltaTime;
        Position = Position.Lerp(Next(), 0.5f);
        Rotation = new Vector3(0, 0.5f, 0);
        Rotation += Vector3.Up * DeltaTime;
        Quaternion = Quaternion * new Quaternion(Vector3.Up, 0.1f);
        Scale *= 1.5f;
        Scale = Next();
        (At, Turn, Size) = (Position, Rotation, Scale);
        At = Position = Next();
        Held = Quaternion;
        Up = Position.Y;
        Way = Basis * Vector3.Forward;
        There = Transform.Origin;
    }

    // Its place in the world is as it was
    [Simulate]
    void InTheWorld()
    {
        GlobalPosition += Vector3.Up * DeltaTime;
        There = GlobalPosition;
        Way = GlobalBasis * Vector3.Forward;
        Turn = GlobalRotation;
    }

    Shelved Which()
    {
        Asked++;
        return Other;
    }

    [Simulate]
    void Others()
    {
        if (Other == null) return; // expect: PCS0902
        Other.Position += Next();
        Other.Position = Next();
        Other.Rotation = Next();
        Other.Quaternion = Quaternion;
        Which().Position = At;
        Which().Position += Next();
        Which().Rotation += Next();
        Way = Which().Basis * Next();
        At = Other.Position;
        Turn = Other.Rotation;
        Held = Other.Quaternion;
        Up = Other.Position.Y;
        There = Other.GlobalPosition;
        At = Which().Position;
        if (Position.DistanceTo(Other.Position) < 1f) Up = 0;
    }

    [Simulate]
    static void Each(Shelved s)
    {
        s.Position += s.Way;
        s.At = s.Position;
        s.Way = s.Basis * Vector3.Up;
    }

    [Simulate]
    void Goes()
    {
        if (To == null) return;
        if (Asked == 100) Reparent(To);
        if (Asked == 200) Reparent(To, false);
        if (Asked == 300) Which().Reparent(To, Next().X > 1f); // expect: PCS0938
        if (Asked == 400) Other.Reparent(null); // expect: PCS0938
    }
}
