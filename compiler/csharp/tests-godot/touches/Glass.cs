using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

// What the physics says of a touch and of a hit, in the match and on this machine
public partial class Glass : SimulatedRigidBody3D
{
    public float Health = 10;
    public int Touches;
    public float Closing;
    public Vector3 HitFrom;
    [Local] public float Loudest;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Glass());

    [On<Events.Touched>]
    void Touched(Events.Touched t)
    {
        if (t.Trigger) return;
        Touches++;
    }

    [On<Events.Hit>]
    void Struck(Events.Hit h)
    {
        if (h.Other is not Glass) return;
        HitFrom = h.Point + h.Normal;
        if (h.Speed > 4) Health -= h.Speed;
    }

    [On<Events.Hit>, Local]
    void Clink(Events.Hit h)
    {
        Loudest = Mathf.Max(Loudest, h.Speed);
        GD.Print(h.Other.Name, h.Point, h.Normal);
    }

    [On<Events.JointBroke>]
    void Broke(Events.JointBroke j) => Closing = j.Force.Length();
}
