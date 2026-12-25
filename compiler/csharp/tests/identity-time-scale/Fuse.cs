// `Destroy(gameObject, seconds)` under the match's scale: the object goes once the match's scaled time has passed, so
// a pause holds it, as Unity's own does.

using PurrNet.Cheetah;
using UnityEngine;

public class Fuse : SimulatedIdentity
{
    public int age;

    [Simulate]
    void Update()
    {
        age += 1;
        if (age == 1) Destroy(gameObject, 0.1f);
    }
}
