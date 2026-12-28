using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "FlatNodesTest", tickRate = 60)]

public struct Main : IScene { }

// A SimulatedIdentity2D's place and turn, its own, another node's, and those a scene code makes is given.
public partial class Turret : SimulatedIdentity2D
{
    [Export] public PackedScene ShellScene;
    [Export] public PackedScene MarkScene;
    [Export] public Post Other;
    [Export] public Shell Aim;
    [Export] public Marker2D Muzzle;
    public float Seen;
    public Vector2 From;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Turret());
        Spawn(new Post());
    }

    [Simulate]
    void Step()
    {
        Position += new Vector2(1f, 0f);
        Position = new Vector2(Position.X, 2f);
        GlobalPosition = GlobalPosition + Vector2.Right;
        Rotation = 0.5f;
        Rotation += 0.25f;
        GlobalRotation = Rotation;
        Scale = Scale * 2f;
        Seen = GlobalRotation;
    }

    [Simulate]
    void Look()
    {
        if (Other != null)
        {
            From = Other.GlobalPosition + Other.Position;            Seen += Other.Rotation + Other.GlobalRotation;
        }
        if (Aim != null)
            Seen += Aim.Rotation;
        if (Muzzle != null)
            From = Muzzle.GlobalPosition;
    }

    [On<Events.PlayerJoined>]
    static void Turn(Events.PlayerJoined e)
    {
        foreach (var turret in FindAll<Turret>())
        {
            turret.Position = new Vector2(1f, 2f);
            turret.Position = new Vector2(3f, turret.Position.Y);
            turret.Position = new Vector2(turret.Position.X, 4f);
            turret.GlobalPosition += Vector2.Up;
            turret.Rotation = 1f;
            turret.Rotation += 0.25f;
        }
        foreach (var shell in FindAll<Shell>())
            shell.Rotation = 0f;
    }

    [Simulate]
    void Fire()
    {
        var shell = ShellScene.Instantiate<Shell>();
        shell.Position = GlobalPosition;
        shell.Rotation = Rotation;
        shell.LinearVelocity = Vector2.Right;
        shell.AngularVelocity = 2f;
        shell.Damage = 3;
        AddSibling(shell);
        var mark = MarkScene.Instantiate<Turret>();
        mark.Position = GlobalPosition;
        mark.Rotation = 1f;
        AddSibling(mark);
        var saved = MarkScene.Instantiate<Turret>();
        AddChild(saved);
        var straight = MarkScene.Instantiate<Turret>();
        straight.Rotation = 0f;
        AddChild(straight);
        var aimed = MarkScene.Instantiate<Turret>();
        AddChild(aimed);
        aimed.GlobalPosition = Vector2.Up;
        aimed.GlobalRotation = 1f;
    }
}
