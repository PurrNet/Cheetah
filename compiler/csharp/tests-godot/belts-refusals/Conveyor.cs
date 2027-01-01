using Godot;
using PurrNet.Cheetah;

public partial class Conveyor : SimulatedAnimatableBody2D
{
    [Export] public Conveyor Next;
    [Export] public StaticBody2D Ground;
    [Local] public StaticBody2D Mine;
    public Vector2 Had;

    [Simulate]
    void Step()
    {
        Had = Ground.ConstantLinearVelocity;
        Next.ConstantLinearVelocity = Had;
        Next.ConstantLinearVelocity = ConstantLinearVelocity = Had; // expect: PCS0515
    }

    [View]
    void Show(Conveyor belt)
    {
        belt.ConstantAngularVelocity = 1f; // expect: PCS0553
        GD.Print(belt.ConstantLinearVelocity);
    }

    public override void _Process(double delta)
    {
        GD.Print(ConstantLinearVelocity); // expect: PGC0010
        GD.Print(Next.ConstantAngularVelocity); // expect: PGC0010
        GD.Print(Ground.ConstantLinearVelocity); // expect: PGC0010
        GD.Print(Mine.ConstantLinearVelocity);
        ConstantLinearVelocity = Vector2.Zero; // expect: PCS0506
        Next.ConstantLinearVelocity = Vector2.Zero; // expect: PCS0506
    }
}
