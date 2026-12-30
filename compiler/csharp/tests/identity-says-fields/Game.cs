using System;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Texts that have the fields instead", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// Its words need what the simulation hasn't
public struct Clock
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");   // expect: PCS0946
}

// ...which another's own words are made with
public struct Lap
{
    public int number;
    public Clock time;
    public override string ToString() => $"lap {number} in {time}";
}

// ...and which only a HUD asks for
public struct Record
{
    public Late best;
    public string Board() => $"best {best}";
}

public struct Late
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");
}

public struct Struck : IEvent
{
    public int damage;
    public override string ToString() => $"hit for {damage}";   // expect: PCS0946
}

public struct Pad : IInput
{
    public float steer;
    public override string ToString() => $"steers {steer}";   // expect: PCS0946
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Runner());

    [On<Struck>]
    static void Heard(Struck struck) => Debug.Log($"{struck}, {Words(struck)}");

    // What the warning says to write
    static string Words(Struck struck) => $"hit for {struck.damage}";
}
