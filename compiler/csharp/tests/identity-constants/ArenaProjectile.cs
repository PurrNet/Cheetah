using PurrNet.Cheetah;
using UnityEngine;

public sealed class ArenaProjectile : SimulatedIdentity
{
    public const float Radius = .13f;
    private const float Speed = 10f;
    static readonly int Lives = 1;
    public float flown, size;
    public int lives;

    [Simulate]
    void Fly()
    {
        flown += Speed * Match.deltaTime;
        size = Radius * 2 + Rules.Gap;
        lives = Lives;
    }
}
