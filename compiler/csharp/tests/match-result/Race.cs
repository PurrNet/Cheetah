using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

public enum Medal { None, Bronze, Silver, Gold }

public struct Placement
{
    public PlayerID player;
    public Medal medal;
    public float seconds;
}

public struct RaceResult
{
    public PlayerID winner;
    public List<Placement> placements;
    public Dictionary<PlayerID, int> laps;
    public Vector3 finish;
}

// What the match came to: one static of a struct, set and changed in any tick
public class Race : SimulatedIdentity
{
    [MatchResult] static RaceResult result;
    public static RaceResult Result => result;
    static int finished;

    public int laps = 3;
    public int lap;

    [Simulate]
    void Run()
    {
        if (owner == default) return;
        lap++;
        result.laps[owner] = lap; // expect: PCS0931
        if (lap < laps) return;
        if (finished == 0) result.winner = owner;
        finished++;
        result.placements.Add(new Placement { player = owner, medal = finished == 1 ? Medal.Gold : Medal.Silver, seconds = Match.time });
        result.finish = transform.position;
        if (finished == 2) Match.Finish();
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Race());
}

// Plain C# reads it as it reads any static of the match
public class Board : MonoBehaviour
{
    public Medal medal;
    void Update() => medal = Race.Result.placements.Count > 0 ? Race.Result.placements[0].medal : Medal.None;
}
