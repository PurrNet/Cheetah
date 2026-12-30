using PurrNet.Cheetah;

// At the top of its scene, with nothing above it to come out from under
public class Gong : SimulatedIdentity
{
    public int rung;

    void Start() => DontDestroyOnLoad(this);

    [Simulate] void Tick() => rung++;
}
