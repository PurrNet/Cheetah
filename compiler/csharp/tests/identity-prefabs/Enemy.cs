using PurrNet.Cheetah;

// Written in parts (`partial`), which keeps its messages under Unity's names (the fix writes one method's head): what
// PCS0912 says is of `Awake` and `OnEnable` by those names, and a handler of `EarlySpawned` or `Enabled` under a name of
// its own is said nothing (../identity-made-calls)
public partial class Enemy : SimulatedIdentity
{
    public int health = 10;
    public float speed = 2;
    public Enemy leader;
    public int woke, seen, marked;

    // Unity runs these inside Instantiate, before the maker's next line. Here the object is made with what the
    // maker's next lines set (Spawner.cs sets health, speed and leader of what it makes), and they run as the tick
    // ends: a read is of the maker's value, and a value set whole is kept over the maker's
    [On<Events.EarlySpawned>]
    void Awake()
    {
        woke = this.health; // expect: PCS0912
        woke += health;     // ...once for a field in a method
        speed = 3; // expect: PCS0912
        seen = woke;        // No maker sets these
        seen += marked;     // ...and this one is set after a Spawn of components, which Unity has no order for
    }

    [On<Events.Enabled>]
    void OnEnable()
    {
        var first = leader; // expect: PCS0912
        // Another object's field is that object's
        if (first != null) seen = first.health;
    }

    // Start runs after the maker's lines in Unity too
    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        seen += health;
        speed = 4;
    }
}
