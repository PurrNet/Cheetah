using PurrNet.Cheetah;

public class Egg : SimulatedIdentity
{
    public float room;

    [Simulate]
    void Look()
    {
        room = -1;
        if (TryGetComponent(out Nest nest)) // expect: PCS0901
            room = nest.Room;
    }
}
