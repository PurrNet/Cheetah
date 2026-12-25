// Names the simulation's code can't have: a type, a method or a constant named as something it has built in or with one
// of its words, a name that starts `purr_`. Each is refused where it is declared, in C#'s terms (says.expected has the
// words), before the simulation's compiler would say it of text nobody here wrote. Anything else may be named with a
// word of its own (../escaped-names).

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace system // expect: PCS0038
{
    public struct Rank : IComponent { public int value; }
}

public struct ViewTime : IComponent // expect: PCS0038
{
    public int frames;
}

public struct component : IComponent // expect: PCS0038
{
    public int at;
}

public struct Path : IComponent // expect: PCS0038
{
    public int purr_steps; // expect: PCS0038
    public int café; // expect: PCS0038
    public int length;
    public List<int> marks;
    public Gait gait;
}

public enum Gait
{
    Walk,
    purr_run, // expect: PCS0038
}

public static class Naming
{
    // A static class's members have its name before theirs, so one may be named as anything of Purr's is
    public const int @int = 1;
    public const int indexed = 3;
    public const int épaisseur = 4; // expect: PCS0038

    static int Send(
        int purr_more) // expect: PCS0038
        => purr_more + 1;

    [Simulate]
    static void Follow(ref Path path)
    {
        int purr_sum = path.length; // expect: PCS0038
        foreach (var purr_mark in path.marks) // expect: PCS0038
            purr_sum += purr_mark;
        path.length = Send(purr_sum) + indexed + @int + épaisseur;
    }
}
