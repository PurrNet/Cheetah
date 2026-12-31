using System;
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
