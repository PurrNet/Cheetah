using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Calls another node's methods: what they change is an Edit of the body alone, unless they change the class too
public partial class Kicker : SimulatedIdentity
{
    [Export] public Ball Other;
    [Export] public Ball Second;
    [Export] public Kicker Twin;
    public int Ticks;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Ball());
        Spawn(new Kicker());
        Spawn(new Pusher());
        Spawn(new Runner());
        Spawn(new Sitter());
        Spawn(new Nudger());
    }

    [Simulate]
    void Step()
    {
        if (!Other.Alive) return;
        Other.Stop();
        Other.Kick();
        Ticks += 1;
        Other.Kick();
        Ticks += 1;
        Other.Kick();
        Ticks += 1;
        Second.Kick(); // expect: PCS0938
        Ticks += 1;
        Other?.Kick();
        if (Other.Alive && Ticks > 4) Other.Kick();
    }

    [Simulate]
    void Guarded()
    {
        if (!Other.Alive || Other.Kicks > 4) return;
        Other.Kick();
        Other.Stop();
    }

    [Simulate]
    void Counted()
    {
        if (!Other.Alive) return;
        Other.Count();
        Other.Stop();
    }

    [Simulate]
    static void Rows(Kicker kicker)
    {
        foreach (var ball in FindAll<Ball>()) { ball.Kick(); ball.Stop(); }
        foreach (var ball in FindAll<Ball>()) ball.Kick();
        foreach (var ball in FindAll<Ball>()) ball.Count();
    }

    // Another's angles, turned from where they are
    [Simulate]
    void Spin()
    {
        if (Twin == null) return;
        Twin.Rotation += new Vector3(0f, 0.5f, 0f);
        if (Other.Alive) Other.Rotation -= new Vector3(0f, 0.5f, 0f);
    }
}
