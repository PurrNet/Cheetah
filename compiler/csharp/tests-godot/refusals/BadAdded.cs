using Godot;
using PurrNet.Cheetah;

// The nodes under one code added are in the match from the end of the tick, and can't be used before then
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
        Where = made.Under.Where; // expect: PCS0524
        Where = made.GetChild<BadAdded>(0).Where; // expect: PCS0524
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
        for (int i = 0; i < 3; i++) // expect: PGC0003
            AddChild(made);
    }

    public void Move(float by)
    {
        Position += Vector3.Up * by;
    }
}
