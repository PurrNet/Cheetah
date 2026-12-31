using PurrNet.Cheetah;

public class Works : SimulatedIdentity
{
    Plant plant = new Plant();

    [Simulate]
    void Step() { plant.Run(); }
}
