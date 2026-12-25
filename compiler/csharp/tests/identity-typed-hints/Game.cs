// What a read through a reference is told where the method changes the same component of its own entity, and which
// reference it is. Whose the read is decides whether the method keeps its threads (threads.expected), and the hints
// are held to that (hints.expected):
//   - a GameObject's or a Transform's field says nothing of the entity it holds, so the read is any entity's: the
//     method is on one thread (PCS0902), and typing the field as the class it holds would free it (PCS0911: Tower,
//     Turret, and a parameter in Mortar);
//   - a field typed by a class the method's own entities can't have reads none of them: across threads, and no hint
//     (Typed);
//   - a field typed by a class one of the method's own entities has too is one thread again, which only the whole
//     game shows: PCS0902 is said where the schedule says so (Brute, which is spawned with an Enemy), and its own
//     class is the plainest such case (Enemy.Envy).

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Typed hints", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var enemy = Spawn(new Enemy(), new Health()).GetComponent<Enemy>();
        Spawn(new Tower { target = enemy.gameObject }, new Health());
        Spawn(new Turret { target = enemy.transform }, new Health());
        Spawn(new Mortar { target = enemy.transform }, new Health());
        Spawn(new Typed { target = enemy }, new Health());
        Spawn(new Brute { target = enemy }, new Enemy { rival = enemy }, new Health());
    }
}
