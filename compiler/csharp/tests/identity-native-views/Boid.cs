// A [View, Native] of a class is
// lowered as a view of the simulation's: its body a function for one entity, which a parallel loop over the class's
// rows calls, so the objects go at once on the frame's threads, each writing its own [Local] fields. The plain [View]
// is plain C# on the object (the identities' `views`) and reads what the native one wrote (`smoothed`, "both").
using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Flock : ISingleton { public float pull; }

public class Boid : SimulatedIdentity
{
    public Vector3 velocity;
    public Transform model;                                 // a child that only shows
    [Local] public Vector3 smoothed;                        // written by the native view, read by plain C#
    [Local] public float age;

    [Simulate] void Fly() => velocity += new Vector3(0.1f, 0, 0);

    [View, Native]                                          // each Boid, at once
    void Smooth(in Flock flock)
    {
        smoothed = Vector3.Lerp(smoothed, velocity, flock.pull);
        age += Time.deltaTime;
        if (age > 60) Debug.Log(entity);
    }

    [View] void Show() => model.forward = smoothed;         // plain, main thread: after every native view

    void Settle() => age = 0;

    [View, Native]                                          // a method called on each row, at once: its `mut` binding
    static void Calm()
    {
        foreach (var boid in FindAll<Boid>().Parallel())
            if (boid.age > 120) boid.Settle();
    }
}
