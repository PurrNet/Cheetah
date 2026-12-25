using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Body : SimulatedIdentity
{
    public Vector2 velocity;
    [Default(20f)] public float radius;

    // system (mut Transform transform, Body body, Time time)
    [Simulate]
    void Move() => transform.localPosition += (Vector3)(velocity * Match.dt);
}
