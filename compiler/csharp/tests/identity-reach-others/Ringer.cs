using PurrNet.Cheetah;

public class Ringer : SimulatedIdentity
{
    public Bell bell;
    public Echo echo;

    // Links the two (each was made knowing nothing of the other) and rings: Ring(3) rings the bell, which has its echo
    // answer (2), which rings the bell (1), which has the echo answer (0)
    [Simulate]
    void Go()
    {
        if (bell == null)
            return;
        bell.echo = echo;
        bell.Ring(3); // expect: PCS0903 PCS0904
    }
}
