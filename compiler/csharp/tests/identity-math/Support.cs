// The scene and what is spawned: three marks, a scout that searches them, a follower that eases toward a target, and
// a turret that reads and sets a rotation's angles.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Math", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Mark { at = new Vector3(3, 0, 4), worth = 2 });
        Spawn(new Mark { at = new Vector3(-1, 0, 1), worth = 5 });
        Spawn(new Mark { at = new Vector3(6, 0, -8), worth = 3 });
        Spawn(new Scout());
        Spawn(new Follower());
        Spawn(new Turret());
    }
}
