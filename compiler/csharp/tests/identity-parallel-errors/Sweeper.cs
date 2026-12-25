// `.Parallel()` is a demand: the loop runs its rows on threads, or the code is refused with the reason. The loops
// lower as they are written, and it is Purr's compiler that knows what a loop on threads may do: purrc.expected has
// what it says, at the C# line each is for.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Parallel errors", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Sweeper : SimulatedIdentity
{
    public int swept;

    [On<Events.EarlySpawned>, With<Main>]
    void Setup(Events.EarlySpawned spawned) => Spawn(new Enemy());

    // A step may not destroy an entity: two steps could reach the same one
    [Simulate]
    void Sweep()
    {
        foreach (var enemy in FindAll<Enemy>().Parallel())
        {
            if (enemy.health <= 0) Destroy(enemy.gameObject);
        }
    }

    // A step may not change what every step shares
    [Simulate]
    void Count()
    {
        foreach (var enemy in FindAll<Enemy>().Parallel()) swept += enemy.health;
    }
}
