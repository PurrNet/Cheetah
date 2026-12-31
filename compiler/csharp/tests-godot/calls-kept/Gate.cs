using Godot;
using PurrNet.Cheetah;

// A call that changes something, wherever it's written in what the engine is given: it runs once, in C#'s order
public partial class Gate : SimulatedRigidBody3D
{
    [Export] public PackedScene Scene;
    public int Age, Shots;
    public Vector3 Way;
    public Quaternion Facing;

    int Bump(int n)
    {
        Shots = Shots * 10 + n;
        return n;
    }

    // What a new node is given is read where its line is, before the calls of the lines after it
    [Simulate]
    void Make()
    {
        var gate = Scene.Instantiate<Gate>();
        gate.Age = Shots;
        gate.Shots = Bump(1);
        AddChild(gate);
        gate.Age += Bump(2); // expect: PCS0906
    }

    [Simulate]
    void Ask()
    {
        AddChild(Scene.Instantiate<Gate>(), Bump(1) > 0);
        AddSibling(Scene.Instantiate<Gate>(), Bump(2) > 0);
    }

    PackedScene Which(int n) => Bump(n) % 2 == 1 ? Scene : null;

    // The scene is worked out in its own line, before what the node goes under, and one that may be none is asked for
    [Simulate]
    void Order()
    {
        var gate = Which(1).Instantiate<Gate>();
        gate.Age = Bump(2);
        Near(3).AddChild(gate, Bump(4) > 0);
        var last = Scene.Instantiate<Gate>();
        AddChild(last, Which(5) == null);
        if (Which(6) is null) Age = 1;
    }

    Gate Near(int n)
    {
        Bump(n);
        return this;
    }

    [Simulate]
    void Look()
    {
        var query = new PhysicsShapeQueryParameters3D();
        query.Shape = new SphereShape3D { Radius = Bump(1) };
        query.Motion = Vector3.Right * Bump(2);
        query.CollisionMask = (uint)Bump(3);
        var near = GetWorld3D().DirectSpaceState.IntersectShape(query, Bump(4));
        Age = near.Count;
    }

    [Simulate]
    void Aim()
    {
        var query = PhysicsRayQueryParameters3D.Create(GlobalPosition * Bump(1), Vector3.Down * Bump(2), (uint)Bump(3));
        var hit = GetWorld3D().DirectSpaceState.IntersectRay(query);
        if (hit.Count > 0)
            Age = Bump(4);
    }

    [Simulate]
    void Push()
    {
        ApplyCentralImpulse(Vector3.Up * Bump(1));
        LinearVelocity = new Vector3(Bump(2), Bump(3), 0);
        GlobalPosition = new Vector3(Bump(4), Bump(5), Bump(6));
    }

    Gate Pick(int n)
    {
        Bump(n);
        return this;
    }

    // ...and in what a node or a value of the engine's is asked, however often and in whatever order Purr's names it
    [Simulate]
    void Turn()
    {
        Way = Pick(1).GlobalPosition.DirectionTo(Vector3.Up * Bump(2));
        if (Age > 1 && Pick(1).GlobalPosition.DirectionTo(Vector3.Up * Bump(2)).Y > 0)
            Age = 1;
        if (Age > 1 && new Rect2(Vector2.Up * Bump(1), Vector2.One * Bump(2)).Size.X > 0)
            Age = 2;
        Pick(1).GlobalRotation = Vector3.Up * Bump(2);
        Facing = new Quaternion(Basis.LookingAt(Vector3.Up * Bump(1), Vector3.Right * Bump(2), Bump(3) > 2));
        Facing = new Quaternion(Basis.LookingAt(Vector3.Forward, useModelFront: true));
    }
}
