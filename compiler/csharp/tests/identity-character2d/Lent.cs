// A character that hands itself to the Coach as the match starts, as a scene made in code does (a baked one has the
// references its Inspector was given).

using PurrNet.Cheetah;

public class Lent : SimulatedIdentity
{
    public Coach to;

    [On<Events.EarlySpawned>]
    void Hand()
    {
        if (to != null)
            to.runner = GetComponent<PurrCharacterController2D>();
    }
}
