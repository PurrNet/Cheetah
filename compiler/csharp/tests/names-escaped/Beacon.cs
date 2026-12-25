using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Beacon());
        Spawn(new Switch());
    }
}

// What other files say of these members, in names written with escapes (Escaped.cs): a file is searched by the words
// it has, and an escaped name is the word the compiler reads (Lowerer.Words.cs).
public class Beacon : SimulatedIdentity
{
    public string wantedTag = "Player";
    public GameObject seen;
    public int found, lit;

    [Simulate]
    void Look()
    {
        if (seen != null && seen.CompareTag(wantedTag)) found++;
    }

    public void Light() => lit++;
}
