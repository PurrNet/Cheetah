using PurrNet.Cheetah;
using UnityEngine;

// An identity whose code reaches `transform`: its methods run for entities that have a Transform, so whatever makes
// an entity a Glider sees that it has one.
public class Glider : SimulatedIdentity
{
    public float lift;

    // system Glider_Rise(mut Transform transform, Glider glider, Time time)
    [Simulate]
    void Rise() => transform.localPosition += Vector3.up * lift * Match.deltaTime;

    // Its own entity has a Transform (its own code needs one), so a Tower, whose code reaches `transform` too, is
    // added with no question: this.Add(Tower)
    [Simulate]
    void Land()
    {
        if (lift < 0) AddComponent<Tower>();
    }
}
