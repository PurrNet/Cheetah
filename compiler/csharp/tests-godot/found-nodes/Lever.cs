using Godot;
using PurrNet.Cheetah;

// Nodes of the same scene by their paths from the code's own, and of the opened scene from its root
public partial class Lever : SimulatedIdentity
{
    Door door;
    Node3D spot;
    Lock bolt;
    public int N;
    public Door Last;

    public override void _Ready()
    {
        door = GetNode<Door>("../Door");
        spot = GetNode<Node3D>("%Spot");
        bolt = GetNodeOrNull<Lock>("../Door/Lock");
    }

    [Simulate]
    void Pull()
    {
        N++;
        door.Toggle(); // expect: PCS0938
        GetNode<Door>("../Door").Toggle();
        Last = GetNode<Door>("../Door");
        GetParent().GetNode<Door>("Door").Open = true;
        if (bolt != null)
            bolt.Keys--;
        Position = spot.GlobalPosition; // expect: PCS0938
        var ghost = GetNodeOrNull<Node3D>("../Ghost");
        if (ghost == null)
            N++;
        ((Door)GetNode("../Door")).Toggle();
        (GetNode("../Door") as Door).Toggle();
    }
}
