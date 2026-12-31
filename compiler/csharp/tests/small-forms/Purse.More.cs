public partial struct Purse
{
    public int paid;

    public Purse(int gold)
    {
        this.gold = gold;
        paid = 0;
    }

    public int Worth => gold * 10 + paid;
    void Count() => paid += 1;

    // Only calls that C# leaves out ask for these (Pack's Handed)
    public static explicit operator int(Purse purse) => purse.gold;
    public static implicit operator float(Purse purse) => purse.gold / 100f;
    public override string ToString() => $"{gold} gold";

    // How a view shows one between two ticks, which no line of the game names
    public Purse Interpolate(Purse from, Purse to, float t) => t < 0.5f ? from : to;
}

public partial class Sack
{
    public int shaken;

    void Shake() => shaken += 1;
}
