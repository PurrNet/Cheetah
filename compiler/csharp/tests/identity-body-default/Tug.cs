using PurrNet.Cheetah;

public struct Main : IScene { }

public class Tug : SimulatedIdentity
{
    public float weight;
    [Simulate]
    void Find()
    {
        PurrRigidbody ahead = default;
        foreach (var t in FindAll<Tug>())
            ahead = t.GetComponent<PurrRigidbody>();
        if (ahead != null) weight = ahead.mass;
    }
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Tug());
}
