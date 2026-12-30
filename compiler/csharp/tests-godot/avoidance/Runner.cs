using Godot;
using PurrNet.Cheetah;

// ...and one under it, which does more as it's told
public partial class Runner : Walker
{
    public int Bumps;

    [On<Events.VelocityComputed>]
    protected override void Safe(Events.VelocityComputed e)
    {
        base.Safe(e);
        if (!IsOnWall()) return;
        Bumps++;
        agent.SetVelocityForced(Vector3.Zero);
    }
}
