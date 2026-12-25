// A static function handed a Bag, one that hands it on, and one whose call uses nothing of its entity
public static class Helper
{
    public static void Consume(Bag bag, int cost)
    {
        bag.Remove(cost);
    }

    public static void Through(Bag from, int cost) => Consume(from, cost);

    public static void Discard(Bag bag) => bag.Drop();

    public static void Fill(Bag bag, int n) => bag.Add(n);
}

// A plain class's method handed one
[System.Serializable]
public class Ledger
{
    public int charged;

    public void Charge(Bag bag, int cost)
    {
        charged += cost;
        bag.Remove(cost);
    }
}
