using PurrNet.Cheetah;
using UnityEngine;

// Two simulated classes with constants of one name, as C# allows: each is `Class_Name` in Purr, as an identity's
// method is, and a read of one names its class's. A static class's constants keep their names (its members share
// the namespace).
public sealed class ArenaPlayer : SimulatedIdentity
{
    public const float Radius = .48f;
    private const float Speed = 6f;
    static readonly int Lives = 3;
    public float moved, reach;
    public int lives;

    [Simulate]
    void Move()
    {
        moved += Speed * Match.deltaTime;
        reach = Radius + ArenaProjectile.Radius;
        lives = Lives;
    }
}
