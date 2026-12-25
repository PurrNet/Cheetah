// Strikes what it holds through the interface on its first two ticks, 2 each time: the Puck's own Kick runs, which
// pushes its own body (4 kilograms: half a meter a second each time, along x).

using PurrNet.Cheetah;

public class Striker : SimulatedIdentity
{
    public IKickable struck;
    public int strikes;

    [Simulate]
    void Strike()
    {
        if (strikes >= 2)
            return;
        strikes += 1;
        struck.Kick(2); // expect: PCS0938
    }
}
