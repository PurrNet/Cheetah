using System.Linq;

public partial class Purse
{
    int Total
    {
        get
        {
            int sum = 0;
            foreach (int coin in coins) sum += coin;
            return sum;
        }
        // Coins go, the oldest first, until no more than this is left
        set
        {
            int left = Total;
            while (left > value)
            {
                left -= coins[0];
                coins.RemoveAt(0);
            }
        }
    }

    int Most => coins.Max();
    int Many { get => coins.Count(coin => coin > 2); }
    bool Rich => coins.Sum(coin => coin) > 40;
    bool AllSmall => coins.All(coin => coin < 9);
}
