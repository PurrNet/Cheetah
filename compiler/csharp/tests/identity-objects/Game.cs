// A GameObject or a Transform the simulation's code keeps is the entity it is of: a field set in the Inspector
// (`public Transform muzzle;`), a local, a parameter, an element of a list. Each form once.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Objects", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var owner = Spawn(new Health()).GetComponent<Health>();
        var point = Spawn(new Health()).GetComponent<Health>();
        Spawn(new Gun { owner = owner, muzzle = point.transform, spawnPoint = point.gameObject });
    }
}
