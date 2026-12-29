using Godot;
using PurrNet.Cheetah;

// Another node's agent, through a reference, a sheep's own and all there are
public partial class Dog : SimulatedIdentity
{
    [Export] public PurrNavigationAgent3D Lead;
    [Export] public Sheep Stray;
    public Vector3 Seen;
    public int Walking;

    [Simulate]
    void Herd()
    {
        if (Lead == null) return;
        Lead.PathDesiredDistance = 2f;
        Lead.TargetPosition = Position;
        if (!Lead.IsNavigationFinished()) Seen = Lead.GetNextPathPosition();
        if (Lead.IsTargetReached() || Lead.DistanceToTarget() < 1f) Seen = Lead.TargetPosition;
        if (Stray != null) Stray.GetComponent<PurrNavigationAgent3D>().TargetPosition = Seen;
        Walking = 0;
        foreach (var sheep in FindAll<Sheep>())
            if (!sheep.GetComponent<PurrNavigationAgent3D>().IsNavigationFinished()) Walking++;
    }
}
