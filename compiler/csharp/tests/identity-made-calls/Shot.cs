using PurrNet.Cheetah;

public class Shot : SimulatedIdentity
{
    Launcher from;
    public int power;
    public bool seeking;
    public int awoke, started, flown;

    public void Seek(Launcher by, int strength)
    {
        from = by;
        power = strength;
        seeking = true;
    }

    // Spawned as the tick ends, after Seek: it reads Seek's power (Unity's Awake, inside Instantiate, read the
    // prefab's, which PCS0912 says of a message under Unity's name)
    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        awoke = power;
    }

    // After the maker's lines too: Seek's power
    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        started = power * 10;
    }

    [Simulate]
    void Fly()
    {
        flown++;
        if (flown == 2 && from != null)
            from.hits += power;
    }
}
