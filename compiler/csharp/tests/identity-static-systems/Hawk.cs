using PurrNet.Cheetah;
using UnityEngine;

// Two simulated classes with static [Simulate] and [On<T>] methods of one name: each is `Class_Name` in Purr, as a
// static method the simulation calls is (identity-static-methods) and an instance method is, so neither is said to
// be declared twice. The identities file lists them with the others, so what reads the
// schedule names each by its C# (`Hawk.Tick`).
public sealed class Hawk : SimulatedIdentity
{
    public float height;

    [Simulate]
    static void Tick(Hawk hawk) => hawk.height += 2f;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Hawk { height = 10f });
}
