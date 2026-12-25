using PurrNet.Cheetah;
using UnityEngine;

// Its own tag: given, asked each way C# asks, and changed.
public class Unit : SimulatedIdentity
{
    public int health = 3;
    public int asked;
    public int deadFor;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        tag = "Enemy";
    }

    [Simulate] public void OnTick()
    {
        if (CompareTag("Enemy")) asked++;
        if (health <= 0 && gameObject.CompareTag("Enemy")) Die();
        if (Fallen()) deadFor++;
        if ("Dead" != tag && health > 0) health--;
    }

    // In a method another calls: the tag is given to the entity the caller runs for, which the method is handed
    // (nothing else here needs it)...
    void Die() => gameObject.tag = "Dead";

    // ...and asked of it through the World the caller hands on (nothing else here needs that)
    bool Fallen() => tag == "Dead";
}
