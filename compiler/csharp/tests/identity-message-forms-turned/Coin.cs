using PurrNet.Cheetah;
using UnityEngine;

// The game turns objects off: a Coin turns itself off once it is old, and a Clock may share its object
public class Coin : SimulatedIdentity
{
    public int value;
    public float age;

    // Unity starts an object as it is first on, and `Start`'s form waits for that too: said
    [On<Events.Spawned>]
    void Start() { value = 5; } // expect: PCS0584

    // A tick runs while the object is on under either name
    [Simulate]
    void Update() // expect: PCS0584
    {
        age += Match.deltaTime;
        if (age > 3)
            gameObject.SetActive(false);
    }
}
