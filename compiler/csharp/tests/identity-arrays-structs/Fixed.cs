// Arrays in a game that has no class of data of its own: structs in a fixed field, in a fixed local and in an
// array with no length said. An array's element is the element itself in C#, of any of the three, so a struct's own
// method and its text are the element taken out, changed and put back; its number is changed where it is.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "ArraysStructs", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Mark
{
    public int n;
    public string label;

    public void Bump()
    {
        n++;
    }
}

public class Fixed : SimulatedIdentity
{
    [Length(2)] public Mark[] marks;
    public Mark[] more = new Mark[2];
    public int total;

    [Simulate] public void OnTick()
    {
        marks[0].Bump();
        marks[1].label = "x";
        marks[1].n += 2;
        more[0].Bump();
        more[1].label = "y";
        Mark[] two = { new Mark(), new Mark() };
        two[0].Bump();
        two[1].label = "z";
        total += two[0].n + marks[0].n + more[0].n;
        foreach (Mark mark in marks)
            total += mark.n;
    }
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Fixed());
    }
}
