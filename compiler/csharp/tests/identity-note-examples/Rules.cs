using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public static class Rules                         // code that belongs to no one object: the static spelling
{
    // system (query (Transform transform, with Fighter) rivals, Arena arena): once a tick, its loop's steps on the threads
    [Simulate]
    static void Ring([With<Fighter>] Query<Placed> rivals, in Arena arena)
    {
        foreach (var r in rivals.Parallel())
        {
            if (Vector3.Distance(r.transform.localPosition, arena.center) < arena.radius) continue;
            r.entity.Send(new Hit { damage = 1 });
        }
    }
}
