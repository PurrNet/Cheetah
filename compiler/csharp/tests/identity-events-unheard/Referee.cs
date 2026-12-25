using PurrNet.Cheetah;

// Another simulated class takes them off another object's UnityEvent, which simulated code adds nothing to: refused too
public partial class Referee : SimulatedIdentity
{
    public Target watched;

    [Simulate]
    void Update()
    {
        if (watched != null && watched.hp == 0) watched.onHit.RemoveAllListeners(); // expect: PCS0108
    }
}
