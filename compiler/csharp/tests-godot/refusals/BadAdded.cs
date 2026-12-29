using Godot;
using PurrNet.Cheetah;

// A node code added is in the match from the end of the tick, with its own OnEarlySpawned and the nodes under it: none of its
// methods can be called before then, and nothing under it used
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
        made.Move(2f); // expect: PCS0524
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

    // What a node is added under is there before the node is
    [On<Events.Spawned>]
    void UnderLater()
    {
        var made = Scene.Instantiate<BadAdded>();
        Where = made.Position;
        var holder = Under;
        holder.AddChild(made); // expect: PGC0003
        var next = Scene.Instantiate<BadAdded>();
        next.Move(2f); // expect: PCS0200
        AddChild(next);
    }

    public void Move(float by)
    {
        Position += Vector3.Up * by;
    }
}
