using PurrNet.Cheetah;

public partial class Ringer : SimulatedIdentity
{
    public Siren siren;

    [Simulate]
    void Update()
    {
        siren.onAlarm.Invoke(); // expect: PCS0936
    }
}
