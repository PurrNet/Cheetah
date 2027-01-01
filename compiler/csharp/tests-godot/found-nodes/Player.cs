using Godot;
using PurrNet.Cheetah;

public partial class Player : SimulatedIdentity
{
    public Door Main;
    public Node3D Mark;
    public Door[] Both = new Door[2];

    [On<Events.Spawned>]
    void Came()
    {
        Main = GetTree().CurrentScene.GetNode<Door>("Door");
        Mark = GetTree().CurrentScene.GetNodeOrNull<Node3D>("Spots/Mark_2");
        Both[0] = GetTree().CurrentScene.GetNode("Door") as Door;
    }

    [Simulate]
    void Follow()
    {
        if (Main != null && Main.Open)
            Position = Main.Position;
    }
}
