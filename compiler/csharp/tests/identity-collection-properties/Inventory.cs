using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public struct ItemStack
{
    public int item;
    public int count;
}

// Its collections are private, and handed on by properties that are each the field wherever they are used
public class Inventory : SimulatedIdentity
{
    List<ItemStack> slots = new List<ItemStack>();
    Dictionary<int, int> prices = new Dictionary<int, int>();
    HashSet<int> kinds = new HashSet<int>();
    int[] hotbar = new int[4];

    public IReadOnlyList<ItemStack> Slots => slots;
    public IEnumerable<ItemStack> Every => slots;
    public IReadOnlyCollection<ItemStack> Held { get { return slots; } }
    public List<ItemStack> Raw => this.slots;          // The list's own type, through which C# changes it
    public IReadOnlyDictionary<int, int> Prices => prices;
    public IReadOnlyCollection<int> Kinds => kinds;
    public IReadOnlyList<int> Hotbar => hotbar;

    public int ticks;
    public int count;
    public int first;
    public int carried;
    public int heavy;
    public int valued;
    public int sorts;
    public int bar;

    [Simulate]
    void Stock()
    {
        ticks++;
        if (Raw.Count < 5)
            Raw.Add(new ItemStack { item = ticks, count = ticks * 2 });
        prices[ticks % 3] = ticks * 10;
        kinds.Add(ticks % 4);
        hotbar[ticks % 4] = ticks;
        count = Slots.Count;
        first = Slots[0].count;
        carried = 0;
        foreach (var held in Every)
            carried += held.count;
        carried += Held.Count;
        heavy = Slots.Count(s => s.count > 4);
        valued = Prices.ContainsKey(1) ? Prices[1] : -1;
        if (Prices.TryGetValue(2, out var two))
            valued += two;
        sorts = Kinds.Count + (Kinds.Contains(3) ? 100 : 0);
        var kept = Hotbar;
        bar = kept.Count * 1000 + kept[ticks % 4] + (Hotbar.Contains(2) ? 100 : 0);
    }
}
