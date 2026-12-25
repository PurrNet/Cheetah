using PurrNet.Cheetah;
using UnityEngine;

// The six of Unity's names marked, in a class whose object turns itself off: each written in its form, `OnEnable`'s
// and `OnDisable`'s the [On<T>] methods of `Enabled` and `Disabled`
public class FormsLife : SimulatedIdentity
{
    public int woken, on, started, off, gone;
    public float age;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() { woken += 1; }

    [On<Events.Enabled>]
    void OnEnabled() { on += 1; }

    [On<Events.Spawned>]
    void OnSpawned() { started += 1; }

    [Simulate]
    void OnTick()
    {
        age += Match.deltaTime;
        if (age > 3)
            gameObject.SetActive(false);
    }

    [On<Events.Disabled>]
    void OnDisabled() { off += 1; }

    [On<Events.Destroyed>]
    void OnDestroyed() { gone += 1; }
}
