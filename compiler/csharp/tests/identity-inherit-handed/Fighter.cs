using PurrNet.Cheetah;

public class Fighter : SimulatedIdentity
{
    public int Health = 100;
    public float Armor;

    protected static void Harden(Fighter f, float by) { if (f.Health > 0) f.Armor += by; }
}
