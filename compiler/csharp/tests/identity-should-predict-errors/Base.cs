using PurrNet;
using PurrNet.Cheetah;

public class Base : SimulatedIdentity
{
    public PlayerID target;
    protected virtual bool Unmarked(PlayerID player) => false;
    [ShouldPredict] protected virtual bool Marked(PlayerID player) => false;
}
