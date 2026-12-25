using PurrNet.Cheetah;

// Listens to another object's UnityEvents through a field, as GameManager does
public class Keeper : SimulatedIdentity
{
    public static int order;
    public Health watched;
    public int last = -1, counted, bonusTotal, changed;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        watched.onHit.AddListener(Hit); // expect: PCS0938
        watched.onHit.AddListener(Hit);
        watched.onHit.AddListener(Count);
        int bonus = 7;
        watched.onHit.AddListener(left => bonusTotal += bonus);
        // Unity's RemoveListener takes off every place the method has: both of Hit's go
        watched.onHit.RemoveListener(Hit);
        watched.onHit.AddListener(Hit);
        watched.onChanged.AddListener(Changed);
        watched.onDeath.AddListener(GameOver);
        watched.onDeath.AddListener(() => order = order * 10 + 3);
    }

    void Hit(int left)
    {
        last = left;
        order = order * 10 + 2;
    }

    void Count(int left)
    {
        counted += 1;
        order = order * 10 + 4;
    }

    void Changed(int now, int most)
    {
        changed = changed * 100 + now * 10 + most;
    }

    void GameOver()
    {
        order = order * 10 + 5;
        watched.onHit.RemoveAllListeners(); // expect: PCS0938
    }
}
