using PurrNet.Cheetah;
using UnityEngine;

// A mark in a list of its own, above others: the tick's goes with its line, the lists under it kept; a handler's
// lists are kept as they are (an [On<T>, Local] message loses its marks instead: LocalMoments.cs)
public class FormsListed : SimulatedIdentity
{
    public float age;

    [Simulate]
    [Without<Owner>]
    [Before(nameof(Ready))]
    void OnTick()
    {
        age += Match.deltaTime;
    }

    [On<Events.Destroyed>]
    [With<Owner>]
    void OnDestroyed() { age = 0; }

    [Simulate]
    public void Ready() { age = 0; }
}
