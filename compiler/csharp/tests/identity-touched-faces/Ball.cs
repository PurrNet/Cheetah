using PurrNet.Cheetah;
using UnityEngine;

// Each of the physics' events via [On<Events.*>], in Unity's words
public class Ball : SimulatedIdentity
{
    public int touches, parts, hits;
    public float fastest;
    public GameObject lastOther;

    [On<Events.Touched>]
    public void OnTouched(Events.Touched t)
    {
        if (t.trigger) return;
        touches += 1;
        lastOther = t.other;
    }

    [On<Events.Parted>]
    public void OnParted() => parts += 1;

    [On<Events.Hit>]
    public void OnHit(Events.Hit h)
    {
        hits += 1;
        if (h.speed > fastest) fastest = h.speed;
    }
}
