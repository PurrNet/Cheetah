using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public struct RaceResult { public PlayerID winner; public int score; }
public struct Runner { public Racer racer; }
public struct Podium { public List<Runner> runners; }
public struct Sheet : ISingleton { [MatchResult] public RaceResult result; } // The match's one
[Local] public struct Screen : ISingleton { [MatchResult] public RaceResult shown; } // expect: PCS0612

public class Racer : SimulatedIdentity
{
    [MatchResult] static RaceResult result; // expect: PCS0612
    [MatchResult] RaceResult mine; // expect: PCS0612
    [MatchResult] static int score; // expect: PCS0612
    [MatchResult] static readonly RaceResult Fixed; // expect: PCS0612
    [MatchResult] static RaceResult Worked => result; // expect: PCS0612
    [MatchResult, Local] static RaceResult here; // expect: PCS0612
    [MatchResult] static Podium podium; // expect: PCS0612

    public int total;

    [Simulate]
    void Run() => total = result.score + mine.score + here.score;
}

public class Menu : MonoBehaviour
{
    [MatchResult] static RaceResult last; // expect: PCS0612
}
