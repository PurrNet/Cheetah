// Lines whose Purr has to say more than the C# does to give the same answer: the places a list moves on from, named
// arguments out of their order, what a `checked` was holding together, an element handed out by reference. That each
// gives .NET's answer is tests/same_answers/cases/csharp's to say; here is what is written, and Unity's own.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

public enum Phase { Wait, Play, End }

public class Answers : SimulatedIdentity
{
    public Vector3 at;
    public Phase phase;
    public int hp;
    public int? best;
    public int[] row = new int[4];
    public List<List<int>> rows = new List<List<int>>();
    public Answers me;

    int Next() => ++hp;
    static void Add(ref int to, int by) { to += by; }
    static bool Find(int n, out int found) { found = n * 2; return n > 0; }

    [Simulate]
    void Named()
    {
        at = new Vector3(z: 3f, x: 1f, y: 2f);
        at = Vector3.Lerp(t: 0.5f, a: at, b: Vector3.zero);
        at.x = Mathf.Clamp(max: 5f, min: 1f, value: at.x);
        at.y = Mathf.MoveTowards(target: 1f, maxDelta: 0.1f, current: at.y);
        at = Vector3.Lerp(t: Mathf.Clamp(max: 1f, min: 0f, value: at.x), b: new Vector3(z: 3f, x: Mathf.Max(b: 2f, a: 1f), y: 2f), a: at);
    }

    [Simulate]
    void Together()
    {
        hp = checked(hp + 1) * 2 - unchecked(hp - (hp - 1));
        bool ready = phase is Phase.Play or Phase.End && hp > 2;
        if (ready && !(best is int kept)) best = hp;
        phase++;
        phase = phase + 1;
        hp += phase - Phase.Wait;
        Debug.Log($"{best} {phase}");
    }

    [Simulate]
    void Places()
    {
        int i = 0;
        var first = rows[i];
        i++;
        first.Add(i);
        row[Next()] = row[Next()] = Next();
        Add(ref row[i], 5);
        if (Find(i, out row[Next()])) i = 2;
        for (int n = 3; n-- > 0;) hp += n;
        var local = new[] { 1, 2, 3 };
        foreach (var n in local) { hp += n; local[2] = 9; }
    }

    // `me` may be this one: `hp` after it is the component's, not a copy of it
    [Simulate]
    void Itself()
    {
        me.hp -= 1; // expect: PCS0906 PCS0938
        if (hp <= 0) phase = Phase.End;
    }
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Answers());
}
