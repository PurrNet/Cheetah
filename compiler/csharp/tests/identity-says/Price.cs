using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Price
{
    public int coins;
    public override string ToString() => coins + " gold";
}

// Its text asks the match for the tick
public struct Since
{
    public int tick;
    public override string ToString() => $"{Match.tick - tick} ticks ago";
}

// What a list of the game's own data says
public class Ware
{
    public Price price;
    public int left;
    public override string ToString() => left == 0 ? "sold out" : $"{left} for {price} each";
}

// ...and an array of a length that's known
public struct Lanes
{
    [Length(3)] public int[] at;
    public override string ToString() => string.Join("-", at);
}

// What it keeps for good, written out
public struct Grade
{
    static readonly int[] Steps = { 10, 50, 90 };
    static readonly string Unit = " points";
    public int points;

    public override string ToString()
    {
        int at = 0;
        while (at < Steps.Length && points >= Steps[at])
            at++;
        return $"{points}{Unit}, grade {at}";
    }
}

// A static class's property makes text of one: the code that reads that has what this asks for
public struct Kept
{
    public int coins;
    public override string ToString() => $"{Safe.Words[coins]} coins";   // expect: PCS0918
}

public static class Safe
{
    public static readonly Dictionary<int, string> Words = new Dictionary<int, string> { { 3, "three" } };
    static Kept Held => new Kept { coins = 3 };
    public static string Said => $"{Held}";
}

// Only a HUD and a line that shows it make text of one, in words the simulation hasn't
public struct Clock
{
    public float seconds;
    public override string ToString() => TimeSpan.FromSeconds(seconds).ToString(@"m\:ss");
}

// Says so only where the code calls it: as text it has the fields, since this one isn't an override
public struct Tag
{
    public int number;
    public new string ToString() => "#" + number;
}

// Nothing makes text of one
public struct Quiet
{
    public int noise;
    public override string ToString() => GetType().Name + noise.ToString("E2");
}
