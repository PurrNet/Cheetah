using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// plain-parents in 2D: a place is a Vector2 and a rotation a float
public partial class Shelved : SimulatedIdentity2D
{
    [Export] public Shelved Other;
    [Export] public Seat To;
    [Export] public PackedScene Made;
    public Vector2 At, Size, There;
    public float Turn, Up;
    public int Asked;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Shelved());
        Spawn(new Seat());
    }

    Vector2 Next()
    {
        Asked++;
        return new Vector2(Asked, 0);
    }

    [Simulate]
    void Own()
    {
        Position += Next();
        Rotation = 0.5f;
        Rotation += DeltaTime;
        Scale *= 1.5f;
        Scale = Next();
        (At, Turn, Size) = (Position, Rotation, Scale);
        Up = Position.Y;
        GlobalPosition += Vector2.Up * DeltaTime;
        There = GlobalPosition;
    }

    [Simulate]
    void Others()
    {
        if (Other == null) return; // expect: PCS0902
        Other.Position += Next();
        Other.Position = Next();
        Other.Rotation = Next().X;
        Other.Rotation += DeltaTime;
        At = Other.Position;
        Turn = Other.Rotation;
        There = Other.GlobalPosition;
    }

    [Simulate]
    void Goes()
    {
        if (Asked == 100 && To != null) Reparent(To, false);
        if (Asked == 200)
        {
            var near = Made.Instantiate<Shelved>();
            near.Position = At;
            near.Rotation = 0.5f;
            AddSibling(near);
        }
        if (Asked == 300)
        {
            var far = Made.Instantiate<Shelved>();
            AddSibling(far);
            far.GlobalPosition = At;
            far.GlobalRotation = 0.5f;
        }
    }
}
