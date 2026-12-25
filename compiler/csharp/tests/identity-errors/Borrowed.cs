using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

// What the calls of .NET's own refuse: a `params` where no method is, one whose array the method changes, and forms of
// text's methods the simulation has no words for.
[Serializable]
public struct Handful
{
    public int count;
    public Handful(params int[] of) { count = of.Length; } // expect: PCS0003
}

[Serializable]
public class Cog
{
    public int teeth;
}

public class Borrowed : SimulatedIdentity
{
    public string text = "";
    public int total;
    public Cog mine = new Cog();
    public bool loud;

    static int Twofold(params int[] values)
    {
        for (int i = 0; i < values.Length; i++) values[i] *= 2;
        return values.Length;
    }

    static int Teeth(params Cog[] cogs)
    {
        int n = 0;
        foreach (var c in cogs) n += c.teeth;
        return n;
    }

    [Simulate]
    void Tick()
    {
        mine.teeth++;
        total = Twofold(1, total); // expect: PCS0015
        total += Teeth(mine, new Cog()); // expect: PCS0534
        total += new Handful(1, 2).count; // expect: PCS0109
        if (char.IsDigit(text, 0)) total++; // expect: PCS0200
        if (char.IsPunctuation(text[0])) total++; // expect: PCS0200
        total += (int)System.Math.Round(total * 0.5, 2); // expect: PCS0200
        total += (int)System.Math.Cbrt(total); // expect: PCS0200
        text = string.Join(",", new[] { "a", "b" }, 0, 1); // expect: PCS0200
        total += text.Split(',', 2).Length; // expect: PCS0200
        total += text.Split(',', StringSplitOptions.TrimEntries).Length; // expect: PCS0200
        total += text.Split(new[] { ", ", ";" }, StringSplitOptions.None).Length; // expect: PCS0200
        var how = loud ? StringComparison.Ordinal : StringComparison.OrdinalIgnoreCase; // expect: PCS0200
        if (text.Equals("a", how)) total++; // expect: PCS0200
        text = text[total++..]; // expect: PCS0551
        var cut = Enum.Parse<StringSplitOptions>(text); // expect: PCS0200
        total += Enum.GetName(typeof(StringSplitOptions), 1).Length; // expect: PCS0200
        var asked = typeof(StringSplitOptions); // expect: PCS0137
        if (Enum.IsDefined(asked, 1)) total++; // expect: PCS0200
    }
}
