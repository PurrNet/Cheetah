// A struct and a class, each in two files (Purse.More.cs). C# leaves out the calls of `Changed`, which has no body
public partial struct Purse
{
    public int gold;

    partial void Changed(int from);

    public void Pay(int by)
    {
        int had = gold;
        gold -= by;
        Changed(had);
        Count();
    }

    public void Skip()
    {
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

    public void Jolt() => Shake();
}
