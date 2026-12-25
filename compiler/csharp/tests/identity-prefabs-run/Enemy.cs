using PurrNet.Cheetah;

public class Enemy : SimulatedIdentity
{
    public int health = 10;
    public int rank;
    public Enemy leader;
    public int woke, started, tier;

    // The object is made with what the lines right after its Instantiate set, and is spawned as the tick ends: its
    // EarlySpawned handler reads the rank its maker gave it (Unity's Awake, run inside Instantiate, read the
    // prefab's 0, which PCS0912 says of a message under Unity's name)
    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        woke = rank + 1;
        // ...and what it sets is set over the maker's (the Spawner gives one enemy a tier of 7)
        tier = 1;
    }

    // The Spawned handler reads it too
    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        started = rank + 1;
    }
}
