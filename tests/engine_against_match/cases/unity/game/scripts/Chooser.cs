using PurrNet.Cheetah;
using UnityEngine;

// Makes one of two prefabs, chosen by ?:
public class Chooser : SimulatedIdentity
{
    public Life first, second;
    public int ticks;
    public Vector3 at;
    Life made;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 5) made = ticks > 3 ? Instantiate(first, new Vector3(1, 2, 3), Quaternion.identity) : Instantiate(second, transform);
        if (made != null) at = made.transform.position;
    }
}
