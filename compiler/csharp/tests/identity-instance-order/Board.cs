using PurrNet.Cheetah;

// The simulation's own singleton, kept in an [On<T>] method of `EarlySpawned` (Unity's `Awake`): every `Spawned` of the
// entities made with it finds it, a member made before it as one made after it, as every `Start` in Unity comes after
// every `Awake` of the objects made together.
public class Board : SimulatedIdentity
{
    public static Board Instance;

    public int members;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        Instance = this;
    }

    public void Join() => members += 1;
}
