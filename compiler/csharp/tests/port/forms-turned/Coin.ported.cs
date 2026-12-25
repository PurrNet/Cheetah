using PurrNet.Cheetah;
using UnityEngine;

// Worth five once it starts, and switched off once it is old: Unity starts it when it is first on
public class Coin : SimulatedIdentity
{
    public int value;
    public float age;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        value = 5;
    }

    [Simulate]
    void OnTick()
    {
        age += Match.deltaTime;
        if (age > 3)
            gameObject.SetActive(false);
    }
}
