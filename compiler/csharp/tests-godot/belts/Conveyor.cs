// A belt's speeds, its own and another's, read and set in simulated code: ConstantLinearVelocity and ConstantAngularVelocity
using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

public partial class Conveyor : SimulatedStaticBody3D
{
    [Export] public Conveyor Next;
    [Export] public StaticBody3D Ground;
    [Export] public AnimatableBody3D Lift;
    public bool On;
    public float Fastest;

    [Simulate]
    void Step()
    {
        if (Next == null || Ground == null || Lift == null) // expect: PCS0902
            return;
        ConstantLinearVelocity = On ? new Vector3(2, 0, 0) : Vector3.Zero;
        this.ConstantLinearVelocity *= 0.5f;
        ConstantAngularVelocity = new Vector3(ConstantAngularVelocity.X, 1, 0);
        Fastest = Mathf.Max(Fastest, ConstantLinearVelocity.Length());
        SetDeferred(PropertyName.ConstantAngularVelocity, Vector3.Zero);
        Next.ConstantLinearVelocity += Next.ConstantLinearVelocity * 0.1f;
        Next.ConstantLinearVelocity = ConstantLinearVelocity;
        if (Ground.ConstantLinearVelocity.X > 5f)
            Ground.ConstantLinearVelocity = -Lift.ConstantAngularVelocity;
        Lift.SetDeferred("constant_angular_velocity", Vector3.Up);
        foreach (var one in FindAll<Conveyor>())
            if (one.ConstantLinearVelocity.X > 5f)
                one.ConstantLinearVelocity = Vector3.Zero;
    }

    // One that is in no scene
    [Simulate]
    void Another()
    {
        if (On)
            Match.Spawn(new Conveyor());
    }

    [Simulate]
    void Stop(Conveyor belt) => belt.ConstantLinearVelocity = Vector3.Zero;
}
