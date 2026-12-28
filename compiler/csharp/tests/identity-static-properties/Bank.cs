using PurrNet.Cheetah;

// The coins of the match: a static the simulation's code uses, which it keeps, one value for the match
public class Bank : SimulatedIdentity
{
    public static int Money = 20;
    // Declared with another type than their code has
    public static float Funds => Money;
    public static long Cents => Money * 100;
    public static byte Coins = 3;
    public static char Mark = '!';
    public static float Code => Mark;
    public static float Either => Money > 5 ? Coins : Mark;
    public static float Picked => Money switch { 0 => Coins, _ => Mark };
    public static int Nothing => default;
    public static float None => Nothing;
    public static float Zero => default(int);

    [Simulate]
    void Earn()
    {
        Money += 1; // expect: PCS0931
    }
}
