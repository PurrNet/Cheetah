using Godot;
using PurrNet.Cheetah;

// Flies straight until it hits something. It damages players and targets, pushes bodies and then disappears.
public partial class Bullet : SimulatedArea3D
{
    [Export] public float Speed = 16f;
    [Export] public float Push = 3f;
    public int Life = 40;
    public Player Shooter;
    public bool Spent;

    [Simulate]
    void Step()
    {
        Position -= Basis.Z * Speed * Match.DeltaTime;
        Life -= 1;
        if (Life <= 0)
            QueueFree();
    }

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (Spent || t.Other == Shooter) return;
        if (t.Other is Player p)
            p.Send(new Damaged { Amount = 1, From = Shooter });
        if (t.Other is Target target)
            target.Send(new Damaged { Amount = 1, From = Shooter });
        if (t.Other is RigidBody3D rb)
            rb.ApplyCentralImpulse(-Basis.Z * Push);
        Spent = true;
        QueueFree();
    }
}
