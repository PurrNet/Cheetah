using PurrNet.Cheetah;

// Properties that read the match's static: each is a function handed the static's singleton, as a method is
public class Stall : SimulatedIdentity
{
    public int price = 7;
    public int sold;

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
