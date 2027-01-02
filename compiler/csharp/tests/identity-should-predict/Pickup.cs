using PurrNet;
using PurrNet.Cheetah;

public abstract class Pickup : SimulatedIdentity
{
    public PlayerID by;

    [ShouldPredict]
    protected abstract bool Wanted(PlayerID player);
}
