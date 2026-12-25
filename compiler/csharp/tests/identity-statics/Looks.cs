using PurrNet.Cheetah;

// Reads the three statics that Unity's messages set (Hub, Lead, Camp), from the simulation
public class Looks : SimulatedIdentity
{
    public int hub;
    public int lead;
    public int camp;

    [Simulate]
    void Look()
    {
        hub = Hub.Instance != null ? Hub.Instance.mark : -1;
        lead = Lead.Current.mark; // expect: PCS0938
        camp = Camp.Home.mark; // expect: PCS0938
    }
}
