using Godot;
using PurrNet.Cheetah;

// A node code makes is in the match from its `Instantiate` on, so each way on from there adds it in the tick that makes it
public partial class BadAdded : SimulatedIdentity
{
    [Export] public PackedScene Scene;
    [Export] public PackedScene BodyScene;
    [Export] public BadAdded Under;
    public Vector3 Where;

    [On<Events.Spawned>]
    void Begin()
    {
        var made = Scene.Instantiate<BadAdded>();
        AddChild(made);
        made.Where = Vector3.Up;
        Where = made.Position;
        made.Under = this;
        Where = made.Under.Where;
    }

    [On<Events.Spawned>]
    void Body()
    {
        var body = BodyScene.Instantiate<BadBody>();
        AddSibling(body);
        body.ApplyCentralImpulse(Vector3.Up);
        Where = body.Position;
    }

    // One the match has before it's added, and that some way never adds
    [On<Events.Spawned>]
    void LeftOut()
    {
        var made = Scene.Instantiate<BadAdded>();
        Under = made; // expect: PGC0003
        if (Where == Vector3.Zero) return;
        AddChild(made);
    }

    [On<Events.Spawned>]
    async void AddedLate()
    {
        var made = Scene.Instantiate<BadAdded>();
        made.Move(2f); // expect: PGC0003
        await Wait.Ticks(1);
        AddChild(made);
    }

    [On<Events.Spawned>]
    void NeverAdded()
    {
        var made = Scene.Instantiate<BadAdded>(); // expect: PGC0003
        made.Where = Vector3.Up;
    }

    // One node, added as often as a loop runs
    [On<Events.Spawned>]
    void Looped()
    {
        var made = Scene.Instantiate<BadAdded>();
        for (int i = 0; i < 3; i++)
            AddChild(made); // expect: PGC0003
    }

    public void Move(float by)
    {
        Position += Vector3.Up * by;
    }
}
