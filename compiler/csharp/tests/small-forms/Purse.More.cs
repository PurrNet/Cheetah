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

    // How a view shows one between two ticks, which no line of the game names
    public Purse Interpolate(Purse from, Purse to, float t) => t < 0.5f ? from : to;
}

public partial class Sack
{
    public int shaken;

    void Shake() => shaken += 1;
}
