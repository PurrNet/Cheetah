using PurrNet.Cheetah;
using UnityEngine;

public class Seat : SimulatedIdentity
{
    [On<Events.Spawned>] void Begin() => DontDestroyOnLoad(gameObject);
}

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Seat());
}
