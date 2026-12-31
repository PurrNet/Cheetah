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
}

public partial class Sack
{
    public int shaken;

    void Shake() => shaken += 1;
}
