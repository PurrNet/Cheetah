using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Chaser : SimulatedIdentity
{
    public Body target;
    public float speed;

    // system (mut Transform transform, Chaser chaser, Time time, World world): across threads, reading the tick's start
    [Simulate]
    void Chase()
    {
        var seen = target.Previous();
        if (seen == null) return;
        var to = seen.transform.localPosition - transform.localPosition;
        transform.localPosition += to.normalized * speed * Match.dt;
    }
}
