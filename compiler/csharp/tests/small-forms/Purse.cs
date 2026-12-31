// A struct and a class, each in two files (Purse.More.cs)
public partial struct Purse
{
    public int gold;

    public void Pay(int by)
    {
        gold -= by;
        Count();
    }
}

public partial class Sack
{
    public int weight = 2;

    public void Fill(int by)
    {
        weight += by;
        Shake();
    }
}
