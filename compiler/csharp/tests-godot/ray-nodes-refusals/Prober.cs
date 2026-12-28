using Godot;
using PurrNet.Cheetah;

public partial class Prober : SimulatedStaticBody3D
{
    [Export] public RayCast3D Ground;
    [Export] public RayCast3D Shown;
    [Export] public Prober Other;
    public bool Met;
    public string Which = "Ground";

    [Simulate]
    void Look()
    {
        Met = Ground.IsColliding();
        Ground.AddException(this); // expect: PGC0013
        Ground.HitBackFaces = true; // expect: PGC0013
        Met = Ground.HitBackFaces; // expect: PGC0013
        Met = Ground.GetColliderShape() == 0; // expect: PGC0013
        Ground.SetCollisionMaskValue(2, true); // expect: PGC0013
        Ground.CollisionMask += 1; // expect: PGC0013
        Ground.Enabled |= Met; // expect: PGC0013
        Ground.CollideWithAreas = Ground.CollideWithBodies = true; // expect: PGC0013
        GetNode<RayCast3D>(Which).Enabled = true; // expect: PGC0013
        Other.GetNode<RayCast3D>("Ground").Enabled = true; // expect: PGC0013
    }

    public override void _Process(double delta)
    {
        Ground.Enabled = Met; // expect: PCS0506
        Visible = Ground.IsColliding(); // expect: PGC0010
        Visible = GetNode<RayCast3D>("Shown").IsColliding() && Shown.IsColliding();
    }
}
