using Godot;
using PurrNet.Cheetah;

// The other ways to write a direction turned as a node is: its Basis, GlobalBasis and GlobalTransform.Basis, on a body
// and on other nodes, and the gravity read by a helper
public partial class Turns : SimulatedCharacterBody3D
{
    [Export] public Mark Other;
    [Export] public Template3D Hero;
    public Vector3 Own, World, Whole, Theirs, TheirWorld, Heros;

    [Simulate]
    void Step()
    {
        Own = Basis * Vector3.Forward;
        World = GlobalBasis * Vector3.Forward;
        Whole = GlobalTransform.Basis * new Vector3(0, 0, -1);
        if (Other != null)
        {
            Theirs = Other.Transform.Basis * Vector3.Right;
            TheirWorld = Other.GlobalBasis * Vector3.Right;
        }
        if (Hero != null) Heros = Hero.Transform.Basis * Vector3.Right;
        Fall();
        MoveAndSlide();
    }

    void Fall() => Velocity += this.GetGravity() * Match.DeltaTime;
}
