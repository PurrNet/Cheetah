using PurrNet.Cheetah;

// Properties that read the match's static: each is a function handed the static's singleton, as a method is
public class Stall : SimulatedIdentity
{
    public int price = 7;
    public int sold;
    public float share, picked, none, half;
    public long cents;

    [Simulate]
    void Share()
    {
        share = Bank.Funds / 2 + Bank.Code / 2 + Bank.Either / 2;
        cents = Bank.Cents;
        picked = Bank.Picked;
        none = Bank.None + Bank.Zero;
        var left = Bank.Funds;
        left = 0.5f;
        half = left;
    }

    public bool CanPay => Bank.Money >= price;
    public int Spare => Bank.Money - price * 2;

    [Simulate]
    void Sell()
    {
        if (CanPay)
        {
            Bank.Money -= price; // expect: PCS0931
            sold++;
        }
    }
}
