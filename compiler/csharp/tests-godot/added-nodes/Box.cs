using PurrNet.Cheetah;

public partial class Box : SimulatedIdentity
{
    public int Hp;
    public int Armor = 4;
    public VisibilityGroup Group;

    public Box Next;

    public int Heal(int by)
    {
        Hp += by;
        return Hp;
    }

    [Simulate]
    void Count()
    {
        Hp++;
    }
}
