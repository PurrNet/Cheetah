using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Stock
{
    public int count, sold;
    public string label = "";
    public List<int> prices = new List<int>();

    public void Sell(int price) { count--; sold++; prices.Add(price); }
}

// Every way to a dictionary's value that changes it: C# changes the one object the dictionary holds
public class Ledger : SimulatedIdentity
{
    Dictionary<string, Stock> stocks = new Dictionary<string, Stock>
    {
        ["apple"] = new Stock { count = 5, label = "a" }, ["bread"] = new Stock { count = 2, label = "b" }, ["cheese"] = new Stock { count = 9, label = "c" },
    };
    public int ticks, keyed, paired, valued, split, tried, picked, labels, all;

    int Sum()
    {
        int sum = 0;
        foreach (var stock in stocks.Values) sum = sum * 3 + stock.count + stock.sold * 5 + stock.prices.Count * 7 + stock.label.Length;
        return sum;
    }

    static void Relabel(Stock stock, string more) { stock.label += more; stock.count++; }

    [Simulate]
    void Tick()
    {
        ticks++;
        stocks["apple"].count += 2; // expect: PCS0918
        stocks["apple"].label = "t" + ticks % 7;
        stocks["bread"].prices.Add(ticks);
        stocks["cheese"].Sell(ticks % 5);
        Relabel(stocks["bread"], ticks % 4 == 0 ? "!" : "");
        var bread = stocks["bread"];
        bread.count--;
        bread.label = bread.label.Length > 4 ? "b" : bread.label;
        keyed = Sum();

        foreach (var pair in stocks)
        {
            if (pair.Key == "cheese") continue;
            pair.Value.count += pair.Key.Length;
            if (pair.Value.count > 30) pair.Value.Sell(1);
        }
        paired = Sum();

        foreach (var stock in stocks.Values)
            if (stock.count > 20) stock.count -= 17;
        foreach (Stock stock in stocks.Values) { if (stock.prices.Count > 6) stock.prices.Clear(); }
        valued = Sum();

        foreach (var (name, stock) in stocks) { stock.sold += name.Length % 3; labels = labels * 3 + stock.label.Length; }
        split = Sum();

        if (stocks.TryGetValue("cheese", out var cheese) && cheese.count < 4) { cheese.count += 6; cheese.label += "+"; }
        if (!stocks.TryGetValue("dates", out Stock dates)) tried++;
        else dates.count++;
        if (ticks == 9) stocks.Add("dates", new Stock { count = 1 });
        tried = tried * 3 + Sum();

        var low = stocks.Values.Where(s => s.count < 12).ToList(); // expect: PCS0916
        foreach (var stock in low) stock.count++;
        foreach (var stock in stocks.Values.OrderBy(s => s.count).ThenBy(s => s.sold).Take(1)) stock.count += 3; // expect: PCS0916
        picked = picked * 3 + low.Count + low.Sum(s => s.count);
        foreach (var name in stocks.Keys) stocks[name].sold %= 11;
        all = Sum();
    }
}
