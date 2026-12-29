using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public class Dropped : SimulatedIdentity
{
    public bool lands;
    public Patrol guide; // One in a scene

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Dropped());

    [Simulate]
    void Land()
    {
        lands = Navigation.Nearest(transform.position, out _) && Ground.Under(transform.position);
        if (guide == null)
            return;
        guide.Walk();
        guide.Stand();
        guide.Look();
    }
}
