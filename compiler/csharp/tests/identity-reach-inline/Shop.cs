using PurrNet.Cheetah;

public class Shop : SimulatedIdentity
{
    public int stock = 50;

    // Twice the item's number, one less in stock
    public int Buy(int item)
    {
        stock -= 1;
        return item * 2;
    }

    public bool TryBuy(out int amount)
    {
        stock -= 1;
        amount = stock;
        return stock % 3 != 0;
    }
}
