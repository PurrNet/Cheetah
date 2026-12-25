using PurrNet.Cheetah;
using UnityEngine;

public sealed class Owl : SimulatedIdentity
{
    public float height;

    [Simulate]
    static void Tick(Owl owl) => owl.height -= 1f;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Owl { height = 5f });
}
