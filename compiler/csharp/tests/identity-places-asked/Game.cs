// A write of `transform.position`, and what it is told. Writing the place in the world costs a method its threads only
// where an entity it runs for can be under a parent whose place the same method writes, which the whole game decides
// and purrc knows. So the hint PCS0900 is held to purrc's schedule (threads.expected): said where the schedule's own
// reason for the method is that write (Link, Turret), not where the method runs across threads (Hull), and not where
// the method is on one thread for something else it does (Drifter).

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Places asked", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var top = Spawn(new Link { push = new Vector3(1, 0, 0) });
        Spawn(new Link { above = top.GetComponent<Link>(), push = new Vector3(0, 1, 0) });
        var hull = Spawn(new Hull { speed = new Vector3(0, 0, 2) });
        Spawn(new Turret { hull = hull.GetComponent<Hull>(), aim = new Vector3(0, 0.1f, 0) });
        var first = Spawn(new Drifter { step = new Vector3(1, 0, 0) });
        Spawn(new Drifter { next = first.GetComponent<Drifter>(), step = new Vector3(0, 0, 1) });
    }
}
